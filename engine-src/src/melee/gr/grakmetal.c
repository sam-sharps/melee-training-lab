#include "graknative.h"

#include "granime.h"
#include "grexternal.h"
#include "grmaterial.h"
#include "ground.h"
#include "inlines.h"
#include <melee/lb/lb_00F9.h>

/* Akaneia 1.0.1 GrOMc.dat grFunction, 488 bytes.
 * Module SHA256: 9cb84c2b4c4facf38c32f7ee03a8c38af194e95ac23a37cbe028d122c21cf051.
 * Native translation of its exact exported lifecycle and three map rows.
 * See full-catalog-2026-10-28/modules for offset/relocation evidence. */

static StageData metal_data;
static StageCallbacks metal_callbacks[3];

static void metal_empty(void) {}
static void metal_demo(s32 unused) { (void) unused; }
static bool metal_false(void) { return false; }
static lbColl_80008D30_arg1* metal_touch(int unused)
{
    (void) unused;
    return NULL;
}
static bool metal_shadow(Vec3* position, int index, HSD_JObj* joint)
{
    (void) position;
    (void) index;
    (void) joint;
    return true;
}
static void metal_map_empty(Ground_GObj* gobj) { (void) gobj; }
static bool metal_map_predicate(Ground_GObj* gobj)
{
    /* The original bare blr retains its non-null argument in r3. */
    return gobj != NULL;
}
static void metal_map0_init(Ground_GObj* gobj)
{
    Ground_StartMapAnim(gobj);
}
static void metal_map1_init(Ground_GObj* gobj)
{
    Ground* ground = GET_GROUND(gobj);
    Ground_StartMapAnim(gobj);
    ground->x10_flags.b2 = false;
    grMaterial_801C8858(GET_JOBJ(gobj), 0x28000000);
    ground->x11_flags.b012 = 2;
}
static void metal_map1_proc(Ground_GObj* gobj)
{
    Ground_UpdateMapColl(gobj);
}
static void metal_map2_init(Ground_GObj* gobj)
{
    /* Original +0x18c passes a GObj where retail Ground_InitMapColl expects
     * a JObj. Resolve the native model explicitly instead of carrying that
     * incompatible console pointer call into the host process. */
    Ground_InitMapCollAndAnim(gobj);
}
static void metal_map2_proc(Ground_GObj* gobj)
{
    Ground_UpdateMapColl(gobj);
    lb_800115F4();
}
static void metal_init(void)
{
    int map;
    for (map = 0; map < 3; ++map) {
        StageCallbacks* callbacks = grExternalStageGetMapCallbacks(
            map, metal_callbacks, 3);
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

StageData* grAkMetalConfigure(const StageData* host)
{
    static const StageCallbacks callbacks[3] = {
        { metal_map0_init, metal_map_predicate, metal_map_empty,
          metal_map_empty, { 0 } },
        { metal_map1_init, metal_map_predicate, metal_map1_proc,
          metal_map_empty, { 0 } },
        { metal_map2_init, metal_map_predicate, metal_map2_proc,
          metal_map_empty, { 0xC0000000 } },
    };
    int map;
    if (host == NULL) {
        return NULL;
    }
    metal_data = *host;
    for (map = 0; map < 3; ++map) {
        metal_callbacks[map] = callbacks[map];
    }
    metal_data.callbacks = metal_callbacks;
    metal_data.on_init = metal_init;
    metal_data.on_demo_init = metal_demo;
    metal_data.on_load = metal_empty;
    metal_data.on_start = metal_empty;
    metal_data.callback4 = metal_false;
    metal_data.on_touch_line = metal_touch;
    metal_data.on_check_shadow_render = metal_shadow;
    return &metal_data;
}
