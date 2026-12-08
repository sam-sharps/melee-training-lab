/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "pc/flight_recorder.h"
#include "pc/flight_ring.hpp"
#include "pc/stage_builder_config.h"
#include "pc/async_log.h"
#include "pc/net.h"
#include "pc/match_health.h"
#include <aurora/aurora.h>
#include <SDL3/SDL_timer.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <charconv>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <stdexcept>
#include <thread>
#include <time.h>
#include <vector>
#ifdef _WIN32
#include <process.h>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <signal.h>
#include <unistd.h>
#endif
extern "C" const char* pc_app_version(void);
extern "C" const char* pc_app_rev(void);

namespace {
/* Numeric CSV avoids serialization and string allocation on either producer.
 * Game and render rows join on frame_id. Pipeline counters are cumulative
 * process totals; their deltas bound work between render samples, not GPU time.
 * Flags: online1, lockstep2, suspended4, editor-or-transition8.
 * Kind: game1, render2, marker3. */
enum Field : size_t {
    Kind, Stamp, FrameId, SimFrame, Scene, Stage, Flags, Interval, Work, EndQueue,
    PaceRequest, PaceActual, PaceOvershoot, Begin, Events, Alarms, Callbacks,
    PaceAdjust, NetWait, NetReasons, ResimTicks, Take, Restore, SnapshotBytes,
    Hash, RollbackDepth, Ping, Delay, RemoteBehind, FrameSlot, Staging, RenderQueue,
    Acquire, Submit, PresentCall, PresentInterval, InputToPresent, CpuSlots,
    Presented, PipelinePending, PipelineConfigs, PipelinesBuilt, PipelineMisses,
    PipelineWait, PipelineWarmup, Dropped, ResimNs, LogDropped, CustomAsset,
    CooperativeWait, CooperativeRequest, CooperativeOvershoot, CooperativeCount,
    CooperativeReason, IdleCorrection, IdleResimTicks, IdleResimNs, IdleNetWait,
    HostStamp, WorkCpu, BoundaryCpu, PaceDeadline, PaceWake, PaceLate,
    EventUpdate, EventPoll, EventDispatch, EventReconcile, EventRoute, EventMenu, EventCount, FieldCount
};
constexpr const char* Columns =
    "kind,stamp_ns,frame_id,sim_frame,scene,stage,flags,interval_ns,work_ns,end_queue_ns,"
    "pacing_requested_ns,pacing_ns,pacing_overshoot_ns,begin_ns,events_ns,alarms_ns,callbacks_ns,"
    "pace_adjust_ns,net_wait_ns,net_wait_reasons,resim_ticks,snapshot_take_ns,snapshot_restore_ns,"
    "snapshot_bytes,hash_ns,rollback_depth,ping_ms,input_delay,remote_behind,frame_slot_wait_ns,"
    "staging_wait_ns,render_queue_ns,acquire_ns,submit_ns,present_call_ns,present_interval_ns,"
    "input_to_present_ns,cpu_slots,presented,pipeline_pending,pipeline_configs_total,"
    "pipelines_built_total,pipeline_misses_total,pipeline_wait_ns_total,pipeline_warmup_ns_total,queue_dropped,resim_ns,log_dropped,custom_asset,"
    "cooperative_wait_ns,cooperative_requested_ns,cooperative_overshoot_ns,cooperative_wait_count,cooperative_wait_reason,"
    "idle_correction_ns,idle_resim_ticks,idle_resim_ns,idle_net_wait_ns,"
    "host_stamp_ns,work_cpu_ns,boundary_cpu_ns,pacing_deadline_ns,pacing_wake_ns,pacing_late_ns,"
    "events_update_ns,events_poll_ns,events_dispatch_ns,events_reconcile_ns,events_route_ns,events_menu_ns,events_count\n";
struct Row { int64_t f[FieldCount]{}; };
constexpr size_t QueueCapacity = 4096;
#ifndef PC_FLIGHT_TEST_FILE_LIMIT
#define PC_FLIGHT_TEST_FILE_LIMIT (32 * 1024 * 1024)
#endif
constexpr uint64_t FileLimit = PC_FLIGHT_TEST_FILE_LIMIT;
constexpr size_t FileCount = 4;
pc::flight::Ring<Row, QueueCapacity> game_queue;
pc::flight::Ring<Row, QueueCapacity> render_queue;
std::atomic<bool> enabled{false}, stop{false}, failed{false};
std::atomic<uint64_t> rows_written{0};
std::atomic<unsigned> generation{0};
std::thread writer;
std::string directory;
std::string version, revision;
char iso_sha1[41]{}, data_sha1[41]{};
uint64_t iso_bytes = 0;
bool initialized = false;
int override_enabled = -1;
Row current;
Row idle;
bool idle_active = false;
uint64_t idle_start = 0;
uint64_t current_start = 0, current_work_start = 0;
uint32_t current_health_match = 0;
uint64_t current_boundary_work = 0;
uint64_t current_work_cpu = 0;
uint64_t last_present = 0; // render producer only
unsigned render_generation = 0;

uint64_t span(uint64_t begin, uint64_t end) noexcept {
    return begin && end >= begin ? end - begin : 0;
}
uint64_t dropped() noexcept { return game_queue.dropped() + render_queue.dropped(); }
Row& observation() noexcept { return idle_active ? idle : current; }

void receive_render(const AuroraFrameTiming* t) {
    if (t->presented) pc_match_health_present_at(t->present_end_ns);
    if (!enabled.load(std::memory_order_relaxed)) return;
    const auto active_generation = generation.load(std::memory_order_acquire);
    if (render_generation != active_generation) {
        render_generation = active_generation;
        last_present = 0;
    }
    Row r;
    r.f[Kind] = 2; r.f[Stamp] = t->completed_ns; r.f[FrameId] = t->frame_id;
    r.f[SimFrame] = t->context.sim_frame; r.f[Scene] = t->context.scene;
    r.f[Stage] = t->context.stage; r.f[Flags] = t->context.flags;
    r.f[CustomAsset] = t->context.custom_asset;
    r.f[FrameSlot] = t->frame_slot_wait_ns; r.f[Staging] = t->staging_wait_ns;
    r.f[RenderQueue] = span(t->end_queued_ns, t->worker_start_ns);
    r.f[Acquire] = span(t->acquire_start_ns, t->acquire_end_ns);
    r.f[Submit] = span(t->submit_start_ns, t->submit_end_ns);
    r.f[PresentCall] = span(t->present_start_ns, t->present_end_ns);
    if (t->presented) {
        r.f[PresentInterval] = span(last_present, t->present_end_ns);
        r.f[InputToPresent] = span(t->input_ns, t->present_end_ns);
        last_present = t->present_end_ns;
    }
    r.f[CpuSlots] = t->occupied_cpu_slots; r.f[Presented] = t->presented;
    r.f[PipelinePending] = t->pipeline_pending;
    r.f[PipelineConfigs] = t->pipeline_configs_total;
    r.f[PipelinesBuilt] = t->pipelines_built_total;
    r.f[PipelineMisses] = t->pipeline_misses_total;
    r.f[PipelineWait] = t->pipeline_wait_ns_total;
    r.f[PipelineWarmup] = t->pipeline_warmup_ns_total;
    r.f[Dropped] = dropped();
    r.f[LogDropped] = pc_async_log_dropped();
    if (!render_queue.push(r)) pc_match_health_diagnostic_drop(1);
}

int recognized_pid(const std::filesystem::path& path) {
    const auto name = path.filename().string();
    if (name.size() < 39 || name.compare(0, 7, "flight-") != 0 || path.extension() != ".csv") return -1;
    const auto first = name.find('-', 7), second = name.find('-', first + 1);
    if (first != 26 || second == std::string::npos || second + 11 != name.size()) return -1;
    const auto digits = [&](size_t begin, size_t end) {
        return begin < end && std::all_of(name.begin() + begin, name.begin() + end,
                                         [](char c) { return c >= '0' && c <= '9'; });
    };
    if (!digits(7, first) || !digits(first + 1, second) || !digits(second + 1, name.size() - 4)) return -1;
    int pid = -1;
    const auto parsed = std::from_chars(name.data() + first + 1, name.data() + second, pid);
    return parsed.ec == std::errc{} && parsed.ptr == name.data() + second && pid > 0 ? pid : -1;
}
bool other_process_alive(int pid) {
#ifdef _WIN32
    if (pid == _getpid()) return false;
    HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (!handle) return GetLastError() == ERROR_ACCESS_DENIED;
    DWORD exit_code = STILL_ACTIVE;
    const bool live = !GetExitCodeProcess(handle, &exit_code) || exit_code == STILL_ACTIVE;
    CloseHandle(handle);
    return live;
#else
    if (pid == getpid()) return false;
    return kill(pid, 0) == 0 || errno == EPERM;
#endif
}
void retain_files(const std::filesystem::path& root) {
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(root))
        if (!e.is_symlink() && e.is_regular_file() && recognized_pid(e.path()) > 0) files.push_back(e.path());
    std::sort(files.begin(), files.end());
    while (files.size() >= FileCount) {
        auto removable = std::find_if(files.begin(), files.end(), [](const auto& path) {
            return !other_process_alive(recognized_pid(path));
        });
        if (removable == files.end()) throw std::runtime_error("diagnostic quota used by other active processes");
        std::filesystem::remove(*removable);
        files.erase(removable);
    }
}

