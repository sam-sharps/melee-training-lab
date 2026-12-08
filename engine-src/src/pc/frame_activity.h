/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_FRAME_ACTIVITY_H
#define PC_FRAME_ACTIVITY_H

#ifndef __cplusplus
#include <stdbool.h>
#endif
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Main-thread-only host timing hint. The caller enables it only during active
 * gameplay and clears it while suspended or outside gameplay. It never changes
 * simulation deadlines, controller publication, or system/display sleep policy.
 * Repeated requests for the same state do no Foundation work or allocation.
 * MELEE_MAC_TIMING_ACTIVITY=0 disables the hint for a whole-process comparison. */
#if defined(__APPLE__) && TARGET_OS_OSX
void pc_frame_activity_set_active(bool active);
void pc_frame_activity_shutdown(void);
/* This reports a retained activity token, not a guarantee of OS wake latency. */
bool pc_frame_activity_is_active(void);
#else
static inline void pc_frame_activity_set_active(bool active) { (void)active; }
static inline void pc_frame_activity_shutdown(void) {}
static inline bool pc_frame_activity_is_active(void) { return false; }
#endif

#ifdef __cplusplus
}
#endif
#endif
