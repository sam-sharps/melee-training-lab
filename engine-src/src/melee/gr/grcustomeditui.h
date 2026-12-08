#ifndef MELEE_GR_GRCUSTOMEDITUI_H
#define MELEE_GR_GRCUSTOMEDITUI_H

#include <Runtime/platform.h>

#if MELEE_STAGE_BUILDER_MOD

#ifndef GR_CUSTOM_EDIT_UI_ENABLED
#define GR_CUSTOM_EDIT_UI_ENABLED 1
#endif

#define GR_CUSTOM_EDIT_UI_ENTRY_BUTTON 0x0800U
#define GR_CUSTOM_EDIT_UI_NO_SELECTION 0xFFFFU

typedef enum GrCustomEditUIState {
    GR_CUSTOM_EDIT_UI_IDLE = 0,
    GR_CUSTOM_EDIT_UI_PENDING_STAGE = 1,
    GR_CUSTOM_EDIT_UI_LOADING_CARD = 2,
    GR_CUSTOM_EDIT_UI_EDITING = 3,
    GR_CUSTOM_EDIT_UI_SAVING_CARD = 4,
    GR_CUSTOM_EDIT_UI_PLAYING = 5,
    GR_CUSTOM_EDIT_UI_ERROR = 6,
    GR_CUSTOM_EDIT_UI_APPLYING_CARD = 7,
    GR_CUSTOM_EDIT_UI_RECOVERING_CARD = 8,
    GR_CUSTOM_EDIT_UI_WAITING_CARD_LOAD = 9,
    GR_CUSTOM_EDIT_UI_SHUTTING_DOWN_CARD = 10,
    GR_CUSTOM_EDIT_UI_RESETTING_STAGE = 11,
    GR_CUSTOM_EDIT_UI_SAVING_FAVORITES = 12,
} GrCustomEditUIState;

typedef enum GrCustomEditUIEntryFailure {
    GR_CUSTOM_EDIT_UI_ENTRY_OK = 0,
    GR_CUSTOM_EDIT_UI_ENTRY_STAGE_MISMATCH = 1,
    GR_CUSTOM_EDIT_UI_ENTRY_NO_PACKAGE = 2,
    GR_CUSTOM_EDIT_UI_ENTRY_WRAPPER_REGISTRATION = 3,
    GR_CUSTOM_EDIT_UI_ENTRY_NO_METADATA = 4,
    GR_CUSTOM_EDIT_UI_ENTRY_NO_MEMORY = 5,
} GrCustomEditUIEntryFailure;

typedef enum GrCustomEditUIAction {
    GR_CUSTOM_EDIT_UI_ACTION_NONE = 0,
    GR_CUSTOM_EDIT_UI_ACTION_SELECT = 1,
    GR_CUSTOM_EDIT_UI_ACTION_MOVE = 2,
    GR_CUSTOM_EDIT_UI_ACTION_ROTATE = 3,
    GR_CUSTOM_EDIT_UI_ACTION_SCALE = 4,
    GR_CUSTOM_EDIT_UI_ACTION_HIDE = 5,
    GR_CUSTOM_EDIT_UI_ACTION_DELETE = 6,
    GR_CUSTOM_EDIT_UI_ACTION_DUPLICATE = 7,
    GR_CUSTOM_EDIT_UI_ACTION_SAVE_AND_PLAY = 8,
    GR_CUSTOM_EDIT_UI_ACTION_DISCARD = 9,
    GR_CUSTOM_EDIT_UI_ACTION_RECOVER_CARD = 10,
    GR_CUSTOM_EDIT_UI_ACTION_PLAY_WITHOUT_SAVE = 11,
    GR_CUSTOM_EDIT_UI_ACTION_MODE = 12,
    GR_CUSTOM_EDIT_UI_ACTION_SURFACE = 13,
    GR_CUSTOM_EDIT_UI_ACTION_REENTER = 14,
    GR_CUSTOM_EDIT_UI_ACTION_CAMERA = 15,
    GR_CUSTOM_EDIT_UI_ACTION_CAMERA_RESET = 16,
    GR_CUSTOM_EDIT_UI_ACTION_PICKER = 17,
    GR_CUSTOM_EDIT_UI_ACTION_ADD_PART = 18,
    GR_CUSTOM_EDIT_UI_ACTION_RESET_STAGE = 19,
} GrCustomEditUIAction;

typedef enum GrCustomEditUIEntrySource {
    GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NONE = 0,
    GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_STAGE_SELECT = 1,
    GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NORMAL_LAUNCH = 2,
    GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_GAMEPLAY = 3,
} GrCustomEditUIEntrySource;

typedef enum GrCustomEditUIBaseCompatibility {
    GR_CUSTOM_EDIT_UI_BASE_UNCHECKED = 0,
    GR_CUSTOM_EDIT_UI_BASE_MATCH = 1,
    GR_CUSTOM_EDIT_UI_BASE_NO_RECORDS = 2,
    GR_CUSTOM_EDIT_UI_BASE_MISMATCH = 3,
} GrCustomEditUIBaseCompatibility;

