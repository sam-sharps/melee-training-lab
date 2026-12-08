#include "graknative.h"
#include "grakstate.h"
#include "grexternal.h"
#include "grdatfiles.h"
#include "inlines.h"
#include <melee/ft/fighter.h>
#include <melee/ft/ft_0892.h>
#include <melee/ft/ftanim.h>
#include <melee/ft/types.h>
#include <melee/ft/kinds/ftFox/forward.h>
#include <melee/ft/kinds/ftFox/types.h>
#include <melee/gm/gm_1A36.h>
#include <melee/if/ifall.h>
#include <melee/pl/player.h>
#include <melee/if/ifcoget.h>
#include <melee/gm/gmscene.h>
#include <sysdolphin/baselib/aobj.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/mtx.h>
#include <sysdolphin/baselib/sislib.h>
#include <sysdolphin/baselib/synth.h>
#include <sysdolphin/baselib/tobj.h>
#include <string.h>

/* Akaneia1.0.1 GrFc.dat module7152 bytes, SHA256
 * c1f1c8c2a16896ba13f6e9bba12e8c2385ed932e0449b2bb4aab5894ef396049.
 * Typed translation preserves11 callback rows, creation order, weather,
 * constrained scenery, sirens, and Fox/Falco codec sequence. Disc parameters
 * retain their BE32 layout; all mutable actor state uses Ground's snapshot
 * storage. Module AXPlaySound uses the existing console IgnoreSound bridge. */
typedef struct {int material,portrait,sound,sis;} FichinaLine;
typedef struct {
    Ground_GObj* weather;
    int change_timer,weather_timer,appearance,sound_handle;
} FichinaWeather;
typedef struct {
    int used;
    const FichinaLine* lines;
    int line_index,line_count;
    Ground_GObj* sirens[2];
    int siren_timer;
} FichinaCodec;
typedef struct {HSD_JObj* anchor;HSD_JObj* joints[8];int frame;} FichinaAttached;
typedef struct {int state,timer;const FichinaLine* line;HSD_Text* text;} FichinaOverlay;
typedef struct {int state,timer;} FichinaSiren;
typedef struct DISC_STRUCT {int joint,unused;DISC_PTR(DiscU16) frames;} FichinaSoundJoint;
_Static_assert(sizeof(FichinaAttached)<=sizeof(((Ground*)0)->u),"Fichina scenery state");
_Static_assert(sizeof(FichinaCodec)<=sizeof(((Ground*)0)->u),"Fichina codec state");
_Static_assert(sizeof(FichinaOverlay)<=sizeof(((Ground*)0)->u),"Fichina text state");
static const u8* fichina_params;
static StageData fichina_data;
static StageCallbacks fichina_callbacks[11];
static const FichinaLine fox_lines[]={{7,0,2,2},{4,0,3,3},{10,0,4,4},{8,0,5,5},{6,1,6,6},{5,2,7,7},{4,0,8,8}};
static const FichinaLine falco_lines[]={{5,2,9,9},{3,0,10,10},{7,0,11,11},{6,1,12,12},{9,0,13,13},{6,1,14,14},{10,0,15,15}};
/* Retained module dialogue data. Wolf is an external fighter and is not in
 * the native stock roster; no generic fighter-name heuristic is applied. */
