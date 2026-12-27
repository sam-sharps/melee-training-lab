/* Native offline training. Included by pc/slp.c to share its fighter/port mapping.
 * Host state stays outside the game's rollback memory sections. */
#include "pc/net_internal.h"
#include <melee/ft/kinds/ftZelda/forward.h>
#include <melee/gr/stage.h>
#include <melee/if/ifstatus.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_timer.h>
#include <dolphin/dvd.h>
#include <dolphin/ar.h>
#include <dolphin/os.h>
#include <math.h>
#include <errno.h>
#ifndef _WIN32
#include <unistd.h>
#endif

typedef struct {
    uint16_t buttons;
    int8_t x, y, cx, cy;
    uint8_t l, r;
} LabPad;
typedef struct { LabPad ports[4]; } LabFrame;
typedef struct { float x, y, cx, cy, trigger; uint32_t buttons; } LabProcessed;
typedef struct { float x, y, facing; } LabSpawn;
typedef struct { float x, y, facing, percent; } LabPrestate;
typedef struct {
    LabProcessed inputs[4];
    LabPrestate pre[4];
    uint32_t seed;
} LabExtra;
typedef struct { int32_t frame; uint8_t kind, side; uint16_t event; float value; } LabStageEvent;
typedef struct { float fod[2]; int wind, ps_event, ps_stage; } LabStage;
typedef struct {
    Snapshot data;
    int frame, stage_through, fork_frame, fork_port;
    int corrected, first_corrected, last_corrected;
    unsigned reflections[4];
    bool valid, original;
} LabCheckpoint;
typedef struct { LabPad* pads; size_t length, capacity; } LabSlot;
_Static_assert(sizeof(LabFrame) == 32 && sizeof(LabProcessed) == 24, "lab timeline ABI");
#define LAB_MAX_FRAMES 1000000
#define LAB_SLOT_COUNT 6
#define LAB_TRANSPORT_BUTTONS (PAD_BUTTON_LEFT | PAD_BUTTON_RIGHT | PAD_BUTTON_DOWN | PAD_BUTTON_START)
#define LAB_HISTORY 5
#define LAB_PRELOAD_SLOTS 7

static struct {
    const char* dir;
    bool active, in_match, paused, dirty, looping, ready, recording, stepping, capture, pristine, parked;
    int first, last, frame, start, loop_start, end, human, live_port, controlled, handoff, seeking, target;
    int opponent, variation, slot, record_port, record_origin, speed, slow_count, step_count, start_resume;
    /* The choice of opponent is independent of the live controller gate.
     * INT_MAX waits for takeover. Other values are absolute input frames. */
    int response_at, response_tape_through;
    bool response_active, response_paused, mix_tracks;
    unsigned generated_inputs;
    int high_observed, history_index, present_count, player_count, ack, port_present[4], weight[6];
    int forced_percent[4], earliest_change;
    int selected_port, earliest_input, takeover_frame, input_device, fork_frame, fork_port;
    int force_at;
    bool force_suppressed;
    uint32_t input_latch;
    bool gated, input_connected;
    int authority_through, stage_through, attempt_stage_through;
    int preload_first, preload_end, preload_next, loaded_through, preview_cue;
    bool return_to_cue, input_log_edited, awaiting_host, parked_seek, hold_tape;
    LabCheckpoint preload[LAB_PRELOAD_SLOTS];
    LabPad* fixture_pads;
    int fixture_first;
    uint32_t fixture_count;
    bool had_seed, had_spawn, handoff_armed, restore_control, should_resume, seek_from_original;
    uint32_t initial_seed, *seeds;
    Uint64 choice_rng;
    LabFrame* timeline;
    LabProcessed* processed;
    LabPrestate* prestate;
    LabStage* stages;
    LabExtra sampled, *extra;
    size_t extra_capacity;
    int online, frozen_stadium; bool adapter, assist; unsigned reflections[4]; uint8_t ucf[4]; bool explicit_spawn[4];
    int corrected, first_corrected, last_corrected;
    LabSpawn spawns[4];
    size_t count, attempt_capacity, attempt_length;
    LabFrame* attempt;
    LabFrame* saved_inputs;
    LabExtra* saved_extra;
    size_t saved_length;
    LabFrame current;
    long command_offset;
    uint64_t poll_time, publish_time;
    uint64_t scene_draws, seek_draws, seek_ticks;
    bool poster_job, promotable;
    int promotion_frame;
    int drawn_frame;
    bool drawn_paused, scene_changed;
    FILE* observed;
    FILE* filmstrip;
    int sample_frame;
    bool sample_submitted;
    char error[144];
    LabCheckpoint initial, anchor, saved, history[LAB_HISTORY];
    LabSlot slots[LAB_SLOT_COUNT];
} lab;

static struct {
    bool mode, transition, retained, interactive, connected, live_fixture, repeating, overdub;
    int through, authority, fork, fork_port, slot, trail_slot, device;
    int held_direction;
    uint64_t press_ns, repeat_ns;
    unsigned read,write;
    uint16_t held;
    LabPad pad;
    int8_t directions[64];
    LabCheckpoint adjacent[4], origin, trail[3];
} review;
/* The recording switches survive a retry. The frame range belongs to one
 * attempt so rewinding recorded ticks reuses their actual controller inputs. */
static struct {
    unsigned muted, changed, live_tick, source_tick;
    int first[4], written[4];
} replay_input;
/* Device edges are host state. Rolling the game back must not replay them. */
static struct {
    int editor_port, rebuilding_frame, last_port;
    LabPad analog_baseline;
    uint64_t down_since;
    bool literal, down_pending;
} frozen_pad={.editor_port=-1,.rebuilding_frame=INT32_MIN,.last_port=-1};
static const char* lab_state_origin="initial";
static int lab_state_restored_frame=INT32_MIN, lab_state_saved_frame=INT32_MIN;
static bool lab_state_arrival_pending;
static unsigned lab_writes_pending;
/* The host may have resumed an unpublished take as a private input tape.
 * Retry for that tape waits at a tick boundary for the named source. */
static struct {
    int source, generation;
    bool pending, resume;
} named_retry;
static struct {
    uint64_t read, save, choose, restore, bind, write;
} lab_switch_ms;
static void lab_leave_review(void);
static int lab_recorded_through(void);

static void lab_reset_input_routes(unsigned muted,int cursor)
{
    memset(&replay_input,0,sizeof replay_input);
    replay_input.muted=replay_input.changed=muted;
    for(int p=0;p<4;p++)if(muted & (1u<<p)){
        replay_input.first[p]=cursor+1;
        replay_input.written[p]=cursor;
    }
}

