/* Read-only catalog acceptance observations; MELEE_CATALOG_TRACE=1 only.
 * Counters are completed game work, not physical presentation timestamps.
 * Host-owned logging state deliberately does not enter rollback snapshots. */
#include "compat.h"
#include "pc/catalog_trace.h"
#include "pc/net.h"
#include "pc/pc.h"
#include <melee/ft/fighter.h>
#include <melee/ft/inlines.h>
#include <melee/pl/player.h>
#include <melee/gr/ground.h>
#include <melee/gr/stage.h>
#include <melee/gr/types.h>
#include <melee/gm/forward.h>
#include <melee/gm/gmcustomsettings.h>
#include <melee/mn/mnmain.h>
#include <melee/mn/mncustomsettings.h>
#include <sysdolphin/baselib/aobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_enabled = -1;
static int s_page = -1;
static unsigned s_revision;
static unsigned s_match;
static int s_asset = -1;
static int s_last_frame = -1;
static int s_menu_frame = -1;
static int s_animation_enabled = -1;
static int s_animation_frame = -1;

bool pc_catalog_trace_enabled(void)
{
    if (s_enabled < 0) {
        const char* value = getenv("MELEE_CATALOG_TRACE");
        s_enabled = value != NULL && strcmp(value, "1") == 0;
    }
    return s_enabled != 0;
}

void pc_catalog_trace_log(const char* format, ...)
{
    char line[2048];
    va_list args;
    if (!pc_catalog_trace_enabled() || pc_net_resim()) return;
    va_start(args, format);
    int n = vsnprintf(line, sizeof line, format, args);
    va_end(args);
    if (n < 0 || n >= (int) sizeof line) {
        pc_log_line("catalog-test: {\"event\":\"error\",\"reason\":\"trace overflow\"}");
        return;
    }
    pc_log_line("catalog-test: %s", line);
}

bool pc_catalog_trace_page_due(int page, unsigned revision)
{
    if (!pc_catalog_trace_enabled() || pc_net_resim()) return false;
    if (page == s_page && revision == s_revision) return false;
    s_page = page;
    s_revision = revision;
    return true;
}

void pc_catalog_trace_commit(int page, int slot, unsigned logical_id,
    int parent_asset, int resolved_asset, int load_id, bool random_stage,
    bool random_skin)
{
    if (!pc_catalog_trace_enabled() || pc_net_resim()) return;
    ++s_match;
    s_asset = resolved_asset;
    s_last_frame = -1;
    s_animation_frame = -1;
    pc_catalog_trace_log("{\"event\":\"commit\",\"frame\":%d,\"match\":%u,"
        "\"page\":%d,\"slot\":%d,\"logical_id\":%u,\"parent_asset\":%d,"
        "\"resolved_asset\":%d,\"load_id\":%d,\"random_slot_at_commit\":%s,\"random_skin\":%s}",
        pc_net_frame(), s_match, page, slot, logical_id, parent_asset,
        resolved_asset, load_id, random_stage ? "true" : "false",
        random_skin ? "true" : "false");
}

/* Never evaluate a matrix or animation here: observation must not advance or
 * dirty game state. Local transforms are not collision/world coordinates.
 * The tree scan is bounded even if a malformed stage forms a cycle. */
