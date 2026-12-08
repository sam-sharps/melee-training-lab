#include "mnstagesel.h"

#include <placeholder.h>

#include "forward.h"
#include "inlines.h"
#include "mnmain.h"
#include "mncustomstagecatalog.h"
#include "mncustommusic.h"
#include "mnstagepreview.h"
#include <melee/gr/grcustomeditcard.h>
#include <melee/gr/grcustommusic.h>
#include <melee/gr/grcustommenudraw.h>
#include <melee/gr/grcustommenunative.h>
#include <melee/gr/grcustomhelp.h>
#include <melee/gr/grcustomtest.h>
#include <melee/gr/grexternal.h>
#include <stdio.h>
#include <string.h>
#include <melee/gm/gmcustomsettings.h>
#include <melee/gm/gm_unsplit.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/lb/lb_00B0.h>
#include <melee/lb/lb_013B.h>
#include <melee/lb/lbarchive.h>
#include <melee/lb/lbaudio_ax.h>
#include <melee/lb/lbdvd.h>
#include <melee/lb/lblanguage.h>
#include <melee/lb/types.h>
#include <sysdolphin/baselib/cobj.h> // IWYU pragma: keep
#include <sysdolphin/baselib/controller.h>
#include <sysdolphin/baselib/cobj.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/fog.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/gobjobject.h>
#include <sysdolphin/baselib/gobjplink.h>
#include <sysdolphin/baselib/gobjproc.h>
#include <sysdolphin/baselib/gobjuserdata.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/lobj.h>
#include <sysdolphin/baselib/memory.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/random.h>
#include <sysdolphin/baselib/sislib.h>
#include <sysdolphin/baselib/state.h>
#include <sysdolphin/baselib/tobj.h>
#include <melee/gr/grcustomeditui.h>
#include <melee/gr/grcustommeta.h>
#include <melee/gr/stage.h>
#include <melee/gm/gm_1601.h>
#include <melee/gm/gm_unsplit.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/types.h>
#include <melee/lb/lb_00B0.h>
#include <melee/lb/lb_00F9.h>
#include <melee/lb/lbarchive.h>
#include <melee/lb/lbaudio_ax.h>
#include <melee/lb/lbdvd.h>
#include <melee/lb/lblanguage.h>
#include <melee/lb/types.h>
#include <melee/mn/inlines.h>
#include <melee/mn/mnmain.h>
#include <melee/mn/mnstagesw.h>


#define MAX_ITER 100000
#define NUM_STAGES 29

static struct StageListInfo {
    /* +00 */ HSD_JObj* x0;
    /* +04 */ int x4;
    /* +08 */ u8 x8;
    /* +09 */ u8 x9;
    /* +0A */ u8 xA;
    /* +0B */ u8 stkind;
    /* +0C */ f32 xC;
    /* +10 */ f32 x10;
    /* +14 */ f32 x14;
    /* +18 */ f32 x18;
} mnStageSel_803F06D0[30] = {
    { 0, 0, 0x2, 0x00, 0x00, 0x04, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x01, 0x0C, 0x0B, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x02, 0x01, 0x05, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x03, 0x0D, 0x0C, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x04, 0x02, 0x0D, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x05, 0x0E, 0x0E, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x08, 0x04, 0x08, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x09, 0x10, 0x10, 2.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x0A, 0x05, 0x02, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x0B, 0x11, 0x11, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x0C, 0x06, 0x07, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x0D, 0x12, 0x16, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x06, 0x03, 0x06, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x07, 0x0F, 0x0F, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x12, 0x09, 0x09, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x13, 0x15, 0x12, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x10, 0x08, 0x0A, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x11, 0x14, 0x18, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x0E, 0x07, 0x03, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x0F, 0x13, 0x17, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x14, 0x0B, 0x13, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x15, 0x16, 0x14, 3.1F, 2.7F, 1.0F, 1.0F },
    { 0, 0, 0x2, 0x16, 0x0A, 0x19, 3.1F, 2.9F, 1.0F, 1.1F },
    { 0, 0, 0x2, 0x17, 0x17, 0x1B, 3.1F, 2.9F, 1.0F, 1.1F },
    { 0, 0, 0x2, 0x18, 0x18, 0x1F, 2.9F, 2.1F, 0.8F, 0.8F },
    { 0, 0, 0x2, 0x19, 0x19, 0x20, 2.9F, 2.1F, 0.8F, 0.8F },
    { 0, 0, 0x2, 0x1A, 0x1A, 0x1C, 2.9F, 2.1F, 0.8F, 0.8F },
    { 0, 0, 0x2, 0x1B, 0x1B, 0x1D, 2.9F, 2.1F, 0.8F, 0.8F },
    { 0, 0, 0x2, 0x1C, 0x1C, 0x1E, 2.9F, 2.1F, 0.8F, 0.8F },
    { 0, 0, 0x2, 0x1D, 0x00, 0x00, 3.6F, 2.7F, 1.2F, 1.0F },
};
ASSERT_SIZE(mnStageSel_803F06D0[0], 0x1C);


static s8 mnStageSel_804D50A0 = -1;

static SSSData* mnStageSel_State;
static HSD_Archive* mnStageSel_804D6C94;
static MnSelectStageModels* sss_models;
static HSD_GObj* mnStageSel_804D6C9C;
static u32 mnStageSel_804D6CA0;
static u32 mnStageSel_804D6CA4;
static s32 mnStageSel_804D6CA8;
static s8 mnStageSel_804D6CAC;
static s8 mnStageSel_804D6CAD;
static u8 mnStageSel_804D6CAE;
static u8 mnStageSel_804D6CAF;

struct StageSelUserData {
    u16 x0;
    u16 x2;
    int x4;
};

/// @todo .sdata2 order hack
#ifdef MUST_MATCH
static void order_sdata2(void)
{
    (void) S32_TO_F32;
}
#endif

#ifdef TARGET_PC
#include "pc/net.h"
#include "pc/net_lan.h"
#include "pc/net_rank_session.h"
#include <sysdolphin/baselib/sislib.h>
#include "pc/pc.h"
#include "pc/catalog_trace.h"
#include <stdlib.h>

#if MELEE_STAGE_BUILDER_MOD
static void grCustomStageSssTrace(const Vec3* cursor);
#endif

/* Read-only diagnostics for controller-driven stage-selection tests. */
static unsigned sss_trace_frame;
static void traceStageCursor(const Vec3* cursor)
{
#if MELEE_STAGE_BUILDER_MOD
    grCustomStageSssTrace(cursor);
#endif
    const char* enabled = getenv("MELEE_SSS_TRACE");
    if (!enabled || enabled[0] != '1') return;
    /* Icons begin at their off-screen animation origins. Report their target
     * geometry only after the ordinary entrance animation has settled. */
    if (sss_trace_frame == 120) {
        for (int i = 0; i < 30; ++i) {
            if (mnStageSel_803F06D0[i].x8 != 0 && mnStageSel_803F06D0[i].x0) {
                Vec3 center;
                lb_8000B1CC(mnStageSel_803F06D0[i].x0, NULL, &center);
                pc_log_line("sss: target cell=%d stage=%d enabled=%u x=%.3f y=%.3f halfw=%.3f halfh=%.3f",
                    i, mnStageSel_803F06D0[i].stkind, mnStageSel_803F06D0[i].x8,
                    (double) center.x, (double) center.y,
                    (double) mnStageSel_803F06D0[i].xC,
                    (double) mnStageSel_803F06D0[i].x10);
            }
        }
    }
    if ((sss_trace_frame++ % 5) == 0)
        pc_log_line("sss: cursor x=%.3f y=%.3f cell=%u", (double) cursor->x,
                    (double) cursor->y, mnStageSel_804D6CAE);
}

/* A compact ranked list uses synchronized pads and makes both bans visible.
 * It does not depend on the archive's cursor geometry. */
static HSD_Text* rank_text;
static int rank_lines[7], rank_cursor, rank_axis;
static const unsigned rank_stages[] = {2, 3, 8, 28, 31, 32};
static const char* rank_names[] = {"FOUNTAIN OF DREAMS", "POKEMON STADIUM",
    "YOSHI'S STORY", "DREAM LAND", "BATTLEFIELD", "FINAL DESTINATION"};
static void rankStageDraw(void)
{
    int port = pc_rank_session_stage_port();
    HSD_SisLib_803A70A0(rank_text, rank_lines[0], "P%d %s", port + 1,
                       pc_rank_session_stage_prompt());
    for (int i = 0; i < 6; i++) {
        HSD_SisLib_803A70A0(rank_text, rank_lines[i + 1], "%s %s %s",
            i == rank_cursor ? ">" : " ", rank_names[i],
            pc_rank_session_stage_available(rank_stages[i]) ? "" : "(BANNED)");
    }
}
static void rankStageCreate(void)
{
    HSD_SisLib_803A62A0(0, lbLang_IsSavedLanguageUS() ? "SdMenu.usd" : "SdMenu.dat",
                       "SIS_MenuData");
    HSD_SisLib_803A611C(0, NULL, 9, 0xD, 0, 0xE, 0, 0x13);
    rank_text = HSD_SisLib_803A6754(0, 0);
    rank_text->default_kerning = 1;
    rank_cursor = rank_axis = 0;
    for (int i = 0; i < 7; i++) {
        rank_lines[i] = HSD_SisLib_803A6B98(rank_text, 50.0f, 100.0f + i * 40.0f, " ");
        HSD_SisLib_803A7548(rank_text, rank_lines[i], 0.55f, 0.55f);
    }
    rankStageDraw();
}
static void rankStageFrame(void)
{
    int port = pc_rank_session_stage_port();
    if (port < 0) return;
    HSD_PadStatus* pad = &HSD_PadCopyStatus[port];
    int axis = pad->stickY > 30 ? -1 : pad->stickY < -30 ? 1 : 0;
    int move = (pad->trigger & 8) ? -1 : (pad->trigger & 4) ? 1 :
               axis != rank_axis ? axis : 0;
    rank_axis = axis;
    if (move) rank_cursor = (rank_cursor + move + 6) % 6;
    if (pad->trigger & 0x200) {
        pc_rank_session_abort("ranked stage selection cancelled");
        gm_801A4B60();
        return;
    }
    if (pad->trigger & 0x1100) {
        if (!pc_rank_session_choose_stage(port, rank_stages[rank_cursor])) {
            lbAudioAx_80024030(3);
        } else if (pc_rank_session_stage()) {
            mnStageSel_State->vs.start.rules.stkind = pc_rank_session_stage();
            mnStageSel_804D6CAF = 2;
            gm_801A4B60();
            return;
        }
    }
    rankStageDraw();
}

/* Online: each player picks a stage on their own port (the SSS otherwise
 * merges every port into one cursor), picks are exchanged over the reliable
 * channel, and the stage is one of the two chosen by a coin flip from the
 * shared seed, so both peers agree without another message. Values are
 * table indices (mnStageSel_803F06D0), 30 = random. */
#define NET_MSG_STAGE_PICK 0x20
static int net_local_pick = -1;
static int net_remote_pick = -1;

static bool netStageSel_Active(void)
{
    /* Direct sessions use the ordinary shared cursor, confirmation and RNG.
     * Lobby/ranked sessions retain their existing online selection flow. */
    return pc_net_active() && !pc_net_shared_menus();
}

static void netStageSel_Reset(void)
{
    net_local_pick = net_remote_pick = -1;
}

static void netStageSel_Poll(void)
{
    u8 type;
    u8 buf[4];
    while (pc_net_recv_reliable(&type, buf, sizeof buf) >= 0) {
        if (type == NET_MSG_STAGE_PICK) {
            net_remote_pick = buf[0];
            pc_log_line("sss: opponent picked %d", net_remote_pick);
        }
    }
}

static void netStageSel_SendPick(int idx)
{
    u8 b = (u8) idx;
    net_local_pick = idx;
    pc_net_send_reliable(NET_MSG_STAGE_PICK, &b, 1);
    pc_log_line("sss: we picked %d", idx);
}

/* Both peers have picked: order the picks by port so the expression is the
 * same on both sides, then let the shared seed flip the coin. */
static u32 netStageSel_Mix(void)
{
    int local = pc_net_local_player();
    int p0 = local == 0 ? net_local_pick : net_remote_pick;
    int p1 = local == 0 ? net_remote_pick : net_local_pick;
    if (p0 < 0 || p1 < 0) {
        return pc_net_seed() * 2654435761u + (u32) mnStageSel_804D6CAE;
    }
    return pc_net_seed() * 2654435761u + (u32) (p0 * 31 + p1);
}

static int netStageSel_Resolve(void)
{
    int local = pc_net_local_player();
    int p0 = local == 0 ? net_local_pick : net_remote_pick;
    int p1 = local == 0 ? net_remote_pick : net_local_pick;
    int pick = (netStageSel_Mix() >> 16) & 1 ? p1 : p0;
    pc_log_line("sss: picks P1=%d P2=%d -> %d", p0, p1, pick);
    return pick;
}

/* "Random" online: the offline roll uses the live RNG and a per-machine
 * cooldown table, neither of which is in sync at this point (the peer's
 * pick lands on a different frame on each side). Draw from the seed
 * instead, over the stages the synced random-stage switches allow. */
static int netStageSel_Random(void)
{
    int allowed[NUM_STAGES];
    int n = 0;
    /* NUM_STAGES is 29 and the table holds 30: the last entry is the RANDOM
     * button, not a stage (StageListInfo table above, stkind 0). The bound
     * already excludes it; the stkind test says so out loud, because a
     * stkind of 0 starts a match with no stage that falls straight through
     * to the results screen, in sync, with nothing logged. */
    for (int i = 0; i < NUM_STAGES; i++) {
        if (mnStageSel_803F06D0[i].stkind != 0 &&
            (u8) gm_80164330(mnStageSel_803F06D0[i].xA)) {
            allowed[n++] = i;
        }
    }
    if (n == 0) {
        return 0;
    }
    u32 r = netStageSel_Mix() * 22695477u + 1u;
    return allowed[(r >> 8) % (u32) n];
}
#endif


#if MELEE_STAGE_BUILDER_MOD
#define GR_CUSTOM_SSS_SLOT_COUNT 30
#define GR_CUSTOM_SSS_STAGE_SLOT_COUNT 29
#define GR_CUSTOM_SSS_PAGE_COUNT 3
#define GR_CUSTOM_SSS_LOGICAL_PAGE_COUNT (MN_CUSTOM_CATALOG_CAPACITY + MN_CUSTOM_FOLDER_COUNT)
#define GR_CUSTOM_SSS_DISPLAY_ENTRY_COUNT                                   \
    (GR_CUSTOM_SSS_SLOT_COUNT * GR_CUSTOM_SSS_PAGE_COUNT)
#define GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT                                   \
    (GR_CUSTOM_SSS_STAGE_SLOT_COUNT * GR_CUSTOM_SSS_PAGE_COUNT)
#define GR_CUSTOM_SSS_NAME_LENGTH 24
#define GR_CUSTOM_SSS_ICON_LENGTH 10
#define GR_CUSTOM_SSS_ICON_COLOR_LENGTH 4
#define GR_CUSTOM_SSS_GRAPHIC_STYLE_COUNT 6
#define GR_CUSTOM_SSS_THUMBNAIL_WIDTH 64
#define GR_CUSTOM_SSS_THUMBNAIL_HEIGHT 56
#define GR_CUSTOM_SSS_THUMBNAIL_DATA_SIZE                                    \
    (GR_CUSTOM_SSS_THUMBNAIL_WIDTH * GR_CUSTOM_SSS_THUMBNAIL_HEIGHT / 2)
#define GR_CUSTOM_SSS_THUMBNAIL_NAME_Y_OFFSET 68.0F
#define GR_CUSTOM_SSS_SELECTED_NAME_X 28.0F
#define GR_CUSTOM_SSS_SELECTED_NAME_Y 0.0F
#define GR_CUSTOM_SSS_SELECTED_NAME_WIDTH 584.0F
#define GR_CUSTOM_SSS_SELECTED_NAME_HEIGHT 36.0F
#define GR_CUSTOM_SSS_SELECTED_NAME_SCALE 0.52F
#define GR_CUSTOM_SSS_NO_META_STAGE_INDEX GR_CUSTOM_META_NO_INDEX
#define GR_CUSTOM_SSS_ROUTE_LEGACY_CUSTOM 0
#define GR_CUSTOM_SSS_ROUTE_CUSTOM 1
#define GR_CUSTOM_SSS_ROUTE_ORIGINAL 2
#define GR_CUSTOM_SSS_ROUTE_RANDOM 3
#define GR_CUSTOM_SSS_ROUTE_EXTERNAL 4
#define GR_CUSTOM_SSS_RANDOM_STAGE_COUNT MN_STAGE_SWITCH_ENTRY_COUNT
#define GR_CUSTOM_RANDOM_MENU_LABEL_BUFFER_SIZE 0x80
#define GR_CUSTOM_SSS_MANAGE_TEXT_COUNT 12
#define GR_CUSTOM_SSS_MUSIC_VISIBLE_ROWS 5
#define GR_CUSTOM_SSS_MUSIC_TEXT_COUNT 13
#define GR_CUSTOM_SSS_GRID_CAPACITY MN_CUSTOM_CATALOG_CAPACITY
#define GR_CUSTOM_SSS_CATALOG_RANDOM_SLOT 254
#define GR_CUSTOM_SSS_CATALOG_NO_SLOT 255
static f32 grCustomStageSssGridHalfWidth = 3.30F;
static f32 grCustomStageSssGridHalfHeight = 2.50F;
#define GR_CUSTOM_SSS_GRID_HALF_WIDTH grCustomStageSssGridHalfWidth
#define GR_CUSTOM_SSS_GRID_HALF_HEIGHT grCustomStageSssGridHalfHeight

extern u8 grCustomStagePreviewFlags[4];
extern GameSceneInfo* gm_804D6720;

u8 grCustomStageSssVisibleBySlot[GR_CUSTOM_SSS_DISPLAY_ENTRY_COUNT] = {
    0xFF,
};
char grCustomStageSssNameBySlot[GR_CUSTOM_SSS_DISPLAY_ENTRY_COUNT]
                               [GR_CUSTOM_SSS_NAME_LENGTH] = { { 0 } };
char grCustomStageSssIconBySlot[GR_CUSTOM_SSS_DISPLAY_ENTRY_COUNT]
                               [GR_CUSTOM_SSS_ICON_LENGTH] = { { 0 } };
u8 grCustomStageSssIconColorBySlot[GR_CUSTOM_SSS_DISPLAY_ENTRY_COUNT]
                                  [GR_CUSTOM_SSS_ICON_COLOR_LENGTH] = { { 0 } };
u8 grCustomStageSssIconStyleBySlot[GR_CUSTOM_SSS_DISPLAY_ENTRY_COUNT] = { 0 };
u8 grCustomStageSssThumbnailPresentBySlot[GR_CUSTOM_SSS_DISPLAY_ENTRY_COUNT]
    ATTRIBUTE_ALIGN(32) = { 0 };
u8 grCustomStageSssThumbnailCmprBySlot[GR_CUSTOM_SSS_DISPLAY_ENTRY_COUNT]
                                    [GR_CUSTOM_SSS_THUMBNAIL_DATA_SIZE]
    ATTRIBUTE_ALIGN(32) = { { 0 } };
u16 grCustomStageMetaStageIndexBySssSlot
    [GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT] = {
        GR_CUSTOM_SSS_NO_META_STAGE_INDEX,
    };
u8 grCustomStageSssRouteKindBySlot[GR_CUSTOM_SSS_DISPLAY_ENTRY_COUNT] = {
    0xFF,
};
u8 grCustomStageExternalKindBySssSlot[GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT] = {
    0,
};
u8 grCustomStageLoadIdByPackageEntry[GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT] = {
    0xFF,
};
u8 grCustomStageRandomEnabledByPackageEntry
    [GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT] = { 0 };
u8 grCustomStageRandomReadyByPackageEntry
    [GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT] = { 0 };
u8 grCustomStageSssTemplateByPackageEntry[GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT] = { 0 };
u8 grCustomStageSssFolderByPackageEntry[GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT] = { 0 };
/* Immutable asset route used when duplicating an original stage. */
u16 grCustomStageSssDuplicateAssetByPackageEntry[GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT] = {
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
};
/* A skin is a hidden, independently routed asset of a visible stage. The
 * catalog owns only the parent, so order, random weight and saved preferences
 * remain properties of one logical stage. No associations exist by default. */
u16 grCustomStageSkinParentByPackageEntry[GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT] = {
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
};
/* Explicit presentation themes; independent skins use zero. */
#define GR_CUSTOM_SKIN_THEME_ANIMELEE 1
u8 grCustomStageSkinThemeByPackageEntry[GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT] = { 0xFF };
u32 grCustomStageSkinRandomKeyByPackageEntry[GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT] = { 0 };
static u32 grCustomStageSssThemeRevision = ~0U;
#define GR_CUSTOM_SSS_RANDOM_SKIN 0xFF
static int grCustomStageSssResolvedSkinParent = -1;
static int grCustomStageSssResolvedSkinAsset = -1;
static u16 grCustomStageSssSkinNoticeFrames;
static const char* grCustomStageSssSkinNotice;
/* Session choices survive SSS teardown. Random is a presentation choice, never
 * a package asset. The builder initializes all entries to the Random sentinel. */
volatile u8 grCustomStageSssSkinIndexByAsset[GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT] = { 0xFF };
u32 grCustomStageSssStageIdByPackageEntry[GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT] = { 0 };
u16 grCustomStageSssPackageVersionByPackageEntry[GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT] = { 0 };
u8 grCustomStageSssPackageSha1ByPackageEntry[GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT]
    [GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE] = { { 0 } };
volatile u32 grCustomStageSelectedLogicalStageId = 0;
u8 grCustomStageSssLogicalSlotsPerPage = GR_CUSTOM_SSS_GRID_CAPACITY;
u8 grCustomStageSssGridColumns = 6;
/* One screen per folder. Grow the grid only for unusually large copy libraries;
 * immutable asset slots and retail's random/empty sentinels are unrelated. */
f32 grCustomStageSssGridWorldCenterBySlot[GR_CUSTOM_SSS_GRID_CAPACITY][2];
static s8 grCustomStageSssHelpController = -1;
static u8 grCustomStageSssHelpVisible;
static GrCustomHelpState grCustomStageSssHelp;
/* The overlay owns this model; only its animated retail title texture is drawn.
 * Keeping the texture flat preserves the dense grid and CRT title-safe bounds. */
static HSD_JObj* grCustomStageSssRetailNameModel;
static HSD_TObj* grCustomStageSssRetailNameTexture;
static int grCustomStageSssRetailNameFrame = -1;
static bool grCustomStageSssRetailNameDrawn;
static u8 grCustomStageSssRandomStickHeld[4];

volatile u32 grCustomStageSssGrabbedStageId;
volatile u16 grCustomStageSssGrabIndex;
volatile u16 grCustomStageSssRandomPoolCount;
volatile u8 grCustomStageSssCatalogRandomEnabled[MN_CUSTOM_CATALOG_CAPACITY];
static u8 grCustomStageSssOrganizerPending;
static u32 grCustomStageSssControlsStamp = 0xFFFFFFFF;
static HSD_Text* grCustomStageSssControlTexts[6];
static s32 grCustomStageSssControlEntries[6];
static HSD_Text* grCustomStageSssRandomBadgeTexts[GR_CUSTOM_SSS_GRID_CAPACITY];
static s32 grCustomStageSssRandomBadgeEntries[GR_CUSTOM_SSS_GRID_CAPACITY];
static void grCustomStageSssUpdateControls(void);
static bool grCustomStageSssOrganizerTick(void);
static bool grCustomStageSssBeginGrab(int controller);
static void grCustomStageSssCatalogInit(void);
static u32 grCustomStageRandomMenuRevision;
static u8 grCustomStageRandomMenuStatus;
static u32 grCustomStageRandomMenuExitIntent;
static HSD_Text* grCustomStageRandomMenuStatusText;
static s32 grCustomStageRandomMenuStatusEntry;
static void grCustomStageRandomMenuUpdateStatus(void);

enum { SSS_RANDOM_NONE, SSS_RANDOM_PLAY, SSS_RANDOM_EDIT,
       SSS_RANDOM_BACK, SSS_RANDOM_MAIN_MENU, SSS_RANDOM_MANAGE };
static u8 grCustomStageSssRandomIntent;
static u32 grCustomStageSssRandomTarget;
static s8 grCustomStageSssRandomController;
static bool grCustomStageSssRandomSound;
static u8 grCustomStageSssRandomManageAction;
static bool grCustomStageSssManageActivate(int index, int controller);
static bool grCustomStageSssBeginRandomFlush(int intent, u32 target,
                                           int controller, bool sound);
static bool grCustomStageSssRandomFlushTick(void);
static int grCustomStageSssTriggerController(u32 mask);

volatile u8 grCustomStageSssManageState = 0;
volatile u8 grCustomStageSssManageAction = 0;
volatile s8 grCustomStageSssManageController = -1;
volatile u32 grCustomStageSssManageSelectionId = 0;
volatile u16 grCustomStageSssCatalogCount = 0;
volatile u8 grCustomStageSssCatalogStatus = 0;
volatile s32 grCustomStageSssCatalogResult = 0;
volatile u32 grCustomStageSssCatalogRevision = 0;
volatile u8 grCustomStageSssOrderSavePending = 0;
volatile u8 grCustomStageSssOrderSaveBusy = 0;
volatile u32 grCustomStageSssOrderSaveCount = 0;
volatile u32 grCustomStageSssCatalogId[MN_CUSTOM_CATALOG_CAPACITY];
volatile u16 grCustomStageSssCatalogAsset[MN_CUSTOM_CATALOG_CAPACITY];
volatile u8 grCustomStageSssCatalogFolder[MN_CUSTOM_CATALOG_CAPACITY];
volatile u8 grCustomStageSssCatalogPage[MN_CUSTOM_CATALOG_CAPACITY];
volatile u8 grCustomStageSssCatalogSlot[MN_CUSTOM_CATALOG_CAPACITY];
static bool grCustomStageSssCatalogActive;
volatile u8 grCustomStageSssPresentationReady;
volatile u8 grCustomStageSssRenameCursor;
volatile u8 grCustomStageSssRenameLength;
volatile char grCustomStageSssRenameDraft[GR_CUSTOM_EDIT_NAME_LENGTH];
static bool grCustomStageSssRenameLower;
static HSD_Text* grCustomStageSssRenameTexts[12];
static s32 grCustomStageSssRenameEntries[47];
static void grCustomStageSssRenameDispose(void);
static void grCustomStageSssRenameOpen(void);
static bool grCustomStageSssRenameTick(void);
static bool grCustomStageSelectedTemplateProtected;
static bool grCustomStageSssManageWaitRelease;
static s32 grCustomStageSssManageTextContext = -1;
static HSD_Text* grCustomStageSssManageTexts[GR_CUSTOM_SSS_MANAGE_TEXT_COUNT];
static s32 grCustomStageSssManageEntries[GR_CUSTOM_SSS_MANAGE_TEXT_COUNT];
static u16 grCustomStageSssManageRepeat;
static s8 grCustomStageSssManageDirection;
volatile u8 grCustomStageSssMusicState = 0;
volatile u8 grCustomStageSssMusicMode = 0;
volatile u8 grCustomStageSssMusicCount = 0;
volatile u16 grCustomStageSssMusicCursor = 0;
volatile u32 grCustomStageSssMusicStageId = 0;
volatile u32 grCustomStageSssMusicPreviewKey = 0;
volatile s32 grCustomStageSssMusicResult = 0;
volatile u32 grCustomStageSssMusicKeys[GR_CUSTOM_EDIT_MAX_MUSIC_TRACKS];
static HSD_Text* grCustomStageSssMusicTexts[GR_CUSTOM_SSS_MUSIC_TEXT_COUNT];
static s32 grCustomStageSssMusicEntries[GR_CUSTOM_SSS_MUSIC_TEXT_COUNT];
static u16 grCustomStageSssMusicScroll;
static u32 grCustomStageSssMusicMissing[GR_CUSTOM_EDIT_MAX_MUSIC_TRACKS];
static u16 grCustomStageSssMusicMissingCount;
static bool grCustomStageSssMusicPreviewTouched;
static u8 grCustomStageSssMusicNotice;
static void grCustomStageSssMusicDispose(void);
static bool grCustomStageSssMusicTick(void);
static void grCustomStageSssManageClose(void);
static void grCustomStageSssCatalogInit(void);
static bool grCustomStageSssManageTick(void);
static bool grCustomStageSssControlsBlocked(void);
u8 grCustomStageSssPageCount = 1;
u8 grCustomStageSssCurrentPage = 0;
u8 grCustomStageRandomMenuPage = 0;
u8 grCustomStageAutoStartSingleSlot[2] = { 0, 0xFF };
s8 grCustomStageSelectedSssSlot = -1;
volatile s8 grCustomStageHarnessForceSssSlot = -1;
volatile u32 grCustomStageHarnessRandomStageMask = 0xFFFFFFFF;
volatile u32 grCustomStageHarnessRandomStageMaskHigh = 0xFFFFFFFF;
volatile u32 grCustomStageRandomSelectionCount = 0;
volatile s8 grCustomStageRandomLastSelectedSlot = -1;
volatile u8 grCustomStageRandomLastHadEnabledSlot = 0;
volatile u32 grCustomStageRandomLastMask = 0;
f32 grCustomStageSssCursorWorldX = 0.0F;
f32 grCustomStageSssCursorWorldY = 0.0F;
f32 grCustomStageSssSelectedSlotWorldX = 0.0F;
f32 grCustomStageSssSelectedSlotWorldY = 0.0F;
f32 grCustomStageSssCursorSnapDeltaX = 0.0F;
f32 grCustomStageSssCursorSnapDeltaY = 0.0F;
u8 grCustomStageSssCursorSnapApplied = 0;
static HSD_Text* grCustomStageSssSelectedNameText;
static s32 grCustomStageSssSelectedNameEntryId;
static s8 grCustomStageSssSelectedNameSlot = -1;
static s8 grCustomStageSssSelectedNamePage = -1;
static HSD_Text* grCustomStageSssPageText;
static s32 grCustomStageSssPageEntryId;
static s8 grCustomStageSssDisplayedPage = -1;
static s8 grCustomStageSssCursorSnapSlot = -1;
#define GR_CUSTOM_SSS_RANDOM_LEFT 240.0F
#define GR_CUSTOM_SSS_RANDOM_TOP 396.0F
#define GR_CUSTOM_SSS_RANDOM_WIDTH 160.0F
#define GR_CUSTOM_SSS_RANDOM_HEIGHT 32.0F
static void grCustomStageSssDrawBackdrop(void);
static void grCustomStageSssDrawOverlay(HSD_GObj*, intptr_t);
static const char* grCustomStageSssMenuTitle;
static const char* grCustomStageSssMenuMessage;
static const char* grCustomStageSssMenuDetail;
static bool grCustomStageSssTransitionCommitted;
static bool grCustomStageSssAutoRandomRequested;
static bool grCustomStageSssAutoRandomPending;
static void grCustomStageSssApplyPageVisuals(void);
volatile u8 grCustomStageSssCursorSnapRequest = 0;
volatile u32 grCustomStageSssEditorEntryCheckCount = 0;
volatile u32 grCustomStageSssEditorEntryYSeenCount = 0;
volatile u32 grCustomStageSssEditorEntryLastYTriggerWord = 0;
volatile s8 grCustomStageSssEditorEntryLastYSlot = -1;
volatile u8 grCustomStageSssEditorEntryLastYState = 0xFF;
volatile u8 grCustomStageSssEditorEntryLastYEditable = 0;
volatile s8 grCustomStageSssEditorEntryLastYActiveController = -1;
volatile u32 grCustomStageSssEditorEntryAttemptCount = 0;
volatile s8 grCustomStageSssEditorEntryLastController = -1;
volatile u8 grCustomStageSssEditorEntryLastStartSucceeded = 0;
volatile u32 grCustomStageSssEditorEntryRequestCount = 0;

bool grCustomStageAutoStartEnabled(void)
{
    return grCustomStagePreviewFlags[0] != 0 ||
           grCustomStageAutoStartSingleSlot[0] != 0;
}

static bool grCustomStageSssPackageEnabled(void)
{
    return grCustomStageSssVisibleBySlot[0] != 0xFF;
}

static bool grCustomStageSssSkinChild(int parent, int child)
{
    int display;
    if (parent < 0 || parent >= GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT ||
        child < 0 || child >= GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT || parent == child ||
        grCustomStageSkinParentByPackageEntry[parent] != MN_CUSTOM_CATALOG_NO_ASSET ||
        grCustomStageMetaStageIndexBySssSlot[parent] != GR_CUSTOM_SSS_NO_META_STAGE_INDEX ||
        grCustomStageSkinParentByPackageEntry[child] != parent ||
        grCustomStageMetaStageIndexBySssSlot[child] != GR_CUSTOM_SSS_NO_META_STAGE_INDEX ||
        grCustomStageLoadIdByPackageEntry[child] == 0xFF) return false;
    display = (child / GR_CUSTOM_SSS_STAGE_SLOT_COUNT) * GR_CUSTOM_SSS_SLOT_COUNT +
              child % GR_CUSTOM_SSS_STAGE_SLOT_COUNT;
    return grCustomStageSssVisibleBySlot[display] < 2 &&
        (grCustomStageSssRouteKindBySlot[display] == GR_CUSTOM_SSS_ROUTE_EXTERNAL ||
         grCustomStageSssRouteKindBySlot[display] == GR_CUSTOM_SSS_ROUTE_CUSTOM);
}

/* The asset data may be portable while its original console callbacks are
 * not. Keep catalog entries and qualified editable copies visible; gate only
 * original play and random selection. Never rewrite saved random choices. */
static bool grCustomStageSssAssetPlayable(int asset)
{
    if (asset < 0 || asset >= GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT) return false;
#ifdef TARGET_PC
    return grExternalStageNativeKindSupported(grCustomStageExternalKindBySssSlot[asset]);
#else
    return true;
#endif
}

static bool grCustomStageSssRequirePlayable(int asset)
{
    if (grCustomStageSssAssetPlayable(asset)) return true;
    grCustomStageSssSkinNotice = "Native adapter unavailable";
    grCustomStageSssSkinNoticeFrames = 240;
    mnStageSel_804D6CAF = 0;
    grCustomStageSssResolvedSkinParent = grCustomStageSssResolvedSkinAsset = -1;
    return false;
}

static bool grCustomStageSssSkinAvailable(int asset)
{
    return grCustomStageSkinThemeByPackageEntry[asset] != GR_CUSTOM_SKIN_THEME_ANIMELEE ||
           gmCustomSettings_IsAnimeleeEnabled();
}

static int grCustomStageSssSkinCount(int parent)
{
    int i, count = 1;
    for (i = 0; i < GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT; ++i)
        if (grCustomStageSssSkinChild(parent, i) && grCustomStageSssSkinAvailable(i)) ++count;
    return count;
}

/* Ordinals always include hidden themes, so changing visibility cannot silently
 * select an unrelated skin. Only presentation and cycling filter availability. */
static int grCustomStageSssRawSkinAsset(int parent)
{
    int i, ordinal;
    if (parent < 0 || parent >= GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT) return -1;
    ordinal = grCustomStageSssSkinIndexByAsset[parent];
    if (ordinal == 0 || ordinal == GR_CUSTOM_SSS_RANDOM_SKIN) return parent;
    for (i = 0; i < GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT; ++i)
        if (grCustomStageSssSkinChild(parent, i) && --ordinal == 0) return i;
    return parent;
}

static int grCustomStageSssSkinAsset(int parent)
{
    int asset = grCustomStageSssRawSkinAsset(parent);
    if (parent == grCustomStageSssResolvedSkinParent)
        return grCustomStageSssResolvedSkinAsset;
    return asset >= 0 && grCustomStageSssSkinAvailable(asset) ? asset : parent;
}

static void grCustomStageSssReconcileTheme(void)
{
    int parent, child, ordinal, selected;
    u32 revision = gmCustomSettings_GetAnimeleeRevision();
    bool enabled = gmCustomSettings_IsAnimeleeEnabled();
    if (grCustomStageSssThemeRevision == revision) return;
    grCustomStageSssThemeRevision = revision;
    for (parent = 0; parent < GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT; ++parent) {
        selected = grCustomStageSssRawSkinAsset(parent);
        if (!enabled) {
            if (selected != parent && !grCustomStageSssSkinAvailable(selected))
                grCustomStageSssSkinIndexByAsset[parent] = GR_CUSTOM_SSS_RANDOM_SKIN;
        } else if (selected == parent) {
            ordinal = 0;
            for (child = 0; child < GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT; ++child) {
                if (!grCustomStageSssSkinChild(parent, child)) continue;
                ++ordinal;
                if (grCustomStageSkinThemeByPackageEntry[child] == GR_CUSTOM_SKIN_THEME_ANIMELEE) {
                    grCustomStageSssSkinIndexByAsset[parent] = ordinal;
                    break;
                }
            }
        }
    }
}

static bool grCustomStageSssRandomSkin(int parent)
{
    return parent >= 0 && parent < GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT &&
        grCustomStageSssSkinIndexByAsset[parent] == GR_CUSTOM_SSS_RANDOM_SKIN;
}

static int grCustomStageSssSkinRandomCount(int parent)
{
    int i, count = grCustomStageSssAssetPlayable(parent) && mnCustomStageCatalogSkinRandomEnabled(parent) ? 1 : 0;
    for (i = 0; i < GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT; ++i)
        if (grCustomStageSssSkinChild(parent, i) && grCustomStageSssSkinAvailable(i) && grCustomStageSssAssetPlayable(i) &&
            mnCustomStageCatalogSkinRandomEnabled(i)) ++count;
    return count;
}

static int grCustomStageSssChooseRandomSkin(int parent, u32 roll)
{
    int i, count = grCustomStageSssSkinRandomCount(parent);
    if (count == 0) return -1;
    roll %= count;
    if (grCustomStageSssAssetPlayable(parent) && mnCustomStageCatalogSkinRandomEnabled(parent) && roll-- == 0) return parent;
    for (i = 0; i < GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT; ++i)
        if (grCustomStageSssSkinChild(parent, i) && grCustomStageSssSkinAvailable(i) && grCustomStageSssAssetPlayable(i) &&
            mnCustomStageCatalogSkinRandomEnabled(i) && roll-- == 0) return i;
    return -1;
}

/* A theme switch or removed asset can leave no eligible appearance. Restore
 * Original explicitly in the same saved preference draft, never silently load
 * an appearance that the UI still labels excluded. */
static bool grCustomStageSssSkinPoolHasUnavailable(int parent)
{
    int i;
    if (!grCustomStageSssAssetPlayable(parent) && mnCustomStageCatalogSkinRandomEnabled(parent)) return true;
    for (i = 0; i < GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT; ++i)
        if (grCustomStageSssSkinChild(parent, i) && grCustomStageSssSkinAvailable(i) &&
            !grCustomStageSssAssetPlayable(i) && mnCustomStageCatalogSkinRandomEnabled(i)) return true;
    return false;
}

static void grCustomStageSssEnsureSkinPools(void)
{
    int i;
    for (i = 0; i < mnCustomStageCatalogCount(); ++i) {
        const MnCustomStageCatalogEntry* entry = mnCustomStageCatalogGet(i);
        if (entry == NULL || entry->editable ||
            grCustomStageSkinRandomKeyByPackageEntry[entry->asset] == 0) continue;
        /* A native capability restriction is temporary. Preserve the saved
         * pool instead of treating it as a removed asset/theme preference. */
        if (grCustomStageSssSkinPoolHasUnavailable(entry->asset)) continue;
        if (grCustomStageSssSkinRandomCount(entry->asset) == 0 &&
            mnCustomStageCatalogSetSkinRandom(entry->asset, true)) {
            grCustomStageSssSkinNotice = "ORIGINAL SKIN RE-ENABLED: POOL WAS EMPTY";
            grCustomStageSssSkinNoticeFrames = 240;
        }
    }
}

