#include "graknative.h"
#include "grexternal.h"
#include "grdatfiles.h"
#include "grlib.h"
#include "inlines.h"
#include <melee/cm/types.h>
#include <melee/cm/camera.h>
#include <sysdolphin/baselib/cobj.h>
#include <melee/ft/types.h>
#include <melee/mp/mplib.h>
#include <sysdolphin/baselib/aobj.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/lobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/psstructs.h>
#include <sysdolphin/baselib/wobj.h>
#include <string.h>

/* Native translation of Akaneia GrDo.dat grFunction (8040 bytes), SHA256
 * 74c2f8515b2e6f2e825c7c81d08ce149dc7a178a13e71035ddca63442f35c785.
 * The console integration deliberately returns -1 for AXPlaySound. We keep
 * that existing sound limitation and all its RNG calls, rather than allowing
 * host voice allocation to change deterministic stage state. */
typedef struct DISC_STRUCT {
    s32 collision_end, collision_start, fade_frames, fade_start;
    s32 camera_transition, travel_frames, wait_frames;
    float anim_rate;
    u8 layouts[12];
    s32 ambient_min, ambient_max, bird_min, bird_max;
    s32 bird_distance, ambient_distance0, ambient_distance1;
    u8 volume0, volume1;
} DelfinoParam;
typedef struct {
    int timer, wait, current, previous;
    u8 route, water_active;
    float water_y, heights[9];
    int ambience;
} DelfinoMain;
typedef struct {
    Ground_GObj* extra;
    int phase, timer;
} DelfinoPlatform;
typedef struct { HSD_LObj* first; HSD_LObj* second; } DelfinoLights;
/* Named per-map state occupies the Ground union and is copied with every
 * rollback snapshot. No serialized32-bit pointers are used for live objects. */
_Static_assert(sizeof(DelfinoMain)<=sizeof(((Ground*)0)->u),"main state fits");
_Static_assert(sizeof(DelfinoPlatform)<=sizeof(((Ground*)0)->u),"platform state fits");
static StageData delfino_data;
static StageCallbacks delfino_callbacks[17];
static DelfinoParam* delfino_params;
#define DELFINO_GET(type,g) ({type v;memcpy(&v,&GET_GROUND(g)->u,sizeof(v));v;})
#define DELFINO_SET(g,v) memcpy(&GET_GROUND(g)->u,&(v),sizeof(v))

