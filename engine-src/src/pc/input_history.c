/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "pc/input_history.h"
#include <SDL3/SDL_timer.h>
#include <stdatomic.h>
#include <string.h>
#include <math.h>

/* Two seconds at a 1 kHz source, far beyond the bounded rollback window.
 * Retain records in event-time order: OS event queues can deliver an older
 * timestamp after another producer has advanced. No allocation on capture. */
#define HISTORY_CAPACITY 2048
#define GAP_CAPACITY 128
#define CAPTURE_GAP_NS 50000000ull

typedef struct {
    uint64_t time;
    PADStatus pad[4];
    unsigned present, haybox;
    float axes[4][6];
    bool mapped_axes;
} Sample;
typedef struct {
    Sample samples[HISTORY_CAPACITY];
    unsigned count, head;
    uint64_t overwritten_through, heartbeat;
    Sample latest;
} Source;
typedef struct { uint64_t start, end; } Gap;
static Source s_sources[PC_INPUT_SOURCE_COUNT];
static Gap s_gaps[GAP_CAPACITY];
static unsigned s_gap_count;
static uint64_t s_gap_lost_through, s_epoch;
static PcInputHistoryStats s_stats;
static atomic_flag s_lock = ATOMIC_FLAG_INIT;
static bool s_running;
static void lock(void) { while (atomic_flag_test_and_set_explicit(&s_lock, memory_order_acquire)) {} }
static void unlock(void) { atomic_flag_clear_explicit(&s_lock, memory_order_release); }

static void gap_locked(uint64_t start, uint64_t end) {
    if (end <= start) return;
    if (s_gap_count && start <= s_gaps[s_gap_count-1].end && end >= s_gaps[s_gap_count-1].start) {
        if (start < s_gaps[s_gap_count-1].start) s_gaps[s_gap_count-1].start = start;
        if (end > s_gaps[s_gap_count-1].end) s_gaps[s_gap_count-1].end = end;
        return;
    }
    if (s_gap_count == GAP_CAPACITY) {
        s_gap_lost_through = s_gaps[0].end;
        memmove(s_gaps, s_gaps+1, sizeof(Gap)*(GAP_CAPACITY-1));
        --s_gap_count;
    }
    s_gaps[s_gap_count++] = (Gap){start,end};
    ++s_stats.gaps;
}
void pc_input_history_note_gap(uint64_t start, uint64_t end) {
    lock(); if (s_running) gap_locked(start,end); unlock();
}

static Sample* sample_at(Source* src, unsigned index) {
    return &src->samples[(src->head+index)%HISTORY_CAPACITY];
}
static void record_sample_locked(Source* src, Sample value) {
    const uint64_t timestamp=value.time;
    /* A disconnect report does not certify the silent interval before it.
     * Check the formerly active source before replacing its presence mask;
     * a healthy keyboard/other adapter cannot conceal this source's gap. */
    const uint64_t certified=src->heartbeat ? src->heartbeat : src->latest.time;
    if (src->latest.present && certified && timestamp>certified &&
        timestamp-certified>CAPTURE_GAP_NS) gap_locked(certified,timestamp);
    if (timestamp >= src->latest.time) src->latest=value;
    if (timestamp < s_epoch) return;
    /* Keep equal-state anchors too. An older queued OS transition can arrive
     * later; coalescing the newer neutral anchor would extend that old press.
     * Normal monotonic capture appends to a ring in constant time. */
    unsigned at=src->count;
    while (at && sample_at(src,at-1)->time > timestamp) --at;
    if (at && sample_at(src,at-1)->time==timestamp) { *sample_at(src,at-1)=value; return; }
    if (src->count==HISTORY_CAPACITY) {
        src->overwritten_through=sample_at(src,1)->time;
        src->head=(src->head+1)%HISTORY_CAPACITY;
        --src->count;
        ++s_stats.overwritten;
        if (at) --at; else return;
    }
    for (unsigned i=src->count;i>at;--i) *sample_at(src,i)=*sample_at(src,i-1);
    *sample_at(src,at)=value;
    ++src->count; ++s_stats.samples;
    if (timestamp>s_stats.newest_ns) s_stats.newest_ns=timestamp;
    if (!s_stats.oldest_ns || timestamp<s_stats.oldest_ns) s_stats.oldest_ns=timestamp;
}
static void record_locked(Source* src, uint64_t timestamp, const PADStatus pads[4], unsigned present) {
    Sample value = {.time=timestamp,.present=present & 15u};
    memcpy(value.pad,pads,sizeof value.pad);
    record_sample_locked(src,value);
}
void pc_input_history_record_gamepad(uint64_t timestamp, const PADStatus pads[4],
                                    unsigned present, const float axes[4][6], unsigned haybox) {
    if (!pads || !axes || !timestamp) return;
    Sample value={.time=timestamp,.present=present & 15u,.haybox=haybox,.mapped_axes=true};
    memcpy(value.pad,pads,sizeof value.pad); memcpy(value.axes,axes,sizeof value.axes);
    lock(); if (s_running) record_sample_locked(&s_sources[PC_INPUT_SOURCE_GAMEPAD],value); unlock();
}
void pc_input_history_record(PcInputHistorySource which, uint64_t timestamp,
                             const PADStatus pads[4], unsigned present) {
    if ((unsigned)which>=PC_INPUT_SOURCE_COUNT || !pads || !timestamp) return;
    lock();
    if (s_running) record_locked(&s_sources[which],timestamp,pads,present);
    unlock();
}
void pc_input_history_set_blocked(uint64_t timestamp, bool blocked) {
    PADStatus gate[4]={0}; gate[0].button=blocked ? 1 : 0;
    pc_input_history_record(PC_INPUT_SOURCE_GATE,timestamp,gate,0);
}
void pc_input_history_heartbeat(PcInputHistorySource which, uint64_t timestamp) {
    if ((unsigned)which>=PC_INPUT_SOURCE_COUNT || !timestamp) return;
    lock();
    Source* src=&s_sources[which];
    if (s_running && timestamp>src->heartbeat) {
        if (src->heartbeat && src->latest.present && timestamp-src->heartbeat>CAPTURE_GAP_NS)
            gap_locked(src->heartbeat,timestamp);
        src->heartbeat=timestamp;
    }
    unlock();
}