static bool grCustomStageSssCycleSkin(int parent, int direction)
{
    int i, count = 2, ordinal, asset;
    if (grCustomStageSssSkinCount(parent) <= 1 || direction == 0) return false;
    for (i = 0; i < GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT; ++i)
        if (grCustomStageSssSkinChild(parent, i)) ++count;
    ordinal = grCustomStageSssSkinIndexByAsset[parent];
    ordinal = ordinal == GR_CUSTOM_SSS_RANDOM_SKIN ? 0 : ordinal + 1;
    if (ordinal >= count) ordinal = 0;
    for (i = 0; i < count; ++i) {
        ordinal = (ordinal + count + (direction < 0 ? -1 : 1)) % count;
        grCustomStageSssSkinIndexByAsset[parent] = ordinal == 0 ?
            GR_CUSTOM_SSS_RANDOM_SKIN : ordinal - 1;
        asset = grCustomStageSssRawSkinAsset(parent);
        if (asset == parent || grCustomStageSssSkinAvailable(asset)) return true;
    }
    return false;
}

static bool grCustomStageSssToggleSkinRandom(const MnCustomStageCatalogEntry* entry)
{
    int asset;
    bool enabled;
    if (entry == NULL || entry->editable || grCustomStageSssSkinCount(entry->asset) <= 1)
        return false;
    if (grCustomStageSssRandomSkin(entry->asset)) {
        grCustomStageSssSkinNotice = "CHOOSE A SPECIFIC SKIN TO TOGGLE";
        grCustomStageSssSkinNoticeFrames = 180;
        return false;
    }
    asset = grCustomStageSssSkinAsset(entry->asset);
    enabled = mnCustomStageCatalogSkinRandomEnabled(asset);
    if (enabled && grCustomStageSssSkinRandomCount(entry->asset) <= 1) {
        grCustomStageSssSkinNotice = "KEEP AT LEAST ONE SKIN ENABLED";
        grCustomStageSssSkinNoticeFrames = 180;
        return false;
    }
    grCustomStageSssSkinNoticeFrames = 0;
    return mnCustomStageCatalogSetSkinRandom(asset, !enabled);
}

static const char* grCustomStageSssSkinName(int parent)
{
    int asset = grCustomStageSssSkinAsset(parent);
    int display;
    if (grCustomStageSssRandomSkin(parent)) return "Random";
    if (asset < 0 || asset == parent) return "Original";
    display = (asset / GR_CUSTOM_SSS_STAGE_SLOT_COUNT) * GR_CUSTOM_SSS_SLOT_COUNT +
              asset % GR_CUSTOM_SSS_STAGE_SLOT_COUNT;
    return grCustomStageSssNameBySlot[display];
}

static const char* grCustomStageSssPresentationName(const MnCustomStageCatalogEntry* entry)
{
    if (entry == NULL) return "Stages";
    if (!entry->editable && grCustomStageSssSkinAsset(entry->asset) != entry->asset)
        return grCustomStageSssSkinName(entry->asset);
    return entry->name;
}

/* Copy capability belongs to the logical stage. Prefer the selected qualified
 * scene, then Original, then the first available qualified presentation. */
static int grCustomStageSssCopyAsset(const MnCustomStageCatalogEntry* entry)
{
    int asset, i;
    if (entry == NULL) return -1;
    asset = entry->editable || grCustomStageSssRandomSkin(entry->asset) ?
        entry->asset : grCustomStageSssSkinAsset(entry->asset);
    if (mnCustomStageCatalogCanDuplicateAsset(asset)) return asset;
    if (entry->editable) return -1;
    if (mnCustomStageCatalogCanDuplicateAsset(entry->asset)) return entry->asset;
    for (i = 0; i < GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT; ++i)
        if (grCustomStageSssSkinChild(entry->asset, i) &&
            grCustomStageSssSkinAvailable(i) && mnCustomStageCatalogCanDuplicateAsset(i))
            return i;
    return -1;
}

static bool grCustomStageSssEntryPlayable(const MnCustomStageCatalogEntry* entry)
{
    if (entry == NULL || !grCustomStageSssAssetPlayable(entry->editable ?
            entry->asset : grCustomStageSssSkinAsset(entry->asset))) return false;
    return entry->editable || !grCustomStageSssRandomSkin(entry->asset) ||
        grCustomStageSssSkinCount(entry->asset) <= 1 ||
        grCustomStageSssSkinRandomCount(entry->asset) != 0;
}

static int grCustomStageSssRandomPlayableCount(void)
{
    int i, count = 0;
    for (i = 0; i < mnCustomStageCatalogCount(); ++i)
        if (mnCustomStageCatalogRandomEnabled(i) &&
            grCustomStageSssEntryPlayable(mnCustomStageCatalogGet(i))) ++count;
    return count;
}

static int grCustomStageSssRandomPlayableIndex(u32 roll)
{
    int i, count = grCustomStageSssRandomPlayableCount();
    if (count == 0) return -1;
    roll %= count;
    for (i = 0; i < mnCustomStageCatalogCount(); ++i)
        if (mnCustomStageCatalogRandomEnabled(i) &&
            grCustomStageSssEntryPlayable(mnCustomStageCatalogGet(i)) &&
            roll-- == 0) return i;
    return -1;
}

static const char* grCustomStageSssEditBadge(const MnCustomStageCatalogEntry* entry)
{
    if (entry == NULL) return NULL;
    if (entry->editable) return "EDIT";
    return grCustomStageSssCopyAsset(entry) >= 0 ? "COPY" : NULL;
}

static int grCustomStageSssDisplayIndexForPageSlot(int page, int slot)
{
    const MnCustomStageCatalogEntry* entry;
    if (grCustomStageSssCatalogActive) {
        int asset;
        if (page < 0 || page >= GR_CUSTOM_SSS_LOGICAL_PAGE_COUNT ||
            slot < 0 || slot >= GR_CUSTOM_SSS_GRID_CAPACITY) return -1;
        if (slot >= grCustomStageSssLogicalSlotsPerPage) return -1;
        entry = mnCustomStageCatalogGet(mnCustomStageCatalogIndexAt(page, slot, grCustomStageSssLogicalSlotsPerPage));
        if (entry == NULL) return -1;
        asset = entry->editable ? entry->asset : grCustomStageSssSkinAsset(entry->asset);
        return asset >= 0 ?
            (asset / GR_CUSTOM_SSS_STAGE_SLOT_COUNT) * GR_CUSTOM_SSS_SLOT_COUNT +
            asset % GR_CUSTOM_SSS_STAGE_SLOT_COUNT : -1;
    }
    if (page < 0 || page >= GR_CUSTOM_SSS_PAGE_COUNT || slot < 0 ||
        slot >= GR_CUSTOM_SSS_SLOT_COUNT)
    {
        return -1;
    }
    return page * GR_CUSTOM_SSS_SLOT_COUNT + slot;
}

static int grCustomStageSssDisplayIndexForSlot(int slot)
{
    return grCustomStageSssDisplayIndexForPageSlot(
        grCustomStageSssCurrentPage, slot);
}

static int grCustomStageSssPackageEntryForPageSlot(int page, int slot)
{
    const MnCustomStageCatalogEntry* entry;
    if (grCustomStageSssCatalogActive) {
        if (page < 0 || page >= GR_CUSTOM_SSS_LOGICAL_PAGE_COUNT ||
            slot < 0 || slot >= grCustomStageSssLogicalSlotsPerPage) return -1;
        entry = mnCustomStageCatalogGet(mnCustomStageCatalogIndexAt(page, slot, grCustomStageSssLogicalSlotsPerPage));
        return entry != NULL ? (entry->editable ? entry->asset :
            grCustomStageSssSkinAsset(entry->asset)) : -1;
    }
    if (page < 0 || page >= GR_CUSTOM_SSS_PAGE_COUNT || slot < 0 ||
        slot >= GR_CUSTOM_SSS_STAGE_SLOT_COUNT)
    {
        return -1;
    }
    return page * GR_CUSTOM_SSS_STAGE_SLOT_COUNT + slot;
}

static int grCustomStageSssPackageEntryForSlot(int slot)
{
    return grCustomStageSssPackageEntryForPageSlot(
        grCustomStageSssCurrentPage, slot);
}

static bool grCustomStageSssPageSlotIsVisible(int page, int slot)
{
    int display_index = grCustomStageSssDisplayIndexForPageSlot(page, slot);

    /* Hidden template assets are not standalone tiles, but a saved logical
     * copy that references one is a fully visible/selectable catalog entry. */
    if (grCustomStageSssCatalogActive && page >= 0 &&
        page < GR_CUSTOM_SSS_LOGICAL_PAGE_COUNT && slot >= 0 &&
        slot < grCustomStageSssLogicalSlotsPerPage)
        return mnCustomStageCatalogGet(mnCustomStageCatalogIndexAt(page, slot, grCustomStageSssLogicalSlotsPerPage)) != NULL;
    return display_index >= 0 &&
           grCustomStageSssVisibleBySlot[display_index] >= 2;
}

static u8 grCustomStageSssRouteKindForSlot(int slot)
{
    int display_index = grCustomStageSssDisplayIndexForSlot(slot);

    if (display_index < 0) {
        return 0xFF;
    }
    return grCustomStageSssRouteKindBySlot[display_index];
}

static u8 grCustomStageSssRouteKindForPageSlot(int page, int slot)
{
    int display_index = grCustomStageSssDisplayIndexForPageSlot(page, slot);

    if (display_index < 0) {
        return 0xFF;
    }
    return grCustomStageSssRouteKindBySlot[display_index];
}

static bool grCustomStageSssSlotIsCustom(int slot)
{
    return grCustomStageSssPackageEnabled() && slot >= 0 &&
           slot < (grCustomStageSssCatalogActive ? GR_CUSTOM_SSS_GRID_CAPACITY : GR_CUSTOM_SSS_STAGE_SLOT_COUNT) &&
           grCustomStageSssPageSlotIsVisible(grCustomStageSssCurrentPage,
                                              slot) &&
           (grCustomStageSssRouteKindForSlot(slot) ==
                GR_CUSTOM_SSS_ROUTE_LEGACY_CUSTOM ||
            grCustomStageSssRouteKindForSlot(slot) ==
                GR_CUSTOM_SSS_ROUTE_CUSTOM);
}

static bool grCustomStageSssSlotIsExternal(int slot)
{
    return grCustomStageSssPackageEnabled() && slot >= 0 &&
           slot < (grCustomStageSssCatalogActive ? GR_CUSTOM_SSS_GRID_CAPACITY : 0x1D) &&
           grCustomStageSssPageSlotIsVisible(grCustomStageSssCurrentPage,
                                              slot) &&
           grCustomStageSssRouteKindForSlot(slot) ==
               GR_CUSTOM_SSS_ROUTE_EXTERNAL;
}

static bool grCustomStageSssSlotUsesCustomDat(int slot)
{
    return grCustomStageSssSlotIsCustom(slot) ||
           grCustomStageSssSlotIsExternal(slot);
}

#if GR_CUSTOM_EDIT_UI_ENABLED
static bool grCustomStageSssSlotIsEditable(int slot)
{
    int package_entry = grCustomStageSssPackageEntryForSlot(slot);

    return grCustomStageSssSlotIsCustom(slot) &&
           package_entry >= 0 &&
           grCustomStageMetaStageIndexBySssSlot[package_entry] !=
               GR_CUSTOM_SSS_NO_META_STAGE_INDEX;
}
#endif

bool mnStageSel_CustomSelectionIsProtectedTemplate(void)
{
    return grCustomStageSelectedTemplateProtected;
}

static const MnCustomStageCatalogEntry* grCustomStageSssCatalogEntry(int page, int slot)
{
    if (!grCustomStageSssCatalogActive || page < 0 || slot < 0 ||
        slot >= grCustomStageSssLogicalSlotsPerPage) return NULL;
    return mnCustomStageCatalogGet(mnCustomStageCatalogIndexAt(page, slot, grCustomStageSssLogicalSlotsPerPage));
}

static char* grCustomStageSssNameForPageSlot(int page, int slot)
{
    const MnCustomStageCatalogEntry* entry = grCustomStageSssCatalogEntry(page, slot);
    int display_index;
    if (entry != NULL) return (char*) entry->name;
    display_index = grCustomStageSssDisplayIndexForPageSlot(page, slot);
    return display_index >= 0 ? grCustomStageSssNameBySlot[display_index] : "";
}

static bool grCustomStageSssSlotIsOriginal(int slot)
{
    return grCustomStageSssPackageEnabled() && slot >= 0 &&
           slot < (grCustomStageSssCatalogActive ? GR_CUSTOM_SSS_GRID_CAPACITY : 0x1D) &&
           grCustomStageSssPageSlotIsVisible(grCustomStageSssCurrentPage,
                                              slot) &&
           grCustomStageSssRouteKindForSlot(slot) ==
               GR_CUSTOM_SSS_ROUTE_ORIGINAL;
}

static bool grCustomStageSssSlotIsSelectable(int slot)
{
    return grCustomStageSssSlotUsesCustomDat(slot) ||
           grCustomStageSssSlotIsOriginal(slot);
}

static bool grCustomStageSssPackageEntryIsVisible(int package_entry)
{
    int page;
    int slot;

    if (package_entry < 0 ||
        package_entry >= GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT)
    {
        return false;
    }
    if (grCustomStageSssCatalogActive) {
        int i;
        for (i = 0; i < mnCustomStageCatalogCount(); ++i)
            if (mnCustomStageCatalogGet(i)->asset == package_entry) return true;
        return false;
    }
    page = package_entry / GR_CUSTOM_SSS_STAGE_SLOT_COUNT;
    slot = package_entry % GR_CUSTOM_SSS_STAGE_SLOT_COUNT;
    return grCustomStageSssVisibleBySlot[page * GR_CUSTOM_SSS_SLOT_COUNT + slot] >= 2;
}

static int grCustomStageSssPackageEntryForCurrentSelection(void)
{
    return grCustomStageSssPackageEntryForSlot(mnStageSel_804D6CAE);
}

bool mnStageSel_CustomPackageEnabled(void)
{
    return grCustomStageSssPackageEnabled();
}

bool mnStageSel_CustomCatalogPresentationReady(void)
{
    return !grCustomStageSssCatalogActive || grCustomStageSssPresentationReady != 0;
}

void mnStageSel_CustomPackageRequestRandom(void)
{
    grCustomStageSssAutoRandomRequested = true;
}

/* The native Rules list has 29 physical rows. Its pages are independent of
 * the single-screen SSS folder grid, which can display all 128 entries. */
static int grCustomStageRandomMenuCatalogIndexForEntry(int entry_index)
{
    if (!grCustomStageSssCatalogActive || entry_index < 0 ||
        entry_index >= MN_STAGE_SWITCH_ENTRY_COUNT) return -1;
    return mnCustomStageCatalogIndexAt(grCustomStageRandomMenuPage, entry_index,
        MN_STAGE_SWITCH_ENTRY_COUNT);
}

static const MnCustomStageCatalogEntry*
grCustomStageRandomMenuCatalogEntryForEntry(int entry_index)
{
    int index = grCustomStageRandomMenuCatalogIndexForEntry(entry_index);
    return index >= 0 ? mnCustomStageCatalogGet(index) : NULL;
}

int mnStageSel_CustomPackageSlotForRandomBit(int random_bit)
{
    int slot;

    if (!grCustomStageSssPackageEnabled()) {
        return -1;
    }
    if (grCustomStageSssCatalogActive) {
        for (slot = 0; slot < MN_STAGE_SWITCH_ENTRY_COUNT; ++slot)
            if (mnStageSw_803ED4C4[slot] == random_bit &&
                grCustomStageRandomMenuCatalogEntryForEntry(slot) != NULL)
                return slot;
        return -1;
    }
    for (slot = 0; slot < GR_CUSTOM_SSS_STAGE_SLOT_COUNT; slot++) {
        if (mnStageSel_803F06D0[slot].xA == random_bit &&
            grCustomStageSssPageSlotIsVisible(grCustomStageRandomMenuPage,
                                               slot)) {
            return slot;
        }
    }
    return -1;
}

char* mnStageSel_CustomPackageNameForSlot(int slot)
{
    if (!grCustomStageSssSlotIsSelectable(slot)) {
        return NULL;
    }
    return grCustomStageSssNameForPageSlot(grCustomStageSssCurrentPage, slot);
}

bool mnStageSel_CustomPackageSlotIsOriginal(int slot)
{
    return grCustomStageSssSlotIsOriginal(slot);
}

bool mnStageSel_CustomPackageSlotIsExternal(int slot)
{
    return grCustomStageSssSlotIsExternal(slot);
}

bool mnStageSel_CustomPackageStageIdAvailable(u16 stage_id)
{
    int random_bit;

    if (!grCustomStageSssPackageEnabled()) {
        return gm_80164430(stage_id);
    }
    for (random_bit = 0; random_bit < GR_CUSTOM_SSS_RANDOM_STAGE_COUNT;
         random_bit++)
    {
        if (gm_801641CC(random_bit) == stage_id &&
            mnStageSel_CustomPackageSlotForRandomBit(random_bit) >= 0)
        {
            return true;
        }
    }
    return false;
}

s32 mnStageSel_CustomPackageRandomSwitchEnabled(void)
{
    if (!grCustomStageSssPackageEnabled()) {
        return gmMainLib_GetCardData()->save_data.x186C & 2;
    }
    return mnStageSel_CustomPackageRandomEnabledCount() != 0 ? 2 : 0;
}

static int grCustomStageRandomMenuSlotForEntry(int entry_index);

static int grCustomStageRandomMenuPackageEntryForEntry(int entry_index)
{
    int slot = grCustomStageRandomMenuSlotForEntry(entry_index);

    if (grCustomStageSssCatalogActive) {
        const MnCustomStageCatalogEntry* entry =
            grCustomStageRandomMenuCatalogEntryForEntry(slot);
        return entry != NULL ? (entry->editable ? entry->asset :
            grCustomStageSssSkinAsset(entry->asset)) : -1;
    }
    return grCustomStageSssPackageEntryForPageSlot(
        grCustomStageRandomMenuPage, slot);
}

static void grCustomStageRandomMenuLoadEnabledStates(
    MnStageSwitchMenuData* menu_data)
{
    int package_entry;
    int i;

    for (i = 0; i < MN_STAGE_SWITCH_ENTRY_COUNT; i++) {
        if (grCustomStageSssCatalogActive) {
            menu_data->enabled_by_entry[i] = mnCustomStageCatalogRandomEnabled(
                grCustomStageRandomMenuCatalogIndexForEntry(i));
            continue;
        }
        package_entry = grCustomStageRandomMenuPackageEntryForEntry(i);
        menu_data->enabled_by_entry[i] =
            package_entry >= 0 &&
                    grCustomStageSssPackageEntryIsVisible(package_entry)
                ? grCustomStageRandomEnabledByPackageEntry[package_entry]
                : 0;
    }
}

void mnStageSel_CustomPackageSaveRandomMenuPage(
    MnStageSwitchMenuData* menu_data)
{
    int package_entry;
    int i;

    if (!grCustomStageSssPackageEnabled() || grCustomStageSssCatalogActive || menu_data == NULL ||
        menu_data->transition_state != 0)
    {
        return;
    }
    for (i = 0; i < MN_STAGE_SWITCH_ENTRY_COUNT; i++) {
        package_entry = grCustomStageRandomMenuPackageEntryForEntry(i);
        if (package_entry >= 0 &&
            grCustomStageSssPackageEntryIsVisible(package_entry))
        {
            /* Input and display GObjs run separately. The current latch can
             * be newer than the row data when A is followed by B or L/R. */
            grCustomStageRandomEnabledByPackageEntry[package_entry] =
                (i == mn_804A04F0.hovered_selection
                     ? mn_804A04F0.confirmed_selection
                     : menu_data->enabled_by_entry[i]) != 0;
        }
    }
}

static u8 grCustomStageRandomMenuLabelBuffers
    [MN_STAGE_SWITCH_ENTRY_COUNT][GR_CUSTOM_RANDOM_MENU_LABEL_BUFFER_SIZE];

typedef struct GrCustomStageRandomMenuTextStyle {
    u16 scale_x;
    u16 scale_y;
} GrCustomStageRandomMenuTextStyle;

static GrCustomStageRandomMenuTextStyle grCustomStageRandomMenuNativeTextStyles
    [MN_STAGE_SWITCH_ENTRY_COUNT];

static int grCustomStageRandomMenuSlotForEntry(int entry_index)
{
    if (entry_index < 0 || entry_index >= MN_STAGE_SWITCH_ENTRY_COUNT) return -1;
    if (grCustomStageSssCatalogActive) {
        return grCustomStageRandomMenuCatalogEntryForEntry(entry_index) != NULL ?
            entry_index : -1;
    }
    return mnStageSel_CustomPackageSlotForRandomBit(
        mnStageSw_803ED4C4[entry_index]);
}

/// Native Random Stage names are static SIS strings rather than positioned
/// dynamic entries. Their HSD_Text owns the complete row layout, while each
/// SdMenu string starts with kerning and an inline 8.8 glyph scale.
static void grCustomStageRandomMenuReadNativeTextStyle(
    HSD_Text* native_label, GrCustomStageRandomMenuTextStyle* style)
{
    u8* cursor;
    u8 opcode;
    int remaining;
    int command_size;

    style->scale_x = 0x100;
    style->scale_y = 0x100;
    cursor = (u8*) native_label->sis_buffer;
    if (cursor == NULL) {
        return;
    }

    remaining = 64;
    while (remaining > 0 && cursor[0] != 0) {
        opcode = cursor[0];
        if (opcode >= 0x20) {
            break;
        }
        if (opcode == 0xE) {
            style->scale_x = ((u16) cursor[1] << 8) | cursor[2];
            style->scale_y = ((u16) cursor[3] << 8) | cursor[4];
            break;
        }

        switch (opcode) {
        case 5:
            command_size = 3;
            break;
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
            command_size = 5;
            break;
        case 12:
            command_size = 4;
            break;
        default:
            command_size = 1;
            break;
        }
        cursor += command_size;
        remaining -= command_size;
    }
}

/* SIS expands letters to three bytes and runs of digits/spaces to a
 * five-byte prefix plus two bytes per glyph and a one-byte suffix. Keep
 * dynamic strings inside its 128-byte encoded stack buffer and initial
 * 128-byte subtext allocation. Stored names are never shortened. */
static int grCustomStageSssLabelBytes(const char* label)
{
    int bytes = 0, kern = 0;
    while (*label != '\0') {
        char c = *label++;
        if (c == ' ' || c == '.' || c == ':' || (c >= '0' && c <= '9')) {
            if (!kern) bytes += 5;
            bytes += 2;
            kern = 1;
        } else {
            bytes += 3;
            kern = 0;
        }
    }
    return bytes + kern;
}

static void grCustomStageSssSafeLabel(char* output, const char* label, bool tail)
{
    int i, first = 0, length;
    for (i = 0; i < 99 && label[i] != '\0'; ++i) {
        char c = label[i];
        output[i] = ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                     (c >= '0' && c <= '9') || c == ' ' || c == '.' ||
                     c == '\'' || c == '-' || c == ':') ? c : ' ';
    }
    output[i] = '\0';
    if (grCustomStageSssLabelBytes(output) <= 100) return;
    length = i;
    if (tail) {
        while (grCustomStageSssLabelBytes(output + first) > 88) ++first;
        memmove(output + 3, output + first, length - first + 1);
        output[0] = output[1] = output[2] = '.';
    } else {
        while (grCustomStageSssLabelBytes(output) > 88) output[--length] = '\0';
        output[length++] = '.'; output[length++] = '.'; output[length++] = '.';
        output[length] = '\0';
    }
}

/* Custom text is created as positioned SIS entries (14-byte style header,
 * encoded label, 0x0F/0x0D). Replace only the label inside its existing
 * allocation. The retail replacement API overestimates growth and repeatedly
 * fragments the shared 18 KiB SIS arena, even when the final text fits. */
static bool grCustomStageSssSetLabel(HSD_Text* text, s32 entry_index,
                                    const char* label)
{
    sisLib_803A7664_t* buffer;
    u8* data;
    u8* end;
    char safe[100];
    u8 encoded[128];
    u8* cursor;
    u8* start;
    s32 i, step, length, old_length, used;
    if (text == NULL || text->alloc_data == NULL || label == NULL ||
        entry_index < 0) return false;
    buffer = (sisLib_803A7664_t*) text->alloc_data;
    data = buffer->x4;
    end = buffer->x0;
    if (data == NULL || data != (u8*) text->sis_buffer ||
        entry_index >= buffer->xC) return false;
    cursor = data;
    for (i = 0; i <= entry_index; ++i) {
        if (cursor + 16 > end || cursor[0] != 7 ||
            cursor[5] != 12 || cursor[9] != 14) return false;
        start = cursor + 14;
        cursor = start;
        while (cursor < end && *cursor != 15) {
            step = *cursor >= 32 ? 2 : *cursor == 10 ? 5 :
                *cursor == 11 ? 1 : 0;
            if (step == 0 || cursor + step > end) return false;
            cursor += step;
        }
        if (cursor + 2 > end || cursor[1] != 13) return false;
        if (i != entry_index) cursor += 2;
    }
    grCustomStageSssSafeLabel(safe, label, false);
    length = HSD_SisLib_803A67EC(encoded, (u8*) safe);
    old_length = cursor - start;
    used = end - data;
    if (used - old_length + length + 1 > buffer->x8) return false;
    memmove(start + length, cursor, end - cursor + 1);
    memcpy(start, encoded, length);
    buffer->x0 = data + used - old_length + length;
    return true;
}

static s32 grCustomStageSssAddLabel(HSD_Text* text, f32 x, f32 y,
                                   const char* label)
{
    char safe[100];
    grCustomStageSssSafeLabel(safe, label, false);
    return HSD_SisLib_803A6B98(text, x, y, "%s", safe);
}

/// Emit the replacement in the same static SIS form as SdMenu.usd. Using
/// HSD_SisLib_803A6B98 here would add a positioned-entry baseline and render
/// the text one native row below its ON/OFF switch.
static void grCustomStageRandomMenuWriteStaticLabel(
    u8* label_buffer, GrCustomStageRandomMenuTextStyle* style, char prefix,
    char* name)
{
    char display_name[GR_CUSTOM_SSS_NAME_LENGTH + 6];
    u8 encoded_name[(GR_CUSTOM_SSS_NAME_LENGTH + 4) * 7 + 1];
    u8* cursor;
    int encoded_length;
    int i;

    display_name[0] = prefix;
    display_name[1] = ' ';
    for (i = 0; i < GR_CUSTOM_SSS_NAME_LENGTH && name[i] != '\0'; i++) {
        display_name[i + 2] = name[i];
    }
    display_name[i + 2] = '\0';

    cursor = label_buffer;
    *cursor++ = 0x16;
    *cursor++ = 0xE;
    *cursor++ = (u8) (style->scale_x >> 8);
    *cursor++ = (u8) style->scale_x;
    *cursor++ = (u8) (style->scale_y >> 8);
    *cursor++ = (u8) style->scale_y;
    encoded_length = HSD_SisLib_803A67EC(encoded_name, (u8*) display_name);
    /* The ASCII encoder adds negative spacing around digits and spaces for
     * dynamic entries. Static strings apply that spacing on top of glyph
     * kerning, making suffixes such as "64" overlap. Keep glyph kerning only.
     * Encode separately: alternating letters/digits can exceed the final
     * static buffer before these redundant commands are removed. */
    for (i = 0; i < encoded_length;) {
        if (encoded_name[i] == 0xA) {
            i += 5;
        } else if (encoded_name[i] == 0xB) {
            i++;
        } else {
            *cursor++ = encoded_name[i++];
            *cursor++ = encoded_name[i++];
        }
    }
    *cursor++ = 0xF;
    *cursor = 0;
}

static void grCustomStageRandomMenuFitLabel(HSD_Text* native_label,
                                           u8* label_buffer)
{
    f32 width;
    f32 height;
    f32 available_width = native_label->box_size_x - 8.0F;
    u16 scale_x = ((u16) label_buffer[2] << 8) | label_buffer[3];

    HSD_SisLib_803A8134(label_buffer, native_label, &width, &height);
    if (available_width > 0.0F && width > available_width) {
        scale_x = (u16) (scale_x * available_width / width);
        if (scale_x == 0) {
            scale_x = 1;
        }
        label_buffer[2] = (u8) (scale_x >> 8);
        label_buffer[3] = (u8) scale_x;
    }
    /* Native automatic fitting scales advances but not kerning offsets.
     * Prefit the inline X scale instead, preserving the native row height. */
    native_label->default_fitting = 0;
    native_label->fitting = 0;
}

static void grCustomStageRandomMenuUpdateLabels(
    MnStageSwitchMenuData* menu_data)
{
    GXColor custom_color = { 118, 236, 218, 255 };
    GXColor original_color = { 250, 211, 112, 255 };
    GXColor* color;
    HSD_Text* native_label;
    GrCustomStageRandomMenuTextStyle text_style;
    char* name;
    const MnCustomStageCatalogEntry* entry;
    int display_index;
    int package_entry;
    int slot;
    int i;

    for (i = 0; i < MN_STAGE_SWITCH_ENTRY_COUNT; i++) {
        native_label = menu_data->labels[i];
        if (native_label == NULL) {
            continue;
        }

        slot = grCustomStageRandomMenuSlotForEntry(i);
        package_entry = grCustomStageRandomMenuPackageEntryForEntry(i);
        display_index = package_entry >= 0 &&
                        package_entry < GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT ?
            (package_entry / GR_CUSTOM_SSS_STAGE_SLOT_COUNT) * GR_CUSTOM_SSS_SLOT_COUNT +
            package_entry % GR_CUSTOM_SSS_STAGE_SLOT_COUNT : -1;
        entry = grCustomStageRandomMenuCatalogEntryForEntry(slot);
        name = display_index >= 0 ? (entry != NULL ? (char*) entry->name :
            grCustomStageSssNameBySlot[display_index]) : NULL;
        if (name == NULL || name[0] == '\0') {
            native_label->hidden = 1;
            continue;
        }

        if (grCustomStageSssCatalogActive && i == 0) {
            if (mnCustomStageCatalogBusy()) name = "SAVING - PLEASE WAIT";
            else if (mnCustomStageCatalogStatus() == MN_CUSTOM_CATALOG_ERROR)
                name = "SAVE FAILED - A RETRY B BACK";
        }
        text_style = grCustomStageRandomMenuNativeTextStyles[i];
        color = grCustomStageSssRouteKindBySlot[display_index] ==
                    GR_CUSTOM_SSS_ROUTE_ORIGINAL
                    ? &original_color
                    : &custom_color;
        native_label->hidden = 0;
        native_label->text_color = *color;
        native_label->active_color = *color;
        grCustomStageRandomMenuWriteStaticLabel(
            grCustomStageRandomMenuLabelBuffers[i], &text_style,
            grCustomStageSssRouteKindBySlot[display_index] ==
                    GR_CUSTOM_SSS_ROUTE_ORIGINAL
                ? 'O'
                : 'C',
            name);
        grCustomStageRandomMenuFitLabel(
            native_label, grCustomStageRandomMenuLabelBuffers[i]);
        native_label->sis_buffer =
            (SIS*) grCustomStageRandomMenuLabelBuffers[i];
        native_label->x60 = NULL;
        native_label->current_width = 0.0F;
        native_label->current_height = 0.0F;
    }
}

/// Hooked in place of the native label constructor. Keep Melee's native
/// HSD_Text objects, layout, and teardown; only replace each visible row's SIS
/// buffer with stage-builder-owned static text. This avoids a second text
/// allocation/destructor lifecycle inside the native menu.
#pragma dont_inline on
void mnStageSw_CustomPackageCreateLabels(MnStageSwitchMenuData* menu_data)
{
    int i;

    mnStageSw_802359C8(menu_data);
    if (!grCustomStageSssPackageEnabled()) {
        return;
    }
    for (i = 0; i < MN_STAGE_SWITCH_ENTRY_COUNT; i++) {
        if (menu_data->labels[i] != NULL) {
            grCustomStageRandomMenuReadNativeTextStyle(
                menu_data->labels[i],
                &grCustomStageRandomMenuNativeTextStyles[i]);
        }
    }
    grCustomStageRandomMenuUpdateLabels(menu_data);
}
#pragma dont_inline reset

static bool grCustomStageRandomMenuEntryIsVisible(int entry_index)
{
    return grCustomStageRandomMenuSlotForEntry(entry_index) >= 0;
}

static void grCustomStageRandomMenuApplyRows(
    MnStageSwitchMenuData* menu_data)
{
    HSD_JObj* row;
    HSD_JObj* toggle;
    HSD_JObj* hover;
    int selected_entry;
    int i;

    grCustomStageRandomMenuLoadEnabledStates(menu_data);
    selected_entry = menu_data->selected_entry;
    if (selected_entry < 0 || selected_entry >= MN_STAGE_SWITCH_ENTRY_COUNT ||
        !grCustomStageRandomMenuEntryIsVisible(selected_entry))
    {
        selected_entry = -1;
        for (i = 0; i < MN_STAGE_SWITCH_ENTRY_COUNT; i++) {
            if (grCustomStageRandomMenuEntryIsVisible(i)) {
                selected_entry = i;
                break;
            }
        }
    }

    for (i = 0; i < MN_STAGE_SWITCH_ENTRY_COUNT; i++) {
        row = mnStageSw_802364A0(menu_data, i);
        if (row == NULL) {
            continue;
        }
        if (grCustomStageRandomMenuEntryIsVisible(i)) {
            HSD_JObjClearFlagsAll(row, JOBJ_HIDDEN);
            toggle = NULL;
            lb_80011E24(row, &toggle, 2, -1);
            if (toggle != NULL) {
                HSD_JObjReqAnimAll(
                    toggle, menu_data->enabled_by_entry[i] != 0 ? 1.0F
                                                               : 0.0F);
                HSD_JObjAnimAll(toggle);
            }
            /* Revealing the row also reveals its hover subtree. Only the
             * selected row owns the animated highlight. */
            hover = NULL;
            lb_80011E24(row, &hover, 3, -1);
            if (hover != NULL && i != selected_entry) {
                HSD_JObjSetFlagsAll(hover, JOBJ_HIDDEN);
            }
        } else {
            HSD_JObjSetFlagsAll(row, JOBJ_HIDDEN);
        }
    }

    if (selected_entry >= 0) {
        menu_data->selected_entry = selected_entry;
        mn_804A04F0.hovered_selection = selected_entry;
        mn_804A04F0.confirmed_selection =
            menu_data->enabled_by_entry[selected_entry];
        mnStageSw_80236178(menu_data, selected_entry);
    } else {
        HSD_JObjSetFlagsAll(menu_data->selection_cursor, JOBJ_HIDDEN);
    }
}

bool mnStageSel_CustomPackageSwitchRandomMenuPage(
    MnStageSwitchMenuData* menu_data, int direction)
{
    int next_page;
    int page_count = grCustomStageSssCatalogActive ?
        mnCustomStageCatalogPageCount(MN_STAGE_SWITCH_ENTRY_COUNT) : grCustomStageSssPageCount;

    if (!grCustomStageSssPackageEnabled() || menu_data == NULL ||
        page_count <= 1 || direction == 0)
    {
        return false;
    }
    mnStageSel_CustomPackageSaveRandomMenuPage(menu_data);
    next_page = grCustomStageRandomMenuPage + direction;
    if (next_page < 0) {
        next_page = page_count - 1;
    } else if (next_page >= page_count) {
        next_page = 0;
    }
    grCustomStageRandomMenuPage = next_page;
    grCustomStageRandomMenuUpdateLabels(menu_data);
    grCustomStageRandomMenuApplyRows(menu_data);
    lbAudioAx_80024030(2);
    return true;
}

int mnStageSel_CustomPackageBeginRandomMenu(void)
{
    int i;

    /* Reset before the native constructor chooses rows or initializes them.
     * A previous visit can have ended on another sparse package page. */
    grCustomStageRandomMenuPage = 0;
    grCustomStageRandomMenuExitIntent = 0;
    grCustomStageRandomMenuStatusText = NULL;
    if (grCustomStageSssPackageEnabled()) {
        grCustomStageSssResolvedSkinParent = grCustomStageSssResolvedSkinAsset = -1;
        grCustomStageSssReconcileTheme();
        grCustomStageSssCatalogInit();
        grCustomStageRandomMenuRevision = 0xFFFFFFFF;
        grCustomStageRandomMenuStatus = 0xFF;
    }
    for (i = 0; i < MN_STAGE_SWITCH_ENTRY_COUNT; i++) {
        if (grCustomStageRandomMenuEntryIsVisible(i)) {
            return i;
        }
    }
    return 0;
}

int mnStageSel_CustomPackageRandomEnabledCount(void)
{
    int i;
    int count = 0;
    int asset;
    int limit = grCustomStageSssCatalogActive ? mnCustomStageCatalogCount() :
        GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT;

    if (grCustomStageSssCatalogActive) return grCustomStageSssRandomPlayableCount();
    for (i = 0; i < limit; i++) {
        asset = grCustomStageSssCatalogActive ? mnCustomStageCatalogGet(i)->asset : i;
        if (grCustomStageSssPackageEntryIsVisible(asset) &&
            grCustomStageSssAssetPlayable(asset) &&
            grCustomStageRandomEnabledByPackageEntry[asset] != 0)
        {
            count++;
        }
    }
    return count;
}

static void grCustomStageRandomMenuDisposeStatus(void)
{
    /* This footer belongs to the Random Stage menu, not its parent Rules
     * scene. Retire it only after a successful exit so save errors retain UI. */
    if (grCustomStageRandomMenuStatusText != NULL) {
        HSD_SisLib_803A5CC4(grCustomStageRandomMenuStatusText);
        grCustomStageRandomMenuStatusText = NULL;
    }
}