static Ground_GObj* delfino_create(int map)
{
    StageCallbacks* callbacks=grExternalStageGetMapCallbacks(map,delfino_callbacks,17);
    if(!callbacks) return NULL;
    Ground_GObj* gobj=Ground_GetStageGObj(map);
    grExternalStageObserveGroundResult(gobj);
    if(gobj) Ground_SetupStageCallbacks(gobj,callbacks);
    return gobj;
}
static void delfino_anim(Ground_GObj* gobj,int index)
{
    Ground* ground=GET_GROUND(gobj);
    UnkArchiveStruct* archive=grDatFiles_801C6330(ground->map_id);
    struct UnkStageDat_x8_t* desc=MAP_GOBJ_DESC(archive->unk4,ground->map_id);
    HSD_JObj* child=GET_JOBJ(gobj)->child;
    HSD_AnimJoint* anim=DP_ARR(HSD_AnimJoint,desc->unk4,index);
    HSD_Joint* source=DP(HSD_Joint,desc->unk0);
    if(!child) return;
    lb_8000B804(child->child,DP(HSD_Joint,source->child));
    HSD_JObjRemoveAnimByFlags(child,1);
    HSD_JObjAddAnimAll(child,anim,NULL,NULL);
    HSD_JObjReqAnimAllByFlags(child,1,0.0F);
    HSD_JObjAnimAll(child);
}
static void delfino_alpha(HSD_JObj* joint,float alpha)
{
    HSD_DObj* draw;
    if(!joint) return;
    for(draw=joint->u.dobj;draw;draw=draw->next)
        if(draw->mobj && draw->mobj->mat) draw->mobj->mat->alpha=alpha;
    delfino_alpha(joint->next,alpha);
    delfino_alpha(joint->child,alpha);
}
static void delfino_layout(Ground_GObj* gobj,unsigned layout,DelfinoPlatform* state)
{
    int joint;
    if(state->extra) {Ground_801C4A08(state->extra);state->extra=NULL;}
    if(layout>=1 && layout<=4) state->extra=delfino_create(layout+2);
    if(layout==0) mpLib_80057BC0(0); else mpJointListAdd(0);
    for(joint=1;joint<11;joint++) mpLib_80057BC0(joint);
    switch(layout) {
    case 1:mpJointListAdd(1);mpJointListAdd(2);break;
    case 2:mpJointListAdd(3);mpJointListAdd(4);break;
    case 3:mpJointListAdd(5);mpJointListAdd(6);mpJointListAdd(7);break;
    case 4:mpJointListAdd(8);mpJointListAdd(9);mpJointListAdd(10);break;
    }
}
static void delfino_fade_in(int layout)
{
    Ground_GObj* gobj=Ground_GetMapGObj(2);
    DelfinoPlatform state=DELFINO_GET(DelfinoPlatform,gobj);
    state.timer=delfino_params->fade_frames;state.phase=1;
    delfino_layout(gobj,layout,&state);
    DELFINO_SET(gobj,state);
    delfino_anim(gobj,0);
}
static void delfino_fade_out(void)
{
    Ground_GObj* gobj=Ground_GetMapGObj(2);
    DelfinoPlatform state=DELFINO_GET(DelfinoPlatform,gobj);
    state.timer=delfino_params->fade_frames;state.phase=2;
    DELFINO_SET(gobj,state);
    delfino_anim(gobj,1);
}
static void delfino_set_collision(int destination)
{
    int joint;
    for(joint=11;joint<20;joint++) {
        if(destination==joint-9) mpJointListAdd(joint);
        else mpLib_80057BC0(joint);
    }
}
static void delfino_hide_collision(void)
{
    int joint;
    for(joint=11;joint<20;joint++) mpLib_80057BC0(joint);
}
static void delfino_floor_visibility(Ground_GObj* gobj,int destination,bool show)
{
    const int joints[3]={5,6,7}, locations[3]={3,8,10};
    int i;
    for(i=0;i<3;i++) {
        HSD_JObj* joint=Ground_801C3FA4(gobj,joints[i]);
        if(destination==locations[i] && !show) HSD_JObjSetFlags(joint,JOBJ_HIDDEN);
        else HSD_JObjClearFlags(joint,JOBJ_HIDDEN);
    }
}
static void delfino_update_collision(Ground_GObj* gobj,int destination,DelfinoMain* state)
{
    if(destination>1) {
        HSD_JObj* root=Ground_801C3FA4(gobj,31);
        HSD_JObj* floor=Ground_801C3FA4(gobj,destination+18);
        Vec3 offset={0,state->heights[destination-2],0},position;
        lb_8000B1CC(floor,NULL,&root->translate);
        HSD_JObjSetMtxDirtySub(root);
        lb_8000B1CC(floor,&offset,&position);
        state->water_y=position.y;
    }
    Ground_UpdateMapColl(gobj);
}
static void delfino_choose_route(Ground_GObj* gobj,DelfinoMain* state)
{
    int animation=0;
    state->previous=state->current;
    switch(state->current) {
    case 0:state->current=1;return;
    case 1:
        if(!state->route){state->current=2;state->route=1;animation=0;}
        else {state->current=3;state->route=0;animation=1;}break;
    case 2:
        if(HSD_Randf()<0.5F){state->current=5;animation=3;}
        else {state->current=4;animation=2;}break;
    case 3:
        if(HSD_Randf()<0.5F){state->current=6;animation=5;}
        else {state->current=5;animation=4;}break;
    case 4:state->current=7;animation=6;break;
    case 5:
        if(HSD_Randf()<0.5F){state->current=8;animation=8;}
        else {state->current=7;animation=7;}break;
    case 6:state->current=8;animation=9;break;
    case 7:
        if(HSD_Randf()<0.5F){state->current=10;animation=11;}
        else {state->current=9;animation=10;}break;
    case 8:
        if(HSD_Randf()<0.5F){state->current=10;animation=13;}
        else {state->current=9;animation=12;}break;
    case 9:state->current=1;animation=14;break;
    case 10:state->current=1;animation=15;break;
    }
    delfino_anim(gobj,animation);
    HSD_ForeachAnim(GET_JOBJ(gobj),6,0xfb7f,HSD_AObjSetRate,1,
                    (double)delfino_params->anim_rate);
}
static bool delfino_water(Ground_GObj* gobj,Fighter_GObj* fighter,Vec3* unused)
{
    DelfinoMain state=DELFINO_GET(DelfinoMain,gobj);
    Fighter* fp=fighter->user_data;
    (void)unused;
    if(state.water_active && fp->cur_pos.y<state.water_y && fp->prev_pos.y>state.water_y) {
        Vec3 position={fp->cur_pos.x,state.water_y,fp->cur_pos.z};
        HSD_Generator* generator=grLib_801C96F8(30000,30,&position);
        if(generator) {
            float scale=fp->x890_cameraBox->target_ext.v.z/10.0F;
            generator->appsrt->scale.x*=scale;
            generator->appsrt->scale.y*=scale;
            generator->appsrt->scale.z*=scale;
        }
        /* Original AXPlaySound(4,255,127) is ignored by the console bridge. */
    }
    return false;
}
static void delfino_draw(Ground_GObj* gobj,intptr_t pass)
{
    DelfinoMain state=DELFINO_GET(DelfinoMain,gobj);
    grDisplay_801C5DB0(gobj,pass);
    if(pass==2 && state.water_active && Camera_ExternalStageDebugCollision()) {
        Mtx matrix;GXColor color={255,255,255,255};
        GXSetCullMode(GX_CULL_NONE);GXClearVtxDesc();
        GXSetVtxDesc(GX_VA_POS,GX_DIRECT);
        GXSetVtxAttrFmt(GX_VTXFMT0,GX_VA_POS,GX_POS_XYZ,GX_F32,0);
        HSD_CObjGetViewingMtx(HSD_CObjGetCurrent(),matrix);
        GXSetCurrentMtx(GX_PNMTX0);GXLoadPosMtxImm(matrix,GX_PNMTX0);
        mpLib_SetupDraw(color);GXBegin(GX_LINES,GX_VTXFMT0,2);
        GXPosition3f32(-400.0F,state.water_y,0.0F);
        GXPosition3f32(400.0F,state.water_y,0.0F);
    }
}
static void delfino_main_init(Ground_GObj* gobj)
{
    HSD_GObjGXLink_8039084C(gobj);
    GObj_SetupGXLink(gobj,delfino_draw,3,0);
    DelfinoMain state={0};
    Vec3 top,platform;
    int i;
    lb_8000B1CC(Ground_801C3FA4(gobj,29),NULL,&top);
    for(i=0;i<9;i++) {
        lb_8000B1CC(Ground_801C3FA4(gobj,20+i),NULL,&platform);
        state.heights[i]=top.y-platform.y;
    }
    Ground_StartMapAnim(gobj);
    state.current=state.previous=1;
    state.route=HSD_Randi(2);
    DELFINO_SET(gobj,state);
    Ground_InitMapColl(GET_JOBJ(gobj),GET_GROUND(gobj)->map_id);
    delfino_hide_collision();
    grExternalStageNativeRegisterDamageHazard(gobj,6,delfino_water);
}
static void delfino_main_proc(Ground_GObj* gobj)
{
    DelfinoMain state=DELFINO_GET(DelfinoMain,gobj);
    DelfinoParam* p=delfino_params;
    if(!state.ambience)
        state.ambience=(int)((float)p->ambient_min+(float)(p->ambient_max-p->ambient_min)*HSD_Randf());
    else --state.ambience;
    if(state.timer<1) {
        if(state.wait<1) {
            delfino_choose_route(gobj,&state);
            state.timer=p->travel_frames;state.wait=p->wait_frames;
        } else --state.wait;
    } else {
        --state.timer;
        if(state.timer==p->camera_transition) {
            grAnime_801C8138(Ground_GetMapGObj(0),0,state.current+2);
            Ground_801C3BB4();Ground_801C39C0();
        }
        if(state.timer==p->travel_frames-p->camera_transition) {
            grAnime_801C8138(Ground_GetMapGObj(0),0,0);
            Ground_801C3BB4();Ground_801C39C0();
        }
        if(state.timer==p->collision_start) {
            delfino_set_collision(state.current);
            delfino_floor_visibility(gobj,state.current,false);
        }
        if(state.timer==p->travel_frames-p->collision_start) {
            delfino_hide_collision();delfino_floor_visibility(gobj,state.current,true);
        }
        if(state.timer>=p->travel_frames-p->collision_end) {
            delfino_update_collision(gobj,state.previous,&state);
            state.water_active=state.previous!=1;
        } else if(state.timer>p->collision_start) state.water_active=0;
        else {
            delfino_update_collision(gobj,state.current,&state);
            state.water_active=state.current!=1;
        }
        if(state.current>1 && state.timer==p->fade_start) delfino_fade_out();
        if(state.previous>1 && state.timer==p->travel_frames-1)
            delfino_fade_in(p->layouts[state.previous]);
    }
    DELFINO_SET(gobj,state);
    lb_800115F4();
}
static void delfino_platform_init(Ground_GObj* gobj)
{
    DelfinoPlatform state={0};
    delfino_layout(gobj,1,&state);
    DELFINO_SET(gobj,state);
    Ground_InitMapColl(GET_JOBJ(gobj),GET_GROUND(gobj)->map_id);
}
static void delfino_platform_proc(Ground_GObj* gobj)
{
    DelfinoPlatform state=DELFINO_GET(DelfinoPlatform,gobj);
    if(state.timer<1) {
        if(state.phase==2){state.phase=0;delfino_layout(gobj,0,&state);}
    } else {
        float alpha=1.0F;
        --state.timer;
        if(state.phase!=0) {
            alpha=(float)state.timer/(float)delfino_params->fade_frames;
            if(state.phase==1) alpha=1.0F-alpha;
        }
        delfino_alpha(GET_JOBJ(gobj),alpha);
        if(state.extra) delfino_alpha(GET_JOBJ(state.extra),alpha);
    }
    DELFINO_SET(gobj,state);
    Ground_UpdateMapColl(gobj);
}
static void delfino_extra_init(Ground_GObj* gobj)
{
    Ground_InitMapCollAndAnim(gobj);
    lb_8000C2F8(Ground_801C3FA4(gobj,0),Ground_801C3FA4(Ground_GetMapGObj(2),1));
}
static void delfino_extra_proc(Ground_GObj* gobj)
{
    Ground_UpdateMapColl(gobj);
}
static void delfino_prop_init(Ground_GObj* gobj)
{
    int map=GET_GROUND(gobj)->map_id,joint=0,timer=0;
    Ground_StartMapAnim(gobj);
    switch(map) {
    case 7:case 8:case 9:case 10:DELFINO_SET(gobj,timer);joint=17;break;
    case 11:joint=15;break;
    case 12:joint=3;break;
    case 13:joint=4;break;
    case 14:joint=0;break;
    case 15:GET_GROUND(gobj)->x10_flags.b2=false;joint=29;break;
    case 16:GET_GROUND(gobj)->x10_flags.b2=false;joint=17;break;
    }
    lb_8000C2F8(Ground_801C3FA4(gobj,0),Ground_801C3FA4(Ground_GetMapGObj(1),joint));
}
static void delfino_prop_proc(Ground_GObj* gobj)
{
    if(GET_GROUND(gobj)->map_id==7) {
        int timer=DELFINO_GET(int,gobj);
        if(!timer) {
            /* Preserve all random draws despite ignored source sound voices. */
            HSD_Randi(4);HSD_Randi(255);
            timer=(int)((float)delfino_params->bird_min+
                (float)(delfino_params->bird_max-delfino_params->bird_min)*HSD_Randf());
        } else --timer;
        DELFINO_SET(gobj,timer);
    }
}
static void delfino_lights_init(Ground_GObj* gobj)
{
    DelfinoLights state={0};
    Ground_StartMapAnim(gobj);
    lb_8000C2F8(Ground_801C3FA4(gobj,0),Ground_801C3FA4(Ground_GetMapGObj(1),29));
    GET_GROUND(gobj)->x10_flags.b2=false;
    DELFINO_SET(gobj,state);
}
static void delfino_lights_proc(Ground_GObj* gobj)
{
    DelfinoLights state=DELFINO_GET(DelfinoLights,gobj);
    HSD_GObj* it;
    HSD_JObj* joint;
    Vec3 position;
    if(!state.first) {
        for(it=HSD_GObjPLinkHead[3];it;it=it->next) {
            if(it->classifier==12 || it->classifier==13) {
                HSD_LObj* first=GET_LOBJ(it);
                if(first && first->next) {
                    if(it->classifier==12) state.first=first->next;
                    else state.second=first->next;
                }
            }
        }
    }
    joint=Ground_801C3FA4(gobj,2);
    if(joint) {
        lb_8000B1CC(joint,NULL,&position);
        position.x*=0.1F;position.y*=0.1F;position.z*=0.1F;
        if(state.first) state.first->position->pos=position;
        if(state.second) state.second->position->pos=position;
    }
    DELFINO_SET(gobj,state);
}
static void delfino_empty(void) {}
static void delfino_demo(s32 unused) {(void)unused;}
static void delfino_map_empty(Ground_GObj* gobj) {(void)gobj;}
static bool delfino_predicate(Ground_GObj* gobj) {(void)gobj;return false;}
static bool delfino_false(void) {return false;}
static lbColl_80008D30_arg1* delfino_touch(int unused){(void)unused;return NULL;}
static bool delfino_shadow(Vec3* pos,int index,HSD_JObj* joint)
{(void)pos;(void)index;(void)joint;return true;}
static void delfino_init(void)
{
    static const u8 order[]={0,1,2,14,7,8,9,10,11,12,13,15,16};
    int i;
    delfino_params=Ground_GetYakumonoParam();
    for(i=0;i<sizeof(order);i++) delfino_create(order[i]);
    Ground_801C39C0();Ground_801C3BB4();
}
StageData* grAkDelfinoConfigure(const StageData* host)
{
    int i;
    if(!host) return NULL;
    delfino_data=*host;
    delfino_params=NULL;
    memset(delfino_callbacks,0,sizeof(delfino_callbacks));
    for(i=0;i<17;i++) {
        delfino_callbacks[i].callback1=delfino_predicate;
        delfino_callbacks[i].callback3=delfino_map_empty;
    }
    delfino_callbacks[0].on_init=Ground_StartMapAnim;
    delfino_callbacks[0].gobj_proc=delfino_map_empty;
    delfino_callbacks[1].on_init=delfino_main_init;
    delfino_callbacks[1].gobj_proc=delfino_main_proc;
    delfino_callbacks[1].x10.flags=0xc0000000;
    delfino_callbacks[2].on_init=delfino_platform_init;
    delfino_callbacks[2].gobj_proc=delfino_platform_proc;
    for(i=3;i<7;i++) {
        delfino_callbacks[i].on_init=delfino_extra_init;
        delfino_callbacks[i].gobj_proc=delfino_extra_proc;
    }
    for(i=7;i<17;i++) {
        delfino_callbacks[i].on_init=delfino_prop_init;
        delfino_callbacks[i].gobj_proc=delfino_prop_proc;
    }
    delfino_callbacks[14].on_init=delfino_lights_init;
    delfino_callbacks[14].gobj_proc=delfino_lights_proc;
    delfino_data.callbacks=delfino_callbacks;
    delfino_data.on_init=delfino_init;
    delfino_data.on_demo_init=delfino_demo;
    delfino_data.on_load=delfino_empty;
    delfino_data.on_start=delfino_empty;
    delfino_data.callback4=delfino_false;
    delfino_data.on_touch_line=delfino_touch;
    delfino_data.on_check_shadow_render=delfino_shadow;
    return &delfino_data;
}