typedef enum GrCustomEditUIReentryPreserved {
    GR_CUSTOM_EDIT_UI_REENTRY_UNCHECKED = 0,
    GR_CUSTOM_EDIT_UI_REENTRY_MATCH = 1,
    GR_CUSTOM_EDIT_UI_REENTRY_MISMATCH = 2,
} GrCustomEditUIReentryPreserved;

typedef enum GrCustomEditUIMode {
    GR_CUSTOM_EDIT_UI_MODE_TRANSFORM = 0,
    GR_CUSTOM_EDIT_UI_MODE_SURFACE = 1,
    GR_CUSTOM_EDIT_UI_MODE_PICKER = 2,
} GrCustomEditUIMode;

typedef enum GrCustomEditUISurfaceProperty {
    GR_CUSTOM_EDIT_UI_SURFACE_DROP_THROUGH = 0,
    GR_CUSTOM_EDIT_UI_SURFACE_LEFT_LEDGE = 1,
    GR_CUSTOM_EDIT_UI_SURFACE_RIGHT_LEDGE = 2,
    GR_CUSTOM_EDIT_UI_SURFACE_TECHABLE = 3,
    GR_CUSTOM_EDIT_UI_SURFACE_MATERIAL = 4,
    GR_CUSTOM_EDIT_UI_SURFACE_TRACTION = 5,
    GR_CUSTOM_EDIT_UI_SURFACE_COUNT = 6,
} GrCustomEditUISurfaceProperty;

