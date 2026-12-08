/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "pc/match_health.h"
#include "pc/google_probe.h"
#include "pc/flight_ring.hpp"
#include <SDL3/SDL_thread.h>
#include <SDL3/SDL_timer.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <process.h>
#else
#include <unistd.h>
#endif

namespace {
constexpr uint64_t FrameNs = 1000000000ull / 60;
constexpr uint32_t KnownFlags = 31;
#define COUNTERS(X) \
    X(pauses) X(rollbacks) X(max_depth) X(replay_ticks) X(catchup_ticks) \
    X(late_images) X(missed_slots) X(cpu_overruns) X(wall_overruns) \
    X(input_gaps) X(history_overflows) X(diagnostic_drops) \
    X(probe_attempts) X(probe_successes) X(probe_timeouts) X(probe_errors) X(probe_spikes) \
    X(pause_ns) X(max_pause_ns) X(max_work_ns) X(max_cpu_ns) X(max_present_ns) \
    X(work_frames) X(presented_frames)
#define ATOMIC(name) std::atomic<uint64_t> name{0};
struct Counters { COUNTERS(ATOMIC) } counters;
#undef ATOMIC
std::atomic<uint32_t> match_id{0}, reason{0};
std::atomic<bool> active{false}, probe_enabled{true}, stopping{false}, report_failed{false};
std::atomic<uint64_t> pause_start{0}, probe_stamp{0};
std::atomic<uint64_t> presentation_epoch{0}, lifecycle_epoch{0}, probe_epoch{1};
std::atomic<uint32_t> probe_last{0}, probe_baseline{0}, probe_max{0};
std::atomic<uint64_t> pause_reasons[PC_MATCH_PAUSE_SNAPSHOT_LOST + 1]{};
struct ProbeSample {
    uint32_t match;
    pc::health::ProbeResult result;
    uint64_t duration, stamp, epoch;
    uint32_t baseline;
    bool spike;
};
pc::flight::Ring<ProbeSample, 16> probes;
std::atomic<uint32_t> dropped_probe_match{0};
std::atomic<unsigned> dropped_probes{0};
// Peer receive and UI access are game-thread only; no locking in network hooks.
PcMatchHealthSnapshot peer{};
uint64_t peer_received = 0;
struct ReportRecord { PcMatchHealthSnapshot legacy; PcHealthQualitySnapshot quality; PcHealthMatchInfo info; };
pc::flight::Ring<ReportRecord, 16> completed;
PcMatchHealthSnapshot previous_report_legacy{};
uint64_t last_report_publish = 0;
uint32_t last_report_match = 0;
std::thread worker;
std::mutex sleep_mutex;
std::condition_variable wake;
std::filesystem::path directory;
std::string file_prefix;

template<class T> void maximum(std::atomic<T>& value, T candidate) {
    T previous = value.load(std::memory_order_relaxed);
    while (previous < candidate && !value.compare_exchange_weak(previous, candidate,
            std::memory_order_relaxed, std::memory_order_relaxed)) {}
}
uint64_t elapsed(uint64_t start, uint64_t end) { return start && end >= start ? end-start : 0; }
uint32_t narrow(uint64_t v) { return uint32_t(std::min<uint64_t>(v, UINT32_MAX)); }
namespace quality {
constexpr uint64_t Second = 1000000000ull;
constexpr size_t BucketCount = 1801;
struct Aggregate {
    PcHealthQualitySnapshot value{};
    uint64_t serial = 0;
    uint64_t start = 0, end = 0, computer_stamp = 0, network_stamp = 0, google_stamp = 0;
    uint64_t network_reply_stamp = 0, google_success_stamp = 0;
    uint64_t computer_sec = UINT64_MAX, network_sec = UINT64_MAX, google_sec = UINT64_MAX;
    uint64_t network_spike_sec = UINT64_MAX;
    uint64_t cpu_bad_sec = UINT64_MAX, stall_bad_sec = UINT64_MAX;
    uint64_t network_bad_sec = UINT64_MAX, network_high_sec = UINT64_MAX, google_bad_sec = UINT64_MAX;
    uint32_t cpu_bad_seconds = 0, stall_bad_seconds = 0, network_bad_seconds = 0;
    uint32_t network_high_seconds = 0, google_bad_seconds = 0;
};
struct Bucket { uint64_t second = UINT64_MAX; Aggregate data; };
std::array<Bucket, BucketCount> buckets;
Aggregate current, previous;
struct MatchEntry {
    Aggregate local;
    PcHealthMatchInfo info{};
    PcHealthQualitySnapshot peer{};
    uint64_t peer_received = 0;
};
std::array<MatchEntry, PC_HEALTH_MATCH_HISTORY_CAPACITY> matches;
size_t match_count = 0, match_next = 0;
Aggregate retired_local, retired_peer;
uint32_t retired_count = 0, retired_peer_count = 0;
uint64_t retired_duration = 0, retired_peer_duration = 0;
uint32_t session_id = 0;
PcHealthMatchInfo current_info{}, previous_info{};
void add(Aggregate&,const Aggregate&);
void rate(Aggregate&,uint64_t,bool);
uint64_t key(uint32_t session,uint32_t id){return (uint64_t(session)<<32)|id;}
MatchEntry* entry(uint64_t id) {
    for(auto& m:matches)if(m.info.key==id && m.info.match_id)return &m;
    return nullptr;
}
MatchEntry* newest(unsigned index) {
    return index<match_count ? &matches[(match_next+matches.size()-1-index)%matches.size()] : nullptr;
}
Aggregate peer_aggregate(const MatchEntry& m) {
    Aggregate a; a.value=m.peer;a.start=m.local.start;a.end=m.local.end;
    a.computer_stamp=m.peer.computer.frames?m.local.end:0;
    a.network_stamp=m.peer.network.observed_seconds?m.local.end:0;
    a.google_stamp=m.peer.google.attempts?m.local.end:0;
    a.network_reply_stamp=m.peer.network.samples?m.local.end:0;
    a.google_success_stamp=m.peer.google.successes?m.local.end:0;
    a.cpu_bad_seconds=m.peer.bad_seconds[0];a.stall_bad_seconds=m.peer.bad_seconds[1];
    a.network_bad_seconds=m.peer.bad_seconds[2];a.network_high_seconds=m.peer.bad_seconds[3];
    a.google_bad_seconds=m.peer.bad_seconds[4];return a;
}
void sync_previous() {
    if(auto* m=entry(previous_info.key))m->local=previous;
}
void retain() {
    auto& m=matches[match_next];
    if(match_count==matches.size()) {
        add(retired_local,m.local);retired_local.value.flags|=m.local.value.flags;
        ++retired_count;retired_duration+=m.info.duration_ns;
        if(m.peer_received){auto p=peer_aggregate(m);add(retired_peer,p);retired_peer.value.flags|=p.value.flags;++retired_peer_count;retired_peer_duration+=m.info.duration_ns;}
    } else ++match_count;
    m={};m.local=previous;m.info=previous_info;
    match_next=(match_next+1)%matches.size();
}
uint64_t history_start = 0, generation = 1, match_serial = 0;
std::atomic<unsigned> pending_drops{0};
bool connected = false;
struct Cache { uint64_t second = UINT64_MAX, generation = 0; PcHealthQualitySnapshot value{}; };
std::array<Cache, PC_HEALTH_WINDOW_COUNT> cache;
std::array<PcHealthQualitySnapshot, PC_HEALTH_WINDOW_COUNT> peer_windows{};
std::array<uint64_t, PC_HEALTH_WINDOW_COUNT> peer_stamps{};
struct Present { uint64_t stamp, interval; uint32_t match; };
pc::flight::Ring<Present, 2048> presents;
struct Work { uint64_t begin = 0, end = 0; unsigned evidence = 0; };
std::array<Work, 32> bad_work;
size_t work_index = 0;
struct Pause {
    uint64_t start = 0, end = 0;
    uint32_t match = 0, reason = 0, evidence = 0;
    uint64_t serial = 0;
};
std::array<Pause, 128> pauses;
size_t pause_index = 0;
Pause* ongoing = nullptr;
uint32_t baseline_network[32]{};
size_t network_baseline_count = 0, network_baseline_index = 0;

uint32_t seconds(uint64_t ns) { return narrow((ns + Second - 1) / Second); }
void init(uint64_t now) { if (!history_start) history_start = now ? now : 1; }
void touch(Aggregate& a, uint64_t stamp) {
    if (!a.start || stamp < a.start) a.start = stamp;
    a.end = std::max(a.end, stamp);
}
Aggregate* bucket(uint64_t stamp) {
    const uint64_t now = SDL_GetTicksNS();
    if (now > stamp && now-stamp > BucketCount*Second) return nullptr;
    auto& b = buckets[(stamp/Second) % BucketCount];
    if (b.second != stamp/Second) {
        if (b.second != UINT64_MAX && b.second > stamp/Second) return nullptr;
        b = {}; b.second = stamp/Second;
    }
    touch(b.data, stamp); return &b.data;
}
template<class F> void record(uint64_t stamp, uint32_t match, F function) {
    init(stamp);
    if (auto* b = bucket(stamp)) function(*b);
    if (current.value.match_id && current.value.match_id == match &&
            (current.value.flags & PC_HEALTH_QUALITY_ACTIVE_MATCH)) {
        touch(current, stamp); function(current);
    }
}
void observed(uint64_t stamp, uint64_t& last_second, uint32_t& count) {
    if (last_second != stamp/Second) { last_second = stamp/Second; ++count; }
}
void bad_second(uint64_t stamp, uint64_t& last_second, uint32_t& count) {
    observed(stamp,last_second,count);
}
void present(uint64_t stamp, uint64_t interval, uint32_t match) {
    record(stamp,match,[&](Aggregate& a) {
        auto& c=a.value.computer;
        a.computer_stamp=std::max(a.computer_stamp,stamp);
        c.max_present_ns=std::max(c.max_present_ns,interval);
        if(interval>FrameNs+1000000ull) {
            ++c.late_images;bad_second(stamp,a.stall_bad_sec,a.stall_bad_seconds);
        }
    });
}
void drain_present() {
    Present p;while(presents.pop(p))present(p.stamp,p.interval,p.match);
    const unsigned dropped=pending_drops.exchange(0);
    if(dropped)record(SDL_GetTicksNS(),active.load()?match_id.load():0,[&](Aggregate& a){a.value.diagnostic_drops+=dropped;});
}
void change_correlation(Aggregate& a,unsigned old_evidence,unsigned new_evidence) {
    auto& v=a.value;
    uint64_t* old = old_evidence==2 ? &v.pause_cpu_nearby : old_evidence==1 ? &v.pause_wall_nearby : &v.pause_no_local_evidence;
    uint64_t* next = new_evidence==2 ? &v.pause_cpu_nearby : new_evidence==1 ? &v.pause_wall_nearby : &v.pause_no_local_evidence;
    if(*old)--*old;
    ++*next;
}
void correlate(Pause& p,const Work& w) {
    // Interval overlap within 250ms before the pause. A completed interval may
    // straddle the pause, hence the UI says nearby rather than caused-by.
    if(!p.start || !w.end || w.evidence<=p.evidence || w.begin>p.start ||
            (w.end<p.start && p.start-w.end>250000000ull))return;
    if(auto* b=bucket(p.start))change_correlation(*b,p.evidence,w.evidence);
    if(current.serial==p.serial)change_correlation(current,p.evidence,w.evidence);
    else if(previous.serial==p.serial)change_correlation(previous,p.evidence,w.evidence);
    p.evidence=w.evidence;sync_previous();
}
bool work(uint64_t begin,uint64_t end,uint64_t wall,uint64_t cpu) {
    if(!end || end<begin)return false;
    drain_present();
    const uint32_t match=(active.load() && begin>=current.start) ? match_id.load() : 0;
    const auto observe=[&](Aggregate& a) {
        auto& c=a.value.computer;
        observed(end,a.computer_sec,c.observed_seconds);
        a.computer_stamp=std::max(a.computer_stamp,end);
        ++c.frames;if(cpu)++c.cpu_samples;
        if(cpu>FrameNs){++c.cpu_overruns;bad_second(end,a.cpu_bad_sec,a.cpu_bad_seconds);}
        if(wall>FrameNs){++c.wall_overruns;bad_second(end,a.stall_bad_sec,a.stall_bad_seconds);}
        c.max_work_ns=std::max(c.max_work_ns,wall);c.max_cpu_ns=std::max(c.max_cpu_ns,cpu);
    };
    record(end,match,observe);
    // The last VI interval can finish after the match-end hook. Attribute its
    // whole frame by its begin time; later menu frames are not part of it.
    const bool finishing=!active.load() && previous.value.match_id &&
        previous.value.match_id==match_id.load() && begin>=previous.start && begin<previous.end;
    if(finishing){observe(previous);sync_previous();++generation;}
    unsigned evidence=cpu>FrameNs ? 2 : wall>FrameNs ? 1 : 0;
    if(evidence){
        Work w{begin,end,evidence};bad_work[work_index++%bad_work.size()]=w;
        for(auto& p:pauses)correlate(p,w);
    }
    return finishing;
}
void begin(uint32_t id,uint64_t now) {
    drain_present();init(now);current={};
    current.start=now;current.value.match_id=id;current.value.session_id=session_id;current.serial=++match_serial;
    current_info={};current_info.key=key(session_id,id);current_info.session_id=session_id;
    current_info.match_id=id;current_info.match_count=1;current_info.stage_id=-1;
    current_info.fighter_ids[0]=current_info.fighter_ids[1]=-1;
    current.value.flags=PC_HEALTH_QUALITY_HAS_DATA|PC_HEALTH_QUALITY_ACTIVE_MATCH;
    ongoing=nullptr;++generation;
}
void finish(uint64_t now) {
    drain_present();current.end=now;
    current.value.flags=PC_HEALTH_QUALITY_HAS_DATA|PC_HEALTH_QUALITY_COMPLETED_MATCH|
        (probe_enabled.load()?PC_HEALTH_QUALITY_PROBE_ENABLED:0)|
        (connected?PC_HEALTH_QUALITY_CONNECTED:0);
    previous=current;previous_info=current_info;previous_info.completed=1;
    previous_info.duration_ns=elapsed(current.start,now);retain();
    current={};current_info={};ongoing=nullptr;++generation;
}
void pause_begin(unsigned why,uint64_t now) {
    if(ongoing){
        auto update=[&](Aggregate& a){if(a.value.pause_reasons[ongoing->reason])--a.value.pause_reasons[ongoing->reason];++a.value.pause_reasons[why];};
        if(auto* b=bucket(ongoing->start))update(*b);
        if(current.value.match_id==ongoing->match)update(current);
        ongoing->reason=why;return;
    }
    auto& p=pauses[pause_index++%pauses.size()];p={now,0,match_id.load(),why,0,current.serial};ongoing=&p;
    record(now,p.match,[&](Aggregate& a){++a.value.pauses;++a.value.pause_no_local_evidence;++a.value.pause_reasons[why];});
    for(const auto& w:bad_work)correlate(p,w);
    ++generation;
}
void pause_end(uint64_t now) {
    if(!ongoing)return;
    ongoing->end=now;
    const auto ns=elapsed(ongoing->start,now);
    const uint64_t oldest=now>BucketCount*Second?now-BucketCount*Second:0;
    uint64_t part=std::max(ongoing->start,oldest);
    while(part<now){
        const uint64_t end=std::min(now,(part/Second+1)*Second);
        if(auto* b=bucket(part))b->value.pause_ns+=end-part;
        part=end;
    }
    if(current.value.match_id==ongoing->match)current.value.pause_ns+=ns;
    ongoing=nullptr;++generation;
}
void probe(const ProbeSample& p) {
    ++generation; // one asynchronous observation per second
    record(p.stamp,(active.load()&&p.match==match_id.load())?p.match:0,[&](Aggregate& a){
        auto& g=a.value.google;observed(p.stamp,a.google_sec,g.observed_seconds);
        a.google_stamp=std::max(a.google_stamp,p.stamp);++g.attempts;
        if(p.result==pc::health::ProbeResult::Success){
            const uint32_t us=narrow(p.duration/1000);++g.successes;
            if(p.stamp>=a.google_success_stamp){g.latest_us=us;a.google_success_stamp=p.stamp;}
            if(!g.baseline_us||p.baseline<g.baseline_us)g.baseline_us=p.baseline;
            g.max_us=std::max(g.max_us,us);
            if(p.spike){++g.spikes;bad_second(p.stamp,a.google_bad_sec,a.google_bad_seconds);}
        }else{
            if(p.result==pc::health::ProbeResult::Timeout)++g.timeouts;else ++g.errors;
            bad_second(p.stamp,a.google_bad_sec,a.google_bad_seconds);
        }
    });
}
void network(const PcHealthNetworkSample& s) {
    ++generation; // transport publishes at one-second cadence
    init(s.end_ns);
    if(s.connected && !connected){
        // A new friend/session must not inherit the prior peer's path score.
        for(auto& b:buckets){b.data.value.network={};b.data.network_stamp=b.data.network_reply_stamp=0;b.data.network_bad_seconds=b.data.network_high_seconds=0;b.data.network_sec=b.data.network_spike_sec=b.data.network_bad_sec=b.data.network_high_sec=UINT64_MAX;}
        current.value.network={};current.network_stamp=current.network_reply_stamp=0;current.network_bad_seconds=current.network_high_seconds=0;
        current.network_sec=current.network_spike_sec=current.network_bad_sec=current.network_high_sec=UINT64_MAX;
        network_baseline_count=network_baseline_index=0;++generation;
    }
    connected=s.connected!=0;
    if(!connected || s.end_ns<=s.begin_ns){++generation;return;}
    uint32_t baseline=s.rtt_min_us;
    if(network_baseline_count)baseline=*std::min_element(baseline_network,baseline_network+network_baseline_count);
    const bool established_spike=network_baseline_count>=3 &&
        s.rtt_max_us>uint64_t(baseline)+20000 && s.rtt_max_us>uint64_t(baseline)*2;
    const bool spread_spike=s.rtt_min_us && s.rtt_max_us>uint64_t(s.rtt_min_us)+20000 &&
        s.rtt_max_us>uint64_t(s.rtt_min_us)*2;
    const bool spike=s.rtt_count && (established_spike||spread_spike);
    if(s.rtt_count){
        baseline_network[network_baseline_index++%32]=s.rtt_min_us;
        network_baseline_count=std::min<size_t>(32,network_baseline_count+1);
    }
    record(s.end_ns,active.load()&&s.begin_ns>=current.start?match_id.load():0,[&](Aggregate& a){
        auto& n=a.value.network;observed(s.end_ns,a.network_sec,n.observed_seconds);
        const bool latest=s.end_ns>=a.network_reply_stamp;a.network_stamp=std::max(a.network_stamp,s.end_ns);
        n.samples+=s.rtt_count;n.matured_packets+=s.matured_packets;n.reply_timeouts+=s.reply_timeouts;
        n.late_replies+=s.late_replies;n.tracking_overflow+=s.tracking_overflow;
        if(s.rtt_count){
            if(latest){n.latest_rtt_us=s.rtt_latest_us;a.network_reply_stamp=s.end_ns;}
            if(!n.min_rtt_us||s.rtt_min_us<n.min_rtt_us)n.min_rtt_us=s.rtt_min_us;
            n.max_rtt_us=std::max(n.max_rtt_us,s.rtt_max_us);
            n.max_jitter_us=std::max(n.max_jitter_us,s.rtt_max_us>=s.rtt_min_us?s.rtt_max_us-s.rtt_min_us:0);
        }
        if(spike && a.network_spike_sec!=s.end_ns/Second){++n.spike_seconds;a.network_spike_sec=s.end_ns/Second;}
        if(spike||s.reply_timeouts||s.tracking_overflow)bad_second(s.end_ns,a.network_bad_sec,a.network_bad_seconds);
        if(s.rtt_count&&s.rtt_max_us>=160000)bad_second(s.end_ns,a.network_high_sec,a.network_high_seconds);
    });
}
void add(Aggregate& a,const Aggregate& b) {
    if(!b.start && !b.end)return;
    touch(a,b.start);a.end=std::max(a.end,b.end);
#define SUM(group,field) a.value.group.field+=b.value.group.field
#define MAX(group,field) a.value.group.field=std::max(a.value.group.field,b.value.group.field)
    SUM(computer,observed_seconds);SUM(computer,frames);SUM(computer,cpu_samples);SUM(computer,cpu_overruns);SUM(computer,wall_overruns);SUM(computer,late_images);
    MAX(computer,max_work_ns);MAX(computer,max_cpu_ns);MAX(computer,max_present_ns);
    SUM(network,observed_seconds);SUM(network,samples);SUM(network,spike_seconds);SUM(network,reply_timeouts);SUM(network,matured_packets);SUM(network,late_replies);SUM(network,tracking_overflow);
    MAX(network,max_rtt_us);MAX(network,max_jitter_us);
    if(b.value.network.min_rtt_us&&(!a.value.network.min_rtt_us||b.value.network.min_rtt_us<a.value.network.min_rtt_us))a.value.network.min_rtt_us=b.value.network.min_rtt_us;
    if(b.network_reply_stamp>=a.network_reply_stamp && b.network_reply_stamp)a.value.network.latest_rtt_us=b.value.network.latest_rtt_us;
    SUM(google,observed_seconds);SUM(google,attempts);SUM(google,successes);SUM(google,timeouts);SUM(google,errors);SUM(google,spikes);MAX(google,max_us);
    if(b.value.google.baseline_us&&(!a.value.google.baseline_us||b.value.google.baseline_us<a.value.google.baseline_us))a.value.google.baseline_us=b.value.google.baseline_us;
    if(b.google_success_stamp>=a.google_success_stamp && b.google_success_stamp)a.value.google.latest_us=b.value.google.latest_us;
#undef SUM
#undef MAX
#define SUM_VALUE(field) a.value.field+=b.value.field
    SUM_VALUE(rollbacks);SUM_VALUE(catchup_ticks);SUM_VALUE(replay_ticks);a.value.max_depth=std::max(a.value.max_depth,b.value.max_depth);
    SUM_VALUE(pauses);SUM_VALUE(pause_ns);SUM_VALUE(pause_cpu_nearby);SUM_VALUE(pause_wall_nearby);SUM_VALUE(pause_no_local_evidence);SUM_VALUE(diagnostic_drops);
#undef SUM_VALUE
    for(size_t i=0;i<8;++i)a.value.pause_reasons[i]+=b.value.pause_reasons[i];
    a.computer_stamp=std::max(a.computer_stamp,b.computer_stamp);a.network_stamp=std::max(a.network_stamp,b.network_stamp);a.google_stamp=std::max(a.google_stamp,b.google_stamp);
    a.network_reply_stamp=std::max(a.network_reply_stamp,b.network_reply_stamp);a.google_success_stamp=std::max(a.google_success_stamp,b.google_success_stamp);
    a.cpu_bad_seconds+=b.cpu_bad_seconds;a.stall_bad_seconds+=b.stall_bad_seconds;
    a.network_bad_seconds+=b.network_bad_seconds;a.network_high_seconds+=b.network_high_seconds;a.google_bad_seconds+=b.google_bad_seconds;
}
uint64_t age(uint64_t stamp,uint64_t now){return stamp?elapsed(stamp,now):UINT64_MAX;}
void rate(Aggregate& a,uint64_t now,bool historical){
    auto& c=a.value.computer;auto& n=a.value.network;auto& g=a.value.google;
    const uint32_t affected[]={a.cpu_bad_seconds,a.stall_bad_seconds,a.network_bad_seconds,a.network_high_seconds,a.google_bad_seconds};
    std::copy(std::begin(affected),std::end(affected),a.value.bad_seconds);
    c.age_ns=age(a.computer_stamp,now);n.age_ns=age(a.network_stamp,now);g.age_ns=age(a.google_stamp,now);
    n.latest_reply_age_ns=age(a.network_reply_stamp,now);g.latest_success_age_ns=age(a.google_success_stamp,now);
    const bool computer_bad=c.cpu_overruns||c.wall_overruns||c.late_images;
    c.rating=(!historical&&c.age_ns>3*Second)||(!computer_bad&&(c.frames<30||!c.cpu_samples))?PC_HEALTH_UNKNOWN:
        a.cpu_bad_seconds>=3||a.stall_bad_seconds>=3?PC_HEALTH_RED:computer_bad?PC_HEALTH_YELLOW:PC_HEALTH_GREEN;
    const bool network_variation=n.min_rtt_us && n.max_rtt_us>uint64_t(n.min_rtt_us)+20000 && n.max_rtt_us>uint64_t(n.min_rtt_us)*2;
    const bool network_bad=n.spike_seconds||n.reply_timeouts||n.tracking_overflow||n.max_rtt_us>=80000||network_variation;
    n.rating=(!historical&&(!connected||n.age_ns>3*Second))||(!network_bad&&(n.observed_seconds<3||!n.samples))?PC_HEALTH_UNKNOWN:
        a.network_bad_seconds>=3||a.network_high_seconds>=3?PC_HEALTH_RED:network_bad?PC_HEALTH_YELLOW:PC_HEALTH_GREEN;
    const bool google_variation=g.baseline_us && g.max_us>uint64_t(g.baseline_us)+20000 && g.max_us>uint64_t(g.baseline_us)*2;
    const bool google_bad=g.spikes||g.timeouts||g.errors||google_variation;
    g.rating=(!(a.value.flags&PC_HEALTH_QUALITY_PROBE_ENABLED))||(!historical&&g.age_ns>5*Second)||(!google_bad&&g.successes<3)?PC_HEALTH_UNKNOWN:
        a.google_bad_seconds>=3?PC_HEALTH_RED:google_bad?PC_HEALTH_YELLOW:PC_HEALTH_GREEN;
    if(n.tracking_overflow)n.rating=PC_HEALTH_UNKNOWN;
    if(a.value.diagnostic_drops||(a.value.flags&PC_HEALTH_QUALITY_PARTIAL)){
        if(c.rating==PC_HEALTH_GREEN)c.rating=PC_HEALTH_UNKNOWN;
        if(n.rating==PC_HEALTH_GREEN)n.rating=PC_HEALTH_UNKNOWN;
        if(g.rating==PC_HEALTH_GREEN)g.rating=PC_HEALTH_UNKNOWN;
    }
}
PcHealthQualitySnapshot historical(const Aggregate& source,unsigned window) {
    auto a=source;a.value.window=window;
    if(a.value.match_id)a.value.observed_seconds=seconds(elapsed(a.start,a.end));
    rate(a,a.end,true);return a.value;
}
PcHealthQualitySnapshot match_set(unsigned window,bool peer_side,PcHealthMatchInfo* info=nullptr) {
    Aggregate a;uint64_t evidence_duration=0;PcHealthMatchInfo meta{};meta.completed=1;meta.stage_id=-1;
    meta.fighter_ids[0]=meta.fighter_ids[1]=-1;
    if(window==PC_HEALTH_ALL_MATCHES){
        a=peer_side?retired_peer:retired_local;meta.match_count=retired_count;
        meta.peer_match_count=retired_peer_count;meta.duration_ns=retired_duration;
        evidence_duration=peer_side?retired_peer_duration:retired_duration;
    }
    const unsigned count=window==PC_HEALTH_LAST_5_MATCHES?std::min<size_t>(5,match_count):match_count;
    for(unsigned i=0;i<count;++i){
        auto& m=*newest(i);++meta.match_count;meta.duration_ns+=m.info.duration_ns;
        if(m.peer_received)++meta.peer_match_count;
        if(peer_side&&!m.peer_received)continue;
        evidence_duration+=m.info.duration_ns;
        auto b=peer_side?peer_aggregate(m):m.local;add(a,b);a.value.flags|=b.value.flags;
    }
    a.value.window=window;a.value.match_id=0;a.value.session_id=0;
    a.value.flags&=~(PC_HEALTH_QUALITY_ACTIVE_MATCH|PC_HEALTH_QUALITY_PAUSED);
    a.value.flags|=PC_HEALTH_QUALITY_COMPLETED_MATCH;
    if(meta.match_count && (!peer_side||meta.peer_match_count))a.value.flags|=PC_HEALTH_QUALITY_HAS_DATA;
    if(peer_side&&meta.match_count!=meta.peer_match_count)a.value.flags|=PC_HEALTH_QUALITY_PARTIAL;
    a.value.observed_seconds=seconds(evidence_duration);rate(a,a.end,true);
    if(info)*info=meta;return a.value;
}
PcHealthQualitySnapshot query(unsigned window,uint64_t now){
    if(window>=PC_HEALTH_WINDOW_COUNT)return {};
    if(window>=PC_HEALTH_LAST_5_MATCHES)return match_set(window,false);
    auto& saved=cache[window];
    if(saved.second==now/Second && saved.generation==generation)return saved.value;
    Aggregate a;bool historical=window==PC_HEALTH_LAST_MATCH;
    if(window==PC_HEALTH_CURRENT_MATCH)a=current;
    else if(historical)a=previous;
    else{
        const unsigned span=window==PC_HEALTH_LAST_60S?60:window==PC_HEALTH_LAST_600S?600:1800;
        const uint64_t cutoff=now>uint64_t(span)*Second?now-uint64_t(span)*Second:0;
        for(const auto& b:buckets)if(b.second!=UINT64_MAX && (b.second+1)*Second>cutoff && b.second*Second<=now){
            add(a,b.data);
            const auto& v=b.data.value;
            if(v.computer.frames||v.computer.max_present_ns||v.network.observed_seconds||v.google.attempts||v.pauses||v.pause_ns||v.rollbacks||v.catchup_ticks)
                ++a.value.observed_seconds;
            if(b.second*Second<cutoff){
                const uint64_t overlap=(b.second+1)*Second-cutoff;
                if(b.data.value.pause_ns>overlap)a.value.pause_ns-=b.data.value.pause_ns-overlap;
            }
        }
        a.value.requested_seconds=span;
        a.value.observed_seconds=std::min(span,a.value.observed_seconds);
    }
    if(window<=PC_HEALTH_LAST_MATCH&&a.value.match_id)a.value.observed_seconds=seconds(elapsed(a.start,historical?a.end:now));
    a.value.window=window;a.value.session_id=window==PC_HEALTH_LAST_MATCH?previous.value.session_id:session_id;
    if(a.start||a.value.observed_seconds)a.value.flags|=PC_HEALTH_QUALITY_HAS_DATA;
    if(!historical)a.value.flags=(a.value.flags&~(PC_HEALTH_QUALITY_PROBE_ENABLED|PC_HEALTH_QUALITY_CONNECTED))|
        (probe_enabled.load()?PC_HEALTH_QUALITY_PROBE_ENABLED:0)|(connected?PC_HEALTH_QUALITY_CONNECTED:0);
    if(ongoing&&window!=PC_HEALTH_LAST_MATCH){
        a.value.flags|=PC_HEALTH_QUALITY_PAUSED;
        uint64_t start=ongoing->start;
        if(a.value.requested_seconds && now>uint64_t(a.value.requested_seconds)*Second)
            start=std::max(start,now-uint64_t(a.value.requested_seconds)*Second);
        a.value.pause_ns+=elapsed(start,now);
    }
    rate(a,historical?a.end:now,historical);
    saved={now/Second,generation,a.value};return a.value;
}
void clear_peer(){peer_windows={};peer_stamps={};}
} // namespace quality

// The worker publishes observations; only the game thread applies them. A
// completed query from a previous match can never modify the new match.
void consume_probes() {
    ProbeSample p;
    while (probes.pop(p)) {
        if (!probe_enabled.load() || p.epoch!=probe_epoch.load()) continue;
        quality::probe(p);
        if (p.match != match_id.load() || !active.load()) continue;
        counters.probe_attempts.fetch_add(1);
        if (p.result == pc::health::ProbeResult::Success) {
            probe_stamp.store(p.stamp);
            const auto us = narrow(p.duration / 1000);
            counters.probe_successes.fetch_add(1);
            if (p.spike) counters.probe_spikes.fetch_add(1);
            probe_last.store(us); probe_baseline.store(p.baseline); maximum(probe_max, us);
        } else if (p.result == pc::health::ProbeResult::Timeout) counters.probe_timeouts.fetch_add(1);
        else counters.probe_errors.fetch_add(1);
    }
    const unsigned dropped = dropped_probes.exchange(0);
    if (dropped) quality::pending_drops.fetch_add(dropped);
    if (dropped && dropped_probe_match.load() == match_id.load() && active.load())
        counters.diagnostic_drops.fetch_add(dropped);
}
void copy_snapshot(PcMatchHealthSnapshot* out, uint64_t now) {
    *out = {};
    out->match_id = match_id.load(std::memory_order_acquire);
#define COPY(name) out->name = counters.name.load(std::memory_order_relaxed);
    COUNTERS(COPY)
#undef COPY
    out->flags = (active.load() ? PC_MATCH_HEALTH_ACTIVE : 0) |
        (probe_enabled.load() ? PC_MATCH_HEALTH_PROBE_ENABLED : 0) |
        (out->match_id ? PC_MATCH_HEALTH_HAS_MATCH : 0) |
        (report_failed.load() ? PC_MATCH_HEALTH_REPORT_FAILED : 0);
    const uint64_t start = pause_start.load(std::memory_order_relaxed);
    if (start) {
        out->flags |= PC_MATCH_HEALTH_PAUSED;
        const uint64_t duration = elapsed(start, now);
        out->pause_ns += duration;
        out->max_pause_ns = std::max(out->max_pause_ns, duration);
    }
    out->pause_reason = reason.load();
    out->probe_last_us = probe_last.load();
    out->probe_baseline_us = probe_baseline.load();
    out->probe_max_us = probe_max.load();
    out->probe_age_ns = probe_stamp.load() ? elapsed(probe_stamp.load(), now) : UINT64_MAX;
}
void snapshot(PcMatchHealthSnapshot* out, uint64_t now) {
    // No mutex on gameplay paths. The background report retries if a lifecycle
    // reset crossed its atomic reads, rather than saving mixed-match evidence.
    for (;;) {
        const auto before = lifecycle_epoch.load(std::memory_order_acquire);
        if (before & 1) { std::this_thread::yield(); continue; }
        copy_snapshot(out, now);
        if (before == lifecycle_epoch.load(std::memory_order_acquire)) return;
    }
}
void publish_quality_report(uint64_t now) {
    if(!active.load())return;
    const uint32_t id=match_id.load();
    if(id==last_report_match && now>=last_report_publish && now-last_report_publish<5000000000ull)return;
    last_report_match=id;last_report_publish=now;
    ReportRecord record; snapshot(&record.legacy,now);
    record.quality=quality::query(PC_HEALTH_CURRENT_MATCH,now);
    pc_match_health_current_info(&record.info);
    if(!completed.push(record)){counters.diagnostic_drops.fetch_add(1);quality::pending_drops.fetch_add(1);report_failed.store(true);}
}
void publish_previous_quality_report(uint64_t now) {
    if(previous_report_legacy.match_id!=quality::previous.value.match_id)return;
    ReportRecord record{previous_report_legacy,quality::query(PC_HEALTH_LAST_MATCH,now),quality::previous_info};
    if(!completed.push(record)){counters.diagnostic_drops.fetch_add(1);quality::pending_drops.fetch_add(1);report_failed.store(true);}
}
std::string json_string(const char* text) {
    std::string out="\"";const char hex[]="0123456789abcdef";
    for(const unsigned char* p=reinterpret_cast<const unsigned char*>(text);*p;++p){
        if(*p=='"'||*p=='\\'){out+='\\';out+=char(*p);}
        else if(*p<32){out+="\\u00";out+=hex[*p>>4];out+=hex[*p&15];}
        else out+=char(*p);
    }
    out+='"';return out;
}
void write_summary(const PcMatchHealthSnapshot& s, const PcHealthQualitySnapshot& q,const PcHealthMatchInfo& info) {
    if (!s.match_id || directory.empty()) return;
    try {
        std::filesystem::create_directories(directory);
        const auto path = directory / (file_prefix + std::to_string(info.key) + ".json");
        auto temporary = path; temporary += ".tmp";
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out << "{\n  \"schema\": \"native-melee.match-health/v1\",\n"
            << "  \"match_id\": " << s.match_id << ",\n  \"flags\": " << s.flags
            << ",\n  \"pause_reason\": " << s.pause_reason;
#define JSON(name) out << ",\n  \"" #name "\": " << s.name;
        COUNTERS(JSON)
#undef JSON
        out << ",\n  \"probe_last_us\": " << s.probe_last_us
            << ",\n  \"probe_baseline_us\": " << s.probe_baseline_us
            << ",\n  \"probe_max_us\": " << s.probe_max_us
            << ",\n  \"probe_age_ns\": " << s.probe_age_ns;
        out << ",\n  \"match\": {\n    \"key\": " << info.key
            << ",\n    \"session_id\": " << info.session_id << ",\n    \"duration_ns\": " << info.duration_ns
            << ",\n    \"completed\": " << (info.completed?"true":"false")
            << ",\n    \"stage_id\": " << info.stage_id << ",\n    \"stage_name\": " << json_string(info.stage_name)
            << ",\n    \"fighter_ids\": [" << info.fighter_ids[0] << ',' << info.fighter_ids[1] << ']'
            << ",\n    \"fighter_names\": [" << json_string(info.fighter_names[0]) << ',' << json_string(info.fighter_names[1]) << "]\n  }";
        out << ",\n  \"quality\": {\n    \"window\": " << q.window
            << ",\n    \"flags\": " << q.flags << ",\n    \"observed_seconds\": " << q.observed_seconds;
#define QUALITY_JSON(group,field) out << ",\n    \"" #group "_" #field "\": " << q.group.field;
        QUALITY_JSON(computer,rating) QUALITY_JSON(computer,observed_seconds)
        QUALITY_JSON(computer,frames) QUALITY_JSON(computer,cpu_samples)
        QUALITY_JSON(computer,cpu_overruns) QUALITY_JSON(computer,wall_overruns)
        QUALITY_JSON(computer,late_images) QUALITY_JSON(computer,max_work_ns)
        QUALITY_JSON(computer,max_cpu_ns) QUALITY_JSON(computer,max_present_ns)
        QUALITY_JSON(network,rating) QUALITY_JSON(network,observed_seconds)
        QUALITY_JSON(network,samples) QUALITY_JSON(network,spike_seconds)
        QUALITY_JSON(network,reply_timeouts) QUALITY_JSON(network,matured_packets)
        QUALITY_JSON(network,late_replies) QUALITY_JSON(network,tracking_overflow)
        QUALITY_JSON(network,latest_rtt_us) QUALITY_JSON(network,min_rtt_us)
        QUALITY_JSON(network,max_rtt_us) QUALITY_JSON(network,max_jitter_us) QUALITY_JSON(network,latest_reply_age_ns)
        QUALITY_JSON(google,rating) QUALITY_JSON(google,observed_seconds)
        QUALITY_JSON(google,attempts) QUALITY_JSON(google,successes)
        QUALITY_JSON(google,timeouts) QUALITY_JSON(google,errors) QUALITY_JSON(google,spikes)
        QUALITY_JSON(google,latest_us) QUALITY_JSON(google,baseline_us) QUALITY_JSON(google,max_us) QUALITY_JSON(google,latest_success_age_ns)
#undef QUALITY_JSON
        out << ",\n    \"rollbacks\": " << q.rollbacks << ",\n    \"max_depth\": " << q.max_depth
            << ",\n    \"catchup_ticks\": " << q.catchup_ticks << ",\n    \"replay_ticks\": " << q.replay_ticks
            << ",\n    \"pause_cpu_nearby\": " << q.pause_cpu_nearby
            << ",\n    \"pause_wall_nearby\": " << q.pause_wall_nearby
            << ",\n    \"pause_no_local_evidence\": " << q.pause_no_local_evidence
            << ",\n    \"pause_reasons\": [";
        for(unsigned i=0;i<8;++i){if(i)out << ',';out << q.pause_reasons[i];}
        out << "]\n  }"
            << ",\n  \"presentation_note\": \"CPU Present cadence; late above 17.667ms; missed slots estimated, not physical scanout\",\n"
            << "  \"probe_note\": \"Google DNS 8.8.8.8 round trip; path clue, not peer blame or game-packet loss\"\n}\n";
        out.flush();
        if (!out) throw std::runtime_error("write failed");
        out.close();
#ifdef _WIN32
        if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("replace failed");
#else
        std::filesystem::rename(temporary, path);
#endif
        // Retain the newest twenty summaries from this process/session only.
        // Another running instance and existing historical reports are untouched.
        std::vector<std::filesystem::path> files;
        for (const auto& item : std::filesystem::directory_iterator(directory)) {
            const auto name = item.path().filename().string();
            if (item.is_regular_file() && name.starts_with(file_prefix) && name.ends_with(".json"))
                files.push_back(item.path());
        }
        std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) {
            return std::filesystem::last_write_time(a) < std::filesystem::last_write_time(b);
        });
        while (files.size() > 20) { std::filesystem::remove(files.front()); files.erase(files.begin()); }
    } catch (...) { report_failed.store(true); }
}
void work() {
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
    uint64_t next_probe = 0;
    std::array<uint32_t, 32> recent{};
    size_t recent_count = 0, recent_index = 0;
    uint64_t baseline_epoch = 0;
    uint16_t serial = uint16_t(SDL_GetTicksNS());
    for (;;) {
        ReportRecord done;
        while (completed.pop(done)) write_summary(done.legacy,done.quality,done.info);
        if (stopping.load()) break;
        const uint64_t now = SDL_GetTicksNS();
        if (probe_enabled.load() && now >= next_probe) {
            const uint32_t probe_match = match_id.load();
            const uint64_t started_epoch=probe_epoch.load();
            uint64_t ns = 0;
            const auto result = pc::health::google_probe(stopping, ++serial, ns);
            next_probe = now + 1000000000ull; // one-second start-to-start cadence
            if (result != pc::health::ProbeResult::Canceled) {
                if (baseline_epoch != started_epoch) {
                    recent_count = recent_index = 0;
                    baseline_epoch = started_epoch;
                }
                ProbeSample p{probe_match, result, ns, SDL_GetTicksNS(), started_epoch, 0, false};
                if (result == pc::health::ProbeResult::Success) {
                    const uint32_t us = narrow(ns / 1000);
                    const uint32_t baseline = recent_count ? *std::min_element(recent.begin(), recent.begin()+recent_count) : us;
                    p.spike = recent_count >= 3 && us > uint64_t(baseline)+20000 && us > uint64_t(baseline)*2;
                    recent[recent_index++ % recent.size()] = us;
                    recent_count = std::min(recent.size(), recent_count+1);
                    p.baseline = *std::min_element(recent.begin(), recent.begin()+recent_count);
                }
                if (!probes.push(p)) {
                    dropped_probe_match.store(probe_match);
                    dropped_probes.fetch_add(1);
                }
            }
        }
        std::unique_lock lock(sleep_mutex);
        wake.wait_for(lock, std::chrono::milliseconds(50), [] { return stopping.load(); });
    }
}
void put32(uint8_t*& p, uint32_t v) { for (unsigned i=0;i<4;++i) *p++ = uint8_t(v>>(8*i)); }
void put64(uint8_t*& p, uint64_t v) { for (unsigned i=0;i<8;++i) *p++ = uint8_t(v>>(8*i)); }
uint32_t get32(const uint8_t*& p) { uint32_t v=0; for(unsigned i=0;i<4;++i) v|=uint32_t(*p++)<<(8*i); return v; }
uint64_t get64(const uint8_t*& p) { uint64_t v=0; for(unsigned i=0;i<8;++i) v|=uint64_t(*p++)<<(8*i); return v; }
}