static FILE* lab_file(const char* name, const char* mode)
{
    char path[2048];
    int n = snprintf(path, sizeof(path), "%s/%s", lab.dir, name);
    return n > 0 && (size_t)n < sizeof(path) ? fopen(path, mode) : NULL;
}
static bool lab_replace(const char* old, const char* dest)
{
    char a[2048], b[2048];
    snprintf(a,sizeof a,"%s/%s",lab.dir,old);
    snprintf(b,sizeof b,"%s/%s",lab.dir,dest);
    return SDL_RenamePath(a,b);
}
static void lab_message(const char* msg)
{
    snprintf(lab.error,sizeof lab.error,"%s",msg);
    lab.dirty = true;
    pc_log_line("lab: %s", msg);
}
static void* lab_load(const char* name, size_t len)
{
    FILE* f = lab_file(name, "rb");
    if (!f) return NULL;
    void* data = malloc(len);
    bool ok = data && fread(data,1,len,f) == len && fgetc(f) == EOF;
    fclose(f);
    if (!ok) { free(data); return NULL; }
    return data;
}
static void lab_write_pad_status(FILE* f);
static bool lab_export_future_inputs(void);
static void lab_status(bool force)
{
    uint64_t now = SDL_GetTicks();
    if (!force && now - lab.publish_time < 75) return;
    PcGCAdapterConnection adapter;
    pc_gcadapter_connection(&adapter);
    int physical_port = -1;
    for (int i = 0; i < 4; ++i) {
        if (adapter.connected[i]) {physical_port = i;break;}
    }
    uint8_t raw[6] = {0};
    if (physical_port >= 0) pc_gcadapter_raw(physical_port, raw, NULL);
    FILE* f = lab_file("status.tmp", "wb");
    if (!f) return;
    char first_corrected[24]="null",last_corrected[24]="null";
    char cue_checkpoint[24]="null";
    char promotion_frame[24]="null";
    if(lab.promotion_frame!=INT32_MIN)snprintf(promotion_frame,sizeof promotion_frame,"%d",lab.promotion_frame);
    if(lab.preview_cue!=INT32_MIN && lab.anchor.valid && lab.anchor.frame==lab.preview_cue)
        snprintf(cue_checkpoint,sizeof cue_checkpoint,"%d",lab.preview_cue);
    if(lab.corrected){snprintf(first_corrected,sizeof first_corrected,"%d",lab.first_corrected);snprintf(last_corrected,sizeof last_corrected,"%d",lab.last_corrected);}
    fprintf(f,"{\"can_park_source\":true,\"parked\":%s,",lab.parked?"true":"false");
    fprintf(f,"\"state_protocol\":1,\"state_origin\":\"%s\",\"restore_frame\":%d,\"state_saved_frame\":",
            lab_state_origin,lab_state_restored_frame==INT32_MIN ? lab.first-1 : lab_state_restored_frame);
    if(lab_state_saved_frame==INT32_MIN)fputs("null,",f);
    else fprintf(f,"%d,",lab_state_saved_frame);
    fprintf(f,"\"switch_read_ms\":%llu,\"switch_save_ms\":%llu,\"switch_choose_ms\":%llu,"
              "\"switch_restore_ms\":%llu,\"switch_bind_ms\":%llu,\"state_write_ms\":%llu,",
            (unsigned long long)lab_switch_ms.read,(unsigned long long)lab_switch_ms.save,
            (unsigned long long)lab_switch_ms.choose,(unsigned long long)lab_switch_ms.restore,
            (unsigned long long)lab_switch_ms.bind,(unsigned long long)lab_switch_ms.write);
    fprintf(f,"\"state_writes_pending\":%u,",lab_writes_pending);
    fprintf(f,"\"replay_muted\":%u,",replay_input.muted);
    fprintf(f,"\"force_at\":%d,\"force_suppressed\":%s,",lab.force_at,lab.force_suppressed?"true":"false");
    int response_slot=lab.opponent==5 ? lab.slot+1 : lab.opponent==6 ? lab.variation+1 : 0;
    bool responding=lab.response_active && lab.frame>=lab.record_origin;
    fprintf(f,"\"opponent_active\":%s,\"response_slot\":%d,",
            responding?"true":"false",responding ? response_slot : 0);
    if(lab.response_active && lab.response_at!=INT_MAX){
        /* A rewind can leave generated inputs ahead of the current cursor.
         * Keep the original end across subsequent parks inside that prefix. */
        int through=lab_recorded_through();
        if(lab.response_tape_through>through)through=lab.response_tape_through;
        fprintf(f,"\"response_history\":{\"origin\":%d,\"through\":%d,\"slot\":%d},",
                lab.record_origin,through,response_slot);
    }
    fprintf(f,"\"retry_event\":%d,\"retry_from_draft\":%s,\"retry_resume\":%s,\"checkpoint_available\":%s,",
            named_retry.pending?named_retry.generation:0,named_retry.source==2?"true":"false",
            named_retry.resume?"true":"false",lab.saved.valid?"true":"false");
    lab_write_pad_status(f);
    fprintf(f,"\"retained_fork_frame\":%d,\"retained_fork_port\":%d,",
        review.retained?review.fork:-1,review.retained?review.fork_port:-1);
    fprintf(f,"\"assisted\":%s,\"corrections\":%d,\"first_correction\":%s,\"last_correction\":%s,"
              "\"frame\":%d,\"first\":%d,\"last\":%d,\"paused\":%s,\"seeking\":%s,\"frame_mode\":%s,\"frame_transport\":%s,"
              "\"takeover\":%d,\"opponent\":%d,\"recording\":%s,\"slot\":%d,\"ack\":%d,"
              "\"armed_port\":%d,\"armed_from\":%d,\"takeover_frame\":%d,\"fork_frame\":%d,\"fork_port\":%d,\"loaded_from\":%d,\"loaded_through\":%d,"
              "\"cue\":%d,\"cue_checkpoint\":%s,\"scene_draws\":%llu,\"seek_draws\":%llu,\"seek_ticks\":%llu,"
              "\"anchor\":%d,\"loop_start\":%d,\"end\":%d,\"handoff\":%d,\"loop\":%s,\"speed\":%d,\"ready\":%s,"
              "\"preview\":%s,\"promotable\":%s,\"promotion_frame\":%s,\"filmstrip\":%s,"
              "\"active_slot_frames\":%zu,\"adapter_mode\":%s,\"adapter_open\":%s,\"adapter_port\":%d,"
              "\"adapter_reports\":%llu,\"adapter_axes\":[%u,%u,%u,%u,%u,%u],\"error\":\"%s\"}\n",
            lab.assist && lab.prestate?"true":"false",lab.corrected,first_corrected,last_corrected,
            lab.frame,lab.first,lab.last,lab.paused?"true":"false",lab.seeking?"true":"false",review.mode?"true":"false",review.transition?"true":"false",
            lab.controlled,lab.opponent,lab.recording?"true":"false",lab.slot+1,lab.ack,
            lab.gated && lab.controlled<0 ? lab.selected_port : -1,lab.earliest_input,lab.takeover_frame,
            lab.fork_frame,lab.fork_port,lab.preload_first,lab.loaded_through,
            lab.preview_cue,cue_checkpoint,(unsigned long long)lab.scene_draws,(unsigned long long)lab.seek_draws,(unsigned long long)lab.seek_ticks,
            lab.start,lab.loop_start,lab.end,lab.handoff,lab.looping?"true":"false",lab.speed,lab.ready?"true":"false",
            lab.poster_job?"true":"false",lab.promotable?"true":"false",promotion_frame,lab.filmstrip?"true":"false",
            lab.slots[lab.slot].length,lab.adapter?"true":"false",adapter.opened?"true":"false",physical_port,
            (unsigned long long)adapter.reports,raw[0],raw[1],raw[2],raw[3],raw[4],raw[5],lab.error);
    if (fclose(f)==0 && lab_replace("status.tmp","status.json")) {
        lab.publish_time=now;
        lab.dirty=false;
    }
}
static void lab_read_stages(void)
{
    FILE* f=lab_file("stage-events.bin","rb"); if(!f)return;
    LabStageEvent event;bool present=fread(&event,sizeof event,1,f)==1;
    if(!present){fclose(f);return;}
    lab.stages=malloc(lab.count*sizeof *lab.stages);
    LabStage live={{NAN,NAN},-1,-1,-1};
    if(!lab.stages){fclose(f);return;}
    /* State deltas are post-frame and repeat until the next change. */
    for(size_t i=0;i<lab.count;i++){
        while(present && event.frame<=lab.first+(int)i){
            if(event.kind==1 && event.side<2)live.fod[event.side]=event.value;
            if(event.kind==2)live.wind=(int)event.value;
            if(event.kind==3){live.ps_event=event.event;live.ps_stage=(int)event.value;}
            present=fread(&event,sizeof event,1,f)==1;
        }
        lab.stages[i]=live;
    }
    fclose(f);
}
static const LabStage* lab_stage(void)
{
    int i=lab.frame+1-lab.first;
    return lab.pristine && lab.frame+1<=lab.stage_through && lab.ready && lab.stages && i>=0 && (size_t)i<lab.count?&lab.stages[i]:NULL;
}
bool pc_lab_fountain(int side, float* height, float* next_height)
{
    const LabStage* stage=lab_stage();
    if (!stage || side<0 || side>1 || !isfinite(stage->fod[side])) return false;
    *height=stage->fod[side];
    bool has_next=lab.frame+2<=lab.stage_through && stage+1<lab.stages+lab.count;
    *next_height=has_next ? stage[1].fod[side] : *height;
    return true;
}
int pc_lab_whispy(int original)
{
    const LabStage* s=lab_stage();return s && s->wind>=0?s->wind:original;
}
bool pc_lab_frozen_stadium(bool preference)
{
    return pc_lab_active() && lab.frozen_stadium>=0 ? lab.frozen_stadium!=0 : preference;
}
bool pc_lab_stadium(int* state,int* kind)
{
    const LabStage* s=lab_stage();if(!s || s->ps_event<0)return false;
    *state=s->ps_event;*kind=s->ps_stage;return true;
}
static void lab_read_timeline(void)
{
    FILE* f = lab_file("timeline.bin","rb");
    lab.first=-123; lab.last=INT32_MAX-1;
    if (!f) return;
    char magic[8]; uint32_t count=0; int32_t first=0;
    bool ok=fread(magic,1,8,f)==8 && !memcmp(magic,"MLABPAD1",8) &&
        fread(&first,4,1,f)==1 && fread(&count,4,1,f)==1 && count && count<=LAB_MAX_FRAMES &&
        first>=-123 && first<=0;
    if (ok) {
        lab.timeline=malloc((size_t)count*sizeof(LabFrame));
        ok=lab.timeline && fread(lab.timeline,sizeof(LabFrame),count,f)==count && fgetc(f)==EOF;
    }
    fclose(f);
    if (!ok) { free(lab.timeline); lab.timeline=NULL; lab_message("Invalid replay input timeline"); return; }
    lab.first=first; lab.last=first+(int)count-1; lab.count=count;
    lab_read_stages();
    lab.seeds=lab_load("seeds.bin",(size_t)count*4);
    lab.prestate=lab_load("prestate.bin",(size_t)count*4*sizeof(LabPrestate));
    lab.processed=lab_load("processed.bin",(size_t)count*4*sizeof(LabProcessed));
    LabSpawn* spawn=lab_load("spawn.bin",sizeof lab.spawns);
    if(spawn){
        for(int port=0;port<4;port++) if(!lab.explicit_spawn[port])lab.spawns[port]=spawn[port];
        free(spawn);lab.had_spawn=true;
    }
    uint8_t* ucf=lab_load("ucf.bin",4);
    if(ucf){memcpy(lab.ucf,ucf,4);free(ucf);}
    else memset(lab.ucf,pc_is_ucf_enabled()?1:0,4);
}
static void lab_read_physical_fixture(void)
{
    free(lab.fixture_pads);lab.fixture_pads=NULL;lab.fixture_count=0;
    review.live_fixture=false;
    /* An isolated Windows test can supply physical reports without moving a
     * person's controller. Normal sessions never create this file. */
    FILE* fixture=lab_file("physical-input.bin","rb");
    if(fixture){
        char magic[8];int32_t first;uint32_t count;
        if(fread(magic,1,8,fixture)==8 && !memcmp(magic,"MLABPAD1",8) &&
           fread(&first,4,1,fixture)==1 && fread(&count,4,1,fixture)==1 && count && count<=LAB_MAX_FRAMES){
            LabPad* pads=malloc(count*sizeof *pads);
            if(pads && fread(pads,sizeof *pads,count,fixture)==count && fgetc(fixture)==EOF){
                lab.fixture_pads=pads;lab.fixture_first=first;lab.fixture_count=count;
            }else free(pads);
        }
        fclose(fixture);
    }
    if(lab.fixture_pads){
        FILE* live=lab_file("physical-live.bin","rb");
        if(live){review.live_fixture=true;fclose(live);}
    }
}

