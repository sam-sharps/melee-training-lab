/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_MATCH_HEALTH_H
#define PC_MATCH_HEALTH_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum PcMatchPauseReason {
    PC_MATCH_PAUSE_WINDOW = 1, PC_MATCH_PAUSE_INPUT_GAP = 2,
    PC_MATCH_PAUSE_HISTORY_OVERFLOW = 3, PC_MATCH_PAUSE_SNAPSHOT = 4,
    PC_MATCH_PAUSE_OTHER = 5, PC_MATCH_PAUSE_CLOCK = 6,
    PC_MATCH_PAUSE_SNAPSHOT_LOST = 7
};
enum PcMatchHealthFlags {
    PC_MATCH_HEALTH_ACTIVE = 1, PC_MATCH_HEALTH_PAUSED = 2,
    PC_MATCH_HEALTH_PROBE_ENABLED = 4, PC_MATCH_HEALTH_HAS_MATCH = 8,
    PC_MATCH_HEALTH_REPORT_FAILED = 16
};
typedef struct PcMatchHealthSnapshot {
    uint32_t match_id, flags, pause_reason;
    uint64_t pauses, rollbacks, max_depth, replay_ticks, catchup_ticks;
    uint64_t late_images, missed_slots, cpu_overruns, wall_overruns;
    uint64_t input_gaps, history_overflows, diagnostic_drops;
    uint64_t probe_attempts, probe_successes, probe_timeouts, probe_errors, probe_spikes;
    uint32_t probe_last_us, probe_baseline_us, probe_max_us;
    uint64_t pause_ns, max_pause_ns, max_work_ns, max_cpu_ns, max_present_ns;
    uint64_t work_frames, presented_frames, probe_age_ns;
} PcMatchHealthSnapshot;

/* Match lifetime is independent of the periodic network statistics. Call only
 * for a new match, not rollback, editor resume or periodic statistics reset.
 * Times use SDL_GetTicksNS. Event hooks are bounded and perform no I/O. */
void pc_match_health_init(const char* user_path);
void pc_match_health_shutdown(void);
void pc_match_health_begin(int32_t first_frame, uint64_t now_ns);
void pc_match_health_end(uint64_t now_ns);
void pc_match_health_pause_begin(unsigned reason, uint64_t now_ns);
void pc_match_health_pause_end(uint64_t now_ns);
void pc_match_health_rollback(unsigned depth);
void pc_match_health_replay(unsigned ticks);
void pc_match_health_catchup(unsigned ticks);
void pc_match_health_input_gap(bool overflow);
/* Exclude intentional pacing and network waits from work_wall_ns. A CPU
 * value of zero is unavailable, not evidence that the CPU met its deadline. */
void pc_match_health_frame(uint64_t work_wall_ns, uint64_t work_cpu_ns);
/* CPU Present-return cadence only, not physical screen scanout. Gaps over
 * 16.667+1 ms count as late; missed_slots is a rounded 60 Hz estimate. */
void pc_match_health_presentation(uint64_t interval_ns);
/* Renderer hook with pause/match epoch suppression of the first interval. */
void pc_match_health_present_at(uint64_t present_ns);
void pc_match_health_diagnostic_drop(unsigned count);
void pc_match_health_get(PcMatchHealthSnapshot* out);
bool pc_match_health_active(void);
uint32_t pc_match_health_id(void);
bool pc_match_health_peer(PcMatchHealthSnapshot* out, uint64_t* age_ns);
void pc_match_health_clear_peer(void);

/* Advisory telemetry, never an input to gameplay decisions. Little-endian,
 * versioned fixed schema. Integers saturate on encode. No native struct memcpy. */
#define PC_MATCH_HEALTH_WIRE_SIZE 160u
size_t pc_match_health_encode(uint8_t* out, size_t capacity);
bool pc_match_health_receive(const uint8_t* data, size_t length, uint64_t now_ns);
void pc_match_health_set_probe(bool enabled);
bool pc_match_health_probe_enabled(void);
const char* pc_match_health_pause_name(unsigned reason);


/* Connection quality is advisory. Time history uses 1,801 one-second buckets.
 * Twenty completed matches retain individual detail; older completed matches
 * contribute to the all-matches aggregate for this application session. */
