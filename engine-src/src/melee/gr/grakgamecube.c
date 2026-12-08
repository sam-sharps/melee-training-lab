#include "graknative.h"
#include "grakstate.h"
#include "grexternal.h"
#include "grdatfiles.h"
#include "inlines.h"
#include <melee/ef/efsync.h>
#include <melee/ft/fighter.h>
#include <melee/ft/ftcommon.h>
#include <melee/ft/ftcoll.h>
#include <melee/ft/ft_0D31.h>
#include <melee/ft/types.h>
#include <melee/ft/kinds/ftCommon/ftCo_Fall.h>
#include <melee/gm/gm_1601.h>
#include <melee/gm/gmvs.h>
#include <melee/gm/types.h>
#include <melee/if/if_2F6E.h>
#include <melee/if/types.h>
#include <melee/lb/lbaudio_ax.h>
#include <melee/pl/player.h>
#include <pc/net.h>
#include <sysdolphin/baselib/aobj.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/gobjplink.h>
#include <sysdolphin/baselib/memory.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/tobj.h>
#include <dolphin/card.h>
#include <math.h>
#include <string.h>

/* Typed translation of GrGc.dat grFunction, 34844 bytes, SHA256
 * ef2b4be8fdc89aa2c028ec78a5c6769f5d5caf2cbfa6087997060411dff26cf8.
 * Disk parameters/descriptors retain BE32 layout. Mutable event state resides
 * in Ground/Fighter unions and game-allocator memory, covered by snapshots.
 * Deterministic sessions (netplay/record/replay/sync tests) use one virtual
 * console without an imported memory card: select the module's empty-card
 * path before any local card access or shuffle RNG.
 * Offline card icon reads remain supported. All reads occur during on_init.
 */
