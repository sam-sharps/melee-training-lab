/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_NET_TIMELINE_H
#define PC_NET_TIMELINE_H

#include <stdbool.h>
#include <stdint.h>
#include <limits.h>

/* Host time is outside rollback state. A frame retains its original sampling
 * deadline even when its simulation or presentation runs late. Only an explicit
 * common pause boundary may start a new epoch. These pure helpers also let the
 * stall and rendezvous invariants be exercised without a renderer or a clock. */
typedef struct PcInputTimeline {
    uint64_t epoch_ns, period_ns;
    int32_t epoch_frame;
    bool active;
} PcInputTimeline;

static inline void pc_timeline_start(PcInputTimeline* t, int32_t frame,
                                     uint64_t ns, uint64_t period_ns) {
    t->epoch_ns = ns;
    t->epoch_frame = frame;
    t->period_ns = period_ns;
    t->active = period_ns != 0;
}

static inline uint64_t pc_timeline_at(const PcInputTimeline* t, int32_t frame) {
    if (!t->active || frame < t->epoch_frame) return 0;
    uint64_t delta = (uint64_t)((int64_t)frame - t->epoch_frame);
    if (delta > (UINT64_MAX - t->epoch_ns) / t->period_ns) return UINT64_MAX;
    return t->epoch_ns + delta * t->period_ns;
}

static inline bool pc_timeline_due(const PcInputTimeline* t, int32_t frame,
                                   uint64_t now_ns) {
    uint64_t deadline = pc_timeline_at(t, frame);
    return deadline != 0 && now_ns >= deadline;
}

static inline uint64_t pc_timeline_debt(const PcInputTimeline* t, int32_t frame,
                                       uint64_t now_ns) {
    uint64_t deadline = pc_timeline_at(t, frame);
    return deadline && now_ns > deadline ? (now_ns - deadline) / t->period_ns : 0;
}

typedef struct PcTimelinePause {
    uint32_t generation, reason;
    int32_t target;
    bool active, fatal, proposed, ready, peer_ready, go, ack;
    uint64_t peer_ready_ns, peer_received_ns, resume_ns;
} PcTimelinePause;

/* A peer may already have executed past the first proposal. Rendezvous only
 * moves forwards; the slower peer executes the retained intervening inputs.
 * Raising the frontier invalidates every readiness/resume acknowledgement. */
static inline bool pc_timeline_frontier(PcTimelinePause* p, int32_t frame) {
    if (frame <= p->target) return false;
    p->target = frame;
    p->proposed = p->ready = p->peer_ready = p->go = p->ack = false;
    p->resume_ns = 0;
    return true;
}

static inline bool pc_timeline_may_approach(const PcTimelinePause* p, int32_t frame) {
    return p->active && !p->fatal && frame < p->target;
}

#endif