static const FichinaLine wolf_lines[]={{4,0,16,16},{8,0,17,17},{5,1,18,18},{10,0,19,19},{6,1,20,20},{5,2,21,21},{3,0,22,22},{5,2,23,23},{3,0,24,24}};
static s32 fi(int off){return ((const DiscS32*)(fichina_params+off))->v;}
static float ff(int off){return ((const DiscF32*)(fichina_params+off))->v;}
static void* fv(Ground_GObj*g){return &GET_GROUND(g)->u;}
static void fichina_noop(void){}
static void fichina_demo(s32 i){(void)i;}
static void fichina_map_noop(Ground_GObj*g){(void)g;}
static bool fichina_false(Ground_GObj*g){(void)g;return false;}
static bool fichina_pred(void){return false;}
static lbColl_80008D30_arg1* fichina_touch(int i){(void)i;return NULL;}
static bool fichina_shadow(Vec3*p,int i,HSD_JObj*j){Vec3 out;(void)i;lb_8000B1CC(j,NULL,&out);return out.y<p->y;}
static Ground_GObj* fichina_create(int map)
{
    StageCallbacks*callbacks=grExternalStageGetMapCallbacks(map,fichina_callbacks,11);
    if(!callbacks)return NULL;
    Ground_GObj*g=Ground_GetStageGObj(map);grExternalStageObserveGroundResult(g);
    if(g)Ground_SetupStageCallbacks(g,callbacks);return g;
}
static int fichina_sound(int sound,int volume,int pan)
{
    /* Exact installed console adapter contract: imported AXPlaySound returns
     * -1, while codec voices use Ground_801C5440 below. */
    (void)sound;(void)volume;(void)pan;return -1;
}
static void fichina_simple_init(Ground_GObj*g){Ground_StartMapAnim(g);}
static void fichina_background_init(Ground_GObj*g){Ground_StartMapAnim(g);GET_GROUND(g)->x10_flags.b2=false;}
static void fichina_siren_state(Ground_GObj*g,int state,int timer)
{
    FichinaSiren*v=fv(g);v->state=state;v->timer=timer;grAnime_801C8138(g,GET_GROUND(g)->map_id,state);
    if(state==2)fichina_sound(0x19,0xaa,0x7f);else if(state==3)fichina_sound(0x1b,0xff,0x7f);else if(state==1)fichina_sound(0x1a,0xff,0x7f);
}
static Ground_GObj* fichina_attach_siren(Ground_GObj*g,int joint)
{
    Ground_GObj*s=fichina_create(10);lb_8000C2F8(Ground_801C3FA4(s,0),Ground_801C3FA4(g,joint));return s;
}
static Ground_GObj* fichina_attach(HSD_JObj*anchor)
{
    Ground_GObj*g=fichina_create(7);FichinaAttached*v=fv(g);HSD_JObj*j=Ground_801C3FA4(g,0);
    lb_8000C2F8(j,anchor);v->anchor=anchor;
    HSD_JObjReqAnimAllByFlags(j,0x7ff,(float)HSD_Randi((int)lbGetJObjEndFrame(j)));HSD_JObjAnim(j);
    HSD_ForeachAnim(j,6,0xffff,HSD_AObjSetRate,6,1,(double)HSD_Randf()*0.6+0.4);return g;
}
static int fichina_weather_wait(void){return(int)((float)fi(0x10)+(float)(fi(0x14)-fi(0x10))*HSD_Randf());}
static void fichina_wind(int duration,int radius,int strength)
{
    Vec3 direction={1,0,0};lb_80011A50(&direction,duration,ff(radius),0,ff(strength),-100000,100000,100000,-100000);
}
static void fichina_weather_init(Ground_GObj*g)
{
    FichinaWeather*v=fv(g);Ground_StartMapAnim(g);
    for(int i=fi(4);i<=fi(8);i++){HSD_JObj*j=Ground_801C3FA4(g,i);if(j)fichina_attach(j);}
    v->weather=fichina_create(6);v->weather_timer=fichina_weather_wait();v->change_timer=-1;v->appearance=0;
    v->sound_handle=fichina_sound(0,0xff,0x7f);fichina_wind(-1,0x20,0x24);
    Ground_GObj*attached=fichina_create(8);FichinaAttached*a=fv(attached);a->anchor=Ground_801C3FA4(g,2);lb_8000C2F8(Ground_801C3FA4(attached,0),a->anchor);
}
static void fichina_siren_warning(void)
{
    Ground_GObj*g=Ground_GetMapGObj(2);FichinaCodec*v=fv(g);
    for(int i=0;i<2;i++)if(v->sirens[i])fichina_siren_state(v->sirens[i],1,30);
    grAnime_801C8138(g,GET_GROUND(g)->map_id,1);v->siren_timer=180;
}
static void fichina_weather_proc(Ground_GObj*g)
{
    FichinaWeather*v=fv(g);
    if(v->weather_timer<1){fichina_wind(fi(0x28),0x2c,0x30);grAnime_801C8138(v->weather,GET_GROUND(v->weather)->map_id,1);fichina_sound(1,0xff,0x7f);v->change_timer=fi(0xc);v->weather_timer=fichina_weather_wait();}
    else if(--v->weather_timer==fi(0x18))fichina_siren_warning();
    if(v->change_timer>=0){if(v->change_timer==0){v->appearance++;if(v->appearance>=fi(0x1c))v->appearance=0;
        HSD_JObj*j=Ground_801C3FA4(g,0);float frame=lbGetJObjCurrFrame(j);grAnime_801C8138(g,GET_GROUND(g)->map_id,v->appearance);HSD_JObjReqAnimAllByFlags(j,0x7ff,frame);HSD_JObjAnim(j);
        Ground_GObj*bg=Ground_GetMapGObj(3);if(bg)grAnime_801C8138(bg,3,v->appearance);}
        v->change_timer--;}
    lb_800115F4();
}
static FichinaCodec* fichina_codec(void){return fv(Ground_GetMapGObj(2));}
static void fichina_taunt_anim(Fighter_GObj*g);
static void fichina_taunt_state(Fighter_GObj*g)
{
    static const int motions[2][3]={{ftFx_MS_AppealSStartR,ftFx_MS_AppealSR,ftFx_MS_AppealSEndR},{ftFx_MS_AppealSStartL,ftFx_MS_AppealSL,ftFx_MS_AppealSEndL}};
    Fighter*f=GET_FIGHTER(g);Fighter_ChangeMotionState(g,motions[f->mv.fx.AppealS.facingDir][f->mv.fx.AppealS.animCount],0,0,1,0,NULL);f->anim_cb=fichina_taunt_anim;
}
static void fichina_taunt_damage(Fighter_GObj*g)
{
    fichina_codec()->line_index=-1;Ground_GObj*overlay=Ground_GetMapGObj(9);if(overlay)Ground_801C4A08(overlay);GET_FIGHTER(g)->take_dmg_cb=NULL;
}
static void fichina_taunt_anim(Fighter_GObj*g)
{
    Fighter*f=GET_FIGHTER(g);if(f->x2210.throw_flags&0x10){f->x2210.throw_flags&=~0x10;fichina_codec()->line_index=0;f->take_dmg_cb=fichina_taunt_damage;}
    if(!ftAnim_IsFramesRemaining(g)){if(++f->mv.fx.AppealS.animCount<3)fichina_taunt_state(g);else ft_8008A2BC(g);}
}
static void fichina_check_taunt(Fighter_GObj*g)
{
    Fighter*f=GET_FIGHTER(g);FichinaCodec*v=fichina_codec();
    if(f->motion_id!=14||(f->input.held_buttons[0]&4)||f->x682!=1)return;
    if(f->kind==Ft_Kind_Fox){v->lines=fox_lines;v->line_count=ARRAY_SIZE(fox_lines);}
    else if(f->kind==Ft_Kind_Falco){v->lines=falco_lines;v->line_count=ARRAY_SIZE(falco_lines);}
    else return;
    v->used=1;f->mv.fx.AppealS.facingDir=f->facing_dir!=1.0f;f->mv.fx.AppealS.animCount=0;f->x2210.throw_flags=0;fichina_taunt_state(g);
}
static void fichina_codec_update(FichinaCodec*v)
{
    if(v->line_index==-1){if(!v->used)for(int i=0;i<6;i++)if(Player_GetPlayerSlotType(i)!=3){Fighter_GObj*f=Player_GetEntity(i);if(f)fichina_check_taunt(f);}return;}
    ifAll_802F3394();HSD_SynthStreamSetVolume(0.6f);un_802FF570();
    if(Ground_GetMapGObj(9))return;
    if(v->line_index>=v->line_count){v->line_index=-1;ifAll_802F33CC();HSD_SynthStreamSetVolume(1.0f);un_802FF620();return;}
    Ground_GObj*g=fichina_create(9);HSD_ASSERT(352,g);FichinaOverlay*o=fv(g);o->state=0;o->timer=10;o->line=&v->lines[v->line_index++];grAnime_801C8138(g,GET_GROUND(g)->map_id,0);
}
static void fichina_main_init(Ground_GObj*g)
{
    FichinaCodec*v=fv(g);memset(v,0,sizeof(*v));GET_GROUND(g)->x10_flags.b5=true;
    grAnime_801C8138(g,2,0);v->line_index=-1;v->sirens[0]=fichina_attach_siren(g,7);v->sirens[1]=fichina_attach_siren(g,14);
    Ground_InitMapColl(GET_JOBJ(g),GET_GROUND(g)->map_id);
}
static void fichina_main_proc(Ground_GObj*g)
{
    FichinaCodec*v=fv(g);Ground_UpdateMapColl(g);fichina_codec_update(v);
    if(v->siren_timer>0&&--v->siren_timer==0)grAnime_801C8138(g,GET_GROUND(g)->map_id,0);
}
static void fichina_attached_scale(Ground_GObj*g)
{
    FichinaAttached*v=fv(g);HSD_JObj*j=Ground_801C3FA4(g,0);HSD_MtxGetScale(v->anchor->mtx,&j->scale);
    j->scale.x/=80.0f;j->scale.y/=80.0f;j->scale.z/=80.0f;HSD_JObjSetMtxDirtySub(j);
}
static void fichina_sound_init(Ground_GObj*g)
{
    FichinaAttached*v=fv(g);Ground_StartMapAnim(g);FichinaSoundJoint*table=DP(FichinaSoundJoint,((const DiscU32*)(fichina_params+0x34))->v);
    for(int i=0;i<8;i++)v->joints[i]=Ground_801C3FA4(g,table[i].joint);v->frame=0;
}
static void fichina_sound_proc(Ground_GObj*g)
{
    FichinaAttached*v=fv(g);FichinaSoundJoint*table=DP(FichinaSoundJoint,((const DiscU32*)(fichina_params+0x34))->v);
    for(int i=0;i<8;i++){DiscU16*frames=DP(DiscU16,table[i].frames);for(int n=0;frames[n].v!=0xffff;n++)if(frames[n].v==v->frame){
        Vec3 p;lb_8000B1CC(v->joints[i],NULL,&p);float pan=p.x/2000.0f,vol=800.0f/p.z;if(vol<0)vol=-vol;if(vol>1)vol=1;if(pan<0)pan=0;else if(pan>1)pan=1;
        fichina_sound(0x1c,(int)(vol*128.0f),(int)(pan*80.0f+127.0f));}}
    if(++v->frame>1600)v->frame=0;fichina_attached_scale(g);
}
static void fichina_overlay_draw(Ground_GObj*g,intptr_t pass)
{
    FichinaOverlay*v=fv(g);bool hidden=gm_GetDbPauseFlag(1)||gm_GetDbPauseFlag(2)||Camera_8003010C();if(v->text)v->text->hidden=hidden;
    if(!hidden)grDisplay_801C5DB0(g,pass);
}
static void fichina_overlay_init(Ground_GObj*g){GET_JOBJ(g)->scale=(Vec3){1,1,1};HSD_JObjSetMtxDirtySub(GET_JOBJ(g));g->render_cb=fichina_overlay_draw;}
static void fichina_overlay_proc(Ground_GObj*g)
{
    Ground*ground=GET_GROUND(g);FichinaOverlay*v=fv(g);
    if(v->state==1){if(--v->timer<0&&!Ground_801C54DC(ground,0)){v->state=2;grAnime_801C8138(g,ground->map_id,2);HSD_SisLib_803A5DA0(1);}return;}
    if(v->state==2){if(grAnime_801C83D0(g,1,2))Ground_801C4A08(g);return;}
    if(v->state!=0)return;
    if(v->timer==0)Ground_801C53EC(0xb2);v->timer--;
    if(!grAnime_801C83D0(g,1,2))return;
    v->state=1;v->timer=60;grAnime_801C8138(g,ground->map_id,1);
    UnkArchiveStruct*archive=grDatFiles_801C6330(ground->map_id);HSD_ASSERT(473,archive);
    struct UnkStageDat_x8_t*map=MAP_GOBJ_DESC(archive->unk4,ground->map_id);
    HSD_JObj*j=Ground_801C3FA4(g,1);HSD_MatAnimJoint*mat=DP(HSD_MatAnimJoint,DP(DiscU32,map->unk8)[v->line->material].v);
    HSD_JObjAddAnim(j,NULL,mat,NULL);HSD_JObjReqAnim(j,0);HSD_JObjAnim(j);
    j=Ground_801C3FA4(g,3);j->u.dobj->mobj->tobj->aobj->curr_frame=0;HSD_JObjReqAnim(j,(float)v->line->portrait);
    HSD_SisLib_803A611C(1,NULL,9,0xd,0,1,0,7);v->text=HSD_SisLib_803A5ACC(1,0,140,380,0,288,96);v->text->text_color=(GXColor){255,255,255,255};HSD_SisLib_803A6368(v->text,v->line->sis);
    /* Existing support table has bank0, identical to the console adapter. */
    Ground_801C5440(ground,0,v->line->sound);
}
static void fichina_siren_init(Ground_GObj*g){Ground_StartMapAnim(g);FichinaSiren*v=fv(g);v->state=0;v->timer=-1;}
static void fichina_siren_proc(Ground_GObj*g)
{
    FichinaSiren*v=fv(g);if(!v->state||v->timer<0||--v->timer!=0)return;
    if(v->state==1)fichina_siren_state(g,2,140);else if(v->state==2)fichina_siren_state(g,3,30);else if(v->state==3)fichina_siren_state(g,0,-1);
}
static void fichina_init(void)
{
    fichina_params=Ground_GetYakumonoParam();HSD_ASSERT(745,fichina_params);
    HSD_SisLib_804D1124[1]=HSD_ArchiveGetPublicAddress(grDatFiles_GetArchive()->unk0,"SIS_GrFichinaData");HSD_ASSERT(751,HSD_SisLib_804D1124[1]);
    const int order[]={0,3,4,1,5,2};for(int i=0;i<6;i++)fichina_create(order[i]);Ground_801C39C0();Ground_801C3BB4();Ground_801C438C(ff(0)*Ground_801C0498());
}
StageData* grAkFichinaConfigure(const StageData*host)
{
    fichina_data=*host;fichina_params=NULL;
    for(int i=0;i<11;i++)fichina_callbacks[i]=(StageCallbacks){fichina_simple_init,fichina_false,fichina_map_noop,fichina_map_noop,0};
    fichina_callbacks[1]=(StageCallbacks){fichina_weather_init,fichina_false,fichina_weather_proc,fichina_map_noop,0xc0000000};
    fichina_callbacks[2].on_init=fichina_main_init;fichina_callbacks[2].gobj_proc=fichina_main_proc;
    fichina_callbacks[3].on_init=fichina_callbacks[5].on_init=fichina_callbacks[6].on_init=fichina_background_init;
    fichina_callbacks[7].gobj_proc=fichina_attached_scale;
    fichina_callbacks[8].on_init=fichina_sound_init;fichina_callbacks[8].gobj_proc=fichina_sound_proc;
    fichina_callbacks[9]=(StageCallbacks){fichina_overlay_init,fichina_false,fichina_overlay_proc,fichina_map_noop,0x20000000};
    fichina_callbacks[10].on_init=fichina_siren_init;fichina_callbacks[10].gobj_proc=fichina_siren_proc;
    fichina_data.callbacks=fichina_callbacks;fichina_data.on_init=fichina_init;fichina_data.on_demo_init=fichina_demo;fichina_data.on_load=fichina_data.on_start=fichina_noop;
    fichina_data.callback4=fichina_pred;fichina_data.on_touch_line=fichina_touch;fichina_data.on_check_shadow_render=fichina_shadow;
    (void)wolf_lines;return &fichina_data;
}