#pragma dont_inline on
u32 mnStageSel_CustomPackageReadRandomMenuInputs(
    u32 port, MnStageSwitchMenuData* menu_data)
{
    u32 buttons = mn_80229624(port);

    if (!grCustomStageSssPackageEnabled() || menu_data == NULL) {
        return buttons;
    }
    if (grCustomStageSssCatalogActive) {
        /* The random-list scene owns its own JObjs. Pump the shared catalog
         * without touching SSS widgets left over from an earlier scene. */
        mnCustomStageCatalogPump();
        if (menu_data->transition_state != 0) return 0;
        if (grCustomStageRandomMenuRevision != mnCustomStageCatalogRevision() ||
            grCustomStageRandomMenuStatus != mnCustomStageCatalogStatus()) {
            int page_count = mnCustomStageCatalogPageCount(MN_STAGE_SWITCH_ENTRY_COUNT);
            grCustomStageRandomMenuRevision = mnCustomStageCatalogRevision();
            grCustomStageRandomMenuStatus = mnCustomStageCatalogStatus();
            if (grCustomStageRandomMenuPage >= page_count) grCustomStageRandomMenuPage = 0;
            grCustomStageRandomMenuUpdateLabels(menu_data);
            grCustomStageRandomMenuApplyRows(menu_data);
        }
        grCustomStageRandomMenuUpdateStatus();
        if (mnCustomStageCatalogBusy()) return 0;
        if (mnCustomStageCatalogStatus() == MN_CUSTOM_CATALOG_ERROR) {
            /* B returns to the list with its draft, never exits/discards it.
             * The next save reloads an uncertain card before writing. */
            if (buttons & MenuInput_Back) {
                grCustomStageRandomMenuExitIntent = 0;
                mnCustomStageCatalogCancelRandomFlush();
            } else if (buttons & MenuInput_AButton) mnCustomStageCatalogRetry();
            grCustomStageRandomMenuUpdateStatus();
            return 0;
        }
        if (grCustomStageRandomMenuExitIntent != 0) {
            if (mnCustomStageCatalogDirty()) {
                mnCustomStageCatalogFlushRandom();
                grCustomStageRandomMenuUpdateStatus();
                return 0;
            }
            if (!mnCustomStageCatalogShutdown()) return 0;
            buttons = grCustomStageRandomMenuExitIntent;
            grCustomStageRandomMenuExitIntent = 0;
            grCustomStageRandomMenuDisposeStatus();
            return buttons;
        }
        if (buttons & (MenuInput_Back | MenuInput_StartButton)) {
            grCustomStageRandomMenuExitIntent = buttons & (MenuInput_Back | MenuInput_StartButton);
            if (mnCustomStageCatalogDirty()) {
                mnCustomStageCatalogFlushRandom();
                grCustomStageRandomMenuUpdateStatus();
                return 0;
            }
            if (!mnCustomStageCatalogShutdown()) return 0;
            grCustomStageRandomMenuExitIntent = 0;
            grCustomStageRandomMenuDisposeStatus();
            return buttons & (MenuInput_Back | MenuInput_StartButton);
        }
        if (buttons & MenuInput_XButton) {
            if (mnCustomStageCatalogToggleAllRandom()) {
                grCustomStageRandomMenuApplyRows(menu_data);
                grCustomStageRandomMenuUpdateStatus();
                lbAudioAx_80024030(1);
            } else lbAudioAx_80024030(3);
            return 0;
        }
        if (buttons & MenuInput_AButton) {
            int row = mn_804A04F0.hovered_selection;
            if (grCustomStageRandomMenuEntryIsVisible(row) &&
                mnCustomStageCatalogToggleRandom(grCustomStageRandomMenuCatalogIndexForEntry(row))) {
                grCustomStageRandomMenuApplyRows(menu_data);
                grCustomStageRandomMenuUpdateStatus();
                lbAudioAx_80024030(1);
            } else lbAudioAx_80024030(3);
            return 0;
        }
    } else {
        /* Legacy non-catalog packages retain their native in-memory menu. */
        if (menu_data->transition_state != 0) return buttons & MenuInput_Back;
        mnStageSel_CustomPackageSaveRandomMenuPage(menu_data);
        if ((buttons & MenuInput_Back) != 0) return buttons;
    }
    if ((buttons & MenuInput_RTrigger) != 0 &&
        mnStageSel_CustomPackageSwitchRandomMenuPage(menu_data, 1))
    {
        return 0;
    }
    if ((buttons & MenuInput_LTrigger) != 0 &&
        mnStageSel_CustomPackageSwitchRandomMenuPage(menu_data, -1))
    {
        return 0;
    }
    if (mn_804A04F0.hovered_selection >= MN_STAGE_SWITCH_ENTRY_COUNT ||
        !grCustomStageRandomMenuEntryIsVisible(
            mn_804A04F0.hovered_selection))
    {
        /* Empty pages must not enter the native wrapping navigation loops. */
        return buttons & ~(MenuInput_Up | MenuInput_Down | MenuInput_Left |
                           MenuInput_Right | MenuInput_AButton);
    }
    return buttons;
}
#pragma dont_inline reset

/// Hooked after the entrance animation reveals both native columns. The
/// original cursor placement is preserved, then package-absent rows are hidden
/// as complete JObj subtrees so they cannot leave orphaned OFF switches.
#pragma dont_inline on
void mnStageSw_CustomPackageFinalizeLayout(MnStageSwitchMenuData* menu_data,
                                           u8 selected_entry)
{
    mnStageSw_80236178(menu_data, selected_entry);
    if (!grCustomStageSssPackageEnabled()) {
        return;
    }
    grCustomStageRandomMenuApplyRows(menu_data);
}
#pragma dont_inline reset


static bool grCustomStageSssSlotHasThumbnail(int slot)
{
    const MnCustomStageCatalogEntry* entry;
    int display_index = grCustomStageSssDisplayIndexForSlot(slot);

    if (display_index < 0) return false;
    if (grCustomStageSssThumbnailPresentBySlot[display_index] != 0) return true;
    if (!grCustomStageSssCatalogActive) return false;
    entry = mnCustomStageCatalogGet(mnCustomStageCatalogIndexAt(grCustomStageSssCurrentPage, slot, grCustomStageSssLogicalSlotsPerPage));
    return entry != NULL && entry->editable &&
        grCustomStageMetaStageIndexBySssSlot[entry->asset] != GR_CUSTOM_SSS_NO_META_STAGE_INDEX;
}

static bool grCustomStageSssApplyMetaStageSelection(int slot);

static bool grCustomStageSssApplyMetaStageSelection(int slot)
{
    const MnCustomStageCatalogEntry* entry;
    int package_entry;
    u16 meta_stage_index;

    package_entry = grCustomStageSssPackageEntryForSlot(slot);
    if (package_entry < 0) {
        return false;
    }

    meta_stage_index = grCustomStageMetaStageIndexBySssSlot[package_entry];
    if (meta_stage_index == GR_CUSTOM_SSS_NO_META_STAGE_INDEX) {
        return true;
    }
    entry = grCustomStageSssCatalogEntry(grCustomStageSssCurrentPage, slot);
    if (entry != NULL) {
        return grCustomMetaSelectStageIdentity(meta_stage_index, entry->id);
    }

    // The GRCB lives in the selected stage DAT, so it is not resident while
    // the SSS is choosing that DAT. Preserve the manifest-validated index for
    // adoption during stage load; an already resident bundle is still checked
    // immediately.
    if (grCustomMetaBundleReady == 0 || grCustomMetaBundleSize == 0) {
        grCustomMetaSelectedBundleStageIndex = meta_stage_index;
        return true;
    }
    return grCustomMetaSelectBundleStage(meta_stage_index);
}

static u8 grCustomStageSssLoadIdForSlot(int slot)
{
    int package_entry = grCustomStageSssPackageEntryForSlot(slot);

    if (package_entry < 0) {
        return 0xFF;
    }
    return grCustomStageLoadIdByPackageEntry[package_entry];
}

static bool grCustomStageSssStartSelectedSlot(bool play_confirmation_sound)
{
    int package_entry;
    int slot = mnStageSel_804D6CAE;
#ifdef TARGET_PC
    bool trace_random_stage = slot == GR_CUSTOM_SSS_CATALOG_RANDOM_SLOT ||
        slot == GR_CUSTOM_SSS_CATALOG_NO_SLOT;
#endif

    // Selection GObj callbacks can receive one final tick while the scene
    // manager is entering VS or Results. Never let that stale tick replace the
    // bundle entry or custom-stage routing outside the stage-select scene.
    if (gm_804D6720 == NULL || gm_804D6720->scene_kind != GS_SSS ||
        mnStageSel_State == NULL)
    {
        return false;
    }
    if (grCustomStageSssTransitionCommitted) {
        return true;
    }
    if (grCustomStageSssControlsBlocked()) return false;

    if (grCustomStageSssCatalogActive ?
        (slot == GR_CUSTOM_SSS_CATALOG_RANDOM_SLOT || slot == GR_CUSTOM_SSS_CATALOG_NO_SLOT) :
        (slot == 0x1D || slot == 0x1E)) {
        slot = mnStageSel_802599EC();
    }
    if (!grCustomStageSssSlotIsSelectable(slot)) {
        return false;
    }
    package_entry = grCustomStageSssPackageEntryForSlot(slot);
    if (package_entry < 0 || grCustomStageSssLoadIdForSlot(slot) == 0xFF) {
        return false;
    }
    if (!grCustomStageSssRequirePlayable(package_entry)) return false;
    {
        const MnCustomStageCatalogEntry* entry =
            grCustomStageSssCatalogEntry(grCustomStageSssCurrentPage, slot);
        if (entry != NULL && !grCustomStageSssEntryPlayable(entry)) {
            grCustomStageSssRequirePlayable(-1); /* no playable selected appearance */
            return false;
        }
        if (entry != NULL && mnCustomStageCatalogDirty()) {
            mnStageSel_804D6CAE = slot;
            return grCustomStageSssBeginRandomFlush(SSS_RANDOM_PLAY, entry->id,
                mnStageSel_804D50A0, play_confirmation_sound);
        }
        grCustomStageSelectedLogicalStageId = entry != NULL ? entry->id : 0;
        grCustomMusicSelectStage(grCustomStageSelectedLogicalStageId);
        grCustomStageSelectedTemplateProtected =
            entry != NULL && entry->protected_template;
    }
    if (grCustomStageSssCatalogActive && !mnCustomStageCatalogShutdown()) return false;

    /* Resolve only at a committed play boundary, after save/shutdown succeeds.
     * Hover, random-stage roll and failed card retries consume no skin roll. */
    {
        const MnCustomStageCatalogEntry* entry =
            grCustomStageSssCatalogEntry(grCustomStageSssCurrentPage, slot);
        if (entry != NULL && !entry->editable && grCustomStageSssRandomSkin(entry->asset) &&
            grCustomStageSssSkinCount(entry->asset) > 1) {
            int eligible = grCustomStageSssSkinRandomCount(entry->asset);
            if (eligible == 0) return false;
            package_entry = grCustomStageSssChooseRandomSkin(entry->asset, HSD_Randi(eligible));
            if (package_entry < 0) return false;
            grCustomStageSssResolvedSkinParent = entry->asset;
            grCustomStageSssResolvedSkinAsset = package_entry;
        }
    }
    if (!grCustomStageSssRequirePlayable(package_entry)) return false;
    mnStageSel_804D6CAE = slot;
    if (grCustomStageSssSlotUsesCustomDat(slot)) {
        grCustomStageSelectedSssSlot = package_entry;
        Stage_SetActiveCustomSssSlot(package_entry);
        if (!grCustomStageSssApplyMetaStageSelection(slot)) {
            grCustomStageSssResolvedSkinParent = grCustomStageSssResolvedSkinAsset = -1;
            grCustomStageSelectedSssSlot = -1;
            return false;
        }
    } else {
        grCustomStageSelectedSssSlot = -1;
    }
    Stage_SetActiveCustomSssSlot(grCustomStageSelectedSssSlot);
    mnStageSel_State->vs.start.rules.stkind =
        grCustomStageSssLoadIdForSlot(slot);
    grCustomStageSssTransitionCommitted = true;
#ifdef TARGET_PC
    {
        const MnCustomStageCatalogEntry* selected =
            grCustomStageSssCatalogEntry(grCustomStageSssCurrentPage, slot);
        pc_catalog_trace_commit(grCustomStageSssCurrentPage, slot,
            grCustomStageSelectedLogicalStageId, selected ? selected->asset : package_entry,
            package_entry, mnStageSel_State->vs.start.rules.stkind,
            trace_random_stage, selected && grCustomStageSssRandomSkin(selected->asset));
    }
#endif
    mnStageSel_804D6CA4 = 0;
    mnStageSel_804D6CAF = 2;
    if (play_confirmation_sound) {
        lbAudioAx_80024030(1);
    }
    gm_801A4B60();
    return true;
}

static bool grCustomStageSssStartForcedSlot(int slot)
{
    int page;
    int visible_slot;

    grCustomStageHarnessForceSssSlot = -1;
    if (slot < 0 || slot >= GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT) {
        return false;
    }
    page = slot / GR_CUSTOM_SSS_STAGE_SLOT_COUNT;
    visible_slot = slot % GR_CUSTOM_SSS_STAGE_SLOT_COUNT;
    if (grCustomStageSssCatalogActive) {
        int i;
        for (i = 0; i < mnCustomStageCatalogCount(); ++i) {
            const MnCustomStageCatalogEntry* entry = mnCustomStageCatalogGet(i);
            if (entry->asset == slot &&
                (!entry->editable || entry->id == grCustomStageSssStageIdByPackageEntry[slot])) {
                page = mnCustomStageCatalogPageForIndex(i, grCustomStageSssLogicalSlotsPerPage);
                visible_slot = mnCustomStageCatalogSlotForIndex(i, grCustomStageSssLogicalSlotsPerPage);
                break;
            }
        }
        if (i >= mnCustomStageCatalogCount()) return false;
    }
    grCustomStageSssCurrentPage = page;
    if (!grCustomStageSssSlotUsesCustomDat(visible_slot)) {
        return false;
    }
    mnStageSel_804D6CAE = visible_slot;
    mnStageSel_804D6CA4 = 0;
    mnStageSel_804D6CAF = 2;
    return grCustomStageSssStartSelectedSlot(false);
}

/* Match retail Start behavior: confirm a highlighted stage, otherwise roll
 * the enabled random pool. Reuse the normal selection/save boundary. */
static bool grCustomStageSssStartButtonTick(u32 trigger)
{
    int previous_slot;
    if (!grCustomStageSssCatalogActive || mnStageSel_804D6CAF != 0 ||
        !(trigger & HSD_PAD_START)) return false;
    previous_slot = mnStageSel_804D6CAE;
    if (!grCustomStageSssSlotIsSelectable(previous_slot))
        mnStageSel_804D6CAE = GR_CUSTOM_SSS_CATALOG_RANDOM_SLOT;
    if (!grCustomStageSssStartSelectedSlot(true)) {
        mnStageSel_804D6CAE = previous_slot;
        lbAudioAx_80024030(3);
    }
    return true;
}

static u32 grCustomStageSssReadTriggerWord(void)
{
    u32 trigger_word;
    int i;

    if (mnStageSel_804D50A0 >= 0) {
        return HSD_PadCopyStatus[mnStageSel_804D50A0].trigger |
               HSD_PadMasterStatus[mnStageSel_804D50A0].trigger;
    }

    trigger_word = 0;
    for (i = 0; i < 4; i++) {
        trigger_word |= HSD_PadCopyStatus[i].trigger;
        trigger_word |= HSD_PadMasterStatus[i].trigger;
    }
    return trigger_word;
}


static void grCustomStageSssUpdateSelectedName(void)
{
    char* name;
    char safe[100];
    int slot;

    if (grCustomStageSssSelectedNameText == NULL) {
        return;
    }

    grCustomStageSssSelectedNameText->hidden = !mnStageSel_CustomCatalogPresentationReady();
    if (grCustomStageSssSelectedNameText->hidden) return;
    slot = -1;
    name = "";
    if (grCustomStageSssSlotIsSelectable(mnStageSel_804D6CAE)) {
        slot = mnStageSel_804D6CAE;
        name = grCustomStageSssNameForPageSlot(grCustomStageSssCurrentPage, slot);
    }

    if (slot == grCustomStageSssSelectedNameSlot &&
        grCustomStageSssSelectedNamePage == grCustomStageSssCurrentPage)
    {
        return;
    }

    grCustomStageSssSelectedNameSlot = slot;
    grCustomStageSssSelectedNamePage = grCustomStageSssCurrentPage;
    grCustomStageSssSafeLabel(safe, name, false);
    grCustomStageSssSetLabel(grCustomStageSssSelectedNameText,
                        grCustomStageSssSelectedNameEntryId, safe);
}

static void grCustomStageSssUpdatePageText(void)
{
    char label[48];
    if (grCustomStageSssPageText != NULL) {
        grCustomStageSssPageText->hidden = !mnStageSel_CustomCatalogPresentationReady();
        if (grCustomStageSssPageText->hidden) return;
    }
    if (grCustomStageSssPageText == NULL ||
        grCustomStageSssDisplayedPage == grCustomStageSssCurrentPage)
    {
        return;
    }
    grCustomStageSssDisplayedPage = grCustomStageSssCurrentPage;
    mnCustomStageCatalogPageLabel(grCustomStageSssCurrentPage,
        grCustomStageSssLogicalSlotsPerPage, label);
    grCustomStageSssSetLabel(grCustomStageSssPageText,
                            grCustomStageSssPageEntryId, label);
}

static void grCustomStageSssSwitchPage(int direction)
{
    int next_page;

    if (grCustomStageSssPageCount <= 1 || direction == 0) {
        return;
    }
    next_page = grCustomStageSssCurrentPage + direction;
    if (next_page < 0) {
        next_page = grCustomStageSssPageCount - 1;
    } else if (next_page >= grCustomStageSssPageCount) {
        next_page = 0;
    }
    grCustomStageSssCurrentPage = next_page;
    mnStageSel_804D6CAE = grCustomStageSssCatalogActive ? GR_CUSTOM_SSS_CATALOG_NO_SLOT : 0x1E;
    grCustomStageSssSelectedNameSlot = -1;
    grCustomStageSssSelectedNamePage = -1;
    grCustomStageSssCursorSnapSlot = -1;
    grCustomStageSssApplyPageVisuals();
    lbAudioAx_80024030(2);
    grCustomStageSssUpdatePageText();
    grCustomStageSssUpdateSelectedName();
}

/* L/R changes source folders, keeping the first screen of the next folder. */
static void grCustomStageSssSwitchFolder(int direction)
{
    int current, next, folder, count = grCustomStageSssPageCount;
    if (!grCustomStageSssCatalogActive) {
        grCustomStageSssSwitchPage(direction);
        return;
    }
    if (count <= 1 || direction == 0) return;
    current = grCustomStageSssCurrentPage;
    folder = mnCustomStageCatalogPageFolder(current, grCustomStageSssLogicalSlotsPerPage);
    next = current;
    do {
        next = (next + count + direction) % count;
    } while (next != current &&
        mnCustomStageCatalogPageFolder(next, grCustomStageSssLogicalSlotsPerPage) == folder);
    if (next == current) return;
    folder = mnCustomStageCatalogPageFolder(next, grCustomStageSssLogicalSlotsPerPage);
    while (next > 0 && mnCustomStageCatalogPageFolder(next - 1,
        grCustomStageSssLogicalSlotsPerPage) == folder) --next;
    grCustomStageSssSwitchPage(next - current);
}

/* Sample every frame, including while a modal owns input. A held C-stick must
 * return to neutral before it can toggle another stage or act after a modal. */
static int grCustomStageSssReadRandomStick(void)
{
    int i, held, result = -1;
    for (i = 0; i < 4; ++i) {
        held = HSD_PadCopyStatus[i].subStickY > 40;
        if (held && !grCustomStageSssRandomStickHeld[i] &&
            (mnStageSel_804D50A0 < 0 || i == mnStageSel_804D50A0) &&
            result < 0)
            result = i;
        grCustomStageSssRandomStickHeld[i] = held;
    }
    return result;
}

static void grCustomStageSssPollProc(HSD_GObj* gobj)
{
    grCustomStageSssUpdateSelectedName();
    grCustomStageSssUpdatePageText();
    grCustomStageSssUpdateControls();
}

static GXColor grCustomStageSssGraphicPalettes[GR_CUSTOM_SSS_GRAPHIC_STYLE_COUNT]
                                                  [6] = {
    {
        { 20, 40, 55, 255 },
        { 120, 205, 95, 255 },
        { 82, 150, 210, 255 },
        { 215, 170, 82, 255 },
        { 175, 105, 210, 255 },
        { 238, 238, 210, 255 },
    },
    {
        { 96, 196, 230, 255 },
        { 52, 158, 82, 255 },
        { 126, 220, 120, 255 },
        { 98, 68, 38, 255 },
        { 218, 172, 82, 255 },
        { 246, 232, 180, 255 },
    },
    {
        { 20, 20, 54, 255 },
        { 78, 104, 222, 255 },
        { 174, 102, 228, 255 },
        { 58, 78, 146, 255 },
        { 245, 224, 108, 255 },
        { 230, 230, 248, 255 },
    },
    {
        { 24, 14, 42, 255 },
        { 178, 108, 226, 255 },
        { 116, 206, 232, 255 },
        { 230, 206, 120, 255 },
        { 128, 92, 186, 255 },
        { 236, 236, 236, 255 },
    },
    {
        { 42, 46, 82, 255 },
        { 238, 238, 228, 255 },
        { 226, 70, 74, 255 },
        { 232, 184, 58, 255 },
        { 70, 176, 96, 255 },
        { 72, 136, 226, 255 },
    },
    {
        { 132, 214, 242, 255 },
        { 244, 244, 234, 255 },
        { 86, 180, 82, 255 },
        { 226, 184, 82, 255 },
        { 128, 98, 54, 255 },
        { 66, 154, 78, 255 },
    },
};

static f32 grCustomStageSssWorldXToScreen(f32 x);
static f32 grCustomStageSssWorldYToScreen(f32 y);

static const Vec2
    grCustomStageSssFallbackWorldCenterBySlot[GR_CUSTOM_SSS_SLOT_COUNT] = {
        { -16.5000F, 15.7000F }, { -16.5000F, 10.1000F },
        { -9.9000F, 15.7000F },  { -9.9000F, 10.1000F },
        { -3.3000F, 15.7000F },  { -3.3000F, 10.1000F },
        { 3.3000F, 15.7000F },   { 3.3000F, 10.1000F },
        { 9.9000F, 15.7000F },   { 9.9000F, 10.1000F },
        { 16.5000F, 15.7000F },  { 16.5000F, 10.1000F },
        { -4.6000F, 3.7000F },   { -4.6000F, -1.9000F },
        { 2.0000F, 3.7000F },    { 2.0000F, -1.9000F },
        { 8.6000F, 3.7000F },    { 8.6000F, -1.9000F },
        { 15.2000F, 3.7000F },   { 15.2000F, -1.9000F },
        { 21.8000F, 3.7000F },   { 21.8000F, -1.9000F },
        { -23.1000F, 13.7000F }, { 23.1000F, 14.0000F },
        { 2.2714F, -9.1000F },   { 7.4228F, -9.1000F },
        { 12.9634F, -9.1000F },  { 18.1148F, -9.1000F },
        { 23.2662F, -9.1000F },  { -22.0000F, -17.1000F },
    };

/* Native SSS camera projection into the shared 640x480 menu canvas. Keep the
 * pointer, visible Random button and its hit target in the same coordinates. */
static void grCustomStageSssWorldToCanvas(f32 world_x, f32 world_y,
                                         f32* x, f32* y)
{
    *x = 80.0F + (world_x + 21.60F) * (96.0F / 8.64F);
    *y = 66.85F - (world_y - 17.0F) * (64.17F / 6.30F);
}

static void grCustomStageSssCanvasToWorld(f32 x, f32 y,
                                         f32* world_x, f32* world_y)
{
    *world_x = -21.60F + (x - 80.0F) * (8.64F / 96.0F);
    *world_y = 17.0F - (y - 66.85F) * (6.30F / 64.17F);
}

static bool grCustomStageSssSlotWorldCenter(int slot_index, Vec3* pos)
{
    if (grCustomStageSssCatalogActive) {
        if (slot_index < 0 || slot_index >= grCustomStageSssLogicalSlotsPerPage) return false;
        pos->x = grCustomStageSssGridWorldCenterBySlot[slot_index][0];
        pos->y = grCustomStageSssGridWorldCenterBySlot[slot_index][1];
        pos->z = 0;
        return true;
    }
    if (slot_index < 0 || slot_index >= GR_CUSTOM_SSS_SLOT_COUNT) return false;
    if (mnStageSel_803F06D0[slot_index].x0 != NULL) {
        lb_8000B1CC(mnStageSel_803F06D0[slot_index].x0, NULL, pos);
        return true;
    }
    if (!grCustomStageSssSlotIsSelectable(slot_index)) {
        return false;
    }
    pos->x = grCustomStageSssFallbackWorldCenterBySlot[slot_index].x;
    pos->y = grCustomStageSssFallbackWorldCenterBySlot[slot_index].y;
    pos->z = 0.0F;
    return true;
}

static void grCustomStageSssLayoutFolder(void)
{
    int folder, count, columns = 6, rows = 4, i;
    f32 step_x, step_y;
    folder = mnCustomStageCatalogPageFolder(grCustomStageSssCurrentPage,
        grCustomStageSssLogicalSlotsPerPage);
    count = mnCustomStageCatalogFolderCount(folder);
    /* Preserve retail-like tile density for ordinary packs. A large Custom
     * folder gets a denser grid instead of hiding copies behind subpages. */
    while (columns * rows < count) {
        if (columns <= rows * 3 / 2) ++columns;
        else ++rows;
    }
    grCustomStageSssGridColumns = columns;
    step_x = 488.0F / columns;
    step_y = 236.0F / rows;
    grCustomStageSssGridHalfWidth = (step_x - 8.0F) * 0.5F * (8.64F / 96.0F);
    grCustomStageSssGridHalfHeight = (step_y - 8.0F) * 0.5F * (6.30F / 64.17F);
    for (i = 0; i < GR_CUSTOM_SSS_GRID_CAPACITY; ++i)
        grCustomStageSssCanvasToWorld(76.0F + step_x * (i % columns + 0.5F),
            96.0F + step_y * (i / columns + 0.5F),
            &grCustomStageSssGridWorldCenterBySlot[i][0],
            &grCustomStageSssGridWorldCenterBySlot[i][1]);
}

#ifdef TARGET_PC
static void grCustomStageSssTrace(const Vec3* cursor)
{
    const MnCustomStageCatalogEntry* entry;
    int page = grCustomStageSssCurrentPage;
    int slot = mnStageSel_804D6CAE;
    int index, frame, folder;
    bool ready;
    if (!pc_catalog_trace_enabled() || pc_net_resim() || !grCustomStageSssCatalogActive) return;
    frame = pc_net_frame();
    ready = mnStageSel_CustomCatalogPresentationReady();
    folder = mnCustomStageCatalogPageFolder(page, grCustomStageSssLogicalSlotsPerPage);
    if (ready && pc_catalog_trace_page_due(page, mnCustomStageCatalogRevision())) {
        for (int cell = 0; cell < grCustomStageSssLogicalSlotsPerPage; ++cell) {
            entry = grCustomStageSssCatalogEntry(page, cell);
            if (entry == NULL) continue;
            pc_catalog_trace_log("{\"event\":\"target\",\"frame\":%d,\"page\":%d,"
                "\"folder\":%d,\"slot\":%d,\"logical_id\":%u,\"asset\":%d,"
                "\"x\":%.6f,\"y\":%.6f,\"halfw\":%.6f,\"halfh\":%.6f}",
                frame, page, folder, cell, entry->id, entry->asset,
                (double) grCustomStageSssGridWorldCenterBySlot[cell][0],
                (double) grCustomStageSssGridWorldCenterBySlot[cell][1],
                (double) grCustomStageSssGridHalfWidth, (double) grCustomStageSssGridHalfHeight);
        }
    }
    if (frame % 5 != 0) return;
    entry = grCustomStageSssCatalogEntry(page, slot);
    index = mnCustomStageCatalogIndexAt(page, slot, grCustomStageSssLogicalSlotsPerPage);
    pc_catalog_trace_log("{\"event\":\"menu\",\"frame\":%d,\"page\":%d,\"pages\":%d,"
        "\"folder\":%d,\"slot\":%d,\"ready\":%s,\"modal\":%d,\"x\":%.6f,\"y\":%.6f,"
        "\"asset\":%d,\"skin_asset\":%d,\"skin_ordinal\":%d,\"skin_count\":%d,"
        "\"random_skin\":%s,\"random_enabled\":%s,\"random_count\":%d}",
        frame, page, grCustomStageSssPageCount, folder, slot, ready ? "true" : "false",
        grCustomStageSssManageState, (double) cursor->x, (double) cursor->y,
        entry ? entry->asset : -1, entry ? grCustomStageSssSkinAsset(entry->asset) : -1,
        entry ? grCustomStageSssSkinIndexByAsset[entry->asset] : -1,
        entry ? grCustomStageSssSkinCount(entry->asset) : 0,
        entry && grCustomStageSssRandomSkin(entry->asset) ? "true" : "false",
        index >= 0 && mnCustomStageCatalogRandomEnabled(index) ? "true" : "false",
        grCustomStageSssRandomPlayableCount());
}
#endif

static void grCustomStageSssApplyPageVisuals(void)
{
    HSD_JObj* tile;
    int slot;

    if (!grCustomStageSssPackageEnabled()) {
        return;
    }
    if (grCustomStageSssCatalogActive) grCustomStageSssLayoutFolder();
    for (slot = 0; slot < GR_CUSTOM_SSS_SLOT_COUNT; slot++) {
        tile = mnStageSel_803F06D0[slot].x0;
        if (tile == NULL) {
            continue;
        }
        if (grCustomStageSssCatalogActive) {
            HSD_JObjSetFlagsAll(tile, JOBJ_HIDDEN);
        } else if (grCustomStageSssSlotIsSelectable(slot)) {
            HSD_JObjClearFlagsAll(tile, JOBJ_HIDDEN);
        } else {
            HSD_JObjSetFlagsAll(tile, JOBJ_HIDDEN);
        }
    }
}

static bool grCustomStageSssTileScreenRect(int slot_index, Vec2* min,
                                           Vec2* max)
{
    Vec3 pos;
    f32 half_width;
    f32 half_height;

    if (grCustomStageSssSlotWorldCenter(slot_index, &pos)) {
        half_width = grCustomStageSssCatalogActive ? GR_CUSTOM_SSS_GRID_HALF_WIDTH * 10.0F : mnStageSel_803F06D0[slot_index].xC * 10.0F;
        half_height = grCustomStageSssCatalogActive ? GR_CUSTOM_SSS_GRID_HALF_HEIGHT * 10.0F : mnStageSel_803F06D0[slot_index].x10 * 10.0F;
        min->x = grCustomStageSssWorldXToScreen(pos.x) - half_width;
        max->x = grCustomStageSssWorldXToScreen(pos.x) + half_width;
        min->y = grCustomStageSssWorldYToScreen(pos.y) - half_height;
        max->y = grCustomStageSssWorldYToScreen(pos.y) + half_height;
        return true;
    }

    return false;
}

static f32 grCustomStageSssScreenXToWorld(f32 x)
{
    return (x - 320.0F) / 10.0F;
}

static f32 grCustomStageSssScreenYToWorld(f32 y)
{
    return (240.0F - y) / 10.0F;
}

static f32 grCustomStageSssWorldXToScreen(f32 x)
{
    return 320.0F + x * 10.0F;
}

static f32 grCustomStageSssWorldYToScreen(f32 y)
{
    return 240.0F - y * 10.0F;
}

static bool grCustomStageSssThumbnailScreenRect(int slot_index, Vec2* min,
                                                Vec2* max)
{
    if (!grCustomStageSssTileScreenRect(slot_index, min, max)) return false;
    /* This native Yoshi tile has a narrower cursor hitbox than its artwork.
     * Reordered thumbnails must cover the full image, not expose that art. */
    if (!grCustomStageSssCatalogActive && slot_index == 7) {
        min->x -= 10.0F;
        max->x += 10.0F;
    }
    return true;
}

static void grCustomStageSssSetupThumbnailDraw(void)
{
    HSD_CObj* cobj = HSD_CObjGetCurrent();

    if (cobj != NULL) {
        GXLoadPosMtxImm(HSD_CObjGetViewingMtxPtrDirect(cobj), GX_PNMTX0);
        GXSetCurrentMtx(GX_PNMTX0);
    }
    GXClearVtxDesc();
    GXSetCullMode(GX_CULL_NONE);
    GXSetNumChans(0);
    GXSetNumTexGens(1);
    GXSetTexCoordGen2(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY,
                      GX_DISABLE, GX_PTIDENTITY);
    GXSetNumTevStages(1);
    GXSetZMode(GX_DISABLE, GX_ALWAYS, GX_DISABLE);
    GXSetBlendMode(GX_BM_NONE, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA,
                   GX_LO_CLEAR);
    GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_OR, GX_ALWAYS, 0);
    GXSetColorUpdate(GX_ENABLE);
    GXSetAlphaUpdate(GX_DISABLE);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR_NULL);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO,
                    GX_CC_TEXC);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1,
                    GX_TRUE, GX_TEVPREV);
}

static void grCustomStageSssSetupTileDraw(void)
{
    HSD_CObj* cobj = HSD_CObjGetCurrent();

    if (cobj != NULL) {
        GXLoadPosMtxImm(HSD_CObjGetViewingMtxPtrDirect(cobj), GX_PNMTX0);
        GXSetCurrentMtx(GX_PNMTX0);
    }
    GXClearVtxDesc();
    GXSetCullMode(GX_CULL_NONE);
    GXSetNumChans(1);
    GXSetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX,
                  GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
    GXSetNumTexGens(0);
    GXSetNumTevStages(1);
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL,
                  GX_COLOR0A0);
    GXSetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
    GXSetZMode(GX_DISABLE, GX_ALWAYS, GX_DISABLE);
    GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA,
                   GX_LO_CLEAR);
    GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_OR, GX_ALWAYS, 0);
    GXSetColorUpdate(GX_ENABLE);
    GXSetAlphaUpdate(GX_DISABLE);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GXSetVtxDesc(GX_VA_CLR0, GX_DIRECT);
}

static void grCustomStageSssDrawTileRect(f32 left, f32 right, f32 top,
                                         f32 bottom, GXColor color)
{
    GXBegin(GX_QUADS, GX_VTXFMT0, 4);
    GXPosition3f32(left, top, 0.0F);
    GXColor4u8(color.r, color.g, color.b, color.a);
    GXPosition3f32(right, top, 0.0F);
    GXColor4u8(color.r, color.g, color.b, color.a);
    GXPosition3f32(right, bottom, 0.0F);
    GXColor4u8(color.r, color.g, color.b, color.a);
    GXPosition3f32(left, bottom, 0.0F);
    GXColor4u8(color.r, color.g, color.b, color.a);
    GXEnd();
}

static void grCustomStageSssDrawFallbackTileSlot(int slot_index)
{
    int display_index;
    Vec2 screen_min;
    Vec2 screen_max;
    f32 left;
    f32 right;
    f32 top;
    f32 bottom;
    f32 center_y;
    GXColor color;
    GXColor accent;

    if (!grCustomStageSssTileScreenRect(slot_index, &screen_min,
                                        &screen_max))
    {
        return;
    }
    screen_min.x += 8.0F;
    screen_min.y += 10.0F;
    screen_max.x -= 8.0F;
    screen_max.y -= 10.0F;

    left = grCustomStageSssScreenXToWorld(screen_min.x);
    right = grCustomStageSssScreenXToWorld(screen_max.x);
    top = grCustomStageSssScreenYToWorld(screen_min.y);
    bottom = grCustomStageSssScreenYToWorld(screen_max.y);
    center_y = top + ((bottom - top) * 0.5F);

    display_index = grCustomStageSssDisplayIndexForSlot(slot_index);
    color.r = grCustomStageSssIconColorBySlot[display_index][0];
    color.g = grCustomStageSssIconColorBySlot[display_index][1];
    color.b = grCustomStageSssIconColorBySlot[display_index][2];
    color.a = grCustomStageSssIconColorBySlot[display_index][3];
    if (color.a == 0) {
        color.r = 76;
        color.g = 126;
        color.b = 210;
        color.a = 235;
    }

    accent.r = color.r + ((255 - color.r) / 3);
    accent.g = color.g + ((255 - color.g) / 3);
    accent.b = color.b + ((255 - color.b) / 3);
    accent.a = color.a;

    grCustomStageSssDrawTileRect(left, right, top, bottom, color);
    grCustomStageSssDrawTileRect(left + 1.3F, right - 1.3F, center_y - 0.35F,
                                 center_y + 0.35F, accent);
}

static void grCustomStageSssDrawThumbnailSlot(int slot_index)
{
    const MnCustomStageCatalogEntry* entry;
    int display_index;
    GXTexObj tex_obj;
    const u16* dynamic = NULL;
    Vec2 screen_min;
    Vec2 screen_max;
    f32 left;
    f32 right;
    f32 top;
    f32 bottom;

    if (!grCustomStageSssThumbnailScreenRect(slot_index, &screen_min,
                                             &screen_max))
    {
        return;
    }
    left = grCustomStageSssScreenXToWorld(screen_min.x);
    right = grCustomStageSssScreenXToWorld(screen_max.x);
    top = grCustomStageSssScreenYToWorld(screen_min.y);
    bottom = grCustomStageSssScreenYToWorld(screen_max.y);
    display_index = grCustomStageSssDisplayIndexForSlot(slot_index);

    if (display_index < 0) return;
    if (!grCustomStageSssThumbnailPresentBySlot[display_index] &&
        grCustomStageSssCatalogActive) {
        entry = mnCustomStageCatalogGet(mnCustomStageCatalogIndexAt(grCustomStageSssCurrentPage, slot_index, grCustomStageSssLogicalSlotsPerPage));
        if (entry != NULL && entry->editable)
            dynamic = mnStagePreviewTexture(
                grCustomStageMetaStageIndexBySssSlot[entry->asset], entry->id);
        if (dynamic == NULL) return;
    }
    GXInitTexObj(&tex_obj,
                 dynamic != NULL ? (void*) dynamic :
                    (void*) grCustomStageSssThumbnailCmprBySlot[display_index],
                 GR_CUSTOM_SSS_THUMBNAIL_WIDTH,
                 GR_CUSTOM_SSS_THUMBNAIL_HEIGHT,
                 dynamic != NULL ? GX_TF_RGB565 : GX_TF_CMPR, GX_CLAMP,
                 GX_CLAMP, GX_DISABLE);
    GXLoadTexObj(&tex_obj, GX_TEXMAP0);
    GXBegin(GX_QUADS, GX_VTXFMT0, 4);
    GXPosition3f32(left, top, 0.0F);
    GXTexCoord2f32(0.0F, 0.0F);
    GXPosition3f32(right, top, 0.0F);
    GXTexCoord2f32(1.0F, 0.0F);
    GXPosition3f32(right, bottom, 0.0F);
    GXTexCoord2f32(1.0F, 1.0F);
    GXPosition3f32(left, bottom, 0.0F);
    GXTexCoord2f32(0.0F, 1.0F);
    GXEnd();
}

