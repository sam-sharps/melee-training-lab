/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_GOOGLE_PROBE_H
#define PC_GOOGLE_PROBE_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
#include <atomic>
namespace pc::health {
enum class ProbeResult { Success, Timeout, Error, Canceled };
/* Worker-only. One fixed public DNS question to Google's numeric DNS address;
 * no hostname lookup, gameplay data, shell, or privileged raw socket. */
ProbeResult google_probe(const std::atomic<bool>& stop, uint16_t id, uint64_t& elapsed_ns);
size_t google_probe_query(uint8_t* out, size_t capacity, uint16_t id);
bool google_probe_response(const uint8_t* bytes, size_t size, uint16_t id);
}
#endif
#endif
