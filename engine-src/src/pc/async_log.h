/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_ASYNC_LOG_H
#define PC_ASYNC_LOG_H
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Initialize once during startup, before starting game/render producers. A null
 * or empty path disables the file sink. Normal producers never perform I/O. */
bool pc_async_log_initialize(const char* path);
/* Aurora levels are 0..4 (debug..fatal). A null module selects the game format.
 * Returns false on a full/busy queue or after shutdown; never waits for a sink. */
bool pc_async_log_write(int level, const char* module, const char* message, size_t length);
/* Preserve OSReport raw text/newlines without synchronous stdout writes. */
bool pc_async_log_report(const char* message, size_t length);
uint64_t pc_async_log_dropped(void);
/* Monotonic origin shared by normal records and synchronous fatal fallback. */
double pc_async_log_now_ms(void);
/* Call after all producers stop; drains accepted records and joins the worker. */
void pc_async_log_shutdown(void);
/* Last-resort fatal/crash output only. Uses raw descriptors, no logger mutex,
 * heap allocation, stdio lock, queue, or worker join. */
void pc_async_log_emergency(const char* line, size_t length);
#ifdef PC_ASYNC_LOG_TESTING
typedef void (*PcAsyncLogTestSink)(const char*, size_t, void*);
void pc_async_log_test_sink(PcAsyncLogTestSink sink, void* context);
#endif
#ifdef __cplusplus
}
#endif
#endif