void write_loop() noexcept {
    FILE* file = nullptr;
    try {
        const auto root = std::filesystem::path(std::u8string(
            reinterpret_cast<const char8_t*>(directory.data()), directory.size()));
        std::filesystem::create_directories(root);
        if (std::filesystem::is_symlink(root)) throw std::runtime_error("diagnostic directory is a link");
        const auto launch = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        unsigned sequence = 0;
        uint64_t bytes = 0;
        char output_buffer[64 * 1024];
        auto open_segment = [&] {
            if (file) { if (std::fclose(file)) { file = nullptr; throw std::runtime_error("close"); } file = nullptr; }
            retain_files(root);
#ifdef _WIN32
            const int pid = _getpid();
#else
            const int pid = getpid();
#endif
            char name[128];
            std::snprintf(name, sizeof name, "flight-%lld-%d-%06u.csv", (long long)launch, pid, sequence++);
            const auto path = root / name;
#ifdef _WIN32
            file = _wfopen(path.c_str(), L"wx");
#else
            file = std::fopen(path.c_str(), "wx");
#endif
            if (!file) throw std::runtime_error("open");
            std::setvbuf(file, output_buffer, _IOFBF, sizeof output_buffer);
            std::fprintf(file, "# native-melee-flight,v1,clock=SDL_GetTicksNS,cpu_timestamps_only,"
                "kinds=game:1/render:2/marker:3,flags=online:1/lockstep:2/suspended:4/editor_or_transition:8\n");
            std::fprintf(file, "# compiled=%s %s,frame_budget_ns=16666666,"
                "gpu_completion_and_physical_display_latency=not_measured\n", __DATE__, __TIME__);
            std::fprintf(file, "# version=%s,revision=%s,protocol=%d,iso_bytes=%llu,iso_sha1=%s,data_sha1=%s\n",
                         version.c_str(), revision.c_str(), PC_NET_PROTO_VERSION,
                         (unsigned long long)iso_bytes, iso_sha1, data_sha1);
            std::fputs(Columns, file);
            bytes = 512;
        };
        open_segment();
        Row game, render;
        bool have_game = false, have_render = false;
        auto last_flush = std::chrono::steady_clock::now();
        for (;;) {
            if (!have_game) have_game = game_queue.pop(game);
            if (!have_render) have_render = render_queue.pop(render);
            if (!have_game && !have_render) {
                if (stop.load(std::memory_order_acquire)) break;
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
            } else {
                // Best available monotonic order; a later producer may enqueue
                // an earlier timestamp. Consumers sort by stamp_ns/frame_id.
                const bool use_game = have_game && (!have_render || game.f[Stamp] <= render.f[Stamp]);
                const Row& r = use_game ? game : render;
                if (bytes >= FileLimit) open_segment();
                for (size_t i = 0; i < FieldCount; ++i) {
                    const int count = std::fprintf(file, i ? ",%lld" : "%lld", (long long)r.f[i]);
                    if (count < 0) throw std::runtime_error("write");
                    bytes += count;
                }
                if (std::fputc('\n', file) == EOF) throw std::runtime_error("write");
                ++bytes; rows_written.fetch_add(1, std::memory_order_relaxed);
                if (use_game) have_game = false; else have_render = false;
            }
            const auto now = std::chrono::steady_clock::now();
            if (now - last_flush >= std::chrono::seconds(1)) {
                if (std::fflush(file)) throw std::runtime_error("flush");
                last_flush = now;
            }
        }
        std::fprintf(file, "# stopped,queue_dropped=%llu,rows_written=%llu\n",
                     (unsigned long long)dropped(), (unsigned long long)rows_written.load());
        if (std::fclose(file)) { file = nullptr; throw std::runtime_error("close"); }
        file = nullptr;
    } catch (...) {
        failed.store(true, std::memory_order_release);
        enabled.store(false, std::memory_order_release);
        if (file) std::fclose(file);
    }
}
} // namespace

