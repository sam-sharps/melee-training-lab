#include <melee/gr/grcustomhost.h>
#include "grcustomplatform.h"

#if MELEE_STAGE_BUILDER_MOD

#include <sysdolphin/baselib/forward.h>
#include <melee/gr/grlib.h>
#include <melee/gr/ground.h>
#include <melee/gr/stage.h>
#include <melee/gr/types.h>
#include <melee/gr/grzakogenerator.h>

extern StageInfo stage_info;

#define GR_CUSTOM_HOST_CALLBACK_COUNT 32

static void grCustomHost_OnInit(void);
static void grCustomHost_OnDemoInit(int unused);
static void grCustomHost_OnLoad(void);
static void grCustomHost_OnStart(void);
static bool grCustomHost_Callback4(void);
static GR_CUSTOM_TOUCH_LINE_RESULT* grCustomHost_OnTouchLine(enum_t line_id);
static bool grCustomHost_OnCheckShadowRender(Vec3* position, int arg1,
                                             HSD_JObj* jobj);

static StageCallbacks grCustomHostCallbacks[GR_CUSTOM_HOST_CALLBACK_COUNT] = {
    { 0 },
};
static StageData* grCustomHostPhysicalStageData;
s32 grCustomHostPhysicalStageId = -1;

StageData grCustomHost_StageData = {
    Gr_Kind_Custom,
    grCustomHostCallbacks,
    "/GrNBa.dat",
    grCustomHost_OnInit,
    grCustomHost_OnDemoInit,
    grCustomHost_OnLoad,
    grCustomHost_OnStart,
    grCustomHost_Callback4,
    grCustomHost_OnTouchLine,
    grCustomHost_OnCheckShadowRender,
    1,
    NULL,
    0,
};

static void grCustomHost_OnDemoInit(int unused)
{
    if (grCustomHostPhysicalStageData != NULL &&
        grCustomHostPhysicalStageData->on_demo_init != NULL)
    {
        grCustomHostPhysicalStageData->on_demo_init(unused);
    }
}

static void grCustomHost_OnInit(void)
{
    if (grCustomHostPhysicalStageData != NULL &&
        grCustomHostPhysicalStageData->on_init != NULL)
    {
        grCustomHostPhysicalStageData->on_init();
        return;
    }

    stage_info.unk8C.b4 = 1;
    stage_info.unk8C.b5 = 1;
    Ground_801C39C0();
    Ground_801C3BB4();
    grLib_801C9A10();
}

static void grCustomHost_OnLoad(void)
{
    if (grCustomHostPhysicalStageData != NULL &&
        grCustomHostPhysicalStageData->on_load != NULL)
    {
        grCustomHostPhysicalStageData->on_load();
    }
}

static void grCustomHost_OnStart(void)
{
    grZakoGenerator_801CAE04(false);
}

static bool grCustomHost_Callback4(void)
{
    return false;
}

static GR_CUSTOM_TOUCH_LINE_RESULT* grCustomHost_OnTouchLine(enum_t line_id)
{
    (void) line_id;
    return NULL;
}

static bool grCustomHost_OnCheckShadowRender(Vec3* position, int arg1,
                                             HSD_JObj* jobj)
{
    (void) position;
    (void) arg1;
    (void) jobj;
    return false;
}

void grCustomHost_ConfigurePhysicalStage(GrKind physical_stage_id,
                                         StageData* physical_stage_data)
{
    grCustomHostPhysicalStageId = physical_stage_id;
    grCustomHostPhysicalStageData = physical_stage_data;

    if (physical_stage_data == NULL || physical_stage_id == Gr_Kind_Custom) {
        grCustomHostPhysicalStageId = -1;
        grCustomHostPhysicalStageData = NULL;
        grCustomHost_StageData.callbacks = grCustomHostCallbacks;
        grCustomHost_StageData.flags2 = 1;
        grCustomHost_StageData.joints = NULL;
        grCustomHost_StageData.joint_count = 0;
        return;
    }

    // The archive provides visual prefab trees and their map callbacks. The
    // custom host still owns lifecycle, collision, metadata, and hazards.
    // Never copy the physical stage's collision-joint bindings: GRCS installs
    // one controlled runtime joint, while vanilla stages such as FoD bind and
    // update additional native joints that do not exist in that runtime.
    grCustomHost_StageData.callbacks = physical_stage_data->callbacks;
    grCustomHost_StageData.flags2 = physical_stage_data->flags2;
    grCustomHost_StageData.joints = NULL;
    grCustomHost_StageData.joint_count = 0;
}


#endif
