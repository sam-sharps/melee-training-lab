#include "gmpause.h"

#include "gm_unsplit.h"
#if MELEE_STAGE_BUILDER_MOD
#include <melee/cm/camera.h>
#include <melee/gr/grcustomeditui.h>
#include <melee/gr/grcustommenudraw.h>
#include <melee/gr/grcustommenunative.h>
#include <melee/gr/grcustomtest.h>
#include <stdio.h>
#endif
#include <melee/lb/lbarchive.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/sc/types.h>
#include <sysdolphin/baselib/controller.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/gobjobject.h>
#include <sysdolphin/baselib/gobjproc.h>
#include <sysdolphin/baselib/jobj.h>

struct PauseData {
    /* +0 */ HSD_JObj* background;
    /* +4 */ HSD_JObj* analog_stick;
    /* +8 */ HSD_JObj* lras;
    /* +C */ HSD_JObj* z;
    /* +10 */ HSD_JObj* analog_stick_outline;
    /* +14 */ s32 slot;
};

static struct PauseData lbl_80479B10;
static HSD_Archive* lbl_804D6700;
static HSD_GObj* lbl_804D6704;

#if MELEE_STAGE_BUILDER_MOD
static const GXColor pause_white = { 242, 247, 244, 255 };
static const GXColor pause_muted = { 165, 185, 188, 255 };
static const GXColor pause_amber = { 255, 212, 71, 255 };

static void gm_CustomPauseAction(const char* key, const char* action,
                                 f32 x, f32 y, f32 key_width, f32 width)
{
    grCustomMenuRect(x, y - 3, key_width, 25, GR_MENU_PANEL, 255);
    grCustomNativeMenuText(key, x + 6, y, 17, key_width - 12, pause_amber);
    grCustomNativeMenuText(action, x + key_width + 10, y, 17,
                           width - key_width - 10, pause_white);
}

static void gm_CustomSoloPausePanel(void)
{
    char zoom[16];
    bool whole = grCustomTestLaunchGetCameraMode() ==
        GR_CUSTOM_TEST_CAMERA_WHOLE_STAGE;
    sprintf(zoom, "%d%%", (int) (grCustomCameraZoom * 100.0F + 0.5F));
    grCustomNativeMenuBegin();
    if (!grCustomCameraControlsVisible) {
        /* State only: help is intentionally undisclosed until Z is used. */
        grCustomMenuRect(160, GR_MENU_SAFE_TOP, 320, 42, GR_MENU_INK, 236);
        grCustomMenuOutline(160, GR_MENU_SAFE_TOP, 320, 42, GR_MENU_MUTED);
        grCustomNativeMenuText("Paused", 176, 58, 22, 104, pause_white);
        grCustomNativeMenuText(whole ? "Fixed" : "Follow",
                               292, 61, 18, 100, pause_amber);
        grCustomNativeMenuText(zoom, 420, 61, 18, 48, pause_white);
    } else {
        /* Native SIS labels and compact key tags share the editor's title-safe
         * hierarchy. The expanded reference never takes camera input away. */
        grCustomMenuRect(GR_MENU_SAFE_LEFT, 204, GR_MENU_SAFE_WIDTH, 228,
                         GR_MENU_INK, 244);
        grCustomMenuOutline(GR_MENU_SAFE_LEFT, 204, GR_MENU_SAFE_WIDTH, 228,
                            GR_MENU_MUTED);
        grCustomMenuRect(80, 248, 480, 1, GR_MENU_PURPLE, 255);
        grCustomNativeMenuText("Paused", 80, 217, 24, 140, pause_white);
        grCustomNativeMenuText(whole ? "Fixed Camera" : "Follow Camera",
                               240, 221, 18, 240, pause_amber);
        grCustomNativeMenuText(zoom, 498, 221, 18, 62, pause_white);
        gm_CustomPauseAction("X", whole ? "Switch to Follow" : "Switch to Fixed",
                              80, 264, 40, 238);
        gm_CustomPauseAction("Y", "Recenter + reset", 80, 296, 40, 238);
        gm_CustomPauseAction("L/R", "Zoom out / in", 80, 328, 56, 238);
        gm_CustomPauseAction("Stick", "Rotate", 338, 264, 90, 222);
        gm_CustomPauseAction("C-stick", "Pan", 338, 296, 90, 222);
        gm_CustomPauseAction("Start", "Resume", 338, 328, 90, 222);
        if (grCustomEditUICanEnterFromPause())
            gm_CustomPauseAction("Y+B", "Edit Stage", 80, 360, 64, 238);
        gm_CustomPauseAction("B", "Close help", 338, 360, 90, 222);
        grCustomNativeMenuText("L + R + A + Start: Quit", 80, 389, 15, 480,
                               pause_muted);
        grCustomNativeMenuText("Z: Tap to pin / close, hold to preview",
                               80, 412, 14, 480, pause_muted);
    }
    /* Flush after every panel so native glyphs cannot be covered by geometry. */
    grCustomNativeMenuEnd();
}

