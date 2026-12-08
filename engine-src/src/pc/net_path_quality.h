/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_NET_PATH_QUALITY_H
#define PC_NET_PATH_QUALITY_H
#include "pc/match_health.h"
#include <string.h>

/* Diagnostic-only input/ACK accounting. The gameplay RTT estimator remains
 * unchanged. These longer-lived sequence records retain spikes even when
 * keepalives have replaced the gameplay estimator's small send ring.
 * All callers serialize with the existing transport tx_lock. */
#define PC_PATH_SEQUENCE_COUNT 2048u
#define PC_PATH_BUCKET_COUNT 64u
#define PC_PATH_SECOND_NS 1000000000ull
#define PC_PATH_ACK_DEADLINE_NS PC_PATH_SECOND_NS
typedef struct PcPathSequence {
    uint64_t sent_ns, ack_ns;
    uint16_t sequence;
    bool valid, matured;
} PcPathSequence;
typedef struct PcPathBucket {
    uint64_t index;
    bool valid;
    PcHealthNetworkSample sample;
} PcPathBucket;
typedef struct PcPathTracker {
    bool active;
    uint64_t connection_ns, epoch_ns, emit_index, sweep_ns;
    uint32_t dropped_buckets;
    PcPathSequence packets[PC_PATH_SEQUENCE_COUNT];
    PcPathBucket buckets[PC_PATH_BUCKET_COUNT];
} PcPathTracker;

static inline void pc_path_start(PcPathTracker* t, uint64_t now_ns) {
    memset(t, 0, sizeof *t);
    t->active = true;
    t->connection_ns = now_ns;
    t->epoch_ns = now_ns;
}

static inline PcHealthNetworkSample* pc_path_bucket(PcPathTracker* t, uint64_t ns) {
    if (ns < t->epoch_ns) return NULL;
    uint64_t index = (ns - t->epoch_ns) / PC_PATH_SECOND_NS;
    /* An already published interval is immutable. A late sweep can only
     * annotate retained intervals; never rewrite old history as healthy. */
    if (index < t->emit_index) return NULL;
    PcPathBucket* b = &t->buckets[index % PC_PATH_BUCKET_COUNT];
    if (!b->valid || b->index != index) {
        if (b->valid && b->index >= t->emit_index) ++t->dropped_buckets;
        memset(b, 0, sizeof *b);
        b->valid = true;
        b->index = index;
        b->sample.begin_ns = t->epoch_ns + index * PC_PATH_SECOND_NS;
        b->sample.end_ns = b->sample.begin_ns + PC_PATH_SECOND_NS;
        b->sample.connected = 1;
    }
    return &b->sample;
}

static inline void pc_path_expire(PcPathTracker* t, uint64_t now_ns, bool force) {
    if (!t->active || (!force && now_ns < t->sweep_ns)) return;
    t->sweep_ns = now_ns + 100000000ull;
    for (unsigned i = 0; i < PC_PATH_SEQUENCE_COUNT; ++i) {
        PcPathSequence* p = &t->packets[i];
        if (!p->valid || p->matured || now_ns < p->sent_ns ||
            now_ns - p->sent_ns < PC_PATH_ACK_DEADLINE_NS) continue;
        uint64_t deadline = p->sent_ns + PC_PATH_ACK_DEADLINE_NS;
        PcHealthNetworkSample* s = pc_path_bucket(t, deadline);
        if (s) {
            ++s->matured_packets;
            if (!p->ack_ns || p->ack_ns > deadline) ++s->reply_timeouts;
        } else ++t->dropped_buckets;
        p->matured = true;
    }
}

static inline void pc_path_send(PcPathTracker* t, uint16_t seq, uint64_t now_ns) {
    if (!t->active) return;
    pc_path_expire(t, now_ns, false);
    PcPathSequence* p = &t->packets[seq % PC_PATH_SEQUENCE_COUNT];
    if (p->valid && !p->matured && now_ns >= p->sent_ns &&
        now_ns - p->sent_ns >= PC_PATH_ACK_DEADLINE_NS) pc_path_expire(t, now_ns, true);
    if (p->valid && !p->matured) {
        PcHealthNetworkSample* s = pc_path_bucket(t, now_ns);
        if (s) ++s->tracking_overflow;
    }
    *p = (PcPathSequence){.sent_ns=now_ns,.sequence=seq,.valid=true};
}

