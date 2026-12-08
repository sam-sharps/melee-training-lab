#include "graknative.h"
#include "grakstate.h"
#include "grexternal.h"
#include "inlines.h"
#include <melee/ef/efsync.h>
#include <melee/it/inlines.h>
#include <melee/it/item.h>
#include <melee/it/it_26B1.h>
#include <melee/it/it_2725.h>
#include <melee/lb/lbvector.h>
#include <melee/mp/mplib.h>
#include <melee/mp/types.h>
#include <melee/pl/player.h>
#include <math.h>
#include <string.h>

/* Exact Akaneia1.0.1 GrOSz stage4536/item956 bytes; identities checked by
 * graknative.c. The original map3 R-wing quarantine remains in grexternal:
 * init runs, its render/proc are suppressed by the existing console policy.
 * All actor state below lives in the snapshotted Ground/Item unions. */
typedef struct {
    int state, fire, cooldown, wait, turn, waypoint_wait, duration, leaving;
    float reserved, phase;
    const s16* path;
    u16 waypoint;
    Vec3 pos, target, velocity;
} SectorVars;
typedef struct { s16 free_flight, ignore_collision; Vec3 current, previous; } SectorLaser;
_Static_assert(sizeof(SectorVars)<=sizeof(((Ground*)0)->u),"Sector actor storage");
_Static_assert(sizeof(SectorLaser)<=sizeof(((Item*)0)->xDD4_itemVar),"Sector laser storage");
static const u8* sector_params;
static StageData sector_data;
static StageCallbacks sector_callbacks[4];
static const s16 sector_paths[4][8] = {
    {12,15,16,17,18,19,13,-1}, {13,19,18,17,16,15,12,-1},
    {14,17,16,15,12,-1,-1,-1}, {14,17,18,19,13,-1,-1,-1},
};
static s32 si(int off){return ((const DiscS32*)(sector_params+off))->v;}
static float sf(int off){return ((const DiscF32*)(sector_params+off))->v;}
static SectorVars* sv(Ground_GObj*g){return(SectorVars*)&GET_GROUND(g)->u;}
static SectorLaser* sl(Item_GObj*g){return(SectorLaser*)&GET_ITEM(g)->xDD4_itemVar;}
static void sector_noop(void){}
static void sector_demo(s32 x){(void)x;}
static void sector_map_noop(Ground_GObj*g){(void)g;}
static bool sector_false(Ground_GObj*g){(void)g;return false;}
static bool sector_predicate(void){return false;}
static lbColl_80008D30_arg1* sector_touch(int x){(void)x;return NULL;}
static bool sector_shadow(Vec3*pos,int x,HSD_JObj*j){Vec3 p;(void)x;lb_8000B1CC(j,NULL,&p);return p.y<pos->y;}
static void sector_map_init(Ground_GObj*g){Ground_StartMapAnim(g);}
static void sector_wind(Ground_GObj*g){(void)g;lb_800115F4();}
static void sector_state(Ground_GObj*g,int state)
{
    SectorVars*v=sv(g);HSD_JObj*j=Ground_801C3FA4(g,0);
    lb_8000B804(j,(HSD_Joint*)j->id);
    GET_JOBJ(g)->translate=(Vec3){0,0,0};
    grAnime_801C8138(g,GET_GROUND(g)->map_id,state);
    v->turn=si(0x20)+HSD_Randi(si(0x24)-si(0x20));v->state=state;
    if(state==9){v->wait=si(0x38)+HSD_Randi(si(0x3c)-si(0x38));HSD_JObjSetFlagsAll(GET_JOBJ(g),JOBJ_HIDDEN);}
    else {HSD_JObjClearFlagsAll(GET_JOBJ(g),JOBJ_HIDDEN);if(state<2){mpJointListAdd(1);return;}}
    mpLib_80057BC0(1);
}
static bool sector_next(Ground_GObj*g)
{
    SectorVars*v=sv(g);
    if(!v->path||v->path[v->waypoint]==-1)return true;
    lb_8000B1CC(Ground_801C3FA4(Ground_GetMapGObj(2),v->path[v->waypoint]),NULL,&v->target);
    v->velocity=(Vec3){0,0,0};++v->waypoint;return v->path[v->waypoint]==-1;
}
static void sector_path(Ground_GObj*g,const s16*path)
{
    SectorVars*v=sv(g);v->leaving=0;v->path=path;v->waypoint=0;
    sector_next(g);v->pos=v->target;sector_next(g);
    v->waypoint_wait=si(0x30)+HSD_Randi(si(0x34)-si(0x30));
    v->duration=si(0x28)+HSD_Randi(si(0x2c)-si(0x28));
    grExternalStageNativePlaySfx(1);sector_state(g,0);
}
static void sector_move(Ground_GObj*g)
{
    SectorVars*v=sv(g);const double dt=0x1.119ce075f6fd2p-6;
    double omega=(double)(2.0f/sf(0x14));float x=(float)(omega*dt);
    float decay=1.0f/(x*0.48f*x+x+1.0f+x*0.235f*x*x);
    float*pos=&v->pos.x,*target=&v->target.x,*vel=&v->velocity.x;
    for(int i=0;i<3;i++){
        float delta=pos[i]-target[i];float temp=(float)((double)((float)((double)delta*omega)+vel[i])*dt);
        vel[i]=(vel[i]-(float)((double)temp*omega))*decay;
        pos[i]=(float)((double)delta+(double)temp)*decay+target[i];
    }
    GET_JOBJ(g)->translate=v->pos;
    GET_JOBJ(g)->translate.y+=sinf((float)((double)(v->phase+v->phase)*0x1.921fb54442d18p+1))*sf(0x18);
    v->phase=fmodf(v->phase+sf(0x1c),1.0f);HSD_JObjSetMtxDirtySub(GET_JOBJ(g));
    if(!v->leaving){if(v->waypoint_wait<1){v->waypoint_wait=si(0x30)+HSD_Randi(si(0x34)-si(0x30));if(sector_next(g))v->leaving=1;}else v->waypoint_wait--;}
}
static void sector_laser_update(Item_GObj*g)
{
    Item*it=GET_ITEM(g);SectorLaser*v=sl(g);v->previous=v->current;
    lb_8000B1CC(it->xBBC_dynamicBoneTable->bones[1],NULL,&v->current);
}
static void sector_laser_spawn(Vec3*from,Vec3*to,s16 ignore)
{
    SpawnItem spawn={0};spawn.kind=It_Kind_Heiho;spawn.pos=spawn.prev_pos=*to;
    Item_GObj*g=Item_80268B18(&spawn);if(!g)return;
    Item*it=GET_ITEM(g);SectorLaser*v=sl(g);it_80275158(g,400.0f);it->facing_dir=-1.0f;
    v->free_flight=0;v->ignore_collision=ignore;
    Vec3 dir={to->x-from->x,to->y-from->y,to->z-from->z};lbVector_Normalize(&dir);
    HSD_JObj*j=it->xBBC_dynamicBoneTable->bones[0];j->rotate.x=asinf(dir.y);j->rotate.y=atan2f(dir.x,dir.z);j->rotate.z=0;HSD_JObjSetMtxDirtySub(j);
    it_8026B3A8(g);Item_80268E5C(g,0,2);it->xDCC_flag.b3=false;
}
static void sector_fire(Ground_GObj*g)
{
    Vec3 from,to;grExternalStageNativePlaySfx(2);
    for(int joint=3;joint<=4;joint++){
        lb_8000B1CC(Ground_801C3FA4(g,2),NULL,&from);lb_8000B1CC(Ground_801C3FA4(g,joint),NULL,&to);
        from.y=to.y;from.z=to.z;sector_laser_spawn(&from,&to,0);
    }
}
static void sector_actor_init(Ground_GObj*g)
{
    SectorVars*v=sv(g);memset(v,0,sizeof(*v));sector_state(g,9);Ground_InitMapColl(GET_JOBJ(g),GET_GROUND(g)->map_id);
}
static void sector_actor_proc(Ground_GObj*g)
{
    SectorVars*v=sv(g);
    if(v->state<=5&&((0x2dU>>v->state)&1)){
        if(v->duration>0&&--v->duration==0){v->target.y=300.0f;v->leaving=1;}
        if(v->leaving){Vec3 d={v->target.x-v->pos.x,v->target.y-v->pos.y,v->target.z-v->pos.z};if(d.x*d.x+d.y*d.y+d.z*d.z<25.0f)sector_state(g,9);else sector_move(g);}
        else sector_move(g);
    }
    switch(v->state){
    case 0:case 3:
        if(!v->leaving){
            if(v->fire>0){v->fire--;v->cooldown=si(8)+HSD_Randi(si(12)-si(8));sector_fire(g);sector_state(g,v->state==0?1:4);}
            else{
                if(v->turn<1)sector_state(g,v->state==0?2:5);else v->turn--;
                if(v->cooldown>0)v->cooldown--;else{Vec3 p,target;lb_8000B1CC(Ground_801C3FA4(g,0),NULL,&p);
                    for(int i=0;i<4;i++){Player_LoadPlayerCoords(i,&target);if(target.x<p.x&&fabsf(p.x-target.x)<Ground_801C0498()*50.0f)v->fire=si(4);}}
            }
        }break;
    case 1:case 4:if(grAnime_801C83D0(g,3,7))sector_state(g,v->state==1?0:3);break;
    case 2:case 5:if(grAnime_801C83D0(g,2,7))sector_state(g,v->state==2?3:0);break;
    case 6:if(grAnime_801C83D0(g,0,7))sector_state(g,9);break;
    case 9:if(v->wait>0)v->wait--;else if(HSD_Randf()<sf(0))sector_path(g,sector_paths[HSD_Randi(4)]);else sector_state(g,6);break;
    }Ground_UpdateMapColl(g);
}
static bool sector_laser_hit(Item_GObj*g)
{
    Vec3 p;Item*it=GET_ITEM(g);lb_8000B1CC(it->xBBC_dynamicBoneTable->bones[1],NULL,&p);
    efSync_Spawn(0x40e,g,&p);Item_8026AE84(it,0x74,0x7f,0x40);return true;
}
static bool sector_laser_reflect(Item_GObj*g)
{
    Item*it=GET_ITEM(g);SectorLaser*v=sl(g);Vec3 dir;
    lb_8000B1CC(it->xBBC_dynamicBoneTable->bones[1],NULL,&it->pos);
    if(!v->free_flight)dir=(Vec3){-(v->current.x-v->previous.x),v->current.y-v->previous.y,v->current.z-v->previous.z};
    else{it->x40_vel.x=-it->x40_vel.x;dir=it->x40_vel;}
    lbVector_Normalize(&dir);HSD_JObj*j=it->xBBC_dynamicBoneTable->bones[0];j->rotate.x=asinf(dir.y);j->rotate.y=atan2f(dir.x,dir.z);j->rotate.z=0;HSD_JObjSetMtxDirtySub(j);return false;
}
static bool sector_laser_anim(Item_GObj*g)
{
    Item*it=GET_ITEM(g);SectorLaser*v=sl(g);
    if(!it_80272C6C(g)){if(!v->free_flight)it->x40_vel=(Vec3){v->current.x-v->previous.x,v->current.y-v->previous.y,v->current.z-v->previous.z};v->free_flight=1;}
    else if(!v->free_flight)sector_laser_update(g);
    it_80273130(g);return false;
}
static bool sector_laser_coll(Item_GObj*g)
{
    Item*it=GET_ITEM(g);if(sl(g)->ignore_collision)return false;
    Vec3 a,b,p;int line;lb_8000B1CC(it->xBBC_dynamicBoneTable->bones[0],NULL,&a);lb_8000B1CC(it->xBBC_dynamicBoneTable->bones[1],NULL,&b);
    if(mpCheckAllRemap(&p,&line,NULL,NULL,-1,-1,a.x,a.y,b.x,b.y)){
        CollLine*c=&mpGetGroundCollLine()[line];if((c->flags&0x10000)&&!(c->inner->lo_flags&0x100)){
            efSync_Spawn(0x40e,g,&p);Item_8026AE84(it,0x74,0x7f,0x40);return true;}}
    return false;
}
static bool sector_true(Item_GObj*g){(void)g;return true;}
const ItemLogicTable* grAkSectorItemLogic(void)
{
    static ItemStateTable state={0,sector_laser_anim,sector_map_noop,sector_laser_coll};
    static const ItemLogicTable logic={.states=&state,.destroyed=sector_map_noop,.dmg_dealt=sector_laser_hit,.reflected=sector_laser_reflect,.clanked=sector_laser_hit,.absorbed=sector_true,.shield_bounced=sector_true,.hit_shield=sector_true};return &logic;
}
static void sector_init(void)
{
    sector_params=Ground_GetYakumonoParam();HSD_ASSERT(649,sector_params);
    for(int map=0;map<4;map++){StageCallbacks*callbacks=grExternalStageGetMapCallbacks(map,sector_callbacks,4);if(!callbacks)continue;Ground_GObj*g=Ground_GetStageGObj(map);grExternalStageObserveGroundResult(g);if(g)Ground_SetupStageCallbacks(g,callbacks);}
    Ground_801C39C0();Ground_801C3BB4();
}
StageData* grAkSectorConfigure(const StageData*host)
{
    sector_data=*host;sector_params=NULL;
    for(int i=0;i<4;i++)sector_callbacks[i]=(StageCallbacks){sector_map_init,sector_false,sector_map_noop,sector_map_noop,0};
    sector_callbacks[1].x10.flags=0x80000000;sector_callbacks[1].gobj_proc=sector_wind;
    sector_callbacks[3].on_init=sector_actor_init;sector_callbacks[3].gobj_proc=sector_actor_proc;
    sector_data.callbacks=sector_callbacks;sector_data.on_init=sector_init;sector_data.on_demo_init=sector_demo;
    sector_data.on_load=sector_data.on_start=sector_noop;sector_data.callback4=sector_predicate;
    sector_data.on_touch_line=sector_touch;sector_data.on_check_shadow_render=sector_shadow;return &sector_data;
}

u32 grAkSectorStateHash(u32 hash)
{
    Ground_GObj*g=Ground_GetMapGObj(3);hash=grAkHashMap(hash,g);if(!g)return hash;
    SectorVars*v=sv(g);const s32 words[]={v->state,v->fire,v->cooldown,v->wait,v->turn,v->waypoint_wait,v->duration,v->leaving,v->waypoint};
    for(unsigned i=0;i<ARRAY_SIZE(words);i++)hash=grAkHashWord(hash,words[i]);
    u32 path=UINT32_MAX;for(int i=0;i<4;i++)if(v->path==sector_paths[i])path=i;
    hash=grAkHashWord(hash,path);hash=grAkHashFloat(hash,v->reserved);hash=grAkHashFloat(hash,v->phase);
    hash=grAkHashVec(hash,&v->pos);hash=grAkHashVec(hash,&v->target);return grAkHashVec(hash,&v->velocity);
}