static void grCustomStageSssRenderThumbnails(HSD_GObj* gobj, intptr_t renderpass)
{
    bool drew = false;
    bool has_fallback = false;
    bool has_thumbnail = false;
    int i, visible_count;

    if (!grCustomStageSssPackageEnabled()) return;
    if (grCustomStageSssCatalogActive)
        grCustomMenuDraw(grCustomStageSssDrawBackdrop);
    if (!mnStageSel_CustomCatalogPresentationReady()) return;
    /* Catalog capacity is not the number of tiles on this screen. Avoid
     * repeatedly resolving empty slots through all preceding folders. */
    visible_count = grCustomStageSssCatalogActive ?
        mnCustomStageCatalogFolderCount(mnCustomStageCatalogPageFolder(
            grCustomStageSssCurrentPage, grCustomStageSssLogicalSlotsPerPage)) : 0x1D;

    if (grCustomStageSssCatalogActive) {
        grCustomStageSssSetupTileDraw();
        for (i = 0; i < visible_count; ++i) {
            Vec3 center;
            GXColor border = { 73, 96, 101, 255 };
            GXColor fill = { 10, 16, 20, 255 };
            if (!grCustomStageSssSlotIsSelectable(i)) continue;
            grCustomStageSssSlotWorldCenter(i, &center);
            if (grCustomStageSssGrabbedStageId != 0 && i == mnStageSel_804D6CAE)
                border = (GXColor) { 255, 221, 118, 255 };
            grCustomStageSssDrawTileRect(center.x-GR_CUSTOM_SSS_GRID_HALF_WIDTH-0.18F,
                center.x+GR_CUSTOM_SSS_GRID_HALF_WIDTH+0.18F,
                center.y+GR_CUSTOM_SSS_GRID_HALF_HEIGHT+0.196F,
                center.y-GR_CUSTOM_SSS_GRID_HALF_HEIGHT-0.196F,border);
            grCustomStageSssDrawTileRect(center.x-GR_CUSTOM_SSS_GRID_HALF_WIDTH,center.x+GR_CUSTOM_SSS_GRID_HALF_WIDTH,
                center.y+GR_CUSTOM_SSS_GRID_HALF_HEIGHT,center.y-GR_CUSTOM_SSS_GRID_HALF_HEIGHT,fill);
        }
        drew = true;
    }
    for (i = 0; i < visible_count; i++) {
        if (!grCustomStageSssSlotIsSelectable(i)) {
            continue;
        }
        if (grCustomStageSssSlotHasThumbnail(i)) {
            has_thumbnail = true;
        } else if (grCustomStageSssSlotUsesCustomDat(i)) {
            has_fallback = true;
        }
    }

    if (has_fallback) {
        grCustomStageSssSetupTileDraw();
        for (i = 0; i < visible_count; i++) {
            if (!grCustomStageSssSlotUsesCustomDat(i) ||
                grCustomStageSssSlotHasThumbnail(i))
            {
                continue;
            }
            grCustomStageSssDrawFallbackTileSlot(i);
            drew = true;
        }
    }

    if (has_thumbnail) {
        grCustomStageSssSetupThumbnailDraw();
        for (i = 0; i < visible_count; i++) {
            if (!grCustomStageSssSlotIsSelectable(i) ||
                !grCustomStageSssSlotHasThumbnail(i))
            {
                continue;
            }
            grCustomStageSssDrawThumbnailSlot(i);
            drew = true;
        }
    }
    if (grCustomStageSssCatalogActive) {
        grCustomStageSssSetupTileDraw();
        for (i = 0; i < visible_count; ++i) {
            Vec3 center;
            int index = mnCustomStageCatalogIndexAt(grCustomStageSssCurrentPage, i, grCustomStageSssLogicalSlotsPerPage);
            GXColor dim = { 0, 0, 0, 80 };
            if (!grCustomStageSssSlotIsSelectable(i) || mnCustomStageCatalogRandomEnabled(index)) continue;
            grCustomStageSssSlotWorldCenter(i, &center);
            grCustomStageSssDrawTileRect(center.x-GR_CUSTOM_SSS_GRID_HALF_WIDTH,center.x+GR_CUSTOM_SSS_GRID_HALF_WIDTH,
                center.y+GR_CUSTOM_SSS_GRID_HALF_HEIGHT,center.y-GR_CUSTOM_SSS_GRID_HALF_HEIGHT,dim);
        }
    }
    if (drew) {
        HSD_StateInvalidate(HSD_STATE_ALL);
    }
}

static void grCustomStageSssCreateThumbnails(void)
{
    HSD_GObj* gobj;
    bool needs_draw = grCustomStageSssCatalogActive;
    int i;

    if (!grCustomStageSssPackageEnabled()) {
        return;
    }
    for (i = 0; i < 0x1D; i++) {
        if (!grCustomStageSssSlotIsSelectable(i)) {
            continue;
        }
        if (grCustomStageSssSlotHasThumbnail(i) ||
            grCustomStageSssSlotUsesCustomDat(i))
        {
            needs_draw = true;
        }
    }
    if (!needs_draw) {
        return;
    }
    gobj = GObj_Create(4, 5, 0x80);
    if (gobj != NULL) {
        GObj_SetupGXLink(gobj, grCustomStageSssRenderThumbnails, 4, 0x84);
    }
}

static HSD_Text* grCustomStageSssCreateBox(int context_id, f32 x, f32 y,
                                           f32 width, f32 height,
                                           GXColor color)
{
    HSD_Text* text;

    text = HSD_SisLib_803A6754(0, context_id);
    if (text == NULL) {
        return NULL;
    }
    text->pos_x = x;
    text->pos_y = y;
    text->box_size_x = width;
    text->box_size_y = height;
    text->bg_color = color;
    text->default_fitting = 1;
    text->default_kerning = 1;
    text->default_alignment = 1;
    text->text_color = color;
    text->active_color = color;
    return text;
}

static void grCustomStageRandomMenuUpdateStatus(void)
{
    GXColor panel = { 11, 21, 36, 248 };
    GXColor text_color = { 118, 236, 218, 255 };
    char label[48], status_label[96];
    const char* message;
    int context;
    mnCustomStageCatalogPageLabel(grCustomStageRandomMenuPage,
        MN_STAGE_SWITCH_ENTRY_COUNT, label);
    sprintf(status_label, "%s  L/R PAGE  A TOGGLE  X ALL %s  B SAVE",
        label, grCustomStageSssRandomPlayableCount() ? "OFF" : "ON");
    message = status_label;
    if (grCustomStageRandomMenuStatusText == NULL) {
        context = HSD_SisLib_803A611C(0, NULL, 9, 0xD, 0, 0xE, 0, 0x13);
        grCustomStageRandomMenuStatusText = grCustomStageSssCreateBox(
            context, 30, 440, 580, 32, panel);
        if (grCustomStageRandomMenuStatusText == NULL) return;
        grCustomStageRandomMenuStatusText->default_alignment = 0;
        grCustomStageRandomMenuStatusEntry = grCustomStageSssAddLabel(
            grCustomStageRandomMenuStatusText, 8, -6, "");
        HSD_SisLib_803A7548(grCustomStageRandomMenuStatusText,
            grCustomStageRandomMenuStatusEntry, 0.36F, 0.36F);
        HSD_SisLib_803A74F0(grCustomStageRandomMenuStatusText,
            grCustomStageRandomMenuStatusEntry, &text_color);
    }
    if (mnCustomStageCatalogStatus() == MN_CUSTOM_CATALOG_ERROR)
        message = "SAVE FAILED A RETRY B BACK";
    else if (grCustomStageRandomMenuExitIntent != 0)
        message = "SAVING POOL - PLEASE WAIT";
    grCustomStageSssSetLabel(grCustomStageRandomMenuStatusText,
        grCustomStageRandomMenuStatusEntry, message);
}


static GXColor grCustomStageSssGraphicColor(int style, int index,
                                            GXColor fallback)
{
    if (style < 0 || style >= GR_CUSTOM_SSS_GRAPHIC_STYLE_COUNT) {
        style = 0;
    }
    if (index < 0 || index >= 6) {
        return fallback;
    }
    return grCustomStageSssGraphicPalettes[style][index];
}