static void trace_stage_animation(int frame)
{
    if (s_animation_enabled < 0) {
        const char* value = getenv("MELEE_CATALOG_ANIM_TRACE");
        s_animation_enabled = value != NULL && strcmp(value, "1") == 0;
    }
    if (!s_animation_enabled ||
        (s_animation_frame >= 0 && frame - s_animation_frame < 30)) return;
    s_animation_frame = frame;
    unsigned visited = 0, emitted = 0;
    for (unsigned map = 0; map < 64; ++map) {
        const HSD_GObj* gobj = stage_info.map_gobjs[map];
        if (!gobj || gobj->obj_kind != HSD_GObj_JObjKind || !gobj->hsd_obj) continue;
        const HSD_JObj* pending[128];
        unsigned count = 1, node = 0;
        pending[0] = gobj->hsd_obj;
        while (count) {
            const HSD_JObj* joint = pending[--count];
            if (++visited > 8192 || count + (joint->next != NULL) +
                (joint->child != NULL) > 128) {
                pc_catalog_trace_log("{\"event\":\"error\",\"reason\":\"joint observation bound exceeded\"}");
                return;
            }
            const HSD_AObj* anim = joint->aobj;
            if (node == 0 || anim) {
                ++emitted;
                pc_catalog_trace_log("{\"event\":\"joint\",\"frame\":%d,\"match\":%u,"
                    "\"map\":%u,\"node\":%u,\"local_x\":%.6f,\"local_y\":%.6f,\"local_z\":%.6f,"
                    "\"rotate_x\":%.6f,\"rotate_y\":%.6f,\"rotate_z\":%.6f,\"joint_flags\":%u,"
                    "\"has_anim\":%s,\"anim_frame\":%.6f,\"anim_end\":%.6f,"
                    "\"anim_rewind\":%.6f,\"anim_rate\":%.6f,\"anim_flags\":%u}",
                    frame, s_match, map, node, (double) joint->translate.x,
                    (double) joint->translate.y, (double) joint->translate.z,
                    (double) joint->rotate.x, (double) joint->rotate.y,
                    (double) joint->rotate.z, joint->flags, anim ? "true" : "false",
                    anim ? (double) anim->curr_frame : 0.0,
                    anim ? (double) anim->end_frame : 0.0,
                    anim ? (double) anim->rewind_frame : 0.0,
                    anim ? (double) anim->framerate : 0.0, anim ? anim->flags : 0);
            }
            ++node;
            if (joint->next) pending[count++] = joint->next;
            if (joint->child) pending[count++] = joint->child;
        }
    }
    pc_catalog_trace_log("{\"event\":\"joint-scan\",\"frame\":%d,\"match\":%u,"
        "\"visited\":%u,\"emitted\":%u}", frame, s_match, visited, emitted);
}

void pc_catalog_trace_draw(int scene, uint32_t updates, uint32_t draws)
{
    if (!pc_catalog_trace_enabled() || pc_net_resim()) return;
    if (scene != GS_SSS) s_page = -1;
    if (scene == GS_MENU) {
        int frame = pc_net_frame();
        if (s_menu_frame < 0 || frame - s_menu_frame >= 5) {
            s_menu_frame = frame;
            pc_catalog_trace_log("{\"event\":\"settings\",\"frame\":%d,"
                "\"menu\":%d,\"hovered\":%u,\"entering\":%s,\"custom_open\":%s,\"animelee\":%s}",
                frame, mn_804A04F0.cur_menu, mn_804A04F0.hovered_selection,
                mn_804A04F0.entering_menu ? "true" : "false",
                mnCustomSettings_IsOpen() ? "true" : "false",
                gmCustomSettings_IsAnimeleeEnabled() ? "true" : "false");
        }
    } else {
        s_menu_frame = -1;
    }
    /* Scene identity is checked before touching any fighter/ground object:
     * their pointers can remain non-NULL after a fight has been torn down. */
    if (scene != GS_VS && scene != GS_TRAINING && scene != GS_SUDDEN_DEATH) return;
    int frame = pc_net_frame();
    if (s_last_frame >= 0 && frame - s_last_frame < 5) return;
    s_last_frame = frame;
    trace_stage_animation(frame);
    pc_catalog_trace_log("{\"event\":\"sample\",\"frame\":%d,\"match\":%u,"
        "\"scene\":%d,\"asset\":%d,\"active_custom_asset\":%d,"
        "\"runtime_stage_id\":%d,\"updates\":%u,\"draws\":%u}",
        frame, s_match, scene, s_asset, Stage_GetSelectedCustomSssSlot(),
        stage_info.grkind, updates, draws);
    for (int port = 0; port < 4; ++port) {
        HSD_GObj* gobj = Player_GetEntity(port);
        if (gobj == NULL || gobj->classifier != HSD_GOBJ_CLASS_FIGHTER) continue;
        const Fighter* fp = GET_FIGHTER(gobj);
        pc_catalog_trace_log("{\"event\":\"fighter\",\"frame\":%d,\"match\":%u,"
            "\"port\":%d,\"entity\":\"%p\",\"kind\":%d,\"motion\":%d,"
            "\"x\":%.6f,\"y\":%.6f,\"grounded\":%s,\"floor\":%d}",
            frame, s_match, port, (void*) fp, fp->kind, fp->motion_id,
            (double) fp->cur_pos.x, (double) fp->cur_pos.y,
            fp->ground_or_air == 0 ? "true" : "false", fp->coll_data.floor.index);
    }
}
