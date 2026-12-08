/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "match_health.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

// Formatting only. The health layer owns ratings and retained history.
namespace quality_ui {
inline const char* window_name(unsigned window) {
    static const char* names[] = {"Current match", "Previous match", "Past minute", "Past 10 minutes", "Past 30 minutes", "Past 5 matches", "All matches"};
    return names[window < std::size(names) ? window : 0];
}
inline const char* rating_name(unsigned rating) {
    static const char* names[] = {"Waiting", "Good", "Warning", "Poor"};
    return names[rating < 4 ? rating : 0];
}
inline std::string ms(uint64_t ns) {
    char value[40]; std::snprintf(value, sizeof(value), "%.1f ms", double(ns) / 1000000.0); return value;
}
inline std::string latency_value(uint32_t us) {
    char value[32];
    if(us<100000) std::snprintf(value,sizeof(value),"%.1f",double(us)/1000.0);
    else std::snprintf(value,sizeof(value),"%.0f",double(us)/1000.0);
    return value;
}
inline std::string duration(uint64_t ns) {
    const auto seconds=ns/1000000000ull;
    char value[48];
    if(seconds>=3600)std::snprintf(value,sizeof(value),"%llu:%02llu:%02llu",seconds/3600,(seconds/60)%60,seconds%60);
    else std::snprintf(value,sizeof(value),"%llu:%02llu",seconds/60,seconds%60);
    return value;
}
struct Line {
    unsigned rating = 0;
    std::string badge = "Waiting", text, detail;
    // Computer: slow frames / worst work / display delays.
    // Peer and Internet: last response / worst response / spike count.
    std::array<std::string,3> values = {"—", "—", "—"};
};
struct View {
    Line local_computer, peer_computer, network, local_google, peer_google;
    std::string coverage, summary, association;
    std::string local_pauses="—",peer_pauses="—",local_rollbacks="—",peer_rollbacks="—";
    std::string pause_duration="—",peer_pause_duration="—",match_detail;
};
inline Line computer(const PcHealthComputerQuality& q, bool available, bool stale) {
    Line line;
    line.rating = available && !stale ? q.rating : 0;
    line.badge = stale ? "Stale" : rating_name(line.rating);
    if (!available || !q.frames) {
        line.detail = "No frame timing in this view yet.";
    } else {
        line.values={std::to_string(q.wall_overruns),ms(q.max_work_ns),std::to_string(q.late_images)};
        line.detail = "Slow frames: " + std::to_string(q.wall_overruns) + ". Display delays: " + std::to_string(q.late_images) + ". ";
        line.detail += q.cpu_samples ? "CPU overruns: " + std::to_string(q.cpu_overruns) + "; worst CPU " + ms(q.max_cpu_ns) + ". " : "CPU timing unavailable. ";
        line.detail += "Worst display gap " + ms(q.max_present_ns) + ". " + std::to_string(q.frames) + " frames observed.";
        if(stale)line.detail += " The last timing update is old.";
    }
    line.text=line.detail;
    return line;
}
inline Line google(const PcHealthQualitySnapshot& snapshot, bool available, bool stale) {
    const auto& q=snapshot.google;
    const bool enabled=snapshot.flags & PC_HEALTH_QUALITY_PROBE_ENABLED;
    Line line;
    line.rating=available && enabled && !stale ? q.rating : 0;
    line.badge=!available ? "Waiting" : !enabled ? "Off" : stale ? "Stale" : rating_name(line.rating);
    if (!available)line.detail="No Internet observations in this view yet.";
    else {
        if(q.successes)line.values={latency_value(q.latest_us),latency_value(q.max_us),std::to_string(q.spikes)};
        else line.values={"—","—",std::to_string(q.spikes)};
        line.detail="Timeouts: " + std::to_string(q.timeouts) + ". Errors: " + std::to_string(q.errors) + ". Replies: " + std::to_string(q.successes) + "/" + std::to_string(q.attempts) + ". ";
        if(q.successes)line.detail+="Baseline " + ms(uint64_t(q.baseline_us)*1000) + "; last success " + std::to_string(q.latest_success_age_ns/1000000000ull) + "s ago. ";
        if(!enabled)line.detail+="Checking is off; retained readings are shown.";
        else if(stale)line.detail+="The last observation is old.";
    }
    line.text=line.detail;
    return line;
}
inline View make(const PcHealthQualitySnapshot& local, const PcHealthQualitySnapshot& peer, bool has_peer, uint64_t peer_age) {
    View view;
    const bool historical=local.window==PC_HEALTH_LAST_MATCH || (local.flags & PC_HEALTH_QUALITY_COMPLETED_MATCH);
    const bool peer_stale=has_peer && !historical && peer_age>10000000000ull;
    const bool local_data=local.flags & PC_HEALTH_QUALITY_HAS_DATA;
    view.local_computer=computer(local.computer,local_data,!historical && local.computer.age_ns>5000000000ull);
    view.peer_computer=computer(peer.computer,has_peer,peer_stale);
    view.local_google=google(local,local_data || local.google.attempts,!historical && local.google.age_ns>5000000000ull);
    view.peer_google=google(peer,has_peer,peer_stale);
    if(has_peer && (peer.flags & PC_HEALTH_QUALITY_PARTIAL)) {
        for(auto* line:{&view.peer_computer,&view.peer_google}) {
            if(!peer_stale && line->badge!="Off" && line->rating<=PC_HEALTH_GREEN) {
                line->rating=PC_HEALTH_UNKNOWN;line->badge="Incomplete";
            }
            line->detail+=" Some friend match summaries have not arrived.";
            line->text=line->detail;
        }
    }
    const auto& n=local.network;
    view.network.rating=n.tracking_overflow ? 0 : n.rating;
    view.network.badge=n.tracking_overflow ? "Incomplete" : rating_name(n.rating);
    if(n.samples)view.network.values={latency_value(n.latest_rtt_us),latency_value(n.max_rtt_us),std::to_string(n.spike_seconds)};
    view.network.detail="Replies over 1 second: " + std::to_string(n.reply_timeouts) + "/" + std::to_string(n.matured_packets) + ". Late replies: " + std::to_string(n.late_replies) + ". ";
    if(n.samples)view.network.detail+="Last reply " + std::to_string(n.latest_reply_age_ns/1000000000ull) + "s ago. Largest spread " + ms(uint64_t(n.max_jitter_us)*1000) + ". ";
    view.network.detail+=std::to_string(n.observed_seconds) + "s observed.";
    if(n.tracking_overflow)view.network.detail+=" Tracking gaps: " + std::to_string(n.tracking_overflow) + ".";
    view.network.text=view.network.detail;
    view.coverage=std::to_string(local.observed_seconds) + "s observed";
    if(local.requested_seconds)view.coverage+=" / " + std::to_string(local.requested_seconds) + "s selected";
    if(has_peer)view.coverage+="; friend " + std::to_string(peer.observed_seconds) + "s";
    if(peer_stale)view.coverage+=" (stale)";
    if(local_data){
        view.local_pauses=std::to_string(local.pauses);view.local_rollbacks=std::to_string(local.rollbacks);view.pause_duration=ms(local.pause_ns);
    }
    if(has_peer){
        view.peer_pauses=std::to_string(peer.pauses);view.peer_rollbacks=std::to_string(peer.rollbacks);view.peer_pause_duration=ms(peer.pause_ns);
    }
    if(local.flags & PC_HEALTH_QUALITY_PAUSED)view.summary="Paused";
    else if(!local_data)view.summary="Waiting";
    else if(local.diagnostic_drops || n.tracking_overflow)view.summary="Incomplete data";
    else view.summary=local.pauses ? std::to_string(local.pauses) + (local.pauses==1 ? " pause" : " pauses") : "No pauses";
    view.association="CPU work near " + std::to_string(local.pause_cpu_nearby) + " pauses; other local waits near " + std::to_string(local.pause_wall_nearby) + "; no local timing evidence for " + std::to_string(local.pause_no_local_evidence) + ".";
    view.match_detail="You: " + view.pause_duration + " paused; max rollback " + std::to_string(local.max_depth) + " frames; " + std::to_string(local.catchup_ticks) + " catch-up ticks. ";
    if(has_peer)view.match_detail+="Friend: " + view.peer_pause_duration + " paused; max rollback " + std::to_string(peer.max_depth) + " frames; " + std::to_string(peer.catchup_ticks) + " catch-up ticks. ";
    view.match_detail+=view.association;
    if(local.diagnostic_drops)view.match_detail+=" Missing diagnostics: " + std::to_string(local.diagnostic_drops) + ".";
    return view;
}
} // namespace quality_ui