static void grCustomStageSssCreateGraphic(int context_id, f32 x, f32 y,
                                          int style, GXColor fallback)
{
    if (style < 0 || style >= GR_CUSTOM_SSS_GRAPHIC_STYLE_COUNT) {
        style = 0;
    }

    switch (style) {
    case 0:
        grCustomStageSssCreateBox(context_id, x - 25.0F, y - 39.0F, 50.0F,
                                  13.0F,
                                  grCustomStageSssGraphicColor(style, 1,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 18.0F, y - 25.0F, 36.0F,
                                  7.0F,
                                  grCustomStageSssGraphicColor(style, 3,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 7.0F, y - 34.0F, 14.0F,
                                  20.0F,
                                  grCustomStageSssGraphicColor(style, 4,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 24.0F, y - 16.0F, 48.0F,
                                  8.0F,
                                  grCustomStageSssGraphicColor(style, 5,
                                                               fallback));
        break;
    case 1:
        grCustomStageSssCreateBox(context_id, x - 25.0F, y - 39.0F, 50.0F,
                                  24.0F,
                                  grCustomStageSssGraphicColor(style, 0,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 23.0F, y - 25.0F, 28.0F,
                                  10.0F,
                                  grCustomStageSssGraphicColor(style, 2,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x + 6.0F, y - 33.0F, 12.0F,
                                  25.0F,
                                  grCustomStageSssGraphicColor(style, 3,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 24.0F, y - 12.0F, 48.0F,
                                  7.0F,
                                  grCustomStageSssGraphicColor(style, 5,
                                                               fallback));
        break;
    case 2:
        grCustomStageSssCreateBox(context_id, x - 25.0F, y - 39.0F, 50.0F,
                                  32.0F,
                                  grCustomStageSssGraphicColor(style, 0,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 16.0F, y - 30.0F, 32.0F,
                                  13.0F,
                                  grCustomStageSssGraphicColor(style, 1,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 24.0F, y - 23.0F, 48.0F,
                                  5.0F,
                                  grCustomStageSssGraphicColor(style, 4,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 11.0F, y - 34.0F, 22.0F,
                                  22.0F,
                                  grCustomStageSssGraphicColor(style, 2,
                                                               fallback));
        break;
    case 3:
        grCustomStageSssCreateBox(context_id, x - 25.0F, y - 39.0F, 50.0F,
                                  32.0F,
                                  grCustomStageSssGraphicColor(style, 0,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 14.0F, y - 32.0F, 28.0F,
                                  18.0F,
                                  grCustomStageSssGraphicColor(style, 2,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 19.0F, y - 20.0F, 38.0F,
                                  10.0F,
                                  grCustomStageSssGraphicColor(style, 1,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 24.0F, y - 12.0F, 48.0F,
                                  5.0F,
                                  grCustomStageSssGraphicColor(style, 5,
                                                               fallback));
        break;
    case 4:
        grCustomStageSssCreateBox(context_id, x - 25.0F, y - 39.0F, 50.0F,
                                  32.0F,
                                  grCustomStageSssGraphicColor(style, 0,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 23.0F, y - 31.0F, 46.0F,
                                  5.0F,
                                  grCustomStageSssGraphicColor(style, 2,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 20.0F, y - 25.0F, 40.0F,
                                  5.0F,
                                  grCustomStageSssGraphicColor(style, 3,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 17.0F, y - 19.0F, 34.0F,
                                  7.0F,
                                  grCustomStageSssGraphicColor(style, 4,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 22.0F, y - 12.0F, 44.0F,
                                  5.0F,
                                  grCustomStageSssGraphicColor(style, 1,
                                                               fallback));
        break;
    default:
        grCustomStageSssCreateBox(context_id, x - 25.0F, y - 39.0F, 50.0F,
                                  22.0F,
                                  grCustomStageSssGraphicColor(style, 0,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 23.0F, y - 24.0F, 46.0F,
                                  11.0F,
                                  grCustomStageSssGraphicColor(style, 2,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 20.0F, y - 16.0F, 40.0F,
                                  8.0F,
                                  grCustomStageSssGraphicColor(style, 3,
                                                               fallback));
        grCustomStageSssCreateBox(context_id, x - 11.0F, y - 34.0F, 22.0F,
                                  10.0F,
                                  grCustomStageSssGraphicColor(style, 1,
                                                               fallback));
        break;
    }
}

static void grCustomStageSssCreateIconText(int context_id, f32 x, f32 y,
                                           char* icon, bool has_thumbnail)
{
    GXColor bg_color = { 0, 0, 0, 0 };
    GXColor text_color = { 255, 255, 255, 255 };
    HSD_Text* text;
    int text_id;

    if (icon[0] == '\0') {
        return;
    }

    text = grCustomStageSssCreateBox(context_id, x - 28.0F,
                                     has_thumbnail ? y - 4.0F : y - 30.0F,
                                     56.0F, has_thumbnail ? 17.0F : 18.0F,
                                     bg_color);
    if (text == NULL) {
        return;
    }
    text->text_color = text_color;
    text->active_color = text_color;
    text_id = grCustomStageSssAddLabel(text, 28.0F, 0.0F, icon);
    HSD_SisLib_803A7548(text, text_id, has_thumbnail ? 0.15F : 0.18F,
                        has_thumbnail ? 0.15F : 0.18F);
    HSD_SisLib_803A74F0(text, text_id, &text_color);
}

static void grCustomStageSssCreateTileText(int context_id, f32 x, f32 y,
                                           char* name, char* icon,
                                           GXColor color, int style,
                                           bool compact, bool has_thumbnail)
{
    GXColor tile_color = color;
    GXColor name_bg = { 0, 0, 0, 0 };
    GXColor name_color = { 255, 255, 255, 255 };
    HSD_Text* text;
    int name_id;
    f32 name_y;
    char safe_name[100];

    grCustomStageSssSafeLabel(safe_name, name, false);
    name = safe_name;

    if (tile_color.a == 0) {
        tile_color.a = 222;
    }
    if (has_thumbnail) {
        return;
    } else {
        text = grCustomStageSssCreateBox(context_id, x - 34.0F, y - 44.0F,
                                         68.0F, 50.0F, tile_color);
        grCustomStageSssCreateGraphic(context_id, x, y, style, color);
    }

    if (compact) {
        if (has_thumbnail && name[0] != '\0') {
            name_bg.a = 0;
            text = grCustomStageSssCreateBox(
                context_id, x - 34.0F,
                y - GR_CUSTOM_SSS_THUMBNAIL_NAME_Y_OFFSET, 68.0F, 22.0F,
                name_bg);
        }
        if (text != NULL && name[0] != '\0') {
            text->text_color = name_color;
            text->active_color = name_color;
            name_id = grCustomStageSssAddLabel(text, 34.0F,
                                          has_thumbnail ? 0.0F : 28.0F, name);
            HSD_SisLib_803A7548(text, name_id, has_thumbnail ? 0.20F : 0.15F,
                                has_thumbnail ? 0.20F : 0.15F);
            HSD_SisLib_803A74F0(text, name_id, &name_color);
        }
        return;
    }

    grCustomStageSssCreateIconText(context_id, x, y, icon, has_thumbnail);

    if (name[0] != '\0') {
        if (has_thumbnail) {
            name_bg.a = 0;
            name_y = y - GR_CUSTOM_SSS_THUMBNAIL_NAME_Y_OFFSET;
        } else {
            name_y = y < 120.0F ? y - 35.0F : y - 8.0F;
        }
        text = grCustomStageSssCreateBox(context_id, x - 36.0F, name_y,
                                         72.0F, has_thumbnail ? 19.0F : 17.0F,
                                         name_bg);
        if (text != NULL) {
            text->text_color = name_color;
            text->active_color = name_color;
            name_id = grCustomStageSssAddLabel(text, 36.0F, 0.0F, name);
            HSD_SisLib_803A7548(text, name_id, has_thumbnail ? 0.20F : 0.18F,
                                has_thumbnail ? 0.20F : 0.18F);
            HSD_SisLib_803A74F0(text, name_id, &name_color);
        }
    }
}

static void grCustomStageSssCreateSelectedName(int context_id)
{
    GXColor bg_color = { 0, 0, 0, 0 };
    GXColor name_color = { 255, 255, 255, 255 };
    HSD_Text* text;

    text = grCustomStageSssCreateBox(context_id, GR_CUSTOM_SSS_SELECTED_NAME_X,
                                     GR_CUSTOM_SSS_SELECTED_NAME_Y,
                                     GR_CUSTOM_SSS_SELECTED_NAME_WIDTH,
                                     GR_CUSTOM_SSS_SELECTED_NAME_HEIGHT,
                                     bg_color);
    grCustomStageSssSelectedNameText = text;
    grCustomStageSssSelectedNameSlot = -1;
    grCustomStageSssSelectedNamePage = -1;
    grCustomStageSssSelectedNameEntryId = 0;

    if (text == NULL) {
        return;
    }

    text->default_alignment = 0;
    text->text_color = name_color;
    text->active_color = name_color;
    grCustomStageSssSelectedNameEntryId =
        grCustomStageSssAddLabel(text, 0.0F, 0.0F, "");
    HSD_SisLib_803A7548(text, grCustomStageSssSelectedNameEntryId,
                        GR_CUSTOM_SSS_SELECTED_NAME_SCALE,
                        GR_CUSTOM_SSS_SELECTED_NAME_SCALE);
    HSD_SisLib_803A74F0(text, grCustomStageSssSelectedNameEntryId,
                        &name_color);
    grCustomStageSssUpdateSelectedName();
}

static void grCustomStageSssCreatePageText(int context_id)
{
    GXColor bg_color = { 0, 0, 0, 0 };
    GXColor text_color = { 250, 211, 112, 255 };
    HSD_Text* text;

    text = grCustomStageSssCreateBox(context_id, 240.0F, 374.0F, 368.0F,
                                     28.0F, bg_color);
    grCustomStageSssPageText = text;
    grCustomStageSssDisplayedPage = -1;
    if (text == NULL) {
        return;
    }
    text->text_color = text_color;
    text->active_color = text_color;
    grCustomStageSssPageEntryId =
        grCustomStageSssAddLabel(text, 184.0F, -6.0F, "");
    HSD_SisLib_803A7548(text, grCustomStageSssPageEntryId, 0.37F, 0.37F);
    HSD_SisLib_803A74F0(text, grCustomStageSssPageEntryId,
                        &text_color);
    grCustomStageSssUpdatePageText();
}

static void grCustomStageSssCreateSectionLabel(int context_id, f32 x, f32 y,
                                               f32 width, char* label,
                                               GXColor color)
{
    GXColor bg_color = { 0, 0, 0, 0 };
    HSD_Text* text = grCustomStageSssCreateBox(context_id, x, y, width, 18.0F,
                                               bg_color);
    int entry_id;

    if (text == NULL) {
        return;
    }
    text->text_color = color;
    text->active_color = color;
    entry_id = grCustomStageSssAddLabel(text, width * 0.5F, 0.0F, label);
    HSD_SisLib_803A7548(text, entry_id, 0.23F, 0.23F);
    HSD_SisLib_803A74F0(text, entry_id, &color);
}

static GXColor grCustomStageSssIconColorForSlot(int slot)
{
    GXColor color;
    int display_index = grCustomStageSssDisplayIndexForSlot(slot);

    color.r = grCustomStageSssIconColorBySlot[display_index][0];
    color.g = grCustomStageSssIconColorBySlot[display_index][1];
    color.b = grCustomStageSssIconColorBySlot[display_index][2];
    color.a = grCustomStageSssIconColorBySlot[display_index][3];
    if (color.a == 0) {
        color.r = 76;
        color.g = 126;
        color.b = 210;
        color.a = 235;
    }
    return color;
}

static void grCustomStageSssCreateEditHint(int context_id,
                                           GXColor custom_color)
{
    GXColor panel = { 11, 21, 36, 244 };
    GXColor transparent = { 0, 0, 0, 0 };
    HSD_Text* text;
    f32 x, y, width, scale;
    int i;
    grCustomStageSssCreateBox(context_id, 232, 312, 380, 162, panel);
    for (i = 0; i < 6; ++i) {
        x = 240; width = 368; scale = 0.40F;
        y = i == 0 ? 316 : i == 1 ? 345 : 410;
        if (i == 3 || i == 4) { x = 28; width = 194; y = i == 3 ? 343 : 386; scale = i == 3 ? 0.64F : 0.40F; }
        if (i == 5) { y = 438; scale = 0.40F; }
        text = grCustomStageSssCreateBox(context_id, x, y, width, 34, transparent);
        grCustomStageSssControlTexts[i] = text;
        if (text == NULL) continue;
        text->text_color = custom_color; text->active_color = custom_color;
        grCustomStageSssControlEntries[i] = grCustomStageSssAddLabel(text, width * 0.5F, -6, "");
        HSD_SisLib_803A7548(text, grCustomStageSssControlEntries[i], scale, scale);
        HSD_SisLib_803A74F0(text, grCustomStageSssControlEntries[i], &custom_color);
    }
    for (i = 0; i < GR_CUSTOM_SSS_GRID_CAPACITY; ++i) {
        /* The SSS camera renders the uniform world grid at these EFB centers.
         * Badges belong to visual tiles, never to immutable asset slots. */
        grCustomStageSssWorldToCanvas(
            grCustomStageSssGridWorldCenterBySlot[i][0],
            grCustomStageSssGridWorldCenterBySlot[i][1], &x, &y);
        text = grCustomStageSssCreateBox(context_id, x - 4, y + 8, 34, 16, panel);
        grCustomStageSssRandomBadgeTexts[i] = text;
        if (text == NULL) continue;
        text->text_color = custom_color; text->active_color = custom_color;
        grCustomStageSssRandomBadgeEntries[i] = grCustomStageSssAddLabel(text, 17, -14, "");
        HSD_SisLib_803A7548(text, grCustomStageSssRandomBadgeEntries[i], 0.30F, 0.30F);
        HSD_SisLib_803A74F0(text, grCustomStageSssRandomBadgeEntries[i], &custom_color);
    }
    grCustomStageSssControlsStamp = 0xFFFFFFFF;
}

static void grCustomStageSssUpdateControls(void)
{
    GXColor on = { 118, 236, 218, 255 };
    GXColor off = { 205, 210, 219, 255 };
    GXColor moving = { 255, 221, 118, 255 };
    u32 stamp = (mnCustomStageCatalogRevision() << 16) |
        (grCustomStageSssCurrentPage << 12) | (grCustomStageSssManageState << 8) |
        (mnCustomStageCatalogStatus() << 5) | mnStageSel_804D6CAE;
    const char* lines[6];
    char status[80];
    int i, index;
    bool enabled;
    if (!grCustomStageSssCatalogActive || grCustomStageSssControlsStamp == stamp) return;
    grCustomStageSssControlsStamp = stamp;
    lines[0] = "A PLAY   Y OPTIONS";
    lines[1] = "X MOVE   Z RANDOM";
    lines[3] = "START";
    lines[4] = "RANDOM";
    lines[5] = grCustomStageSssRandomPlayableCount() ? "D-PAD DOWN ALL OFF" : "D-PAD DOWN ALL ON";
    if (!mnStageSel_CustomCatalogPresentationReady()) {
        lines[0] = mnCustomStageCatalogStatus() == MN_CUSTOM_CATALOG_ERROR ? "COULD NOT LOAD STAGES" : "LOADING STAGES";
        lines[1] = mnCustomStageCatalogStatus() == MN_CUSTOM_CATALOG_ERROR ? "A RETRY   B BACK" : "PLEASE WAIT";
        lines[3] = lines[4] = lines[5] = "";
        status[0] = '\0';
    } else if (grCustomStageSssManageState == 7) {
        lines[0] = "A OR X DROP   B CANCEL";
        lines[1] = "STICK OR D-PAD INSERT";
        lines[5] = "";
        sprintf(status, "MOVING TO POSITION %d OF %d", grCustomStageSssGrabIndex + 1, mnCustomStageCatalogCount());
    } else if (grCustomStageSssManageState == 8) {
        lines[0] = grCustomStageSssOrganizerPending == 2 ? "SAVING RANDOM POOL" : "SAVING STAGE ORDER";
        lines[1] = "PLEASE WAIT";
        status[0] = '\0';
    } else if (grCustomStageSssRandomPlayableCount() == 0) {
        strcpy(status, "POOL EMPTY - Z ADDS STAGES");
    } else {
        sprintf(status, "RANDOM POOL  %d OF %d ON", grCustomStageSssRandomPlayableCount(), mnCustomStageCatalogCount());
    }
    lines[2] = status;
    for (i = 0; i < 6; ++i) {
        if (grCustomStageSssControlTexts[i] == NULL) continue;
        grCustomStageSssSetLabel(grCustomStageSssControlTexts[i], grCustomStageSssControlEntries[i], lines[i]);
        HSD_SisLib_803A74F0(grCustomStageSssControlTexts[i], grCustomStageSssControlEntries[i],
            grCustomStageSssManageState == 7 ? &moving : &on);
    }
    for (i = 0; i < GR_CUSTOM_SSS_GRID_CAPACITY; ++i) {
        HSD_Text* text = grCustomStageSssRandomBadgeTexts[i];
        if (text == NULL) continue;
        index = mnCustomStageCatalogIndexAt(grCustomStageSssCurrentPage, i, grCustomStageSssLogicalSlotsPerPage);
        text->hidden = !mnStageSel_CustomCatalogPresentationReady() || mnCustomStageCatalogGet(index) == NULL;
        if (text->hidden) continue;
        enabled = mnCustomStageCatalogRandomEnabled(index);
        grCustomStageSssSetLabel(text, grCustomStageSssRandomBadgeEntries[i], enabled ? "ON" : "OFF");
        HSD_SisLib_803A74F0(text, grCustomStageSssRandomBadgeEntries[i], enabled ? &on : &off);
    }
    grCustomStageSssDisplayedPage = -1;
    grCustomStageSssUpdatePageText();
}

static HSD_TObj* grCustomStageSssFindNameTexture(HSD_JObj* jobj)
{
    HSD_DObj* dobj;
    HSD_TObj* texture;
    for (; jobj != NULL; jobj = HSD_JObjGetNext(jobj)) {
        for (dobj = HSD_JObjGetDObj(jobj); dobj != NULL; dobj = dobj->next)
            if (dobj->mobj != NULL && dobj->mobj->tobj != NULL)
                return dobj->mobj->tobj;
        texture = grCustomStageSssFindNameTexture(HSD_JObjGetChild(jobj));
        if (texture != NULL) return texture;
    }
    return NULL;
}

static void grCustomStageSssCreateLabels(void)
{
    GXColor custom_color = { 118, 236, 218, 255 };
    GXColor original_color = { 250, 211, 112, 255 };
    bool has_original = false;
    int context_id;
    int i;

    if (!grCustomStageSssPackageEnabled()) {
        return;
    }

    if (grCustomStageSssCatalogActive) {
        HSD_GObj* overlay = GObj_Create(0xE, 0xE, 0);
        grCustomStageSssRetailNameModel = NULL;
        grCustomStageSssRetailNameTexture = NULL;
        grCustomStageSssRetailNameFrame = -1;
        grCustomStageSssRetailNameDrawn = false;
        if (overlay != NULL) {
            GObj_SetupGXLinkMax(overlay, grCustomStageSssDrawOverlay, 0xFE);
            if (sss_models != NULL && DP(HSD_Joint, sss_models->stage_name.joint) != NULL) {
                grCustomStageSssRetailNameModel =
                    HSD_JObjLoadJoint(DP(HSD_Joint, sss_models->stage_name.joint));
                if (grCustomStageSssRetailNameModel != NULL) {
                    HSD_GObjObject_80390A70(overlay, HSD_GObj_JObjKind,
                                           grCustomStageSssRetailNameModel);
                    HSD_JObjAddAnimAll(grCustomStageSssRetailNameModel,
                        DP(HSD_AnimJoint, sss_models->stage_name.animjoint),
                        DP(HSD_MatAnimJoint, sss_models->stage_name.matanim_joint),
                        DP(HSD_ShapeAnimJoint, sss_models->stage_name.shapeanim_joint));
                    grCustomStageSssRetailNameTexture =
                        grCustomStageSssFindNameTexture(grCustomStageSssRetailNameModel);
                }
            }
        }
        return;
    }
    context_id = HSD_SisLib_803A611C(0, NULL, 9, 0xD, 0, 0xE, 0, 0x13);
    for (i = 0; i < 0x1D; i++) {
        if (grCustomStageSssSlotIsOriginal(i)) {
            has_original = true;
        }
    }
    if (has_original && !grCustomStageSssCatalogActive) {
        grCustomStageSssCreateSectionLabel(context_id, 244.0F, -8.0F, 152.0F,
                                           "ORIGINAL", original_color);
        grCustomStageSssCreateSectionLabel(context_id, 28.0F, 96.0F, 88.0F,
                                           "CUSTOM", custom_color);
    }
    grCustomStageSssCreateEditHint(context_id, custom_color);
    grCustomStageSssCreateSelectedName(context_id);
    grCustomStageSssCreatePageText(context_id);
    grCustomStageSssUpdateControls();
}

static bool grCustomStageSssControlsBlocked(void)
{
    return grCustomStageSssCatalogActive &&
           (!mnStageSel_CustomCatalogPresentationReady() ||
            grCustomStageSssHelpController >= 0 || grCustomStageSssManageState != 0 || mnCustomStageCatalogBusy());
}

static void grCustomStageSssCatalogInit(void)
{
    MnCustomStageCatalogAsset asset;
    int i, display;
    grCustomStageSssPresentationReady = 0;
    grCustomStageSssHelpController = -1;
    grCustomStageSssHelpVisible = 0;
    grCustomHelpReset(&grCustomStageSssHelp);
    memset(grCustomStageSssRandomStickHeld, 0, sizeof(grCustomStageSssRandomStickHeld));
    mnStagePreviewReset();
    mnCustomStageCatalogReset();
    for (i = 0; i < GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT; ++i) {
        display = (i / GR_CUSTOM_SSS_STAGE_SLOT_COUNT) * GR_CUSTOM_SSS_SLOT_COUNT +
                  i % GR_CUSTOM_SSS_STAGE_SLOT_COUNT;
        memset(&asset, 0, sizeof(asset));
        asset.visible = grCustomStageSssVisibleBySlot[display] >= 2;
        asset.meta_index = grCustomStageMetaStageIndexBySssSlot[i];
        asset.editable = asset.meta_index != GR_CUSTOM_SSS_NO_META_STAGE_INDEX &&
            (grCustomStageSssRouteKindBySlot[display] == GR_CUSTOM_SSS_ROUTE_CUSTOM ||
             grCustomStageSssRouteKindBySlot[display] == GR_CUSTOM_SSS_ROUTE_LEGACY_CUSTOM);
        asset.protected_template = grCustomStageSssTemplateByPackageEntry[i] != 0;
        asset.duplicate_asset = grCustomStageSssDuplicateAssetByPackageEntry[i];
        asset.folder = grCustomStageSssFolderByPackageEntry[i];
        asset.skin_random_key = grCustomStageSkinRandomKeyByPackageEntry[i];
        asset.identity.stage_id_hash = grCustomStageSssStageIdByPackageEntry[i];
        if (asset.identity.stage_id_hash == 0) {
            /* Retail/imported assets have no GRCS identity; order them by
             * their immutable route, never by a mutable logical position. */
            asset.identity.stage_id_hash = 0xF0000000U | (u32) i;
            if (asset.editable) asset.identity.stage_id_hash = 0xE0000000U | i;
        }
        asset.identity.package_version = grCustomStageSssPackageVersionByPackageEntry[i];
        asset.identity.identity_version = asset.editable ? GR_CUSTOM_EDIT_BASE_IDENTITY_VERSION : 0;
        memcpy(asset.identity.package_sha1, grCustomStageSssPackageSha1ByPackageEntry[i],
               GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE);
        memcpy(asset.name, grCustomStageSssNameBySlot[display], sizeof(asset.name));
        mnCustomStageCatalogSetAsset(i, &asset);
    }
    mnCustomStageCatalogBegin();
    grCustomStageSssCatalogActive = true;
    grCustomStageSssPageCount = mnCustomStageCatalogPageCount(grCustomStageSssLogicalSlotsPerPage);
    if (grCustomStageSssPageCount == 0) grCustomStageSssPageCount = 1;
}

static void grCustomStageSssManageClose(void)
{
    int i;
    grCustomStageSssMusicDispose();
    grCustomStageSssRenameDispose();
    for (i = 0; i < GR_CUSTOM_SSS_MANAGE_TEXT_COUNT; ++i) {
        if (grCustomStageSssManageTexts[i] != NULL) {
            HSD_SisLib_803A5CC4(grCustomStageSssManageTexts[i]);
            grCustomStageSssManageTexts[i] = NULL;
        }
    }
    grCustomStageSssManageState = 0;
    grCustomStageSssManageWaitRelease = true;
    mnStageSel_804D6CA0 = 0;
    mnStageSel_804D6CAC = mnStageSel_804D6CAD = 0;
}

static bool grCustomStageSssSoloHuman(void)
{
    int i, humans = 0;
    if (!grCustomStageSssCatalogActive || mnStageSel_State == NULL ||
        gm_GetCurrentGameMode() != GM_VS) return false;
    for (i = 0; i < Gm_Player_NumMax; ++i) {
        int kind = mnStageSel_State->vs.start.players[i].slot_type;
        if (kind == Gm_PKind_Human) ++humans;
        else if (kind != Gm_PKind_NA) return false;
    }
    return humans == 1;
}

/* Stable action IDs are also exposed in the runtime diagnostics. */
static bool grCustomStageSssManageActionVisible(int action, int index)
{
    const MnCustomStageCatalogEntry* entry = mnCustomStageCatalogGet(index);
    if (action == 5) return true;
    if (entry == NULL) return false;
    if (action == 9) return grCustomStageSssSoloHuman() &&
        entry->asset < GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT &&
        grCustomStageMetaStageIndexBySssSlot[entry->asset] !=
            GR_CUSTOM_SSS_NO_META_STAGE_INDEX;
    if (action == 0) return grCustomStageSssCopyAsset(entry) >= 0;
    if (action == 1) return entry->deletable != 0;
    if (action == 2 || action == 3) return false;
    if (action == 7) return true;
    if (action == 8) return entry->editable != 0;
    if (action == 6) {
#if GR_CUSTOM_EDIT_UI_ENABLED
        return entry->editable != 0;
#else
        return false;
#endif
    }
    return action >= 2 && action <= 4;
}

static bool grCustomStageSssManageActionEnabled(int action, int index)
{
    if (!grCustomStageSssManageActionVisible(action, index)) return false;
    if (action == 2) return index > 0;
    if (action == 3) return index + 1 < mnCustomStageCatalogCount();
    return true;
}

static int grCustomStageSssManageActionAtRow(int row, int index)
{
    static const u8 order[8] = { 6, 0, 8, 4, 7, 1, 9, 5 };
    int i;
    for (i = 0; i < 8; ++i) {
        if (!grCustomStageSssManageActionVisible(order[i], index)) continue;
        if (row-- == 0) return order[i];
    }
    return -1;
}

static int grCustomStageSssManageNextAction(int action, int index, int direction)
{
    int row = 0, count = 0, i, candidate;
    for (i = 0; i < 8; ++i) {
        candidate = grCustomStageSssManageActionAtRow(i, index);
        if (candidate < 0) break;
        if (candidate == action) row = i;
        ++count;
    }
    if (count == 0) return 5;
    return grCustomStageSssManageActionAtRow((row + count + direction) % count, index);
}

static void grCustomStageSssManageRefresh(void)
{
    const MnCustomStageCatalogEntry* entry;
    static char* labels[9] = {
        "DUPLICATE STAGE", "DELETE STAGE", "", "",
        "STAGE MUSIC", "BACK", "EDIT STAGE", "MOVE STAGE", "RENAME STAGE"
    };
    GXColor normal = { 235, 244, 250, 255 };
    GXColor dim = { 142, 154, 168, 255 };
    GXColor accent = { 118, 236, 218, 255 };
    GXColor row = { 28, 44, 64, 255 };
    GXColor selected = { 46, 87, 107, 255 };
    char safe_name[100];
    char* title = "STAGE OPTIONS";
    char* footer = "D-PAD CHOOSE   A OK   B BACK";
    char* message = "";
    char* detail = "";
    int i, action;
    int index = mnCustomStageCatalogFind(grCustomStageSssManageSelectionId);
    entry = mnCustomStageCatalogGet(index);
    if (!grCustomStageSssManageActionVisible(grCustomStageSssManageAction, index))
        grCustomStageSssManageAction = grCustomStageSssManageActionAtRow(0, index);
    if (grCustomStageSssManageState == 2) {
        title = "DELETE THIS STAGE";
        message = "REMOVE STAGE AND EDITS";
        footer = "A  DELETE    B  KEEP STAGE";
    } else if (grCustomStageSssManageState == 3) {
        title = "SAVING STAGES";
        message = "SAVING TO SLOT A";
        footer = "PLEASE WAIT";
    } else if (grCustomStageSssManageState == 4) {
        title = "COULD NOT SAVE STAGES";
        message = mnCustomStageCatalogError() == GR_CUSTOM_EDIT_CARD_LIMIT ?
            "STAGE OR CARD LIMIT REACHED" : "CHECK CARD IN SLOT A";
        footer = "A  RETRY    B  BACK";
    } else if (grCustomStageSssManageState == 9) {
        title = "SAVING STAGE CHOICES";
        message = "SAVING TO SLOT A";
        detail = "CONTINUING AFTER SAVE";
        footer = "PLEASE WAIT";
    } else if (grCustomStageSssManageState == 10) {
        title = "COULD NOT SAVE STAGE CHOICES";
        message = "YOUR CHANGES ARE KEPT";
        detail = "CHECK CARD IN SLOT A";
        footer = "A RETRY   B STAY HERE";
    } else if (grCustomStageSssManageState == 6) {
        title = "LOADING STAGES";
        message = "READING SLOT A";
        footer = "PLEASE WAIT";
    } else if (grCustomStageSssManageAction == 0) {
        if (entry != NULL && !entry->editable &&
            grCustomStageSssCopyAsset(entry) != grCustomStageSssSkinAsset(entry->asset))
            detail = grCustomStageSssCopyAsset(entry) == entry->asset ?
                "COPIES ORIGINAL APPEARANCE" : "COPIES EDITABLE APPEARANCE";
        else detail = entry != NULL && entry->protected_template ?
            "MAKE A STATIC COPY TO EDIT" : "COPY STAGE AND EDITS";
    } else if (grCustomStageSssManageAction == 1) {
        detail = "REMOVE THIS CUSTOM STAGE";
    } else if (grCustomStageSssManageAction == 7) {
        detail = "INSERT STAGE IN GRID";
    } else if (grCustomStageSssManageAction == 4) {
        detail = "CHOOSE OR PREVIEW MUSIC";
    } else if (grCustomStageSssManageAction == 6) {
        detail = "EDIT THIS STAGE";
    } else if (grCustomStageSssManageAction == 8) {
        detail = "NAME THIS STAGE";
    } else if (grCustomStageSssManageAction == 9) {
        detail = "CHANGE SOLO GAMEPLAY CAMERA";
    } else {
        detail = "RETURN TO STAGE SELECT";
    }
    grCustomStageSssMenuTitle = title;
    grCustomStageSssMenuMessage = message;
    grCustomStageSssMenuDetail = detail;
    if (grCustomStageSssCatalogActive) return;
    if (grCustomStageSssManageTexts[1] != NULL) {
        grCustomStageSssSetLabel(grCustomStageSssManageTexts[1], grCustomStageSssManageEntries[1], title);
        grCustomStageSssSafeLabel(safe_name, grCustomStageSssPresentationName(entry), false);
        grCustomStageSssSetLabel(grCustomStageSssManageTexts[2], grCustomStageSssManageEntries[2], safe_name);
        grCustomStageSssSetLabel(grCustomStageSssManageTexts[10], grCustomStageSssManageEntries[10], detail);
        grCustomStageSssSetLabel(grCustomStageSssManageTexts[11], grCustomStageSssManageEntries[11], footer);
    }
    for (i = 0; i < 7; ++i) {
        HSD_Text* text = grCustomStageSssManageTexts[3 + i];
        GXColor color = normal;
        char* label = "";
        action = grCustomStageSssManageActionAtRow(i, index);
        if (text == NULL) continue;
        if (grCustomStageSssManageState == 1 && action >= 0) {
            label = labels[action];
            if (!grCustomStageSssManageActionEnabled(action, index)) color = dim;
            else if (action == grCustomStageSssManageAction) color = accent;
            text->bg_color = action == grCustomStageSssManageAction ? selected : row;
        } else {
            if (grCustomStageSssManageState != 1 && i == 1) label = message;
            text->bg_color = (GXColor) { 0, 0, 0, 0 };
        }
        grCustomStageSssSetLabel(text, grCustomStageSssManageEntries[3 + i], label);
        HSD_SisLib_803A74F0(text, grCustomStageSssManageEntries[3 + i], &color);
    }
}

static void grCustomStageSssManageOpen(int controller, int state)
{
    const MnCustomStageCatalogEntry* entry;
    GXColor transparent = { 0, 0, 0, 0 };
    GXColor panel = { 11, 21, 36, 248 };
    GXColor white = { 235, 244, 250, 255 };
    GXColor accent = { 118, 236, 218, 255 };
    f32 y, height, scale;
    int i, index;
    index = mnCustomStageCatalogIndexAt(grCustomStageSssCurrentPage, mnStageSel_804D6CAE, grCustomStageSssLogicalSlotsPerPage);
    entry = mnStageSel_804D6CAE < grCustomStageSssLogicalSlotsPerPage ? mnCustomStageCatalogGet(index) : NULL;
    if (entry == NULL) entry = mnCustomStageCatalogGet(0);
    grCustomStageSssManageSelectionId = entry != NULL ? entry->id : 0;
    grCustomStageSssManageController = controller;
    grCustomStageSssManageAction = grCustomStageSssManageActionAtRow(0,
        mnCustomStageCatalogFind(grCustomStageSssManageSelectionId));
    grCustomStageSssManageState = state;
    grCustomStageSssManageWaitRelease = true;
    grCustomStageSssManageRepeat = 0;
    grCustomStageSssManageDirection = 0;
    if (grCustomStageSssCatalogActive) {
        grCustomStageSssManageRefresh();
        lbAudioAx_80024030(1);
        return;
    }
    if (grCustomStageSssManageTextContext < 0) {
        grCustomStageSssManageTextContext = HSD_SisLib_803A611C(0, NULL, 9, 0xD, 0, 0xE, 0, 0x13);
    }
    for (i = 0; i < GR_CUSTOM_SSS_MANAGE_TEXT_COUNT; ++i) {
        HSD_Text* text;
        if (i == 0) {
            grCustomStageSssManageTexts[i] = grCustomStageSssCreateBox(
                grCustomStageSssManageTextContext, 28, 20, 584, 440, panel);
            continue;
        }
        if (i == 1) { y = 36; height = 38; scale = 0.60F; }
        else if (i == 2) { y = 80; height = 34; scale = 0.46F; }
        else if (i == 10) { y = 400; height = 28; scale = 0.38F; }
        else if (i == 11) { y = 430; height = 28; scale = 0.38F; }
        else { y = 126 + (i - 3) * 37; height = 34; scale = 0.48F; }
        text = grCustomStageSssCreateBox(grCustomStageSssManageTextContext,
                                         48, y, 544, height, transparent);
        grCustomStageSssManageTexts[i] = text;
        if (text == NULL) continue;
        text->default_alignment = 0;
        text->text_color = i == 1 ? accent : white;
        text->active_color = text->text_color;
        grCustomStageSssManageEntries[i] = grCustomStageSssAddLabel(text, 12, i >= 3 ? -6 : 6, "");
        HSD_SisLib_803A7548(text, grCustomStageSssManageEntries[i], scale, scale);
        HSD_SisLib_803A74F0(text, grCustomStageSssManageEntries[i], i == 1 ? &accent : &white);
    }
    grCustomStageSssManageRefresh();
    lbAudioAx_80024030(1);
}

/* A separate keyboard keeps stage names independent of the retail player-tag
 * archive and its short encoded-name slots. No card work happens while typing. */
static char grCustomStageSssRenameKey(int cursor, bool lower)
{
    static const char keys[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -";
    char value = cursor >= 0 && cursor < 38 ? keys[cursor] : 0;
    if (lower && value >= 'A' && value <= 'Z') value += 'a' - 'A';
    return value;
}

static bool grCustomStageSssRenameEdit(int key)
{
    char value;
    if (key == 38) {
        if (grCustomStageSssRenameLength == 0) return false;
        grCustomStageSssRenameDraft[--grCustomStageSssRenameLength] = '\0';
        return true;
    }
    if (key == 39) {
        grCustomStageSssRenameLength = 0;
        grCustomStageSssRenameDraft[0] = '\0';
        return true;
    }
    value = grCustomStageSssRenameKey(key, grCustomStageSssRenameLower);
    if (value == 0 || grCustomStageSssRenameLength >= GR_CUSTOM_EDIT_NAME_LENGTH - 1)
        return false;
    grCustomStageSssRenameDraft[grCustomStageSssRenameLength++] = value;
    grCustomStageSssRenameDraft[grCustomStageSssRenameLength] = '\0';
    return true;
}

static void grCustomStageSssRenameTrim(char* output)
{
    int first = 0, last = grCustomStageSssRenameLength, i;
    while (first < last && grCustomStageSssRenameDraft[first] == ' ') ++first;
    while (last > first && grCustomStageSssRenameDraft[last - 1] == ' ') --last;
    for (i = 0; i < last - first; ++i) output[i] = grCustomStageSssRenameDraft[first + i];
    output[last - first] = '\0';
}

/* The SSS SIS arena is 0x4800 bytes. Share one text object per key row;
 * forty independent key objects would exhaust it and halt in OSPanic. */
static HSD_Text* grCustomStageSssRenameTextForEntry(int entry)
{
    if (entry < 4) return grCustomStageSssRenameTexts[entry];
    if (entry < 44) return grCustomStageSssRenameTexts[4 + (entry - 4) / 10];
    return grCustomStageSssRenameTexts[8 + entry - 44];
}

static void grCustomStageSssRenameRefresh(void)
{
    GXColor normal = { 235, 244, 250, 255 };
    GXColor accent = { 118, 236, 218, 255 };
    char info[64], key[2], safe_name[100];
    const char* label;
    HSD_Text* text;
    int i;
    text = grCustomStageSssRenameTexts[11];
    if (text != NULL) {
        text->pos_x = 50 + (grCustomStageSssRenameCursor % 10) * 54;
        text->pos_y = 164 + (grCustomStageSssRenameCursor / 10) * 42;
    }
    grCustomStageSssSafeLabel(safe_name, grCustomStageSssRenameLength ?
        (char*) grCustomStageSssRenameDraft : "DEFAULT NAME", true);
    sprintf(info, "%d OF 31 CHARACTERS   L CASE", grCustomStageSssRenameLength);
    for (i = 1; i < 47; ++i) {
        text = grCustomStageSssRenameTextForEntry(i);
        if (text == NULL) continue;
        if (i == 1) label = "RENAME STAGE";
        else if (i == 2) label = safe_name;
        else if (i == 3) label = info;
        else if (i == 44) label = "STICK OR D-PAD   A TYPE";
        else if (i == 45) label = "X DELETE   Y CLEAR";
        else if (i == 46) label = "START SAVE   B CANCEL";
        else {
            key[0] = grCustomStageSssRenameKey(i - 4, grCustomStageSssRenameLower);
            key[1] = '\0';
            label = i == 40 ? "SPACE" : i == 42 ? "DEL" : i == 43 ? "CLEAR" : key;
        }
        grCustomStageSssSetLabel(text, grCustomStageSssRenameEntries[i], label);
        HSD_SisLib_803A74F0(text, grCustomStageSssRenameEntries[i],
            i == 1 || (i >= 4 && i <= 43 && i - 4 == grCustomStageSssRenameCursor) ? &accent : &normal);
    }
}

static void grCustomStageSssRenameDispose(void)
{
    int i;
    for (i = 0; i < 12; ++i) {
        if (grCustomStageSssRenameTexts[i] != NULL) {
            HSD_SisLib_803A5CC4(grCustomStageSssRenameTexts[i]);
            grCustomStageSssRenameTexts[i] = NULL;
        }
    }
    grCustomStageSssRenameLength = 0;
    grCustomStageSssRenameDraft[0] = '\0';
}

static void grCustomStageSssRenameOpen(void)
{
    GXColor panel = { 11, 21, 36, 252 };
    GXColor clear = { 0, 0, 0, 0 };
    GXColor selected = { 46, 87, 107, 255 };
    GXColor white = { 235, 244, 250, 255 };
    HSD_Text* text;
    f32 x, y, width, height, scale;
    int index = mnCustomStageCatalogFind(grCustomStageSssManageSelectionId);
    const MnCustomStageCatalogEntry* entry = mnCustomStageCatalogGet(index);
    int controller = grCustomStageSssManageController;
    int i, box;
    if (entry == NULL || !entry->editable) return;
    grCustomStageSssManageClose();
    grCustomStageSssRenameLength = 0;
    while (grCustomStageSssRenameLength < GR_CUSTOM_EDIT_NAME_LENGTH - 1 &&
           entry->name[grCustomStageSssRenameLength] != '\0') {
        grCustomStageSssRenameDraft[grCustomStageSssRenameLength] = entry->name[grCustomStageSssRenameLength];
        ++grCustomStageSssRenameLength;
    }
    grCustomStageSssRenameDraft[grCustomStageSssRenameLength] = '\0';
    grCustomStageSssManageController = controller;
    grCustomStageSssManageSelectionId = entry->id;
    grCustomStageSssManageState = 11;
    grCustomStageSssManageRepeat = 0;
    grCustomStageSssManageDirection = 0;
    grCustomStageSssRenameCursor = 0;
    grCustomStageSssRenameLower = false;
    if (grCustomStageSssCatalogActive) {
        grCustomStageSssRenameRefresh();
        lbAudioAx_80024030(1);
        return;
    }
    for (i = 0; i < 12; ++i) {
        /* Draw the highlight after the panel but before the row glyphs. */
        box = i == 0 ? 0 : i == 1 ? 11 : i - 1;
        if (box == 0) {
            grCustomStageSssRenameTexts[box] = grCustomStageSssCreateBox(
                grCustomStageSssManageTextContext, 28, 20, 584, 448, panel);
            continue;
        }
        if (box == 11) {
            grCustomStageSssRenameTexts[box] = grCustomStageSssCreateBox(
                grCustomStageSssManageTextContext, 50, 164, 48, 36, selected);
            continue;
        }
        x = 48; width = 544; height = 34;
        if (box == 1) { y = 32; height = 40; }
        else if (box == 2) { y = 82; height = 42; }
        else if (box == 3) { y = 125; height = 28; }
        else if (box >= 4 && box <= 7) {
            x = 50; y = 164 + (box - 4) * 42; width = 534; height = 36;
        } else { y = 344 + (box - 8) * 36; }
        text = grCustomStageSssCreateBox(grCustomStageSssManageTextContext, x, y, width, height, clear);
        grCustomStageSssRenameTexts[box] = text;
        if (text == NULL) continue;
        text->text_color = white;
        text->active_color = white;
    }
    for (i = 1; i < 47; ++i) {
        text = grCustomStageSssRenameTextForEntry(i);
        if (text == NULL) continue;
        x = 272; y = -6; scale = 0.42F;
        if (i == 1) { y = 6; scale = 0.60F; }
        else if (i == 2) { y = 6; scale = 0.48F; }
        else if (i == 3) scale = 0.36F;
        else if (i >= 4 && i <= 43) {
            x = 24 + ((i - 4) % 10) * 54;
            scale = i >= 40 ? 0.28F : 0.52F;
        }
        grCustomStageSssRenameEntries[i] = grCustomStageSssAddLabel(text, x, y, "");
        HSD_SisLib_803A7548(text, grCustomStageSssRenameEntries[i], scale, scale);
    }
    grCustomStageSssRenameRefresh();
}

static bool grCustomStageSssRenameTick(void)
{
    HSD_PadStatus* pad;
    u32 held, trigger, id = grCustomStageSssManageSelectionId;
    int controller = grCustomStageSssManageController;
    int direction = 0, row, col, index;
    bool started;
    char name[GR_CUSTOM_EDIT_NAME_LENGTH];
    if (controller < 0 || controller >= 4) return true;
    pad = &HSD_PadCopyStatus[controller];
    held = pad->button | HSD_PadMasterStatus[controller].button;
    trigger = pad->trigger | HSD_PadMasterStatus[controller].trigger;
    if (grCustomStageSssManageWaitRelease) {
        if (!(held & (HSD_PAD_A | HSD_PAD_B | HSD_PAD_Y | HSD_PAD_START)))
            grCustomStageSssManageWaitRelease = false;
        return true;
    }
    if (trigger & HSD_PAD_B) {
        grCustomStageSssRenameDispose();
        grCustomStageSssManageOpen(controller, 1);
        grCustomStageSssManageSelectionId = id;
        grCustomStageSssManageAction = 8;
        grCustomStageSssManageRefresh();
        return true;
    }
    if (trigger & HSD_PAD_START) {
        grCustomStageSssRenameTrim(name);
        index = mnCustomStageCatalogFind(id);
        started = index >= 0 && mnCustomStageCatalogRename(index, name);
        grCustomStageSssRenameDispose();
        grCustomStageSssManageOpen(controller, started ? 3 : 4);
        grCustomStageSssManageSelectionId = id;
        grCustomStageSssManageAction = 8;
        grCustomStageSssManageRefresh();
        return true;
    }
    if ((held & HSD_PAD_DPADLEFT) || pad->stickX < -40) direction = -1;
    else if ((held & HSD_PAD_DPADRIGHT) || pad->stickX > 40) direction = 1;
    else if ((held & HSD_PAD_DPADUP) || pad->stickY > 40) direction = -10;
    else if ((held & HSD_PAD_DPADDOWN) || pad->stickY < -40) direction = 10;
    if (direction != 0) {
        if (direction != grCustomStageSssManageDirection || grCustomStageSssManageRepeat == 0) {
            row = grCustomStageSssRenameCursor / 10;
            col = grCustomStageSssRenameCursor % 10;
            if (direction == -1 || direction == 1) col = (col + 10 + direction) % 10;
            else row = (row + 4 + direction / 10) % 4;
            grCustomStageSssRenameCursor = row * 10 + col;
            grCustomStageSssManageRepeat = direction != grCustomStageSssManageDirection ? 18 : 6;
            lbAudioAx_80024030(2);
        } else --grCustomStageSssManageRepeat;
    } else grCustomStageSssManageRepeat = 0;
    grCustomStageSssManageDirection = direction;
    if (trigger & HSD_PAD_L) grCustomStageSssRenameLower = !grCustomStageSssRenameLower;
    if (trigger & HSD_PAD_X) grCustomStageSssRenameEdit(38);
    else if (trigger & HSD_PAD_Y) grCustomStageSssRenameEdit(39);
    else if (trigger & HSD_PAD_A) {
        if (!grCustomStageSssRenameEdit(grCustomStageSssRenameCursor)) lbAudioAx_80024030(3);
    }
    grCustomStageSssRenameRefresh();
    return true;
}

static void grCustomStageSssMusicPublish(void)
{
    const GrCustomEditMusicPreferences* draft = mnCustomMusicDraft();
    int i;
    grCustomStageSssMusicState = mnCustomMusicState();
    grCustomStageSssMusicMode = draft->mode;
    grCustomStageSssMusicCount = draft->count;
    grCustomStageSssMusicStageId = draft->stage_id_hash;
    grCustomStageSssMusicResult = mnCustomMusicError();
    grCustomStageSssMusicPreviewKey = grCustomMusicPreviewKey();
    for (i = 0; i < GR_CUSTOM_EDIT_MAX_MUSIC_TRACKS; ++i)
        grCustomStageSssMusicKeys[i] = draft->track_keys[i];
}

static s32 grCustomStageSssMusicFindTrack(u32 key)
{
    u16 i;
    for (i = 0; i < grCustomMusicTrackCount(); ++i)
        if (grCustomMusicTrackKey(i) == key) return i;
    return -1;
}

static u32 grCustomStageSssMusicRowKey(u16 row)
{
    u16 count = grCustomMusicTrackCount();
    if (row < 2) return 0;
    row -= 2;
    if (row < count) return grCustomMusicTrackKey(row);
    row -= count;
    return row < grCustomStageSssMusicMissingCount ?
        grCustomStageSssMusicMissing[row] : 0;
}

static void grCustomStageSssMusicLabel(int index, const char* label, GXColor color)
{
    HSD_Text* text = grCustomStageSssMusicTexts[index];
    char safe[100];
    f32 scale;
    if (text == NULL) return;
    grCustomStageSssSafeLabel(safe, label, false);

    /* Each music box owns one subtext. Rebuild it inside its existing buffer:
     * the retail replacement API budgets both the old and new label when it
     * grows, fragmenting the shared 18 KiB SIS arena during preview browsing.
     * SafeLabel caps encoded text at 100 bytes; the entry header/terminators
     * add 17, so this always fits the original 128-byte allocation. */
    HSD_SisLib_803A7664(text);
    grCustomStageSssMusicEntries[index] = grCustomStageSssAddLabel(
        text, 8, index >= 3 ? -6 : 6, safe);
    scale = index == 1 ? 0.60F : index == 2 ? 0.43F :
        index >= 4 && index < 9 ? 0.46F :
        index == 9 || index == 10 ? 0.36F : index == 11 ? 0.40F : 0.38F;
    HSD_SisLib_803A7548(text, grCustomStageSssMusicEntries[index], scale, scale);
    HSD_SisLib_803A74F0(text, grCustomStageSssMusicEntries[index], &color);
}

static void grCustomStageSssMusicRefresh(void)
{
    GXColor white = { 235, 244, 250, 255 };
    GXColor accent = { 118, 236, 218, 255 };
    GXColor dim = { 142, 154, 168, 255 };
    GXColor row_color = { 28, 44, 64, 255 };
    GXColor selected = { 46, 87, 107, 255 };
    GXColor clear = { 0, 0, 0, 0 };
    const GrCustomEditMusicPreferences* draft = mnCustomMusicDraft();
    const MnCustomStageCatalogEntry* stage = mnCustomStageCatalogGet(
        mnCustomStageCatalogFind(grCustomStageSssManageSelectionId));
    u16 total = 2 + grCustomMusicTrackCount() + grCustomStageSssMusicMissingCount;
    u8 state = mnCustomMusicState();
    bool busy = state == MN_CUSTOM_MUSIC_SAVING || state == MN_CUSTOM_MUSIC_RELOADING;
    int i, row, track;
    u32 key;
    bool checked;
    char text[100];
    const char* name;
    grCustomStageSssMusicPublish();
    grCustomStageSssMusicLabel(1, busy ? "SAVING MUSIC" :
        state == MN_CUSTOM_MUSIC_ERROR ? "COULD NOT SAVE MUSIC" : "STAGE MUSIC", accent);
    grCustomStageSssMusicLabel(2, stage != NULL ? stage->name : "STAGE", white);
    if (busy) {
        grCustomStageSssMusicLabel(3, "SAVING MUSIC TO SLOT A", white);
    } else {
        sprintf(text, "%s   %d OF 16 SONGS   %d OF %d", draft->mode == GR_CUSTOM_EDIT_MUSIC_PLAYLIST ?
            "PLAYLIST" : draft->mode == GR_CUSTOM_EDIT_MUSIC_RANDOM ? "RANDOM" : "DEFAULT",
            draft->count, grCustomStageSssMusicCursor + 1, total);
        grCustomStageSssMusicLabel(3, text, white);
    }
    for (i = 0; i < GR_CUSTOM_SSS_MUSIC_VISIBLE_ROWS; ++i) {
        row = grCustomStageSssMusicScroll + i;
        if (grCustomStageSssMusicTexts[4 + i] == NULL) continue;
        if (busy || row >= total) {
            grCustomStageSssMusicTexts[4 + i]->bg_color = clear;
            grCustomStageSssMusicLabel(4 + i, "", white);
            continue;
        }
        key = grCustomStageSssMusicRowKey(row);
        checked = row == 0 ? draft->mode == GR_CUSTOM_EDIT_MUSIC_DEFAULT :
            row == 1 ? draft->mode == GR_CUSTOM_EDIT_MUSIC_RANDOM : mnCustomMusicContains(key);
        track = grCustomStageSssMusicFindTrack(key);
        name = row == 0 ? "DEFAULT - GAME MUSIC" :
            row == 1 ? "RANDOM - ALL SONGS" :
            track >= 0 ? grCustomMusicTrackName(track) : "UNAVAILABLE SAVED SONG";
        sprintf(text, "%s %.36s", checked ? "ON" : "  ", name);
        grCustomStageSssMusicTexts[4 + i]->bg_color =
            row == grCustomStageSssMusicCursor ? selected : row_color;
        grCustomStageSssMusicLabel(4 + i, text, row == grCustomStageSssMusicCursor ? accent :
            (row >= 2 && track < 0 ? dim : white));
    }
    grCustomStageSssMusicLabel(9, busy ? "PLEASE WAIT" : "STICK OR D-PAD BROWSE", dim);
    track = grCustomStageSssMusicFindTrack(grCustomMusicPreviewKey());
    if (busy) text[0] = '\0';
    else if (state == MN_CUSTOM_MUSIC_ERROR && mnCustomMusicError() == GR_CUSTOM_EDIT_CARD_LIMIT)
        strcpy(text, "CARD FULL - REMOVE A COPY");
    else if (mnCustomMusicError() == GR_CUSTOM_EDIT_CARD_LIMIT)
        strcpy(text, "16 SONG LIMIT - REMOVE ONE");
    else if (mnCustomMusicError() == GR_CUSTOM_EDIT_CARD_INVALID_ARGUMENT)
        strcpy(text, "CHOOSE SONG OR MUSIC MODE");
    else if (state == MN_CUSTOM_MUSIC_ERROR)
        strcpy(text, "CHECK CARD IN SLOT A");
    else if (grCustomStageSssMusicNotice != 0)
        strcpy(text, "PREVIEW FAILED - TRY AGAIN");
    else if (track >= 0)
        sprintf(text, "PLAYING: %.32s", grCustomMusicTrackName(track));
    else strcpy(text, "SONGS HAVE AN EQUAL CHANCE");
    grCustomStageSssMusicLabel(10, text, accent);
    grCustomStageSssMusicLabel(11, busy ? "" : state == MN_CUSTOM_MUSIC_ERROR ?
        "A  RETRY SAVE     B  CANCEL" : "A SELECT   X LISTEN OR STOP", white);
    grCustomStageSssMusicLabel(12, busy || state == MN_CUSTOM_MUSIC_ERROR ? "" :
        "START SAVE B BACK L-R PAGE", dim);
}

static void grCustomStageSssMusicDispose(void)
{
    int i;
    /* Only a deliberate preview takes ownership of the music channel. Merely
     * opening or canceling this picker must not restart the menu song. */
    if (grCustomStageSssMusicPreviewTouched) {
        grCustomMusicStopPreview();
        grCustomMusicRestoreMenuMusic();
        grCustomStageSssMusicPreviewTouched = false;
    }
    for (i = 0; i < GR_CUSTOM_SSS_MUSIC_TEXT_COUNT; ++i) {
        if (grCustomStageSssMusicTexts[i] != NULL) {
            HSD_SisLib_803A5CC4(grCustomStageSssMusicTexts[i]);
            grCustomStageSssMusicTexts[i] = NULL;
        }
    }
    mnCustomMusicClose();
    grCustomStageSssMusicPublish();
}

static void grCustomStageSssMusicReturn(void)
{
    int controller = grCustomStageSssManageController;
    grCustomStageSssMusicDispose();
    /* Retry may have loaded a newer bank. Refresh the shared catalog before
     * another stage operation so its ordering/copies cannot become stale. */
    mnCustomStageCatalogBegin();
    grCustomStageSssManageOpen(controller, 6);
    grCustomStageSssManageAction = 4;
    grCustomStageSssManageRefresh();
}

static void grCustomStageSssMusicOpen(void)
{
    GXColor clear = { 0, 0, 0, 0 };
    GXColor panel = { 11, 21, 36, 252 };
    GXColor white = { 235, 244, 250, 255 };
    const GrCustomEditMusicPreferences* draft;
    HSD_Text* text;
    f32 y, height;
    int i, track;
    if (!mnCustomMusicOpen(grCustomStageSssManageSelectionId)) {
        lbAudioAx_80024030(3);
        return;
    }
    for (i = 0; i < GR_CUSTOM_SSS_MANAGE_TEXT_COUNT; ++i) {
        if (grCustomStageSssManageTexts[i] != NULL) {
            HSD_SisLib_803A5CC4(grCustomStageSssManageTexts[i]);
            grCustomStageSssManageTexts[i] = NULL;
        }
    }
    draft = mnCustomMusicDraft();
    grCustomStageSssMusicMissingCount = 0;
    grCustomStageSssMusicCursor = draft->mode == GR_CUSTOM_EDIT_MUSIC_RANDOM ? 1 : 0;
    for (i = 0; i < draft->count; ++i) {
        track = grCustomStageSssMusicFindTrack(draft->track_keys[i]);
        if (track < 0) grCustomStageSssMusicMissing[grCustomStageSssMusicMissingCount++] = draft->track_keys[i];
        else if (i == 0) grCustomStageSssMusicCursor = track + 2;
    }
    grCustomStageSssMusicScroll = grCustomStageSssMusicCursor / GR_CUSTOM_SSS_MUSIC_VISIBLE_ROWS * GR_CUSTOM_SSS_MUSIC_VISIBLE_ROWS;
    grCustomStageSssMusicNotice = 0;
    grCustomStageSssMusicPreviewTouched = false;
    grCustomStageSssManageRepeat = 0;
    grCustomStageSssManageDirection = 0;
    grCustomStageSssManageState = 5;
    grCustomStageSssManageWaitRelease = true;
    if (grCustomStageSssCatalogActive) {
        grCustomStageSssMusicRefresh();
        lbAudioAx_80024030(1);
        return;
    }
    for (i = 0; i < GR_CUSTOM_SSS_MUSIC_TEXT_COUNT; ++i) {
        if (i == 0) {
            grCustomStageSssMusicTexts[0] = grCustomStageSssCreateBox(
                grCustomStageSssManageTextContext, 28, 20, 584, 440, panel);
            continue;
        }
        height = 29;
        if (i == 1) { y = 34; height = 38; }
        else if (i == 2) { y = 78; height = 32; }
        else if (i == 3) { y = 116; }
        else if (i < 9) { y = 152 + (i - 4) * 36; height = 34; }
        else if (i == 9) { y = 336; }
        else if (i == 10) { y = 366; }
        else if (i == 11) { y = 399; }
        else { y = 430; }
        text = grCustomStageSssCreateBox(grCustomStageSssManageTextContext, 48, y, 544, height, clear);
        grCustomStageSssMusicTexts[i] = text;
        if (text == NULL) continue;
        text->default_alignment = 0;
        text->text_color = white;
        text->active_color = white;
    }
    grCustomStageSssMusicRefresh();
    lbAudioAx_80024030(1);
}

static bool grCustomStageSssMusicTick(void)
{
    HSD_PadStatus* pad;
    u32 held, trigger, key, previous_preview = grCustomMusicPreviewKey();
    u8 previous_state = mnCustomMusicState();
    int controller = grCustomStageSssManageController;
    int direction = 0, cursor;
    int total = 2 + grCustomMusicTrackCount() + grCustomStageSssMusicMissingCount;
    bool accepted;
    mnCustomMusicPump();
    grCustomMusicPumpPreview();
    if (mnCustomMusicState() == MN_CUSTOM_MUSIC_SAVED) {
        grCustomStageSssMusicReturn();
        lbAudioAx_80024030(1);
        return true;
    }
    if (previous_state != mnCustomMusicState() || previous_preview != grCustomMusicPreviewKey())
        grCustomStageSssMusicRefresh();
    if (mnCustomMusicState() == MN_CUSTOM_MUSIC_SAVING ||
        mnCustomMusicState() == MN_CUSTOM_MUSIC_RELOADING) return true;
    if (controller < 0 || controller >= 4) return true;
    pad = &HSD_PadCopyStatus[controller];
    held = pad->button | HSD_PadMasterStatus[controller].button;
    trigger = pad->trigger | HSD_PadMasterStatus[controller].trigger;
    if (grCustomStageSssManageWaitRelease) {
        if ((held & (HSD_PAD_A | HSD_PAD_B | HSD_PAD_Y | HSD_PAD_X | HSD_PAD_START)) == 0)
            grCustomStageSssManageWaitRelease = false;
        return true;
    }
    if (trigger & HSD_PAD_B) {
        grCustomStageSssMusicReturn();
        lbAudioAx_80024030(0);
        return true;
    }
    if (mnCustomMusicState() == MN_CUSTOM_MUSIC_ERROR) {
        if (trigger & HSD_PAD_A) {
            mnCustomMusicRetry();
            grCustomStageSssMusicRefresh();
        }
        return true;
    }
    if (trigger & HSD_PAD_START) {
        mnCustomMusicSave();
        grCustomStageSssMusicRefresh();
        return true;
    }
    if ((held & HSD_PAD_DPADUP) || pad->stickY > 40) direction = -1;
    else if ((held & HSD_PAD_DPADDOWN) || pad->stickY < -40) direction = 1;
    cursor = grCustomStageSssMusicCursor;
    if (direction != 0) {
        if (direction != grCustomStageSssManageDirection || grCustomStageSssManageRepeat == 0) {
            cursor = (cursor + total + direction) % total;
            grCustomStageSssManageRepeat = direction != grCustomStageSssManageDirection ? 18 : 6;
        } else --grCustomStageSssManageRepeat;
    } else grCustomStageSssManageRepeat = 0;
    grCustomStageSssManageDirection = direction;
    if (trigger & HSD_PAD_L) cursor = cursor >= GR_CUSTOM_SSS_MUSIC_VISIBLE_ROWS ? cursor - GR_CUSTOM_SSS_MUSIC_VISIBLE_ROWS : 0;
    else if (trigger & HSD_PAD_R) cursor = cursor + GR_CUSTOM_SSS_MUSIC_VISIBLE_ROWS < total ? cursor + GR_CUSTOM_SSS_MUSIC_VISIBLE_ROWS : total - 1;
    if (cursor != grCustomStageSssMusicCursor) {
        grCustomStageSssMusicCursor = cursor;
        if (cursor < grCustomStageSssMusicScroll) grCustomStageSssMusicScroll = cursor;
        else if (cursor >= grCustomStageSssMusicScroll + GR_CUSTOM_SSS_MUSIC_VISIBLE_ROWS) grCustomStageSssMusicScroll = cursor - GR_CUSTOM_SSS_MUSIC_VISIBLE_ROWS + 1;
        grCustomStageSssMusicNotice = 0;
        lbAudioAx_80024030(2);
        grCustomStageSssMusicRefresh();
    }
    key = grCustomStageSssMusicRowKey(grCustomStageSssMusicCursor);
    if (trigger & HSD_PAD_X) {
        if (grCustomMusicPreviewKey() != 0 &&
            (key == 0 || key == grCustomMusicPreviewKey())) {
            grCustomMusicStopPreview();
            grCustomStageSssMusicNotice = 0;
        } else if (key != 0 && grCustomMusicPreview(key)) {
            grCustomStageSssMusicPreviewTouched = true;
            grCustomStageSssMusicNotice = 0;
        } else {
            grCustomStageSssMusicNotice = 1;
            lbAudioAx_80024030(3);
        }
        grCustomStageSssMusicRefresh();
    }
    if (trigger & HSD_PAD_A) {
        accepted = grCustomStageSssMusicCursor < 2 ?
            mnCustomMusicSetMode(grCustomStageSssMusicCursor == 0 ?
                GR_CUSTOM_EDIT_MUSIC_DEFAULT : GR_CUSTOM_EDIT_MUSIC_RANDOM) : mnCustomMusicToggle(key);
        lbAudioAx_80024030(accepted ? 1 : 3);
        grCustomStageSssMusicNotice = 0;
        grCustomStageSssMusicRefresh();
    }
    return true;
}

/* Menu text uses Melee's proportional SIS font. The scale here is a menu
 * type ramp: 1.0 is 12 pixels; it never shrinks to squeeze a long label. */
static void grCustomStageSssText(const char* value, f32 x, f32 y, f32 scale,
                               f32 width, GrCustomMenuColor color)
{
    static const GXColor colors[] = {
        { 7, 12, 16, 255 }, { 10, 16, 20, 255 },
        { 242, 247, 244, 255 }, { 165, 185, 188, 255 },
        { 255, 212, 71, 255 }, { 126, 239, 234, 255 },
        { 102, 214, 139, 255 }, { 236, 100, 101, 255 },
        { 200, 209, 211, 255 }, { 152, 120, 203, 255 }
    };
    grCustomNativeMenuText(value, x, y, scale * 12.0F, width, colors[color]);
}

static void grCustomStageSssDrawHint(GrCustomMenuButton button, const char* label,
                                     f32 x, f32 y, f32 width)
{
    grCustomMenuButtonIcon(button, x + 16, y + 9, 0.75F);
    grCustomStageSssText(label, x + 40, y, 1.5F, width - 40, GR_MENU_WHITE);
}

static void grCustomStageSssDrawBackdrop(void)
{
    /* Retail SSS background and frame remain visible. Only the inspector
     * receives a translucent surface; cards carry their own native borders. */
    grCustomMenuRect(GR_MENU_SAFE_LEFT, 330, GR_MENU_SAFE_WIDTH, 102, GR_MENU_INK, 220);
}

static void grCustomStageSssDrawModal(const char* title, const char* subtitle)
{
    grCustomMenuRect(0, 0, 640, 480, GR_MENU_INK, 225);
    grCustomMenuRect(GR_MENU_SAFE_LEFT, GR_MENU_SAFE_TOP,
        GR_MENU_SAFE_WIDTH, GR_MENU_SAFE_HEIGHT, GR_MENU_PANEL, 255);
    grCustomMenuOutline(GR_MENU_SAFE_LEFT, GR_MENU_SAFE_TOP,
        GR_MENU_SAFE_WIDTH, GR_MENU_SAFE_HEIGHT, GR_MENU_MUTED);
    grCustomMenuRect(GR_MENU_SAFE_LEFT, GR_MENU_SAFE_TOP, 3,
        GR_MENU_SAFE_HEIGHT, GR_MENU_CYAN, 255);
    grCustomStageSssText(title, 80, 65, 1.8F, 480, GR_MENU_CYAN);
    grCustomStageSssText(subtitle, 80, 94, 1.6F, 480, GR_MENU_WHITE);
    grCustomMenuRect(80, 116, 480, 1, GR_MENU_MUTED, 100);
}

static void grCustomStageSssDrawRename(void)
{
    char info[64], key[2];
    const char* label;
    f32 x, y, key_height, key_width;
    int i;
    grCustomStageSssDrawModal("RENAME STAGE", "");
    grCustomMenuRect(80, 88, 480, 25, GR_MENU_INK, 255);
    grCustomStageSssText(grCustomStageSssRenameLength ?
        (char*) grCustomStageSssRenameDraft : "Default name", 90, 96, 1.6F,
        460, grCustomStageSssRenameLength ? GR_MENU_WHITE : GR_MENU_MUTED);
    sprintf(info, "%d / 31 CHARACTERS", grCustomStageSssRenameLength);
    grCustomStageSssText(info, 80, 135, 1.25F, 250, GR_MENU_MUTED);
    grCustomStageSssDrawHint(GR_MENU_BUTTON_L,
        grCustomStageSssRenameLower ? "lowercase" : "UPPERCASE", 370, 137, 190);
    for (i = 0; i < 40; ++i) {
        x = 80 + (i % 10) * 48;
        y = 163 + (i / 10) * 40;
        grCustomMenuRect(x, y, 44, 33,
            i == grCustomStageSssRenameCursor ? GR_MENU_AMBER : GR_MENU_INK, 255);
        key[0] = grCustomStageSssRenameKey(i, grCustomStageSssRenameLower);
        key[1] = '\0';
        label = i == 36 ? "SPACE" : i == 38 ? "DEL" : i == 39 ? "CLEAR" : key;
        key_height = i >= 36 ? 12.0F : 20.0F;
        key_width = grCustomNativeMenuMeasure(label, key_height);
        grCustomStageSssText(label, x + (44.0F - key_width) / 2.0F,
            y + (33.0F - key_height) / 2.0F, key_height / 12.0F, 42,
            i == grCustomStageSssRenameCursor ? GR_MENU_INK : GR_MENU_WHITE);
    }
    grCustomStageSssDrawHint(GR_MENU_BUTTON_STICK, "CHOOSE", 80, 350, 152);
    grCustomStageSssDrawHint(GR_MENU_BUTTON_A, "TYPE", 244, 350, 152);
    grCustomStageSssDrawHint(GR_MENU_BUTTON_X, "DELETE", 408, 350, 152);
    grCustomStageSssDrawHint(GR_MENU_BUTTON_Y, "CLEAR", 80, 385, 152);
    grCustomStageSssDrawHint(GR_MENU_BUTTON_START, "SAVE", 244, 385, 152);
    grCustomStageSssDrawHint(GR_MENU_BUTTON_B, "CANCEL", 408, 385, 152);
    grCustomStageSssText("STICK OR D-PAD TO MOVE", 80, 415, 1.2F, 480, GR_MENU_MUTED);
}

static void grCustomStageSssDrawMusic(const MnCustomStageCatalogEntry* stage)
{
    const GrCustomEditMusicPreferences* draft = mnCustomMusicDraft();
    int total = 2 + grCustomMusicTrackCount() + grCustomStageSssMusicMissingCount;
    int state = mnCustomMusicState();
    bool busy = state == MN_CUSTOM_MUSIC_SAVING || state == MN_CUSTOM_MUSIC_RELOADING;
    int i, row, track;
    u32 key;
    bool checked, selected;
    f32 y;
    char info[100];
    const char* name;
    grCustomStageSssDrawModal(busy ? "SAVING MUSIC" :
        state == MN_CUSTOM_MUSIC_ERROR ? "COULD NOT SAVE MUSIC" : "STAGE MUSIC",
        stage != NULL ? stage->name : "Stage");
    if (busy) {
        grCustomStageSssText("SAVING TO MEMORY CARD IN SLOT A", 80, 155, 1.5F, 480, GR_MENU_WHITE);
        grCustomStageSssText("PLEASE WAIT", 80, 409, 1.4F, 480, GR_MENU_MUTED);
        return;
    }
    sprintf(info, "%s  %d / 16 SONGS", draft->mode == GR_CUSTOM_EDIT_MUSIC_PLAYLIST ?
        "PLAYLIST" : draft->mode == GR_CUSTOM_EDIT_MUSIC_RANDOM ? "RANDOM" : "DEFAULT", draft->count);
    grCustomStageSssText(info, 80, 134, 1.35F, 350, GR_MENU_MUTED);
    sprintf(info, "%d / %d", grCustomStageSssMusicCursor + 1, total);
    grCustomStageSssText(info, 470, 134, 1.35F, 90, GR_MENU_MUTED);
    for (i = 0; i < GR_CUSTOM_SSS_MUSIC_VISIBLE_ROWS; ++i) {
        row = grCustomStageSssMusicScroll + i;
        if (row >= total) break;
        key = grCustomStageSssMusicRowKey(row);
        checked = row == 0 ? draft->mode == GR_CUSTOM_EDIT_MUSIC_DEFAULT :
            row == 1 ? draft->mode == GR_CUSTOM_EDIT_MUSIC_RANDOM : mnCustomMusicContains(key);
        track = grCustomStageSssMusicFindTrack(key);
        name = row == 0 ? "Default - game music" : row == 1 ? "Random - all songs" :
            track >= 0 ? grCustomMusicTrackName(track) : "Unavailable saved song";
        selected = row == grCustomStageSssMusicCursor;
        y = 158 + i * 36;
        grCustomMenuRect(80, y, 480, 31, selected ? GR_MENU_AMBER : GR_MENU_INK, 255);
        grCustomMenuOutline(91, y + 9, 12, 12, selected ? GR_MENU_INK : GR_MENU_MUTED);
        if (checked) grCustomMenuRect(94, y + 12, 6, 6, selected ? GR_MENU_INK : GR_MENU_CYAN, 255);
        grCustomStageSssText(name, 115, y + 6, 1.5F, 433,
            selected ? GR_MENU_INK : row >= 2 && track < 0 ? GR_MENU_MUTED : GR_MENU_WHITE);
    }
    track = grCustomStageSssMusicFindTrack(grCustomMusicPreviewKey());
    if (state == MN_CUSTOM_MUSIC_ERROR && mnCustomMusicError() == GR_CUSTOM_EDIT_CARD_LIMIT)
        strcpy(info, "CARD FULL - REMOVE A COPY");
    else if (mnCustomMusicError() == GR_CUSTOM_EDIT_CARD_LIMIT)
        strcpy(info, "16 SONG LIMIT - REMOVE ONE");
    else if (mnCustomMusicError() == GR_CUSTOM_EDIT_CARD_INVALID_ARGUMENT)
        strcpy(info, "CHOOSE SONG OR MUSIC MODE");
    else if (state == MN_CUSTOM_MUSIC_ERROR) strcpy(info, "CHECK MEMORY CARD IN SLOT A");
    else if (grCustomStageSssMusicNotice != 0) strcpy(info, "PREVIEW FAILED - TRY AGAIN");
    else if (track >= 0) sprintf(info, "PLAYING: %.48s", grCustomMusicTrackName(track));
    else strcpy(info, "SELECTED SONGS HAVE AN EQUAL CHANCE");
    grCustomStageSssText(info, 80, 349, 1.3F, 480, GR_MENU_CYAN);
    if (state == MN_CUSTOM_MUSIC_ERROR) {
        grCustomStageSssDrawHint(GR_MENU_BUTTON_A, "RETRY SAVE", 80, 409, 232);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_B, "CANCEL", 328, 409, 232);
    } else {
        grCustomStageSssDrawHint(GR_MENU_BUTTON_A, "SELECT", 80, 377, 152);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_X, "LISTEN / STOP", 244, 377, 316);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_START, "SAVE", 80, 409, 152);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_B, "BACK", 244, 409, 152);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_LR, "PAGE", 408, 409, 152);
    }
}

static void grCustomStageSssDrawManage(const MnCustomStageCatalogEntry* stage)
{
    static const char* labels[10] = { "DUPLICATE STAGE", "DELETE STAGE", "", "",
        "STAGE MUSIC", "BACK", "EDIT STAGE", "MOVE STAGE", "RENAME STAGE", "CAMERA" };
    int index = mnCustomStageCatalogFind(grCustomStageSssManageSelectionId);
    int i, action, state = grCustomStageSssManageState;
    bool selected;
    f32 y;
    grCustomStageSssDrawModal(grCustomStageSssMenuTitle != NULL ?
        grCustomStageSssMenuTitle : "STAGE OPTIONS", grCustomStageSssPresentationName(stage));
    if (state == 1) {
        for (i = 0; i < 8; ++i) {
            action = grCustomStageSssManageActionAtRow(i, index);
            if (action < 0) break;
            selected = action == grCustomStageSssManageAction;
            y = 130 + i * 28;
            grCustomMenuRect(80, y, 480, 26, selected ? GR_MENU_AMBER : GR_MENU_INK, 255);
            grCustomStageSssText(action == 9 ?
                (grCustomTestLaunchGetCameraMode() == GR_CUSTOM_TEST_CAMERA_WHOLE_STAGE ?
                    "CAMERA: WHOLE STAGE" : "CAMERA: NORMAL") : labels[action], 94, y + 4, 1.5F, 452,
                selected ? GR_MENU_INK : GR_MENU_WHITE);
        }
        grCustomStageSssText(grCustomStageSssMenuDetail, 80, 369, 1.3F, 480, GR_MENU_MUTED);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_DPAD, "CHOOSE", 80, 409, 152);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_A, "OK", 244, 409, 152);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_B, "BACK", 408, 409, 152);
    } else {
        grCustomStageSssText(grCustomStageSssMenuMessage, 80, 172, 1.8F, 480,
            state == 2 || state == 4 || state == 10 ? GR_MENU_AMBER : GR_MENU_WHITE);
        grCustomStageSssText(grCustomStageSssMenuDetail, 80, 208, 1.4F, 480, GR_MENU_MUTED);
        if (state == 2 || state == 4 || state == 10) {
            grCustomStageSssDrawHint(GR_MENU_BUTTON_A, state == 2 ? "DELETE" : "RETRY", 80, 409, 232);
            grCustomStageSssDrawHint(GR_MENU_BUTTON_B, state == 2 ? "KEEP STAGE" : "BACK", 328, 409, 232);
        } else grCustomStageSssText("PLEASE WAIT", 80, 409, 1.4F, 480, GR_MENU_MUTED);
    }
}

/* Keep browsing focused on stage art and names. Z taps toggle this sheet;
 * holding Z previews it until release. Browsing has no persistent prompts. */
static void grCustomStageSssDrawHelp(const MnCustomStageCatalogEntry* entry)
{
    char status[96];
    bool moving = grCustomStageSssManageState == 7;
    grCustomStageSssDrawModal(moving ? "Move a stage" : "Stage controls",
        entry != NULL ? entry->name : "No stage highlighted");
    if (moving) {
        grCustomStageSssDrawHint(GR_MENU_BUTTON_STICK, "Move position", 80, 145, 480);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_A, "Drop stage", 80, 192, 480);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_B, "Cancel move", 80, 239, 480);
        grCustomStageSssText("Stages stay in their source folder.", 80, 310, 1.5F, 480, GR_MENU_MUTED);
    } else {
        grCustomStageSssDrawHint(GR_MENU_BUTTON_A, "Play stage", 80, 136, 232);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_Y, "Stage options", 328, 136, 232);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_START, "Play / random", 80, 174, 232);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_X, "Move stage", 328, 174, 232);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_DPAD_LR, "Choose skin", 80, 212, 232);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_LR, "Change folder", 328, 212, 232);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_CSTICK, "Up: stage on/off", 80, 250, 232);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_DPAD, "Up: skin on/off", 328, 250, 232);
        grCustomStageSssDrawHint(GR_MENU_BUTTON_DPAD_DOWN, "All stages on/off", 80, 288, 480);
        grCustomStageSssText("On/off controls inclusion in random selection.", 80, 324, 1.3F, 480, GR_MENU_MUTED);
        grCustomStageSssText("Move off the stages, then Start for random.", 80, 350, 1.3F, 480, GR_MENU_WHITE);
        sprintf(status, "%d of %d stages enabled for random", grCustomStageSssRandomPlayableCount(), mnCustomStageCatalogCount());
        grCustomStageSssText(status, 80, 377, 1.3F, 480, GR_MENU_MUTED);
    }
    grCustomStageSssDrawHint(GR_MENU_BUTTON_Z, "Tap to toggle / hold to view", 80, 409, 480);
}

static int grCustomStageSssRetailNameForEntry(const MnCustomStageCatalogEntry* entry)
{
    /* MnSlMap.usd title animation indices, keyed by immutable external stage
     * ID. The packer rewrites stkind/x9 in mnStageSel_803F06D0 for its legacy
     * visible slots, so that table cannot identify an original title. */
    static const u8 title_by_stage[] = {
        0xFF, 0xFF, 0x0A, 0x0E, 0x00, 0x02, 0x06, 0x0C,
        0x08, 0x12, 0x10, 0x01, 0x03, 0x04, 0x05, 0x07,
        0x09, 0x0B, 0x13, 0x14, 0x15, 0xFF, 0x0D, 0x0F,
        0x11, 0x16, 0xFF, 0x17, 0x1A, 0x1B, 0x1C, 0x18,
        0x19
    };
    int asset, display, stage;
    if (entry == NULL || entry->editable) return -1;
    asset = entry->asset;
    if (asset < 0 || asset >= GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT) return -1;
    display = (asset / GR_CUSTOM_SSS_STAGE_SLOT_COUNT) * GR_CUSTOM_SSS_SLOT_COUNT +
              asset % GR_CUSTOM_SSS_STAGE_SLOT_COUNT;
    if (grCustomStageSssRouteKindBySlot[display] != GR_CUSTOM_SSS_ROUTE_ORIGINAL)
        return -1;
    /* A selected skin may use another external stage ID. The catalog parent
     * remains the source of the title; imported routes never borrow this art. */
    stage = grCustomStageLoadIdByPackageEntry[asset];
    if (stage >= sizeof(title_by_stage) || title_by_stage[stage] == 0xFF)
        return -1;
    return 20 * title_by_stage[stage];
}

static void grCustomStageSssDrawRetailName(void)
{
    const MnCustomStageCatalogEntry* entry;
    HSD_ImageDesc* image;
    GXTexObj texture;
    int frame;
    f32 width, height = 56.0F;
    grCustomStageSssRetailNameDrawn = false;
    if (grCustomStageSssRetailNameModel == NULL ||
        grCustomStageSssRetailNameTexture == NULL || grCustomStageSssHelpVisible ||
        grCustomTestLaunchIsActive() || !mnStageSel_CustomCatalogPresentationReady() ||
        (grCustomStageSssManageState != 0 && grCustomStageSssManageState != 7 &&
         grCustomStageSssManageState != 8)) return;
    entry = grCustomStageSssCatalogEntry(grCustomStageSssCurrentPage, mnStageSel_804D6CAE);
    frame = grCustomStageSssRetailNameForEntry(entry);
    if (frame < 0) return;
    if (frame != grCustomStageSssRetailNameFrame) {
        HSD_JObjReqAnimAll(grCustomStageSssRetailNameModel, 0.0F);
        HSD_JObjReqAnimAllByFlags(grCustomStageSssRetailNameModel, 0x10, frame);
        HSD_JObjAnimAll(grCustomStageSssRetailNameModel);
        HSD_ForeachAnim(grCustomStageSssRetailNameModel, JOBJ_TYPE, ALL_TYPE_MASK,
            HSD_AObjStopAnim, AOBJ_ARG_AOV, 0, 0);
        grCustomStageSssRetailNameFrame = frame;
    }
    image = grCustomStageSssRetailNameTexture->imagedesc;
    if (image == NULL || DP(void, image->image_ptr) == NULL || image->width == 0 ||
        image->height == 0 || image->format != GX_TF_I4) return;
    width = height * image->width / image->height;
    if (width > 480.0F) {
        height *= 480.0F / width;
        width = 480.0F;
    }
    /* grCustomMenuDraw supplies the 640x480 projection. Stock I4 intensity is
     * the alpha mask, leaving the native backdrop visible around the letters. */
    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    GXSetNumChans(0);
    GXSetNumTexGens(1);
    GXSetTexCoordGen2(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY,
        GX_DISABLE, GX_PTIDENTITY);
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR_NULL);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ONE);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GXInitTexObj(&texture, DP(void, image->image_ptr), image->width, image->height,
        image->format, GX_CLAMP, GX_CLAMP, GX_DISABLE);
    GXLoadTexObj(&texture, GX_TEXMAP0);
    GXBegin(GX_QUADS, GX_VTXFMT0, 4);
    GXPosition3f32(80, 334, 0); GXTexCoord2f32(0, 0);
    GXPosition3f32(80 + width, 334, 0); GXTexCoord2f32(1, 0);
    GXPosition3f32(80 + width, 334 + height, 0); GXTexCoord2f32(1, 1);
    GXPosition3f32(80, 334 + height, 0); GXTexCoord2f32(0, 1);
    GXEnd();
    grCustomStageSssRetailNameDrawn = true;
}

