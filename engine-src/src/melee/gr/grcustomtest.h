#ifndef MELEE_GR_CUSTOM_TEST_H
#define MELEE_GR_CUSTOM_TEST_H

#include <Runtime/platform.h>

typedef enum GrCustomTestCameraMode {
    GR_CUSTOM_TEST_CAMERA_NORMAL = 0,
    GR_CUSTOM_TEST_CAMERA_WHOLE_STAGE = 1
} GrCustomTestCameraMode;

/* Source-defined launch data, never a fixed-address patch. Big endian bytes:
 * 0..3 GRTL, 4 version(1), 5 enabled(1), 6 CharacterKind, 7 camera mode,
 * 8..11 logical stage ID, 12..13 GRCS stage index, 14..19 reserved zero.
 * Enabled Test Stage sessions always ignore saved geometry and cannot write
 * stage records. The request is consumed once; Restart retains the session. */
extern u8 grCustomTestLaunchConfig[20];
bool grCustomTestLaunchConsume(void);
bool grCustomTestLaunchIsActive(void);
bool grCustomTestLaunchIsPending(void);
u32 grCustomTestLaunchStageId(void);
u16 grCustomTestLaunchStageIndex(void);
u8 grCustomTestLaunchGetCameraMode(void);
void grCustomTestLaunchSetCameraMode(u8 mode);
bool grCustomTestLaunchIgnoresSavedEdits(void);
bool grCustomTestLaunchCanWriteStage(void);
void grCustomTestLaunchSelected(void);
void grCustomTestLaunchClear(void);
bool grCustomTestLaunchBeginVs(void);
bool grCustomTestLaunchRestartInput(u32 held, u32 trigger);

#endif
