#include "graknative.h"
#include "grakstate.h"
#include "grexternal.h"
#include "grdatfiles.h"
#include "grlib.h"
#include "grmaterial.h"
#include "inlines.h"
#include <melee/cm/camera.h>
#include <melee/ft/types.h>
#include <melee/gm/gm_1601.h>
#include <melee/gm/types.h>
#include <melee/gm/gmvs.h>
#include <melee/it/itcoll.h>
#include <melee/it/item.h>
#include <melee/it/it_26B1.h>
#include <melee/it/it_266F.h>
#include <melee/it/it_2725.h>
#include <melee/it/types.h>
#include <melee/lb/lbarchive.h>
#include <melee/lb/lb_00B0.h>
#include <melee/lb/lb_00F9.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/lb/lbvector.h>
#include <melee/pl/player.h>
#include <sysdolphin/baselib/aobj.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/fog.h>
#include <sysdolphin/baselib/gobjplink.h>
#include <sysdolphin/baselib/lobj.h>
#include <sysdolphin/baselib/random.h>
#include <sysdolphin/baselib/tobj.h>
#include <sysdolphin/baselib/memory.h>
#include <math.h>
#include <string.h>

/* Native translation of exact Akaneia GrAc.dat grFunction, 21552 bytes.
 * SHA256 59265c07212c4ddf37593c553f5b8b3348fa068cbe0887d29b15d56aee00e305.
 * Source offsets in comments refer to that module. Descriptor views remain
 * big-endian; mutable actor state contains native pointers and scalars. */
typedef struct DISC_STRUCT {
    s32 balloon_base, balloon_min, balloon_max;
    s32 emotion_min, emotion_max, action_min, action_max;
    s32 blink_min, blink_max, blink_step, target_min, target_max;
    float head_limit, live_look_chance, kk_look_chance;
    s32 smoke_wait, smoke_anim_begin, smoke_anim_end;
} VillageParams;
typedef struct DISC_STRUCT {
    DISC_PTR(HSD_Joint) joint;
    DISC_PTR(HSD_MatAnimJoint) matanim;
    u16 flags; s16 weight, pair_chance, pair_id;
    DISC_PTR(char) archive;
} VillageActorDesc;
DISC_ASSERT_SIZE(VillageActorDesc,20);
DISC_ASSERT_SIZE(VillageParams,0x48);
typedef struct VillagePoint {
    u8 fixed; Vec3 pos, previous, anchor; float gravity, damping; HSD_JObj* joint;
} VillagePoint;
typedef struct VillageLink {VillagePoint *a,*b;float distance,threshold;} VillageLink;
typedef struct VillageRope {
    s32 points,links,iterations;float strength;VillagePoint point[5];VillageLink link[4];
} VillageRope;
typedef struct VillageVars {
    const VillageActorDesc* desc; Vec3 pos;float rotation;
    u8 eye,mouth,tracking,target,attacker,stocks;
    s32 scores[8],target_timer,emotion,emotion_timer,action,action_timer,blink,blink_timer;
    Ground_GObj* self;Item_GObj* hitbox;Item_GObj* prize;VillageRope* rope;
    Vec3 popped_pos;s32 popped,timer,minute,second,celebrated;
    Ground_GObj* villagers[6];
} VillageVars;
_Static_assert(sizeof(VillageVars)<=sizeof(((Ground*)0)->u),"Village state fits snapshotted ground union");
static const VillageParams* village_params;
static DiscU32* village_actor_table;
static datetime village_date;
static s32 village_season,village_time,village_event;
static StageData village_data;
static StageCallbacks village_callbacks[13];
static VillageVars* vv(Ground_GObj*g){return (VillageVars*)(void*)&GET_GROUND(g)->u;}
static HSD_JObj* vj(Ground_GObj*g,int n){return Ground_801C3FA4(g,n);}
static Ground_GObj* village_create(int map);
static void v_action(Ground_GObj*,int,int);
static void v_emotion(Ground_GObj*,int,int);
static void v_action_for_emotion(Ground_GObj*);
static void v_choose_target(Ground_GObj*);
static void v_record_scores(Ground_GObj*);
static void v_map_animation(Ground_GObj*,int);
static void v_countdown(Ground_GObj*,const datetime*);
static void v_balloon_pop(Item_GObj*,Ground*,Vec3*,HSD_GObj*,f32);
static void v_balloon_destroy(Ground_GObj*);