extern "C" void pc_match_health_init(const char* path) {
    if (worker.joinable() || !path || !*path) return;
    directory = std::filesystem::path(reinterpret_cast<const char8_t*>(path)) / "diagnostics";
#ifdef _WIN32
    const int pid = _getpid();
#else
    const int pid = getpid();
#endif
    file_prefix = "match-health-" + std::to_string(pid) + "-" + std::to_string(SDL_GetTicksNS()) + "-";
    quality::init(SDL_GetTicksNS());
    stopping.store(false);
    try { worker = std::thread(work); } catch (...) { report_failed.store(true); }
}
extern "C" void pc_match_health_shutdown(void) {
    if (active.load()) pc_match_health_end(SDL_GetTicksNS());
    stopping.store(true); wake.notify_all();
    if (worker.joinable()) worker.join();
}
extern "C" void pc_match_health_begin(int32_t frame, uint64_t now) {
    if (active.load()) pc_match_health_end(now);
    lifecycle_epoch.fetch_add(1, std::memory_order_acq_rel);
    active.store(false);
#define CLEAR(name) counters.name.store(0);
    COUNTERS(CLEAR)
#undef CLEAR
    for (auto& count : pause_reasons) count.store(0);
    pause_start.store(0); reason.store(0);
    probe_last.store(0); probe_baseline.store(0); probe_max.store(0); probe_stamp.store(0);
    match_id.store(frame < 0 ? 1 : uint32_t(frame)+1, std::memory_order_release);
    active.store(true, std::memory_order_release);
    presentation_epoch.fetch_add(1, std::memory_order_release);
    lifecycle_epoch.fetch_add(1, std::memory_order_release);
    quality::begin(match_id.load(),now);
}
extern "C" void pc_match_health_end(uint64_t now) {
    if (!active.load()) return;
    consume_probes();
    pc_match_health_pause_end(now);
    active.store(false, std::memory_order_release);
    presentation_epoch.fetch_add(1, std::memory_order_release);
    quality::finish(now);
    ReportRecord record; snapshot(&record.legacy,now);
    record.quality=quality::query(PC_HEALTH_LAST_MATCH,now);record.info=quality::previous_info;
    previous_report_legacy=record.legacy;
    if (!completed.push(record)) { counters.diagnostic_drops.fetch_add(1); report_failed.store(true); }
}
extern "C" void pc_match_health_pause_begin(unsigned why, uint64_t now) {
    if (!active.load()) return;
    if (why < 1 || why > PC_MATCH_PAUSE_SNAPSHOT_LOST) why = PC_MATCH_PAUSE_OTHER;
    reason.store(why);
    quality::pause_begin(why,now);
    if (pause_start.load()) return; // reason escalation is still one pause
    pause_start.store(now ? now : 1);
    presentation_epoch.fetch_add(1, std::memory_order_release);
    counters.pauses.fetch_add(1); pause_reasons[why].fetch_add(1);
}
extern "C" void pc_match_health_pause_end(uint64_t now) {
    const uint64_t start = pause_start.exchange(0);
    if (!start) return;
    const uint64_t ns = elapsed(start, now);
    quality::pause_end(now);
    counters.pause_ns.fetch_add(ns); maximum(counters.max_pause_ns, ns);
    presentation_epoch.fetch_add(1, std::memory_order_release);
}
extern "C" void pc_match_health_rollback(unsigned depth) {
    if (!active.load() || !depth) return;
    counters.rollbacks.fetch_add(1); maximum(counters.max_depth, uint64_t(depth));
    quality::record(SDL_GetTicksNS(),match_id.load(),[&](quality::Aggregate& a){++a.value.rollbacks;a.value.max_depth=std::max(a.value.max_depth,uint64_t(depth));});
}
extern "C" void pc_match_health_replay(unsigned ticks) { if (active.load()) { counters.replay_ticks.fetch_add(ticks); quality::record(SDL_GetTicksNS(),match_id.load(),[&](quality::Aggregate& a){a.value.replay_ticks+=ticks;}); } }
extern "C" void pc_match_health_catchup(unsigned ticks) { if (active.load()) { counters.catchup_ticks.fetch_add(ticks); quality::record(SDL_GetTicksNS(),match_id.load(),[&](quality::Aggregate& a){a.value.catchup_ticks+=ticks;}); } }
extern "C" void pc_match_health_input_gap(bool overflow) {
    if (!active.load()) return;
    counters.input_gaps.fetch_add(1);
    if (overflow) counters.history_overflows.fetch_add(1);
}
extern "C" void pc_match_health_frame(uint64_t wall, uint64_t cpu) {
    consume_probes();
    if (!active.load() || pause_start.load()) return;
    counters.work_frames.fetch_add(1);
    if (wall > FrameNs) counters.wall_overruns.fetch_add(1);
    if (cpu > FrameNs) counters.cpu_overruns.fetch_add(1);
    maximum(counters.max_work_ns, wall); maximum(counters.max_cpu_ns, cpu);
}
extern "C" void pc_match_health_presentation(uint64_t ns) {
    if(ns && !pause_start.load() && !quality::presents.push({SDL_GetTicksNS(),ns,active.load()?match_id.load():0})) quality::pending_drops.fetch_add(1);
    if (!active.load() || pause_start.load() || !ns) return;
    counters.presented_frames.fetch_add(1); maximum(counters.max_present_ns, ns);
    if (ns > FrameNs + 1000000ull) counters.late_images.fetch_add(1);
    const uint64_t slots = (ns + FrameNs/2) / FrameNs;
    if (slots > 1) counters.missed_slots.fetch_add(slots-1);
}
extern "C" void pc_match_health_present_at(uint64_t now) {
    // This pair is renderer-thread owned; the epoch is published by the game
    // thread so an intentional pause cannot become a new accidental-image gap.
    static uint64_t last = 0, epoch = 0;
    const uint64_t current_epoch = presentation_epoch.load(std::memory_order_acquire);
    if (pause_start.load() || current_epoch != epoch) last = 0;
    if (last && now >= last) pc_match_health_presentation(now-last);
    epoch = current_epoch; last = now;
}
extern "C" void pc_match_health_diagnostic_drop(unsigned count) { quality::pending_drops.fetch_add(count); if (active.load()) counters.diagnostic_drops.fetch_add(count); }
extern "C" void pc_match_health_get(PcMatchHealthSnapshot* out) { consume_probes(); if(out) snapshot(out,SDL_GetTicksNS()); }
extern "C" uint32_t pc_match_health_id(void) { return match_id.load(std::memory_order_relaxed); }
extern "C" bool pc_match_health_active(void) { return active.load(std::memory_order_relaxed); }
extern "C" bool pc_match_health_peer(PcMatchHealthSnapshot* out, uint64_t* age) {
    if (!out || !peer_received || peer.match_id != match_id.load()) return false;
    *out=peer; if(age) *age=elapsed(peer_received,SDL_GetTicksNS()); return true;
}
extern "C" void pc_match_health_clear_peer(void) { peer={}; peer_received=0; quality::clear_peer(); }
extern "C" void pc_match_health_set_probe(bool enabled) { if(probe_enabled.exchange(enabled)!=enabled)probe_epoch.fetch_add(1); ++quality::generation; wake.notify_all(); }
extern "C" bool pc_match_health_probe_enabled(void) { return probe_enabled.load(); }
extern "C" const char* pc_match_health_pause_name(unsigned why) {
    switch(why) {
    case PC_MATCH_PAUSE_WINDOW:return "Waiting for player";
    case PC_MATCH_PAUSE_INPUT_GAP:return "Input capture lost — restart required";
    case PC_MATCH_PAUSE_HISTORY_OVERFLOW:return "Input history full — restart required";
    case PC_MATCH_PAUSE_SNAPSHOT:return "State capture unavailable";
    case PC_MATCH_PAUSE_CLOCK:return "Clock resynchronization";
    case PC_MATCH_PAUSE_SNAPSHOT_LOST:return "Rollback state unavailable — restart required";
    default:return "Recovery limit";
    }
}
extern "C" size_t pc_match_health_encode(uint8_t* out, size_t capacity) {
    if(!out || capacity<PC_MATCH_HEALTH_WIRE_SIZE) return 0;
    PcMatchHealthSnapshot s; pc_match_health_get(&s);
    uint8_t* p=out; put32(p,0x31484d50u);put32(p,s.match_id);put32(p,s.flags);put32(p,s.pause_reason);
    const uint64_t small[]={s.pauses,s.rollbacks,s.max_depth,s.replay_ticks,s.catchup_ticks,
        s.late_images,s.missed_slots,s.cpu_overruns,s.wall_overruns,s.input_gaps,s.history_overflows,
        s.diagnostic_drops,s.probe_attempts,s.probe_successes,s.probe_timeouts,s.probe_errors,
        s.probe_spikes,s.probe_last_us,s.probe_baseline_us,s.probe_max_us};
    for(auto v:small)put32(p,narrow(v));
    const uint64_t large[]={s.pause_ns,s.max_pause_ns,s.max_work_ns,s.max_cpu_ns,s.max_present_ns,
        s.work_frames,s.presented_frames,s.probe_age_ns};
    for(auto v:large)put64(p,v);
    return size_t(p-out);
}
extern "C" bool pc_match_health_receive(const uint8_t* data, size_t length, uint64_t now) {
    if(!data || length!=PC_MATCH_HEALTH_WIRE_SIZE) return false;
    const uint8_t* p=data; if(get32(p)!=0x31484d50u)return false;
    PcMatchHealthSnapshot s{};s.match_id=get32(p);s.flags=get32(p);s.pause_reason=get32(p);
    if(!s.match_id || (s.flags & ~KnownFlags) || s.pause_reason>PC_MATCH_PAUSE_SNAPSHOT_LOST)return false;
    uint64_t* fields[]={&s.pauses,&s.rollbacks,&s.max_depth,&s.replay_ticks,&s.catchup_ticks,
        &s.late_images,&s.missed_slots,&s.cpu_overruns,&s.wall_overruns,&s.input_gaps,&s.history_overflows,
        &s.diagnostic_drops,&s.probe_attempts,&s.probe_successes,&s.probe_timeouts,&s.probe_errors,&s.probe_spikes};
    for(auto field:fields)*field=get32(p);
    s.probe_last_us=get32(p);s.probe_baseline_us=get32(p);s.probe_max_us=get32(p);
    uint64_t* large[]={&s.pause_ns,&s.max_pause_ns,&s.max_work_ns,&s.max_cpu_ns,&s.max_present_ns,
        &s.work_frames,&s.presented_frames,&s.probe_age_ns};
    for(auto field:large)*field=get64(p);
    peer=s;peer_received=now ? now : 1;return true;
}