extern "C" void pc_flight_recorder_init(const char* user_path) {
    if (initialized || !user_path || !*user_path) return;
    directory = user_path;
    if (directory.back() != '/' && directory.back() != '\\') directory += '/';
    directory += "diagnostics";
    version = pc_app_version(); revision = pc_app_rev();
    uint8_t iso[20]{}, data[20]{};
    iso_bytes = pc_builder_expected_iso(iso);
    pc_builder_config_digest(data);
    static constexpr char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < 20; ++i) {
        iso_sha1[i * 2] = hex[iso[i] >> 4]; iso_sha1[i * 2 + 1] = hex[iso[i] & 15];
        data_sha1[i * 2] = hex[data[i] >> 4]; data_sha1[i * 2 + 1] = hex[data[i] & 15];
    }
    const char* value = std::getenv("MELEE_FLIGHT_RECORDER");
    if (value && *value && value[1] == '\0' && (*value == '0' || *value == '1')) override_enabled = *value - '0';
    initialized = true;
}
extern "C" void pc_flight_recorder_set_enabled(bool want) {
    if (!initialized) return;
    if (override_enabled >= 0) want = override_enabled != 0;
    if (failed.load(std::memory_order_acquire)) want = false;
    enabled.store(want, std::memory_order_release);
    generation.fetch_add(1, std::memory_order_release);
    if (want && !writer.joinable()) {
        try { writer = std::thread(write_loop); }
        catch (...) { failed.store(true); enabled.store(false); }
    }
    // Match health remains available when recording is off or its disk fails.
    aurora_set_frame_timing_sink(receive_render);
    current = {}; idle = {}; idle_active = false; idle_start = 0;
    current_start = current_work_start = 0;
}
extern "C" bool pc_flight_recorder_enabled(void) { return enabled.load(std::memory_order_relaxed); }
extern "C" const char* pc_flight_recorder_directory(void) { return directory.c_str(); }
extern "C" void pc_flight_recorder_status(char* out, size_t capacity) {
    if (!out || !capacity) return;
    std::snprintf(out, capacity, "%s%s | %llu records | %llu dropped",
        failed.load() ? "Recording unavailable (file error)" : enabled.load() ? "Recording" : "Off",
        override_enabled >= 0 ? " (environment override)" : "",
        (unsigned long long)rows_written.load(), (unsigned long long)dropped());
}
extern "C" void pc_flight_recorder_mark(void) {
    if (!pc_flight_recorder_enabled()) return;
    Row r = current; r.f[Kind] = 3; r.f[Stamp] = SDL_GetTicksNS(); r.f[Dropped] = dropped();
    game_queue.push(r);
}
extern "C" void pc_flight_recorder_shutdown(void) {
    enabled.store(false, std::memory_order_release);
    aurora_set_frame_timing_sink(nullptr);
    stop.store(true, std::memory_order_release);
    if (writer.joinable()) writer.join();
    pc_match_health_shutdown();
}