static uint32_t lab_u32(const uint8_t* p)
{
    return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
}
static float lab_float(const uint8_t* p)
{
    uint32_t bits=lab_u32(p); float value;
    memcpy(&value,&bits,sizeof value); return value;
}
static void lab_rules(StartMeleeData* d, const uint8_t* b)
{
    StartMeleeRules* r=&d->rules;
    r->match_kind=b[0]>>5; r->x0_3=(b[0]>>2)&7; r->timer_enabled=(b[0]>>1)&1; r->timer_counts_up=b[0]&1;
#define LAB_BIT(field,i,n) r->field=(b[i]>>(7-n))&1
    LAB_BIT(x1_0,1,0); LAB_BIT(x1_1,1,1); LAB_BIT(x1_2,1,2); LAB_BIT(x1_3,1,3);
    LAB_BIT(x1_4,1,4); LAB_BIT(x1_5,1,5); LAB_BIT(timer_shows_hours,1,6); LAB_BIT(friendly_fire,1,7);
    LAB_BIT(is_stock,2,0); LAB_BIT(x2_1,2,1); LAB_BIT(x2_2,2,2); LAB_BIT(single_button,2,3);
    LAB_BIT(disable_pausing,2,4); LAB_BIT(x2_5,2,5); LAB_BIT(x2_6,2,6); LAB_BIT(x2_7,2,7);
    LAB_BIT(x3_0,3,0); LAB_BIT(x3_1,3,1); LAB_BIT(x3_2,3,2); LAB_BIT(x3_3,3,3);
    LAB_BIT(x3_4,3,4); LAB_BIT(x3_5,3,5); LAB_BIT(x3_6,3,6); LAB_BIT(x3_7,3,7);
    LAB_BIT(x4_0,4,0); LAB_BIT(is_vs,4,1); LAB_BIT(x4_2,4,2); LAB_BIT(x4_3,4,3);
    LAB_BIT(x4_4,4,4); LAB_BIT(x4_5,4,5); LAB_BIT(x4_6,4,6); LAB_BIT(x4_7,4,7);
    LAB_BIT(x5_0,5,0); LAB_BIT(x5_1,5,1); LAB_BIT(x5_2,5,2); LAB_BIT(x5_3,5,3);
    LAB_BIT(x5_4,5,4); LAB_BIT(x5_5,5,5); LAB_BIT(x5_6,5,6); LAB_BIT(x5_7,5,7);
#undef LAB_BIT
    r->x6=b[6]; r->x7=b[7]; r->is_teams=b[8]; r->x9=b[9]; r->xA=b[10];
    r->item_freq=(int8_t)b[11]; r->sd_penalty=(int8_t)b[12]; r->xD=b[13];
    r->time_limit=lab_u32(b+16); r->x14=b[20]; r->x18=lab_u32(b+24);
    r->x20=((uint64_t)lab_u32(b+32)<<32)|lab_u32(b+36); r->it_kind=(int32_t)lab_u32(b+40);
    r->x2C=lab_float(b+44); r->x30=lab_float(b+48); r->game_speed=lab_float(b+52);
    for (int i=0;i<4;i++) {
        const uint8_t* s=b+0x60+0x24*i;
        if (!lab.port_present[i]) continue;
        PlayerInitData* p=&d->players[i];
        p->spawn_pos=(int8_t)s[5]; p->spawn_dir=(int8_t)s[6]; p->sub_color=s[7];
        p->handicap=s[8]; p->team=s[9]; p->damage=(s[16]<<8)|s[17];
        p->damage1=(s[18]<<8)|s[19]; p->hp=(s[20]<<8)|s[21];
        p->attack_ratio=lab_float(s+24); p->defense_ratio=lab_float(s+28); p->model_scale=lab_float(s+32);
    }
}
static void lab_read_slot(int i)
{
    char name[32], hdr[8]; uint32_t count;
    snprintf(name,sizeof name,"slot%d.pad",i+1);
    FILE* f=lab_file(name,"rb");
    if (!f) return;
    if (fread(hdr,1,8,f)==8 && !memcmp(hdr,"MLABSLO1",8) &&
        fread(&count,4,1,f)==1 && count<=LAB_MAX_FRAMES && count) {
        LabSlot* s=&lab.slots[i];
        s->pads=malloc((size_t)count*sizeof(LabPad));
        if(s->pads && fread(s->pads,sizeof(LabPad),count,f)==count) s->length=s->capacity=count;
        else { free(s->pads); s->pads=NULL; }
    }
    fclose(f);
}
void pc_lab_setup(StartMeleeData* start)
{
    const char* dir=getenv("MELEE_LAB_DIR");
    if (!dir || !*dir || lab.active) return;
    lab.dir=dir;
    lab.poster_job=getenv("MELEE_LAB_POSTERS")!=NULL;
    lab.promotion_frame=INT32_MIN;
    lab.online=-1;lab.frozen_stadium=-1;lab.assist=true;lab.speed=100; lab.slot=0; lab.opponent=0; lab.controlled=-1; lab.record_port=-1;
    lab.response_at=INT_MAX;
    lab.force_at=INT_MAX;
    lab.fork_frame=lab.fork_port=-1;
    lab.earliest_change=INT32_MAX;
    lab.selected_port=-1;lab.takeover_frame=-1;lab.preview_cue=lab.preload_first=lab.loaded_through=INT32_MIN;
    lab.authority_through=lab.stage_through=lab.attempt_stage_through=INT32_MAX;
    lab.end=INT32_MAX-1; lab.handoff=INT32_MAX;
    /* Only the practice opponent uses this stream. Rollback, replay seeds
     * and switching back to the same tape must not rewind it. */
    lab.choice_rng=SDL_GetPerformanceCounter();
    for (int i=0;i<4;i++) lab.forced_percent[i]=-1;
    for (int i=0;i<LAB_SLOT_COUNT;i++) { lab_read_slot(i); lab.weight[i]=1; }
    FILE* f=lab_file("setup.txt","rb");
    if (!f) { lab_message("Missing native session setup"); lab_status(true); return; }
    for(int i=0;i<6;i++) start->players[i].slot_type=Gm_PKind_NA;
    start->rules.match_kind=MatchKind_Stock;
    start->rules.is_stock=true;
    start->rules.time_limit=8*60;
    start->rules.timer_enabled=true;
    start->rules.stkind=32;
    char buf[256];
    while (fgets(buf,sizeof buf,f)) {
        int p,k,c,s,v; unsigned seed;float x,y,face;
        if(sscanf(buf,"player=%d,%d,%d,%d",&p,&k,&c,&s)==4) {
            if(p>=0 && p<4 && k>=0 && k<26 && c>=0 && c<32 && s>0 && s<100) {
                PlayerInitData* player=&start->players[p];
                player->ckind=k; player->color=c; player->stocks=s;
                player->slot=p+1; player->slot_type=Gm_PKind_Human;
                if(!lab.port_present[p]) lab.player_count++;
                lab.port_present[p]=1;
            }
        } else if(sscanf(buf,"spawn=%d,%f,%f,%f",&p,&x,&y,&face)==4 && p>=0 && p<4 && isfinite(x) && isfinite(y) && (face==1 || face==-1)){
            lab.spawns[p]=(LabSpawn){x,y,face};lab.had_spawn=true;lab.explicit_spawn[p]=true;
        } else if(sscanf(buf,"stage=%d",&v)==1 && v>0 && v<=St_Kind_Last) start->rules.stkind=v;
        else if(sscanf(buf,"human=%d",&v)==1 && v>=0 && v<4) lab.human=v;
        else if(sscanf(buf,"live_port=%d",&v)==1 && v>=0 && v<4) lab.live_port=v;
        else if(sscanf(buf,"start=%d",&v)==1) lab.start=v;
        else if(sscanf(buf,"end=%d",&v)==1) lab.end=v;
        else if(sscanf(buf,"handoff=%d",&v)==1) lab.handoff=v;
        else if(sscanf(buf,"online=%d",&v)==1)lab.online=v!=0;
        else if(sscanf(buf,"frozen_stadium=%d",&v)==1)lab.frozen_stadium=v!=0;
        else if(sscanf(buf,"adapter=%d",&v)==1)lab.adapter=v!=0;
        else if(sscanf(buf,"training_controls=%d",&v)==1)review.interactive=v!=0;
        else if(sscanf(buf,"hold_arrival=%d",&v)==1)lab.awaiting_host=v!=0;
        else if(sscanf(buf,"promotable=%d",&v)==1)lab.promotable=v!=0 && lab.poster_job;
        else if(sscanf(buf,"assist=%d",&v)==1)lab.assist=v!=0;
        else if(sscanf(buf,"seed=%u",&seed)==1) { lab.initial_seed=seed; lab.had_seed=true; }
    }
    fclose(f);
    if(lab.player_count!=2 || !lab.port_present[lab.human]) {
        lab_message("Use two valid fighter ports and select an occupied human port");lab_status(true);return;
    }
    lab_read_timeline();
    int32_t* limits=lab_load("limits.bin",sizeof(int32_t)*2);
    if(limits){
        lab.authority_through=limits[0];
        lab.stage_through=lab.attempt_stage_through=limits[1];
        free(limits);
    }
    lab_read_physical_fixture();
    if(lab.online<0)lab.online=lab.count!=0;
    if(!lab.count)memset(lab.ucf,1,sizeof lab.ucf);
    if(*lab.error){lab_status(true);return;}
    uint8_t* info=lab_load("game-info.bin",0x138);
    if(info){lab_rules(start,info);free(info);}
    if(lab.start<lab.first) lab.start=lab.first;
    if(lab.start>lab.last) lab.start=lab.last;
    lab.frame=lab.first-1; lab.high_observed=lab.frame; lab.pristine=true;
    lab.loop_start=lab.start;
    lab.target=lab.start; lab.seeking=1; lab.paused=false; lab.active=true;
    lab.handoff_armed=lab.handoff!=INT32_MAX;
    if(!lab.poster_job || lab.promotable) lab.observed=lab_file("observed.csv","wb");
    if(lab.observed) fputs("frame,port,character,state,x,y,facing,percent,stocks,action_frame,airborne,jumps,shield,hitlag\n",lab.observed);
    lab_status(true);
}
void pc_lab_match_begin(void)
{
    if(!lab.active)return;
    lab.in_match=true;
    if(lab.had_seed)*HSD_RandSeedPtr=lab.initial_seed;
}
static LabPad lab_sample(const PADStatus* pad)
{
    return (LabPad){(uint16_t)pad->button,pad->stickX,pad->stickY,pad->substickX,pad->substickY,pad->triggerLeft,pad->triggerRight};
}
static PADStatus lab_decode(LabPad p, bool attached)
{
    PADStatus out={0};
    out.err=attached?PAD_ERR_NONE:PAD_ERR_NO_CONTROLLER; out.button=p.buttons;
    out.stickX=p.x; out.stickY=p.y; out.substickX=p.cx; out.substickY=p.cy;
    out.triggerLeft=p.l; out.triggerRight=p.r; return out;
}
static void lab_take(LabCheckpoint* dst)
{
    if(!snapshot_take(&dst->data,lab.frame)) {dst->valid=false;return;}
    dst->frame=lab.frame; dst->valid=true; dst->original=lab.pristine;
    memcpy(dst->reflections,lab.reflections,sizeof lab.reflections);
    dst->corrected=lab.corrected;dst->first_corrected=lab.first_corrected;dst->last_corrected=lab.last_corrected;
    dst->stage_through=lab.attempt_stage_through;dst->fork_frame=lab.fork_frame;dst->fork_port=lab.fork_port;
}
/* A manual checkpoint can contain live inputs. The rollback snapshot owns
 * the game's memory, while the lab's input log belongs to the host. Keep both
 * together so seeking the source cannot overwrite an exported branch. */
static void lab_save_manual(void)
{
    size_t length = (size_t)(lab.frame - lab.first + 1);
    lab.saved.valid = false;
    if (length != lab.attempt_length) {
        lab_message("The input history for this checkpoint is incomplete");
        return;
    }
    LabFrame* inputs = length ? malloc(length * sizeof *inputs) : NULL;
    LabExtra* extras = length ? malloc(length * sizeof *extras) : NULL;
    if (length && (!inputs || !extras)) {
        free(inputs); free(extras);
        lab_message("Insufficient memory to save the input history");
        return;
    }
    lab_take(&lab.saved);
    if (!lab.saved.valid) {
        free(inputs); free(extras);
        lab_message("Cannot save while game assets are loading");
        return;
    }
    if (length) {
        memcpy(inputs, lab.attempt, length * sizeof *inputs);
        memcpy(extras, lab.extra, length * sizeof *extras);
    }
    free(lab.saved_inputs); free(lab.saved_extra);
    lab.saved_inputs = inputs;
    lab.saved_extra = extras;
    lab.saved_length = length;
    lab.start = lab.frame;
}
/* A read-only preview keeps its simulated input/RNG log in the host arrays
 * even when a rewind shortens the logical length. This includes a recorded
 * variation's regenerated suffix. Never use that shortcut after a live edit. */
static bool lab_has_preview_log(void)
{
    return (lab.preload_first!=INT32_MIN || lab.promotion_frame!=INT32_MIN) && !lab.input_log_edited;
}
static LabCheckpoint* lab_persistent_checkpoint(int target,int minimum);
static bool lab_prefix_checkpoint(LabCheckpoint* cp);
static bool lab_restore_prefix_log(LabCheckpoint* cp,size_t count);
static bool lab_grow(void** data,size_t* capacity,size_t required,size_t elem);
static bool lab_restore(LabCheckpoint* cp)
{
    if(!cp || !cp->valid || snapshot_unusable(&cp->data) ||
       aurora_dvd_inflight()>0 || aurora_arq_inflight()>0) return false;
    size_t prefix=(size_t)(cp->frame-lab.first+1);
    if(lab_prefix_checkpoint(cp) &&
       (!lab_grow((void**)&lab.attempt,&lab.attempt_capacity,prefix,sizeof(LabFrame)) ||
        !lab_grow((void**)&lab.extra,&lab.extra_capacity,prefix,sizeof(LabExtra))))return false;
    if(prefix>lab.attempt_capacity || prefix>lab.extra_capacity ||
       (cp==&lab.saved && prefix!=lab.saved_length))return false;
    bool intr=OSDisableInterrupts();
    PadLibData pad=HSD_PadLibData;
    HSD_PadData queue[8];
    if(pad.qnum>8 || !pad.queue){OSRestoreInterrupts(intr);return false;}
    memcpy(queue,pad.queue,pad.qnum*sizeof *queue);
    snapshot_restore(&cp->data);
    extern void pc_training_reset_vertices(void);
    pc_training_reset_vertices();
    lab.scene_changed=true; /* Even a restore to the same frame may replace its inputs. */
    memcpy(pad.queue,queue,pad.qnum*sizeof *queue);
    pad.rumble_info=HSD_PadLibData.rumble_info;
    HSD_PadLibData=pad;
    OSRestoreInterrupts(intr);
    bool restored_log=lab_restore_prefix_log(cp,prefix);
    if(!review.transition && cp==&lab.saved && prefix){
        memcpy(lab.attempt,lab.saved_inputs,prefix*sizeof *lab.attempt);
        memcpy(lab.extra,lab.saved_extra,prefix*sizeof *lab.extra);
    }else if(!review.transition && cp->original && !restored_log &&
             !lab_has_preview_log() && lab.timeline && prefix && prefix<=lab.count){
        memcpy(lab.attempt,lab.timeline,prefix*sizeof(*lab.attempt));
        for(size_t i=0;i<prefix;i++){
            if(lab.processed)memcpy(lab.extra[i].inputs,&lab.processed[i*4],sizeof(lab.extra[i].inputs));
            if(lab.seeds)lab.extra[i].seed=lab.seeds[i];
            if(lab.assist && lab.prestate)memcpy(lab.extra[i].pre,&lab.prestate[i*4],sizeof(lab.extra[i].pre));
        }
    }
    memcpy(lab.reflections,cp->reflections,sizeof lab.reflections);lab.frame=cp->frame;lab.pristine=cp->original;lab.step_count=0;
    lab.attempt_stage_through=cp->stage_through;lab.fork_frame=cp->fork_frame;lab.fork_port=cp->fork_port;
    lab.corrected=cp->corrected;lab.first_corrected=cp->first_corrected;lab.last_corrected=cp->last_corrected;
    lab.attempt_length=prefix;
    if(prefix)lab.current=lab.attempt[prefix-1];
    return true;
}
static LabCheckpoint* lab_source(int target, bool original)
{
    LabCheckpoint* candidates[3+LAB_HISTORY+LAB_PRELOAD_SLOTS]={&lab.initial,&lab.anchor,&lab.saved};
    for(int i=0;i<LAB_PRELOAD_SLOTS;i++)candidates[3+LAB_HISTORY+i]=&lab.preload[i];
    for(int i=0;i<LAB_HISTORY;i++)candidates[3+i]=&lab.history[i];
    LabCheckpoint* best=NULL;
    for(int i=0;i<3+LAB_HISTORY+LAB_PRELOAD_SLOTS;i++){
        LabCheckpoint* c=candidates[i];
        /* Past a saved input prefix the suffix is simulated afresh. Restore
         * from the last authoritative prefix so its RNG/prestates can be
         * regenerated along with the pixels on a later rewind. */
        if(c->valid && (!original || (c->original && (c->frame<=lab.authority_through || lab_has_preview_log()))) && c->frame<=target && (!best || c->frame>best->frame))best=c;
    }
    LabCheckpoint* persistent=lab_persistent_checkpoint(target,best?best->frame:lab.first-1);
    return persistent?persistent:best;
}
static void lab_reset_gate(void);
static void lab_inspect_live(void);
static void lab_switch_streams(void);
static void lab_clear_attempt_edits(void);
typedef enum { LAB_SEEK, LAB_RETRY, LAB_REPEAT, LAB_CHECKPOINT } LabSeekMode;
static void lab_seek(int target,bool resume,LabSeekMode mode)
{
    lab.response_active=lab.response_paused=false;
    if(mode==LAB_RETRY || mode==LAB_REPEAT)lab.force_suppressed=false;
    bool named=mode==LAB_RETRY && named_retry.source;
    if(named){
        target=lab.loop_start;
        if(named_retry.source==2){
            named_retry.pending=true;named_retry.generation++;named_retry.resume=resume;
            lab.hold_tape=lab.paused=lab.dirty=true;
            lab.seeking=lab.stepping=lab.should_resume=false;
            return;
        }
    }
    lab_leave_review();
    bool retry=mode!=LAB_SEEK;
    bool manual_retry=(mode==LAB_RETRY && !named) || mode==LAB_CHECKPOINT || (mode==LAB_REPEAT && !lab.timeline);
    aurora_training_hide();
    if(target<lab.first)target=lab.first;
    if(lab.timeline && target>lab.last && !(manual_retry && lab.saved.valid && lab.saved.frame==target))target=lab.last;
    if(!lab.timeline && target>lab.first+LAB_MAX_FRAMES-1)target=lab.first+LAB_MAX_FRAMES-1;
    bool custom=manual_retry && lab.saved.valid && lab.saved.frame==target;
    LabCheckpoint* previous=custom ? &lab.saved : lab_source(target,true);
    /* A wider lookback needs a contiguous pass through the missing frames.
     * Reusing a later old snapshot here would bypass its new seek checkpoints. */
    if(lab.pristine && lab.preload_first!=INT32_MIN && lab.loaded_through<lab.preload_end &&
       target>=lab.preload_first && lab.frame<=lab.loaded_through+1 && target>lab.frame &&
       previous && previous->frame>lab.frame)previous=NULL;
    if((custom || !lab.pristine || lab.frame>target || (previous && previous->frame>lab.frame)) &&
       !lab_restore(previous)) {
        lab_message("Checkpoint unavailable during a stage load; retry the seek");return;
    }
    if(named){
        lab_clear_attempt_edits();
        named_retry.pending=true;named_retry.generation++;named_retry.resume=resume;
    }
    /* Rebuild the recorded prefix through the cue. The retried attempt
     * receives the user's selected input sources starting on its next tick. */
    lab_reset_input_routes(retry ? replay_input.muted : 0,target);
    if(!retry){lab.gated=false;lab.selected_port=-1;}
    lab.takeover_frame=-1;
    if(lab.gated)lab_reset_gate();
    lab.controlled=-1;lab.target=target;lab.seeking=true;lab.paused=false;lab.stepping=false;
    lab.should_resume=resume;lab.handoff_armed=lab.handoff!=INT32_MAX;
    if(resume)review.mode=false;
    lab.restore_control=manual_retry;
    if(!retry)lab.record_port=-1;
    lab.dirty=true;
}
static void lab_finish_seek(void)
{
    if(lab.frame<lab.target)return;
    frozen_pad.rebuilding_frame=INT32_MIN;
    lab.seeking=false;review.transition=false;lab.paused=!(lab.should_resume || lab.stepping);
    if(lab.pristine && lab.preload_first!=INT32_MIN && lab.frame==lab.preload_first && lab.loaded_through<lab.frame){
        lab.loaded_through=lab.frame;
        lab_take(&lab.preload[0]);lab.preload_next=lab.preload[0].valid ? 1 : 0;
    }
    if(!lab.poster_job && lab.preview_cue==INT32_MIN && lab.frame==lab.loop_start && lab.pristine && (!lab.anchor.valid || lab.anchor.frame!=lab.frame))
        lab_take(&lab.anchor);
    if(!lab.gated && lab.restore_control && (lab.handoff==INT32_MAX || lab.frame>=lab.handoff))
        lab.controlled=lab.human;
    lab.restore_control=false;
    /* A checkpoint can arrive exactly at its target without another game tick.
     * Publish the actual restored fighters before the desktop presents them. */
    if(!lab.poster_job)lab_inspect_live();
    lab.dirty=true;
}