static int magnitude(int value) { return value<0 ? -value : value; }
static void merge(PADStatus* out, const PADStatus* in) {
    out->button |= in->button;
#ifdef TARGET_PC
    out->extButton |= in->extButton;
#endif
#define AXIS(field) if (magnitude(in->field)>magnitude(out->field)) out->field=in->field
    AXIS(stickX); AXIS(stickY); AXIS(substickX); AXIS(substickY);
#undef AXIS
#define TRIGGER(field) if (in->field>out->field) out->field=in->field
    TRIGGER(triggerLeft); TRIGGER(triggerRight); TRIGGER(analogA); TRIGGER(analogB);
#undef TRIGGER
    out->err=0;
}
static int clamp_int(int value, int min, int max) { return value<min ? min : value>max ? max : value; }
static float clamp_axis(float value) { return value < -1.f ? -1.f : value>1.f ? 1.f : value; }
static s8 mapped_stick(float value, s8 virtual_value, bool haybox) {
    value=clamp_axis(value+(float)virtual_value/127.f);
    return haybox && !virtual_value
        ? (s8)clamp_int((int)(floor((double)value*127.0+128.0)-128.0),-127,127)
        : (s8)clamp_int((int)lroundf(value*127.f),-127,127);
}
static void merge_gamepad(PADStatus* out, const Sample* sample, unsigned port) {
    const PADStatus* in=&sample->pad[port];
    const u16 virtual_buttons=out->button;
    out->button |= in->button;
#ifdef TARGET_PC
    out->extButton |= in->extButton;
#endif
    bool haybox=(sample->haybox & (1u<<port))!=0;
    const float* axes=sample->axes[port];
#define AXIS(field,index) out->field=mapped_stick(sample->mapped_axes ? axes[index] : (float)in->field/127.f,out->field,haybox)
    AXIS(stickX,0); AXIS(stickY,1); AXIS(substickX,2); AXIS(substickY,3);
#undef AXIS
#define TRIGGER(field,index) out->field=(unsigned char)clamp_int((int)lroundf(clamp_axis((sample->mapped_axes ? axes[index] : (float)in->field/255.f)+(float)out->field/255.f)*255.f),0,255)
    TRIGGER(triggerLeft,4); TRIGGER(triggerRight,5);
#undef TRIGGER
    if ((out->button & PAD_TRIGGER_L) && !(virtual_buttons & PAD_TRIGGER_L)) out->triggerLeft=haybox ? 255 : 180;
    if ((out->button & PAD_TRIGGER_R) && !(virtual_buttons & PAD_TRIGGER_R)) out->triggerRight=haybox ? 255 : 180;
    out->err=0;
}
PcInputHistoryResult pc_input_history_read(uint64_t deadline, PADStatus out[4]) {
    if (!out) return PC_INPUT_HISTORY_EMPTY;
    memset(out,0,sizeof(PADStatus)*4);
    for (unsigned p=0;p<4;++p) out[p].err=PAD_ERR_NO_CONTROLLER;
    lock(); ++s_stats.reads;
    if (!s_running || !s_epoch || deadline<s_epoch) {
        ++s_stats.missing; unlock(); return PC_INPUT_HISTORY_EMPTY;
    }
    PcInputHistoryResult result=PC_INPUT_HISTORY_OK;
    const Sample* gamepad=NULL;
    bool blocked=false;
    for (unsigned i=0;i<PC_INPUT_SOURCE_COUNT;++i) {
        Source* src=&s_sources[i];
        if (src->overwritten_through && deadline<src->overwritten_through) result=PC_INPUT_HISTORY_EXPIRED;
        /* Upper bound finds the state at this exact frame deadline. */
        unsigned lo=0,hi=src->count;
        while (lo<hi) { unsigned mid=lo+(hi-lo)/2; if (sample_at(src,mid)->time<=deadline) lo=mid+1; else hi=mid; }
        if (!lo) continue;
        const Sample* sample=sample_at(src,lo-1);
        if (i==PC_INPUT_SOURCE_GATE) blocked=sample->pad[0].button!=0;
        else if (i==PC_INPUT_SOURCE_GAMEPAD) gamepad=sample;
        else for (unsigned p=0;p<4;++p) if (sample->present & (1u<<p)) {
            if (i==PC_INPUT_SOURCE_FIFO) {
                /* Keyboard and FIFO keys form one virtual keyboard before GC. */
                PADStatus combined=sample->pad[p];
#define KEY_AXIS(field) combined.field=(s8)clamp_int((int)combined.field+out[p].field,-80,80)
                KEY_AXIS(stickX); KEY_AXIS(stickY); KEY_AXIS(substickX); KEY_AXIS(substickY);
#undef KEY_AXIS
                out[p].stickX=out[p].stickY=out[p].substickX=out[p].substickY=0;
                merge(&out[p],&combined);
            } else merge(&out[p],&sample->pad[p]);
        }
        const uint64_t certified=src->heartbeat ? src->heartbeat : sample->time;
        if (sample->present && deadline>certified &&
            deadline-certified>CAPTURE_GAP_NS) result=PC_INPUT_HISTORY_CAPTURE_GAP;
    }
    if (gamepad) for (unsigned p=0;p<4;++p) if (gamepad->present & (1u<<p)) {
        merge_gamepad(&out[p],gamepad,p);
    }
    if (blocked) for (unsigned p=0;p<4;++p) {
        const s8 error=out[p].err;
        memset(&out[p],0,sizeof out[p]); out[p].err=error;
    }
    /* An initialized, recorded absence is a known no-controller PAD state,
     * not missing capture. Hot-unplug/reconnect must not fabricate a gap. */
    for (unsigned i=0;i<s_gap_count;++i)
        if (deadline>s_gaps[i].start && deadline<s_gaps[i].end) result=PC_INPUT_HISTORY_CAPTURE_GAP;
    if (deadline<=s_gap_lost_through && s_gap_lost_through) result=PC_INPUT_HISTORY_EXPIRED;
    if (result==PC_INPUT_HISTORY_EMPTY) ++s_stats.missing;
    if (result==PC_INPUT_HISTORY_EXPIRED) ++s_stats.expired;
    unlock(); return result;
}
void pc_input_history_reset(void) {
    uint64_t now=SDL_GetTicksNS();
    lock();
    s_epoch=now; s_gap_count=0; s_gap_lost_through=0;
    memset(&s_stats,0,sizeof s_stats);
    for (unsigned i=0;i<PC_INPUT_SOURCE_COUNT;++i) {
        Source* src=&s_sources[i];
        src->count=0; src->head=0; src->overwritten_through=0;
        Sample baseline=src->latest; baseline.time=now; record_sample_locked(src,baseline);
    }
    unlock();
}
void pc_input_history_get_stats(PcInputHistoryStats* out) {
    if (!out) return;
    lock(); *out=s_stats; unlock();
}
void pc_input_history_init(void) {
    lock(); memset(s_sources,0,sizeof s_sources); s_running=true; unlock();
    pc_input_history_reset();
}
void pc_input_history_shutdown(void) { lock(); s_running=false; unlock(); }