u32 grAkFichinaStateHash(u32 hash)
{
    Ground_GObj*g=Ground_GetMapGObj(1);hash=grAkHashMap(hash,g);
    if(g){FichinaWeather*v=fv(g);hash=grAkHashMap(hash,v->weather);hash=grAkHashWord(hash,v->change_timer);hash=grAkHashWord(hash,v->weather_timer);hash=grAkHashWord(hash,v->appearance);}
    g=Ground_GetMapGObj(2);hash=grAkHashMap(hash,g);
    if(g){FichinaCodec*v=fv(g);hash=grAkHashWord(hash,v->used);hash=grAkHashWord(hash,v->lines==fox_lines?0:v->lines==falco_lines?1:v->lines==wolf_lines?2:UINT32_MAX);
        hash=grAkHashWord(hash,v->line_index);hash=grAkHashWord(hash,v->line_count);hash=grAkHashWord(hash,v->siren_timer);
        for(int i=0;i<2;i++){hash=grAkHashMap(hash,v->sirens[i]);if(v->sirens[i]){FichinaSiren*s=fv(v->sirens[i]);hash=grAkHashWord(hash,s->state);hash=grAkHashWord(hash,s->timer);}}}
    g=Ground_GetMapGObj(8);hash=grAkHashMap(hash,g);if(g)hash=grAkHashWord(hash,((FichinaAttached*)fv(g))->frame);
    g=Ground_GetMapGObj(9);hash=grAkHashMap(hash,g);if(g){FichinaOverlay*v=fv(g);hash=grAkHashWord(hash,v->state);hash=grAkHashWord(hash,v->timer);hash=grAkHashWord(hash,v->line!=NULL);if(v->line){hash=grAkHashWord(hash,v->line->material);hash=grAkHashWord(hash,v->line->portrait);hash=grAkHashWord(hash,v->line->sound);hash=grAkHashWord(hash,v->line->sis);}}
    return hash;
}