/* Only the isolated image worker uses this list. Keep simulation paused on each
 * requested frame until the GPU copy for that exact draw completes. Intervening
 * inputs run through the ordinary headless seek path. */
static void lab_end_filmstrip(void)
{
    fclose(lab.filmstrip);
    lab.filmstrip=NULL;
    lab.sample_submitted=false;
    lab.dirty=true;
}

static void lab_next_sample(void)
{
    int target;
    int parsed=fscanf(lab.filmstrip,"%d",&target);
    if(parsed!=1){
        if(!feof(lab.filmstrip))lab_message("Invalid scrub frame list");
        lab_end_filmstrip();
        return;
    }
    if(target<lab.first || target>lab.last || target<=lab.sample_frame){
        lab_message("Scrub frame list must be in ascending replay order");
        lab_end_filmstrip();
        return;
    }
    lab.sample_frame=target;
    lab.sample_submitted=false;
    lab_seek(target,false,LAB_SEEK);
}

static void lab_update_filmstrip(void)
{
    if(lab.error[0]){
        lab_end_filmstrip();
        return;
    }
    if(lab.seeking || !lab.paused || lab.frame!=lab.sample_frame)return;
    if(!lab.sample_submitted){
        aurora_training_request_scrub(lab.frame);
        lab.sample_submitted=true;
        return;
    }
    int result=aurora_training_scrub_result();
    if(result<0){
        lab_message("Could not save the rendered scrub frame");
        lab_end_filmstrip();
    }else if(result>0){
        lab_next_sample();
    }
}
static bool lab_grow(void** data,size_t* capacity,size_t required,size_t elem)
{
    if(required<=*capacity)return true;
    if(required>LAB_MAX_FRAMES)return false;
    size_t n=*capacity ? *capacity*2 : 1024;
    if(n<required)n=required;
    if(n>LAB_MAX_FRAMES)n=LAB_MAX_FRAMES;
    void* updated=realloc(*data,n*elem);
    if(!updated)return false;
    *data=updated;*capacity=n;return true;
}
/* Keep the saved loop intact while the recording slot receives new frames
 * and paused edits. Cancelling the loop never removes inputs from the take. */
static LabSlot lab_previous_slot;

static bool lab_write_slot(int index,const LabSlot* slot)
{
    FILE* f=lab_file("slot.tmp","wb");
    if(!f){lab_message("Cannot save the opponent recording");return false;}
    uint32_t n=(uint32_t)slot->length;
    bool ok=fwrite("MLABSLO1",1,8,f)==8 && fwrite(&n,4,1,f)==1 &&
        (!n || fwrite(slot->pads,sizeof(LabPad),n,f)==n);
    if(fclose(f)!=0)ok=false;
    char name[32];snprintf(name,sizeof name,"slot%d.pad",index+1);
    if(!ok || !lab_replace("slot.tmp",name)){
        lab_message("Cannot finish saving recording slot");return false;
    }
    return true;
}
static void lab_finish_recording(bool save)
{
    if(!lab.recording)return;
    LabSlot* slot=&lab.slots[lab.slot];
    if(save && !slot->length)lab_message("No frames recorded. The saved loop is unchanged.");
    if(save && slot->length && lab_write_slot(lab.slot,slot)){
        free(lab_previous_slot.pads);
    }else{
        free(slot->pads);
        *slot=lab_previous_slot;
    }
    lab_previous_slot=(LabSlot){0};
    lab.recording=false;lab.paused=true;lab.dirty=true;
}
static void lab_stop_recording(void)
{
    /* Only the explicit stoprecord command can replace a saved loop. */
    lab_finish_recording(false);
}
static void lab_export(void)
{
    if(!lab_export_future_inputs()){lab_message("Cannot export future controller inputs");return;}
    uint32_t n=(uint32_t)lab.attempt_length;
    if(!n){lab_message("No played frames to export");return;}
    const char* tmp[]={"attempt-processed.tmp","attempt-seeds.tmp","attempt-prestate.tmp"};
    const char* paths[]={"attempt-processed.bin","attempt-seeds.bin","attempt-prestate.bin"};
    for(int j=0;j<3;j++){
        FILE* out=lab_file(tmp[j],"wb");
        if(!out){lab_message("Cannot create attempt input sidecar");return;}
        bool wrote=true;
        for(size_t i=0;i<n && wrote;i++){
            const LabExtra* e=&lab.extra[i];
            const void* d=j==0?(const void*)e->inputs : j==1?(const void*)&e->seed : (const void*)e->pre;
            size_t sz=j==0?sizeof e->inputs:j==1?sizeof e->seed:sizeof e->pre;
            wrote=fwrite(d,1,sz,out)==sz;
        }
        if(fclose(out)!=0 || !wrote || !lab_replace(tmp[j],paths[j])){lab_message("Cannot finish attempt input sidecar");return;}
    }
    /* A source-assisted continuation is valid for the captured prefix only.
     * Preserve the inherited stage cutoff across repeated forks. */
    int32_t limits[2]={lab.frame,lab.attempt_stage_through};
    FILE* bounds=lab_file("attempt-limits.tmp","wb");
    if(!bounds){lab_message("Cannot write attempt limits");return;}
    bool wrote_limits=fwrite(limits,sizeof limits,1,bounds)==1;
    if(fclose(bounds)!=0 || !wrote_limits || !lab_replace("attempt-limits.tmp","attempt-limits.bin")){
        lab_message("Cannot publish attempt limits");return;
    }
    FILE* f=lab_file("attempt.tmp","wb");
    if(!f){lab_message("Cannot create the attempt file");return;}
    bool ok=fwrite("MLABPAD1",1,8,f)==8 && fwrite(&lab.first,4,1,f)==1 &&
        fwrite(&n,4,1,f)==1 && fwrite(lab.attempt,sizeof(LabFrame),n,f)==n;
    if(fclose(f)!=0)ok=false;
    if(!ok || !lab_replace("attempt.tmp","attempt.bin"))lab_message("Cannot finish exporting the attempt");
}
static int lab_other(void)
{
    int human=lab.controlled>=0?lab.controlled:lab.human;
    for(int i=0;i<4;i++)if(i!=human && lab.port_present[i])return i;
    return human;
}
static void lab_reset_reactions(void);
static void lab_pick_variation(void)
{
    lab_reset_reactions();
    unsigned total=0;
    for(int i=0;i<LAB_SLOT_COUNT;i++)if(lab.slots[i].length)total+=lab.weight[i];
    if(!total){lab.variation=-1;return;}
    unsigned draw=SDL_rand_r(&lab.choice_rng,total);
    for(int i=0;i<LAB_SLOT_COUNT;i++)if(lab.slots[i].length){
        if(draw<(unsigned)lab.weight[i]){lab.variation=i;return;}
        draw-=lab.weight[i];
    }
}
/* Digital buttons, both stick directions and the two analog shoulders have
 * independent edges. A button already held on selection cannot trigger it,
 * and releasing it does not take over. Hysteresis rejects adapter drift. */