static u32 v_item_hash(u32 hash,Item_GObj* g){
    hash=grAkHashWord(hash,g!=NULL);if(!g)return hash;
    Item*item=g->user_data;hash=grAkHashWord(hash,item->kind);
    hash=grAkHashWord(hash,item->msid);hash=grAkHashVec(hash,&item->pos);
    return grAkHashVec(hash,&item->x40_vel);
}
static u32 v_actor_hash(u32 hash,Ground_GObj*g){
    hash=grAkHashMap(hash,g);if(!g)return hash;VillageVars*v=vv(g);
    u32 descriptor=UINT32_MAX;
    if(village_actor_table)for(int n=0;village_actor_table[n].v;n++)
        if(DP(VillageActorDesc,village_actor_table[n].v)==v->desc){descriptor=n;break;}
    hash=grAkHashWord(hash,descriptor);hash=grAkHashVec(hash,&v->pos);hash=grAkHashFloat(hash,v->rotation);
    const s32 state[]={v->eye,v->mouth,v->tracking,v->target,v->attacker,v->stocks,v->target_timer,v->emotion,v->emotion_timer,v->action,v->action_timer,v->blink,v->blink_timer};
    for(unsigned n=0;n<sizeof state/sizeof*state;n++)hash=grAkHashWord(hash,state[n]);
    for(int n=0;n<8;n++)hash=grAkHashWord(hash,v->scores[n]);
    return hash;
}
u32 grAkVillageStateHash(u32 hash){
    const s32 calendar[]={village_date.year,village_date.month,village_date.day,village_date.hour,village_date.minute,village_date.second,village_season,village_time,village_event};
    for(unsigned n=0;n<sizeof calendar/sizeof*calendar;n++)hash=grAkHashWord(hash,calendar[n]);
    static const int maps[]={5,6,7,9,11};
    for(unsigned n=0;n<sizeof maps/sizeof*maps;n++){
        Ground_GObj*g=Ground_GetMapGObj(maps[n]);hash=grAkHashMap(hash,g);if(!g)continue;
        VillageVars*v=vv(g);hash=grAkHashWord(hash,v->timer);
        if(maps[n]==5){hash=grAkHashWord(hash,v->minute);hash=grAkHashWord(hash,v->second);hash=grAkHashWord(hash,v->celebrated);}
        if(maps[n]==7){hash=grAkHashMap(hash,v->self);for(int i=0;i<6;i++)hash=v_actor_hash(hash,v->villagers[i]);}
        if(maps[n]==11){
            hash=grAkHashWord(hash,v->popped);hash=grAkHashVec(hash,&v->popped_pos);
            hash=v_item_hash(hash,v->hitbox);hash=v_item_hash(hash,v->prize);
            VillageRope*r=v->rope;hash=grAkHashWord(hash,r!=NULL);if(!r)continue;
            hash=grAkHashWord(hash,r->points);hash=grAkHashWord(hash,r->links);hash=grAkHashWord(hash,r->iterations);hash=grAkHashFloat(hash,r->strength);
            for(int i=0;i<r->points;i++){VillagePoint*p=&r->point[i];hash=grAkHashWord(hash,p->fixed);hash=grAkHashVec(hash,&p->pos);hash=grAkHashVec(hash,&p->previous);hash=grAkHashVec(hash,&p->anchor);hash=grAkHashFloat(hash,p->gravity);hash=grAkHashFloat(hash,p->damping);}
            for(int i=0;i<r->links;i++){VillageLink*l=&r->link[i];hash=grAkHashWord(hash,l->a-r->point);hash=grAkHashWord(hash,l->b-r->point);hash=grAkHashFloat(hash,l->distance);hash=grAkHashFloat(hash,l->threshold);}
        }
    }
    return hash;
}