static void grCustomStageSssDrawContent(void)
{
    const MnCustomStageCatalogEntry* entry;
    int i, index, folder, visible_count, state = grCustomStageSssManageState;
    f32 x, y, half_width, half_height;
    char info[96];
    if (state != 0 && state != 7 && state != 8) {
        entry = mnCustomStageCatalogGet(mnCustomStageCatalogFind(grCustomStageSssManageSelectionId));
        if (state == 11) grCustomStageSssDrawRename();
        else if (state == 5) grCustomStageSssDrawMusic(entry);
        else grCustomStageSssDrawManage(entry);
        return;
    }
    index = mnCustomStageCatalogIndexAt(grCustomStageSssCurrentPage, mnStageSel_804D6CAE, grCustomStageSssLogicalSlotsPerPage);
    entry = mnStageSel_804D6CAE < grCustomStageSssLogicalSlotsPerPage ? mnCustomStageCatalogGet(index) : NULL;
    if (grCustomStageSssHelpVisible) {
        grCustomStageSssDrawHelp(entry);
        return;
    }
    folder = mnCustomStageCatalogPageFolder(grCustomStageSssCurrentPage, grCustomStageSssLogicalSlotsPerPage);
    grCustomStageSssText(mnCustomStageCatalogFolderName(folder), 80, 53, 2.0F, 480, GR_MENU_WHITE);
    visible_count = mnCustomStageCatalogFolderCount(folder);
    half_width = GR_CUSTOM_SSS_GRID_HALF_WIDTH * (96.0F / 8.64F);
    half_height = GR_CUSTOM_SSS_GRID_HALF_HEIGHT * (64.17F / 6.30F);
    if (mnStageSel_CustomCatalogPresentationReady()) {
        for (i = 0; i < visible_count; ++i) {
            int tile_index = mnCustomStageCatalogIndexAt(grCustomStageSssCurrentPage, i, grCustomStageSssLogicalSlotsPerPage);
            const MnCustomStageCatalogEntry* tile = mnCustomStageCatalogGet(tile_index);
            if (tile == NULL) continue;
            grCustomStageSssWorldToCanvas(grCustomStageSssGridWorldCenterBySlot[i][0],
                grCustomStageSssGridWorldCenterBySlot[i][1], &x, &y);
            if (grCustomStageSssEditBadge(tile) != NULL) {
                grCustomMenuRect(x - half_width + 2, y - half_height + 2, 8, 8, GR_MENU_INK, 245);
                grCustomMenuRect(x - half_width + 4, y - half_height + 4, 4, 4, GR_MENU_CYAN, 255);
            }
            if (!mnCustomStageCatalogRandomEnabled(tile_index)) {
                /* A small bar remains legible even in a very large Custom grid. */
                grCustomMenuRect(x + half_width - 12, y - half_height + 2, 10, 8, GR_MENU_INK, 245);
                grCustomMenuRect(x + half_width - 10, y - half_height + 5, 6, 2, GR_MENU_WHITE, 255);
            }
        }
    }
    if (!mnStageSel_CustomCatalogPresentationReady()) {
        grCustomStageSssText(mnCustomStageCatalogStatus() == MN_CUSTOM_CATALOG_ERROR ?
            "Could not load stages" : "Loading stages", 80, 345, 2.2F, 480, GR_MENU_WHITE);
        if (mnCustomStageCatalogStatus() == MN_CUSTOM_CATALOG_ERROR) {
            grCustomStageSssDrawHint(GR_MENU_BUTTON_A, "Retry", 80, 409, 232);
            grCustomStageSssDrawHint(GR_MENU_BUTTON_B, "Back", 328, 409, 232);
        } else grCustomStageSssText("Reading memory card in Slot A", 80, 394, 1.5F, 480, GR_MENU_MUTED);
        return;
    }
    if (!grCustomStageSssRetailNameDrawn)
        grCustomStageSssText(entry != NULL ? entry->name : "Random stage",
            80, 352, 2.3F, 480, GR_MENU_WHITE);
    if (folder == MN_CUSTOM_FOLDER_CUSTOM && mnCustomStageCatalogFolderCount(folder) == 0) {
        grCustomStageSssText("No custom stages yet", 80, 156, 2.0F, 480, GR_MENU_WHITE);
        grCustomStageSssText("Copy a supported stage from its options.", 80, 198, 1.5F, 480, GR_MENU_WHITE);
    }
    if (state == 8) {
        grCustomStageSssText(grCustomStageSssOrganizerPending == 2 ? "Saving random choices" : "Saving stage order",
            80, 394, 1.5F, 480, GR_MENU_CYAN);
        return;
    }
    if (state == 7) {
        grCustomStageSssText("Moving stage", 80, 394, 1.5F, 480, GR_MENU_AMBER);
    } else if (grCustomStageSssSkinNoticeFrames) {
        grCustomStageSssText(grCustomStageSssSkinNotice, 80, 394, 1.5F, 480, GR_MENU_AMBER);
    } else if (entry != NULL && !grCustomStageSssEntryPlayable(entry)) {
        grCustomStageSssText("Native adapter unavailable", 80, 394, 1.5F, 480, GR_MENU_AMBER);
    } else if (entry != NULL && !entry->editable && grCustomStageSssSkinCount(entry->asset) > 1) {
        if (grCustomStageSssRandomSkin(entry->asset)) {
            sprintf(info, "Random skin (%d)", grCustomStageSssSkinRandomCount(entry->asset));
            grCustomStageSssText(info, 80, 394, 1.5F, 480, GR_MENU_WHITE);
        } else {
            bool enabled = mnCustomStageCatalogSkinRandomEnabled(grCustomStageSssSkinAsset(entry->asset));
            /* Keep inclusion visible even when a long skin name is ellipsized. */
            grCustomStageSssText(grCustomStageSssSkinName(entry->asset), 80, 394, 1.5F, 280, GR_MENU_WHITE);
            grCustomStageSssText(enabled ? "Skin random: On" : "Skin random: Off",
                372, 394, 1.5F, 188, enabled ? GR_MENU_MUTED : GR_MENU_AMBER);
        }
    } else if (entry != NULL) {
        grCustomStageSssText(entry->editable ? "Custom stage" :
            grCustomStageSssEditBadge(entry) != NULL ? "Available to copy and edit" : "Play only",
            80, 394, 1.5F, 480, GR_MENU_MUTED);
    }
    if (mnCustomStageCatalogOrderSaveError())
        grCustomStageSssText("Save retry: Y", 328, 414, 1.5F, 232, GR_MENU_AMBER);
    else if (mnCustomStageCatalogOrderPending())
        grCustomStageSssText("Saving order", 328, 414, 1.5F, 232, GR_MENU_MUTED);
    else if (entry != NULL && !mnCustomStageCatalogRandomEnabled(index))
        grCustomStageSssText("Excluded from random", 328, 414, 1.3F, 232, GR_MENU_MUTED);
}

static void grCustomStageSssDrawForeground(void)
{
    grCustomNativeMenuBegin();
    if (grCustomTestLaunchIsActive()) {
        grCustomMenuRect(0, 0, 640, 480, GR_MENU_INK, 255);
        grCustomStageSssText("Starting test stage", 80, 215, 2.0F, 480, GR_MENU_WHITE);
    } else grCustomStageSssDrawContent();
    /* Native SIS changes GX state: keep it last inside grCustomMenuDraw. */
    grCustomNativeMenuEnd();
}

static void grCustomStageSssDrawOverlay(HSD_GObj* gobj, intptr_t renderpass)
{
    (void) gobj;
    (void) renderpass;
    if (grCustomStageSssCatalogActive) {
        grCustomMenuDraw(grCustomStageSssDrawRetailName);
        /* Rebind the ordinary menu vertex/TEV state after drawing title art. */
        grCustomMenuDraw(grCustomStageSssDrawForeground);
    }
}

static bool grCustomStageSssEnterEditor(int controller)
{
#if GR_CUSTOM_EDIT_UI_ENABLED
    int package_entry = grCustomStageSssPackageEntryForSlot(mnStageSel_804D6CAE);
    const MnCustomStageCatalogEntry* entry = grCustomStageSssCatalogEntry(
        grCustomStageSssCurrentPage, mnStageSel_804D6CAE);
    if (entry == NULL || !entry->editable ||
        !grCustomStageSssSlotIsEditable(mnStageSel_804D6CAE)) return false;
    grCustomStageSssEditorEntryAttemptCount += 1;
    grCustomStageSssEditorEntryLastController = controller;
    grCustomStageSssEditorEntryLastStartSucceeded = 0;
    if (package_entry < 0 || !grCustomStageSssStartSelectedSlot(true)) return false;
    if (grCustomStageSssRandomIntent != SSS_RANDOM_NONE) {
        grCustomStageSssRandomIntent = SSS_RANDOM_EDIT;
        grCustomStageSssRandomController = controller;
        return true;
    }
    grCustomStageSssEditorEntryLastStartSucceeded = 1;
    grCustomEditUIRequestFromStageSelect(package_entry,
        grCustomStageMetaStageIndexBySssSlot[package_entry], controller);
    grCustomStageSssEditorEntryRequestCount += 1;
    return true;
#else
    (void) controller;
    return false;
#endif
}

static int grCustomStageSssManageChordController(void)
{
    int i;
    u32 held, trigger;
    for (i = 0; i < 4; ++i) {
        if (mnStageSel_804D50A0 >= 0 && i != mnStageSel_804D50A0) continue;
        held = HSD_PadCopyStatus[i].button | HSD_PadMasterStatus[i].button;
        trigger = HSD_PadCopyStatus[i].trigger | HSD_PadMasterStatus[i].trigger;
        if ((trigger & HSD_PAD_Y) != 0 ||
            ((held & HSD_PAD_Y) != 0 && (trigger & HSD_PAD_B) != 0)) return i;
    }
    return -1;
}

static void grCustomStageSssCatalogPoll(void)
{
    const MnCustomStageCatalogEntry* entry;
    u32 old_id = 0, focus;
    int index;
    entry = grCustomStageSssCatalogEntry(grCustomStageSssCurrentPage, mnStageSel_804D6CAE);
    if (entry != NULL) old_id = entry->id;
    mnCustomStageCatalogPump();
    grCustomStageSssCatalogStatus = mnCustomStageCatalogStatus();
    if (grCustomStageSssCatalogStatus == MN_CUSTOM_CATALOG_READY)
        grCustomStageSssPresentationReady = 1;
    grCustomStageSssCatalogResult = mnCustomStageCatalogError();
    grCustomStageSssOrderSavePending = mnCustomStageCatalogOrderPending();
    grCustomStageSssOrderSaveBusy = mnCustomStageCatalogOrderSaving();
    grCustomStageSssOrderSaveCount = mnCustomStageCatalogOrderSaveCount();
    grCustomStageSssCatalogCount = mnCustomStageCatalogCount();
    grCustomStageSssRandomPoolCount = grCustomStageSssRandomPlayableCount();
    if (grCustomStageSssCatalogRevision != mnCustomStageCatalogRevision()) {
        if (grCustomStageSssCatalogStatus == MN_CUSTOM_CATALOG_READY)
            grCustomStageSssEnsureSkinPools();
        for (index = 0; index < MN_CUSTOM_CATALOG_CAPACITY; ++index) {
            entry = mnCustomStageCatalogGet(index);
            grCustomStageSssCatalogId[index] = entry != NULL ? entry->id : 0;
            grCustomStageSssCatalogAsset[index] = entry != NULL ? entry->asset : 0xFFFF;
            grCustomStageSssCatalogRandomEnabled[index] = entry != NULL ? entry->random_enabled : 0;
            grCustomStageSssCatalogFolder[index] = entry != NULL ? entry->folder : 0xFF;
            grCustomStageSssCatalogPage[index] = mnCustomStageCatalogPageForIndex(index, grCustomStageSssLogicalSlotsPerPage);
            grCustomStageSssCatalogSlot[index] = mnCustomStageCatalogSlotForIndex(index, grCustomStageSssLogicalSlotsPerPage);
        }
        grCustomStageSssCatalogRevision = mnCustomStageCatalogRevision();
        grCustomStageSssPageCount = mnCustomStageCatalogPageCount(grCustomStageSssLogicalSlotsPerPage);
        if (grCustomStageSssPageCount == 0) grCustomStageSssPageCount = 1;
        focus = mnCustomStageCatalogTakeFocusId();
        if (focus == 0) focus = old_id;
        index = mnCustomStageCatalogFind(focus);
        if (index >= 0) {
            grCustomStageSssCurrentPage = mnCustomStageCatalogPageForIndex(index, grCustomStageSssLogicalSlotsPerPage);
            mnStageSel_804D6CAE = mnCustomStageCatalogSlotForIndex(index, grCustomStageSssLogicalSlotsPerPage);
            grCustomStageSssCursorSnapSlot = mnStageSel_804D6CAE;
            if (grCustomStageSssManageState != 0) grCustomStageSssManageSelectionId = focus;
        } else if (grCustomStageSssCurrentPage >= grCustomStageSssPageCount) {
            grCustomStageSssCurrentPage = grCustomStageSssPageCount - 1;
            mnStageSel_804D6CAE = GR_CUSTOM_SSS_CATALOG_NO_SLOT;
        }
        grCustomStageSssSelectedNameSlot = -1;
        grCustomStageSssDisplayedPage = -1;
        grCustomStageSssApplyPageVisuals();
        grCustomStageSssUpdateSelectedName();
        grCustomStageSssUpdatePageText();
        if (grCustomStageSssManageState != 0 && grCustomStageSssManageState < 7) grCustomStageSssManageRefresh();
    }
}

static int grCustomStageSssTriggerController(u32 mask)
{
    int i;
    for (i = 0; i < 4; ++i) {
        if (mnStageSel_804D50A0 >= 0 && i != mnStageSel_804D50A0) continue;
        if ((HSD_PadCopyStatus[i].trigger | HSD_PadMasterStatus[i].trigger) & mask) return i;
    }
    return -1;
}

static int grCustomStageSssGridPageTarget(int index, int direction, int count)
{
    int page = mnCustomStageCatalogPageForIndex(index, grCustomStageSssLogicalSlotsPerPage);
    int next_page = page + direction;
    int slot = mnCustomStageCatalogSlotForIndex(index, grCustomStageSssLogicalSlotsPerPage);
    int target;
    if (index < 0 || index >= count || next_page < 0 ||
        mnCustomStageCatalogPageFolder(page, grCustomStageSssLogicalSlotsPerPage) !=
        mnCustomStageCatalogPageFolder(next_page, grCustomStageSssLogicalSlotsPerPage)) return index;
    do {
        target = mnCustomStageCatalogIndexAt(next_page, slot, grCustomStageSssLogicalSlotsPerPage);
    } while (target < 0 && --slot >= 0);
    return target >= 0 ? target : index;
}

static int grCustomStageSssGridStepTarget(int index, int direction, int count)
{
    if (index < 0 || index >= count) return index;
    return mnCustomStageCatalogFolderStep(index, direction);
}

static bool grCustomStageSssBeginGrab(int controller)
{
    int index = mnCustomStageCatalogIndexAt(grCustomStageSssCurrentPage, mnStageSel_804D6CAE, grCustomStageSssLogicalSlotsPerPage);
    const MnCustomStageCatalogEntry* entry = mnCustomStageCatalogGet(index);
    if (mnStageSel_804D6CAE >= grCustomStageSssLogicalSlotsPerPage || entry == NULL ||
        !mnCustomStageCatalogBeginReorder(index)) {
        lbAudioAx_80024030(3);
        return false;
    }
    grCustomStageSssGrabbedStageId = entry->id;
    grCustomStageSssGrabIndex = index;
    grCustomStageSssManageSelectionId = entry->id;
    grCustomStageSssManageController = controller;
    grCustomStageSssManageState = 7;
    grCustomStageSssManageWaitRelease = true;
    grCustomStageSssManageRepeat = 0;
    grCustomStageSssManageDirection = 0;
    grCustomStageSssCursorSnapSlot = mnStageSel_804D6CAE;
    lbAudioAx_80024030(1);
    return true;
}


static void grCustomStageSssToggleStageRandom(int controller, u32 id)
{
    int index = mnCustomStageCatalogFind(id);
    if (index < 0) return;
    if (mnCustomStageCatalogToggleRandom(index)) {
        grCustomStageSssManageController = controller;
        grCustomStageSssManageSelectionId = id;
        grCustomStageSssCatalogPoll();
        grCustomStageSssUpdateControls();
        lbAudioAx_80024030(1);
    } else {
        if (mnCustomStageCatalogStatus() == MN_CUSTOM_CATALOG_ERROR)
            grCustomStageSssManageOpen(controller, 4);
        lbAudioAx_80024030(3);
    }
}

static bool grCustomStageSssStageRandomTick(int controller)
{
    const MnCustomStageCatalogEntry* entry;
    if (controller < 0 || controller >= 4 || grCustomStageSssManageState != 0 ||
        mnCustomStageCatalogBusy() || mnStageSel_804D6CAF != 0 ||
        grCustomStageSssHelpController >= 0 ||
        !mnStageSel_CustomCatalogPresentationReady()) return false;
    entry = grCustomStageSssCatalogEntry(grCustomStageSssCurrentPage, mnStageSel_804D6CAE);
    if (entry != NULL) grCustomStageSssToggleStageRandom(controller, entry->id);
    return true;
}

/* One update per logical SSS frame. The owner survives a tap-latched sheet;
 * modal cancellation suppresses the remaining held gesture and its release. */
static bool grCustomStageSssHelpTick(void)
{
    int controller = grCustomStageSssHelpController;
    bool held, cancel, was_active;
    bool blocked = (grCustomStageSssManageState != 0 &&
                    grCustomStageSssManageState != 7) ||
        mnCustomStageCatalogBusy() || mnStageSel_804D6CAF != 0 ||
        !mnStageSel_CustomCatalogPresentationReady();
    if (controller < 0) {
        if (blocked) return false;
        controller = grCustomStageSssManageState == 7 ?
            grCustomStageSssManageController : grCustomStageSssTriggerController(HSD_PAD_Z);
        if (controller < 0 || controller >= 4 ||
            !((HSD_PadCopyStatus[controller].trigger |
               HSD_PadMasterStatus[controller].trigger) & HSD_PAD_Z)) return false;
        grCustomStageSssHelpController = controller;
    }
    held = ((HSD_PadCopyStatus[controller].button |
             HSD_PadMasterStatus[controller].button) & HSD_PAD_Z) != 0;
    was_active = grCustomStageSssHelpVisible || grCustomStageSssHelp.held;
    cancel = blocked || ((HSD_PadCopyStatus[controller].trigger |
                          HSD_PadMasterStatus[controller].trigger) & HSD_PAD_B);
    grCustomStageSssHelpVisible = grCustomHelpUpdate(
        &grCustomStageSssHelp, held, 1.0F / 60.0F, cancel);
    if (!held && !grCustomStageSssHelpVisible)
        grCustomStageSssHelpController = -1;
    /* Modal input remains with its own handler. Otherwise consume both the
     * closing frame and unrelated actions while the sheet is visible. */
    return !blocked && (was_active || held || grCustomStageSssHelpVisible);
}

static bool grCustomStageSssOrganizerTick(void)
{
    HSD_PadStatus* pad;
    u32 held, trigger;
    int controller, index, target, direction = 0;
    bool started;
    if (grCustomStageSssManageState == 8) {
        if (mnCustomStageCatalogBusy()) return true;
        controller = grCustomStageSssManageController;
        grCustomStageSssGrabbedStageId = 0;
        grCustomStageSssOrganizerPending = 0;
        if (mnCustomStageCatalogStatus() == MN_CUSTOM_CATALOG_ERROR)
            grCustomStageSssManageOpen(controller, 4);
        else grCustomStageSssManageClose();
        return true;
    }
    if (grCustomStageSssManageState == 7) {
        controller = grCustomStageSssManageController;
        if (controller < 0 || controller >= 4) return true;
        pad = &HSD_PadCopyStatus[controller];
        held = pad->button | HSD_PadMasterStatus[controller].button;
        trigger = pad->trigger | HSD_PadMasterStatus[controller].trigger;
        if (grCustomStageSssManageWaitRelease) {
            if (!(held & (HSD_PAD_A | HSD_PAD_B | HSD_PAD_X | HSD_PAD_Y | HSD_PAD_Z | HSD_PAD_START)))
                grCustomStageSssManageWaitRelease = false;
            return true;
        }
        if (trigger & HSD_PAD_B) {
            mnCustomStageCatalogCancelReorder();
            grCustomStageSssCatalogPoll();
            grCustomStageSssGrabbedStageId = 0;
            grCustomStageSssManageClose();
            lbAudioAx_80024030(0);
            return true;
        }
        if (trigger & (HSD_PAD_A | HSD_PAD_X)) {
            started = mnCustomStageCatalogCommitReorder();
            if (!started) mnCustomStageCatalogCancelReorder();
            grCustomStageSssGrabbedStageId = 0;
            grCustomStageSssManageClose();
            grCustomStageSssCatalogPoll();
            lbAudioAx_80024030(started ? 1 : 3);
            return true;
        }
        index = mnCustomStageCatalogReorderIndex();
        if (index < 0) return true;
        target = index;
        if ((held & HSD_PAD_DPADLEFT) || pad->stickX < -40) direction = -1;
        else if ((held & HSD_PAD_DPADRIGHT) || pad->stickX > 40) direction = 1;
        else if ((held & HSD_PAD_DPADUP) || pad->stickY > 40) direction = -(s32) grCustomStageSssGridColumns;
        else if ((held & HSD_PAD_DPADDOWN) || pad->stickY < -40) direction = grCustomStageSssGridColumns;
        if (direction != 0) {
            if (direction != grCustomStageSssManageDirection || grCustomStageSssManageRepeat == 0) {
                target = grCustomStageSssGridStepTarget(index, direction, mnCustomStageCatalogCount());
                grCustomStageSssManageRepeat = direction != grCustomStageSssManageDirection ? 18 : 6;
            } else --grCustomStageSssManageRepeat;
        } else grCustomStageSssManageRepeat = 0;
        grCustomStageSssManageDirection = direction;
        if (trigger & HSD_PAD_L) target = grCustomStageSssGridPageTarget(index, -1, mnCustomStageCatalogCount());
        else if (trigger & HSD_PAD_R) target = grCustomStageSssGridPageTarget(index, 1, mnCustomStageCatalogCount());
        if (target != index && mnCustomStageCatalogPreviewReorder(target)) {
            grCustomStageSssGrabIndex = target;
            grCustomStageSssCatalogPoll();
            lbAudioAx_80024030(2);
        }
        return true;
    }
    if (grCustomStageSssManageState != 0 || mnCustomStageCatalogBusy() || mnStageSel_804D6CAF != 0) return false;
    controller = grCustomStageSssTriggerController(HSD_PAD_X | HSD_PAD_DPADUP | HSD_PAD_DPADDOWN);
    if (controller < 0) return false;
    trigger = HSD_PadCopyStatus[controller].trigger | HSD_PadMasterStatus[controller].trigger;
    if (trigger & HSD_PAD_DPADDOWN) {
        if (mnCustomStageCatalogToggleAllRandom()) {
            grCustomStageSssCatalogPoll();
            grCustomStageSssUpdateControls();
            lbAudioAx_80024030(1);
        } else {
            grCustomStageSssSkinNotice = "RANDOM PREFERENCE LIMIT: SAVE CHANGES FIRST";
            grCustomStageSssSkinNoticeFrames = 180;
            lbAudioAx_80024030(3);
        }
        return true;
    }
    if (trigger & HSD_PAD_X) {
        grCustomStageSssBeginGrab(controller);
        return true;
    }
    index = mnCustomStageCatalogIndexAt(grCustomStageSssCurrentPage, mnStageSel_804D6CAE, grCustomStageSssLogicalSlotsPerPage);
    if (mnStageSel_804D6CAE >= grCustomStageSssLogicalSlotsPerPage ||
        mnCustomStageCatalogGet(index) == NULL) return true;
    if (trigger & HSD_PAD_DPADUP) {
        started = grCustomStageSssToggleSkinRandom(mnCustomStageCatalogGet(index));
        grCustomStageSssCatalogPoll();
        lbAudioAx_80024030(started ? 1 : 3);
        return true;
    }

    return true;
}

/* Save once at the leave boundary. Keep the chosen logical identity so a
 * random action cannot reroll, and an asynchronous rebuild cannot retarget it. */
static bool grCustomStageSssBeginRandomFlush(int intent, u32 target,
                                           int controller, bool sound)
{
    if (grCustomStageSssRandomIntent != SSS_RANDOM_NONE) return true;
    if (controller < 0)
        controller = grCustomStageSssTriggerController(HSD_PAD_A | HSD_PAD_B | HSD_PAD_START);
    if (controller < 0) controller = 0;
    grCustomStageSssRandomIntent = intent;
    grCustomStageSssRandomTarget = target;
    grCustomStageSssRandomController = controller;
    grCustomStageSssRandomSound = sound;
    if (intent == SSS_RANDOM_MANAGE)
        grCustomStageSssRandomManageAction = grCustomStageSssManageAction;
    mnCustomStageCatalogFlushRandom();
    grCustomStageSssManageOpen(controller,
        mnCustomStageCatalogStatus() == MN_CUSTOM_CATALOG_ERROR ? 10 : 9);
    return true;
}

static bool grCustomStageSssRandomFlushTick(void)
{
    int intent, index, controller;
    u32 held, trigger;
    bool sound;
    if (grCustomStageSssManageState != 9 && grCustomStageSssManageState != 10)
        return false;
    if (mnCustomStageCatalogBusy()) return true;
    controller = grCustomStageSssRandomController;
    if (mnCustomStageCatalogStatus() == MN_CUSTOM_CATALOG_ERROR) {
        if (grCustomStageSssManageState != 10) {
            grCustomStageSssManageState = 10;
            grCustomStageSssManageWaitRelease = true;
            grCustomStageSssManageRefresh();
        }
        if (controller < 0 || controller >= 4) return true;
        held = HSD_PadCopyStatus[controller].button | HSD_PadMasterStatus[controller].button;
        trigger = HSD_PadCopyStatus[controller].trigger | HSD_PadMasterStatus[controller].trigger;
        if (grCustomStageSssManageWaitRelease) {
            if (!(held & (HSD_PAD_A | HSD_PAD_B | HSD_PAD_START)))
                grCustomStageSssManageWaitRelease = false;
            return true;
        }
        if (trigger & HSD_PAD_B) {
            grCustomStageSssRandomIntent = SSS_RANDOM_NONE;
            if (mnCustomStageCatalogCancelRandomFlush())
                grCustomStageSssManageClose();
            lbAudioAx_80024030(0);
        } else if ((trigger & HSD_PAD_A) && mnCustomStageCatalogRetry()) {
            grCustomStageSssManageState = 9;
            grCustomStageSssManageRefresh();
        }
        return true;
    }
    if (mnCustomStageCatalogStatus() != MN_CUSTOM_CATALOG_READY) return true;
    if (mnCustomStageCatalogDirty()) {
        mnCustomStageCatalogFlushRandom();
        return true;
    }
    intent = grCustomStageSssRandomIntent;
    sound = grCustomStageSssRandomSound;
    if (intent == SSS_RANDOM_PLAY || intent == SSS_RANDOM_EDIT || intent == SSS_RANDOM_MANAGE) {
        index = mnCustomStageCatalogFind(grCustomStageSssRandomTarget);
        if (index < 0) {
            grCustomStageSssRandomIntent = SSS_RANDOM_NONE;
            grCustomStageSssManageClose();
            lbAudioAx_80024030(3);
            return true;
        }
        grCustomStageSssCurrentPage = mnCustomStageCatalogPageForIndex(index, grCustomStageSssLogicalSlotsPerPage);
        mnStageSel_804D6CAE = mnCustomStageCatalogSlotForIndex(index, grCustomStageSssLogicalSlotsPerPage);
    } else if (intent != SSS_RANDOM_NONE && !mnCustomStageCatalogShutdown()) {
        return true;
    }
    grCustomStageSssRandomIntent = SSS_RANDOM_NONE;
    grCustomStageSssManageClose();
    if (intent == SSS_RANDOM_EDIT) grCustomStageSssEnterEditor(controller);
    else if (intent == SSS_RANDOM_PLAY) grCustomStageSssStartSelectedSlot(sound);
    else if (intent == SSS_RANDOM_MANAGE) {
        grCustomStageSssManageOpen(controller, 1);
        grCustomStageSssManageAction = grCustomStageSssRandomManageAction;
        grCustomStageSssManageActivate(index, controller);
    } else if (intent == SSS_RANDOM_BACK || intent == SSS_RANDOM_MAIN_MENU) {
        sfxBack();
        if (intent == SSS_RANDOM_MAIN_MENU) {
            lb_800145F4();
            HSD_GObjFree(mnStageSel_804D6C9C);
            mn_8022F268();
            gm_ChangeGameModeAfterCurrentScene(GM_MENU);
        }
        gm_801A4B60();
    }
    return true;
}