static bool lab_physical(int frame, LabPad* sample, int* device)
{
    *sample=(LabPad){0};*device=-1;
    if(lab.fixture_pads){
        if(review.live_fixture){
            FILE* live=lab_file("physical-live.bin","rb");
            bool ok=live && fread(sample,sizeof *sample,1,live)==1;
            if(live)fclose(live);
            if(ok)*device=0;
            return ok;
        }
        int64_t i=(int64_t)frame-lab.fixture_first;
        if(i>=0 && i<lab.fixture_count)*sample=lab.fixture_pads[i];
        *device=0;return true;
    }
    PADStatus pad={0};
    if(lab.adapter){
        for(int p=0;p<4;p++)if(pc_gcadapter_status(p,&pad)){
            *device=p;*sample=lab_sample(&pad);return true;
        }
        return false;
    }
    PADStatus ports[4]={{0}};
    PADRead(ports);
    if(ports[lab.live_port].err!=PAD_ERR_NONE)return false;
    *device=lab.live_port;*sample=lab_sample(&ports[lab.live_port]);return true;
}
static uint32_t lab_input_mask(LabPad p,uint32_t previous)
{
    uint32_t mask=p.buttons & 0x1f7f;
    if(review.interactive)mask &= ~LAB_TRANSPORT_BUTTONS;
    const int axes[10]={p.x,-p.x,p.y,-p.y,p.cx,-p.cx,p.cy,-p.cy,p.l,p.r};
    for(int i=0;i<10;i++){
        uint32_t bit=1u<<(i+16);
        int threshold=(previous & bit)?16:(i>=8 ? 36 : 23);
        if(axes[i]>=threshold)mask|=bit;
    }
    return mask;
}
static void lab_reset_gate(void)
{
    LabPad sample;
    lab.input_connected=lab_physical(lab.frame,&sample,&lab.input_device);
    lab.input_latch=lab_input_mask(sample,0);
}
static bool lab_first_input(LabPad sample,bool connected,int device,int frame)
{
    uint32_t mask=lab_input_mask(sample,lab.input_latch);
    bool edge=connected && lab.input_connected && device==lab.input_device &&
        frame>=lab.earliest_input && (mask & ~lab.input_latch)!=0;
    lab.input_connected=connected;lab.input_device=device;lab.input_latch=mask;
    return edge;
}
static void lab_take_control(int frame)
{
    lab.controlled=lab.selected_port;lab.takeover_frame=frame;
    lab.dirty=true;
}
static void lab_changed_at(int frame,int port)
{
    if(frame<lab.earliest_change)lab.earliest_change=frame;
    if(lab.pristine){lab.fork_frame=frame;lab.fork_port=port;}
    if(review.retained && (review.fork_port<0 || frame<review.fork)){review.fork=frame;review.fork_port=port;}
    lab.pristine=false;lab.input_log_edited=true;
    if(frame-1<lab.attempt_stage_through)lab.attempt_stage_through=frame-1;
}
static unsigned lab_new_input_routes(int frame)
{
    unsigned ports=0;
    for(int p=0;p<4;p++){
        unsigned bit=1u<<p;
        if((replay_input.changed & bit) && frame>=replay_input.first[p] && frame>replay_input.written[p])
            ports|=bit;
    }
    return ports;
}
static void lab_set_replay_input(int port,bool enabled)
{
    if(!lab.ready || lab.parked || lab.poster_job || lab.seeking || !lab.timeline || lab.recording){
        lab_message("Wait for replay playback before changing fighter inputs");return;
    }
    unsigned bit=1u<<port;
    if(((replay_input.muted & bit)==0)==enabled && !(enabled && lab.controlled==port))return;
    if(enabled)replay_input.muted &= ~bit;else replay_input.muted |= bit;
    replay_input.changed|=bit;
    replay_input.first[port]=lab.frame+1;replay_input.written[port]=lab.frame;
    if(enabled && (lab.controlled==port || (lab.gated && lab.selected_port==port))){
        if(!lab.gated)lab.earliest_input=lab.first;
        lab.gated=true;lab.selected_port=lab.human=port;
        lab.controlled=lab.takeover_frame=-1;lab.force_suppressed=true;
        review.overdub=false;
        lab.handoff_armed=false;lab_reset_gate();
    }
}
#include "frame_transport.inc"
#include "frame_inputs.inc"

/* Live ownership also replaces old edits and processed samples. A neutral
 * report after the first button release still belongs to the controller. */
static void lab_use_live_input(LabFrame* value,int port,int frame,LabPad pad)
{
    lab_replace_old_frame_edit(frame,port);
    value->ports[port]=pad;
    replay_input.live_tick|=1u<<port;
    lab_changed_at(frame,port);
}

static void lab_clear_attempt_edits(void)
{
    bool manual=lab.saved.valid;
    if(lab.earliest_change!=INT32_MAX)lab_invalidate_frame_history(lab.earliest_change);
    /* The explicit manual checkpoint owns a copy of its attempted inputs. */
    lab.saved.valid=manual;
    lab_pad_edit_count=0;
    lab.earliest_change=INT32_MAX;
}

/* The published variation owns the edited inputs. Park the parent's process
 * on its own immutable tape and retain only the history shared with that tape.
 * Even a Retry followed by a second fork must respect the first ever change. */
static bool lab_restore_parent(int target)
{
    if(!lab.timeline || !lab.ready || lab.seeking || lab.parked ||
       target<lab.first || target>lab.last){
        lab_message("The parent recording cannot be parked here");return false;
    }
    int before=target<lab.earliest_change ? target : lab.earliest_change-1;
    LabCheckpoint* cp=lab_source(before,true);
    while(cp && snapshot_unusable(&cp->data))cp=lab_source(cp->frame-1,true);
    lab_leave_review();
    /* The untouched prefix includes regenerated seeds and processed inputs
     * that may be absent from a named parent's recorded suffix. */
    review.transition=true;
    bool restored=lab_restore(cp);
    review.transition=false;
    if(!restored){lab_message("No clean checkpoint is available for the parent");return false;}

    lab_reset_input_routes(0,target);
    lab_invalidate_frame_history(lab.earliest_change);
    lab_pad_edit_count=0;
    lab.saved.valid=false;
    lab.earliest_change=INT32_MAX;
    lab.return_to_cue=false;lab.preview_cue=INT32_MIN;
    if(lab.loaded_through>lab.frame)
        lab.loaded_through=lab.frame<lab.preload_first ? lab.preload_first-1 : lab.frame;
    lab.preload_next=0;
    while(lab.preload_next<LAB_PRELOAD_SLOTS && lab.preload[lab.preload_next].valid)
        lab.preload_next++;
    review.mode=false;
    lab.gated=lab.handoff_armed=lab.restore_control=false;
    lab.controlled=lab.selected_port=lab.takeover_frame=lab.record_port=-1;
    lab.handoff=INT32_MAX-1;lab.start=lab.loop_start;
    lab.target=target;lab.seeking=true;lab.should_resume=lab.stepping=false;
    lab.awaiting_host=true;
    return true;
}

#include "training_disk.inc"
#include "training_variations.inc"

