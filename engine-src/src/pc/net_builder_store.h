/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Canonical editor image only: absent or one 64 KiB image. No filenames,
 * decoded pointers, allocation sizes, or executable data travel here. */
#define PC_BUILDER_STORE_MAX 65536u
#define PC_BUILDER_STORE_CHUNK 224u
#define PC_BUILDER_STORE_HEADER 12u
#define PC_BUILDER_STORE_PACKET (PC_BUILDER_STORE_HEADER + PC_BUILDER_STORE_CHUNK)
#define PC_BUILDER_STORE_TIMEOUT_MS 120000u

typedef enum PcBuilderStoreResult {
    PC_BUILDER_STORE_ACCEPTED,
    PC_BUILDER_STORE_DUPLICATE,
    PC_BUILDER_STORE_COMPLETE,
    PC_BUILDER_STORE_INVALID,
    PC_BUILDER_STORE_TIMEOUT,
    PC_BUILDER_STORE_DIGEST_MISMATCH,
} PcBuilderStoreResult;

typedef struct PcBuilderStoreTx {
    uint8_t data[PC_BUILDER_STORE_MAX];
    uint8_t digest[20];
    uint32_t size, offset, tag;
    uint64_t started_ms;
    bool initialized;
} PcBuilderStoreTx;

typedef struct PcBuilderStoreRx {
    uint8_t data[PC_BUILDER_STORE_MAX];
    uint8_t digest[20];
    uint32_t size, offset, tag;
    uint64_t started_ms;
    bool initialized;
    PcBuilderStoreResult result;
} PcBuilderStoreRx;

/* Call on the game thread. Keep these large state objects out of the stack.
 * tag is a caller-chosen nonzero identifier bound to this keyed handshake.
 * The caller enforces the session/MAC and imports only after rx_complete. */
bool pc_builder_store_tx_init(PcBuilderStoreTx*, const uint8_t* data,
                             uint32_t size, uint32_t tag, uint64_t now_ms);
/* Peek does not advance: enqueue successfully in the reliable lane, then
 * advance once. A full queue simply retries the identical packet next poll. */
size_t pc_builder_store_tx_next(const PcBuilderStoreTx*, uint8_t* out, size_t cap);
bool pc_builder_store_tx_advance(PcBuilderStoreTx*);
bool pc_builder_store_tx_complete(const PcBuilderStoreTx*);
bool pc_builder_store_expired(uint64_t started_ms, uint64_t now_ms);

bool pc_builder_store_rx_init(PcBuilderStoreRx*, uint32_t size,
                             const uint8_t digest[20], uint32_t tag, uint64_t now_ms);
PcBuilderStoreResult pc_builder_store_rx_receive(PcBuilderStoreRx*,
                             const uint8_t* packet, size_t len, uint64_t now_ms);
bool pc_builder_store_rx_complete(const PcBuilderStoreRx*);