/* Packaged VS automatic selection must load the saved logical catalog before
 * choosing a stage. Commit through the same route as interactive A/START so
 * copy identity, protected-original state and music survive card teardown. */
static bool grCustomStageSssAutoRandomTick(void)
{
    int previous_slot;
    if (!grCustomStageSssAutoRandomPending) return false;
    if (mnCustomStageCatalogBusy()) return true;
    if (mnCustomStageCatalogStatus() == MN_CUSTOM_CATALOG_ERROR) {
        grCustomStageSssAutoRandomPending = false;
        grCustomStageSssManageOpen(mnStageSel_804D50A0 >= 0 ? mnStageSel_804D50A0 : 0, 4);
        return true;
    }
    if (mnCustomStageCatalogStatus() != MN_CUSTOM_CATALOG_READY ||
        grCustomStageSssRandomPlayableCount() == 0) {
        /* Keep the grid usable: the player can enable a tile with C-up, choose
         * it directly with A, or retry the card operation from Options. */
        grCustomStageSssAutoRandomPending = false;
        return false;
    }
    previous_slot = mnStageSel_804D6CAE;
    mnStageSel_804D6CAE = GR_CUSTOM_SSS_CATALOG_RANDOM_SLOT;
    if (grCustomStageSssStartSelectedSlot(false)) {
        grCustomStageSssAutoRandomPending = false;
        return true;
    }
    mnStageSel_804D6CAE = previous_slot;
    grCustomStageSssAutoRandomPending = false;
    lbAudioAx_80024030(3);
    return false;
}

static bool grCustomStageSssTestLaunchTick(void)
{
    const MnCustomStageCatalogEntry* entry;
    int index;
    if (!grCustomTestLaunchIsPending()) return false;
    if (mnCustomStageCatalogBusy()) return true;
    if (mnCustomStageCatalogStatus() != MN_CUSTOM_CATALOG_READY) {
        if (mnCustomStageCatalogStatus() != MN_CUSTOM_CATALOG_ERROR) return true;
        grCustomTestLaunchClear();
        return false;
    }
    if (grCustomStageSssRandomIntent != SSS_RANDOM_NONE) return false;
    index = mnCustomStageCatalogFind(grCustomTestLaunchStageId());
    entry = mnCustomStageCatalogGet(index);
    if (entry == NULL || entry->asset >= GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT ||
        grCustomStageMetaStageIndexBySssSlot[entry->asset] !=
            grCustomTestLaunchStageIndex()) {
        /* A stale request must never launch a different stage or spin under a
         * loading cover. Leave the native catalog available for recovery. */
        grCustomTestLaunchClear();
        grCustomStageSssManageOpen(0, 4);
        grCustomStageSssManageSelectionId = 0;
        grCustomStageSssMenuTitle = "TEST STAGE UNAVAILABLE";
        grCustomStageSssMenuMessage = "SAVED WEB STAGE WAS NOT FOUND";
        grCustomStageSssMenuDetail = "REBUILD TEST STAGE FROM THE WEB EDITOR";
        lbAudioAx_80024030(3);
        return false;
    }
    grCustomStageSssCurrentPage = mnCustomStageCatalogPageForIndex(index, grCustomStageSssLogicalSlotsPerPage);
    mnStageSel_804D6CAE = mnCustomStageCatalogSlotForIndex(index, grCustomStageSssLogicalSlotsPerPage);
    grCustomStageSssApplyPageVisuals();
    if (grCustomStageSssStartSelectedSlot(false)) grCustomTestLaunchSelected();
    return true;
}

static bool grCustomStageSssLoadingTick(void)
{
    int controller;
    u32 trigger;
    if (!mnStageSel_CustomCatalogPresentationReady()) {
        if (mnCustomStageCatalogBusy()) return true;
        controller = grCustomStageSssTriggerController(HSD_PAD_A | HSD_PAD_Y | HSD_PAD_B);
        if (controller >= 0) {
            trigger = HSD_PadCopyStatus[controller].trigger | HSD_PadMasterStatus[controller].trigger;
            if ((trigger & HSD_PAD_B) && mnCustomStageCatalogShutdown()) {
                sfxBack();
                gm_801A4B60();
            } else if (trigger & (HSD_PAD_A | HSD_PAD_Y)) mnCustomStageCatalogRetry();
        }
        return true;
    }
    return false;
}

static bool grCustomStageSssSkinTick(void)
{
    const MnCustomStageCatalogEntry* entry;
    int controller;
    u32 trigger;
    if (grCustomStageSssSkinNoticeFrames) --grCustomStageSssSkinNoticeFrames;
    if (grCustomStageSssManageState != 0 || mnStageSel_804D6CAF != 0 ||
        grCustomStageSssControlsBlocked()) return false;
    entry = grCustomStageSssCatalogEntry(grCustomStageSssCurrentPage, mnStageSel_804D6CAE);
    if (entry == NULL || entry->editable || grCustomStageSssSkinCount(entry->asset) <= 1)
        return false;
    controller = grCustomStageSssTriggerController(HSD_PAD_DPADLEFT | HSD_PAD_DPADRIGHT);
    if (controller < 0) return false;
    trigger = HSD_PadCopyStatus[controller].trigger | HSD_PadMasterStatus[controller].trigger;
    if (grCustomStageSssCycleSkin(entry->asset, (trigger & HSD_PAD_DPADRIGHT) ? 1 : -1)) {
        grCustomStageSssSelectedNameSlot = -1;
        grCustomStageSssApplyPageVisuals();
        lbAudioAx_80024030(2);
    }
    return true;
}

static bool grCustomStageSssManageTick(void)
{
    HSD_PadStatus* pad;
    u32 held, trigger;
    int controller, index, stage_random_controller, direction = 0;
    bool started;
    if (!grCustomStageSssCatalogActive) return false;
    stage_random_controller = grCustomStageSssReadRandomStick();
    if (grCustomStageSssManageState != 5 && grCustomStageSssManageState != 11)
        grCustomStageSssCatalogPoll();
    if (grCustomStageSssHelpTick()) return true;
    if (grCustomStageSssManageState == 5) return grCustomStageSssMusicTick();
    if (grCustomStageSssManageState == 11) return grCustomStageSssRenameTick();
    if (grCustomStageSssTestLaunchTick()) return true;
    if (grCustomStageSssLoadingTick()) return true;
    if (grCustomStageSssRandomFlushTick()) return true;
    if (grCustomStageSssAutoRandomTick()) return true;
    if (grCustomStageSssSkinTick()) return true;
    if (grCustomStageSssOrganizerTick()) return true;
    if (grCustomStageSssStageRandomTick(stage_random_controller)) return true;
    if (mnCustomStageCatalogBusy()) return true;
    if (grCustomStageSssManageState == 3 || grCustomStageSssManageState == 6) {
        if (mnCustomStageCatalogStatus() == MN_CUSTOM_CATALOG_ERROR) {
            grCustomStageSssManageState = 4;
        } else {
            grCustomStageSssManageState = 1;
        }
        grCustomStageSssManageRefresh();
    }
    if (grCustomStageSssManageState == 0) {
#if GR_CUSTOM_EDIT_UI_ENABLED
        grCustomStageSssEditorEntryCheckCount += 1;
#endif
        if (mnStageSel_804D6CAF != 0) return false;
        controller = grCustomStageSssManageChordController();
        if (controller >= 0) {
#if GR_CUSTOM_EDIT_UI_ENABLED
            grCustomStageSssEditorEntryYSeenCount += 1;
            grCustomStageSssEditorEntryLastYTriggerWord =
                HSD_PadCopyStatus[controller].trigger | HSD_PadMasterStatus[controller].trigger;
            grCustomStageSssEditorEntryLastYSlot = mnStageSel_804D6CAE;
            grCustomStageSssEditorEntryLastYState = mnStageSel_804D6CAF;
            grCustomStageSssEditorEntryLastYEditable = grCustomStageSssSlotIsEditable(mnStageSel_804D6CAE);
            grCustomStageSssEditorEntryLastYActiveController = controller;
#endif
            grCustomStageSssManageOpen(controller,
                mnCustomStageCatalogStatus() == MN_CUSTOM_CATALOG_ERROR ? 4 : 1);
            return true;
        }
        return false;
    }
    controller = grCustomStageSssManageController;
    if (controller < 0 || controller >= 4) return true;
    pad = &HSD_PadCopyStatus[controller];
    held = pad->button | HSD_PadMasterStatus[controller].button;
    trigger = pad->trigger | HSD_PadMasterStatus[controller].trigger;
    if (grCustomStageSssManageWaitRelease) {
        if ((held & (HSD_PAD_A | HSD_PAD_B | HSD_PAD_Y)) == 0)
            grCustomStageSssManageWaitRelease = false;
        return true;
    }
    if (trigger & HSD_PAD_B) {
        if (grCustomStageSssManageState == 2) {
            grCustomStageSssManageState = 1;
            grCustomStageSssManageRefresh();
        } else grCustomStageSssManageClose();
        lbAudioAx_80024030(0);
        return true;
    }
    index = mnCustomStageCatalogFind(grCustomStageSssManageSelectionId);
    if (grCustomStageSssManageState == 4) {
        if ((trigger & HSD_PAD_A) && mnCustomStageCatalogRetry()) {
            grCustomStageSssManageState = 3;
            grCustomStageSssManageRefresh();
        }
        return true;
    }
    if (grCustomStageSssManageState == 2) {
        if (trigger & HSD_PAD_A) {
            started = index >= 0 && mnCustomStageCatalogDelete(index);
            grCustomStageSssManageState = started ? 3 : 4;
            grCustomStageSssManageRefresh();
        }
        return true;
    }
    if ((held & HSD_PAD_DPADUP) || pad->stickY > 40) direction = -1;
    else if ((held & HSD_PAD_DPADDOWN) || pad->stickY < -40) direction = 1;
    if (direction != 0) {
        if (direction != grCustomStageSssManageDirection ||
            grCustomStageSssManageRepeat == 0) {
            grCustomStageSssManageAction = grCustomStageSssManageNextAction(
                grCustomStageSssManageAction, index, direction);
            grCustomStageSssManageRepeat = direction != grCustomStageSssManageDirection ? 18 : 6;
            lbAudioAx_80024030(2);
            grCustomStageSssManageRefresh();
        } else --grCustomStageSssManageRepeat;
    } else grCustomStageSssManageRepeat = 0;
    grCustomStageSssManageDirection = direction;
    if (!(trigger & HSD_PAD_A)) return true;
    if (!grCustomStageSssManageActionEnabled(grCustomStageSssManageAction, index)) {
        lbAudioAx_80024030(3);
        return true;
    }
    return grCustomStageSssManageActivate(index, controller);
}

static bool grCustomStageSssManageActivate(int index, int controller)
{
    const MnCustomStageCatalogEntry* entry;
    bool started;
    if (!grCustomStageSssManageActionEnabled(grCustomStageSssManageAction, index)) {
        lbAudioAx_80024030(3);
        return true;
    }
    if (grCustomStageSssManageAction != 5 && grCustomStageSssManageAction != 6 &&
        grCustomStageSssManageAction != 7 && grCustomStageSssManageAction != 9 &&
        mnCustomStageCatalogDirty()) {
        entry = mnCustomStageCatalogGet(index);
        return grCustomStageSssBeginRandomFlush(SSS_RANDOM_MANAGE, entry->id,
                                               controller, false);
    }
    if (grCustomStageSssManageAction == 5) {
        grCustomStageSssManageClose();
        return true;
    }
    if (grCustomStageSssManageAction == 9) {
        grCustomTestLaunchSetCameraMode(grCustomTestLaunchGetCameraMode() ==
            GR_CUSTOM_TEST_CAMERA_WHOLE_STAGE ? GR_CUSTOM_TEST_CAMERA_NORMAL :
            GR_CUSTOM_TEST_CAMERA_WHOLE_STAGE);
        grCustomStageSssManageRefresh();
        return true;
    }
    if (grCustomStageSssManageAction == 7) {
        grCustomStageSssManageClose();
        grCustomStageSssBeginGrab(controller);
        return true;
    }
    if (grCustomStageSssManageAction == 6) {
        grCustomStageSssManageClose();
        if (!grCustomStageSssEnterEditor(controller)) lbAudioAx_80024030(3);
        return true;
    }
    if (grCustomStageSssManageAction == 1) {
        grCustomStageSssManageState = 2;
        grCustomStageSssManageRefresh();
        return true;
    }
    if (grCustomStageSssManageAction == 8) {
        grCustomStageSssRenameOpen();
        return true;
    }
    if (grCustomStageSssManageAction == 4) {
        grCustomStageSssMusicOpen();
        return true;
    }
    entry = mnCustomStageCatalogGet(index);
    started = grCustomStageSssManageAction == 0 ?
        (entry != NULL && mnCustomStageCatalogDuplicateAsset(index,
            grCustomStageSssCopyAsset(entry))) :
        mnCustomStageCatalogMove(index, grCustomStageSssManageAction == 2 ? -1 : 1);
    grCustomStageSssManageState = started ? 3 : 4;
    grCustomStageSssManageRefresh();
    return true;
}

static void grCustomStageSssSnapCursorToSlot(HSD_JObj* cursor_jobj)
{
    Vec3 cursor_world;
    Vec3 local;
    Vec3 slot_world;
    s8 slot = grCustomStageSssCursorSnapSlot;

    if (!grCustomStageSssSlotIsSelectable(slot) ||
        !grCustomStageSssSlotWorldCenter(slot, &slot_world)) {
        grCustomStageSssCursorSnapSlot = -1;
        return;
    }

    lb_8000B1CC(cursor_jobj, NULL, &cursor_world);
    HSD_JObjGetTranslation(cursor_jobj, &local);
    grCustomStageSssCursorWorldX = cursor_world.x;
    grCustomStageSssCursorWorldY = cursor_world.y;
    grCustomStageSssSelectedSlotWorldX = slot_world.x;
    grCustomStageSssSelectedSlotWorldY = slot_world.y;
    grCustomStageSssCursorSnapDeltaX = slot_world.x - cursor_world.x;
    grCustomStageSssCursorSnapDeltaY = slot_world.y - cursor_world.y;
    grCustomStageSssCursorSnapApplied = 1;
    local.x += slot_world.x - cursor_world.x;
    local.y += slot_world.y - cursor_world.y;
    HSD_JObjSetTranslate(cursor_jobj, &local);
    HSD_JObjSetupMatrix(cursor_jobj);
    lb_8000B1CC(cursor_jobj, NULL, &cursor_world);
    grCustomStageSssCursorWorldX = cursor_world.x;
    grCustomStageSssCursorWorldY = cursor_world.y;
    if (mnStageSel_804D6CA4 == 0) {
        grCustomStageSssCursorSnapSlot = -1;
    }
}

#endif

/// Random stage selection
/// Returns an internal stage ID - 2 (since first 2 internal stage IDs are
/// invalid)
int mnStageSel_802599EC(void)
{
    int var_r0;
    int iter;
    bool var_r29 = true;
    int i;

#if MELEE_STAGE_BUILDER_MOD
    if (grCustomStageSssPackageEnabled()) {
        int enabled_count = 0;
        int ready_count = 0;
        int package_entry;
        int candidate;
        int candidate_count = grCustomStageSssCatalogActive ?
            mnCustomStageCatalogCount() : GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT;
        int selected_ordinal;
        bool has_enabled_slot = false;

        if (grCustomStageSssCatalogActive) {
            int count = grCustomStageSssRandomPlayableCount();
            int selected = count != 0 ? grCustomStageSssRandomPlayableIndex(HSD_Randi(count)) : -1;
            grCustomStageRandomLastSelectedSlot = selected >= 0 ? mnCustomStageCatalogGet(selected)->asset : -1;
            grCustomStageRandomLastHadEnabledSlot = selected >= 0;
            grCustomStageRandomLastMask = gmMainLib_GetGamePrefs()->stage_mask;
            grCustomStageRandomSelectionCount++;
#ifdef TARGET_PC
            pc_catalog_trace_log("{\"event\":\"random-roll\",\"frame\":%d,\"asset\":%d,\"pool_count\":%d,\"roll_count\":%u}",
                pc_net_frame(), selected >= 0 ? mnCustomStageCatalogGet(selected)->asset : -1,
                count, grCustomStageRandomSelectionCount);
#endif
            if (selected < 0) return -1;
            grCustomStageSssCurrentPage = mnCustomStageCatalogPageForIndex(selected, grCustomStageSssLogicalSlotsPerPage);
            return mnCustomStageCatalogSlotForIndex(selected, grCustomStageSssLogicalSlotsPerPage);
        }

        if (grCustomStageHarnessRandomStageMask != 0xFFFFFFFF ||
            grCustomStageHarnessRandomStageMaskHigh != 0xFFFFFFFF)
        {
            u32 low_mask =
                grCustomStageHarnessRandomStageMask == 0xFFFFFFFF
                    ? 0
                    : grCustomStageHarnessRandomStageMask;
            u32 high_mask =
                grCustomStageHarnessRandomStageMaskHigh == 0xFFFFFFFF
                    ? 0
                    : grCustomStageHarnessRandomStageMaskHigh;

            for (package_entry = 0;
                 package_entry < GR_CUSTOM_SSS_PACKAGE_ENTRY_COUNT;
                 package_entry++)
            {
                if (package_entry < 32) {
                    grCustomStageRandomEnabledByPackageEntry[package_entry] =
                        (low_mask & (1U << package_entry)) != 0;
                } else if (package_entry < 64) {
                    grCustomStageRandomEnabledByPackageEntry[package_entry] =
                        (high_mask & (1U << (package_entry - 32))) != 0;
                } else {
                    /* The legacy two-word harness mask addresses only its
                     * first 64 assets. Never shift a 32-bit word past bit 31. */
                    grCustomStageRandomEnabledByPackageEntry[package_entry] = 0;
                }
            }
            grCustomStageHarnessRandomStageMask = 0xFFFFFFFF;
            grCustomStageHarnessRandomStageMaskHigh = 0xFFFFFFFF;
        }

        for (candidate = 0; candidate < candidate_count; candidate++)
            {
                package_entry = grCustomStageSssCatalogActive ?
                    mnCustomStageCatalogGet(candidate)->asset : candidate;
            if ((grCustomStageSssPackageEntryIsVisible(package_entry) && grCustomStageSssAssetPlayable(package_entry)) &&
                grCustomStageRandomEnabledByPackageEntry[package_entry] != 0)
            {
                has_enabled_slot = true;
                enabled_count++;
                if (grCustomStageRandomReadyByPackageEntry[package_entry] !=
                    0)
                {
                    ready_count++;
                }
            }
        }
        if (!has_enabled_slot) {
            for (candidate = 0; candidate < candidate_count; candidate++)
            {
                package_entry = grCustomStageSssCatalogActive ?
                    mnCustomStageCatalogGet(candidate)->asset : candidate;
                if ((grCustomStageSssPackageEntryIsVisible(package_entry) && grCustomStageSssAssetPlayable(package_entry))) {
                    grCustomStageRandomEnabledByPackageEntry[package_entry] =
                        1;
                    enabled_count++;
                }
            }
        }
        if (ready_count == 0) {
            for (candidate = 0; candidate < candidate_count; candidate++)
            {
                package_entry = grCustomStageSssCatalogActive ?
                    mnCustomStageCatalogGet(candidate)->asset : candidate;
                if ((grCustomStageSssPackageEntryIsVisible(package_entry) && grCustomStageSssAssetPlayable(package_entry)) &&
                    grCustomStageRandomEnabledByPackageEntry[package_entry] !=
                        0)
                {
                    grCustomStageRandomReadyByPackageEntry[package_entry] = 1;
                }
            }
            ready_count = enabled_count;
        }

        if (ready_count == 0) return 0;
        selected_ordinal = HSD_Randi(ready_count);
        for (candidate = 0; candidate < candidate_count; candidate++)
            {
                package_entry = grCustomStageSssCatalogActive ?
                    mnCustomStageCatalogGet(candidate)->asset : candidate;
            if ((grCustomStageSssPackageEntryIsVisible(package_entry) && grCustomStageSssAssetPlayable(package_entry)) &&
                grCustomStageRandomEnabledByPackageEntry[package_entry] != 0 &&
                grCustomStageRandomReadyByPackageEntry[package_entry] != 0)
            {
                if (selected_ordinal-- != 0) {
                    continue;
                }
                grCustomStageRandomReadyByPackageEntry[package_entry] = 0;
                grCustomStageSssCurrentPage =
                    candidate / GR_CUSTOM_SSS_STAGE_SLOT_COUNT;
                i = candidate % GR_CUSTOM_SSS_STAGE_SLOT_COUNT;
                grCustomStageRandomLastSelectedSlot = package_entry;
                grCustomStageRandomLastHadEnabledSlot = has_enabled_slot;
                grCustomStageRandomLastMask =
                    gmMainLib_GetGamePrefs()->stage_mask;
                grCustomStageRandomSelectionCount++;
                return i;
            }
        }
        grCustomStageRandomLastSelectedSlot = -1;
        grCustomStageRandomLastHadEnabledSlot = has_enabled_slot;
        grCustomStageRandomLastMask = gmMainLib_GetGamePrefs()->stage_mask;
        grCustomStageRandomSelectionCount++;
        return 0;
    }
#endif

    for (i = 0; i < NUM_STAGES; i++) {
        if (mnStageSel_803F06D0[i].x4 >= 0 &&
            (u8) gm_80164330(mnStageSel_803F06D0[i].xA))
        {
            break;
        }
    }
    if (i == NUM_STAGES) {
        for (i = 0; i < NUM_STAGES; i++) {
            mnStageSel_803F06D0[i].x4 = 0;
        }
    }
    while (var_r29) {
        for (i = 0; i < NUM_STAGES; i++) {
            if (mnStageSel_803F06D0[i].x4 > 0) {
                mnStageSel_803F06D0[i].x4--;
            }
        }
        for (i = 0; i < NUM_STAGES; i++) {
            if (mnStageSel_803F06D0[i].x4 == 0 &&
                (u8) gm_80164330(mnStageSel_803F06D0[i].xA))
            {
                var_r29 = false;
            }
        }
    }
    for (iter = 0; iter < MAX_ITER; iter++) {
        int tmp = HSD_Randi(NUM_STAGES);
        i = tmp;
        if (mnStageSel_803F06D0[i].x4 == 0) {
            if ((u8) gm_80164330(mnStageSel_803F06D0[i].xA)) {
                break;
            }
        }
    }
    if (iter >= MAX_ITER) {
        i = 0;
    }
    mnStageSel_803F06D0[i].x4 = -1;
    if (i < 22) {
        if (i & 1) {
            var_r0 = i - 1;
        } else {
            var_r0 = i + 1;
        }
        if (mnStageSel_803F06D0[var_r0].x4 >= 0) {
            mnStageSel_803F06D0[var_r0].x4 = 3;
        }
    }
    return i;
}

void mnStageSel_80259C28(void)
{
    HSD_JObj* jobj;
    HSD_GObj* gobj;
    u64 _[2];

#ifdef TARGET_PC
    if (rank_text) return;
#endif
#if MELEE_STAGE_BUILDER_MOD
    if (grCustomStageSssCatalogActive || grCustomStageSssControlsBlocked()) return;
#endif
    if (mnStageSel_804D6CA4 != 0) {
        return;
    }
    switch (mnStageSel_804D6CAE) {
    case 30:
        if (!(mnStageSel_804D6CA0 & 0x1000)) {
            return;
        }
        break;
    case 29:
        if (!(mnStageSel_804D6CA0 & 0x1100)) {
            return;
        }
        break;
    default:
        if (!(mnStageSel_804D6CA0 & 0x1100)) {
            return;
        }
        if (mnStageSel_804D6CAE < 0x1E
#if MELEE_STAGE_BUILDER_MOD
            && (!grCustomStageSssPackageEnabled() ||
                grCustomStageSssSlotIsSelectable(mnStageSel_804D6CAE))
#else
            && mnStageSel_803F06D0[mnStageSel_804D6CAE].x8 >= 2
#endif
        )
        {
#ifdef TARGET_PC
            if (netStageSel_Active() && !pc_rank_session_active()) {
                netStageSel_SendPick(mnStageSel_804D6CAE);
            }
#endif
            goto skip_randomize;
        }
        lbAudioAx_80024030(3);
        return;
    }
#ifdef TARGET_PC
    if (netStageSel_Active() && !pc_rank_session_active()) {
        /* Send the cell (30 = random) and defer the roll to the resolve so
         * both peers roll from the same RNG state. */
        netStageSel_SendPick(mnStageSel_804D6CAE);
        goto skip_randomize;
    }
#endif
    mnStageSel_804D6CAE = mnStageSel_802599EC();
skip_randomize:

    gobj = GObj_Create(HSD_GOBJ_CLASS_FIGHTER, 5, 0x80);
    jobj = HSD_JObjLoadJoint(DP(HSD_Joint, sss_models->now_loading.joint));
    HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, jobj);
    GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 4, 0x87);
    HSD_GObj_SetupProc(gobj, mn_8022EAE0, 0);
    HSD_JObjAddAnimAll(jobj, DP(HSD_AnimJoint, sss_models->now_loading.animjoint),
                       DP(HSD_MatAnimJoint,
                          sss_models->now_loading.matanim_joint), DP(HSD_ShapeAnimJoint,
                          sss_models->now_loading.shapeanim_joint));
    HSD_JObjReqAnimAll(gobj->hsd_obj, 0.0F);
    HSD_JObjAnimAll(gobj->hsd_obj);
    mnStageSel_804D6CAF = 1;
    mnStageSel_804D6CA4 = 0x1E;
    sfxForward();
}

void fn_80259D84(HSD_GObj* gobj)
{
    struct StageSelUserData* temp_r31 = HSD_GObjGetUserData(gobj);
    HSD_JObj* jobj = GET_JOBJ(gobj);

#if MELEE_STAGE_BUILDER_MOD
    if (mnStageSel_804D6CAF == 2 &&
        grCustomStageSssSlotUsesCustomDat(mnStageSel_804D6CAE))
    {
        grCustomStageSssStartSelectedSlot(false);
        return;
    }
#endif

    switch (temp_r31->x2) {
    case 0:
        if (mnStageSel_804D6CAF == 0) {
            mnStageSel_80259C28();
        }
        if (++temp_r31->x4 >= 9U) {
            HSD_ForeachAnim(jobj, JOBJ_TYPE, ALL_TYPE_MASK, HSD_AObjStopAnim,
                            AOBJ_ARG_AOV, NULL);
            temp_r31->x2 = 1;
        }
        break;
    case 1:
        if (mnStageSel_804D6CAF == 0) {
            mnStageSel_80259C28();
        }
        if (temp_r31->x0 != mnStageSel_804D6CAE) {
            if (temp_r31->x0 < 0x1E &&
                mnStageSel_803F06D0[temp_r31->x0].x8 >= 2)
            {
                HSD_JObjReqAnimAllByFlags(jobj, 1, 10.0F);
            }
            sfxMove();
            temp_r31->x4 = 0;
            temp_r31->x2 = 2;
            mnStageSel_80259ED8(mnStageSel_804D6CAE);
        }
        break;
    case 2:
        if (++temp_r31->x4 > 0xAU) {
            HSD_GObjFree(gobj);
            temp_r31->x2++;
        }
        break;
    }
}

static void do_anim(HSD_JObj* jobj, int frame)
{
    HSD_JObjReqAnimAll(jobj, 0.0F);
    HSD_JObjReqAnimAllByFlags(jobj, 0x10, frame);
    HSD_JObjAnimAll(jobj);
    HSD_ForeachAnim(jobj, JOBJ_TYPE, TOBJ_MASK, HSD_AObjStopAnim, AOBJ_ARG_AOV,
                    NULL);
}

void mnStageSel_80259ED8(int id)
{
    HSD_GObj* gobj;
    HSD_JObj* jobj;
    struct StageSelUserData* temp_r3_2;
    u8 _[4];

#if MELEE_STAGE_BUILDER_MOD
    if (grCustomStageSssPackageEnabled()) {
        return;
    }
#endif

    gobj = GObj_Create(HSD_GOBJ_CLASS_FIGHTER, 5, 0x80);
    jobj = HSD_JObjLoadJoint(DP(HSD_Joint, DP(HSD_Joint, sss_models->stage_name.joint)));
    HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, jobj);
    GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 4, 0x84);
    HSD_GObj_SetupProc(gobj, mn_8022EAE0, 1);
    HSD_JObjAddAnimAll(jobj,
                       DP(HSD_AnimJoint, DP(HSD_AnimJoint, sss_models->stage_name.animjoint)),
                       DP(HSD_MatAnimJoint,
                          DP(HSD_MatAnimJoint, sss_models->stage_name.matanim_joint)),
                       DP(HSD_ShapeAnimJoint,
                          DP(HSD_ShapeAnimJoint, sss_models->stage_name.shapeanim_joint)));
    jobj = GET_JOBJ(gobj);
    temp_r3_2 = HSD_MemAlloc(sizeof(struct StageSelUserData));
    GObj_InitUserData(gobj, 4, HSD_Free, temp_r3_2);
    HSD_GObj_SetupProc(gobj, fn_80259D84, 1);
    temp_r3_2->x0 = id;
    temp_r3_2->x4 = 0;
    temp_r3_2->x2 = 0;
    if (id < 0x1E && mnStageSel_803F06D0[id].x8 >= 2) {
        do_anim(jobj, 20.0F * mnStageSel_803F06D0[id].x9);
    }
}

struct StagePreviewUserData {
    u32 x0;
    u32 x4;
};

void fn_8025A090(HSD_GObj* gobj)
{
    u32 var_r3;
    struct StagePreviewUserData* temp_r30;
    HSD_JObj* jobj;

#if MELEE_STAGE_BUILDER_MOD
    if (grCustomStageSssCatalogActive) return;
    if (mnStageSel_804D6CAF == 2 &&
        grCustomStageSssSlotUsesCustomDat(mnStageSel_804D6CAE))
    {
        grCustomStageSssStartSelectedSlot(false);
        return;
    }
#endif

    jobj = GET_JOBJ(gobj);
    temp_r30 = HSD_GObjGetUserData(gobj);
    var_r3 = mnStageSel_804D6CAE;
    /* 0x1E is the "random" sentinel (see :485), one past the end of the
     * 30-entry table. */
    if (mnStageSel_804D6CAE >= 0x1E ||
        mnStageSel_803F06D0[mnStageSel_804D6CAE].x8 < 2)
    {
        var_r3 = 0x1E;
    }
    if (temp_r30->x0 != var_r3) {
        temp_r30->x0 = var_r3;
        temp_r30->x4 = 0;
        if ((s32) var_r3 < 0x1D) {
            HSD_JObjReqAnimAll(jobj, 50.0F * mnStageSel_803F06D0[var_r3].x9);
            HSD_JObjAnimAll(jobj);
            HSD_ForeachAnim(jobj, JOBJ_TYPE, ALL_TYPE_MASK, HSD_AObjStopAnim,
                            AOBJ_ARG_AOV, NULL);
            HSD_JObjSetTranslateX(jobj, 0.0F);
        } else {
            HSD_JObjSetTranslateX(jobj, 100.0F);
        }
    }
    if (temp_r30->x4 < 0x5A) {
        temp_r30->x4++;
        if (temp_r30->x4 == 0x14 && temp_r30->x0 < 0x1E) {
            HSD_JObjReqAnimAll(jobj,
                               50.0F * mnStageSel_803F06D0[temp_r30->x0].x9);
        }
        if (temp_r30->x4 == 0x45) {
            HSD_ForeachAnim(jobj, JOBJ_TYPE, ALL_TYPE_MASK, HSD_AObjStopAnim,
                            AOBJ_ARG_AOV, NULL);
        }
    } else if (mnStageSel_804D6CAF) {
        mnStageSel_804D6CAF = 2;
    }
}

void fn_8025A310(HSD_GObj* gobj)
{
    Vec3 sp1C;
    Vec3 sp10;
#if MELEE_STAGE_BUILDER_MOD
    Vec3 selected_slot_world;
#endif
    f32 temp_f1;
    f32 temp_f2;
    int i;
    HSD_JObj* jobj;
    u32 unused;

#if MELEE_STAGE_BUILDER_MOD
    if (grCustomStageSssControlsBlocked()) {
        if (grCustomStageSssCatalogActive && (grCustomStageSssHelpVisible ||
            (grCustomStageSssManageState != 0 && grCustomStageSssManageState != 7)))
            HSD_JObjSetFlagsAll(gobj->hsd_obj, JOBJ_HIDDEN);
        if (grCustomStageSssManageState == 7) {
            if (!grCustomStageSssHelpVisible)
                HSD_JObjClearFlagsAll(gobj->hsd_obj, JOBJ_HIDDEN);
            grCustomStageSssSnapCursorToSlot(gobj->hsd_obj);
        }
        return;
    }
    if (grCustomStageSssCatalogActive)
        HSD_JObjClearFlagsAll(gobj->hsd_obj, JOBJ_HIDDEN);
#endif
    jobj = gobj->hsd_obj;
    if (mnStageSel_804D6CAF != 0) {
        HSD_JObjSetFlags(jobj, JOBJ_HIDDEN);
        return;
    }
#if MELEE_STAGE_BUILDER_MOD
    if (grCustomStageSssCursorSnapRequest != 0) {
        if (grCustomStageSssCursorSnapRequest <= (grCustomStageSssCatalogActive ? GR_CUSTOM_SSS_GRID_CAPACITY : GR_CUSTOM_SSS_SLOT_COUNT)) {
            grCustomStageSssCursorSnapSlot =
                grCustomStageSssCursorSnapRequest - 1;
        }
        grCustomStageSssCursorSnapRequest = 0;
    }
    grCustomStageSssCursorSnapApplied = 0;
    grCustomStageSssCursorSnapDeltaX = 0.0F;
    grCustomStageSssCursorSnapDeltaY = 0.0F;
    if (grCustomStageSssCursorSnapSlot >= 0) {
        grCustomStageSssSnapCursorToSlot(jobj);
    }
#endif
    HSD_JObjGetTranslation(jobj, &sp1C);
    sp1C.x = 0.03f * mnStageSel_804D6CAC + sp1C.x;
    if (-27.0F > sp1C.x) {
        sp1C.x = -27.0F;
    }
    if (27.0F < sp1C.x) {
        sp1C.x = 27.0F;
    }
    sp1C.y = 0.03f * mnStageSel_804D6CAD + sp1C.y;
    if (-19.0F > sp1C.y) {
        sp1C.y = -19.0F;
    }
    if (19.0F < sp1C.y) {
        sp1C.y = 19.0F;
    }

    HSD_JObjSetTranslate(jobj, &sp1C);
    lb_8000B1CC(jobj, NULL, &sp1C);
#ifdef TARGET_PC
    traceStageCursor(&sp1C);
#endif
#if MELEE_STAGE_BUILDER_MOD
    grCustomStageSssCursorWorldX = sp1C.x;
    grCustomStageSssCursorWorldY = sp1C.y;
    if (grCustomStageSssSlotWorldCenter(mnStageSel_804D6CAE,
                                        &selected_slot_world))
    {
        grCustomStageSssSelectedSlotWorldX = selected_slot_world.x;
        grCustomStageSssSelectedSlotWorldY = selected_slot_world.y;
    }
#endif
#if MELEE_STAGE_BUILDER_MOD
    if (grCustomStageSssPackageEnabled()) {
        mnStageSel_804D6CAE = grCustomStageSssCatalogActive ? GR_CUSTOM_SSS_CATALOG_NO_SLOT : 0x1E;
    }
#endif
#if MELEE_STAGE_BUILDER_MOD
    if (grCustomStageSssCatalogActive) {
        int visible_count = mnCustomStageCatalogFolderCount(
            mnCustomStageCatalogPageFolder(grCustomStageSssCurrentPage,
                grCustomStageSssLogicalSlotsPerPage));
        for (i = 0; i < visible_count; ++i) {
            if (!grCustomStageSssSlotIsSelectable(i)) continue;
            if (!grCustomStageSssSlotWorldCenter(i, &sp10)) continue;
            temp_f1 = GR_CUSTOM_SSS_GRID_HALF_WIDTH;
            temp_f2 = GR_CUSTOM_SSS_GRID_HALF_HEIGHT;
            if (sp1C.x > sp10.x-temp_f1 && sp1C.x < sp10.x+temp_f1 &&
                sp1C.y > sp10.y-temp_f2 && sp1C.y < sp10.y+temp_f2) {
                mnStageSel_804D6CAE = i;
                return;
            }
        }
        return;
    }
#endif
    for (i = 0; i < 0x1E; i++) {
        if (mnStageSel_803F06D0[i].x8 != 0 &&
#if MELEE_STAGE_BUILDER_MOD
            (!grCustomStageSssPackageEnabled() || i == 0x1D ||
             grCustomStageSssSlotIsSelectable(i))
#else
            true
#endif
        ) {
            lb_8000B1CC(mnStageSel_803F06D0[i].x0, NULL, &sp10);
            temp_f2 = sp10.x;
            temp_f1 = mnStageSel_803F06D0[i].xC;
            if (temp_f2 - temp_f1 < sp1C.x && temp_f2 + temp_f1 > sp1C.x) {
                if (sp10.y - mnStageSel_803F06D0[i].x10 < sp1C.y &&
                    sp10.y + mnStageSel_803F06D0[i].x10 > sp1C.y)
                {
                    mnStageSel_804D6CAE = i;
#if MELEE_STAGE_BUILDER_MOD
                    if (grCustomStageSssSlotIsCustom(i)) {
                        grCustomStageSssApplyMetaStageSelection(i);
                    }
#endif
                    return;
                }
            }
        }
    }
}

void fn_8025A560(HSD_GObj* gobj)
{
    s32* temp_r30;
    Vec3 sp10;
    HSD_JObj* jobj = GET_JOBJ(gobj);
    temp_r30 = HSD_GObjGetUserData(gobj);

#if MELEE_STAGE_BUILDER_MOD
    if (grCustomStageSssCatalogActive) {
        if (!grCustomStageSssHelpVisible &&
            (grCustomStageSssManageState == 0 || grCustomStageSssManageState == 7) &&
            grCustomStageSssSlotIsSelectable(mnStageSel_804D6CAE) &&
            grCustomStageSssSlotWorldCenter(mnStageSel_804D6CAE, &sp10)) {
            HSD_JObjSetTranslateX(jobj, sp10.x);
            HSD_JObjSetTranslateY(jobj, sp10.y);
            HSD_JObjSetScaleX(jobj, GR_CUSTOM_SSS_GRID_HALF_WIDTH * (2.15F / 6.66F));
            HSD_JObjSetScaleY(jobj, GR_CUSTOM_SSS_GRID_HALF_HEIGHT * (1.82F / 4.909F));
        } else HSD_JObjSetTranslateX(jobj, 100.0F);
    } else
#endif
    if (mnStageSel_804D6CAE < 0x16 && (mnStageSel_804D6CAE & 1) &&
        mnStageSel_803F06D0[mnStageSel_804D6CAE].x8 == 0)
    {
        HSD_JObjSetTranslateX(jobj, 100.0F);
    } else if (mnStageSel_804D6CAE < 0x1E) {
        lb_8000B1CC(mnStageSel_803F06D0[mnStageSel_804D6CAE].x0, NULL, &sp10);
        HSD_JObjSetTranslateX(jobj, sp10.x);
        HSD_JObjSetTranslateY(jobj, sp10.y);
        HSD_JObjSetScaleX(jobj, mnStageSel_803F06D0[mnStageSel_804D6CAE].x14);
        HSD_JObjSetScaleY(jobj, mnStageSel_803F06D0[mnStageSel_804D6CAE].x18);
    } else {
        HSD_JObjSetTranslateX(jobj, 100.0F);
    }
    if (mnStageSel_804D6CAF != 0) {
        HSD_JObjReqAnimAll(jobj, 0.0F);
        HSD_JObjAnimAll(jobj);
        return;
    }
    if (++*temp_r30 >= 10) {
        *temp_r30 = 0;
        HSD_JObjReqAnimAll(jobj, 0.0F);
        HSD_JObjAnimAll(jobj);
    }
}