static bool lab_set_response(const char* cmd,int arg);
static void lab_inspect_boxes(int on);
static void lab_command(const char* cmd,int a,int b)
{
    lab.error[0]=0;lab.dirty=true;
    if(!strcmp(cmd,"holdtape")){
        if(a){
            lab_stop_recording();
            review.held_direction=0;review.repeating=false;review.read=review.write;
            frozen_pad.down_pending=false;
            lab.paused=!lab.seeking;lab.should_resume=lab.stepping=false;
        }else if(lab.hold_tape){
            review.connected=false;
            if(lab.gated && lab.controlled<0)lab_reset_gate();
        }
        lab.hold_tape=a!=0;
        return;
    }
    if(!strcmp(cmd,"switchtape")){lab_switch_tape(a,b);return;}
    if(!strcmp(cmd,"retrybase") && a>=0 && a<=2){named_retry.source=a;return;}
    if(!strcmp(cmd,"mixtracks")){lab.mix_tracks=a!=0;return;}
    if(!strcmp(cmd,"inputfrom")){lab.earliest_input=a;return;}
    if(!strcmp(cmd,"forceat")){
        if(lab.force_at!=a)lab.force_suppressed=false;
        lab.force_at=a;return;
    }
    if(!strcmp(cmd,"responseat")){
        if(lab.response_at!=a)lab.response_active=false;
        lab.response_at=a;return;
    }
    if(!strcmp(cmd,"responsehistory")){
        if(lab.gated && lab.response_at!=INT_MAX && a>=lab.first && a<=b && b<=lab.last){
            lab.response_active=true;lab.record_origin=a;lab.response_tape_through=b;
        }
        return;
    }
    if(!strcmp(cmd,"responseslot")){
        if(lab.response_active && lab.opponent==6 && a>=0 && a<=LAB_SLOT_COUNT)lab.variation=a-1;
        return;
    }
    if(!strcmp(cmd,"ackretry")){if(a==named_retry.generation)named_retry.pending=false;return;}
    if(!strcmp(cmd,"loadcheckpoint")){
        if(!lab.saved.valid){lab_message("Set a checkpoint first");return;}
        lab_stop_recording();lab_pick_variation();lab_seek(lab.saved.frame,false,LAB_CHECKPOINT);return;
    }
    if(!strcmp(cmd,"replayinput") && a>=0 && a<4 && lab.port_present[a] && (b==0 || b==1)){
        lab_set_replay_input(a,b!=0);return;
    }
    if(!strcmp(cmd,"savestate")){lab_save_tape_state();lab_pump_writes(true);return;}
    if(!strcmp(cmd,"flushstates")){lab_pump_writes(true);return;}
    if(lab_set_response(cmd,a))return;
    if(!strcmp(cmd,"editport")){
        if(a< -1 || a>3 || (a>=0 && !lab.port_present[a])){lab_message("Choose an occupied fighter");return;}
        if(frozen_pad.editor_port!=a){frozen_pad.editor_port=a;frozen_pad.last_port=-1;}
        return;
    }
    if(!strcmp(cmd,"literalpad")){
        if(a && (!lab.ready || lab.poster_job || lab.parked || (!lab.paused && !lab_edit_rebuilding()))){
            lab_message("Pause to edit D-pad and Start");return;
        }
        frozen_pad.literal=a!=0;frozen_pad.down_pending=false;review.held_direction=0;
        return;
    }
    if(!strcmp(cmd,"discardfrom")){lab_discard_inputs_from(a,b);return;}
    if(!strcmp(cmd,"filmstrip")){
        if(!lab.poster_job || lab.promotable || !lab.timeline || lab.filmstrip || !lab.ready){
            lab_message("Scrub frames require an idle image worker");return;
        }
        lab.filmstrip=lab_file("scrub-frames.txt","r");
        if(!lab.filmstrip){lab_message("Missing scrub frame list");return;}
        lab.sample_frame=INT32_MIN;
        lab_next_sample();
        return;
    }
    if(!strcmp(cmd,"promote")){
        if(!lab.promotable || !lab.ready || lab.parked || lab.seeking || !lab.pristine ||
           !lab.timeline || !lab.observed || lab.attempt_length!=(size_t)(lab.frame-lab.first+1)){
            lab_message("The replay is not ready to enter practice");return;
        }
        /* Commands run between simulation ticks. Keep the actual game, the
         * sampled input/RNG prefix and the warm checkpoints in place. */
        lab.promotion_frame=lab.frame;
        lab.promotable=lab.poster_job=false;
        lab.return_to_cue=false;
        lab.preview_cue=lab.preload_first=lab.loaded_through=INT32_MIN;
        lab.paused=true;lab.stepping=lab.should_resume=false;
        lab.adapter=a!=0;
        if(lab.adapter)pc_gcadapter_start_training();
        fflush(lab.observed);
        lab_inspect_live();
        return;
    }
    if(!strcmp(cmd,"sourcepark")){
        if(!lab_restore_parent(a))return;
        lab.parked_seek=true;
        a=1;cmd="park";
    }
    if(!strcmp(cmd,"park")){
        bool park=a!=0;
        if(park==lab.parked)return;
        review.connected=false;review.read=review.write;review.held_direction=0;
        if(park){
            frozen_pad.editor_port=-1;frozen_pad.last_port=-1;
            frozen_pad.literal=frozen_pad.down_pending=false;
            bool keep_image=lab.paused && !lab.parked_seek && !lab.seeking &&
                            lab.drawn_paused && !lab.scene_changed && lab.frame==lab.drawn_frame;
            aurora_training_set_parked(true,keep_image);
            lab_stop_recording();
            lab.paused=!lab.parked_seek;lab.should_resume=false;lab.stepping=false;
            if(lab.adapter)pc_gcadapter_shutdown();
        }else{
            aurora_training_set_parked(false,false);
            lab.parked_seek=false;
            lab.paused=!lab.seeking;
            if(lab.adapter){
                pc_gcadapter_start();
                if(lab.gated && lab.controlled<0)lab_reset_gate();
            }
        }
        lab.parked=park;
        return;
    }
    if(!strcmp(cmd,"backstep")){lab_queue_step(-1);return;}
    if(!strcmp(cmd,"step")){lab_queue_step(1);return;}
    if(!strcmp(cmd,"boxes")){lab_inspect_boxes(a);return;}
    // Transport intent applies at the seek destination. Parking suspends the
    // simulation itself, including any seek that happened to be in progress.
    if(!strcmp(cmd,"pause")){
        review.held_direction=0;review.read=review.write;
        /* The same frozen state as Start, so a retry stays on the first frame. */
        if(!lab.parked)review.mode=true;
        lab.paused=lab.parked || !lab.seeking;lab.should_resume=lab.stepping=false;
        return;
    }
    if(!strcmp(cmd,"play")){
        if(!lab.parked){
            frozen_pad.literal=frozen_pad.down_pending=false;
            lab.paused=false;
            review.read=review.write;review.mode=lab.stepping=false;
            lab.should_resume=true;
        }
        return;
    }
    if(!strcmp(cmd,"preload") && b>=a){
        if(a<lab.first)a=lab.first;
        if(b>lab.last)b=lab.last;
        if(b>=a && (lab.preload_first!=a || lab.preload_end!=b)){
            for(int i=0;i<LAB_PRELOAD_SLOTS;i++)lab.preload[i].valid=false;
            lab.preload_first=a;lab.preload_end=b;lab.preload_next=0;lab.loaded_through=a-1;
        }
        return;
    }
    if(!strcmp(cmd,"endwarm")){
        /* The complete pre-roll stays seekable. Live retry and inspection now
         * own their regular anchor, including a zero-length clip. */
        lab.return_to_cue=false;lab.preview_cue=INT32_MIN;lab.awaiting_host=false;
        return;
    }
    if(!strcmp(cmd,"cue") && lab.preload_first!=INT32_MIN){
        if(a<lab.preload_first)a=lab.preload_first;
        if(a>lab.preload_end)a=lab.preload_end;
        if(a!=lab.preview_cue)lab.anchor.valid=false;
        lab.preview_cue=a;
        lab.return_to_cue=lab.loaded_through<lab.preload_end;
        return;
    }
    if(!strcmp(cmd,"speed") && (a==25 || a==50 || a==100 || a==200 || a==400)){lab.speed=a;return;}
    if(!strcmp(cmd,"anchor")){
        lab.loop_start=lab.start=a<lab.first?lab.first:(a>lab.last?lab.last:a);
        lab.saved.valid=false;
        if(lab.preview_cue==INT32_MIN && (!lab.anchor.original || lab.anchor.frame!=lab.start))lab.anchor.valid=false;
        return;
    }
    if(!strcmp(cmd,"human") && a>=0 && a<4 && lab.port_present[a]){lab.human=a;return;}
    if(!strcmp(cmd,"handoff")){lab.handoff=a;lab.handoff_armed=true;return;}
    if(!strcmp(cmd,"disarm")){
        lab.response_active=false;
        review.overdub=false;
        lab.gated=false;lab.selected_port=-1;lab.controlled=-1;lab.takeover_frame=-1;
        lab.handoff=INT32_MAX-1;lab.handoff_armed=false;return;
    }
    if((!strcmp(cmd,"arm") || !strcmp(cmd,"arm_at")) && a>=0 && a<4 && lab.port_present[a]){
        if(lab.selected_port!=a)lab.force_suppressed=false;
        lab.response_active=false;
        review.overdub=false;
        lab_stop_recording();lab.gated=true;lab.selected_port=lab.human=a;
        lab.controlled=-1;lab.earliest_input=!strcmp(cmd,"arm_at")?b:lab.first;
        lab.handoff=INT32_MAX-1;lab.handoff_armed=false;lab.takeover_frame=-1;
        lab_reset_gate();return;
    }
    if(!strcmp(cmd,"loop")){lab.looping=a!=0;return;}
    if(!strcmp(cmd,"end")){lab.end=a;return;}
    if(!strcmp(cmd,"opponent") && a>=0 && a<=18){
        if(lab.opponent!=a)lab.response_active=false;
        lab.opponent=a;return;
    }
    if(!strcmp(cmd,"weight") && a>=1 && a<=6 && b>=0 && b<=100){lab.weight[a-1]=b;return;}
    if(!strcmp(cmd,"slot") && a>=1 && a<=6){
        lab_stop_recording();
        if(lab.slot!=a-1)lab.response_active=false;
        lab.slot=a-1;return;
    }
    if(!strcmp(cmd,"reloadslots")){
        if(lab.recording){lab_message("Stop the current recording before changing situations");return;}
        for(int i=0;i<LAB_SLOT_COUNT;i++){
            free(lab.slots[i].pads);memset(&lab.slots[i],0,sizeof lab.slots[i]);
            lab.weight[i]=1;lab_read_slot(i);
        }
        lab_pick_variation();return;
    }
    if(!strcmp(cmd,"stoprecord")){lab_finish_recording(true);return;}
    if(!strcmp(cmd,"cancelrecord")){lab_stop_recording();return;}
    if(!strcmp(cmd,"clearslot") && a>=1 && a<=LAB_SLOT_COUNT){
        if(lab.recording){lab_message("Stop recording before clearing a loop");return;}
        /* A header-only file tells the desktop to clear its persistent copy. */
        LabSlot empty={0};
        if(lab_write_slot(a-1,&empty)){
            free(lab.slots[a-1].pads);
            lab.slots[a-1]=empty;
        }
        return;
    }
    if(!strcmp(cmd,"record") || !strcmp(cmd,"recordport")){
        lab.response_active=false;
        lab_stop_recording();
        int p=!strcmp(cmd,"record")?lab_other():a;
        if(p<0 || p>3 || !lab.port_present[p]){lab_message("Choose an occupied fighter port");return;}
        lab.gated=false;lab.selected_port=-1;lab.takeover_frame=-1;
        review.mode=false;review.read=review.write;
        lab.record_port=p;lab.recording=true;lab.record_origin=lab.frame+1;
        lab_previous_slot=lab.slots[lab.slot];
        lab.slots[lab.slot]=(LabSlot){0};
        lab.controlled=-1;lab.handoff_armed=false;lab.seeking=false;lab.paused=false;return;
    }
    if(!strcmp(cmd,"inspectframe")){
        if(!lab.ready || lab.parked || lab.poster_job)return;
        int last=lab_recorded_through();if(lab.timeline && lab.last>last)last=lab.last;
        if(!lab.timeline)last=lab.first+LAB_MAX_FRAMES-1;
        int target=a<lab.first?lab.first:(a>last?last:a);
        lab_stop_recording();
        if(lab_rewind_frame(target,target)){
            /* An absolute scrub supersedes earlier frame taps, including
             * those queued while the previous seek was still in flight. */
            review.read=review.write;
            review.held_direction=0;review.repeating=false;
            frozen_pad.down_pending=false;
            /* The cursor may cross a recorded intervention. Read its inputs
             * from the tape and wait for a new edge on the selected side. */
            lab.controlled=lab.takeover_frame=-1;
            if(lab.gated)lab_reset_gate();
        }
        return;
    }
    if(!strcmp(cmd,"seek") || !strcmp(cmd,"watch") || !strcmp(cmd,"retry") || !strcmp(cmd,"repeat")){
        lab_stop_recording();
        LabSeekMode mode=!strcmp(cmd,"retry") ? LAB_RETRY : !strcmp(cmd,"repeat") ? LAB_REPEAT : LAB_SEEK;
        int target=!strcmp(cmd,"seek") ? a : (mode==LAB_REPEAT && lab.timeline ? lab.loop_start : lab.start);
        lab_pick_variation();lab_seek(target,strcmp(cmd,"seek")!=0 && !(mode==LAB_RETRY && review.mode),mode);
        if(!strcmp(cmd,"watch"))lab.handoff_armed=false;
        return;
    }
    if(!strcmp(cmd,"takeover") && a>=0 && a<4 && lab.port_present[a]){
        review.mode=false;review.read=review.write;
        lab_stop_recording();lab.controlled=a;lab.human=a;lab.response_active=false;
        if(lab.selected_port!=a){lab.gated=false;lab.selected_port=-1;}
        lab.takeover_frame=lab.frame+1;
        lab.seeking=false;lab.handoff_armed=false;lab.paused=false;return;
    }
    if(!strcmp(cmd,"save")){
        lab_save_manual();return;
    }
    if(!strcmp(cmd,"percent") && a>=0 && a<4 && b>=0 && b<=999 && lab.port_present[a]){
        HSD_GObj* g=fighter_gobj(a,false);
        if(g){
            lab.scene_changed=true;
            GET_FIGHTER(g)->dmg.x1830_percent=(float)b;
            Player_SetHUDDamage(a,b);
            lab_changed_at(lab.frame,a);
            /* A paused edit has no next tick to refresh the fighter inspector. */
            if(lab.paused && !lab.poster_job){
                ifStatus_RefreshPausedDamage(a);
                lab_inspect_live();
            }
        }
        return;
    }
    if(!strcmp(cmd,"export")){lab_export();return;}
    lab_message("Unknown training command or invalid argument");
}
static void lab_poll(void)
{
    uint64_t now=SDL_GetTicks();
    if(now-lab.poll_time<(review.interactive && lab.paused && !lab.parked ? 5u : 10u))return;
    lab.poll_time=now;
#ifndef _WIN32
    /* An embedded game has no window of its own to close. Leave with the
     * desktop app that owns it, even if that process was killed. */
    static pid_t owner;
    if(!owner)owner=getppid();
    else if(getppid()!=owner)_exit(0);
#endif
    FILE* f=lab_file("commands.txt","rb");
    if(!f)return;
    if(fseek(f,lab.command_offset,SEEK_SET)!=0){fclose(f);return;}
    char line[160],verb[32];int id,a,b;
    bool rejected_promotion=false;
    while(fgets(line,sizeof line,f) && strchr(line,'\n')){
        lab.command_offset=ftell(f);
        a=b=0;
        if(sscanf(line,"%d %31s %d %d",&id,verb,&a,&b)<2 || id<=lab.ack)continue;
        lab.ack=id;
        if(!rejected_promotion){
            if(!strcmp(verb,"editinput") || !strcmp(verb,"patchinput"))lab_edit_command(line,!strcmp(verb,"patchinput"));
            else lab_command(verb,a,b);
            rejected_promotion=!strcmp(verb,"promote") && lab.error[0];
            if(!strcmp(verb,"switchtape"))break;
        }
    }
    fclose(f);
}
static bool lab_phase_override[4];
static bool lab_has_response(void);
static LabPad lab_phases(LabPad base,int port,int frame);
static LabPad lab_dummy_pad(int mode,int port,int frame);
static LabPad lab_reply(int port,int frame)
{
    int mode=lab.opponent;
    if(mode==7 || mode>=9)return lab_dummy_pad(mode,port,frame);
    LabPad pad={0};
    if(mode==0 && lab.timeline && frame>=lab.first && frame<=lab.last)
        return lab.timeline[frame-lab.first].ports[port];
    if(mode==2){pad.buttons=PAD_TRIGGER_L;pad.l=140;}
    if(mode==3)pad.x=-80;
    if(mode==4)pad.x=80;
    if(mode==5 || mode==6){
        int index=mode==5?lab.slot:lab.variation;
        if(index>=0 && index<LAB_SLOT_COUNT && lab.slots[index].length){
            int off=frame-lab.record_origin;
            if(off>=0)pad=lab.slots[index].pads[(size_t)off%lab.slots[index].length];
        }
    }
    HSD_GObj* g=fighter_gobj(port,false);
    if(g && mode==8) {
        if(mode==8 && (frame-lab.record_origin)%2==0)pad.buttons=PAD_TRIGGER_Z;
    }
    return pad;
}
void pc_lab_reflection(int port)
{
    if(lab.active && port>=0 && port<4)lab.reflections[port]++;
}
bool pc_lab_offscreen(int port)
{
    if(!pc_lab_active() || !lab.online)return false;
    HSD_GObj* g=fighter_gobj(port,false);
    if(!g)return false;
    const Fighter* fp=GET_FIGHTER(g);
    if(fp->x221F_b1 || fp->motion_id==4 || fp->motion_id==6)return false;
    /* Slippi Online uses the fixed stage camera bounds (BrawlOffscreenDamage)
     * so both peers agree when magnifier damage applies, independent of draw. */
    return fp->cur_pos.x<Stage_GetCamBoundsLeftOffset() || fp->cur_pos.x>Stage_GetCamBoundsRightOffset() ||
           fp->cur_pos.y<Stage_GetCamBoundsBottomOffset() || fp->cur_pos.y>Stage_GetCamBoundsTopOffset();
}
bool pc_lab_ucf(int port){return port>=0 && port<4 && lab.ucf[port];}
int pc_lab_raw_axis(int port,bool y){return y?lab.current.ports[port].y:lab.current.ports[port].x;}
bool pc_lab_online(void){return pc_lab_active() && lab.online;}
bool pc_lab_active(void) { return lab.active && lab.in_match; }
bool pc_lab_frame_ready(void) { return pc_lab_active() && lab.ready && (!lab.seeking || review.transition) && !lab.parked; }
bool pc_lab_audio_ready(void) { return pc_lab_frame_ready() && !lab.seeking && !lab.stepping && !lab.paused && lab.speed<=100; }
/* Loop when playback reaches the out point. A scrub, frame step or trim can
 * already have placed the cursor beyond it. Play from there through the rest
 * of the match, including a game-ending tick, without retargeting the cue. */