typedef struct DISC_STRUCT {u8 code,width,spacing,pad;DISC_PTR(u8) pixels;} CubeGlyph;
typedef struct {char title[64];u8 pingpong,frames;u16 speed;HSD_ImageDesc* image[8];HSD_Tlut* tlut;} CubeIcon;
typedef struct {int wait,previous;Ground_GObj* active;} CubeManager;
typedef struct {s8 state,frame;u8 delay;s8 direction;CubeIcon* icon;Vec3 pos,scale;} CubeIconVars;
typedef struct {int duration,exit;void(*callback)(void);} CubeText;
typedef struct {int count,wait;Ground_GObj* icon[21];int lifetime,exit;} CubeCarousel;
typedef struct {HSD_JObj* root;HSD_JObj* joint[16];int lifetime,exiting;} CubeClock;
typedef struct {int timer,state;Vec3 pos;HSD_JObj* joint[8];} CubeCharacter;
typedef struct {Fighter_GObj* fighter;HSD_JObj* joint;HSD_JObj* score_joint;float x,y,height;u32 buttons;float velocity;u8 score,winner;int ai_timer;float ai_offset,ai_height;} CubePaddle;
typedef struct {HSD_JObj* ball;float x,y,radius,speed,vx,vy;CubePaddle paddle[2];float min_x,max_x,max_y,min_y;int state,timer;} CubePong;
typedef struct {CubePaddle* paddle;int appeared;} CubeFighter;
typedef struct {int state,timer;Ground_GObj* icon;} CubeSingle;
typedef struct {int state,timer;} CubeSpawn;
_Static_assert(sizeof(CubeCarousel)<=sizeof(((Ground*)0)->u),"Gamecube carousel state");
_Static_assert(sizeof(CubeClock)<=sizeof(((Ground*)0)->u),"Gamecube clock state");
_Static_assert(sizeof(CubePong)<=sizeof(((Ground*)0)->u),"Gamecube Pong state");
_Static_assert(sizeof(CubeFighter)<=sizeof(((Fighter*)0)->mv),"Gamecube fighter state");
static const u8* cube_params;
static DiscU32* cube_font;
static HSD_Joint *cube_joint,*cube_score_joint,*cube_smc_joint;
static HSD_AnimJoint *cube_enter,*cube_exit;
static HSD_MatAnimJoint *cube_enter_mat,*cube_exit_mat;
static CubeIcon cube_icons[21];
static u8 cube_icon_count,cube_icon_cursor,cube_icon_order[128];
static int cube_sound_volume;
static StageData cube_data;
static StageCallbacks cube_callbacks[12];
static s32 ci(int off){return ((const DiscS32*)(cube_params+off))->v;}
static float cf(int off){return ((const DiscF32*)(cube_params+off))->v;}
static Vec3 cv(int off){return(Vec3){cf(off),cf(off+4),cf(off+8)};}
static void* cu(Ground_GObj*g){return &GET_GROUND(g)->u;}
static HSD_JObj* cj(Ground_GObj*g,int n){return Ground_801C3FA4(g,n);}
static void cube_noop(void){}
static void cube_demo(s32 n){(void)n;}
static void cube_map_noop(Ground_GObj*g){(void)g;}
static bool cube_false(Ground_GObj*g){(void)g;return false;}
static bool cube_pred(void){return false;}
static lbColl_80008D30_arg1* cube_touch(int n){(void)n;return NULL;}
static bool cube_shadow(Vec3*p,int n,HSD_JObj*j){Vec3 q;(void)n;lb_8000B1CC(j,NULL,&q);return q.y<p->y;}
static void cube_anim(Ground_GObj*g,int state){grAnime_801C8138(g,GET_GROUND(g)->map_id,state);}
static void cube_simple(Ground_GObj*g){cube_anim(g,0);}
static void cube_rate(HSD_JObj*j,double rate){HSD_ForeachAnim(j,6,0xffff,HSD_AObjSetRate,6,1,rate);}
static Ground_GObj* cube_create(int map)
{
    StageCallbacks*cb=grExternalStageGetMapCallbacks(map,cube_callbacks,12);if(!cb)return NULL;
    Ground_GObj*g=Ground_GetStageGObj(map);grExternalStageObserveGroundResult(g);if(g)Ground_SetupStageCallbacks(g,cb);return g;
}
static void cube_sound(int sound,int volume,int pan)
{/* The installed console AXPlaySound bridge records but does not load banks. */
    (void)sound;(void)volume;(void)pan;
}
static HSD_DObj* cube_dobj(HSD_JObj*j,int index){HSD_DObj*d=j->u.dobj;while(index--){HSD_ASSERT(109,d&&d->next);d=d->next;}return d;}
static void cube_shuffle(void)
{
    for(int i=cube_icon_count-1;i>0;i--){int n=HSD_Randi(i+1);u8 v=cube_icon_order[i];cube_icon_order[i]=cube_icon_order[n];cube_icon_order[n]=v;}
}
static bool cube_card_read(int file,void*out,u32 size,u32 offset)
{
    CARDFileInfo info;if(CARDFastOpen(0,file,&info)!=0)return false;
    u32 skip=offset&511,n=(size+skip+511)&~511U;void*buf=HSD_MemAlloc(n);
    bool ok=buf&&CARDRead(&info,buf,n,offset-skip)==0;if(ok)memcpy(out,(u8*)buf+skip,size);
    if(buf)HSD_Free(buf);CARDClose(&info);return ok;
}
static void cube_load_icons(void)
{
    memset(cube_icons,0,sizeof(cube_icons));memset(cube_icon_order,0,sizeof(cube_icon_order));cube_icon_count=cube_icon_cursor=0;
    if(pc_net_deterministic())return;
    void*work=HSD_MemAlloc(CARD_WORKAREA_SIZE);if(!work)return;
    if(CARDMount(0,work,NULL)>=0){CARDStat stat;int count=0;
        for(int i=0;i<128;i++)if(CARDGetStatus(0,i,&stat)>=0)cube_icon_order[count++]=i;
        cube_icon_count=count;cube_shuffle();cube_icon_count=0;if(count>21)count=21;
        for(int i=0;i<count;i++){int file=cube_icon_order[i];if(CARDGetStatus(0,file,&stat)<0)continue;
            CubeIcon*v=&cube_icons[cube_icon_count];cube_icon_order[cube_icon_count]=cube_icon_count;cube_icon_count++;
            v->pingpong=(stat.bannerFormat>>2)&1;v->speed=stat.iconSpeed;
            for(int frame=0;frame<8;frame++){int fmt=(stat.iconFormat>>(frame*2))&3;if(!fmt)break;
                HSD_ImageDesc*image=HSD_ImageDescAlloc();HSD_ASSERT(138,image);memset(image,0,sizeof(*image));
                u32 size=fmt==1?1024:fmt==2?2048:0;image->format=fmt==1?GX_TF_C8:GX_TF_RGB5A3;image->width=image->height=32;
                void*data=HSD_MemAlloc(size);HSD_ASSERT(141,data);memset(data,0,size);cube_card_read(file,data,size,stat.offsetIcon[frame]);
                DP_SET(image->image_ptr,data);v->image[v->frames++]=image;
            }
            if(stat.offsetIconTlut!=UINT32_MAX){v->tlut=HSD_TlutAlloc();v->tlut->n_entries=256;v->tlut->fmt=GX_TL_RGB5A3;v->tlut->lut=HSD_MemAlloc(512);memset(v->tlut->lut,0,512);cube_card_read(file,v->tlut->lut,512,stat.offsetIconTlut);}
            if(stat.commentAddr!=UINT32_MAX)cube_card_read(file,v->title,64,stat.commentAddr);
        }cube_shuffle();CARDUnmount(0);
    }HSD_Free(work);
}
static void cube_icon_scale(Ground_GObj*g,Vec3 scale){CubeIconVars*v=cu(g);v->scale=scale;cj(g,0)->scale=scale;HSD_JObjSetMtxDirtySub(cj(g,0));}
static void cube_icon_state(Ground_GObj*g,int state)
{
    CubeIconVars*v=cu(g);cube_anim(g,state);v->state=state;HSD_JObj*j=cj(g,0);j->translate=v->pos;j->scale=v->scale;HSD_JObjSetMtxDirtySub(j);
}
static void cube_icon_init(Ground_GObj*g){CubeIconVars*v=cu(g);v->frame=0;v->delay=0;v->direction=1;cube_icon_scale(g,(Vec3){1,1,1});}
static Ground_GObj* cube_icon_create(void)
{
    Ground_GObj*g=cube_create(3);if(!g)return NULL;CubeIconVars*v=cu(g);
    if(cube_icon_cursor<cube_icon_count){u8 n=cube_icon_order[cube_icon_cursor++];v->icon=&cube_icons[cube_icon_order[n]];}
    else{v->icon=NULL;HSD_DObjSetFlags(cube_dobj(cj(g,1),2),1);}cube_icon_state(g,0);return g;
}
static void cube_icon_proc(Ground_GObj*g)
{
    CubeIconVars*v=cu(g);if(v->state==0)lb_8000B09C(cj(g,1));
    if(v->state==2&&!lb_8000B09C(cj(g,1))){Ground_801C4A08(g);return;}
    if(!v->icon||!v->icon->frames)return;if(v->delay){--v->delay;return;}
    HSD_TObj*t=cube_dobj(cj(g,1),2)->mobj->tobj;t->imagedesc=v->icon->image[(u8)v->frame];t->tlut=v->icon->tlut;
    static const u8 delays[]={255,4,8,16};v->delay=delays[(v->icon->speed>>(v->frame*2))&3];
    v->frame+=v->direction;
    if(v->direction<0&&v->frame<0&&v->icon->pingpong){v->frame=1;v->direction=1;}
    if(v->direction>0&&v->frame>=v->icon->frames&&v->icon->pingpong){v->frame=v->icon->frames-2;v->direction=-1;}
    if(v->frame>=v->icon->frames)v->frame=0;if(v->frame<0)v->frame=v->icon->frames-1;
}
static void cube_icon_destroy(Ground_GObj*g){HSD_TObj*t=cube_dobj(cj(g,1),2)->mobj->tobj;t->imagedesc=NULL;t->tlut=NULL;}
static void cube_text_init(Ground_GObj*g){cube_anim(g,0);CubeText*v=cu(g);v->duration=v->exit=-1;}
static bool cube_text_callback(Ground_GObj*g){CubeText*v=cu(g);if(v->callback)v->callback();return false;}
static void cube_text_exit(Ground_GObj*g)
{
    ((CubeText*)cu(g))->exit=60;
    for(HSD_JObj*j=cj(g,1)->child;j;j=j->next){HSD_JObjAddAnimAll(j,cube_exit,cube_exit_mat,NULL);HSD_JObjReqAnimAll(j,0);HSD_JObjAnimAll(j);cube_rate(j,(double)HSD_Randf()*0.5+0.5);}
}
static void cube_text_proc(Ground_GObj*g)
{
    CubeText*v=cu(g);if(v->exit!=-1){if(v->exit<1){Ground_801C4A08(g);return;}v->exit--;}
    if(v->duration>=0&&--v->duration==0)cube_text_exit(g);
}
static Ground_GObj* cube_text(float width,const char*text,int anim,const Vec3*pos,const Vec3*scale,int duration,void(*callback)(void))
{
    Ground_GObj*g=cube_create(4);if(!g)return NULL;CubeText*v=cu(g);v->duration=duration;v->callback=callback;cube_anim(g,anim);
    HSD_JObj*root=cj(g,1);u32 advance=0;
    for(size_t n=0;text&&text[n];n++){u8 c=text[n];if(c>='A'&&c<='Z')c+='a'-'A';CubeGlyph*glyph=NULL;
        for(int i=0;cube_font&&cube_font[i].v;i++){CubeGlyph*p=DP(CubeGlyph,cube_font[i].v);if(p->code==c){glyph=p;break;}}
        if(!glyph)continue;u8*pixels=DP(u8,glyph->pixels);
        for(int row=0;row<7;row++)for(int col=0;col<6;col++)if(pixels[row*8+col]){HSD_JObj*j=HSD_JObjLoadJoint(cube_joint);j->translate.x=(float)(advance*10+col*10);j->translate.y=(float)(-row*10);HSD_JObjAddAnimAll(j,cube_enter,cube_enter_mat,NULL);HSD_JObjReqAnimAll(j,0);HSD_JObjAnimAll(j);cube_rate(j,(double)HSD_Randf()*0.5+6.0);HSD_JObjAddChild(root,j);}
        advance+=glyph->width+glyph->spacing;
    }
    for(HSD_JObj*j=root->child;j;j=j->next){j->translate.x-=(float)((int)advance-1)*5.0f;HSD_JObjSetMtxDirtySub(j);}
    cj(g,0)->translate=*pos;HSD_JObjSetMtxDirtySub(cj(g,0));root->scale=*scale;
    /* Preserve original width branch (all supplied call sites use -1). */
    if(width!=-1.0f&&advance){float limited=(scale->x*width)/((float)advance*10.0f*scale->x);if(limited<0)root->scale.x=limited;}
    HSD_JObjSetMtxDirtySub(root);return g;
}
static void cube_carousel_init(Ground_GObj*g){CubeCarousel*v=cu(g);cube_anim(g,0);v->lifetime=ci(0x44);v->exit=-1;v->wait=ci(0x48);v->count=0;cube_icon_cursor=0;cube_shuffle();cube_rate(cj(g,0),cf(0x4c));}
static void cube_carousel_proc(Ground_GObj*g)
{
    static const int joints[]={3,5,7,9,11,13,15,18,20,22,24,26,28,30,33,35,37,39,41,43,45};CubeCarousel*v=cu(g);
    if(v->count<21){if(v->wait<1){Ground_GObj*icon=cube_icon_create();HSD_JObj*j=cj(g,joints[v->count]);j->parent->rotate.x=(float)(0.15-(double)(v->count/7)*0.15);j->translate.z=-1000;j->scale=(Vec3){3,3,3};lb_8000C2F8(cj(icon,0),j);cube_icon_scale(icon,j->scale);v->icon[v->count++]=icon;v->wait=ci(0x48);}else v->wait--;}
    if(v->lifetime>=0&&--v->lifetime==0){for(int i=0;i<v->count;i++)if(v->icon[i])cube_icon_state(v->icon[i],2);v->exit=100;}
    if(v->exit!=-1){if(v->exit<1){Ground_801C4A08(g);return;}v->exit--;}
}
static void cube_clock_clone(CubeClock*v,int n,HSD_JObj*anchor,float scale)
{
    HSD_JObj*j=v->root->child;while(n--&&j)j=j->next;if(!j)return;lb_8000B1CC(anchor,NULL,&j->translate);j->scale=(Vec3){anchor->scale.x*scale,anchor->scale.y*scale,anchor->scale.z*scale};HSD_JObjSetMtxDirtySub(j);
}
static void cube_clock_update(Ground_GObj*g)
{
    CubeClock*v=cu(g);for(int i=0;i<5;i++)cube_clock_clone(v,i,v->joint[i],cf(0x54));
    datetime date;grExternalStageNativeDate(&date);const int values[]={date.second,date.minute,date.hour%12};
    for(int i=0;i<3;i++){double angle=-(((double)values[i]/(i==2?12.0:60.0))*0x1.921fb54442d18p+1)*2.0;v->joint[5+i]->rotate.z=(float)angle;HSD_JObjSetMtxDirtySub(v->joint[5+i]);}
    for(int i=0;i<5;i++)cube_clock_clone(v,5+i,v->joint[8+i],cf(0x58));
    for(int i=0;i<3;i++)cube_clock_clone(v,10+i,v->joint[13+i],cf(0x58));
}
static void cube_clock_init(Ground_GObj*g)
{
    static const int joints[]={1,2,3,4,5,6,8,13,7,9,10,11,12,14,15,16};CubeClock*v=cu(g);cube_anim(g,0);v->root=HSD_JObjAlloc();HSD_JObjAddChild(cj(g,0),v->root);
    for(int i=0;i<13;i++)HSD_JObjAddChild(v->root,HSD_JObjLoadJoint(cube_smc_joint));for(int i=0;i<16;i++)v->joint[i]=cj(g,joints[i]);cube_clock_update(g);v->lifetime=ci(0x50);
}
static void cube_clock_proc(Ground_GObj*g){CubeClock*v=cu(g);cube_clock_update(g);if(v->lifetime<1){if(!v->exiting){v->exiting=1;cube_anim(g,1);}}else v->lifetime--;if(v->exiting&&!lb_8000B09C(cj(g,0)))Ground_801C4A08(g);}
static void cube_joint_anim(Ground_GObj*g,HSD_JObj*j,int index)
{
    int map=GET_GROUND(g)->map_id;UnkArchiveStruct*a=grDatFiles_801C6330(map);struct UnkStageDat_x8_t*d=MAP_GOBJ_DESC(a->unk4,map);
    HSD_JObjRemoveAnimByFlags(j,0x1ff);HSD_JObjAddAnim(j,DP(HSD_AnimJoint,DP(DiscU32,d->unk4)[index].v),NULL,NULL);HSD_JObjReqAnim(j,0);HSD_JObjAnim(j);
}
static void cube_character_state(Ground_GObj*g,int state)
{
    static const struct {s8 anim;u8 visible;u16 duration;} states[]={{-1,128,240},{4,64,240},{8,128,30},{3,8,240},{7,128,30},{6,32,240},{10,128,30},{5,16,240},{9,128,30}};
    CubeCharacter*v=cu(g);if(states[state].anim>=0)cube_joint_anim(g,v->joint[2],states[state].anim);
    /* The original hides these five parts after replacing the face animation. */
    for(int i=3;i<8;i++){if(i==4)HSD_JObjSetFlagsAll(v->joint[i],JOBJ_HIDDEN);else HSD_JObjSetFlags(v->joint[i],JOBJ_HIDDEN);}
    v->timer=states[state].duration;v->state=state;
}
static void cube_character_init(Ground_GObj*g)
{
    static const int joints[]={1,2,3,9,12,8,11,10};CubeCharacter*v=cu(g);v->pos=(Vec3){0,0,-500};for(int i=0;i<8;i++)v->joint[i]=cj(g,joints[i]);cj(g,0)->translate=v->pos;HSD_JObjSetupMatrixSub(cj(g,0));cube_character_state(g,0);cube_sound(1,127,64);cube_joint_anim(g,v->joint[0],0);cube_joint_anim(g,v->joint[1],1);
}
static void cube_character_proc(Ground_GObj*g)
{
    CubeCharacter*v=cu(g);if(v->timer==0){if(v->state==-1){Ground_801C4A08(g);return;}if(v->state==0){static const int state[]={3,1,5,7};cube_character_state(g,state[HSD_Randi(4)]);cube_sound(3,127,64);}else if(v->state&1){if(HSD_Randf()<cf(0xa8)){cube_joint_anim(g,v->joint[0],2);v->state=-1;v->timer=60;cube_sound(0,127,64);}else{cube_character_state(g,v->state+1);cube_sound(2,127,64);}}else cube_character_state(g,0);}if(v->timer>0)v->timer--;
}
static void cube_score(HSD_JObj*j,int score){int n=0;for(HSD_DObj*d=j->u.dobj;d;d=d->next,n++){if(n==score)HSD_DObjClearFlags(d,1);else HSD_DObjSetFlags(d,1);}}
static void cube_score_hide(HSD_JObj*j){for(HSD_DObj*d=j->u.dobj;d;d=d->next)HSD_DObjSetFlags(d,1);}
static void cube_pong_ai(CubePaddle*p,const CubePong*v)
{
    p->buttons=0;if(v->x-p->x<=0){if(v->vx<=0)return;}else if(v->vx>0)return;
    int timer=p->ai_timer-1;if(p->ai_timer==0){p->ai_offset=HSD_Randf()*50.0f-25.0f;p->ai_height=HSD_Randf()*50.0f;timer=HSD_Randi(120)+10;}p->ai_timer=timer;
    float target=v->y+p->ai_offset,current=p->y-p->ai_height;if(fabsf(current-target)>=10){if(target>current)p->buttons|=0x10000;else if(target<current)p->buttons|=0x20000;}
}
static void cube_paddle(CubePaddle*p,CubePong*v)
{
    if(p->fighter)p->buttons=GET_FIGHTER(p->fighter)->input.held_buttons[0];else cube_pong_ai(p,v);
    bool fast=(p->buttons&0x200)!=0;float acceleration=cf(fast?0x80:0x7c),friction=cf(fast?0x88:0x84),maximum=cf(fast?0x90:0x8c);
    if(p->buttons&0x20000)p->velocity-=acceleration;else if(p->buttons&0x10000)p->velocity+=acceleration;
    else if(p->velocity>0){p->velocity-=friction;if(p->velocity<0)p->velocity=0;}
    else if(p->velocity<0){p->velocity+=friction;if(p->velocity>0)p->velocity=0;}
    if(p->velocity>maximum)p->velocity=maximum;if(p->velocity< -maximum)p->velocity=-maximum;
    p->y+=p->velocity;if(p->y>v->max_y)p->y=v->max_y;if(p->y-p->height<v->min_y)p->y=p->height+v->min_y;
}
static void cube_bounce(CubePong*v,CubePaddle*p)
{
    float half=p->height*0.5f;v->vx=-v->vx;v->vy=((v->y-(p->y-half))/half)*cf(0x64)*cf(0x68);
    double y=(double)(((float)((double)HSD_Randf()*2.0)-1.0f)*cf(0x78)+v->vy),x=v->vx;
    double length=sqrtf((float)(x*x)+(float)(y*y));v->vx=(float)(x/length)*v->speed;v->vy=(float)(y/length)*v->speed;
    v->speed+=cf(0x70);if(v->speed>cf(0x74))v->speed=cf(0x74);cube_sound(10,cube_sound_volume,64);
}
static void cube_point(CubePaddle*p){if(p->score<9)p->score++;cube_score(p->score_joint,p->score);cube_sound(12,cube_sound_volume,64);}
static void cube_serve(CubePong*v)
{
    float angle=(float)((double)(HSD_Randi(90)-45)*0.0174533);int direction=HSD_Randi(2)==1?1:-1;
    v->speed=cf(0x6c);v->vx=(float)direction*v->speed*cosf(angle);v->vy=v->speed*sinf(angle);v->x=v->y=0;
}
static void cube_fighter_effect(Fighter_GObj*g,float multiplier)
{
    Fighter*f=GET_FIGHTER(g);float scale=multiplier*(f->x34_scale.y*f->co_attrs.model_scaling);efSync_Spawn(0x43f,NULL,&f->cur_pos,&scale,-1);
}
static CubeFighter cube_fighter_get(Fighter*f){CubeFighter v;memcpy(&v,&f->mv,sizeof(v));return v;}
static void cube_fighter_set(Fighter*f,CubeFighter v){memcpy(&f->mv,&v,sizeof(v));}
static void cube_fighter_update(Fighter_GObj*g)
{
    Fighter*f=GET_FIGHTER(g);CubeFighter v=cube_fighter_get(f);HSD_JObj*j=GET_JOBJ(g);float scale=cf(0xa4)*f->co_attrs.model_scaling;j->scale=(Vec3){scale,scale,scale};
    Vec3 offset={f->facing_dir*-40.0f,-25.0f-(f->coll_data.desired_ecb.top.y-f->coll_data.desired_ecb.bottom.y)*0.5f*3.0f*f->co_attrs.model_scaling,0};
    lb_8000B1CC(v.paddle->joint,&offset,&f->cur_pos);j->translate=f->cur_pos;if(!v.appeared){v.appeared=1;cube_fighter_set(f,v);cube_fighter_effect(g,cf(0xa4));}HSD_JObjSetMtxDirtySub(j);
}
static void cube_capture(Fighter_GObj*g,CubePaddle*p,float facing)
{
    Fighter*f=GET_FIGHTER(g);cube_fighter_effect(g,1);f->facing_dir=facing;ftCommon_8007E2FC(g);ftCo_Fall_Enter(g);ftColl_8007B0C0(g,2);
    f->anim_cb=f->input_cb=f->phys_cb=f->coll_cb=NULL;cube_fighter_set(f,(CubeFighter){p,0});p->fighter=g;f->accessory4_cb=cube_fighter_update;cube_sound_volume=127;
}
static void cube_release(CubePaddle*p)
{
    if(!p->fighter)return;Fighter_GObj*g=p->fighter;if(!p->winner){ftCo_800D40B8(g);return;}
    Fighter*f=GET_FIGHTER(g);cube_fighter_effect(g,cf(0xa4));Fighter_UpdateModelScale(g);f->cur_pos=(Vec3){0,100,0};ftCo_Fall_Enter(g);ftColl_8007B7A4(g,30);cube_fighter_effect(g,1);
}
static const char* cube_winner_name(CubePaddle*p,int side)
{
    static const char*const names[CKind_Playable_Count]={
        [CKind_Captain]="Captain Falcon",[CKind_Donkey]="Donkey Kong",[CKind_Fox]="Fox",[CKind_GameWatch]="Mr. Game & Watch",
        [CKind_Kirby]="Kirby",[CKind_Koopa]="Bowser",[CKind_Link]="Link",[CKind_Luigi]="Luigi",[CKind_Mario]="Mario",
        [CKind_Mars]="Marth",[CKind_Mewtwo]="Mewtwo",[CKind_Ness]="Ness",[CKind_Peach]="Peach",[CKind_Pikachu]="Pikachu",
        [CKind_PopoNana]="Ice Climbers",[CKind_Purin]="Jigglypuff",[CKind_Samus]="Samus",[CKind_Yoshi]="Yoshi",
        [CKind_Zelda]="Zelda",[CKind_Seak]="Sheik",[CKind_Falco]="Falco",[CKind_CLink]="Young Link",[CKind_DrMario]="Dr. Mario",
        [CKind_Emblem]="Roy",[CKind_Pichu]="Pichu",[CKind_Ganon]="Ganondorf"};
    if(!p->fighter)return side?"Right":"Left";
    int kind=Player_GetPlayerCharacter(GET_FIGHTER(p->fighter)->player_idx);
    return(unsigned)kind<ARRAY_SIZE(names)?names[kind]:"Player";
}
static void cube_pong_update(Ground_GObj*g)
{
    CubePong*v=cu(g);v->x+=v->vx;v->y+=v->vy;for(int i=0;i<2;i++)cube_paddle(&v->paddle[i],v);
    if(v->max_y<v->radius+v->y){v->y=v->max_y-v->radius;v->vy=-v->vy;cube_sound(11,cube_sound_volume,64);}
    if(v->y-v->radius<v->min_y){v->y=v->radius+v->min_y;v->vy=-v->vy;cube_sound(11,cube_sound_volume,64);}
    CubePaddle*l=&v->paddle[0],*r=&v->paddle[1];float left=v->x-v->radius,right=v->x+v->radius;
    if(left<l->x&&l->x<=left-v->vx&&v->y-v->radius<l->y&&l->y-l->height<=v->radius+v->y){v->x=v->radius+l->x;cube_bounce(v,l);}
    if(r->x<right&&right-v->vx<=r->x&&v->y-v->radius<r->y&&r->y-r->height<=v->radius+v->y){v->x=r->x-v->radius;cube_bounce(v,r);}
    if(v->x<v->min_x){cube_point(r);cube_score(l->score_joint,l->score);v->x=v->y=v->speed=v->vx=v->vy=0;v->timer=120;}
    if(v->max_x<v->x){cube_score(r->score_joint,r->score);cube_point(l);v->x=v->y=v->speed=v->vx=v->vy=0;v->timer=120;}
    v->ball->translate.x=v->x;v->ball->translate.y=v->y;for(int i=0;i<2;i++){v->paddle[i].joint->translate.x=v->paddle[i].x;v->paddle[i].joint->translate.y=v->paddle[i].y;}HSD_JObjSetMtxDirtySub(GET_JOBJ(g));
    if(ci(0x60)<=l->score||ci(0x60)<=r->score){v->state=1;v->timer=180;HSD_JObjSetFlags(v->ball,JOBJ_HIDDEN);l->winner=ci(0x60)<=l->score;r->winner=ci(0x60)<=r->score;
        Vec3 origin=cv(0x94),pos;lb_8000B1CC(cj(g,1),&origin,&pos);Vec3 namepos=pos;namepos.y-=50;Vec3 scale={0.5f,0.5f,0.5f};int side=l->winner?0:1;cube_text(-1,"Winner!",1,&pos,&scale,180,NULL);cube_text(-1,cube_winner_name(&v->paddle[side],side),1,&namepos,&scale,180,NULL);}
}
static void cube_pong_init(Ground_GObj*g)
{
    CubePong*v=cu(g);v->max_y=cj(g,7)->translate.y;v->min_y=cj(g,8)->translate.y;v->min_x=cj(g,9)->translate.x;v->max_x=cj(g,10)->translate.x;
    v->x=v->y=v->speed=v->vx=v->vy=0;v->radius=5;v->ball=cj(g,2);
    for(int i=0;i<2;i++){CubePaddle*p=&v->paddle[i];p->joint=cj(g,i?5:3);p->height=50;p->x=p->joint->translate.x;p->y=p->joint->translate.y;p->buttons=0;p->score=0;p->score_joint=HSD_JObjLoadJoint(cube_score_joint);HSD_JObjAddChild(cj(g,11+i),p->score_joint);cube_score(p->score_joint,0);}
    v->state=2;v->timer=ci(0x5c);Vec3 pos,scale={0.5f,0.5f,0.5f};lb_8000B1CC(cj(g,1),NULL,&pos);cube_text(-1,"Ready?",0,&pos,&scale,180,NULL);cube_sound_volume=64;
}
static void cube_pong_proc(Ground_GObj*g)
{
    CubePong*v=cu(g);
    if(v->state==1){if(v->timer){v->timer--;return;}cube_release(&v->paddle[1]);cube_release(&v->paddle[0]);fn_801650E8();Ground_801C4A08(g);return;}
    if(v->state==2){if(v->timer==0){v->state=0;v->timer=60;}else{
        for(int i=0;i<6;i++)if(Player_GetPlayerSlotType(i)!=3){Fighter_GObj*f=Player_GetEntity(i);if(f){Fighter*p=GET_FIGHTER(f);if(p->motion_id==14&&!(p->input.held_buttons[0]&4)&&p->x682<=ci(0xa0)){if(!v->paddle[0].fighter)cube_capture(f,&v->paddle[0],1);else if(!v->paddle[1].fighter)cube_capture(f,&v->paddle[1],-1);}}}v->timer--;}}
    else if(v->state==0){if(v->timer==0){cube_serve(v);cube_score_hide(v->paddle[0].score_joint);cube_score_hide(v->paddle[1].score_joint);}v->timer--;cube_pong_update(g);}
    if(v->state!=1&&(v->paddle[0].fighter||v->paddle[1].fighter))gm_80165290(0);
}
static void cube_single_init(Ground_GObj*g)
{
    CubeSingle*v=cu(g);cube_anim(g,0);cube_icon_cursor=0;cube_shuffle();v->state=0;v->timer=60;v->icon=cube_icon_create();HSD_JObj*j=cj(g,1);lb_8000C2F8(cj(v->icon,0),j);cube_icon_scale(v->icon,j->scale);
}
static void cube_single_proc(Ground_GObj*g)
{
    CubeSingle*v=cu(g);if(v->timer<0)return;if(--v->timer!=0)return;
    if(v->state==0){cube_icon_state(v->icon,1);v->timer=ci(0x40);v->state=1;CubeIconVars*icon=cu(v->icon);Vec3 pos={0,0,0},scale={1,1,1};char title[65]={0};if(icon->icon)memcpy(title,icon->icon->title,64);cube_text(-1,title,0,&pos,&scale,ci(0x40),NULL);}
    else if(v->state==1){cube_icon_state(v->icon,2);v->timer=120;v->state=2;}else if(v->state==2)Ground_801C4A08(g);
}
static void cube_spawn_init(Ground_GObj*g){CubeSpawn*v=cu(g);v->state=0;v->timer=ci(0xac)+HSD_Randi(ci(0xb0)-ci(0xac));cube_anim(g,0);}
static void cube_spawn_proc(Ground_GObj*g)
{
    CubeSpawn*v=cu(g);bool done=grAnime_801C83D0(g,2,7);
    if(v->state==0&&done){v->state=1;cube_anim(g,1);}else if(v->state==2&&done)Ground_801C4A08(g);
    else if(v->state==1){if(done){v->state=2;cube_anim(g,2);}else if(v->timer<1){v->timer=ci(0xac)+HSD_Randi(ci(0xb0)-ci(0xac));cube_create(11);}else v->timer--;}
}
static void cube_particle_init(Ground_GObj*g){cube_anim(g,HSD_Randi(4));cube_rate(GET_JOBJ(g),(double)((float)((double)(cf(0xb8)-cf(0xb4))*(double)HSD_Randf())+cf(0xb4)));}
static void cube_particle_proc(Ground_GObj*g){if(grAnime_801C83D0(g,2,7))Ground_801C4A08(g);}
static bool cube_only_cpus(void)
{
    bool no_humans=true;for(int i=0;i<6;i++)if(Player_GetPlayerSlotType(i)==0){Fighter_GObj*g=Player_GetEntity(i);no_humans=false;if(g&&!(GET_FIGHTER(g)->input.held_buttons[0]&4))return false;}return no_humans;
}
static int cube_event(int previous)
{
    static const u16 events[][2]={{5,45},{10,20},{7,15},{6,15},{8,5}};if(cube_only_cpus())return 8;
    int total=0;for(int i=0;i<5;i++)if(events[i][0]!=previous)total+=events[i][1];int random=HSD_Randi(total),sum=0;
    for(int i=0;i<5;i++)if(events[i][0]!=previous){sum+=events[i][1];if(random<sum)return events[i][0];}return 8;
}
static void cube_event_destroy(Ground_GObj*g){(void)g;Ground_GObj*m=Ground_GetMapGObj(1);if(m){CubeManager*v=cu(m);v->active=NULL;v->wait=240;}}
static void cube_manager_init(Ground_GObj*g){CubeManager*v=cu(g);v->wait=240;v->previous=-1;cube_anim(g,0);}
static void cube_manager_proc(Ground_GObj*g)
{
    CubeManager*v=cu(g);if(!v->active){if(v->wait<1){int event=8;for(int i=0;i<6;i++)if(Player_GetPlayerSlotType(i)!=3){Fighter_GObj*f=Player_GetEntity(i);if(f&&(GET_FIGHTER(f)->motion_id!=14||!(GET_FIGHTER(f)->input.held_buttons[0]&4))){event=cube_event(v->previous);break;}}
        v->active=cube_create(event);v->previous=event;if(v->active)GET_GROUND(v->active)->x1C_callback=cube_event_destroy;
    }else v->wait--;}lb_800115F4();
}
static void cube_base_init(Ground_GObj*g)
{
    GET_GROUND(g)->x10_flags.b5=true;u32 held=grExternalStageNativeHeldButtons();int anim=0;
    if(held&8)anim=0;else if(held&2)anim=1;else if(held&4)anim=2;else if(held&1)anim=3;
    else {int count=ci(0xbc),total=0;DiscU16*table=DP(DiscU16,((DiscU32*)(cube_params+0xc0))->v);for(int i=0;i<count;i++)total+=table[2*i+1].v;int r=HSD_Randi(total),sum=0;for(int i=0;i<count;i++){sum+=table[2*i+1].v;if(r<sum){anim=table[2*i].v;break;}}}cube_anim(g,anim);
}
static void cube_hide_hud(HSD_GObj*g){for(int i=0;i<8;i++)if(ifStatus_803F9628[i].x0)HSD_JObjSetFlagsAll(GET_JOBJ(ifStatus_803F9628[i].x0),JOBJ_HIDDEN);HSD_GObjFree(g);}
static void cube_load(void){HSD_GObj*g=GObj_Create(14,14,0);HSD_GObj_SetupProc(g,cube_hide_hud,0);gmVs_GetSceneController()->start.x1_3=true;}
static void cube_start(void){lbAudioAx_800237A8(0x7c857,127,64);Vec3 pos=cv(0x10),scale=cv(0x1c);cube_text(-1,"Go!",0,&pos,&scale,30,cube_noop);}
static void cube_init(void)
{
    HSD_Archive*a=grDatFiles_801C6330(0)->unk0;cube_params=Ground_GetYakumonoParam();HSD_ASSERT(401,cube_params);
    cube_font=HSD_ArchiveGetPublicAddress(a,"bitfont");HSD_ASSERT(402,cube_font);
    cube_joint=HSD_ArchiveGetPublicAddress(a,"cube_joint");cube_enter=HSD_ArchiveGetPublicAddress(a,"cube_enter_animjoint");cube_enter_mat=HSD_ArchiveGetPublicAddress(a,"cube_enter_matanim_joint");cube_exit=HSD_ArchiveGetPublicAddress(a,"cube_exit_animjoint");cube_exit_mat=HSD_ArchiveGetPublicAddress(a,"cube_exit_matanim_joint");cube_score_joint=HSD_ArchiveGetPublicAddress(a,"colortv_score_joint");cube_smc_joint=HSD_ArchiveGetPublicAddress(a,"smc_joint");
    for(int i=0;i<3;i++)cube_create(i);cube_load_icons();Vec3 pos=cv(0x10),scale=cv(0x1c);cube_text(-1,"Ready",0,&pos,&scale,30,NULL);Ground_801C39C0();Ground_801C3BB4();
}
StageData* grAkGamecubeConfigure(const StageData*host)
{
    cube_data=*host;cube_params=NULL;cube_font=NULL;cube_icon_count=cube_icon_cursor=0;cube_sound_volume=64;
    static HSD_GObjEvent init[]={cube_simple,cube_manager_init,cube_base_init,cube_icon_init,cube_text_init,cube_carousel_init,cube_clock_init,cube_character_init,cube_pong_init,cube_single_init,cube_spawn_init,cube_particle_init};
    static HSD_GObjEvent proc[]={cube_map_noop,cube_manager_proc,cube_map_noop,cube_icon_proc,cube_text_proc,cube_carousel_proc,cube_clock_proc,cube_character_proc,cube_pong_proc,cube_single_proc,cube_spawn_proc,cube_particle_proc};
    for(int i=0;i<12;i++)cube_callbacks[i]=(StageCallbacks){init[i],cube_false,proc[i],cube_map_noop,0};cube_callbacks[1].x10.flags=0x80000000;cube_callbacks[3].callback3=cube_icon_destroy;cube_callbacks[4].callback1=cube_text_callback;
    cube_data.callbacks=cube_callbacks;cube_data.on_init=cube_init;cube_data.on_demo_init=cube_demo;cube_data.on_load=cube_load;cube_data.on_start=cube_start;cube_data.callback4=cube_pred;cube_data.on_touch_line=cube_touch;cube_data.on_check_shadow_render=cube_shadow;return &cube_data;
}