static void gm_CustomPauseDraw(HSD_GObj* gobj, intptr_t pass)
{
    if (lbl_80479B10.slot != 99 && grCustomCameraIsSoloPaused()) {
        grCustomMenuDraw(gm_CustomSoloPausePanel);
        return;
    }
    HSD_GObj_JObjCallback(gobj, pass);
}
#endif

void fn_801A0E34(HSD_GObj* arg0)
{
    f32 x;
    f32 y;
    HSD_PadStatus* pad;
    PAD_STACK(8);

    if (lbl_80479B10.slot != 99) {
        x = 10.0F * HSD_PadMasterStatus[(u8) lbl_80479B10.slot].nml_stickX;
        y = 10.0F * HSD_PadMasterStatus[(u8) lbl_80479B10.slot].nml_stickY;
        HSD_JObjSetRotationY(lbl_80479B10.analog_stick, +MTXDegToRad(x));
        HSD_JObjSetRotationX(lbl_80479B10.analog_stick, -MTXDegToRad(y));
    }
}

void gm_801A0FEC(s32 slot, u8 flag)
{
    lbl_80479B10.slot = slot;
    HSD_JObjReqAnimAll(lbl_80479B10.background, (f32) (slot + 1));
    // flag is set by match rules
    if (flag != 0) {
        HSD_JObjClearFlagsAll(lbl_80479B10.background, JOBJ_HIDDEN);
        HSD_JObjSetFlagsAll(lbl_80479B10.lras, JOBJ_HIDDEN);
        HSD_JObjSetFlagsAll(lbl_80479B10.z, JOBJ_HIDDEN);
        HSD_JObjSetFlagsAll(lbl_80479B10.analog_stick, JOBJ_HIDDEN);
        HSD_JObjSetFlagsAll(lbl_80479B10.analog_stick_outline, JOBJ_HIDDEN);
        if (flag & 1) {
            HSD_JObjClearFlagsAll(lbl_80479B10.lras, JOBJ_HIDDEN);
        }
        if (flag & 2) {
            HSD_JObjClearFlagsAll(lbl_80479B10.z, JOBJ_HIDDEN);
        }
        if (flag & 4) {
            HSD_JObjClearFlagsAll(lbl_80479B10.analog_stick, JOBJ_HIDDEN);
            HSD_JObjClearFlagsAll(lbl_80479B10.analog_stick_outline,
                                  JOBJ_HIDDEN);
        }
    } else {
        HSD_JObjSetFlagsAll(lbl_80479B10.background, JOBJ_HIDDEN);
    }
    HSD_JObjAnimAll(lbl_80479B10.background);
}

void gm_801A10FC(int slot)
{
    lbl_80479B10.slot = 99;
    HSD_JObjSetFlagsAll(lbl_80479B10.background, JOBJ_HIDDEN);
}

void fn_801A1134(void)
{
    SceneDesc* scene;
    HSD_GObj* gobj;
    HSD_JObj* jobj;

    lbl_804D6700 =
        lbArchive_80016DBC("GmPause", &scene, "ScGamPause_scene_data", 0);
    gobj = GObj_Create(0xEU, 2U, 0U);
    lbl_804D6704 = gobj;
    jobj = HSD_JObjLoadJoint(DP(HSD_Joint, GM_SCENE_MODEL(scene, 0)->joint));
    lbl_80479B10.background = jobj;
    lb_80011E24(jobj, &lbl_80479B10.analog_stick, 1, -1);
    lb_80011E24(jobj, &lbl_80479B10.lras, 9, -1);
    lb_80011E24(jobj, &lbl_80479B10.z, 10, -1);
    lb_80011E24(jobj, &lbl_80479B10.analog_stick_outline, 11, -1);
    lbl_80479B10.analog_stick = HSD_JObjGetChild(lbl_80479B10.analog_stick);
    HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, jobj);
#if MELEE_STAGE_BUILDER_MOD
    GObj_SetupGXLink(gobj, gm_CustomPauseDraw, 0xBU, 0U);
#else
    GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 0xBU, 0U);
#endif
    gm_8016895C(jobj, GM_SCENE_MODEL(scene, 0), 0);
    HSD_JObjReqAnimAll(jobj, 1.0f);
    HSD_JObjAnimAll(jobj);
    HSD_JObjSetFlagsAll(jobj, JOBJ_HIDDEN);
    HSD_GObj_SetupProc(gobj, fn_801A0E34, 0U);
    lbl_80479B10.slot = 99;
}