extern "C" void pc_flight_recorder_clocks(uint64_t* host_ns, uint64_t* cpu_ns) {
    *host_ns = *cpu_ns = 0;
#ifdef _WIN32
    LARGE_INTEGER counter, frequency;
    if (QueryPerformanceCounter(&counter) && QueryPerformanceFrequency(&frequency) && frequency.QuadPart > 0) {
        const uint64_t ticks = counter.QuadPart, rate = frequency.QuadPart;
        *host_ns = (ticks / rate) * 1000000000ull + (ticks % rate) * 1000000000ull / rate;
    }
    FILETIME creation, exit_time, kernel, user;
    if (GetThreadTimes(GetCurrentThread(), &creation, &exit_time, &kernel, &user)) {
        const uint64_t k = (uint64_t(kernel.dwHighDateTime) << 32) | kernel.dwLowDateTime;
        const uint64_t u = (uint64_t(user.dwHighDateTime) << 32) | user.dwLowDateTime;
        *cpu_ns = (k + u) * 100ull;
    }
#elif defined(CLOCK_MONOTONIC) && defined(CLOCK_THREAD_CPUTIME_ID)
    timespec time;
    if (clock_gettime(CLOCK_MONOTONIC, &time) == 0)
        *host_ns = uint64_t(time.tv_sec) * 1000000000ull + time.tv_nsec;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &time) == 0)
        *cpu_ns = uint64_t(time.tv_sec) * 1000000000ull + time.tv_nsec;