enum PcHealthQualityWindow {
    PC_HEALTH_CURRENT_MATCH = 0, PC_HEALTH_LAST_MATCH = 1,
    PC_HEALTH_LAST_60S = 2, PC_HEALTH_LAST_600S = 3,
    PC_HEALTH_LAST_1800S = 4, PC_HEALTH_LAST_5_MATCHES = 5,
    PC_HEALTH_ALL_MATCHES = 6, PC_HEALTH_WINDOW_COUNT = 7,
    PC_HEALTH_ARCHIVED_MATCH = 7
};
enum PcHealthRating {
    PC_HEALTH_UNKNOWN = 0, PC_HEALTH_GREEN = 1,
    PC_HEALTH_YELLOW = 2, PC_HEALTH_RED = 3
};
enum PcHealthQualityFlags {
    PC_HEALTH_QUALITY_HAS_DATA = 1, PC_HEALTH_QUALITY_ACTIVE_MATCH = 2,
    PC_HEALTH_QUALITY_PROBE_ENABLED = 4, PC_HEALTH_QUALITY_CONNECTED = 8,
    PC_HEALTH_QUALITY_COMPLETED_MATCH = 16, PC_HEALTH_QUALITY_PAUSED = 32,
    PC_HEALTH_QUALITY_PARTIAL = 64
};
typedef struct PcHealthComputerQuality {
    uint32_t rating, observed_seconds;
    uint64_t frames, cpu_samples, cpu_overruns, wall_overruns, late_images;
    uint64_t max_work_ns, max_cpu_ns, max_present_ns, age_ns;
} PcHealthComputerQuality;
typedef struct PcHealthNetworkQuality {
    uint32_t rating, observed_seconds;
    uint64_t samples, spike_seconds, reply_timeouts, matured_packets;
    uint64_t late_replies, tracking_overflow;
    uint32_t latest_rtt_us, min_rtt_us, max_rtt_us, max_jitter_us;
    uint64_t age_ns, latest_reply_age_ns;
} PcHealthNetworkQuality;
typedef struct PcHealthGoogleQuality {
    uint32_t rating, observed_seconds;
    uint64_t attempts, successes, timeouts, errors, spikes;
    uint32_t latest_us, baseline_us, max_us;
    uint64_t age_ns, latest_success_age_ns;
} PcHealthGoogleQuality;
typedef struct PcHealthQualitySnapshot {
    uint32_t window, flags, match_id, requested_seconds, observed_seconds;
    PcHealthComputerQuality computer;
    PcHealthNetworkQuality network;
    PcHealthGoogleQuality google;
    uint64_t rollbacks, max_depth, catchup_ticks, replay_ticks;
    uint64_t pauses, pause_ns, pause_cpu_nearby, pause_wall_nearby, pause_no_local_evidence;
    uint64_t pause_reasons[8], diagnostic_drops;
    uint32_t session_id;
    /* Seconds affected: CPU, wall/presentation, peer spikes, high RTT, Internet. */
    uint32_t bad_seconds[5];
} PcHealthQualitySnapshot;
/* These are transport observations, not claims of gameplay packet loss.
 * Cohorts mature one second after transmission; timeouts mean no ACK by then.
 * Call on the game thread with original interval timestamps. */
typedef struct PcHealthNetworkSample {
    uint64_t begin_ns, end_ns, rtt_sum_us;
    uint32_t connected, rtt_count, rtt_latest_us, rtt_min_us, rtt_max_us;
    uint32_t matured_packets, reply_timeouts, late_replies, tracking_overflow;
} PcHealthNetworkSample;
void pc_match_health_network(const PcHealthNetworkSample* sample);
/* Wall work must exclude intentional pacing and known network waits. Accept
 * completed intervals even while paused, to correlate an earlier pause with
 * nearby local work. Correlation is not a claim of cause. Main-thread only. */
void pc_match_health_work_interval(uint64_t begin_ns, uint64_t end_ns,
                                  uint64_t work_wall_ns, uint64_t work_cpu_ns);
/* Main-thread only. These query at most 1,801 buckets; never call per frame.
 * Last-match ratings are historical; live/rolling ratings become unknown when
 * stale or disabled while their maxima/counts remain available. */
void pc_match_health_quality(unsigned window, PcHealthQualitySnapshot* out);
bool pc_match_health_quality_peer(unsigned window, PcHealthQualitySnapshot* out, uint64_t* age_ns);
#define PC_MATCH_HEALTH_QUALITY_WIRE_SIZE 252u
#define PC_HEALTH_MATCH_HISTORY_CAPACITY 20u
typedef struct PcHealthMatchInfo {
    uint64_t key;
    uint32_t session_id, match_id, completed, match_count, peer_match_count;
    uint64_t duration_ns;
    int32_t stage_id, fighter_ids[2];
    char stage_name[96], fighter_names[2][32];
} PcHealthMatchInfo;
/* Game-thread only. Session is the authenticated shared netplay session nonce.
 * Strings are copied at match start, never retained as runtime pointers. */
void pc_match_health_set_session(uint32_t session_id);
void pc_match_health_set_metadata(int32_t stage_id, const char* stage_name,
    int32_t fighter0, const char* fighter0_name, int32_t fighter1, const char* fighter1_name);
unsigned pc_match_health_history_count(void);
bool pc_match_health_history_info(unsigned newest_index, PcHealthMatchInfo* out);
bool pc_match_health_current_info(PcHealthMatchInfo* out);
void pc_match_health_selection_info(unsigned window, PcHealthMatchInfo* out);
bool pc_match_health_history_get(uint64_t key, PcHealthQualitySnapshot* local,
    PcHealthQualitySnapshot* friend_snapshot, uint64_t* friend_age_ns);
size_t pc_match_health_history_encode(unsigned newest_index, uint8_t* out, size_t capacity);
size_t pc_match_health_quality_encode(unsigned window, uint8_t* out, size_t capacity);
bool pc_match_health_quality_receive(const uint8_t* data, size_t length, uint64_t now_ns);

#ifdef __cplusplus
}
#endif
#endif