u32 grAkGamecubeStateHash(u32 hash)
{
    hash=grAkHashWord(hash,cube_icon_count);hash=grAkHashWord(hash,cube_icon_cursor);
    for(int i=0;i<cube_icon_count;i++)hash=grAkHashWord(hash,cube_icon_order[i]);
    for(Ground_GObj*g=HSD_GObjPLinkHead[5];g;g=g->next){
        if(g->classifier!=HSD_GOBJ_CLASS_STAGE||!g->user_data)continue;Ground*ground=GET_GROUND(g);hash=grAkHashWord(hash,ground->map_id);
        switch(ground->map_id){
        case 1:{CubeManager*v=cu(g);hash=grAkHashWord(hash,v->wait);hash=grAkHashWord(hash,v->previous);hash=grAkHashMap(hash,v->active);break;}
        case 3:{CubeIconVars*v=cu(g);hash=grAkHashWord(hash,v->state);hash=grAkHashWord(hash,v->frame);hash=grAkHashWord(hash,v->delay);hash=grAkHashWord(hash,v->direction);hash=grAkHashWord(hash,v->icon?(u32)(v->icon-cube_icons):UINT32_MAX);hash=grAkHashVec(hash,&v->pos);hash=grAkHashVec(hash,&v->scale);break;}
        case 4:{CubeText*v=cu(g);hash=grAkHashWord(hash,v->duration);hash=grAkHashWord(hash,v->exit);break;}
        case 5:{CubeCarousel*v=cu(g);hash=grAkHashWord(hash,v->count);hash=grAkHashWord(hash,v->wait);hash=grAkHashWord(hash,v->lifetime);hash=grAkHashWord(hash,v->exit);break;}
        case 6:{CubeClock*v=cu(g);hash=grAkHashWord(hash,v->lifetime);hash=grAkHashWord(hash,v->exiting);break;}
        case 7:{CubeCharacter*v=cu(g);hash=grAkHashWord(hash,v->timer);hash=grAkHashWord(hash,v->state);hash=grAkHashVec(hash,&v->pos);break;}
        case 8:{CubePong*v=cu(g);const float ball[]={v->x,v->y,v->radius,v->speed,v->vx,v->vy,v->min_x,v->max_x,v->max_y,v->min_y};for(unsigned n=0;n<ARRAY_SIZE(ball);n++)hash=grAkHashFloat(hash,ball[n]);hash=grAkHashWord(hash,v->state);hash=grAkHashWord(hash,v->timer);
            for(int i=0;i<2;i++){CubePaddle*p=&v->paddle[i];hash=grAkHashWord(hash,p->fighter?GET_FIGHTER(p->fighter)->player_idx:UINT32_MAX);hash=grAkHashWord(hash,p->buttons);hash=grAkHashWord(hash,p->score);hash=grAkHashWord(hash,p->winner);hash=grAkHashWord(hash,p->ai_timer);hash=grAkHashFloat(hash,p->x);hash=grAkHashFloat(hash,p->y);hash=grAkHashFloat(hash,p->height);hash=grAkHashFloat(hash,p->velocity);hash=grAkHashFloat(hash,p->ai_offset);hash=grAkHashFloat(hash,p->ai_height);}break;}
        case 9:{CubeSingle*v=cu(g);hash=grAkHashWord(hash,v->state);hash=grAkHashWord(hash,v->timer);hash=grAkHashMap(hash,v->icon);break;}
        case 10:{CubeSpawn*v=cu(g);hash=grAkHashWord(hash,v->state);hash=grAkHashWord(hash,v->timer);break;}
        }
    }return hash;
}
