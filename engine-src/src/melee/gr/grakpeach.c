#include "graknative.h"
#include "grakstate.h"

#include "granime.h"
#include "grexternal.h"
#include "grmaterial.h"
#include "ground.h"
#include "grtseak.h"
#include "inlines.h"
#include <melee/it/inlines.h>
#include <melee/it/it_2725.h>
#include <melee/it/item.h>
#include <melee/it/itmaplib.h>
#include <melee/it/itzako.h>
#include <melee/lb/lb_00B0.h>
#include <melee/lb/lb_00F9.h>
#include <string.h>

/* Akaneia 1.0.1 GrOPc.dat exact stage (380 bytes) + bumper (508 bytes).
 * grFunction SHA256: e19b15eb17668f89643a0982d8e57db4a6dd15bcac5530142075a1ac556caac5.
 * itFunction SHA256: 6c8c1dc221ac44e57499148f5371b5eb090d5b01c3a054ceb6d0c36ba367be13.
 * Only exported StageData slots 1,3,5 replace the supplied host. All item
 * logic slots are zero except states, spawned, and dmg_dealt, as on console. */

typedef struct {
    HSD_JObj* anchor;
} PeachItemVars;
typedef struct {
    Item_GObj* bumper;
} PeachGroundVars;
_Static_assert(sizeof(PeachItemVars) <= sizeof(((Item*) 0)->xDD4_itemVar),
               "bumper state must fit the snapshotted item union");
_Static_assert(sizeof(PeachGroundVars) <= sizeof(((Ground*) 0)->u),
               "ground state must fit the snapshotted map union");

static StageData peach_data;
static StageCallbacks peach_callbacks[3];

u32 grAkPeachStateHash(u32 hash)
{
    Ground_GObj* map = Ground_GetMapGObj(2);
    hash = grAkHashMap(hash, map);
    if (map) {
        PeachGroundVars ground;
        memcpy(&ground, &GET_GROUND(map)->u, sizeof ground);
        hash = grAkHashWord(hash, ground.bumper != NULL);
        if (ground.bumper) {
            Item* item = GET_ITEM(ground.bumper);
            PeachItemVars vars;
            memcpy(&vars, &item->xDD4_itemVar, sizeof vars);
            hash = grAkHashWord(hash, item->kind);
            hash = grAkHashWord(hash, item->msid);
            hash = grAkHashVec(hash, &item->pos);
            hash = grAkHashWord(hash, vars.anchor != NULL);
            if (vars.anchor) hash = grAkHashVec(hash, &vars.anchor->translate);
        }
    }
    return hash;
}

static void peach_item_idle(Item_GObj* gobj)
{
    it_802762BC(GET_ITEM(gobj));
    Item_80268E5C(gobj, 0, 2);
}
static void peach_item_spawned(Item_GObj* gobj)
{
    peach_item_idle(gobj);
}
static bool peach_item_hit(Item_GObj* gobj)
{
    /* Exact existing console bridge for mexPlayStageSfx(0). */
    grExternalStageNativePlaySfx(0);
    Item_80268E5C(gobj, 1, 2);
    return false;
}
static bool peach_item_false(Item_GObj* gobj)
{
    (void) gobj;
    return false;
}
static void peach_item_follow(Item_GObj* gobj)
{
    Item* item = GET_ITEM(gobj);
    PeachItemVars vars;
    memcpy(&vars, &item->xDD4_itemVar, sizeof(vars));
    if (vars.anchor != NULL) {
        lb_8000B1CC(vars.anchor, NULL, &item->pos);
    }
}
static bool peach_item_rebound_anim(Item_GObj* gobj)
{
    if (!it_80272C6C(gobj)) {
        peach_item_idle(gobj);
    }
    return false;
}

const ItemLogicTable* grAkPeachItemLogic(void)
{
    static ItemStateTable states[2] = {
        { 0, peach_item_false, peach_item_follow, peach_item_false },
        { 1, peach_item_rebound_anim, peach_item_follow, peach_item_false },
    };
    static const ItemLogicTable logic = {
        .states = states,
        .spawned = peach_item_spawned,
        .dmg_dealt = peach_item_hit,
    };
    return &logic;
}

static void peach_map1_init(Ground_GObj* gobj)
{
    Ground* ground = GET_GROUND(gobj);
    Ground_StartMapAnim(gobj);
    ground->x11_flags.b012 = 2;
    grMaterial_801C8858(GET_JOBJ(gobj), 0x28000000);
}
static void peach_map2_init(Ground_GObj* gobj)
{
    Ground* ground = GET_GROUND(gobj);
    PeachGroundVars ground_vars;
    PeachItemVars item_vars;
    Ground_InitMapCollAndAnim(gobj);
    item_vars.anchor = Ground_801C3FA4(gobj, 7);
    ground_vars.bumper = it_8027B5B0(It_Kind_Heiho, NULL,
                                   item_vars.anchor, NULL, true);
    if (ground_vars.bumper != NULL) {
        /* Console it_8027B5B0 stores this JObj for all custom stage items.
         * The native retail helper retains a 32-bit generic zako word;
         * install the typed native pointer after that helper finishes. */
        memcpy(&GET_ITEM(ground_vars.bumper)->xDD4_itemVar, &item_vars,
               sizeof(item_vars));
    }
    memcpy(&ground->u, &ground_vars, sizeof(ground_vars));
}
static void peach_map2_proc(Ground_GObj* gobj)
{
    Ground_UpdateMapColl(gobj);
    lb_800115F4();
}
static void peach_load(void) {}
static void peach_init(void)
{
    int map;
    for (map = 0; map < 3; ++map) {
        StageCallbacks* callbacks = grExternalStageGetMapCallbacks(
            map, peach_callbacks, 3);
        if (callbacks == NULL) {
            continue;
        }
        Ground_GObj* gobj = Ground_GetStageGObj(map);
        grExternalStageObserveGroundResult(gobj);
        if (gobj != NULL) {
            Ground_SetupStageCallbacks(gobj, callbacks);
        }
    }
    Ground_801C39C0();
    Ground_801C3BB4();
}

StageData* grAkPeachConfigure(const StageData* host)
{
    int map;
    if (host == NULL) {
        return NULL;
    }
    peach_data = *host;
    for (map = 0; map < 3; ++map) {
        peach_callbacks[map] = grTSk_StageData.callbacks[map];
        peach_callbacks[map].x10.flags = 0;
    }
    peach_callbacks[1].on_init = peach_map1_init;
    peach_callbacks[2].on_init = peach_map2_init;
    peach_callbacks[2].gobj_proc = peach_map2_proc;
    peach_data.callbacks = peach_callbacks;
    peach_data.on_init = peach_init;
    peach_data.on_load = peach_load;
    return &peach_data;
}