static bool lab_looping_playback(void)
{
    if(!lab.looping)return false;
    if(!lab.timeline)return true;
    return lab.frame<=lab.end && lab.pristine && !(review.retained && review.fork_port>=0) &&
           lab.controlled<0 && !lab.recording;
}
static void lab_repeat(void)
{
    if(lab.mix_tracks && lab.timeline){
        lab_seek(lab.loop_start,true,LAB_RETRY);
        return;
    }
    /* A manual Retry checkpoint and the selected replay cue can differ. */
    lab_seek(lab.timeline ? lab.loop_start : lab.start,true,LAB_REPEAT);
}
bool pc_lab_prepare_tick(void)
{
    if(!lab.active || !lab.in_match || !slp_scene())return true;
    if(!lab.ready){
        if(!fighter_gobj(lab.human,false))return true;
        lab.ready=true;lab.dirty=true;
    }
    if(!lab.initial.valid && lab.frame==lab.first-1)lab_take(&lab.initial);
    if(!lab.initial.valid && lab.frame==lab.first-1){
        /* Wait for outstanding stage reads to settle before saving the origin. */
        lab_status(false);return false;
    }
    lab_state_startup();
    lab_pump_writes(false);
    lab_poll();
    if(lab_state_arrival_pending && !lab.seeking && lab.paused && lab.pristine){
        lab_save_tape_state();
        lab_state_arrival_pending=false;
    }
    /* A freshly published parent can finish its one clean seek behind the
     * child's loader. Its renderer and USB adapter stay parked throughout. */
    if(lab.parked && !(lab.parked_seek && lab.seeking)){
        if(lab.dirty)lab_status(true);
        return false;
    }
    /* A preview owns the ordinary retry snapshot for its exact playback cue.
     * Capture at a safe tick boundary, waiting for any in-flight stage reads
     * before stepping past that frame. Other slots cover the full warm range. */
    if(lab.frame==lab.preview_cue && lab.pristine && !lab.anchor.valid){
        if(aurora_dvd_inflight()>0 || aurora_arq_inflight()>0)return false;
        lab_take(&lab.anchor);
        if(lab.anchor.valid)lab.dirty=true;
    }
    if(lab.return_to_cue && lab.loaded_through==lab.preload_end &&
       lab.seeking && lab.target==lab.preload_end && lab.frame==lab.target){
        /* Restore only between simulation ticks, never from the observer.
         * A command received at this boundary can supersede the initial seek. */
        if(lab.frame!=lab.preview_cue){
            if(aurora_dvd_inflight()>0 || aurora_arq_inflight()>0)return false;
            lab_seek(lab.preview_cue,false,LAB_SEEK);
        }
        lab.return_to_cue=false;
    }
    if(lab.seeking)lab_finish_seek();
    if(!lab.awaiting_host && !lab.hold_tape)lab_apply_step(lab_hotkeys());
    if(lab.filmstrip)lab_update_filmstrip();
    int repeat_start=lab.timeline ? lab.loop_start : lab.start;
    if(!lab.paused && gmVs_GetSceneController()->state.match_result!=OUTCOME_NONE){
        if(lab_looping_playback() && lab.end>repeat_start && !lab.seeking && !(lab.gated && lab.controlled>=0)){
            lab_repeat();
            return false;
        }
        if(lab.seeking && lab.frame<lab.target)lab_message("Native match ended before the selected frame");
        lab.seeking=false;lab.paused=true;lab.stepping=false;lab.dirty=true;
    }
    if(lab.dirty)lab_status(true);
    int next=lab.frame+1;
    if(lab.paused){
        lab_publish_pads();
        if(review.interactive && !lab.poster_job && SDL_GetTicks()-lab.publish_time>=65)lab_status(false);
        return false;
    }
    if(!lab.seeking && !lab.stepping && lab.speed<100 && ++lab.slow_count<100/lab.speed)return false;
    lab.slow_count=0;
    bool historical=lab_logged_tick();
    unsigned routes=lab_new_input_routes(next);
    /* A locked lead-in temporarily plays the selected recording even if
     * its switch was off before retry. Other fighters keep their routes. */
    if(lab.gated && lab.controlled<0 && (next<lab.earliest_input || lab.seeking))
        routes &= ~(replay_input.muted & (1u<<lab.selected_port));
    unsigned muted=routes & replay_input.muted;
    replay_input.live_tick=replay_input.source_tick=0;
    if(!lab_logged_tick() && !lab.gated && !lab.seeking && lab.handoff_armed && next>=lab.handoff){
        lab.controlled=lab.human;lab.handoff_armed=false;lab.dirty=true;
    }
    int play_port=lab.recording ? lab.record_port : (lab.gated ? lab.selected_port : lab.controlled);
    bool editor_step=lab.stepping && !lab.seeking && frozen_pad.editor_port>=0 && frozen_pad.editor_port!=play_port;
    LabPad physical={0};
    if(!lab.hold_tape && (editor_step || lab.controlled>=0 || lab.recording || (lab.gated && !lab.seeking))){
        int port;bool connected=lab_physical(next,&physical,&port);
        if(review.interactive)physical.buttons &= ~LAB_TRANSPORT_BUTTONS;
        if(!lab.seeking && !review.transition && !lab.awaiting_host && !lab.recording && lab.gated && lab.controlled<0){
            bool edge=lab_first_input(physical,connected,port,next);
            bool due=!lab.force_suppressed && lab.force_at!=INT_MAX && next>=lab.force_at && next>=lab.earliest_input;
            if((edge && !editor_step) || due)lab_take_control(next);
        }
    }
    if(!lab.seeking && lab.gated && lab.controlled<0 && (muted & (1u<<lab.selected_port))){
        lab_take_control(next);
    }
    /* A single-frame cue stays on screen and accepts input at the cue.
     * An inspected take can extend past the source. Play its retained
     * inputs to the same frame that inspection and stepping can reach. */
    if(!muted && !lab.seeking && !lab.stepping && ((lab_looping_playback() && next>lab.end) ||
       (lab.controlled<0 && !lab.recording && !historical && lab.timeline && next>lab.last))){
        if(lab_looping_playback() && !(lab.gated && lab.controlled>=0) &&
           (lab.end>repeat_start || (lab.timeline && lab.preview_cue==INT32_MIN && lab.end==repeat_start))){
            if(lab.frame!=repeat_start)lab_repeat();
            else lab_status(false);  /* No further tick will publish this one-frame cue. */
            return false;
        }
        lab.paused=true;lab.dirty=true;return false;
    }
    /* Keep an autonomous result available for Save variation at the out point.
     * A deliberate step or resuming beyond it continues the attempt. */
    if(!lab.seeking && !lab.stepping && lab.timeline && !lab.pristine &&
       lab.response_active && !lab.response_paused && lab.controlled<0 && lab.frame==lab.end && !lab.recording){
        lab.response_paused=true;lab.paused=true;lab.dirty=true;return false;
    }
    lab.response_paused=false;
    lab.generated_inputs=0;
    LabFrame value={0};
    if(lab.timeline && next>=lab.first && next<=lab.last)value=lab.timeline[next-lab.first];
    if(historical && !review.overdub && !review.transition && ((!editor_step && lab.recording) || lab.controlled>=0)){
        /* Replace this fighter's inputs, keeping the recorded opponent's
         * future so another pass can be played against the earlier take. */
        lab_invalidate_frame_history(next);review.overdub=true;
    }
    if(historical)value=lab.attempt[next-lab.first];
    if(historical && (!review.overdub || review.transition || editor_step)){
        if(review.fork_port>=0 && next==review.fork)lab_changed_at(next,review.fork_port);
    }else if(!editor_step && lab.recording){
        lab_use_live_input(&value,lab.record_port,next,physical);
    }else if(!editor_step && !lab.seeking){
        if(lab.controlled>=0){
            lab_use_live_input(&value,lab.controlled,next,physical);
        }
        int other=lab_other();
        bool due=lab.response_at==INT_MAX ? lab.controlled>=0 : lab.gated && next>=lab.response_at;
        /* A resumed attempt carries the actual generated inputs on its tape.
         * Play them unchanged, then continue the same loop at its old phase. */
        if(lab.response_active && next<=lab.response_tape_through)due=false;
        if(due && lab_has_response() && !(replay_input.muted & (1u<<other))){
            if(!lab.response_active){
                lab.response_active=true;lab.record_origin=next;lab.response_tape_through=next-1;
                lab_pick_variation();lab.dirty=true;
            }
            LabPad base=lab.opponent==0 ? value.ports[other] : lab_reply(other,next);
            value.ports[other]=lab_phases(base,other,next);
            if(lab.opponent!=0 || lab_phase_override[other]){
                /* Keep the other side's exact processed tape. Only this pad
                 * should pass through the live input pipeline on this tick. */
                lab.generated_inputs=1u<<other;
                lab_changed_at(next,other);
            }
        }
    }
    /* Route only the requested fighters. The retained opponent can belong
     * to another take. Preserve its inputs whenever it has no new route. */
    for(int p=0;p<4;p++){
        unsigned bit=1u<<p;
        if(!(routes & bit))continue;
        if(muted & bit){
            bool live=!lab.seeking && !editor_step && p==play_port;
            lab_replace_old_frame_edit(next,p);
            value.ports[p]=live ? physical : (LabPad){0};
            replay_input.live_tick|=bit;
            if(historical && review.authority>=next)lab_invalidate_frame_history(next);
            lab_changed_at(next,p);
        }else if(historical && p!=lab.controlled && (!lab.recording || p!=lab.record_port)){
            /* Re-enabling while looking back replaces this fighter's
             * unplayed retained future with the loaded recording. */
            lab_replace_old_frame_edit(next,p);
            value.ports[p]=next<=lab.last ? lab.timeline[next-lab.first].ports[p] : (LabPad){0};
            replay_input.source_tick|=bit;
            if(review.authority>=next)lab_invalidate_frame_history(next);
        }
    }
    if(editor_step){
        /* The physical pad is routed to the other fighter's editor. The
         * controlled fighter still owns this tick, with no buttons held. */
        if(lab.controlled>=0)lab_use_live_input(&value,lab.controlled,next,(LabPad){0});
        lab_carry_editor_input(next,frozen_pad.editor_port,physical);
    }
    lab_apply_pad_edits(next,&value);
    lab.current=value;
    bool intr=OSDisableInterrupts();
    PadLibData* p=&HSD_PadLibData;
    if(!p->queue || !p->qnum){OSRestoreInterrupts(intr);return false;}
    if(!p->qcount){
        p->qread=p->qwrite;p->qwrite=(p->qwrite+1)%p->qnum;p->qcount=1;
    }
    for(int i=0;i<4;i++)p->queue[p->qread].stat[i]=lab_decode(value.ports[i],lab.port_present[i]);
    OSRestoreInterrupts(intr);
    return true;
}
int pc_lab_playback_multiplier(void)
{
    return pc_lab_frame_ready() && !lab.paused && !lab.stepping && lab.speed>=200 ? lab.speed/100 : 1;
}
bool pc_lab_poll_paused(void)
{
    return lab.active && lab.ready && lab.paused && lab.in_match && slp_scene() &&
           (lab.parked || (review.interactive && (!lab.poster_job || lab.promotable)));
}
bool pc_lab_fast_seek(void)
{
    return lab.active && lab.ready && lab.in_match && slp_scene() &&
           ((lab.seeking && !lab.paused && lab.frame<lab.target) || (lab.filmstrip && lab.paused));
}
/* Called once per simulation batch, before creating any GX draw lists. The
 * outer loop still polls host events and the command stream while idle. */
