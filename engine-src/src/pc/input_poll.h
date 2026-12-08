/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_INPUT_POLL_H
#define PC_INPUT_POLL_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Start generic SDL gamepad updates (1 ms target interval) and independent
 * raw GC USB workers. Report cadence depends on hardware/driver; virtual pads
 * are published only at the main-thread input boundary. */
void pc_input_poll_init(void);

/* Stop and join both generic and raw USB workers before SDL shuts down. */
void pc_input_poll_shutdown(void);

/* Query whether the generic gamepad update thread is active. */
bool pc_input_poll_is_running(void);

/* Query completed generic gamepad update iterations, not USB reports. */
uint64_t pc_input_poll_get_count(void);

/* Smoothed poll-thread rate (Hz) for the diagnostic HUD. */
float pc_input_poll_hz(void);

#ifdef __cplusplus
}
#endif

#endif /* PC_INPUT_POLL_H */