#endif
}

extern "C" void pc_flight_recorder_boundary(const PcFlightBoundary* b) {
    const bool recording = pc_flight_recorder_enabled();
    if (!recording && !pc_match_health_active()) return;
    if (current_start) {
        current.f[Stamp] = b->start_ns;
        current.f[Interval] = span(current_start, b->start_ns);
        current.f[Work] = span(current_work_start, b->start_ns);
        current.f[HostStamp] = b->start_host_ns;
        current.f[WorkCpu] = current_work_cpu && b->start_cpu_ns >= current_work_cpu
            ? static_cast<int64_t>(b->start_cpu_ns - current_work_cpu) : -1;
        current.f[EndQueue] = b->end_queue_ns;
        current.f[Dropped] = dropped();
        current.f[LogDropped] = pc_async_log_dropped();
        // Count the complete main-thread frame, including boundary input,
        // events, replay and render-slot work. Intentional pacing and known
        // network waits do not diagnose a local work deadline failure.
        const uint64_t wall = uint64_t(current.f[Work]) + current_boundary_work;
        const uint64_t wait = uint64_t(current.f[NetWait]);
        const uint64_t cpu = current.f[WorkCpu] >= 0 && current.f[BoundaryCpu] >= 0
            ? uint64_t(current.f[WorkCpu] + current.f[BoundaryCpu]) : 0;
        if (current_health_match == pc_match_health_id()) {
            pc_match_health_frame(wall > wait ? wall-wait : 0, cpu);
            // A pause can start before this frame is completed. Preserve its
            // measured work interval so the diagnostic history can correlate
            // a nearby local overrun without calling the deliberate wait work.
            pc_match_health_work_interval(current_start, b->start_ns,
                wall > wait ? wall-wait : 0, cpu);
        }
        if (recording && !game_queue.push(current)) pc_match_health_diagnostic_drop(1);
    }
    current = idle;
    current.f[IdleResimTicks] = idle.f[ResimTicks];
    current.f[IdleResimNs] = idle.f[ResimNs];
    current.f[IdleNetWait] = idle.f[NetWait];
    idle = {};
    current.f[Kind] = 1; current.f[FrameId] = aurora_recording_frame_id();
    current.f[SimFrame] = current.f[Scene] = current.f[Stage] = current.f[CustomAsset] = -1;
    current.f[Flags] = b->suspended ? 4 : 0;
    current.f[PaceRequest] = b->pacing_requested_ns; current.f[PaceActual] = b->pacing_ns;
    current.f[PaceOvershoot] = b->pacing_ns > b->pacing_requested_ns ? b->pacing_ns - b->pacing_requested_ns : 0;
    current.f[Begin] = b->begin_ns; current.f[Events] = b->events_ns;
    current.f[EventUpdate] = b->events_update_ns; current.f[EventPoll] = b->events_poll_ns;
    current.f[EventDispatch] = b->events_dispatch_ns; current.f[EventReconcile] = b->events_reconcile_ns;
    current.f[EventRoute] = b->events_route_ns; current.f[EventMenu] = b->events_menu_ns;
    current.f[EventCount] = b->events_count;
    current.f[Alarms] = b->alarms_ns; current.f[Callbacks] = b->callbacks_ns;
    current.f[PaceAdjust] = b->pace_adjust_ns;
    current.f[BoundaryCpu] = b->start_cpu_ns && b->end_cpu_ns >= b->start_cpu_ns
        ? static_cast<int64_t>(b->end_cpu_ns - b->start_cpu_ns) : -1;
    current.f[PaceDeadline] = b->pacing_deadline_ns;
    current.f[PaceWake] = b->pacing_wake_ns;
    current.f[PaceLate] = b->pacing_deadline_ns && b->pacing_wake_ns > b->pacing_deadline_ns
        ? b->pacing_wake_ns - b->pacing_deadline_ns : 0;
    const uint64_t boundary = span(b->start_ns, b->end_ns);
    current_boundary_work = boundary > b->pacing_ns ? boundary-b->pacing_ns : 0;
    current_health_match = pc_match_health_id();
    current_start = b->start_ns; current_work_start = b->end_ns;
    current_work_cpu = b->end_cpu_ns;
}
extern "C" void pc_flight_recorder_idle_begin(void) {
    if (!pc_flight_recorder_enabled() && !pc_match_health_active()) return;
    idle_active = true;
    idle_start = SDL_GetTicksNS();
}
extern "C" void pc_flight_recorder_idle_end(void) {
    if (!idle_active) return;
    idle.f[IdleCorrection] += span(idle_start, SDL_GetTicksNS());
    idle_active = false;
    idle_start = 0;
}
extern "C" void pc_flight_recorder_context(int32_t frame, int scene, int stage, bool online,
                                           bool lockstep, int delay, int ping, int behind, bool editing, int custom_asset) {
    if (!pc_flight_recorder_enabled() && !pc_match_health_active()) return;
    current.f[SimFrame] = frame; current.f[Scene] = scene; current.f[Stage] = stage;
    current.f[CustomAsset] = custom_asset;
    current.f[Flags] = (current.f[Flags] & 4) | (online ? 1 : 0) | (lockstep ? 2 : 0) | (editing ? 8 : 0);
    current.f[Delay] = delay; current.f[Ping] = ping; current.f[RemoteBehind] = behind;
    aurora_set_frame_context(AuroraFrameContext{frame, scene, stage, (uint32_t)current.f[Flags], custom_asset});
}
extern "C" void pc_flight_recorder_net_wait(uint64_t ns, unsigned reason) {
    if (!pc_flight_recorder_enabled() && !pc_match_health_active()) return;
    Row& row = observation();
    row.f[NetWait] += ns; row.f[NetReasons] |= reason;
}
extern "C" void pc_flight_recorder_snapshot(uint64_t ns, size_t bytes, bool restore) {
    if (!pc_flight_recorder_enabled()) return;
    Row& row = observation();
    row.f[restore ? Restore : Take] += ns; row.f[SnapshotBytes] += bytes;
}
extern "C" void pc_flight_recorder_hash(uint64_t ns) { if (pc_flight_recorder_enabled()) observation().f[Hash] += ns; }
extern "C" void pc_flight_recorder_resim(unsigned ticks, uint64_t ns) {
    if (pc_flight_recorder_enabled()) { Row& row = observation(); row.f[ResimTicks] += ticks; row.f[ResimNs] += ns; }
}
extern "C" void pc_flight_recorder_rollback(unsigned depth) {
    if (pc_flight_recorder_enabled()) { Row& row = observation(); row.f[RollbackDepth] = std::max<int64_t>(row.f[RollbackDepth], depth); }
}
extern "C" void pc_flight_recorder_cooperative_wait(uint64_t requested, uint64_t actual, unsigned reason) {
    if (!pc_flight_recorder_enabled()) return;
    Row& row = observation();
    row.f[CooperativeWait] += actual;
    row.f[CooperativeRequest] += requested;
    if (actual > requested) row.f[CooperativeOvershoot] += actual - requested;
    ++row.f[CooperativeCount];
    row.f[CooperativeReason] |= reason;
}
