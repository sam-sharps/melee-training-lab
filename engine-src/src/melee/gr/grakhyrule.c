#include "graknative.h"
#include "grakstate.h"
#include "grexternal.h"
#include "inlines.h"
#include <melee/cm/camera.h>
#include <melee/ef/efsync.h>
#include <melee/ft/fighter.h>
#include <melee/ft/ftanim.h>
#include <melee/ft/ftcoll.h>
#include <melee/ft/ftcommon.h>
#include <melee/ft/ftparts.h>
#include <melee/ft/types.h>
#include <melee/ft/kinds/ftCommon/ftCo_Damage.h>
#include <melee/ft/kinds/ftCommon/ftCo_DamageFall.h>
#include <melee/it/inlines.h>
#include <melee/it/item.h>
#include <melee/it/itdraw.h>
#include <melee/it/itgroundcoll.h>
#include <melee/it/itmaplib.h>
#include <melee/lb/lb_00B0.h>
#include <melee/lb/lb_00F9.h>
#include <sysdolphin/baselib/aobj.h>
#include <sysdolphin/baselib/cobj.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/gobjplink.h>
#include <sysdolphin/baselib/random.h>
#include <sysdolphin/baselib/state.h>
#include <sysdolphin/baselib/tobj.h>
#include <math.h>
#include <string.h>

/* Exact Akaneia GrOHy.dat modules, not a replacement hazard:
 * grFunction 1020 bytes SHA256 26bdbcb506f812a524f09628d4611c7f5236b5bcbbea6393b421d8d241aa2917
 * itFunction 3308 bytes SHA256 1c294907f984fa174071e9aeab6f917a95e2f99ea40edd6d533b8ae399a1c412.
 * Native pointers live inside the corresponding snapshotted unions. */
typedef struct { Item_GObj* tornado; s32 timer; } HyruleGroundVars;
typedef struct { Ground_GObj* owner; s32 lifetime, turn_timer; } HyruleItemVars;
typedef struct { Item_GObj* tornado; s32 timer; } HyruleFighterVars;
_Static_assert(sizeof(HyruleGroundVars) <= sizeof(((Ground*)0)->u), "ground vars");
_Static_assert(sizeof(HyruleItemVars) <= sizeof(((Item*)0)->xDD4_itemVar), "item vars");
_Static_assert(sizeof(HyruleFighterVars) <= sizeof(((Fighter*)0)->mv), "fighter vars");
static StageData hyrule_data;
static StageCallbacks hyrule_callbacks[3];
#define HYRULE_CAPTURE_MSID 0x154

static HyruleGroundVars hyrule_ground_get(Ground_GObj* g) {
    HyruleGroundVars v; memcpy(&v, &GET_GROUND(g)->u, sizeof v); return v;
}
static void hyrule_ground_set(Ground_GObj* g, HyruleGroundVars v) {
    memcpy(&GET_GROUND(g)->u, &v, sizeof v);
}
static HyruleItemVars hyrule_item_get(Item_GObj* g) {
    HyruleItemVars v; memcpy(&v, &GET_ITEM(g)->xDD4_itemVar, sizeof v); return v;
}
static void hyrule_item_set(Item_GObj* g, HyruleItemVars v) {
    memcpy(&GET_ITEM(g)->xDD4_itemVar, &v, sizeof v);
}
static HyruleFighterVars hyrule_fighter_get(Fighter* f) {
    HyruleFighterVars v; memcpy(&v, &f->mv, sizeof v); return v;
}
static void hyrule_fighter_set(Fighter* f, HyruleFighterVars v) {
    memcpy(&f->mv, &v, sizeof v);
}
u32 grAkHyruleStateHash(u32 hash) {
    Ground_GObj* map=Ground_GetMapGObj(2);
    hash=grAkHashMap(hash,map);
    if (map) {
        HyruleGroundVars ground=hyrule_ground_get(map);
        hash=grAkHashWord(hash,ground.timer);
        hash=grAkHashWord(hash,ground.tornado!=NULL);
        if (ground.tornado) {
            Item* item=GET_ITEM(ground.tornado);
            HyruleItemVars vars=hyrule_item_get(ground.tornado);
            hash=grAkHashMap(hash,vars.owner);
            hash=grAkHashWord(hash,vars.lifetime);
            hash=grAkHashWord(hash,vars.turn_timer);
            hash=grAkHashWord(hash,item->kind);
            hash=grAkHashWord(hash,item->msid);
            hash=grAkHashFloat(hash,item->facing_dir);
            hash=grAkHashVec(hash,&item->pos);
            hash=grAkHashVec(hash,&item->x40_vel);
        }
        for (Fighter_GObj* g=HSD_GObjPLinkHead[8];g;g=g->next) {
            Fighter* f=g->user_data;
            if (f && f->motion_id==HYRULE_CAPTURE_MSID) {
                HyruleFighterVars vars=hyrule_fighter_get(f);
                hash=grAkHashWord(hash,f->player_idx);
                hash=grAkHashWord(hash,vars.timer);
                hash=grAkHashWord(hash,vars.tornado==ground.tornado);
            }
        }
    }
    return hash;
}
static void hyrule_item_accessory(Item_GObj* g);
static void hyrule_fighter_anim(Fighter_GObj* g);
static void hyrule_fighter_phys(Fighter_GObj* g);
static void hyrule_item_turn(Item_GObj* g);