extern volatile u8 grCustomEditUIState;
extern volatile u8 grCustomEditUIMode;
extern volatile u8 grCustomEditUISurfaceProperty;
extern volatile s8 grCustomEditUIControllerPort;
extern volatile s8 grCustomEditUIRequestedSssSlot;
extern volatile u16 grCustomEditUIRequestedStageIndex;
extern volatile u16 grCustomEditUISelectedItem;
extern volatile u16 grCustomEditUIItemCount;
extern volatile u32 grCustomEditUIActiveStageIdHash;
extern volatile u32 grCustomEditUISelectedComponentIdHash;
extern volatile u8 grCustomEditUILastAction;
extern volatile s32 grCustomEditUILastCardResult;
extern volatile u8 grCustomEditUIEntryFailure;
extern volatile u8 grCustomEditUINormalOverridesApplied;
extern volatile u8 grCustomEditUIInitialLoadConcealed;
extern volatile u32 grCustomEditUIInitialLoadCoverFrames;
extern volatile u16 grCustomEditUILoadedRecordCount;
extern volatile f32 grCustomEditUISelectedX;
extern volatile f32 grCustomEditUISelectedY;
extern volatile f32 grCustomEditUISelectedRotation;
extern volatile f32 grCustomEditUISelectedScaleX;
extern volatile f32 grCustomEditUISelectedScaleY;
extern volatile u16 grCustomEditUISelectedMaterial;
extern volatile u16 grCustomEditUISelectedTractionCode;
extern volatile u8 grCustomEditUISelectedDropThrough;
extern volatile u8 grCustomEditUISelectedLeftLedge;
extern volatile u8 grCustomEditUISelectedRightLedge;
extern volatile u8 grCustomEditUISelectedTechable;
extern volatile u8 grCustomEditUISelectedHidden;
extern volatile u8 grCustomEditUISelectedDeleted;
extern volatile u8 grCustomEditUISelectedIsClone;
extern volatile u8 grCustomEditUIWorkspaceActive;
extern volatile u8 grCustomEditUIHudLive;
extern volatile u32 grCustomEditUIOverlayCreateCount;
extern volatile u16 grCustomEditUIEntryDwellTicks;
extern volatile u8 grCustomEditUIEntrySource;
extern volatile u8 grCustomEditUIPauseOwned;
extern volatile u8 grCustomEditUIMusicPauseOwned;
extern volatile u8 grCustomEditUICameraOwned;
extern volatile u8 grCustomEditUICameraControlActive;
extern volatile f32 grCustomEditUICameraPanX;
extern volatile f32 grCustomEditUICameraPanY;
extern volatile f32 grCustomEditUICameraDistance;
extern volatile u32 grCustomEditUICameraResetCount;
extern volatile u8 grCustomEditUISessionRetained;
extern volatile u8 grCustomEditUIBaseCompatibility;
extern volatile u16 grCustomEditUIActivePackageVersion;
extern volatile u8 grCustomEditUIActivePackageSha1[20];
extern volatile u16 grCustomEditUIFrozenMotionFrame;
extern volatile u32 grCustomEditUIFreezeAcquireCount;
extern volatile u32 grCustomEditUIResumeCount;
extern volatile u32 grCustomEditUIReentryCount;
extern volatile u32 grCustomEditUIRuntimeFingerprint;
extern volatile u32 grCustomEditUIReentryExpectedFingerprint;
extern volatile u8 grCustomEditUIReentryPreserved;
extern volatile u32 grCustomEditUICloneWrapperCreateCount;
extern volatile u32 grCustomEditUICloneWrapperDestroyCount;
extern volatile u32 grCustomEditUICloneSlotReleaseCount;
extern volatile u16 grCustomEditUICloneWrapperLiveCount;
extern volatile u16 grCustomEditUIResetReleasedCloneCount;
extern volatile u8 grCustomEditUICloneTeardownBalanced;
extern volatile u8 grCustomEditUIStartInterceptedThisFrame;
extern volatile u32 grCustomEditUIStartInterceptCount;
extern volatile u32 grCustomEditUIStockStartPassThroughCount;
extern volatile u32 grCustomEditUILastStartTriggerBeforeConsume;
extern volatile u32 grCustomEditUILastStartTriggerAfterConsume;
extern volatile u8 grCustomEditUIBaseReplaceConfirmPending;
extern volatile u32 grCustomEditUIBaseReplacementCount;
extern volatile u8 grCustomEditUIResetConfirmPending;
extern volatile u32 grCustomEditUIStageResetCount;
extern volatile u8 grCustomEditUIPickerIndex;
extern volatile u8 grCustomEditUIPickerCount;
extern volatile u32 grCustomEditUIPickerComponentIdHash;
extern volatile u8 grCustomEditUISelectionHighlightLive;
extern volatile f32 grCustomEditUISelectionHighlightLeft;
extern volatile f32 grCustomEditUISelectionHighlightRight;
extern volatile f32 grCustomEditUISelectionHighlightTop;
extern volatile f32 grCustomEditUISelectionHighlightBottom;
extern volatile f32 grCustomEditUICursorX;
extern volatile f32 grCustomEditUICursorY;
extern volatile u16 grCustomEditUISelectionCount;
extern volatile u8 grCustomEditUIPrototypeMode;
extern volatile u8 grCustomEditUIHelpOpen;
extern volatile u16 grCustomEditUIHistoryCount;
extern volatile u16 grCustomEditUIHistoryPosition;
extern volatile u32 grCustomEditUIModelRevision;
extern volatile u16 grCustomEditUIModelError;
extern volatile u16 grCustomEditUIShapePointCount;
extern volatile u16 grCustomEditUIShapeTriangleCount;
extern volatile u16 grCustomEditUIShapeSelectedPoint;
extern volatile u16 grCustomEditUIShapeMirrorPoint;
extern volatile u16 grCustomEditUIOutlinePointCount;
extern volatile u16 grCustomEditUISourceLine;
extern volatile u8 grCustomEditUICollisionKind;
extern volatile u8 grCustomEditUICollisionEffectiveKind;
extern volatile u32 grCustomEditUIShapeHash;
extern volatile u8 grCustomEditUISnapEnabled;
extern volatile u8 grCustomEditUISnapFlags;
extern volatile u8 grCustomEditUISnapLabel;
extern volatile f32 grCustomEditUISnapX;
extern volatile f32 grCustomEditUISnapY;
extern volatile f32 grCustomEditUISnapAngle;
extern volatile u32 grCustomEditUIActiveBaseId;
extern volatile u8 grCustomEditUIHoldKind;
extern volatile f32 grCustomEditUIPinX;
extern volatile f32 grCustomEditUIPinY;
extern volatile f32 grCustomEditUIBlastLeft;
extern volatile f32 grCustomEditUIBlastRight;
extern volatile f32 grCustomEditUIBlastTop;
extern volatile f32 grCustomEditUIBlastBottom;
extern volatile u16 grCustomEditUICatalogIndex;
extern volatile u16 grCustomEditUICatalogCount;
extern volatile u16 grCustomEditUICatalogCategory;
extern volatile u16 grCustomEditUICatalogAll;
extern volatile u16 grCustomEditUICatalogVisibleCount;
extern volatile u16 grCustomEditUIFavoriteCount;
extern volatile u32 grCustomEditUIDraftPrototypeHash;
extern volatile u8 grCustomEditUIDraftVisualLive;

void grCustomEditUIRequestFromStageSelect(s8 sss_slot, u16 stage_index,
                                          s8 controller_port);
void grCustomEditUIArmStageFreeze(void);
/* Final scene render pass, after cameras and before the display copy. */
void grCustomEditUIDrawInitialLoad(void);
bool grCustomEditUIHasPendingRequest(void);
bool grCustomEditUIBeginIfRequested(void);
bool grCustomEditUIBeginNormalLaunch(void);
void grCustomEditUITick(void);
bool grCustomEditUIWantsGameplayMatchExit(s8 controller_port);
void grCustomEditUIShowPauseHint(bool visible);
bool grCustomEditUICanEnterFromPause(void);
bool grCustomEditUITryGameplayReentry(s8 controller_port, s32 stock_pause_flag);
void grCustomEditUIObserveStartBeforeStockPause(void);
void grCustomEditUIMatchLeaveCleanup(void);
void grCustomEditUIReset(void);
bool grCustomEditUIIsEditing(void);
bool grCustomEditUIBlocksGameplay(void);
#if defined(TARGET_PC)
bool grCustomEditUIWantsLockstep(void);
u32 grCustomEditUIStateHash(void);
#endif

#endif

#endif
