/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_INPUT_HISTORY_H
#define PC_INPUT_HISTORY_H
#include <stdint.h>
#include <stdbool.h>
#include <dolphin/pad.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PC_INPUT_HISTORY_OK = 0,
    PC_INPUT_HISTORY_EMPTY,
    PC_INPUT_HISTORY_EXPIRED,
    PC_INPUT_HISTORY_CAPTURE_GAP
} PcInputHistoryResult;
typedef enum {
    PC_INPUT_SOURCE_GAMEPAD,
    PC_INPUT_SOURCE_KEYBOARD,
    PC_INPUT_SOURCE_FIFO,
    PC_INPUT_SOURCE_GC,
    PC_INPUT_SOURCE_GATE,
    PC_INPUT_SOURCE_COUNT
} PcInputHistorySource;
typedef struct {
    uint64_t samples, reads, expired, gaps, missing, overwritten;
    uint64_t newest_ns, oldest_ns;
} PcInputHistoryStats;

/* All times use SDL_GetTicksNS's monotonic domain. They describe native
 * capture/event time, not a promise about the controller's physical clock.
 * Sources write fixed-size records; reads never consume or stretch a press. */
void pc_input_history_record(PcInputHistorySource source, uint64_t timestamp_ns,
                             const PADStatus pads[4], unsigned present_mask);
/* Mapped SDL controls before integer conversion/trigger emulation. Keeping
 * these values preserves PADRead's sum/clamp behavior with virtual inputs. */
void pc_input_history_record_gamepad(uint64_t timestamp_ns, const PADStatus pads[4],
                                    unsigned present_mask, const float axes[4][6],
                                    unsigned haybox_mask);
/* PADBlockInput transitions apply at their historical deadline, including
 * F1 menu navigation. Physical producers continue capturing underneath. */
void pc_input_history_set_blocked(uint64_t timestamp_ns, bool blocked);
void pc_input_history_heartbeat(PcInputHistorySource source, uint64_t timestamp_ns);
void pc_input_history_note_gap(uint64_t start_ns, uint64_t end_ns);
PcInputHistoryResult pc_input_history_read(uint64_t deadline_ns, PADStatus out[4]);
/* Reset match accounting and establish a baseline from current source states.
 * Historical data from a previous match is deliberately not replayed. */
void pc_input_history_reset(void);
void pc_input_history_get_stats(PcInputHistoryStats* out);
/* Worker lifecycle, called before any producers start and after they stop. */
void pc_input_history_init(void);
void pc_input_history_shutdown(void);
#ifdef __cplusplus
}
#endif
#endif