extern "C" void pc_match_health_network(const PcHealthNetworkSample* sample) {
    if(!sample || sample->end_ns<sample->begin_ns)return;
    consume_probes();quality::drain_present();quality::network(*sample);
}
extern "C" void pc_match_health_work_interval(uint64_t begin,uint64_t end,uint64_t wall,uint64_t cpu) {
    consume_probes();
    if(quality::work(begin,end,wall,cpu))publish_previous_quality_report(end);
    else publish_quality_report(end);
}
extern "C" void pc_match_health_quality(unsigned window,PcHealthQualitySnapshot* out) {
    if(!out)return;
    consume_probes();quality::drain_present();
    const uint64_t now=SDL_GetTicksNS();*out=quality::query(window,now);publish_quality_report(now);
}
extern "C" void pc_match_health_set_session(uint32_t id) {
    if(id==quality::session_id)return;
    // Only live data belongs to the current peer. Completed entries retain
    // their own session key, including when a new opponent starts at frame 0.
    pc_match_health_clear_peer();quality::session_id=id;++quality::generation;
}
extern "C" void pc_match_health_set_metadata(int32_t stage,const char* name,
    int32_t fighter0,const char* name0,int32_t fighter1,const char* name1) {
    if(!active.load())return;
    auto& info=quality::current_info;info.stage_id=stage;
    info.fighter_ids[0]=fighter0;info.fighter_ids[1]=fighter1;
    const auto copy=[](char* dst,size_t capacity,const char* src){
        if(!src)src="";size_t length=0;while(length+1<capacity&&src[length])++length;
        // Do not leave a truncated UTF-8 sequence at the end of a label.
        if(src[length])while(length && (static_cast<unsigned char>(src[length])&0xc0)==0x80)--length;
        std::memcpy(dst,src,length);dst[length]=0;
    };
    copy(info.stage_name,sizeof info.stage_name,name);
    copy(info.fighter_names[0],sizeof info.fighter_names[0],name0);
    copy(info.fighter_names[1],sizeof info.fighter_names[1],name1);
    ++quality::generation;
}
extern "C" unsigned pc_match_health_history_count(void){return unsigned(quality::match_count);}
extern "C" bool pc_match_health_history_info(unsigned index,PcHealthMatchInfo* out) {
    if(!out)return false;auto* m=quality::newest(index);if(!m)return false;
    *out=m->info;out->peer_match_count=m->peer_received?1:0;return true;
}
extern "C" bool pc_match_health_current_info(PcHealthMatchInfo* out) {
    if(!out||!quality::current_info.match_id)return false;
    *out=quality::current_info;out->duration_ns=elapsed(quality::current.start,SDL_GetTicksNS());
    const auto& p=quality::peer_windows[PC_HEALTH_CURRENT_MATCH];
    out->peer_match_count=quality::peer_stamps[PC_HEALTH_CURRENT_MATCH]&&p.session_id==out->session_id&&p.match_id==out->match_id?1:0;
    return true;
}
extern "C" void pc_match_health_selection_info(unsigned window,PcHealthMatchInfo* out) {
    if(!out)return;*out={};out->stage_id=-1;out->fighter_ids[0]=out->fighter_ids[1]=-1;
    if(window==PC_HEALTH_CURRENT_MATCH)pc_match_health_current_info(out);
    else if(window==PC_HEALTH_LAST_MATCH)pc_match_health_history_info(0,out);
    else if(window==PC_HEALTH_LAST_5_MATCHES||window==PC_HEALTH_ALL_MATCHES)quality::match_set(window,false,out);
}
extern "C" bool pc_match_health_history_get(uint64_t key,PcHealthQualitySnapshot* local,
    PcHealthQualitySnapshot* friend_snapshot,uint64_t* friend_age) {
    auto* m=quality::entry(key);if(!m)return false;
    if(local)*local=quality::historical(m->local,PC_HEALTH_ARCHIVED_MATCH);
    if(friend_snapshot)*friend_snapshot=m->peer_received?m->peer:PcHealthQualitySnapshot{};
    if(friend_age)*friend_age=m->peer_received?elapsed(m->peer_received,SDL_GetTicksNS()):UINT64_MAX;
    return true;
}
extern "C" bool pc_match_health_quality_peer(unsigned window,PcHealthQualitySnapshot* out,uint64_t* age_ns) {
    if(!out||window>=PC_HEALTH_WINDOW_COUNT)return false;
    if(window>=PC_HEALTH_LAST_5_MATCHES){
        *out=quality::match_set(window,true);if(age_ns)*age_ns=0;
        return (out->flags&PC_HEALTH_QUALITY_HAS_DATA)!=0;
    }
    if(window==PC_HEALTH_LAST_MATCH){
        auto* m=quality::newest(0);if(!m||!m->peer_received)return false;
        *out=m->peer;out->window=window;if(age_ns)*age_ns=elapsed(m->peer_received,SDL_GetTicksNS());return true;
    }
    if(!quality::peer_stamps[window])return false;
    const auto& candidate=quality::peer_windows[window];
    if(candidate.session_id!=quality::session_id)return false;
    if(window==PC_HEALTH_CURRENT_MATCH && candidate.match_id!=quality::current.value.match_id)return false;
    *out=candidate;
    const uint64_t age=elapsed(quality::peer_stamps[window],SDL_GetTicksNS());
    if(age_ns)*age_ns=age;
    const auto advance=[&](uint64_t& ns){if(ns!=UINT64_MAX)ns=ns>UINT64_MAX-age?UINT64_MAX:ns+age;};
    advance(out->computer.age_ns);advance(out->network.age_ns);advance(out->network.latest_reply_age_ns);
    advance(out->google.age_ns);advance(out->google.latest_success_age_ns);
    if(age>10000000000ull)out->computer.rating=out->network.rating=out->google.rating=PC_HEALTH_UNKNOWN;
    return true;
}
static size_t encode_quality(const PcHealthQualitySnapshot& s,uint8_t* out,size_t capacity) {
    if(!out||capacity<PC_MATCH_HEALTH_QUALITY_WIRE_SIZE)return 0;
    const auto ms=[](uint64_t ns)->uint64_t{return ns==UINT64_MAX?UINT32_MAX:ns/1000000;};
    const auto& c=s.computer;const auto& n=s.network;const auto& g=s.google;
    uint32_t affected=0;for(unsigned i=0;i<5;++i)affected|=std::min(s.bad_seconds[i],63u)<<(6*i);
    const uint64_t values[]={0x32514d50u,s.window,s.flags,s.match_id,s.requested_seconds,s.observed_seconds,
        c.rating,c.observed_seconds,c.frames,c.cpu_samples,c.cpu_overruns,c.wall_overruns,c.late_images,
        c.max_work_ns/1000,c.max_cpu_ns/1000,c.max_present_ns/1000,ms(c.age_ns),
        n.rating,n.observed_seconds,n.samples,n.spike_seconds,n.reply_timeouts,n.matured_packets,
        n.late_replies,n.tracking_overflow,n.latest_rtt_us,n.min_rtt_us,n.max_rtt_us,n.max_jitter_us,ms(n.age_ns),ms(n.latest_reply_age_ns),
        g.rating,g.observed_seconds,g.attempts,g.successes,g.timeouts,g.errors,g.spikes,g.latest_us,g.baseline_us,g.max_us,ms(g.age_ns),ms(g.latest_success_age_ns),
        s.rollbacks,s.max_depth,s.catchup_ticks,s.replay_ticks,s.pauses,ms(s.pause_ns),s.pause_cpu_nearby,s.pause_wall_nearby,s.pause_no_local_evidence,
        s.pause_reasons[0],s.pause_reasons[1],s.pause_reasons[2],s.pause_reasons[3],s.pause_reasons[4],s.pause_reasons[5],s.pause_reasons[6],s.pause_reasons[7],s.diagnostic_drops,s.session_id,affected};
    static_assert(sizeof(values)/sizeof(values[0])*4==PC_MATCH_HEALTH_QUALITY_WIRE_SIZE);
    uint8_t* p=out;for(auto value:values)put32(p,narrow(value));return size_t(p-out);
}
extern "C" size_t pc_match_health_quality_encode(unsigned window,uint8_t* out,size_t capacity) {
    if(window>=PC_HEALTH_LAST_5_MATCHES)return 0;
    PcHealthQualitySnapshot s;pc_match_health_quality(window,&s);return encode_quality(s,out,capacity);
}
extern "C" size_t pc_match_health_history_encode(unsigned index,uint8_t* out,size_t capacity) {
    auto* m=quality::newest(index);if(!m||m->info.session_id!=quality::session_id)return 0;
    return encode_quality(quality::historical(m->local,PC_HEALTH_ARCHIVED_MATCH),out,capacity);
}
extern "C" bool pc_match_health_quality_receive(const uint8_t* data,size_t length,uint64_t now) {
    if(!data||length!=PC_MATCH_HEALTH_QUALITY_WIRE_SIZE)return false;
    const uint8_t* p=data;if(get32(p)!=0x32514d50u)return false;
    PcHealthQualitySnapshot s{};s.window=get32(p);s.flags=get32(p);s.match_id=get32(p);
    s.requested_seconds=get32(p);s.observed_seconds=get32(p);
    if((s.window>=PC_HEALTH_LAST_5_MATCHES&&s.window!=PC_HEALTH_ARCHIVED_MATCH)||(s.flags&~63u))return false;
    const unsigned expected=s.window==PC_HEALTH_LAST_60S?60:s.window==PC_HEALTH_LAST_600S?600:s.window==PC_HEALTH_LAST_1800S?1800:0;
    if(s.requested_seconds!=expected||(expected&&s.observed_seconds>expected))return false;
    if(s.window==PC_HEALTH_CURRENT_MATCH&&s.match_id!=quality::current.value.match_id)return false;
    const auto ns=[](uint32_t ms)->uint64_t{return ms==UINT32_MAX?UINT64_MAX:uint64_t(ms)*1000000;};
    auto& c=s.computer;auto& n=s.network;auto& g=s.google;
    c.rating=get32(p);c.observed_seconds=get32(p);c.frames=get32(p);c.cpu_samples=get32(p);
    c.cpu_overruns=get32(p);c.wall_overruns=get32(p);c.late_images=get32(p);
    c.max_work_ns=uint64_t(get32(p))*1000;c.max_cpu_ns=uint64_t(get32(p))*1000;c.max_present_ns=uint64_t(get32(p))*1000;c.age_ns=ns(get32(p));
    n.rating=get32(p);n.observed_seconds=get32(p);n.samples=get32(p);n.spike_seconds=get32(p);
    n.reply_timeouts=get32(p);n.matured_packets=get32(p);n.late_replies=get32(p);n.tracking_overflow=get32(p);
    n.latest_rtt_us=get32(p);n.min_rtt_us=get32(p);n.max_rtt_us=get32(p);n.max_jitter_us=get32(p);n.age_ns=ns(get32(p));n.latest_reply_age_ns=ns(get32(p));
    g.rating=get32(p);g.observed_seconds=get32(p);g.attempts=get32(p);g.successes=get32(p);g.timeouts=get32(p);g.errors=get32(p);g.spikes=get32(p);
    g.latest_us=get32(p);g.baseline_us=get32(p);g.max_us=get32(p);g.age_ns=ns(get32(p));g.latest_success_age_ns=ns(get32(p));
    s.rollbacks=get32(p);s.max_depth=get32(p);s.catchup_ticks=get32(p);s.replay_ticks=get32(p);
    s.pauses=get32(p);s.pause_ns=ns(get32(p));s.pause_cpu_nearby=get32(p);s.pause_wall_nearby=get32(p);s.pause_no_local_evidence=get32(p);
    for(auto& count:s.pause_reasons)count=get32(p);s.diagnostic_drops=get32(p);
    if(c.rating>PC_HEALTH_RED||n.rating>PC_HEALTH_RED||g.rating>PC_HEALTH_RED)return false;
    s.session_id=get32(p);const uint32_t affected=get32(p);
    if(s.session_id!=quality::session_id||(affected&0xc0000000u))return false;
    for(unsigned i=0;i<5;++i)s.bad_seconds[i]=(affected>>(6*i))&63u;
    if(s.window==PC_HEALTH_LAST_MATCH||s.window==PC_HEALTH_ARCHIVED_MATCH){
        if(!(s.flags&PC_HEALTH_QUALITY_COMPLETED_MATCH)||(s.flags&PC_HEALTH_QUALITY_ACTIVE_MATCH))return false;
        auto* m=quality::entry(quality::key(s.session_id,s.match_id));if(!m)return false;
        m->peer=s;m->peer_received=now?now:1;++quality::generation;return true;
    }
    quality::peer_windows[s.window]=s;quality::peer_stamps[s.window]=now?now:1;return true;
}