void fn_8025A91C(HSD_GObj* gobj)
{
    HSD_JObj* jobj = GET_JOBJ(gobj);
    if (++mnStageSel_804D6CA8 >= 0xFA) {
        mnStageSel_804D6CA8 = 0;
        HSD_JObjReqAnimAll(jobj, 0.0F);
        HSD_JObjAnimAll(jobj);
    }
}

void fn_8025A974(HSD_GObj* gobj, intptr_t unused)
{
    HSD_FogSet(gobj->hsd_obj);
}

static const Vec3 mnStageSel_803B8550 = { 0, -13, 0 };

static inline void make_stage_icon(HSD_JObj** out)
{
    HSD_GObj* gobj;
    HSD_JObj* jobj;
    gobj = GObj_Create(4, 5, 0x80);
    jobj = HSD_JObjLoadJoint(DP(HSD_Joint, sss_models->icon_stacked.joint));
    HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, jobj);
    GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 4, 0x83);
    HSD_GObj_SetupProc(gobj, mn_8022EAE0, 3);
    HSD_JObjAddAnimAll(jobj,
                       DP(HSD_AnimJoint, sss_models->icon_stacked.animjoint),
                       DP(HSD_MatAnimJoint,
                          sss_models->icon_stacked.matanim_joint),
                       DP(HSD_ShapeAnimJoint,
                          sss_models->icon_stacked.shapeanim_joint));
    *out = GET_JOBJ(gobj);
}

static inline void attach_menu_model(HSD_GObj* gobj)
{
    HSD_JObj* jobj;
    jobj = HSD_JObjLoadJoint(DP(HSD_Joint, sss_models->background.joint));
    HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, jobj);
    GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 4, 0x80);
    HSD_GObj_SetupProc(gobj, mn_8022EAE0, 0);
    HSD_JObjAddAnimAll(jobj,
                       DP(HSD_AnimJoint, sss_models->background.animjoint),
                       DP(HSD_MatAnimJoint,
                          sss_models->background.matanim_joint),
                       DP(HSD_ShapeAnimJoint,
                          sss_models->background.shapeanim_joint));
}

static inline void make_bg_model(HSD_JObj** out)
{
    HSD_GObj* gobj;
    HSD_JObj* jobj;
    gobj = GObj_Create(4, 5, 0x80);
    jobj = HSD_JObjLoadJoint(DP(HSD_Joint, sss_models->menu_border.joint));
    HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, jobj);
    GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 4, 0x82);
    HSD_GObj_SetupProc(gobj, mn_8022EAE0, 0);
    HSD_JObjAddAnimAll(jobj,
                       DP(HSD_AnimJoint, sss_models->menu_border.animjoint),
                       DP(HSD_MatAnimJoint,
                          sss_models->menu_border.matanim_joint),
                       DP(HSD_ShapeAnimJoint,
                          sss_models->menu_border.shapeanim_joint));
    *out = gobj->hsd_obj;
}

static inline void make_icon_root(HSD_JObj** icons)
{
    HSD_GObj* gobj;
    HSD_JObj* jobj;
    gobj = GObj_Create(4, 5, 0x80);
    jobj = HSD_JObjLoadJoint(DP(HSD_Joint, sss_models->layout.joint));
    HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, jobj);
    GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 4, 0x82);
    HSD_GObj_SetupProc(gobj, mn_8022EAE0, 4);
    HSD_JObjAddAnimAll(jobj,
                       DP(HSD_AnimJoint, sss_models->layout.animjoint),
                       DP(HSD_MatAnimJoint,
                          sss_models->layout.matanim_joint),
                       DP(HSD_ShapeAnimJoint,
                          sss_models->layout.shapeanim_joint));
    icons[0] = GET_JOBJ(gobj)->child;
    HSD_JObjReqAnimAll(icons[0], 0.0F);
    HSD_JObjAnimAll(icons[0]);
}

static inline HSD_JObj* get_jobj(HSD_GObj* gobj)
{
    HSD_JObj* jobj = GET_JOBJ(gobj);
    return jobj;
}

void mnStageSel_Scene_OnEnter(void* arg0)
{
    HSD_JObj* spDC[0x13];
    u8 _[0xDC - 0xD8];
    Vec3 spCC;

    int i;
#if MELEE_STAGE_BUILDER_MOD
    int single_visible_slot;
#endif
    MnSelectStageDataTable* sss_data_table;

    PAD_STACK(0xDC - 0x50);
#if MELEE_STAGE_BUILDER_MOD
    single_visible_slot = -1;
    grCustomStageSelectedSssSlot = -1;
    Stage_SetActiveCustomSssSlot(-1);
    grCustomStageSssSelectedNameText = NULL;
    grCustomStageSssSelectedNameEntryId = 0;
    grCustomStageSssSelectedNameSlot = -1;
    grCustomStageSssSelectedNamePage = -1;
    grCustomStageSssPageText = NULL;
    grCustomStageSssPageEntryId = 0;
    grCustomStageSssDisplayedPage = -1;
    grCustomStageSssCurrentPage = 0;
    grCustomStageSssCursorSnapSlot = -1;
    grCustomStageSssTransitionCommitted = false;
    grCustomStageSssCursorSnapRequest = 0;
    grCustomStageSssCursorWorldX = 0.0F;
    grCustomStageSssCursorWorldY = 0.0F;
    grCustomStageSssSelectedSlotWorldX = 0.0F;
    grCustomStageSssSelectedSlotWorldY = 0.0F;
    grCustomStageSssCursorSnapDeltaX = 0.0F;
    grCustomStageSssCursorSnapDeltaY = 0.0F;
    grCustomStageSssCursorSnapApplied = 0;
    grCustomStageSssCatalogActive = false;
    grCustomStageSssPresentationReady = 0;
    memset(grCustomStageSssRenameTexts, 0, sizeof(grCustomStageSssRenameTexts));
    grCustomStageSelectedTemplateProtected = false;
    grCustomStageSelectedLogicalStageId = 0;
    grCustomMusicSelectStage(0);
    mnCustomMusicReset();
    grCustomStageSssMusicState = 0;
    grCustomStageSssMusicPreviewTouched = false;
    memset(grCustomStageSssMusicTexts, 0, sizeof(grCustomStageSssMusicTexts));
    memset(grCustomStageSssControlTexts, 0, sizeof(grCustomStageSssControlTexts));
    memset(grCustomStageSssRandomBadgeTexts, 0, sizeof(grCustomStageSssRandomBadgeTexts));
    grCustomStageSssGrabbedStageId = 0;
    grCustomStageSssGrabIndex = 0;
    grCustomStageSssOrganizerPending = 0;
    grCustomStageSssRandomIntent = SSS_RANDOM_NONE;
    grCustomStageSssRandomTarget = 0;
    grCustomStageSssRandomController = -1;
    grCustomStageSssControlsStamp = 0xFFFFFFFF;
    grCustomStageSssManageState = 0;
    grCustomStageSssManageController = -1;
    grCustomStageSssManageSelectionId = 0;
    grCustomStageSssManageWaitRelease = false;
    grCustomStageSssManageTextContext = -1;
    grCustomStageSssCatalogRevision = 0;
    memset(grCustomStageSssManageTexts, 0, sizeof(grCustomStageSssManageTexts));
#endif

    mnStageSel_State = (SSSData*) arg0;

#if MELEE_STAGE_BUILDER_MOD
    grCustomStageSssAutoRandomPending = grCustomStageSssAutoRandomRequested &&
        grCustomStageSssPackageEnabled() && mnStageSel_State->force_stage_id < 0;
    grCustomStageSssAutoRandomRequested = false;
#endif

#if MELEE_STAGE_BUILDER_MOD
    if (mnStageSel_State->force_stage_id < 0 && grCustomStageSssPackageEnabled()) {
        grCustomStageSssResolvedSkinParent = grCustomStageSssResolvedSkinAsset = -1;
        grCustomStageSssReconcileTheme();
        grCustomStageSssCatalogInit();
    }
#endif

    if (mnStageSel_State->force_stage_id < 0) {
        if (lbLang_IsSavedLanguageUS() != 0) {
            mnStageSel_804D6C94 = lbArchive_LoadArchive("MnSlMap.usd");
        } else {
            mnStageSel_804D6C94 = lbArchive_LoadArchive("MnSlMap.dat");
        }
        sss_data_table = HSD_ArchiveGetPublicAddress(mnStageSel_804D6C94,
                                                     "MnSelectStageDataTable");
        MenMain_cam = DP(HSD_CObjDesc, sss_data_table->cam);
        sss_models = &sss_data_table->models;
        mnStageSel_804D6CAF = 0;
        mnStageSel_804D6CA0 = 0;
        mnStageSel_804D6CAC = 0;
        mnStageSel_804D6CAD = 0;
#if MELEE_STAGE_BUILDER_MOD
        mnStageSel_804D6CAE = grCustomStageSssCatalogActive ? GR_CUSTOM_SSS_CATALOG_NO_SLOT : 0x1E;
#else
        mnStageSel_804D6CAE = 0x1E;
#endif
#ifdef TARGET_PC
        sss_trace_frame = 0;
#endif
        mnStageSel_804D50A0 = mnStageSel_State->unk_stage - 1;
#ifdef TARGET_PC
        if (netStageSel_Active()) {
            if (!pc_rank_session_active()) {
                mnStageSel_804D50A0 = pc_net_local_player();
                netStageSel_Reset();
            } else {
                mnStageSel_804D50A0 = -1;
            }
        }
#endif
        mnStageSel_804D6CA4 = 0x14;

        {
            HSD_GObj* gobj = mnStageSel_804D6C9C = GObj_Create(2, 3, 0x80);
            HSD_CObj* cobj = HSD_CObjLoadDesc(MenMain_cam);
            HSD_GObjObject_80390A70(gobj, HSD_GObj_CameraKind, cobj);
            GObj_SetupGXLinkMax(gobj, HSD_GObj_803910D8, 0);
            gobj->gxlink_prios = 0x11;
#if MELEE_STAGE_BUILDER_MOD
            if (!grCustomStageSssCatalogActive)
#endif
                HSD_GObj_SetupProc(gobj, mn_8022BA1C, 5);
        }

        {
            HSD_GObj* gobj;
            HSD_LObj* lobj1;
            HSD_LObj* lobj2;
            gobj = GObj_Create(3, 4, 0x80);
            lobj1 = HSD_LObjLoadDesc(DP(HSD_LightDesc, sss_data_table->light0));
            lobj2 = HSD_LObjLoadDesc(DP(HSD_LightDesc, sss_data_table->light1));
            HSD_LObjSetNext(lobj1, lobj2);
            HSD_GObjObject_80390A70(gobj, (u8) HSD_GObj_LightKind, lobj1);
            GObj_SetupGXLink(gobj, HSD_GObj_LObjCallback, 0, 0x80);
        }

        {
            HSD_GObj* gobj = GObj_Create(0xE, 0xF, 0);
            HSD_Fog* fog = HSD_FogLoadDesc(DP(HSD_FogDesc, sss_data_table->fog));
            HSD_GObjObject_80390A70(gobj, HSD_GObj_FogKind, fog);
            GObj_SetupGXLink(gobj, fn_8025A974, 0, 0x80);
        }

        {
            HSD_JObj* jobj2;
            HSD_GObj* gobj;
            gobj = GObj_Create(4, 5, 0x80);
            attach_menu_model(gobj);
            {
                HSD_GObj* g = gobj;
                jobj2 = GET_JOBJ(g);
                HSD_GObj_SetupProc(g, fn_8025A91C, 0);
                HSD_JObjReqAnimAll(jobj2, 0.0F);
                HSD_JObjAnimAll(jobj2);
            }
        }

        {
            HSD_JObj* temp_r22_4;
            make_bg_model(&temp_r22_4);
            HSD_JObjReqAnimAll(temp_r22_4, 0.0F);
            HSD_JObjAnimAll(temp_r22_4);
        }

        make_icon_root(spDC);

        for (i = 0; i < 0x12; i++) {
            spDC[i + 1] = spDC[i]->next;
            HSD_JObjReqAnimAll(spDC[i + 1], 0.0F);
            HSD_JObjAnimAll(spDC[i + 1]);
        }

        for (i = 0; i < 0x1D; i++) {
#if MELEE_STAGE_BUILDER_MOD
            if (grCustomStageSssVisibleBySlot[0] != 0xFF) {
                int page;
                bool visible_on_any_page = grCustomStageSssCatalogActive;

                for (page = 0; page < grCustomStageSssPageCount; page++) {
                    if (grCustomStageSssPageSlotIsVisible(page, i)) {
                        visible_on_any_page = true;
                        break;
                    }
                }
                mnStageSel_803F06D0[i].x8 =
                    visible_on_any_page ? 2 : 0;
            } else {
                mnStageSel_803F06D0[i].x8 =
                    gm_80164430(mnStageSel_803F06D0[i].stkind) ? 2 : 1;
            }
            if (grCustomStageAutoStartEnabled() &&
                mnStageSel_803F06D0[i].x8 >= 2)
            {
                if (single_visible_slot >= 0) {
                    single_visible_slot = -2;
                } else {
                    single_visible_slot = i;
                }
            }
#else
            mnStageSel_803F06D0[i].x8 =
                gm_80164430(mnStageSel_803F06D0[i].stkind) ? 2 : 1;
#endif
        }

        for (i = 0; i <= 0xA; i++) {
            HSD_JObj* temp_r22_6;
            HSD_JObj* jobj;
            make_stage_icon(&temp_r22_6);
            jobj = temp_r22_6;
            lb_8000C1C0(jobj, spDC[i]);
            mnStageSel_803F06D0[i * 2].x0 = temp_r22_6->child->next;
            switch (mnStageSel_803F06D0[i * 2].x8) {
            case 0:
                HSD_JObjSetFlags(mnStageSel_803F06D0[i * 2].x0, JOBJ_HIDDEN);
                break;
            case 1:
                HSD_JObjReqAnimAllByFlags(mnStageSel_803F06D0[i * 2].x0, 0x10,
                                          1.0F);
                break;
            default:
                HSD_JObjReqAnimAllByFlags(mnStageSel_803F06D0[i * 2].x0, 0x10,
                                          mnStageSel_803F06D0[i * 2].x9 / 2 +
                                              2);
                break;
            }
            mnStageSel_803F06D0[i * 2 + 1].x0 = temp_r22_6->child;
            switch (mnStageSel_803F06D0[i * 2 + 1].x8) {
            case 0:
                HSD_JObjSetFlags(mnStageSel_803F06D0[i * 2 + 1].x0,
                                 JOBJ_HIDDEN);
                break;
            case 1:
                HSD_JObjReqAnimAllByFlags(mnStageSel_803F06D0[i * 2 + 1].x0,
                                          0x10, 1.0F);
                break;
            default:
                HSD_JObjReqAnimAllByFlags(
                    mnStageSel_803F06D0[i * 2 + 1].x0, 0x10,
                    mnStageSel_803F06D0[i * 2 + 1].x9 / 2 + 2);
                break;
            }
            HSD_JObjAnimAll(jobj);
            HSD_ForeachAnim(jobj, JOBJ_TYPE, TOBJ_MASK, HSD_AObjStopAnim,
                            AOBJ_ARG_AOV, NULL);
        }

        for (i = 0xB; i <= 0xF; i++) {
            HSD_JObj* jobj;
            HSD_GObj* gobj = GObj_Create(4, 5, 0x80);
            s32 temp_r22_7;
            HSD_JObj* temp_r23_3;
            jobj = HSD_JObjLoadJoint(DP(HSD_Joint,
                                        sss_models->icon_special.joint));
            HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, jobj);
            GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 4, 0x83);
            HSD_GObj_SetupProc(gobj, mn_8022EAE0, 3);
            HSD_JObjAddAnimAll(jobj,
                               DP(HSD_AnimJoint,
                                  sss_models->icon_special.animjoint),
                               DP(HSD_MatAnimJoint,
                                  sss_models->icon_special.matanim_joint),
                               DP(HSD_ShapeAnimJoint,
                                  sss_models->icon_special.shapeanim_joint));
            temp_r23_3 = gobj->hsd_obj;
            lb_8000C1C0(temp_r23_3, spDC[i]);
            mnStageSel_803F06D0[i + 13].x0 = temp_r23_3;
            switch (mnStageSel_803F06D0[i + 13].x8) {
            case 1:
                mnStageSel_803F06D0[i + 13].x8 = 0;
                /* fallthrough */
            case 0:
                HSD_JObjSetFlagsAll(temp_r23_3, JOBJ_HIDDEN);
                break;
            default:
                temp_r22_7 = mnStageSel_803F06D0[i + 13].x9 - 0x16;
                do_anim(temp_r23_3, temp_r22_7);
                break;
            }
        }

        {
            HSD_JObj* jobj;
            HSD_GObj* gobj = GObj_Create(4, 5, 0x80);
            HSD_JObj* temp_r22_8;
            jobj = HSD_JObjLoadJoint(DP(HSD_Joint,
                                        sss_models->icon_random.joint));
            HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, jobj);
            GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 4, 0x83);
            HSD_GObj_SetupProc(gobj, mn_8022EAE0, 3);
            HSD_JObjAddAnimAll(jobj,
                               DP(HSD_AnimJoint,
                                  sss_models->icon_random.animjoint),
                               DP(HSD_MatAnimJoint,
                                  sss_models->icon_random.matanim_joint),
                               DP(HSD_ShapeAnimJoint,
                                  sss_models->icon_random.shapeanim_joint));
            temp_r22_8 = gobj->hsd_obj;
            lb_8000C1C0(temp_r22_8, spDC[0x10]);
#if MELEE_STAGE_BUILDER_MOD
            if (grCustomStageSssVisibleBySlot[0] != 0xFF) {
                mnStageSel_803F06D0[0x1D].x8 =
                    grCustomStageSssPageSlotIsVisible(0, 0x1D) ? 2 : 0;
                if (mnStageSel_803F06D0[0x1D].x8 >= 2) {
                    HSD_JObjReqAnimAll(temp_r22_8, 0.0F);
                    HSD_JObjReqAnimAllByFlags(temp_r22_8, 0x10, 2.0F);
                    HSD_JObjAnimAll(temp_r22_8);
                    HSD_ForeachAnim(temp_r22_8, JOBJ_TYPE, TOBJ_MASK,
                                    HSD_AObjStopAnim, AOBJ_ARG_AOV, 0, 0);
                } else {
                    HSD_JObjSetFlagsAll(temp_r22_8, 0x10);
                }
            } else {
                HSD_JObjReqAnimAll(temp_r22_8, 0.0F);
                HSD_JObjReqAnimAllByFlags(temp_r22_8, 0x10, 2.0F);
                HSD_JObjAnimAll(temp_r22_8);
                HSD_ForeachAnim(temp_r22_8, JOBJ_TYPE, TOBJ_MASK,
                                HSD_AObjStopAnim, AOBJ_ARG_AOV, 0, 0);
            }
#else
            do_anim(temp_r22_8, 2);
#endif
            mnStageSel_803F06D0[0x1D].x0 = temp_r22_8;
        }

        for (i = 0x11; i <= 0x12; i++) {
            HSD_JObj* jobj;
            HSD_AnimJoint* animjoint;
            HSD_GObj* gobj = GObj_Create(4, 5, 0x80);
            s32 temp_r22_9;
            HSD_JObj* temp_r23_6;
            jobj = HSD_JObjLoadJoint(DP(HSD_Joint,
                                        sss_models->icon_large.joint));
            HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, jobj);
            GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 4, 0x83);
            HSD_GObj_SetupProc(gobj, mn_8022EAE0, 3);
            animjoint = DP(HSD_AnimJoint, sss_models->icon_large.animjoint);
            HSD_JObjAddAnimAll(jobj, animjoint,
                               DP(HSD_MatAnimJoint,
                                  sss_models->icon_large.matanim_joint),
                               DP(HSD_ShapeAnimJoint,
                                  sss_models->icon_large.shapeanim_joint));

            temp_r23_6 = gobj->hsd_obj;
            lb_8000C1C0(temp_r23_6, spDC[i]);
            mnStageSel_803F06D0[i + 5].x0 = temp_r23_6;
            switch (mnStageSel_803F06D0[i + 5].x8) {
            case 1:
                mnStageSel_803F06D0[i + 5].x8 = 0;
                /* fallthrough */
            case 0:
                HSD_JObjSetFlagsAll(temp_r23_6, JOBJ_HIDDEN);
                break;
            default:
                temp_r22_9 = mnStageSel_803F06D0[i + 5].x9 - 0x14;
                do_anim(temp_r23_6, temp_r22_9);
                break;
            }
        }


        {
            HSD_JObj* jobj;
            HSD_GObj* gobj;
            gobj = GObj_Create(4, 5, 0x80);
            jobj = HSD_JObjLoadJoint(DP(HSD_Joint,
                                        sss_models->cursor.joint));
            HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, jobj);
            GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 4, 0x86);
            HSD_GObj_SetupProc(gobj, mn_8022EAE0, 2);
            HSD_JObjAddAnimAll(jobj,
                               DP(HSD_AnimJoint,
                                  sss_models->cursor.animjoint),
                               DP(HSD_MatAnimJoint,
                                  sss_models->cursor.matanim_joint),
                               DP(HSD_ShapeAnimJoint,
                                  sss_models->cursor.shapeanim_joint));

            {
                HSD_JObj* jobj2;
                HSD_GObj* g;
                jobj = get_jobj(gobj);
                /* Keep the native neutral start below the catalog grid. Start
                 * from CSS can then roll random without first moving off a tile.
                 * Manager actions still request their own explicit focus snaps. */
                spCC = mnStageSel_803B8550;
                g = gobj;
                jobj2 = jobj;
                HSD_GObj_SetupProc(g, fn_8025A310, 2);
                do_anim(jobj2, mnStageSel_804D50A0 + 1);
                HSD_JObjSetTranslate(jobj2, &spCC);
            }
        }

        if (
#if MELEE_STAGE_BUILDER_MOD
            !grCustomStageSssPackageEnabled()
#else
            true
#endif
        ) {
            HSD_JObj* jobj;
            HSD_GObj* gobj;
            gobj = GObj_Create(HSD_GOBJ_CLASS_FIGHTER, 5, 0x80);
            jobj = HSD_JObjLoadJoint(DP(HSD_Joint,
                                        DP(HSD_Joint, sss_models->stage_name.joint)));
            HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, jobj);
            GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 4, 0x84);
            HSD_GObj_SetupProc(gobj, mn_8022EAE0, 1);
            HSD_JObjAddAnimAll(jobj,
                               DP(HSD_AnimJoint,
                                  DP(HSD_AnimJoint, sss_models->stage_name.animjoint)),
                               DP(HSD_MatAnimJoint,
                                  DP(HSD_MatAnimJoint, sss_models->stage_name.matanim_joint)),
                               DP(HSD_ShapeAnimJoint,
                                  DP(HSD_ShapeAnimJoint, sss_models->stage_name.shapeanim_joint)));
            {
                struct StageSelUserData* userdata;
                HSD_JObj* jobj = GET_JOBJ(gobj);
                {
                    userdata = HSD_MemAlloc(sizeof(struct StageSelUserData));
                    GObj_InitUserData(gobj, 4, HSD_Free, userdata);
                    HSD_GObj_SetupProc(gobj, fn_80259D84, 1);
#if MELEE_STAGE_BUILDER_MOD
                    userdata->x0 = mnStageSel_804D6CAE;
#else
                    userdata->x0 = 0x1E;
#endif
                    userdata->x4 = 0;
                    userdata->x2 = 0;
                }
            }
        }

        {
            HSD_JObj* jobj;
            HSD_GObj* gobj = GObj_Create(4, 5, 0x80);
            jobj = HSD_JObjLoadJoint(DP(HSD_Joint,
                                        sss_models->stage_preview.joint));
            HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, jobj);
            GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 4, 0x81);
            HSD_GObj_SetupProc(gobj, mn_8022EAE0, 1);
            HSD_JObjAddAnimAll(jobj,
                               DP(HSD_AnimJoint,
                                  sss_models->stage_preview.animjoint),
                               DP(HSD_MatAnimJoint,
                                  sss_models->stage_preview.matanim_joint),
                               DP(HSD_ShapeAnimJoint,
                                  sss_models->stage_preview.shapeanim_joint));

#if MELEE_STAGE_BUILDER_MOD
            if (grCustomStageSssPackageEnabled()) {
                HSD_JObjSetFlagsAll(jobj, 0x10);
            } else
#endif
            {
                HSD_GObj* g;
                HSD_JObj* jobj;
                struct StagePreviewUserData* temp_r3_14;
                g = gobj;
                jobj = GET_JOBJ(g);
                temp_r3_14 = HSD_MemAlloc(sizeof(*temp_r3_14));
                GObj_InitUserData(g, 4, HSD_Free, temp_r3_14);
                HSD_GObj_SetupProc(g, fn_8025A090, 1);
                HSD_JObjReqAnimAll(jobj, 0.0F);
                HSD_JObjAnimAll(jobj);
                HSD_ForeachAnim(jobj, JOBJ_TYPE, ALL_TYPE_MASK,
                                HSD_AObjStopAnim, AOBJ_ARG_AOV, NULL);
                HSD_JObjSetTranslateX(jobj, 100.0F);
                temp_r3_14->x0 = 0x1E;
                temp_r3_14->x4 = 0;
            }
        }

        {
            HSD_JObj* jobj;
            HSD_GObj* gobj = GObj_Create(4, 5, 0x80);
            HSD_JObj* temp_r3_15 =
                HSD_JObjLoadJoint(DP(HSD_Joint,
                                     sss_models->icon_hover.joint));
            s32* temp_r3_16;
            HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, temp_r3_15);
            GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 4, 0x85);
            HSD_GObj_SetupProc(gobj, mn_8022EAE0, 1);
            HSD_JObjAddAnimAll(temp_r3_15,
                               DP(HSD_AnimJoint,
                                  sss_models->icon_hover.animjoint),
                               DP(HSD_MatAnimJoint,
                                  sss_models->icon_hover.matanim_joint),
                               DP(HSD_ShapeAnimJoint,
                                  sss_models->icon_hover.shapeanim_joint));
            jobj = gobj->hsd_obj;
            temp_r3_16 = HSD_MemAlloc(sizeof(*temp_r3_16));
            GObj_InitUserData(gobj, 4, HSD_Free, temp_r3_16);
            *temp_r3_16 = 0;
            HSD_GObj_SetupProc(gobj, fn_8025A560, 1);
            HSD_JObjSetTranslateX(jobj, 100.0F);
        }

#if MELEE_STAGE_BUILDER_MOD
        grCustomStageSssApplyPageVisuals();
        grCustomStageSssCreateThumbnails();
        grCustomStageSssCreateLabels();
        if (grCustomStageSssPackageEnabled()) {
            HSD_GObj_SetupProc(GObj_Create(0, 1, 0x80),
                                  grCustomStageSssPollProc, 0);
        }
#endif

        lbAudioAx_80023F28(gmMainLib_8015ECB0());
#ifdef TARGET_PC
        if (pc_rank_session_active()) rankStageCreate();
#endif

#if MELEE_STAGE_BUILDER_MOD
        if (single_visible_slot >= 0) {
            mnStageSel_804D6CAE = single_visible_slot;
            mnStageSel_804D6CAF = 2;
        }
#endif
    }
}

static inline HSD_PadStatus* get_pad(u8 i)
{
    return &HSD_PadCopyStatus[i];
}

/// OnFrame
void mnStageSel_Scene_OnFrame(void)
{
#ifdef TARGET_PC
    if (rank_text) {
        if (!pc_rank_session_active()) { gm_801A4B60(); return; }
        rankStageFrame();
        return;
    }
#endif
#if MELEE_STAGE_BUILDER_MOD
    if (grCustomStageSssManageTick()) {
        mnStageSel_804D6CA0 = 0;
        mnStageSel_804D6CAC = mnStageSel_804D6CAD = 0;
        return;
    }
#endif
    if (mnStageSel_State->force_stage_id >= 0) {
        mnStageSel_804D6CAF = 2;
        mnStageSel_State->vs.start.rules.stkind = mnStageSel_State->force_stage_id;
        gm_801A4B60();
        return;
    }
    if (mnStageSel_State->no_lras == 0 && mn_8022F218()) {
#if MELEE_STAGE_BUILDER_MOD
        if (grCustomStageSssCatalogActive && mnCustomStageCatalogDirty()) {
            grCustomStageSssBeginRandomFlush(SSS_RANDOM_MAIN_MENU, 0,
                mnStageSel_804D50A0, false);
            return;
        }
        if (grCustomStageSssCatalogActive && !mnCustomStageCatalogShutdown()) return;
#endif
        sfxBack();
        lb_800145F4();
        HSD_GObjFree(mnStageSel_804D6C9C);
        mn_8022F268();
        gm_ChangeGameModeAfterCurrentScene(GM_MENU);
        gm_801A4B60();
        return;
    }
    bool b_pressed = false;
    if (mnStageSel_804D50A0 < 0) {
        mnStageSel_804D6CA0 = 0;
        mnStageSel_804D6CA0 |= HSD_PadCopyStatus[0].trigger;
        mnStageSel_804D6CA0 |= HSD_PadCopyStatus[1].trigger;
        mnStageSel_804D6CA0 |= HSD_PadCopyStatus[2].trigger;
        mnStageSel_804D6CA0 |= HSD_PadCopyStatus[3].trigger;
        b_pressed = (mnStageSel_804D6CA0 & 0x200) != 0;
        {
            int i;
            for (i = 0; i < 4; i++) {
                mnStageSel_804D6CAC = get_pad(i)->stickX;
                mnStageSel_804D6CAD = get_pad(i)->stickY;
                if (get_pad(i)->stickX < -0x1E || get_pad(i)->stickX > +0x1E ||
                    get_pad(i)->stickY < -0x1E || get_pad(i)->stickY > +0x1E)
                {
                    break;
                }
            }
        }
    } else {
        mnStageSel_804D6CA0 = get_pad(mnStageSel_804D50A0)->trigger;
        mnStageSel_804D6CAC = get_pad(mnStageSel_804D50A0)->stickX;
        mnStageSel_804D6CAD = get_pad(mnStageSel_804D50A0)->stickY;
#ifdef TARGET_PC
        if (netStageSel_Active() && !pc_rank_session_active()) {
            b_pressed = (HSD_PadCopyStatus[0].trigger & 0x200) ||
                        (HSD_PadCopyStatus[1].trigger & 0x200);
        } else
#endif
        {
            b_pressed = (mnStageSel_804D6CA0 & 0x200) != 0;
        }
    }
    if (mnStageSel_804D6CAC < -0x1E) {
        mnStageSel_804D6CAC += 0x1E;
    } else if (mnStageSel_804D6CAC > 0x1E) {
        mnStageSel_804D6CAC -= 0x1E;
    } else {
        mnStageSel_804D6CAC = 0;
    }
    if (mnStageSel_804D6CAD < -0x1E) {
        mnStageSel_804D6CAD += 0x1E;
    } else if (mnStageSel_804D6CAD > 0x1E) {
        mnStageSel_804D6CAD -= 0x1E;
    } else {
        mnStageSel_804D6CAD = 0;
    }
#if MELEE_STAGE_BUILDER_MOD
    if (grCustomStageSssPackageEnabled()) {
        u32 custom_stage_trigger_word =
            mnStageSel_804D6CA0 | grCustomStageSssReadTriggerWord();

        if (mnStageSel_804D6CAF == 0 && grCustomStageSssPageCount > 1 &&
            (custom_stage_trigger_word & (HSD_PAD_L | HSD_PAD_R)) != 0)
        {
            if ((custom_stage_trigger_word & HSD_PAD_R) != 0) {
                grCustomStageSssSwitchFolder(1);
            } else {
                grCustomStageSssSwitchFolder(-1);
            }
            mnStageSel_804D6CA0 &= ~(HSD_PAD_L | HSD_PAD_R);
            return;
        }

        if (grCustomStageSssStartButtonTick(custom_stage_trigger_word)) return;
        if (grCustomStageHarnessForceSssSlot >= 0) {
            if (grCustomStageSssStartForcedSlot(grCustomStageHarnessForceSssSlot)) {
                return;
            }
        }
        if (mnStageSel_804D6CAF == 2) {
            if (grCustomStageSssStartSelectedSlot(false)) {
                return;
            }
        }
        if (mnStageSel_804D6CAF == 0 &&
            (grCustomStageSssSlotIsSelectable(mnStageSel_804D6CAE) ||
             (grCustomStageSssCatalogActive ?
                mnStageSel_804D6CAE == GR_CUSTOM_SSS_CATALOG_RANDOM_SLOT :
                mnStageSel_804D6CAE == 0x1D) ||
             (!grCustomStageSssCatalogActive && mnStageSel_804D6CAE == 0x1E)) &&
            (custom_stage_trigger_word & HSD_PAD_A))
        {
            if (grCustomStageSssStartSelectedSlot(true)) {
                return;
            }
        }
        if (mnStageSel_804D6CA4 != 0) {
            mnStageSel_804D6CA4 -= 1;
            return;
        }
        if (mnStageSel_804D6CAF == 1 &&
            grCustomStageSssSlotUsesCustomDat(mnStageSel_804D6CAE) &&
            grCustomStageSelectedSssSlot ==
                grCustomStageSssPackageEntryForCurrentSelection())
        {
            mnStageSel_804D6CAF = 2;
            if (grCustomStageSssStartSelectedSlot(false)) {
                return;
            }
        }
    }
#endif
    if (mnStageSel_804D6CA4 != 0) {
        mnStageSel_804D6CA4 -= 1;
        return;
    }
    if (mnStageSel_State->x1 == 0 && b_pressed && mnStageSel_804D6CAF == 0)
    {
#if MELEE_STAGE_BUILDER_MOD
        if (grCustomStageSssCatalogActive && mnCustomStageCatalogDirty()) {
            grCustomStageSssBeginRandomFlush(SSS_RANDOM_BACK, 0,
                mnStageSel_804D50A0, false);
            return;
        }
        if (grCustomStageSssCatalogActive && !mnCustomStageCatalogShutdown()) return;
#endif
        sfxBack();
        gm_801A4B60();
    }
    if (mnStageSel_804D6CAF == 2) {
#ifdef TARGET_PC
        if (netStageSel_Active() && !pc_rank_session_active()) {
            netStageSel_Poll();
            if (pc_net_peer_status() != 0) {
                gm_801A4B60();
                return;
            }
            if (net_remote_pick < 0) {
                return; /* opponent still choosing; keep showing our pick */
            }
            mnStageSel_804D6CAE = netStageSel_Resolve();
            if (mnStageSel_804D6CAE >= NUM_STAGES) {
                mnStageSel_804D6CAE = netStageSel_Random();
            }
        }
#endif
#if MELEE_STAGE_BUILDER_MOD
        if (grCustomStageSssPackageEnabled()) {
            mnStageSel_State->vs.start.rules.stkind =
                grCustomStageSssLoadIdForSlot(mnStageSel_804D6CAE);
        } else
#endif
        {
            mnStageSel_State->vs.start.rules.stkind =
                mnStageSel_803F06D0[mnStageSel_804D6CAE].stkind;
        }
#ifdef TARGET_PC
        if (pc_net_active()) pc_log_line("sss: resolved cell %d stage %d", mnStageSel_804D6CAE, mnStageSel_State->vs.start.rules.stkind);
#endif
        gm_801A4B60();
    }
}

void mnStageSel_Scene_OnExit(UNUSED void* exit_data)
{
#ifdef TARGET_PC
    if (rank_text) { HSD_SisLib_803A5CC4(rank_text); rank_text = NULL; }
#endif
#if MELEE_STAGE_BUILDER_MOD
    mnStagePreviewReset();
    grCustomStageSssManageClose();
    if (grCustomStageSssCatalogActive) mnCustomStageCatalogShutdown();
#endif
    if (mnStageSel_804D6C94 != NULL) {
        lbArchive_80016EFC(mnStageSel_804D6C94);
        mnStageSel_804D6C94 = NULL;
    }
    {
        SSSData* sss = mnStageSel_State;
        sss->start_game = mnStageSel_804D6CAF == 2 ? true : false;
        if (sss->start_game) {
            PreloadedGameModeState* cache = lbDvd_GetPreloadCacheScene();
            cache->game_cache.stkind = sss->vs.start.rules.stkind;
            lbDvd_80018254();
        }
    }
}

int mnSelStageRandom(void)
{
#if MELEE_STAGE_BUILDER_MOD
    int package_entry;
    int slot = mnStageSel_802599EC();
    if (slot < 0) {
        /* Auto-stage/tournament callers require a real stage ID and cannot
         * present the SSS empty-pool prompt. Use retail Battlefield without
         * mutating the saved pool. Interactive SSS refuses an empty pool. */
        grCustomStageSelectedSssSlot = -1;
        grCustomStageSelectedLogicalStageId = 0;
        grCustomMusicSelectStage(0);
        Stage_SetActiveCustomSssSlot(-1);
        return St_Kind_Battle;
    }

#if MELEE_STAGE_BUILDER_MOD
    if (grCustomStageSssPackageEnabled()) {
        if (grCustomStageSssSlotUsesCustomDat(slot)) {
            package_entry = grCustomStageSssPackageEntryForSlot(slot);
            grCustomStageSelectedSssSlot = package_entry;
            if (!grCustomStageSssApplyMetaStageSelection(slot)) {
                grCustomStageSelectedSssSlot = -1;
            }
        } else {
            grCustomStageSelectedSssSlot = -1;
        }
        Stage_SetActiveCustomSssSlot(grCustomStageSelectedSssSlot);
    }
#endif
    return
#if MELEE_STAGE_BUILDER_MOD
        grCustomStageSssPackageEnabled()
            ? grCustomStageSssLoadIdForSlot(slot)
            :
#endif
              mnStageSel_803F06D0[slot].stkind;
#else
    return mnStageSel_803F06D0[mnStageSel_802599EC()].stkind;
#endif
}

int mnStageSel_8025BC08(int idx)
{
#if MELEE_STAGE_BUILDER_MOD
    if (grCustomStageSssCatalogActive) return grCustomStageSssLoadIdForSlot(idx);
    if (grCustomStageSssPackageEnabled() && idx >= 0 &&
        idx < GR_CUSTOM_SSS_STAGE_SLOT_COUNT)
    {
        return grCustomStageSssLoadIdForSlot(idx);
    }
#endif
    return mnStageSel_803F06D0[idx].stkind;
}

#ifdef TARGET_PC
/* Imported configuration contains only the three byte IDs from each console
 * row. Keep native object pointers and all runtime cursor state untouched. */
bool pc_builder_apply_sss_ids(const unsigned char* ids, size_t size)
{
    size_t i;
    if (ids == NULL || size != 30 * 3) return false;
    for (i = 0; i < 30; ++i) {
        if (ids[i * 3 + 1] >= 30) return false;
    }
    for (i = 0; i < 30; ++i) {
        mnStageSel_803F06D0[i].x9 = ids[i * 3];
        mnStageSel_803F06D0[i].xA = ids[i * 3 + 1];
        mnStageSel_803F06D0[i].stkind = ids[i * 3 + 2];
    }
    return true;
}
#endif

#ifdef TARGET_PC
#include "pc/stage_builder_bindings_mnstagesel.inc"
#endif