/* Exact module +0x5fc searches joint, display, material, texture, then child
 * and sibling animation objects in that order. */
static HSD_AObj* hyrule_find_anim(HSD_JObj* j) {
    HSD_DObj* d;
    HSD_TObj* t;
    HSD_AObj* a;
    if (!j) return NULL;
    if (j->aobj) return j->aobj;
    for (d=j->u.dobj; d; d=d->next) {
        if (d->aobj) return d->aobj;
        if (d->mobj) {
            if (d->mobj->aobj) return d->mobj->aobj;
            for (t=d->mobj->tobj; t; t=t->next) if (t->aobj) return t->aobj;
        }
    }
    a=hyrule_find_anim(j->child);
    return a ? a : hyrule_find_anim(j->next);
}
static bool hyrule_item_false(Item_GObj* g) { (void)g; return false; }
static void hyrule_item_empty(Item_GObj* g) { (void)g; }
static void hyrule_item_spawned(Item_GObj* g);
static void hyrule_item_render(HSD_GObj* g, intptr_t pass) {
    Item* item=GET_ITEM(g);
    float left, right, top, bottom;
    it_8026EECC(g, pass);
    if (!Camera_ExternalStageDebugHitRegions() || pass!=2) return;
    GXSetColorUpdate(GX_TRUE); GXSetAlphaUpdate(GX_FALSE);
    GXSetBlendMode(GX_BM_BLEND,GX_BL_SRCALPHA,GX_BL_INVSRCALPHA,GX_LO_INVCOPY);
    GXSetAlphaCompare(GX_GREATER,0,GX_AOP_AND,GX_GREATER,0);
    GXSetZMode(GX_TRUE,GX_LEQUAL,GX_FALSE); GXSetZCompLoc(GX_FALSE);
    GXSetNumTexGens(0); GXSetTevClampMode(GX_TEVSTAGE0,GX_TC_LINEAR);
    GXSetNumTevStages(1); GXSetTevOrder(GX_TEVSTAGE0,GX_TEXCOORD_NULL,GX_TEXMAP_NULL,GX_COLOR0A0);
    GXSetTevOp(GX_TEVSTAGE0,GX_PASSCLR); GXSetNumChans(1);
    GXSetChanCtrl(GX_COLOR0A0,GX_FALSE,GX_SRC_REG,GX_SRC_VTX,GX_LIGHT_NULL,GX_DF_NONE,GX_AF_NONE);
    GXSetCullMode(GX_CULL_NONE); GXClearVtxDesc();
    GXSetVtxAttrFmt(GX_VTXFMT0,GX_VA_POS,GX_POS_XYZ,GX_F32,0);
    GXSetVtxAttrFmt(GX_VTXFMT0,GX_VA_CLR0,GX_CLR_RGBA,GX_RGBA8,0);
    GXSetVtxDesc(GX_VA_POS,GX_DIRECT); GXSetVtxDesc(GX_VA_CLR0,GX_DIRECT);
    GXLoadPosMtxImm(HSD_CObjGetCurrent()->view_mtx,GX_PNMTX0); GXSetCurrentMtx(GX_PNMTX0);
    left=item->pos.x-5.0f; right=item->pos.x+5.0f;
    top=item->pos.y+27.0f; bottom=item->pos.y;
    GXBegin(GX_TRIANGLESTRIP,GX_VTXFMT0,5);
    GXPosition3f32(right,top,0); GXColor4u8(255,128,128,120);
    GXPosition3f32(left,top,0); GXColor4u8(255,128,128,120);
    GXPosition3f32(right,bottom,0); GXColor4u8(255,128,128,120);
    GXPosition3f32(left,top,0); GXColor4u8(255,128,128,120);
    GXPosition3f32(left,bottom,0); GXColor4u8(255,128,128,120);
    GXEnd(); HSD_StateInvalidate(-1);
}
static void hyrule_item_spawned(Item_GObj* g) {
    HyruleItemVars v=hyrule_item_get(g);
    GET_ITEM(g)->scl=1.0f; v.lifetime=1200; hyrule_item_set(g,v);
    Item_80268E5C(g,0,2); grExternalStageNativePlaySfx(0);
    HSD_GObjGXLink_8039084C(g); GObj_SetupGXLink(g,hyrule_item_render,3,0);
}
static void hyrule_item_destroyed(Item_GObj* g) {
    HyruleItemVars v=hyrule_item_get(g);
    if (v.owner) {
        HyruleGroundVars ground=hyrule_ground_get(v.owner);
        ground.tornado=NULL; hyrule_ground_set(v.owner,ground);
        v.owner=NULL; hyrule_item_set(g,v);
    }
}
static bool hyrule_appear_anim(Item_GObj* g) {
    HSD_AObj* a=hyrule_find_anim(GET_JOBJ(g));
    if (a && a->curr_frame>=a->end_frame) hyrule_item_turn(g);
    return false;
}
static bool hyrule_idle_coll(Item_GObj* g) {
    it_8026D8A4(g,hyrule_item_empty); return false;
}
static void hyrule_move_phys(Item_GObj* g) {
    Item* i=GET_ITEM(g);
    /* Original promotes this acceleration to double, then rounds once. */
    float speed=(float)((double)i->x40_vel.x+(double)i->facing_dir*0x1.999999999999ap-5);
    float magnitude=speed<0 ? -speed : speed;
    i->x40_vel.x=magnitude>0.5f ? i->facing_dir*0.5f : speed;
}
static bool hyrule_move_coll(Item_GObj* g) {
    Vec3 collision;
    it_8026D8A4(g,hyrule_item_turn);
    if (it_80276348(g,&collision)) hyrule_item_turn(g);
    return false;
}
static void hyrule_item_move(Item_GObj* g) {
    Item_80268E5C(g,1,2); GET_ITEM(g)->on_accessory=hyrule_item_accessory;
}
static void hyrule_item_turn(Item_GObj* g) {
    HyruleItemVars v=hyrule_item_get(g); v.turn_timer=90; hyrule_item_set(g,v);
    GET_ITEM(g)->x40_vel.x=0;
    Item_80268E5C(g,2,2); GET_ITEM(g)->on_accessory=hyrule_item_accessory;
}
static bool hyrule_turn_anim(Item_GObj* g) {
    HyruleItemVars v=hyrule_item_get(g); --v.turn_timer; hyrule_item_set(g,v);
    if (!v.turn_timer) {GET_ITEM(g)->facing_dir=-GET_ITEM(g)->facing_dir;hyrule_item_move(g);}
    return false;
}
static bool hyrule_disappear_anim(Item_GObj* g) {
    HSD_AObj* a=hyrule_find_anim(GET_JOBJ(g));
    if (a && a->curr_frame>=a->end_frame) Item_8026A8EC(g);
    return false;
}
static void hyrule_item_disappear(Item_GObj* g) {
    GET_ITEM(g)->x40_vel.x=0; Item_80268E5C(g,3,2);
}
static void hyrule_capture(Fighter_GObj* g, Item_GObj* tornado) {
    Fighter* f=g->user_data;
    HyruleFighterVars v={tornado,0};
    Item* i=GET_ITEM(tornado);
    ftCommon_8007DB58(g);
    hyrule_fighter_set(f,v);
    f->cur_pos=i->pos; f->cur_pos.y+=6.0f;
    ftCommon_8007E2FC(g); ftCo_80090780(g);
    /* Those retail helpers may touch motion vars: original writes timer after. */
    hyrule_fighter_set(f,v);
    f->motion_id=HYRULE_CAPTURE_MSID;
    f->anim_cb=hyrule_fighter_anim; f->input_cb=NULL;
    f->phys_cb=hyrule_fighter_phys; f->coll_cb=NULL; f->hitlag_cb=NULL;
    f->dmg.armor1=1000.0f;
    grExternalStageNativePlaySfx(2);
}
static void hyrule_item_accessory(Item_GObj* g) {
    Item* i=GET_ITEM(g);
    HyruleItemVars v=hyrule_item_get(g);
    HSD_GObj* fobj;
    float effect_arg=0;
    float left=i->pos.x-5.0f,right=i->pos.x+5.0f,top=i->pos.y+27.0f,bottom=i->pos.y;
    if (v.lifetime%15==0) efSync_Spawn(0x423,g,GET_JOBJ(g),&effect_arg);
    for (fobj=HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER];fobj;fobj=fobj->next) {
        Fighter* f=fobj->user_data;
        Vec3 p=f->x1064_thrownHitbox.x4C;
        if (p.x>=left && p.x<=right && p.y<=top && p.y>=bottom &&
            f->motion_id!=HYRULE_CAPTURE_MSID && !ftColl_8007B868(fobj) &&
            f->x1A6A==0 && !f->is_sleeping) hyrule_capture(fobj,g);
    }
    --v.lifetime; hyrule_item_set(g,v);
    if (v.lifetime>0) return;
    /* Original waits for any capture motion to end before disappearing. */
    for (fobj=HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER];fobj;fobj=fobj->next)
        if (((Fighter*)fobj->user_data)->motion_id==HYRULE_CAPTURE_MSID) return;
    hyrule_item_disappear(g);
}
static void hyrule_fighter_anim(Fighter_GObj* g) {
    Fighter* f=g->user_data;
    HyruleFighterVars v=hyrule_fighter_get(f);
    Item* i=GET_ITEM(v.tornado);
    ftAnim_IsFramesRemaining(g); ++v.timer; hyrule_fighter_set(f,v);
    if (v.timer>60) {
        f->cur_pos.x=i->pos.x; f->cur_pos.z=0;
        Fighter_TakeDamage_8006CC7C(f,10.0f);
        f->dmg.kb_applied=f->co_attrs.gravity*f->dmg.x1830_percent+150.0f;
        f->dmg.x1848_kb_angle=90; f->dmg.facing_dir_1=f->facing_dir;
        f->dmg.x184c_damaged_hurtbox=0; f->dmg.x183C_applied=0;
        f->dmg.x1860_element=0; f->dmg.x1854_collpos=f->cur_pos;
        ftCo_8008DCE0(g,-1,0.0f);
    }
}
static void hyrule_fighter_phys(Fighter_GObj* g) {
    Fighter* f=g->user_data;
    HyruleFighterVars v=hyrule_fighter_get(f);
    Item* i=GET_ITEM(v.tornado);
    HSD_JObj* root=f->parts[ftParts_GetBoneIndex(f,0)].joint;
    double timer=(double)(float)v.timer;
    double radius=timer*0x1.999999999999ap-3;
    float angle=(float)timer*0.5f;
    root->translate.x=(float)((double)cosf(angle)*radius+(double)i->pos.x);
    root->translate.z=(float)(-radius*(double)sinf(angle));
    root->translate.y=(float)((double)(i->pos.y+6.0f)+timer*0x1.3333333333333p-2);
    ftPartSetRotY(f,0,(float)((double)ftPartGetRotZ(f,0)-timer*0x1.1df4722d4405fp-6));
    lb_8000B1CC(root,NULL,&f->cur_pos);
}
const ItemLogicTable* grAkHyruleItemLogic(void) {
    static ItemStateTable states[4]={
        {0,hyrule_appear_anim,hyrule_item_empty,hyrule_idle_coll},
        {1,hyrule_item_false,hyrule_move_phys,hyrule_move_coll},
        {2,hyrule_turn_anim,hyrule_item_empty,hyrule_idle_coll},
        {4,hyrule_disappear_anim,hyrule_item_empty,hyrule_item_false},
    };
    static const ItemLogicTable logic={.states=states,.spawned=hyrule_item_spawned,.destroyed=hyrule_item_destroyed};
    return &logic;
}
static void hyrule_empty(void) {}
static void hyrule_demo(s32 unused) {(void)unused;}
static bool hyrule_false(void) {return false;}
static lbColl_80008D30_arg1* hyrule_touch(int n) {(void)n;return NULL;}
static bool hyrule_shadow(Vec3*p,int n,HSD_JObj*j) {(void)p;(void)n;(void)j;return true;}
static bool hyrule_map_pred(Ground_GObj*g) {return g!=NULL;}
static void hyrule_map_empty(Ground_GObj*g) {(void)g;}
static void hyrule_map0_init(Ground_GObj*g) {Ground_StartMapAnim(g);}
static void hyrule_map1_init(Ground_GObj*g) {
    /* Same original GObj/JObj ABI anomaly as Metal's map2. */
    Ground_InitMapCollAndAnim(g);
}
static void hyrule_map1_proc(Ground_GObj*g) {Ground_UpdateMapColl(g);lb_800115F4();}
static void hyrule_map2_init(Ground_GObj*g) {
    HyruleGroundVars v={0};Ground_StartMapAnim(g);v.timer=HSD_Randi(1200)+1200;hyrule_ground_set(g,v);
}
static Item_GObj* hyrule_spawn(Ground_GObj* owner,Vec3 pos,float facing) {
    SpawnItem spawn={0}; Item_GObj* g;
    spawn.kind=It_Kind_Heiho;spawn.hold_kind=8;spawn.pos=spawn.prev_pos=pos;
    spawn.facing_dir=facing;spawn.x44_flag.x0.b0=true;spawn.x48_ground_or_air=0;
    g=Item_80268B5C(&spawn);
    if(g){HyruleItemVars v=hyrule_item_get(g);v.owner=owner;hyrule_item_set(g,v);}
    return g;
}
static void hyrule_map2_proc(Ground_GObj*g) {
    HyruleGroundVars v=hyrule_ground_get(g);
    Vec3 a,b,pos;float dx,dy,facing;
    if(v.tornado)return;
    --v.timer;hyrule_ground_set(g,v);
    if(v.timer!=0)return;
    lb_8000B1CC(Ground_801C3FA4(g,2),NULL,&a);
    lb_8000B1CC(Ground_801C3FA4(g,3),NULL,&b);
    dx=b.x-a.x;if(dx<0)dx=-dx;dy=b.y-a.y;if(dy<0)dy=-dy;
    pos.x=HSD_Randf()*dx+(a.x<b.x?a.x:b.x);
    pos.y=HSD_Randf()*dy+(a.y<b.y?a.y:b.y);pos.z=0;
    facing=HSD_Randi(2)==0?-1.0f:1.0f;
    v.tornado=hyrule_spawn(g,pos,facing);v.timer=HSD_Randi(1200)+1200;
    hyrule_ground_set(g,v);
}
static void hyrule_init(void) {
    int map;
    for(map=0;map<3;++map){
        StageCallbacks*cb=grExternalStageGetMapCallbacks(map,hyrule_callbacks,3);
        Ground_GObj*g;
        if(!cb)continue;
        g=Ground_GetStageGObj(map);grExternalStageObserveGroundResult(g);
        if(g)Ground_SetupStageCallbacks(g,cb);
    }
    Ground_801C39C0();Ground_801C3BB4();
}
StageData* grAkHyruleConfigure(const StageData* host) {
    static const StageCallbacks callbacks[3]={
        {hyrule_map0_init,hyrule_map_pred,hyrule_map_empty,hyrule_map_empty,{0}},
        {hyrule_map1_init,hyrule_map_pred,hyrule_map1_proc,hyrule_map_empty,{0xC0000000}},
        {hyrule_map2_init,hyrule_map_pred,hyrule_map2_proc,hyrule_map_empty,{0}},
    };
    if(!host)return NULL;
    hyrule_data=*host;memcpy(hyrule_callbacks,callbacks,sizeof callbacks);
    hyrule_data.callbacks=hyrule_callbacks;hyrule_data.on_init=hyrule_init;
    hyrule_data.on_demo_init=hyrule_demo;hyrule_data.on_load=hyrule_empty;
    hyrule_data.on_start=hyrule_empty;hyrule_data.callback4=hyrule_false;
    hyrule_data.on_touch_line=hyrule_touch;hyrule_data.on_check_shadow_render=hyrule_shadow;
    return &hyrule_data;
}
