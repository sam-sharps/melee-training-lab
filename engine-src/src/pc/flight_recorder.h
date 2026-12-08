/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_FLIGHT_RECORDER_H
#define PC_FLIGHT_RECORDER_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* UI/lifecycle calls, on the main thread. Init does not write to the disk;
 * the writer owns directory creation, retention, formatting and all I/O. */
void pc_flight_recorder_init(const char* user_path);
void pc_flight_recorder_set_enabled(bool enabled);
bool pc_flight_recorder_enabled(void);
void pc_flight_recorder_status(char* out, size_t capacity);
const char* pc_flight_recorder_directory(void);
void pc_flight_recorder_mark(void);
void pc_flight_recorder_shutdown(void);

/* Game-thread observation only. None of these functions allocate, lock, do
 * file I/O, or affect simulation. All times are monotonic SDL nanoseconds. */
typedef struct PcFlightBoundary {
    uint64_t start_ns, end_ns;
    uint64_t end_queue_ns, pacing_requested_ns, pacing_ns, begin_ns;
    uint64_t events_ns, alarms_ns, callbacks_ns, pace_adjust_ns;
    uint32_t retrace;
    bool suspended;
    uint64_t start_host_ns, start_cpu_ns, end_cpu_ns;
    uint64_t pacing_deadline_ns, pacing_wake_ns;
    uint64_t events_update_ns, events_poll_ns, events_dispatch_ns, events_reconcile_ns;
    uint64_t events_route_ns, events_menu_ns, events_count;
} PcFlightBoundary;
/* Host-wide monotonic time and this thread's consumed CPU time. Zero means
 * unavailable. These observations never alter the game clock or pacing. */
void pc_flight_recorder_clocks(uint64_t* host_ns, uint64_t* cpu_ns);
void pc_flight_recorder_boundary(const PcFlightBoundary* boundary);
/* Bracket pre-input correction service. Its costs belong to the next frame's
 * boundary, not the prior frame's already completed simulation/render work. */
void pc_flight_recorder_idle_begin(void);
void pc_flight_recorder_idle_end(void);
void pc_flight_recorder_context(int32_t frame, int scene, int stage,
                               bool online, bool lockstep, int delay,
                               int ping_ms, int remote_behind, bool editor_transition, int custom_asset);
enum PcFlightWaitReason {
    PC_FLIGHT_WAIT_LOCKSTEP = 1, PC_FLIGHT_WAIT_WINDOW = 2,
    PC_FLIGHT_WAIT_SNAPSHOT = 4, PC_FLIGHT_WAIT_CONFIRM = 8,
    PC_FLIGHT_WAIT_IO = 16
};
void pc_flight_recorder_net_wait(uint64_t ns, unsigned reason);
void pc_flight_recorder_snapshot(uint64_t ns, size_t bytes, bool restore);
void pc_flight_recorder_hash(uint64_t ns);
void pc_flight_recorder_resim(unsigned ticks, uint64_t ns);
void pc_flight_recorder_rollback(unsigned depth);
enum PcFlightCooperativeWaitReason {
    PC_FLIGHT_COOP_PAD_ALARM = 1, PC_FLIGHT_COOP_DISC_POLL = 2
};
void pc_flight_recorder_cooperative_wait(uint64_t requested_ns, uint64_t actual_ns,
                                       unsigned reason);

#ifdef __cplusplus
}
#endif
#endif