#include "grakstate.h"
u32 grAkDelfinoStateHash(u32 h)
{
    Ground_GObj* main=Ground_GetMapGObj(1),*platform=Ground_GetMapGObj(2);
    h=grAkHashMap(h,main);h=grAkHashMap(h,platform);
    if(main){
        DelfinoMain s=DELFINO_GET(DelfinoMain,main);
        h=grAkHashWord(h,s.timer);h=grAkHashWord(h,s.wait);
        h=grAkHashWord(h,s.current);h=grAkHashWord(h,s.previous);
        h=grAkHashWord(h,s.route);h=grAkHashWord(h,s.water_active);
        h=grAkHashFloat(h,s.water_y);h=grAkHashWord(h,s.ambience);
        for(int i=0;i<9;i++)h=grAkHashFloat(h,s.heights[i]);
    }
    if(platform){
        DelfinoPlatform s=DELFINO_GET(DelfinoPlatform,platform);
        h=grAkHashMap(h,s.extra);h=grAkHashWord(h,s.phase);h=grAkHashWord(h,s.timer);
    }
    Ground_GObj* bird=Ground_GetMapGObj(7);
    h=grAkHashMap(h,bird);if(bird)h=grAkHashWord(h,DELFINO_GET(int,bird));
    return h;
}
