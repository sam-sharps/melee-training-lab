#include "graknative.h"
#include "grexternal.h"
#include "grmaterial.h"
#include "grtseak.h"
#include "inlines.h"
#include <melee/ft/types.h>
#include <string.h>

/* Exact Akaneia GrOPz.dat grFunction, 1316 bytes, SHA256
 * 5b8b620febd501410a5b89136b725df14e8de0453e8df7eb4cef3d6de09f8669.
 * Native translation of module offsets 0x50..0x4b8. Static damage/height
 * tables below are the module's 0x4bc..0x520 data, not replacement tuning. */
typedef struct {
    u8 reserved[0x1c];
    float height, target, velocity;
    int phase, timer, level;
} ZebesVars;
typedef struct {
    int weight, wait_min, wait_max;
    float low, high;
} ZebesLevel;
static const ZebesLevel levels[3] = {
    {40, 600, 900, -200.0F, -170.0F},
    {40, 600, 900, -80.0F, -20.0F},
    {20, 120, 420, 15.0F, 80.0F},
};
static lbColl_80008D30_arg1 lava_hit = {1,14,90,75,0,110,1,1,8};
static StageData zebes_data;
static StageCallbacks zebes_callbacks[4];
_Static_assert(sizeof(ZebesVars) <= sizeof(((Ground*)0)->u),
               "lava state belongs to snapshotted Ground storage");

static ZebesVars zebes_get(Ground_GObj* gobj)
{
    ZebesVars state;
    memcpy(&state, &GET_GROUND(gobj)->u, sizeof(state));
    return state;
}
static void zebes_set(Ground_GObj* gobj, const ZebesVars* state)
{
    memcpy(&GET_GROUND(gobj)->u, state, sizeof(*state));
}
static void zebes_choose_height(ZebesVars* state)
{
    int total = 0, selected = -1, i, roll;
    for (i=0;i<3;i++) if(i != state->level) total += levels[i].weight;
    roll = HSD_Randi(total);
    total = 0;
    for (i=0;i<3;i++) {
        if(i == state->level) continue;
        total += levels[i].weight;
        if(roll < total) { selected=i; break; }
    }
    /* All possible HSD_Randi results select one of the other two levels. */
    if(selected < 0) return;
    state->level = selected;
    state->target = (float)(HSD_Randi((int)levels[selected].high -
                                    (int)levels[selected].low) +
                            (int)levels[selected].low);
    state->velocity = (state->target - state->height) / 180.0F;
}
static bool zebes_damage(Ground_GObj* ground, Fighter_GObj* fighter,
                         Vec3* output)
{
    float height, velocity;
    Fighter* fp = fighter->user_data;
    (void)ground;
    Ground_801C4368(&height, &velocity);
    if(fp->cur_pos.y >= height) return false;
    /* The legacy hazard ABI types this out-parameter Vec3*, but ftColl's
     * caller actually supplies a full-width pointer to a damage descriptor. */
    *(lbColl_80008D30_arg1**)output = &lava_hit;
    if(height < fp->prev_pos.y + velocity)
        grExternalStageNativePlaySfx(0);
    return true;
}
static void zebes_background_init(Ground_GObj* gobj)
{
    Ground_StartMapAnim(gobj);
    GET_GROUND(gobj)->x11_flags.b012 = 2;
    grMaterial_801C8858(GET_JOBJ(gobj), 0x28000000);
}
static void zebes_lava_init(Ground_GObj* gobj)
{
    ZebesVars state = zebes_get(gobj);
    Ground_StartMapAnim(gobj);
    grExternalStageNativeRegisterDamageHazard(gobj,3,zebes_damage);
    state.height = -180.0F;
    GET_JOBJ(gobj)->translate.y = state.height;
    state.target = 0.0F;
    state.phase = state.level = 0;
    state.timer = HSD_Randi(300) + 600;
    zebes_choose_height(&state);
    zebes_set(gobj, &state);
}
static void zebes_lava_proc(Ground_GObj* gobj)
{
    ZebesVars state = zebes_get(gobj);
    HSD_JObj* jobj = GET_JOBJ(gobj);
    Vec3 position;
    lb_800115F4();
    if(state.phase == 0) {
        if(--state.timer <= 0) {state.timer = 180;state.phase = 1;}
        else if(state.timer == 120) Camera_RequestQuake(1,NULL);
    } else if(state.phase == 1) {
        if(--state.timer > 0) state.height += state.velocity;
        else {
            const ZebesLevel* level = &levels[state.level];
            state.timer = HSD_Randi(level->wait_max-level->wait_min)+level->wait_min;
            state.phase = 0;
            zebes_choose_height(&state);
        }
    }
    jobj->translate.y = state.height;
    HSD_JObjSetMtxDirtySub(jobj);
    lb_8000B1CC(jobj->child,NULL,&position);
    Ground_801C438C(position.y);
    zebes_set(gobj,&state);
}
static void zebes_init(void)
{
    int map;
    for(map=0;map<4;map++) {
        StageCallbacks* cb = grExternalStageGetMapCallbacks(map,zebes_callbacks,4);
        if(!cb) continue;
        Ground_GObj* gobj = Ground_GetStageGObj(map);
        grExternalStageObserveGroundResult(gobj);
        if(gobj) Ground_SetupStageCallbacks(gobj,cb);
    }
    Ground_801C39C0();
    Ground_801C3BB4();
}
static void zebes_load(void) {}
StageData* grAkZebesConfigure(const StageData* host)
{
    if(!host) return NULL;
    zebes_data = *host;
    zebes_callbacks[0] = grTSk_StageData.callbacks[0];
    zebes_callbacks[1] = grTSk_StageData.callbacks[1];
    zebes_callbacks[1].on_init = zebes_background_init;
    zebes_callbacks[2] = grTSk_StageData.callbacks[2];
    /* Original row2 deliberately combines row1 init/proc with row2 flags. */
    zebes_callbacks[2].on_init = grTSk_StageData.callbacks[1].on_init;
    zebes_callbacks[2].gobj_proc = grTSk_StageData.callbacks[1].gobj_proc;
    zebes_callbacks[3] = grTSk_StageData.callbacks[2];
    zebes_callbacks[3].on_init = zebes_lava_init;
    zebes_callbacks[3].gobj_proc = zebes_lava_proc;
    zebes_callbacks[3].x10.flags = 0;
    zebes_data.callbacks = zebes_callbacks;
    zebes_data.on_init = zebes_init;
    zebes_data.on_load = zebes_load;
    return &zebes_data;
}

#include "grakstate.h"
u32 grAkZebesStateHash(u32 h)
{
    Ground_GObj* gobj=Ground_GetMapGObj(3);
    h=grAkHashMap(h,gobj);if(!gobj)return h;
    ZebesVars s=zebes_get(gobj);
    h=grAkHashFloat(h,s.height);h=grAkHashFloat(h,s.target);h=grAkHashFloat(h,s.velocity);
    h=grAkHashWord(h,s.phase);h=grAkHashWord(h,s.timer);return grAkHashWord(h,s.level);
}