static int v_range(int lo,int hi){return (int)((float)((double)(float)(hi-lo)*(double)HSD_Randf())+(float)lo);}
static void v_date(datetime*d){grExternalStageNativeDate(d);}
static const VillageActorDesc* v_desc(int n){return DP(VillageActorDesc,village_actor_table[n].v);}
static struct UnkStageDat_x8_t* v_mapdesc(int map){UnkArchiveStruct*a=grDatFiles_801C6330(map);return a?MAP_GOBJ_DESC(a->unk4,map):NULL;}
static HSD_AnimJoint* v_anim(int map,int n){struct UnkStageDat_x8_t*d=v_mapdesc(map);return d&&d->unk4?DP(HSD_AnimJoint,DP(DiscU32,d->unk4)[n].v):NULL;}
static HSD_MatAnimJoint* v_matanim(int map,int n){struct UnkStageDat_x8_t*d=v_mapdesc(map);return d&&d->unk8?DP(HSD_MatAnimJoint,DP(DiscU32,d->unk8)[n].v):NULL;}
static HSD_DObj* v_dobj(HSD_JObj*j,int n){HSD_DObj*d=j?j->u.dobj:NULL;while(d&&n-->0)d=d->next;return d;}
static void v_texture(Ground_GObj*g,int index,int frame){
    HSD_DObj*d=v_dobj(vj(g,0),index);
    if(d&&d->mobj&&d->mobj->tobj&&d->mobj->tobj->aobj){
        HSD_AObjSetRate(d->mobj->tobj->aobj,0);HSD_MObjReqAnim(d->mobj,(float)frame);HSD_MObjAnim(d->mobj);
    }
}
static void v_eye(Ground_GObj*g,int n){vv(g)->eye=n;v_texture(g,0,n);}
static void v_mouth(Ground_GObj*g,int n){vv(g)->mouth=n;v_texture(g,1,n);}
static void v_actor_animation(Ground_GObj*g,int n){
    VillageVars*v=vv(g);HSD_JObj*child=GET_JOBJ(g)->child;
    if(child){HSD_JObj*head=vj(g,11);float rotation=head?head->rotate.x:0;
        lb_8000B804(child,DP(HSD_Joint,v->desc->joint));if(head)head->rotate.x=rotation;
        HSD_JObjRemoveAnimByFlags(child,1);HSD_JObjAddAnimAll(child,v_anim(12,n),NULL,NULL);
        HSD_JObjReqAnimAllByFlags(child,1,0);HSD_JObjAnimAll(child);
        HSD_JObj*root=vj(g,0);root->translate=v->pos;root->rotate.y=v->rotation;
    }
}
static void v_action(Ground_GObj*g,int action,int timer){
    VillageVars*v=vv(g);u16 flags=v->desc->flags;
    if(flags&8){if(action!=0)return;if(v->action!=0)v_actor_animation(g,(flags&16)?5:0);}
    else if(v->action!=action){
        static const int animations[]={0,1,3,2,4};
        if(action<0||action>4)return;
        int anim=animations[action];if((flags&16)&&action<2)anim+=5;
        v_actor_animation(g,anim);
        if(action==4){v_eye(g,2);v->tracking=0;}
    }
    v->action=action;v->action_timer=timer;
}
static void v_emotion(Ground_GObj*g,int emotion,int timer){
    static const u8 eye[]={0,4,3,5,6},mouth[]={0,2,3,3,3};VillageVars*v=vv(g);
    if(v->desc->flags&12)return;
    v->emotion=emotion;v->emotion_timer=timer;
    if(emotion>=0&&emotion<5){v_eye(g,eye[emotion]);v_mouth(g,mouth[emotion]);}
}
static int v_weighted(const u8*table){
    unsigned total=0,acc;const u8*p;int roll;
    for(p=table;p[1]!=255;p+=2)total+=p[1];
    roll=(int)((double)(float)total*(double)HSD_Randf());acc=table[1];
    if(acc==255)return 0;
    while((int)acc<roll){if(table[3]==255)return 0;table+=2;acc+=table[1];}
    return table[0];
}
static void v_random_action(Ground_GObj*g,const u8*t){
    int action=v_weighted(t);int duration=v_range(village_params->action_min,village_params->action_max);
    v_action(g,action,action==3?200:duration);
}
static const u8 v_happy_special[]={0,50,1,25,2,20,3,5,0,255};
static const u8 v_happy_normal[]={0,50,1,50,0,255};
static const u8 v_sad_special[]={1,75,2,25,0,255};
static void v_action_for_emotion(Ground_GObj*g){
    VillageVars*v=vv(g);
    switch(v->emotion){case 0:case 2:case 4:if(v->action!=0)v_action(g,0,0);break;
    case 1:v_random_action(g,(v->desc->flags&1)?v_happy_special:v_happy_normal);break;
    case 3:if(v->desc->flags&1)v_random_action(g,v_sad_special);else if(v->action!=1)v_action(g,1,0);break;}
}
static void v_emotion_tick(Ground_GObj*g){
    static const u8 normal[]={1,70,0,20,3,5,2,5,0,255};
    static const u8 hurt[]={1,65,0,15,4,10,3,5,2,5,0,255};
    static const u8 default_eye[]={0,4,3,5,6};VillageVars*v=vv(g);
    if(v->desc->flags&4)return;
    if(v->emotion_timer<1){if(v->tracking){
        Fighter_GObj*f=Player_GetEntity(v->target);v->attacker=255;
        int emotion=v_weighted(f&&((Fighter*)f->user_data)->dmg.x1830_percent>=100?hurt:normal);
        v_emotion(g,emotion,v_range(village_params->emotion_min,village_params->emotion_max));v_action_for_emotion(g);
    }}else --v->emotion_timer;
    if(v->blink_timer>0){--v->blink_timer;return;}
    if(v->blink==0){
        if(v->emotion==0||v->emotion==2||v->emotion==3)v->blink=1;
        else v->blink_timer=v_range(village_params->blink_min,village_params->blink_max);
        return;
    }
    switch(v->blink){
    case 1:if(v->emotion==3){v->blink=3;v_eye(g,2);}else v_eye(g,1);break;
    case 2:v_eye(g,2);break;case 3:v_eye(g,1);break;
    case 4:if(v->emotion>=0&&v->emotion<5)v_eye(g,default_eye[v->emotion]);break;
    }
    if(v->blink<4){++v->blink;v->blink_timer=village_params->blink_step;}
    else{v->blink=0;v->blink_timer=v_range(village_params->blink_min,village_params->blink_max);}
}
static void v_action_tick(Ground_GObj*g){VillageVars*v=vv(g);
    if(v->action_timer>0){--v->action_timer;return;}
    if(v->tracking)v_action_for_emotion(g);else if(v->action!=0)v_action(g,0,0);
}
static void v_scores(int slot,s32 out[8]){
    StaticPlayer*p=Player_GetPtrForSlot(slot);
    if(!p){memset(out,0,8*sizeof(*out));return;}
    /* Exact original reads +64,+68,+6c,+70..80, through named native fields. */
    out[0]=(s32)((u32)(u16)p->staminas.byName.stamina<<16|(u16)p->staminas.byName.unk66);
    out[1]=p->falls[0];out[2]=p->falls[1];for(int n=0;n<5;++n)out[3+n]=p->kos_by_player[n];
}
static void v_record_scores(Ground_GObj*g){VillageVars*v=vv(g);if(v->target>=6)return;v->stocks=Player_GetStocks(v->target);v_scores(v->target,v->scores);}
static bool v_target_alive(int slot){if(slot>6||!Player_GetEntity(slot))return false;return !gm_8016B094()||Player_GetStocks(slot)>0;}
static void v_choose_target(Ground_GObj*g){int targets[6],count=0;
    for(int n=0;n<6;n++)if(Player_GetPlayerSlotType(n)!=3)targets[count++]=n;
    vv(g)->target=count?targets[HSD_Randi(count)]:255;v_record_scores(g);
}
static void v_look(Ground_GObj*g,float x){
    HSD_JObj*head=vj(g,11);Vec3 pos;float angle,old,difference;
    if(!head)return;lb_8000B1CC(head,NULL,&pos);
    angle=pos.z==0?0:-atanf((x-pos.x)/pos.z);
    if(angle>village_params->head_limit)angle=village_params->head_limit;
    if(angle< -village_params->head_limit)angle=-village_params->head_limit;
    old=head->rotate.x;difference=old-angle;if(difference<0)difference=-difference;
    if((double)difference>=0x1.999999999999ap-5)angle=(float)((double)(angle-old)*0x1.999999999999ap-4)+old;
    head->rotate.x=angle;HSD_JObjSetMtxDirtySub(head);
}
static void v_react(Ground_GObj*g){
    VillageVars*v=vv(g);Fighter_GObj*fobj=Player_GetEntity(v->target);s32 scores[8];
    if(!fobj){v->target=255;return;}
    Fighter*f=fobj->user_data;Fighter_GObj*look=fobj;
    if(v->emotion==2&&v->attacker<6){Fighter_GObj*a=Player_GetEntity(v->attacker);if(a)look=a;}
    v_look(g,((Fighter*)look->user_data)->cur_pos.x);v_scores(v->target,scores);
    for(int n=2;n<8;n++)if(v->scores[n]!=scores[n]){v_emotion(g,1,200);v_action(g,3,200);break;}
    if(v->scores[0]!=scores[0]||v->scores[1]!=scores[1]){
        double chance=HSD_Randf();int attacker=f->dmg.x18c4_source_ply;
        if(chance<0x1.3333333333333p-2&&attacker!=f->player_idx&&attacker!=-1){v->attacker=attacker;v_emotion(g,2,200);}
        else v_emotion(g,chance>=0x1.3333333333333p-1?4:3,200);
        v_action_for_emotion(g);
    }
}
static bool v_eligible(const int*list,int id){
    if(id<0||!v_desc(id))return false;
    for(int n=0;n<list[0];n++)if(list[n+1]==id)return false;
    const VillageActorDesc*d=v_desc(id);if(d->flags&0x60)return false;
    return d->pair_chance<100||list[0]<5;
}
static int v_add(int*list,int id){int n=list[0];if(n>=6)return -1;list[++list[0]]=id;return n;}
static int v_pick(int*list,bool special){
    int total=0,roll,acc=0;if(list[0]>=6)return -1;
    for(int n=0;village_actor_table[n].v;n++){const VillageActorDesc*d=v_desc(n);
        if(!!(d->flags&1)==special&&v_eligible(list,n))total+=d->weight>100?100:d->weight;
    }
    if(!total)return -1;roll=HSD_Randi(total);
    for(int n=0;village_actor_table[n].v;n++){const VillageActorDesc*d=v_desc(n);
        if(!!(d->flags&1)==special&&v_eligible(list,n)){
            acc+=d->weight>100?100:d->weight;
            if(roll<acc){if(!special&&HSD_Randf()<(double)d->pair_chance/100.0&&v_eligible(list,d->pair_id))v_add(list,d->pair_id);return v_add(list,n);}
        }
    }return 0;
}
static void v_pick_group(int*list){
    bool one=HSD_Randf()<=0.5f;v_pick(list,true);if(!one)v_pick(list,true);
    int date=village_date.month*256+village_date.day;
    for(int n=0;village_actor_table[n].v;n++){u16 f=v_desc(n)->flags;
        if(((f&64)&&date==0xa1f)||((f&32)&&date==0xc18)||((f&4)&&date==0x401))v_add(list,n);
    }
    while(v_pick(list,false)!=-1){}
    /* Original shuffle uses Randi(i), deliberately not Randi(i+1). */
    for(int i=list[0]-1;i>0;--i){int j=HSD_Randi(i);int t=list[j+1];list[j+1]=list[i+1];list[i+1]=t;}
}
static Ground_GObj* v_actor_spawn(const VillageActorDesc*d,HSD_JObj*anchor){
    Ground_GObj*g=village_create(12);if(!g)return NULL;
    VillageVars*v=vv(g);HSD_Joint*joint;HSD_MatAnimJoint*mat;
    if(d->archive){HSD_Archive*a=lbArchive_LoadArchive(DP(char,d->archive));joint=HSD_ArchiveGetPublicAddress(a,"mura_joint");mat=HSD_ArchiveGetPublicAddress(a,"mura_matanim_joint");}
    else{joint=DP(HSD_Joint,d->joint);mat=DP(HSD_MatAnimJoint,d->matanim);}
    v->desc=d;lb_8000B1CC(anchor,NULL,&v->pos);
    HSD_JObj*root=GET_JOBJ(g);HSD_JObjRemove(root->child);HSD_JObjAddChild(root,HSD_JObjLoadJoint(joint));
    vj(g,0);if(mat)HSD_JObjAddAnimAll(vj(g,0),NULL,mat,NULL);
    if(d->flags&4)v_eye(g,HSD_Randi(7));
    if(village_time==0&&(d->flags&2)){v_action(g,4,0);return g;}
    int duration=(int)((float)((double)HSD_Randf()*100.0)+300.0f);
    v_action(g,0,duration);v_emotion(g,1,duration);v_choose_target(g);return g;
}
/* Calendar formulae retain original single precision rounding boundaries. */
static float v_moon(int year,int month,int day){
    float century=(float)(year/100);
    float x=(((2.0f-century)+century*0.25f+(float)day+
        (float)(int)(((double)year+4716.0)*365.25)+
        (float)(int)(((double)month+1.0)*(double)30.600099563598633f))-1524.5f-2451549.5f)/29.530000686645508f;
    return (x-(float)(int)x)*29.530000686645508f;
}
static int v_round(float n){return (int)((double)n+(n<0?-0.5:0.5));}
static bool v_moon_event(int y,int m,int d){
    bool near=v_round(v_moon(y,m,d))==15||v_round(v_moon(y,m,d+1))==15||v_round(v_moon(y,m,d-1))==15;
    if(v_moon(y,9,22)<=15)return near&&((m==9&&d>=22)||(m==10&&d<21));
    return near&&m==9&&d<22;
}
static int v_weekday(int y,int m,int d){static const int offsets[]={0,3,2,5,0,3,5,1,4,6,2,4};if(m<3)--y;return (y+y/4-y/100+y/400+offsets[m-1]+d)%7;}
static int v_season(const datetime*d){int m=d->month;if(m<3||m>11)return 3;if(m<6)return 2;return m<9?0:1;}
static int v_time(const datetime*d){int h=d->hour;if(h<4||h>18)return 2;if(h<7)return 3;return h<16?0:1;}
static int v_event(const datetime*d){
    if((d->month==12&&d->day==31&&d->hour==23)||(d->month==1&&d->day==1&&d->hour==0))return 3;
    if(v_moon_event(d->year,d->month,d->day))return 4;
    if(v_weekday(d->year,d->month,d->day)==6&&village_time!=3)return d->hour>=20&&d->hour<24?2:1;
    return 0;
}
static UnkArchiveStruct* v_load(const char*path){
    UnkArchiveStruct*table=grDatFiles_GetArchive();
    for(int n=0;n<4;n++)if(!table[n].unk0){
        HSD_Archive*a=lbArchive_LoadArchive(path);if(!a)return NULL;
        table[n].unk0=a;table[n].unk4=HSD_ArchiveGetPublicAddress(a,"map_head");table[n].unk8=1;return &table[n];
    }return NULL;
}
static void v_environment(void){
    static const char*paths[]={"GrAcDy.dat","GrAcSs.dat","GrAcNt.dat","GrAcDn.dat"};
    UnkArchiveStruct*a=v_load(paths[village_time]);if(!a)return;
    GroundParam*p=HSD_ArchiveGetPublicAddress(a->unk0,"grGroundParam");
    if(p){GXColor c=p->xB8;Ground_801C052C(&c);c=p->xBC;Ground_801C05D4(&c);
        c=p->xC0;Ground_801C0544(&c);c=p->xC4;Ground_801C058C(&c);c=p->xC8;Ground_801C05EC(&c);
        c=p->xCC;Ground_801C05A4(&c);c=p->xD0;Ground_801C055C(&c);c=p->xD4;Ground_801C05BC(&c);c=p->xD8;Ground_801C0574(&c);
    }
    HSD_FogDesc*fd=HSD_ArchiveGetPublicAddress(a->unk0,"fogdesc");
    if(fd&&stage_info.x12C){HSD_Fog*f=GET_FOG(stage_info.x12C);float scale=stage_info.param?stage_info.param->y:1;
        f->color=fd->color;Camera_SetBackgroundColor(f->color.r,f->color.g,f->color.b);f->start=fd->start*scale;f->end=fd->end*scale;
    }
    DiscU32*plit=HSD_ArchiveGetPublicAddress(a->unk0,"map_plit");if(plit)stage_info.map_plit=plit;
    GXColor*colors=HSD_ArchiveGetPublicAddress(a->unk0,"light_color");
    if(colors)for(HSD_GObj*g=HSD_GObjPLinkHead[3];g;g=g->next)if(g->classifier==13)
        for(HSD_LObj*l=GET_LOBJ(g);l;l=l->next)l->color=*colors++;
}
static void v_season_material(Ground_GObj*g){HSD_JObj*child=GET_JOBJ(g)->child;if(child){
    HSD_JObjAddAnimAll(child,NULL,v_matanim(GET_GROUND(g)->map_id,village_season),NULL);
    HSD_JObjReqAnimAll(child,0);HSD_JObjAnimAll(child);
}}
static void v_map_animation(Ground_GObj*g,int n){
    int map=GET_GROUND(g)->map_id;HSD_JObj*child=GET_JOBJ(g)->child;struct UnkStageDat_x8_t*d=v_mapdesc(map);
    if(child&&d){HSD_Joint*desc=DP(HSD_Joint,d->unk0);lb_8000B804(child->child,DP(HSD_Joint,desc->child));
        HSD_JObjRemoveAnimByFlags(child,1);HSD_JObjAddAnimAll(child,v_anim(map,n),NULL,NULL);
        HSD_JObjReqAnimAllByFlags(child,1,0);HSD_JObjAnimAll(child);
    }
}
static void v_countdown(Ground_GObj*g,const datetime*d){
    VillageVars*v=vv(g);int old_min=v->minute,old_sec=v->second;
    v_texture(g,4,old_sec%10);v_texture(g,5,old_sec/10);v_texture(g,6,old_min%10);v_texture(g,7,old_min/10);
    v->minute=59-d->minute;v->second=59-d->second;
    v_texture(g,8,v->second%10);v_texture(g,9,v->second/10);v_texture(g,10,v->minute%10);v_texture(g,11,v->minute/10);
    if(v->minute/10!=old_min/10)v_map_animation(g,3);
    else if(v->minute%10!=old_min%10)v_map_animation(g,2);
    else if(v->second/10!=old_sec/10)v_map_animation(g,1);
    else if(v->second%10!=old_sec%10)v_map_animation(g,0);
}
static HSD_AObj* v_first_anim(HSD_JObj*j){
    for(;j;j=j->child){if(j->aobj)return j->aobj;
        for(HSD_DObj*d=j->u.dobj;d;d=d->next){if(d->aobj)return d->aobj;if(d->mobj){if(d->mobj->aobj)return d->mobj->aobj;
            for(HSD_TObj*t=d->mobj->tobj;t;t=t->next)if(t->aobj)return t->aobj;}}
    }return NULL;
}
static float v_distance(Vec3 a,Vec3 b){float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return sqrtf(x*x+y*y+z*z);}
static void v_rope_init(VillageRope*r,HSD_JObj*root){
    memset(r,0,sizeof(*r));r->strength=1;r->iterations=2;VillagePoint*previous=NULL;
    for(int n=1;n<=4;n++){HSD_JObj*j=NULL;lb_80011E24(root,&j,n,-1);if(!j)break;
        VillagePoint*p=&r->point[r->points++];p->gravity=.01f;p->damping=.99f;p->joint=j;lb_8000B1CC(j,NULL,&p->pos);p->previous=p->anchor=p->pos;
        if(previous){VillageLink*l=&r->link[r->links++];l->a=previous;l->b=p;l->distance=v_distance(previous->pos,p->pos);}previous=p;
    }if(r->points)r->point[0].fixed=1;
}
static void v_rope_tick(VillageRope*r){
    for(int n=0;n<r->points;n++){VillagePoint*p=&r->point[n];Vec3 prev=p->previous;p->previous=p->pos;
        p->pos.x+=(p->pos.x-prev.x)*p->damping;p->pos.y+=p->pos.y-prev.y;p->pos.z+=p->pos.z-prev.z;if(!p->fixed)p->pos.y-=p->gravity;
    }
    for(int iteration=0;iteration<r->iterations;iteration++){
        for(int n=0;n<r->links;n++){VillageLink*l=&r->link[n];float dist=v_distance(l->a->pos,l->b->pos)*r->strength;
            if(l->distance!=0&&dist!=0&&(l->threshold==0||l->threshold*r->strength<dist)){
                float ratio=((l->distance*r->strength-dist)/dist)*.5f;
                Vec3 delta={(l->b->pos.x-l->a->pos.x)*ratio,(l->b->pos.y-l->a->pos.y)*ratio,(l->b->pos.z-l->a->pos.z)*ratio};
                l->a->pos.x-=delta.x;l->a->pos.y-=delta.y;l->a->pos.z-=delta.z;
                l->b->pos.x+=delta.x;l->b->pos.y+=delta.y;l->b->pos.z+=delta.z;
            }
        }
        for(int n=0;n<r->points;n++)if(r->point[n].fixed)r->point[n].pos=r->point[n].anchor;
    }
}
static void v_balloon_pop(Item_GObj*item,Ground*ground,Vec3*pos,HSD_GObj*hit,float damage){
    (void)pos;(void)hit;(void)damage;
    VillageVars*v=(VillageVars*)(void*)&ground->u;HSD_JObj*root=vj(v->self,0);(void)item;
    lb_8000B1CC(root,NULL,&v->popped_pos);grAnime_801C8138(v->self,ground->map_id,6);v->popped=1;
    root=vj(v->self,0);root->translate=v->popped_pos;HSD_JObjSetMtxDirtySub(root);
    if(v->hitbox)it_80271508(v->hitbox,2);
    /* Console AXPlaySound compatibility bridge returns -1: no new audio. */
    Vec3 effect={0};HSD_JObj*j=vj(v->self,1);if(j){lb_8000B1CC(j,NULL,&effect);grLib_801C96F8(30001,30,&effect);}
    if(v->rope&&v->rope->points>=2){VillagePoint*p=&v->rope->point[0];p->fixed=0;
        Vec3 direction={v->rope->point[1].pos.x-p->pos.x,v->rope->point[1].pos.z-p->pos.z};lbVector_NormalizeXY(&direction);
        p->pos.x+=direction.x;p->pos.z+=direction.y;
    }
    if(v->prize){Item*i=v->prize->user_data;i->xDCC_flag.b3=true;i->xDC8_word.flags.x15=true;
        Item_80268E5C(v->prize,0,2);v->prize=NULL;
    }
}
static void v_balloon_destroy(Ground_GObj*g){VillageVars*v=vv(g);if(v->prize)Item_8026A8EC(v->prize);if(v->hitbox)Item_8026A8EC(v->hitbox);if(v->rope)HSD_Free(v->rope);}
static void v_map0_init(Ground_GObj*g){Ground_StartMapAnim(g);}
static void v_map1_init(Ground_GObj*g){Ground_StartMapAnim(g);v_season_material(g);}
static void v_map2_init(Ground_GObj*g){Ground_StartMapAnim(g);GET_GROUND(g)->x10_flags.b2=false;}
static void v_map4_init(Ground_GObj*g){grAnime_801C8138(g,GET_GROUND(g)->map_id,village_event==2?0:1);}
static void v_map5_init(Ground_GObj*g){
    if(village_event==3){VillageVars*v=vv(g);v->minute=v->second=v->celebrated=0;HSD_JObj*child=GET_JOBJ(g)->child;if(!child)return;
        HSD_JObjAddAnimAll(child,NULL,v_matanim(5,1),NULL);HSD_ForeachAnim(child,6,0xfb7f,HSD_AObjSetRate,1,0.0);
        HSD_JObjReqAnimAll(child,0);HSD_JObjAnimAll(child);Ground_GObj*map7=Ground_GetMapGObj(7);lb_8000B1CC(vj(map7,4),NULL,&child->translate);HSD_JObjSetMtxDirtySub(child);
        datetime d;v_date(&d);v_countdown(g,&d);
    }else if(village_event==1||village_event==2){Ground_StartMapAnim(g);
        if(village_event!=2){HSD_DObj*d=v_dobj(vj(g,0),6);if(d)HSD_DObjSetFlags(d,1);d=v_dobj(vj(g,0),7);if(d)HSD_DObjSetFlags(d,1);}
        if(village_time==0)for(int n=2;n<=5;n++)HSD_JObjSetFlags(vj(g,n),0x10);
    }else if(village_event==4)Ground_StartMapAnim(g);
}
static void v_map5_proc(Ground_GObj*g){VillageVars*v=vv(g);if(village_event!=3||v->celebrated)return;
    datetime d;v_date(&d);if(d.hour==23){if(v->minute!=59-d.minute||v->second!=59-d.second)v_countdown(g,&d);return;}
    v->celebrated=1;Vec3 effect={0};grLib_801C96F8(30004,30,&effect);HSD_JObj*j=vj(g,0);lb_8000B1CC(j,NULL,&effect);grLib_801C96F8(30014,30,&effect);
    Ground_GObj*map7=Ground_GetMapGObj(7);if(map7)for(int n=0;n<6;n++)if(vv(map7)->villagers[n]){v_action(vv(map7)->villagers[n],3,500);v_emotion(vv(map7)->villagers[n],1,500);}
    v_map_animation(g,4);HSD_JObjAddAnimAll(j,NULL,v_matanim(5,0),NULL);HSD_JObjReqAnimAll(j,0);HSD_JObjAnimAll(j);
}
static void v_map6_init(Ground_GObj*g){vv(g)->timer=village_params->smoke_wait;Ground_StartMapAnim(g);}
static void v_map6_proc(Ground_GObj*g){VillageVars*v=vv(g);if(v->timer>0){--v->timer;return;}
    HSD_AObj*a=v_first_anim(vj(g,0));float frame=a?a->curr_frame:-1;
    if((float)village_params->smoke_anim_begin<=frame&&frame<=(float)village_params->smoke_anim_end)return;
    HSD_JObj*j=vj(g,1);if(j){Vec3 p={0};lb_8000B1CC(j,NULL,&p);grLib_801C96F8(30000,30,&p);}v->timer=village_params->smoke_wait;
}
static void v_map7_init(Ground_GObj*g){
    static const int anchors[]={2,5,1,3,6,8};VillageVars*v=vv(g);int list[7]={0};
    Ground_StartMapAnim(g);GET_GROUND(g)->x10_flags.b5=true;v->self=NULL;v_season_material(g);v_pick_group(list);
    for(int n=0;n<list[0];n++){v->villagers[n]=NULL;if(list[n+1]==-1)continue;
        Ground_GObj*a=v_actor_spawn(v_desc(list[n+1]),vj(g,anchors[n]));v->villagers[n]=a;double chance=HSD_Randf();if(!a)continue;
        if((village_event==2&&chance<=village_params->live_look_chance)||(village_event==1&&chance<=village_params->kk_look_chance)){
            VillageVars*w=vv(a);w->tracking=0;Vec3 p;lb_8000B1CC(vj(g,4),NULL,&p);w->rotation=(float)((double)atanf((w->pos.x-p.x)/(w->pos.z-p.z))-0x1.921fb54442d18p+1);vj(a,0)->rotate.y=w->rotation;
        }
    }
    if(village_event==1||village_event==2){Ground_GObj*a=village_create(4);if(a)lb_8000B1CC(vj(g,4),NULL,&vj(a,0)->translate);}
}
static void v_map7_proc(Ground_GObj*g){VillageVars*v=vv(g);if(v->timer<1){if(!Ground_GetMapGObj(11)){
    v->self=village_create(11);v->timer=v_range(village_params->balloon_min+village_params->balloon_base,village_params->balloon_max+village_params->balloon_base);
}}else --v->timer;lb_800115F4();}
static void v_map8_init(Ground_GObj*g){Ground_StartMapAnim(g);GET_GROUND(g)->x10_flags.b5=true;Ground_InitMapColl(GET_JOBJ(g),GET_GROUND(g)->map_id);}
static void v_map8_proc(Ground_GObj*g){Ground_UpdateMapColl(g);}
static void v_map9_init(Ground_GObj*g){Ground_StartMapAnim(g);vv(g)->timer=0;}
static void v_map9_proc(Ground_GObj*g){VillageVars*v=vv(g);if(v->timer==0){HSD_JObj*minute=vj(g,2),*hour=vj(g,3);
    if(minute&&hour){datetime d;v_date(&d);minute->rotate.y=(float)(((double)d.minute/60.0)*0x1.921fb54442d18p+2);hour->rotate.y=(float)(((double)(d.hour%12)/12.0)*0x1.921fb54442d18p+2);HSD_JObjSetMtxDirtySub(minute);HSD_JObjSetMtxDirtySub(hour);}v->timer=30;
}else --v->timer;}
static void v_map11_init(Ground_GObj*g){VillageVars*v=vv(g);Ground*ground=GET_GROUND(g);v->self=g;
    grAnime_801C8138(g,ground->map_id,HSD_Randi(6));
    v->hitbox=grMaterial_801C8CFC(0,0,ground,vj(g,0),0,v_balloon_pop,0);
    if(v->hitbox){grMaterial_801C8DE0(v->hitbox,0,0,0,0,0,0,5);grMaterial_801C8E08(v->hitbox);}
    v->prize=NULL;if(Item_80266F3C()){SpawnItem s={0};s.kind=0x12;v->prize=Item_ExternalStageSpawnRaw(&s);
        if(v->prize){Item*i=v->prize->user_data;i->physics_updated=NULL;i->collided=NULL;i->xDCC_flag.b3=false;i->xDC8_word.flags.x15=false;}}
    ground->x1C_callback=v_balloon_destroy;
    v->rope=HSD_MemAlloc(sizeof(*v->rope));if(v->rope)v_rope_init(v->rope,vj(g,0));
}
static void v_map11_proc(Ground_GObj*g){VillageVars*v=vv(g);if(!v->rope)return;
    if(!v->popped&&v->rope->points)lb_8000B1CC(vj(g,0),NULL,&v->rope->point[0].anchor);
    v_rope_tick(v->rope);
    for(int n=0;n<v->rope->points;n++){VillagePoint*p=&v->rope->point[n];HSD_JObj*j=p->joint;if(j){j->flags|=0x3800000;j->mtx[0][3]=p->pos.x;j->mtx[1][3]=p->pos.y;j->mtx[2][3]=0;HSD_JObjSetMtxDirtySub(j);}}
    if(v->prize){HSD_JObj*j=vj(g,4);if(j){Vec3 p={0,-1,0};lb_8000B1CC(j,&p,&((Item*)v->prize->user_data)->pos);}}
    if(v->popped){HSD_JObj*j=vj(v->self,0);j->translate=v->popped_pos;HSD_JObjSetMtxDirtySub(j);}
    if(!lb_8000B09C(vj(g,0)))Ground_801C4A08(g);
}
static void v_map12_init(Ground_GObj*g){VillageVars*v=vv(g);v->tracking=1;v->target_timer=v_range(village_params->target_min,village_params->target_max);v->action=-1;v->emotion=0;}
static void v_map12_proc(Ground_GObj*g){VillageVars*v=vv(g);if(v->action==4)return;
    if(v->tracking)v_react(g);v_emotion_tick(g);v_action_tick(g);v_record_scores(g);
    if(v->tracking){if(v->target_timer<1){v->target_timer=v_range(village_params->target_min,village_params->target_max);v_choose_target(g);}
        else{--v->target_timer;if(!v_target_alive(v->target))v->target_timer=0;}}
}
static void v_empty(void){}
static void v_demo(s32 n){(void)n;}
static bool v_false(void){return false;}
static lbColl_80008D30_arg1*v_touch(int n){(void)n;return NULL;}
static bool v_shadow(Vec3*p,int n,HSD_JObj*j){Vec3 point;(void)n;lb_8000B1CC(j,NULL,&point);return point.y<p->y;}
static bool v_map_pred(Ground_GObj*g){return g!=NULL;}
static void v_map_empty(Ground_GObj*g){(void)g;}
static Ground_GObj*village_create(int map){StageCallbacks*c=grExternalStageGetMapCallbacks(map,village_callbacks,13);if(!c)return NULL;
    Ground_GObj*g=Ground_GetStageGObj(map);grExternalStageObserveGroundResult(g);if(g)Ground_SetupStageCallbacks(g,c);return g;
}
static void village_init(void){
    village_params=Ground_GetYakumonoParam();HSD_ASSERT(0x7fb,village_params);
    v_date(&village_date);village_season=v_season(&village_date);village_time=v_time(&village_date);village_event=v_event(&village_date);
    UnkArchiveStruct*a=grDatFiles_801C6330(0);village_actor_table=HSD_ArchiveGetPublicAddress(a->unk0,"grMurabito");HSD_ASSERT(0x809,village_actor_table);
    u32 held=grExternalStageNativeHeldButtons();if(held&8)village_time=1;if(held&4)village_time=2;if(held&2)village_time=3;if(held&1)village_time=0;
    Vec3 origin={0};int date=village_date.month*256+village_date.day;
    if(date==0xc18)grLib_801C96F8(30011,30,&origin);
    if(date==0x80c&&village_date.hour>=18&&village_date.hour<=20)grLib_801C96F8(30012,30,&origin);
    if(date==0x704&&village_date.hour>19)grLib_801C96F8(30004,30,&origin);
    if(village_event==3)v_load("GrAcNy.dat");else if(village_event==1||village_event==2)v_load("GrAcKk.dat");else if(village_event==4)v_load("GrAcHm.dat");
    v_environment();grExternalStageNativeVillagePlaylist(village_time,village_event,held);
    static const int order[]={0,1,7,8,9,2,3,6,10};for(int n=0;n<9;n++)village_create(order[n]);if(village_event)village_create(5);
    Ground_801C39C0();Ground_801C3BB4();
}
StageData*grAkVillageConfigure(const StageData*host){
    static const StageCallbacks callbacks[13]={
        {v_map0_init,v_map_pred,v_map_empty,v_map_empty,{0}},
        {v_map1_init,v_map_pred,v_map_empty,v_map_empty,{0}},
        {v_map2_init,v_map_pred,v_map_empty,v_map_empty,{0}},
        {v_map0_init,v_map_pred,v_map_empty,v_map_empty,{0}},
        {v_map4_init,v_map_pred,v_map_empty,v_map_empty,{0}},
        {v_map5_init,v_map_pred,v_map5_proc,v_map_empty,{0}},
        {v_map6_init,v_map_pred,v_map6_proc,v_map_empty,{0}},
        {v_map7_init,v_map_pred,v_map7_proc,v_map_empty,{0xC0000000}},
        {v_map8_init,v_map_pred,v_map8_proc,v_map_empty,{0}},
        {v_map9_init,v_map_pred,v_map9_proc,v_map_empty,{0}},
        {v_map0_init,v_map_pred,v_map_empty,v_map_empty,{0x80000000}},
        {v_map11_init,v_map_pred,v_map11_proc,v_map_empty,{0}},
        {v_map12_init,v_map_pred,v_map12_proc,v_map_empty,{0}},
    };
    if(!host)return NULL;village_data=*host;memcpy(village_callbacks,callbacks,sizeof callbacks);
    village_params=NULL;village_actor_table=NULL;memset(&village_date,0,sizeof village_date);village_season=village_time=village_event=0;
    village_data.callbacks=village_callbacks;village_data.on_init=village_init;village_data.on_demo_init=v_demo;
    village_data.on_load=v_empty;village_data.on_start=v_empty;village_data.callback4=v_false;village_data.on_touch_line=v_touch;village_data.on_check_shadow_render=v_shadow;
    return &village_data;
}