static inline void pc_path_ack(PcPathTracker* t, uint16_t seq, uint64_t now_ns) {
    if (!t->active) return;
    PcPathSequence* p = &t->packets[seq % PC_PATH_SEQUENCE_COUNT];
    if (p->valid && p->sequence == seq && !p->ack_ns && now_ns >= p->sent_ns) {
        p->ack_ns = now_ns;
        uint64_t rtt_us = (now_ns - p->sent_ns) / 1000;
        uint32_t us = rtt_us > UINT32_MAX ? UINT32_MAX : (uint32_t)rtt_us;
        PcHealthNetworkSample* s = pc_path_bucket(t, now_ns);
        if (s) {
            if (!s->rtt_count || us < s->rtt_min_us) s->rtt_min_us = us;
            if (us > s->rtt_max_us) s->rtt_max_us = us;
            s->rtt_latest_us = us;
            s->rtt_sum_us += us;
            ++s->rtt_count;
            if (now_ns - p->sent_ns > PC_PATH_ACK_DEADLINE_NS) ++s->late_replies;
        }
    }
    /* Marking the reply before expiring makes an ACK exactly at its one-second
     * deadline on time. Duplicate ACKs never inflate samples or denominators. */
    pc_path_expire(t, now_ns, false);
}

/* Take one completed interval, or the final partial interval on disconnect.
 * Original event times survive game-thread stalls. Missing retained intervals
 * are reported as missing coverage/overflow, not fabricated measurements. */
static inline bool pc_path_take(PcPathTracker* t, uint64_t now_ns, bool final,
                                 PcHealthNetworkSample* out) {
    if (!t->active || now_ns < t->epoch_ns) return false;
    uint64_t current = (now_ns - t->epoch_ns) / PC_PATH_SECOND_NS;
    if ((!final && t->emit_index >= current) ||
        t->epoch_ns + t->emit_index * PC_PATH_SECOND_NS >= now_ns) return false;
    pc_path_expire(t, now_ns, true);
    if (current > t->emit_index + PC_PATH_BUCKET_COUNT - 1) {
        uint64_t lost = current - (PC_PATH_BUCKET_COUNT - 1) - t->emit_index;
        /* Overwritten bucket slots already counted these same intervals. */
        uint32_t lost_count = lost > UINT32_MAX ? UINT32_MAX : (uint32_t)lost;
        if (lost_count > t->dropped_buckets) t->dropped_buckets = lost_count;
        t->emit_index = current - (PC_PATH_BUCKET_COUNT - 1);
    }
    uint64_t begin = t->epoch_ns + t->emit_index * PC_PATH_SECOND_NS;
    if (begin >= now_ns || (!final && t->emit_index >= current)) return false;
    PcHealthNetworkSample* s = pc_path_bucket(t, begin);
    if (!s) return false;
    *out = *s;
    if (out->end_ns > now_ns) out->end_ns = now_ns;
    out->tracking_overflow += t->dropped_buckets;
    t->dropped_buckets = 0;
    ++t->emit_index;
    return true;
}

/* After draining through this cutoff, begin a new diagnostic interval without
 * changing connection identity or any outstanding packet/ACK cohort. A sample
 * exactly at an interval boundary belongs to the new interval and survives. */
static inline void pc_path_checkpoint(PcPathTracker* t, uint64_t now_ns) {
    if (!t->active || now_ns < t->epoch_ns) return;
    const uint64_t current = (now_ns - t->epoch_ns) / PC_PATH_SECOND_NS;
    PcPathBucket carry = t->buckets[current % PC_PATH_BUCKET_COUNT];
    bool keep = carry.valid && carry.index == current && carry.sample.begin_ns == now_ns;
    memset(t->buckets, 0, sizeof t->buckets);
    t->epoch_ns = now_ns;
    t->emit_index = 0;
    if (keep) {
        carry.index = 0;
        carry.sample.begin_ns = now_ns;
        carry.sample.end_ns = now_ns + PC_PATH_SECOND_NS;
        t->buckets[0] = carry;
    }
}

#endif