bool pc_lab_skip_draw(void)
{
    if (!pc_lab_active() || !lab.ready || !slp_scene()) return false;
    if (lab.parked) {
        if (!lab.parked_seek || !lab.seeking) {
            if (aurora_training_wait_for_command()) lab.poll_time=0;
        }
        return true;
    }
    if (lab.seeking) return true;
    if (!lab.paused) return false;
    /* Transport/arming changes do not alter a frozen picture. In-place
     * game mutations and rollback invalidate it even at the same frame. */
    bool changed = lab.scene_changed || !lab.drawn_paused || lab.frame != lab.drawn_frame;
    if (aurora_training_paused_draw(changed, review.held_direction && review.repeating) ||
        aurora_training_poster_pending()) return false;
    /* An interactive paused frame uses one bounded input poll instead of
     * waiting for a video pad period and then sleeping a second time. */
    if(review.held_direction){
        uint64_t now=SDL_GetTicksNS();
        if(review.repeat_ns>now)SDL_DelayNS(SDL_min(review.repeat_ns-now,6000000));
        else SDL_Delay(1);
    }else SDL_Delay(review.interactive && (!lab.poster_job || lab.promotable) ? 6 : 15);
    return true;
}
void pc_lab_count_draw(void)
{
    if (!pc_lab_active() || !lab.ready) return;
    lab.scene_draws++;
    if (lab.seeking) lab.seek_draws++;
    lab.drawn_frame = lab.frame;
#ifdef __APPLE__
    aurora_training_mark_draw(lab.drawn_frame, lab.paused);
#endif
    lab.drawn_paused = lab.paused && !lab.seeking;
    lab.scene_changed = false;
}
void pc_lab_seed_tick(void)
{
    if(!lab.active || !lab.ready || !slp_scene())return;
    int offset=lab.frame+1-lab.first;
    if(lab_logged_tick() && lab.frame+1<=review.authority)*HSD_RandSeedPtr=lab.extra[offset].seed;
    else if(lab.pristine && lab.frame+1<=lab.authority_through && lab.seeds && offset>=0 && (size_t)offset<lab.count)*HSD_RandSeedPtr=lab.seeds[offset];
    memset(&lab.sampled,0,sizeof lab.sampled);
    lab.sampled.seed=*HSD_RandSeedPtr;
    for(int p=0;p<4;p++)lab.sampled.pre[p].x=NAN;
}
static bool lab_replayed_port(int port)
{
    if(lab_frame_edited(lab.frame+1,port))return false;
    if(replay_input.live_tick & (1u<<port))return false;
    if(replay_input.source_tick & (1u<<port))return true;
    if(lab.generated_inputs & (1u<<port))return false;
    if(lab.recording)return port!=lab.record_port;
    if(lab.controlled<0)return true;
    int i=lab.frame+1-lab.first;
    return port!=lab.controlled && i>=0 && (size_t)i<lab.count &&
        memcmp(&lab.current.ports[port],&lab.timeline[i].ports[port],sizeof(LabPad))==0;
}
/* Slippi records its pre-frame input before UCF's 1.0 cardinal adjustment.
 * The actual game and its playback code snap a near-cardinal raw input to
 * full travel after the recorded inputs have been restored. */
static void lab_ucf_cardinal(int8_t x,int8_t y,Vec2* stick)
{
    if(abs(x)>=80 && abs(y)<=6){stick->x=x<0?-1.f:1.f;stick->y=0;}
    else if(abs(y)>=80 && abs(x)<=6){stick->x=0;stick->y=y<0?-1.f:1.f;}
}
void pc_lab_fighter_input(HSD_GObj* g)
{
    if(!lab.active || !lab.ready || !slp_scene())return;
    Fighter* fp=GET_FIGHTER(g);
    int port=fp->player_idx, offset=lab.frame+1-lab.first;
    if(port<0 || port>=4 || fp->is_sub_fighter || offset<0)return;
    if(offset==0 && lab.had_spawn){
        LabSpawn sp=lab.spawns[port];
        if(isfinite(sp.x) && isfinite(sp.y) && (sp.facing==1.f || sp.facing==-1.f)){
            fp->cur_pos.x=sp.x;fp->cur_pos.y=sp.y;fp->facing_dir=sp.facing;
            fp->coll_data.cur_pos=fp->cur_pos;fp->coll_data.last_pos=fp->cur_pos;
            fp->coll_data.prev_pos=fp->cur_pos;
            fp->mv.co.entry.x4=sp.y;
        }
    }
    if(lab.pristine && lab.frame+1<=lab.authority_through && lab.assist && lab.prestate && (size_t)offset<lab.count){
        const LabPrestate* pre=&lab.prestate[(size_t)offset*4+port];
        if(isfinite(pre->x) && isfinite(pre->y)){
            bool changed=fabsf(fp->cur_pos.x-pre->x)>0.0001f || fabsf(fp->cur_pos.y-pre->y)>0.0001f ||
                fp->facing_dir!=pre->facing || (isfinite(pre->percent) && fabsf(fp->dmg.x1830_percent-pre->percent)>0.0001f);
            if(changed){
                if(!lab.corrected)lab.first_corrected=lab.frame+1;
                lab.last_corrected=lab.frame+1;lab.corrected++;
            }
            /* Keep a stationary fighter stationary in the collision sweep.
             * During hitlag a tiny rounding correction to fighter Y alone
             * otherwise counts as falling and permits an impossible ledge grab. */
            if (fp->coll_data.cur_pos.x==fp->cur_pos.x) fp->coll_data.cur_pos.x=pre->x;
            if (fp->coll_data.cur_pos.y==fp->cur_pos.y) fp->coll_data.cur_pos.y=pre->y;
            fp->cur_pos.x=pre->x;fp->cur_pos.y=pre->y;fp->facing_dir=pre->facing;
            if(isfinite(pre->percent))fp->dmg.x1830_percent=pre->percent;
        }
    }
    bool logged_port=!review.overdub || review.transition || (port!=lab.controlled &&
        (!lab.recording || port!=lab.record_port) && !(lab.generated_inputs & (1u<<port)));
    bool history_input=!((replay_input.live_tick|replay_input.source_tick) & (1u<<port)) &&
        lab_logged_tick() && logged_port && (lab.frame+1<=review.authority ||
        !lab_frame_edited(lab.frame+1,port));
    if(history_input || (lab.processed && (size_t)offset<lab.count && lab_replayed_port(port) &&
       isfinite(lab.processed[(size_t)offset*4+port].x))){
    const LabProcessed* p=history_input ? &lab.extra[offset].inputs[port] : &lab.processed[(size_t)offset*4+port];
    fp->input.lstick[0].x=p->x;fp->input.lstick[0].y=p->y;
    fp->input.cstick[0].x=p->cx;fp->input.cstick[0].y=p->cy;
    fp->input.triggers[0]=p->trigger;fp->input.held_buttons[0]=p->buttons;
    }
    lab.sampled.inputs[port]=(LabProcessed){fp->input.lstick[0].x,fp->input.lstick[0].y,fp->input.cstick[0].x,fp->input.cstick[0].y,fp->input.triggers[0],fp->input.held_buttons[0]};
    lab.sampled.pre[port]=(LabPrestate){fp->cur_pos.x,fp->cur_pos.y,fp->facing_dir,fp->dmg.x1830_percent};
    if(lab.ucf[port] && !(fp->kind==Ft_Kind_Zelda && fp->motion_id==ftZd_MS_SpecialHiStart_0)){
        LabPad raw=lab.current.ports[port];
        lab_ucf_cardinal(raw.x,raw.y,&fp->input.lstick[0]);
        lab_ucf_cardinal(raw.cx,raw.cy,&fp->input.cstick[0]);
    }
}
/* These are unaligned big-endian disc scalars even in host fighter memory.
 * Read their bytes explicitly: PC support files compile with Clang on macOS. */
static int lab_jumps(const Fighter* fp)
{
    return (int)lab_u32((const uint8_t*)&fp->co_attrs+offsetof(ftCo_DatAttrs,max_jumps)) - fp->x1968_jumpsUsed;
}
static int lab_lcancel_window(void)
{
    return (int)lab_u32((const uint8_t*)p_ftCommonData+offsetof(ftCommonData,xE4));
}
#include "lab_inspect.inc"

static void lab_switch_streams(void)
{
    free(lab_motion_history);
    lab_motion_history=NULL;
    if(lab_live_stream){fclose(lab_live_stream);lab_live_stream=NULL;}
    if(lab_pad_stream){fclose(lab_pad_stream);lab_pad_stream=NULL;}
    memset(&lab_pad_report,0,sizeof lab_pad_report);
    lab_pad_report.frame=INT32_MIN;lab_pad_report.socket=-1;
    lab_di=lab_sdi=lab_tech=lab_getup=lab_shield=0;
}
void pc_lab_observe(uint64_t mask)
{
    if(!lab.active || !lab.ready || !slp_scene() || (mask & (1ULL<<HSD_GOBJ_PLINK_FIGHTER)))return;
    ++lab.frame;
    if (lab.seeking) lab.seek_ticks++;
    if(!lab.poster_job && !lab.seeking)lab_inspect_live();
    size_t i=(size_t)(lab.frame-lab.first);
    if(!lab_grow((void**)&lab.attempt,&lab.attempt_capacity,i+1,sizeof(LabFrame)) ||
        !lab_grow((void**)&lab.extra,&lab.extra_capacity,i+1,sizeof(LabExtra))){
        lab.paused=true;lab_message("Attempt frame limit reached");return;
    }
    lab.extra[i]=lab.sampled;lab.attempt[i]=lab.current;
    lab.attempt_length=i+1;
    for(int p=0;p<4;p++)
        if((replay_input.changed & (1u<<p)) && lab.frame>replay_input.written[p])
            replay_input.written[p]=lab.frame;
    lab_publish_pads();
    if(lab.recording && !review.transition){
        LabSlot* s=&lab.slots[lab.slot];
        if(lab_grow((void**)&s->pads,&s->capacity,s->length+1,sizeof(LabPad)))
            s->pads[s->length++]=lab.current.ports[lab.record_port];
        else {lab_stop_recording();lab_message("Recording slot reached the available frame limit");}
    }
    if(lab.observed && lab.pristine && lab.frame>lab.high_observed){
        if (!lab_motion_history && lab.count && !lab.poster_job)
            lab_motion_history = calloc(lab.count, sizeof *lab_motion_history);
        for(int p=0;p<4;p++) {
            HSD_GObj* g=fighter_gobj(p,false);if(!g)continue;
            Fighter* fp=GET_FIGHTER(g);if(fp->is_sleeping)continue;
            if (lab_motion_history && i < lab.count)
                lab_motion_history[i][p] = lab_motion_key(fp);
            fprintf(lab.observed,"%d,%d,%d,%d,%.9g,%.9g,%.9g,%.9g,%d,%.9g,%d,%d,%.9g,%.9g\n",
                lab.frame,p,fp->kind,fp->motion_id,fp->cur_pos.x,fp->cur_pos.y,fp->facing_dir,fp->dmg.x1830_percent,
                Player_GetStocks(p),fp->cur_anim_frame,fp->ground_or_air==GA_Air,lab_jumps(fp),
                fp->shield_health,fp->dmg.x195c_hitlag_frames);
        }
        lab.high_observed=lab.frame;
        if((i&63)==0 || lab.frame==lab.target || lab.frame==lab.handoff-1 || lab.frame==lab.last)fflush(lab.observed);
    }
    lab_checkpoint_branch_point();
    if(lab.pristine && lab.preload_first!=INT32_MIN && lab.frame>=lab.preload_first && lab.frame<=lab.preload_end){
        if(lab.frame==lab.loaded_through+1)lab.loaded_through=lab.frame;
        if(lab.preload_next<LAB_PRELOAD_SLOTS){
            int target=lab.preload_first+(int)(((int64_t)lab.preload_end-lab.preload_first)*lab.preload_next/(LAB_PRELOAD_SLOTS-1));
            if(lab.frame>=target){
                LabCheckpoint* cp=&lab.preload[lab.preload_next];lab_take(cp);
                if(cp->valid)lab.preload_next++;
            }
        }
    }else if(!lab.poster_job && lab.pristine && lab.preload_first==INT32_MIN && (i+1)%540==0){
        lab_take(&lab.history[lab.history_index]);lab.history_index=(lab.history_index+1)%LAB_HISTORY;
    }
    if(review.interactive && (!lab.poster_job || lab.promotable) &&
       ((!lab.seeking && ((lab.stepping && !review.repeating) || i%12==0)) || (lab.seeking && lab.frame==lab.target-1)))
        lab_step_snapshot();
    if(lab.stepping && !lab.seeking){lab.stepping=false;lab.paused=true;if(!review.repeating)lab.dirty=true;}
    if(lab.seeking && lab.frame>=lab.target &&
       !(lab.return_to_cue && lab.frame==lab.preload_end && lab.loaded_through==lab.preload_end))
        lab_finish_seek();
    lab_status(lab.dirty);
}
