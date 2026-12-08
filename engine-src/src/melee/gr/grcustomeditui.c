#include <melee/gr/grcustomeditui.h>

#if MELEE_STAGE_BUILDER_MOD

#include <melee/gr/grcustomeditcard.h>
#include <melee/gr/grcustomeditformat.h>
#include <melee/gr/grcustomeditmodel.h>
#include <melee/gr/grcustomshaperender.h>
#include <melee/gr/grcustomshapecollision.h>
#include <melee/gr/grcustomeditdraw.h>
#include <melee/gr/grcustommenudraw.h>
#include <melee/gr/grcustommeta.h>
#include "grcustomeditlibrary.inc"
#include <melee/gr/grcustomtest.h>
#include <melee/gr/ground.h>

#include <melee/cm/camera.h>
#include <melee/cm/types.h>

#include <math.h>
#include <string.h>
#include <dolphin/gx/GXTransform.h>
#include <dolphin/os.h>
#include <dolphin/os/OSAlloc.h>
#include <sysdolphin/baselib/controller.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/initialize.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/rumble.h>
#include <sysdolphin/baselib/sislib.h>
#include <melee/gm/gmscene.h>
#include <melee/gm/gmpause.h>
#include <melee/gm/gmvs.h>
#include <melee/if/ifall.h>
#include <melee/if/ifstatus.h>
#include <melee/if/if_2F6E.h>
#include <melee/if/types.h>
#include <melee/lb/lbaudio_ax.h>
#include <melee/lb/lbvector.h>
#include <melee/mn/mnstagesel.h>
#include <sysdolphin/baselib/cobj.h>
#include <sysdolphin/baselib/debug.h>
#include <sysdolphin/baselib/video.h>

#define GR_CUSTOM_EDIT_UI_MAX_ITEMS                                      \
    (GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS + GR_CUSTOM_META_MAX_RUNTIME_CLONES)
#define GR_CUSTOM_EDIT_UI_MAX_PALETTE_ITEMS GRCEM_MAX_CATALOG
#define GR_CUSTOM_EDIT_UI_PAUSE_BIT 1
#define GR_CUSTOM_EDIT_UI_CARD_CHANNEL 0
#define GR_CUSTOM_EDIT_UI_STICK_DEADZONE 0.18F
#define GR_CUSTOM_EDIT_UI_CSTICK_DEADZONE 0.22F
#define GR_CUSTOM_EDIT_UI_MOVE_SPEED 0.45F
#define GR_CUSTOM_EDIT_UI_MOVE_SPEED_FINE 0.12F
#define GR_CUSTOM_EDIT_UI_MOVE_SPEED_FAST 1.20F
#define GR_CUSTOM_EDIT_UI_ROTATE_SPEED 2.0F
#define GR_CUSTOM_EDIT_UI_SCALE_SPEED 0.018F
#define GR_CUSTOM_EDIT_UI_MIN_SCALE 0.20F
#define GR_CUSTOM_EDIT_UI_MAX_SCALE 4.00F
#define GR_CUSTOM_EDIT_UI_CAMERA_PAN_SPEED 1.50F
#define GR_CUSTOM_EDIT_UI_CAMERA_ZOOM_SPEED 6.00F
#define GR_CUSTOM_EDIT_UI_CAMERA_MIN_DISTANCE_SCALE 0.25F
#define GR_CUSTOM_EDIT_UI_CAMERA_MAX_DISTANCE_SCALE 4.00F
#define GR_CUSTOM_EDIT_UI_CAMERA_MIN_DISTANCE 40.0F
#define GR_CUSTOM_EDIT_UI_CAMERA_MAX_DISTANCE 2400.0F
#define GR_CUSTOM_EDIT_UI_CAMERA_CHORD (HSD_PAD_L | HSD_PAD_R)
#define GR_CUSTOM_EDIT_UI_CAMERA_TRIGGER_THRESHOLD 0.25F
#define GR_CUSTOM_EDIT_UI_ENTRY_READY_RETRY_LIMIT 120U
#define GR_CUSTOM_EDIT_UI_PAUSE_ENTRY_CHORD (HSD_PAD_Y | HSD_PAD_B)
#define GR_CUSTOM_EDIT_UI_LEAVE_MATCH_START_COMBO                             \
    (HSD_PAD_L | HSD_PAD_R | HSD_PAD_A)
#define GR_CUSTOM_EDIT_UI_EDITED_PROPERTIES                              \
    (GR_CUSTOM_EDIT_PROPERTY_POSITION | GR_CUSTOM_EDIT_PROPERTY_ROTATION | \
     GR_CUSTOM_EDIT_PROPERTY_SCALE | GR_CUSTOM_EDIT_PROPERTY_HIDDEN |      \
     GR_CUSTOM_EDIT_PROPERTY_DELETED)
#define GR_CUSTOM_EDIT_UI_SURFACE_PROPERTIES                              \
    (GR_CUSTOM_EDIT_PROPERTY_DROP_THROUGH |                                \
     GR_CUSTOM_EDIT_PROPERTY_LEFT_LEDGE |                                  \
     GR_CUSTOM_EDIT_PROPERTY_RIGHT_LEDGE |                                 \
     GR_CUSTOM_EDIT_PROPERTY_TECHABLE | GR_CUSTOM_EDIT_PROPERTY_MATERIAL | \
     GR_CUSTOM_EDIT_PROPERTY_TRACTION)

/* Shape and collision data live in the current item and load/save buffers.
 * Retain only value-owned scalar/motion metadata needed when rewriting a save;
 * no references into scratch buffers or format-layout-dependent prefix copies. */
typedef struct GrCustomEditUIRecordBaseline {
    u32 stage_id_hash;
    u32 component_id_hash;
    u32 prototype_stage_id_hash;
    u32 prototype_component_id_hash;
    u32 property_mask;
    u32 property_values;
    f32 x;
    f32 y;
    f32 rotation;
    f32 scale_x;
    f32 scale_y;
    u16 material;
    u16 traction_code;
    s16 layer;
    u16 duplicate_ordinal;
    /* OWNER gates this word; zero explicitly clears ownership. */
    u32 owner_component_id_hash;
    u16 base_package_version;
    u16 base_identity_version;
    u8 base_package_sha1[GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE];
    /* Stored in the v10 sparse motion table, not the 80-byte base record. */
    GrCustomEditMotion motion;
} GrCustomEditUIRecordBaseline;

static void grCustomEditUICaptureRecordBaseline(
    GrCustomEditUIRecordBaseline* out, const GrCustomEditOverride* record)
{
    out->stage_id_hash = record->stage_id_hash;
    out->component_id_hash = record->component_id_hash;
    out->prototype_stage_id_hash = record->prototype_stage_id_hash;
    out->prototype_component_id_hash = record->prototype_component_id_hash;
    out->property_mask = record->property_mask;
    out->property_values = record->property_values;
    out->x = record->x;
    out->y = record->y;
    out->rotation = record->rotation;
    out->scale_x = record->scale_x;
    out->scale_y = record->scale_y;
    out->material = record->material;
    out->traction_code = record->traction_code;
    out->layer = record->layer;
    out->duplicate_ordinal = record->duplicate_ordinal;
    out->owner_component_id_hash = record->owner_component_id_hash;
    out->base_package_version = record->base_package_version;
    out->base_identity_version = record->base_identity_version;
    out->motion = record->motion;
    memcpy(out->base_package_sha1, record->base_package_sha1,
           sizeof(out->base_package_sha1));
}

static void grCustomEditUIRestoreRecordBaseline(
    GrCustomEditOverride* out, const GrCustomEditUIRecordBaseline* record)
{
    memset(out, 0, sizeof(*out));
    out->stage_id_hash = record->stage_id_hash;
    out->component_id_hash = record->component_id_hash;
    out->prototype_stage_id_hash = record->prototype_stage_id_hash;
    out->prototype_component_id_hash = record->prototype_component_id_hash;
    out->property_mask = record->property_mask;
    out->property_values = record->property_values;
    out->x = record->x;
    out->y = record->y;
    out->rotation = record->rotation;
    out->scale_x = record->scale_x;
    out->scale_y = record->scale_y;
    out->material = record->material;
    out->traction_code = record->traction_code;
    out->layer = record->layer;
    out->duplicate_ordinal = record->duplicate_ordinal;
    out->owner_component_id_hash = record->owner_component_id_hash;
    out->base_package_version = record->base_package_version;
    out->base_identity_version = record->base_identity_version;
    out->motion = record->motion;
    memcpy(out->base_package_sha1, record->base_package_sha1,
           sizeof(out->base_package_sha1));
}

typedef struct GrCustomEditUIItem {
    u8 present;
    u8 is_clone;
    u8 hidden;
    u8 deleted;
    u8 dirty;
    u8 has_record;
    u8 saved_present;
    u8 saved_hidden;
    u8 saved_deleted;
    u8 clone_wrapper_owned;
    u8 is_base;
    u8 motion_editable;
    u16 component_index;
    u16 clone_slot;
    u16 duplicate_ordinal;
    u16 surface_overrides;
    u32 component_id_hash;
    u32 prototype_stage_id_hash;
    u32 prototype_component_id_hash;
    f32 base_x;
    f32 base_y;
    f32 base_rotation;
    f32 base_scale_x;
    f32 base_scale_y;
    f32 x;
    f32 y;
    f32 rotation;
    f32 scale_x;
    f32 scale_y;
    f32 saved_x;
    f32 saved_y;
    f32 saved_rotation;
    f32 saved_scale_x;
    f32 saved_scale_y;
    GrCustomMetaSurfaceState base_surface;
    GrCustomMetaSurfaceState surface;
    GrCustomMetaSurfaceState saved_surface;
    GrCustomEditMotion motion;
    GrCustomEditShape shape;
    GrCustomEditCollisionKinds collision_kinds;
    HSD_JObj* clone_wrapper;
    GrCustomEditUIRecordBaseline record;
    s32 model_id;
    u32 owner_base_hash;
} GrCustomEditUIItem;

/* One normalized insertion query; screen projection remains live. */
typedef struct GrCustomEditUIInsertionPreview {
    int valid, has_shape, mirrored, source_index;
    f32 x, y, metric_x, metric_y;
    GrCustomEditOutline outline;
    GrCustomEditShape shape;
    GrCustomEditModelShapeHandle point, mirror;
    GrCustomEditModelError result;
} GrCustomEditUIInsertionPreview;

/* One read-only future rest field. Outline arrays are immutable until
 * RefreshOutline explicitly invalidates this descriptor before replacement. */
typedef struct GrCustomEditUIShapeWarmPreview {
    int valid, prepared, has_shape, item_id, source_index, point, mirror, stretch;
    f32 transform[9];
    GrCustomEditOutline outline;
    GrCustomEditShape source, shape;
} GrCustomEditUIShapeWarmPreview;

typedef struct GrCustomEditUIWorkspace {
    GrCustomEditUIItem items[GR_CUSTOM_EDIT_UI_MAX_ITEMS];
    GrCustomEditOverride
        load_records[GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE];
    GrCustomEditModel model;
    /* A model step releases its transaction before a card operation starts.
     * Saving copies these records into the card store synchronously; neither
     * payload needs to survive while the other is in use. Keep the immutable
     * loaded baseline separate so failed saves can still discard changes. */
    union {
        GrCustomEditModelTransaction checkpoint;
        GrCustomEditOverride
            save_records[GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE];
    } scratch;
    GrCustomEditModelItem model_items[GRCEM_MAX_ITEMS];
    GrCustomEditModelCatalogEntry catalog[GRCEM_MAX_CATALOG];
    GrCustomEditDrawView view;
    GrCustomEditDrawObject draw_objects[GRCEM_MAX_ITEMS];
    GrCustomEditDrawLine draw_lines[GR_CUSTOM_EDIT_DRAW_MAX_LINES];
    GrCustomEditOutline outline;
    GrCustomEditModelError outline_error;
    GrCustomEditUIInsertionPreview insertion_preview;
    GrCustomEditUIShapeWarmPreview shape_warm_preview;
    GrCustomEditOutlinePoint outline_points[512];
    GrCustomEditOutlineSegment outline_segments[256];
    GrCustomEditDrawOutlineLine draw_outline[GR_CUSTOM_EDIT_DRAW_MAX_LINES];
    GrCustomEditDrawCatalogEntry draw_catalog[GR_CUSTOM_EDIT_DRAW_CATALOG_SIZE];
    GrCustomEditDrawLine catalog_lines[GR_CUSTOM_EDIT_DRAW_MAX_LINES];
    int catalog_indices[GRCEM_MAX_CATALOG];
    char gesture_readout[64];
    u8 model_ready;
    u8 bounds_dirty;
    u8 favorites_loaded;
    u8 favorites_dirty;
    u16 favorite_count;
    u32 favorite_keys[GR_CUSTOM_EDIT_MAX_FAVORITES];
    u16 favorite_baseline_count;
    u32 favorite_baseline_keys[GR_CUSTOM_EDIT_MAX_FAVORITES];
} GrCustomEditUIWorkspace;

enum {
    GR_CUSTOM_EDIT_UI_TEXT_SELECTION_TOP,
    GR_CUSTOM_EDIT_UI_TEXT_SELECTION_BOTTOM,
    GR_CUSTOM_EDIT_UI_TEXT_SELECTION_LEFT,
    GR_CUSTOM_EDIT_UI_TEXT_SELECTION_RIGHT,
    GR_CUSTOM_EDIT_UI_TEXT_PANEL,
    GR_CUSTOM_EDIT_UI_TEXT_TITLE,
    GR_CUSTOM_EDIT_UI_TEXT_COMPONENT,
    GR_CUSTOM_EDIT_UI_TEXT_TRANSFORM,
    GR_CUSTOM_EDIT_UI_TEXT_SURFACE,
    GR_CUSTOM_EDIT_UI_TEXT_STATUS,
    GR_CUSTOM_EDIT_UI_TEXT_HELP_PANEL,
    GR_CUSTOM_EDIT_UI_TEXT_HELP_PRIMARY,
    GR_CUSTOM_EDIT_UI_TEXT_HELP_SECONDARY,
    GR_CUSTOM_EDIT_UI_TEXT_HELP_TERTIARY,
    GR_CUSTOM_EDIT_UI_TEXT_COUNT,
};

volatile u8 grCustomEditUIState = GR_CUSTOM_EDIT_UI_IDLE;
volatile u8 grCustomEditUIMode = GR_CUSTOM_EDIT_UI_MODE_TRANSFORM;
volatile u8 grCustomEditUISurfaceProperty =
    GR_CUSTOM_EDIT_UI_SURFACE_DROP_THROUGH;
volatile s8 grCustomEditUIControllerPort = 0;
volatile s8 grCustomEditUIRequestedSssSlot = -1;
volatile u16 grCustomEditUIRequestedStageIndex =
    GR_CUSTOM_META_NO_INDEX;
volatile u16 grCustomEditUISelectedItem = GR_CUSTOM_EDIT_UI_NO_SELECTION;
volatile u16 grCustomEditUIItemCount = 0;
volatile u32 grCustomEditUIActiveStageIdHash = 0;
static u32 grCustomEditUIPackageStageIdHash = 0;
volatile u32 grCustomEditUISelectedComponentIdHash = 0;
volatile u8 grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_NONE;
volatile s32 grCustomEditUILastCardResult = GR_CUSTOM_EDIT_CARD_OK;
volatile u8 grCustomEditUIEntryFailure = GR_CUSTOM_EDIT_UI_ENTRY_OK;
volatile u8 grCustomEditUINormalOverridesApplied = 0;
volatile u8 grCustomEditUIInitialLoadConcealed = 0;
volatile u32 grCustomEditUIInitialLoadCoverFrames = 0;
static bool grCustomEditUIInitialLoadSettled = false;
volatile u16 grCustomEditUILoadedRecordCount = 0;
volatile f32 grCustomEditUISelectedX = 0.0F;
volatile f32 grCustomEditUISelectedY = 0.0F;
volatile f32 grCustomEditUISelectedRotation = 0.0F;
volatile f32 grCustomEditUISelectedScaleX = 0.0F;
volatile f32 grCustomEditUISelectedScaleY = 0.0F;
volatile u16 grCustomEditUISelectedMaterial = 0;
volatile u16 grCustomEditUISelectedTractionCode = 0;
volatile u8 grCustomEditUISelectedDropThrough = 0;
volatile u8 grCustomEditUISelectedLeftLedge = 0;
volatile u8 grCustomEditUISelectedRightLedge = 0;
volatile u8 grCustomEditUISelectedTechable = 0;
volatile u8 grCustomEditUISelectedHidden = 0;
volatile u8 grCustomEditUISelectedDeleted = 0;
volatile u8 grCustomEditUISelectedIsClone = 0;
volatile u8 grCustomEditUIWorkspaceActive = 0;
volatile u8 grCustomEditUIHudLive = 0;
volatile u32 grCustomEditUIOverlayCreateCount = 0;
volatile u16 grCustomEditUIEntryDwellTicks = 0;
volatile u8 grCustomEditUIEntrySource =
    GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NONE;
volatile u8 grCustomEditUIPauseOwned = 0;
volatile u8 grCustomEditUIMusicPauseOwned = 0;
volatile u8 grCustomEditUICameraOwned = 0;
volatile u8 grCustomEditUICameraControlActive = 0;
volatile f32 grCustomEditUICameraPanX = 0.0F;
volatile f32 grCustomEditUICameraPanY = 0.0F;
volatile f32 grCustomEditUICameraDistance = 0.0F;
volatile u32 grCustomEditUICameraResetCount = 0;
volatile u8 grCustomEditUISessionRetained = 0;
volatile u8 grCustomEditUIBaseCompatibility =
    GR_CUSTOM_EDIT_UI_BASE_UNCHECKED;
volatile u16 grCustomEditUIActivePackageVersion = 0;
volatile u8 grCustomEditUIActivePackageSha1[20] = { 0 };
volatile u16 grCustomEditUIFrozenMotionFrame = 0;
volatile u32 grCustomEditUIFreezeAcquireCount = 0;
volatile u32 grCustomEditUIResumeCount = 0;
volatile u32 grCustomEditUIReentryCount = 0;
volatile u32 grCustomEditUIRuntimeFingerprint = 0;
volatile u32 grCustomEditUIReentryExpectedFingerprint = 0;
volatile u8 grCustomEditUIReentryPreserved =
    GR_CUSTOM_EDIT_UI_REENTRY_UNCHECKED;
volatile u32 grCustomEditUICloneWrapperCreateCount = 0;
volatile u32 grCustomEditUICloneWrapperDestroyCount = 0;
volatile u32 grCustomEditUICloneSlotReleaseCount = 0;
volatile u16 grCustomEditUICloneWrapperLiveCount = 0;
volatile u16 grCustomEditUIResetReleasedCloneCount = 0;
volatile u8 grCustomEditUICloneTeardownBalanced = 1;
volatile u8 grCustomEditUIStartInterceptedThisFrame = 0;
volatile u32 grCustomEditUIStartInterceptCount = 0;
volatile u32 grCustomEditUIStockStartPassThroughCount = 0;
volatile u32 grCustomEditUILastStartTriggerBeforeConsume = 0;
volatile u32 grCustomEditUILastStartTriggerAfterConsume = 0;
volatile u8 grCustomEditUIBaseReplaceConfirmPending = 0;
volatile u32 grCustomEditUIBaseReplacementCount = 0;
volatile u8 grCustomEditUIResetConfirmPending = 0;
volatile u32 grCustomEditUIStageResetCount = 0;
volatile u8 grCustomEditUIPickerIndex = 0;
volatile u8 grCustomEditUIPickerCount = 0;
volatile u32 grCustomEditUIPickerComponentIdHash = 0;
volatile u8 grCustomEditUISelectionHighlightLive = 0;
volatile f32 grCustomEditUISelectionHighlightLeft = 0.0F;
volatile f32 grCustomEditUISelectionHighlightRight = 0.0F;
volatile f32 grCustomEditUISelectionHighlightTop = 0.0F;
volatile f32 grCustomEditUISelectionHighlightBottom = 0.0F;
volatile f32 grCustomEditUICursorX = 0.0F;
volatile f32 grCustomEditUICursorY = 0.0F;
volatile u16 grCustomEditUISelectionCount = 0;
volatile u8 grCustomEditUIPrototypeMode = 0;
volatile u8 grCustomEditUISpawnKind = 0;
volatile u8 grCustomEditUISpawnIndex = 0;
volatile u8 grCustomEditUISpawnCount = 0;
volatile f32 grCustomEditUISpawnX = 0.0F;
volatile f32 grCustomEditUISpawnY = 0.0F;
static bool grCustomEditUICameraFitPending = false;
volatile u8 grCustomEditUIHelpOpen = 0;
volatile u16 grCustomEditUIHistoryCount = 0;
volatile u16 grCustomEditUIHistoryPosition = 0;
volatile u32 grCustomEditUIModelRevision = 0;
volatile u16 grCustomEditUIModelError = 0;
/* Inclusive update phases, in cumulative wrapping OS timer ticks. */
volatile u32 grCustomEditUIShapeTransactionTicks = 0;
volatile u32 grCustomEditUIShapeTransactionCalls = 0;
volatile u32 grCustomEditUIShapeModelTicks = 0;
volatile u32 grCustomEditUIShapeModelCalls = 0;
volatile u32 grCustomEditUIShapeApplyTicks = 0;
volatile u32 grCustomEditUIShapeApplyCalls = 0;
/* View time includes its telemetry refresh; telemetry also runs after input.
 * Keep both counters so attribution can subtract that nested refresh. */
volatile u32 grCustomEditUIShapeViewTicks = 0;
volatile u32 grCustomEditUIShapeViewCalls = 0;
volatile u32 grCustomEditUIShapeTelemetryTicks = 0;
volatile u32 grCustomEditUIShapeTelemetryCalls = 0;
volatile u16 grCustomEditUIShapePointCount = 0;
volatile u16 grCustomEditUIShapeTriangleCount = 0;
volatile u16 grCustomEditUIShapeSelectedPoint = GR_CUSTOM_META_NO_INDEX;
volatile u16 grCustomEditUIShapeMirrorPoint = GR_CUSTOM_META_NO_INDEX;
volatile u16 grCustomEditUIOutlinePointCount = 0;
volatile u8 grCustomEditUISnapEnabled = 1;
volatile u8 grCustomEditUISnapFlags = 0;
volatile u8 grCustomEditUISnapLabel = 0;
volatile f32 grCustomEditUISnapX = 0;
volatile f32 grCustomEditUISnapY = 0;
volatile f32 grCustomEditUISnapAngle = 0;
volatile u16 grCustomEditUISourceLine = GR_CUSTOM_META_NO_INDEX;
volatile u8 grCustomEditUICollisionKind = 0;
volatile u8 grCustomEditUICollisionEffectiveKind = 0;
volatile u32 grCustomEditUIShapeHash = 0;
volatile u32 grCustomEditUIActiveBaseId = 0;
volatile u8 grCustomEditUIHoldKind = 0;
volatile f32 grCustomEditUIPinX = 0.0F;
volatile f32 grCustomEditUIPinY = 0.0F;
volatile f32 grCustomEditUIBlastLeft = 0.0F;
volatile f32 grCustomEditUIBlastRight = 0.0F;
volatile f32 grCustomEditUIBlastTop = 0.0F;
volatile f32 grCustomEditUIBlastBottom = 0.0F;
volatile u16 grCustomEditUICatalogIndex = 0;
volatile u16 grCustomEditUICatalogCount = 0;
volatile u16 grCustomEditUICatalogCategory = 0;
volatile u16 grCustomEditUICatalogAll = 0;
volatile u16 grCustomEditUICatalogVisibleCount = 0;
volatile u16 grCustomEditUIFavoriteCount = 0;
volatile u32 grCustomEditUIDraftPrototypeHash = 0;
volatile u8 grCustomEditUIDraftVisualLive = 0;

static GrCustomEditUIWorkspace* grCustomEditUIWorkspace;
static OSHeapHandle grCustomEditUIWorkspaceHeap = -1;
#define grCustomEditUIItems (grCustomEditUIWorkspace->items)
#define grCustomEditUILoadRecords (grCustomEditUIWorkspace->load_records)
#define grCustomEditUISaveRecords (grCustomEditUIWorkspace->scratch.save_records)
static HSD_Text* grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_COUNT] = {
    NULL
};
static s32 grCustomEditUITextContext = -1;
static s32 grCustomEditUIComponentEntry = -1;
static s32 grCustomEditUITransformEntry = -1;
static s32 grCustomEditUISurfaceEntry = -1;
static s32 grCustomEditUIStatusEntry = -1;
static s32 grCustomEditUIHelpPrimaryEntry = -1;
static s32 grCustomEditUIHelpSecondaryEntry = -1;
static s32 grCustomEditUIHelpTertiaryEntry = -1;
static const char* grCustomEditUIStatus = "";
static bool grCustomEditUICardLoaded = false;
static bool grCustomEditUIDiscardPending = false;
static bool grCustomEditUIEraseConfirmPending = false;
static bool grCustomEditUIRetryPreservesEdits = false;
static bool grCustomEditUIStockInterfaceSuppressed = false;
static bool grCustomEditUIPauseHintVisible = false;
static GrCustomEditDrawView grCustomEditUIPauseHintView;
static GrCustomHelpState grCustomEditUIFallbackHelp;
static bool grCustomEditUIAuthoredPosePending = false;

static HSD_GObj* grCustomEditUISuppressedMessages[8] = { NULL };
static u8 grCustomEditUIPreviouslyVisibleMessageMask = 0;
static Vec3 grCustomEditUICameraResetInterest = { 0.0F, 0.0F, 0.0F };
static Vec3 grCustomEditUICameraResetEye = { 0.0F, 0.0F, 0.0F };
static f32 grCustomEditUICameraResetFov = 0.0F;
static f32 grCustomEditUICameraMinDistance = 0.0F;
static f32 grCustomEditUICameraMaxDistance = 0.0F;
static u8 grCustomEditUIBoundsCameraActive = 0;
static Vec3 grCustomEditUIBoundsReturnInterest;
static Vec3 grCustomEditUIBoundsReturnEye;
static f32 grCustomEditUIBoundsReturnFov;
static u16 grCustomEditUIPaletteComponents[
    GR_CUSTOM_EDIT_UI_MAX_PALETTE_ITEMS] = { 0 };
static HSD_JObj* grCustomEditUIPickerPreviewWrapper = NULL;
static f32 grCustomEditUIPickerPreviewBaseX = 0.0F;
static f32 grCustomEditUIPickerPreviewBaseY = 0.0F;

static void grCustomEditUIConsumeGameplayInput(s8 port);
static void grCustomEditUIConsumeAllGameplayInput(void);
static bool grCustomEditUIApplyItem(GrCustomEditUIItem* item);
static bool grCustomEditUIPrepareAuthoredPose(void);
static void grCustomEditUIHidePickerPreview(void);
static bool grCustomEditUIUpdatePickerPreviewPosition(void);
static f32 grCustomEditUIAbs(f32 value);
static f32 grCustomEditUIClamp(f32 value, f32 minimum,
                               f32 maximum);
static bool grCustomEditUIPrototypeInit(void);
static void grCustomEditUIEnsureRoutePointsVisible(const GrCustomEditModel* model);
static void grCustomEditUIPrototypeInput(HSD_PadStatus* pad);
static void grCustomEditUIPrototypeOverlay(void);
static void grCustomEditUILoadFavorites(void);
static bool grCustomEditUIRefreshFavorites(void);
static void grCustomEditUIFavoritesSaved(void);
static void grCustomEditUIBeginSaveFavorites(void);

static f32 grCustomEditUIStageScale(void)
{
    f32 scale = Ground_801C0498();
    return scale > 0.01F && scale < 100.0F ? scale : 1.0F;
}

/* Borrowed only while one synchronous overlay is assembled, after all camera
 * changes. Input and other callers still use lbVector directly. */
typedef struct GrCustomEditUIProjection {
    Mtx view;
    f32 projection[7];
    f32 viewport[6];
    f32 scale_x, scale_y;
    bool camera_valid, ready;
} GrCustomEditUIProjection;
static GrCustomEditUIProjection* grCustomEditUIProjectionCurrent = NULL;

static void grCustomEditUIPrepareProjection(GrCustomEditUIProjection* context)
{
    HSD_GObj* camera_gobj = Camera_80030A50();
    GXRenderModeObj* mode = HSD_VIGetRenderMode();
    HSD_CObj* camera;
    Mtx44 matrix;
    context->camera_valid = context->ready = false;
    if (camera_gobj == NULL || mode == NULL || mode->viWidth == 0 ||
        mode->viHeight == 0) return;
    camera = GET_COBJ(camera_gobj);
    if (camera == NULL) return;
    context->camera_valid = true;
    /* Keep lbVector_WorldToScreen's projection and operation order. Only
     * camera-invariant setup is shared; every point still uses GXProject. */
    switch (HSD_CObjGetProjectionType(camera)) {
    case PROJ_PERSPECTIVE:
        MTXPerspective(matrix, camera->projection_param.perspective.fov,
            camera->projection_param.perspective.aspect, camera->near, camera->far);
        context->projection[0] = 0.0F;
        context->projection[1] = matrix[0][0];
        context->projection[2] = matrix[0][2];
        context->projection[3] = matrix[1][1];
        context->projection[4] = matrix[1][2];
        context->projection[5] = matrix[2][2];
        context->projection[6] = matrix[2][3];
        break;
    case PROJ_ORTHO:
        MTXOrtho(matrix, camera->projection_param.ortho.top,
            camera->projection_param.ortho.bottom, camera->projection_param.ortho.left,
            camera->projection_param.ortho.right, camera->near, camera->far);
        context->projection[0] = 1.0F;
        context->projection[1] = matrix[0][0];
        context->projection[2] = matrix[0][3];
        context->projection[3] = matrix[1][1];
        context->projection[4] = matrix[1][3];
        context->projection[5] = matrix[2][2];
        context->projection[6] = matrix[2][3];
        break;
    default:
        return;
    }
    context->viewport[0] = camera->viewport.xmin;
    context->viewport[1] = camera->viewport.ymin;
    context->viewport[2] = camera->viewport.xmax - camera->viewport.xmin;
    context->viewport[3] = camera->viewport.ymax - camera->viewport.ymin;
    context->viewport[4] = 0.0F;
    context->viewport[5] = 1.0F;
    memcpy(context->view, HSD_CObjGetViewingMtxPtr(camera), sizeof(context->view));
    context->scale_x = 640.0F / mode->viWidth;
    context->scale_y = 480.0F / mode->viHeight;
    context->ready = true;
}

static bool grCustomEditUIProjectPrepared(GrCustomEditUIProjection* context,
    f32 x, f32 y, f32* screen_x, f32* screen_y)
{
    Vec3 point = { 0.0F, 0.0F, 0.0F };
    Vec3 screen;
    MtxPtr view = context->view;
    f32 depth;
    if (!context->camera_valid) return false;
    HSD_ASSERT(677, x > -50000.0F && x < 50000.0F);
    HSD_ASSERT(678, y > -50000.0F && y < 50000.0F);
    if (!context->ready) return false;
    point.x = x;
    point.y = y;
    depth = view[2][0] * x + view[2][1] * y +
        view[2][2] * point.z + view[2][3];
    if (depth > -0.01F) {
        depth = -depth - 0.01F;
        point.x += view[2][0] * depth;
        point.y += view[2][1] * depth;
        point.z += view[2][2] * depth;
    }
    GXProject(point.x, point.y, point.z, view, context->projection,
        context->viewport, &screen.x, &screen.y, &screen.z);
    *screen_x = screen.x * context->scale_x;
    *screen_y = screen.y * context->scale_y;
    return true;
}

/* A view owns this immutable prepared camera until submission. Only a fully
 * prepared projection guarantees both output coordinates were written. */
static bool grCustomEditUIProjectionReusable(void)
{
    return grCustomEditUIProjectionCurrent != NULL &&
        grCustomEditUIProjectionCurrent->camera_valid &&
        grCustomEditUIProjectionCurrent->ready;
}

static bool grCustomEditUIProjectWorld(f32 x, f32 y, f32* screen_x,
                                         f32* screen_y)
{
    HSD_GObj* camera_gobj;
    HSD_CObj* camera;
    GXRenderModeObj* mode;
    Vec3 world = { 0.0F, 0.0F, 0.0F };
    Vec3 screen = { 0.0F, 0.0F, 0.0F };
    if (grCustomEditUIProjectionCurrent != NULL)
        return grCustomEditUIProjectPrepared(grCustomEditUIProjectionCurrent,
            x, y, screen_x, screen_y);
    camera_gobj = Camera_80030A50();
    mode = HSD_VIGetRenderMode();
    if (camera_gobj == NULL || mode == NULL || mode->viWidth == 0 ||
        mode->viHeight == 0) return false;
    camera = GET_COBJ(camera_gobj);
    if (camera == NULL) return false;
    world.x = x;
    world.y = y;
    /* Use HSD's actual camera matrix. Camera_80030BBC reconstructs a fresh
     * look-at matrix and returns VI pixels; neither is the renderer contract.
     * The overlay is always authored in its own 640x480 logical canvas. */
    if (lbVector_WorldToScreen(camera, &world, &screen, 0) == NULL) return false;
    *screen_x = screen.x * (640.0F / mode->viWidth);
    *screen_y = screen.y * (480.0F / mode->viHeight);
    return true;
}

static bool grCustomEditUICameraFinite(f32 value)
{
    return value >= -1.0e20F && value <= 1.0e20F;
}

static bool grCustomEditUICameraBoundsValid(const GrCustomMetaBounds* bounds)
{
    return bounds != NULL &&
        grCustomEditUICameraFinite(bounds->left) &&
        grCustomEditUICameraFinite(bounds->right) &&
        grCustomEditUICameraFinite(bounds->top) &&
        grCustomEditUICameraFinite(bounds->bottom) &&
        bounds->left <= bounds->right && bounds->bottom <= bounds->top;
}

static void grCustomEditUICameraIncludeBounds(GrCustomMetaBounds* total,
    const GrCustomMetaBounds* bounds, bool* found)
{
    if (!grCustomEditUICameraBoundsValid(bounds)) return;
    if (!*found) {
        *total = *bounds;
        *found = true;
        return;
    }
    if (bounds->left < total->left) total->left = bounds->left;
    if (bounds->right > total->right) total->right = bounds->right;
    if (bounds->bottom < total->bottom) total->bottom = bounds->bottom;
    if (bounds->top > total->top) total->top = bounds->top;
}

static void grCustomEditUICameraPadStageBounds(GrCustomMetaBounds* bounds,
    const GrCustomMetaBounds* blast)
{
    f32 span, height, limit;
    if (!grCustomEditUICameraBoundsValid(bounds) ||
        !grCustomEditUICameraBoundsValid(blast)) return;
    span = bounds->right - bounds->left;
    height = bounds->top - bounds->bottom;
    if (height > span) span = height;
    if (span < 80.0F) span = 80.0F;
    limit = span * 2.0F;
    /* Fit between the component and blast envelopes, leaving more editing
     * room above the stage. Otherwise below-ground art centers a flat floor
     * near the top of the screen. Only expand, so remote pieces stay visible;
     * cap each gap so unusually large blast zones do not dwarf the stage. */
    bounds->left -= grCustomEditUIClamp(bounds->left - blast->left,
        0.0F, limit) * 0.20F;
    bounds->right += grCustomEditUIClamp(blast->right - bounds->right,
        0.0F, limit) * 0.20F;
    bounds->top += grCustomEditUIClamp(blast->top - bounds->top,
        0.0F, limit) * 0.50F;
    bounds->bottom -= grCustomEditUIClamp(bounds->bottom - blast->bottom,
        0.0F, limit) * 0.10F;
}

static void grCustomEditUICameraIncludeVisualBounds(
    const GrCustomEditUIItem* item, GrCustomMetaBounds* total, bool* found)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component;
    const GrCustomMetaVisual* visual;
    GrCustomMetaBounds bounds;
    f32 half_width, half_height, c, s, x, y, extent_x, extent_y;
    f32 stage_scale = grCustomEditUIStageScale();

    component = grCustomMetaGetComponent(package, item->component_index);
    if (component == NULL) return;
    visual = grCustomMetaGetVisual(package, component->visual_binding_index);
    if (visual == NULL ||
        !grCustomEditUICameraFinite(visual->width) ||
        !grCustomEditUICameraFinite(visual->height) ||
        visual->width < 0.0F || visual->height < 0.0F ||
        !grCustomEditUICameraFinite(component->scale_x) ||
        !grCustomEditUICameraFinite(component->scale_y) ||
        !(component->scale_x > 0.0F) || !(component->scale_y > 0.0F) ||
        !grCustomEditUICameraFinite(item->x) ||
        !grCustomEditUICameraFinite(item->y) ||
        !grCustomEditUICameraFinite(item->rotation) ||
        !grCustomEditUICameraFinite(item->scale_x) ||
        !grCustomEditUICameraFinite(item->scale_y)) return;

    /* Visual dimensions include the authored scale. Apply the current signed
     * scale and rotation to all four corners, including decorative pieces and
     * clones whose art extends beyond their collision lines. */
    half_width = visual->width * 0.5F * item->scale_x / component->scale_x;
    half_height = visual->height * 0.5F * item->scale_y / component->scale_y;
    c = cosf(item->rotation * 0.01745329252F);
    s = sinf(item->rotation * 0.01745329252F);
    extent_x = (grCustomEditUIAbs(half_width * c) +
                grCustomEditUIAbs(half_height * s)) * stage_scale;
    extent_y = (grCustomEditUIAbs(half_width * s) +
                grCustomEditUIAbs(half_height * c)) * stage_scale;
    x = item->x * stage_scale;
    y = item->y * stage_scale;
    bounds.left = x - extent_x;
    bounds.right = x + extent_x;
    bounds.bottom = y - extent_y;
    bounds.top = y + extent_y;
    grCustomEditUICameraIncludeBounds(total, &bounds, found);
}

static f32 grCustomEditUICameraAspect(void)
{
    HSD_GObj* gobj = Camera_80030A50();
    f32 aspect = gobj != NULL ? HSD_CObjGetAspect(GET_COBJ(gobj)) : 0.0F;
    return aspect >= 0.1F && aspect <= 10.0F ? aspect : 640.0F / 480.0F;
}

static f32 grCustomEditUICameraDistanceForBounds(
    const GrCustomMetaBounds* bounds, f32 center_x, f32 center_y,
    f32 fov, f32 aspect)
{
    f32 half_width, half_height, distance, horizontal_distance, tangent;
    if (!grCustomEditUICameraBoundsValid(bounds) ||
        !grCustomEditUICameraFinite(center_x) ||
        !grCustomEditUICameraFinite(center_y)) return 100.0F;
    if (!(fov >= 10.0F && fov <= 100.0F)) fov = 35.0F;
    if (!(aspect >= 0.1F && aspect <= 10.0F)) aspect = 640.0F / 480.0F;
    half_width = grCustomEditUIAbs(bounds->left - center_x);
    if (grCustomEditUIAbs(bounds->right - center_x) > half_width)
        half_width = grCustomEditUIAbs(bounds->right - center_x);
    half_height = grCustomEditUIAbs(bounds->bottom - center_y);
    if (grCustomEditUIAbs(bounds->top - center_y) > half_height)
        half_height = grCustomEditUIAbs(bounds->top - center_y);
    tangent = tanf(fov * 0.00872664626F);
    /* The enclosing rectangle receives ten percent extra space. Perspective
     * aspect ratio decides whether its horizontal or vertical extent limits
     * the fit; the count and density of pieces never affect its center. */
    distance = half_height * 1.10F / tangent;
    horizontal_distance = half_width * 1.10F / (tangent * aspect);
    if (horizontal_distance > distance) distance = horizontal_distance;
    if (!grCustomEditUICameraFinite(distance)) return 100.0F;
    return distance > 1.0F ? distance : 1.0F;
}

static f32 grCustomEditUICameraDistanceForEditorBounds(
    const GrCustomMetaBounds* bounds, f32 center_x, f32 center_y,
    f32 fov, f32 aspect)
{
    GrCustomMetaBounds usable;
    if (!grCustomEditUICameraBoundsValid(bounds)) return 100.0F;
    /* Keep the same rectangle center while leaving the controls strip and
     * side edges clear. Geometry still receives ten percent extra space. */
    usable.left = center_x + (bounds->left - center_x) / 0.90F;
    usable.right = center_x + (bounds->right - center_x) / 0.90F;
    usable.bottom = center_y + (bounds->bottom - center_y) / 0.75F;
    usable.top = center_y + (bounds->top - center_y) / 0.75F;
    return grCustomEditUICameraDistanceForBounds(&usable, center_x, center_y,
        fov, aspect);
}

static f32 grCustomEditUICameraGetDistance(void)
{
    f32 x = cm_80453004.free_eye_pos.x -
            cm_80453004.free_int_pos.x;
    f32 y = cm_80453004.free_eye_pos.y -
            cm_80453004.free_int_pos.y;
    f32 z = cm_80453004.free_eye_pos.z -
            cm_80453004.free_int_pos.z;

    return sqrtf(x * x + y * y + z * z);
}

static void grCustomEditUIUpdateCameraTelemetry(void)
{
    grCustomEditUICameraPanX =
        cm_80453004.free_int_pos.x -
        grCustomEditUICameraResetInterest.x;
    grCustomEditUICameraPanY =
        cm_80453004.free_int_pos.y -
        grCustomEditUICameraResetInterest.y;
    grCustomEditUICameraDistance =
        grCustomEditUICameraGetDistance();
}

static void grCustomEditUICaptureCameraResetView(void)
{
    f32 distance;
    f32 blast_distance;
    GrCustomMetaBounds blast;
    HSD_GObj* camera_gobj;

    grCustomEditUIBoundsCameraActive = 0;
    grCustomEditUICameraResetInterest =
        cm_80453004.free_int_pos;
    grCustomEditUICameraResetEye = cm_80453004.free_eye_pos;
    grCustomEditUICameraResetFov = cm_80453004.free_fov;
    distance = grCustomEditUICameraGetDistance();
    if (!grCustomEditUICameraFinite(distance) || distance < 1.0F) distance = 100.0F;
    grCustomEditUICameraMinDistance =
        distance * GR_CUSTOM_EDIT_UI_CAMERA_MIN_DISTANCE_SCALE;
    if (grCustomEditUICameraMinDistance < 1.0F)
        grCustomEditUICameraMinDistance = 1.0F;
    grCustomEditUICameraMaxDistance =
        distance * GR_CUSTOM_EDIT_UI_CAMERA_MAX_DISTANCE_SCALE;
    if (grCustomMetaGetBlastBounds(&blast) &&
        grCustomEditUICameraBoundsValid(&blast))
    {
        /* Zoom stays centered on the fitted stage. An asymmetric blast rectangle
         * can therefore require more distance than a blast-centered fit.
         * Runtime blast bounds are already in world coordinates. */
        blast_distance = grCustomEditUICameraDistanceForEditorBounds(&blast,
            grCustomEditUICameraResetInterest.x,
            grCustomEditUICameraResetInterest.y,
            grCustomEditUICameraResetFov, grCustomEditUICameraAspect());
        if (blast_distance > grCustomEditUICameraMaxDistance)
            grCustomEditUICameraMaxDistance = blast_distance;
    }
    camera_gobj = Camera_80030A50();
    if (camera_gobj != NULL && GET_COBJ(camera_gobj) != NULL) {
        HSD_CObjSetNear(GET_COBJ(camera_gobj), 0.1F);
        HSD_CObjSetFar(GET_COBJ(camera_gobj),
            grCustomEditUICameraMaxDistance + 4000.0F);
    }
    grCustomEditUIUpdateCameraTelemetry();
}

static bool grCustomEditUIEnsureCamera(u8 entry_source)
{
    if (entry_source == GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NONE ||
        entry_source ==
            GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NORMAL_LAUNCH)
    {
        return false;
    }

    if (Camera_80030178()) {
        if (grCustomEditUICameraOwned == 0) {
            grCustomEditUICameraOwned = 1;
            grCustomEditUICaptureCameraResetView();
        }
        return true;
    }

    // Stage initialization can replace the camera mode after editor entry.
    // Clear stale ownership and reacquire from the current rendered view.
    if (grCustomEditUICameraOwned != 0) {
        grCustomEditUICameraOwned = 0;
        grCustomEditUICameraControlActive = 0;
    }
    if (Camera_80030A50() == NULL) {
        return false;
    }

    Camera_8003006C();
    if (!Camera_80030178()) {
        return false;
    }

    grCustomEditUICameraOwned = 1;
    grCustomEditUICaptureCameraResetView();
    return true;
}

static bool grCustomEditUIFitStageCamera(void)
{
    GrCustomMetaBounds bounds = { -40.0F, 40.0F, 30.0F, -30.0F };
    GrCustomMetaBounds item_bounds;
    GrCustomMetaBounds blast;
    bool found = false;
    f32 distance;
    HSD_GObj* camera_gobj;
    u16 i, clone_slot;
    if (grCustomEditUIWorkspace == NULL ||
        !grCustomEditUIEnsureCamera(grCustomEditUIEntrySource)) return false;
    for (i = 0; i < grCustomEditUIItemCount; i++) {
        const GrCustomEditUIItem* item = &grCustomEditUIItems[i];
        if (!item->present || item->hidden || item->deleted) continue;
        clone_slot = item->is_clone ? item->clone_slot : GR_CUSTOM_META_NO_INDEX;
        if (grCustomMetaGetRuntimeComponentBounds(
                item->component_index, clone_slot, &item_bounds))
            grCustomEditUICameraIncludeBounds(&bounds, &item_bounds, &found);
        grCustomEditUICameraIncludeVisualBounds(item, &bounds, &found);
    }
    /* Runtime collision and blast bounds are both already world-scaled. */
    if (grCustomMetaGetBlastBounds(&blast))
        grCustomEditUICameraPadStageBounds(&bounds, &blast);
    if (!(cm_80453004.free_fov >= 10.0F && cm_80453004.free_fov <= 100.0F))
        cm_80453004.free_fov = 35.0F;
    cm_80453004.free_int_pos.x = bounds.left * 0.5F + bounds.right * 0.5F;
    cm_80453004.free_int_pos.y = bounds.bottom * 0.5F + bounds.top * 0.5F;
    cm_80453004.free_int_pos.z = 0.0F;
    distance = grCustomEditUICameraDistanceForEditorBounds(&bounds,
        cm_80453004.free_int_pos.x, cm_80453004.free_int_pos.y,
        cm_80453004.free_fov, grCustomEditUICameraAspect());
    /* Look straight at the stage plane, independent of the fighter-focused
     * gameplay/pause camera that was active before entering the editor. */
    cm_80453004.free_eye_pos = cm_80453004.free_int_pos;
    cm_80453004.free_eye_pos.z = distance;
    camera_gobj = Camera_80030A50();
    if (camera_gobj != NULL && GET_COBJ(camera_gobj) != NULL) {
        HSD_CObjSetFov(GET_COBJ(camera_gobj), cm_80453004.free_fov);
        HSD_CObjSetInterest(GET_COBJ(camera_gobj), &cm_80453004.free_int_pos);
        HSD_CObjSetEyePosition(GET_COBJ(camera_gobj), &cm_80453004.free_eye_pos);
        HSD_CObjSetRoll(GET_COBJ(camera_gobj), 0.0F);
    }
    grCustomEditUICaptureCameraResetView();
    return true;
}

static void grCustomEditUIEnsureSpawnPointsVisible(
    const GrCustomEditModelPoint* points, int count)
{
    GrCustomMetaBounds bounds, point_bounds;
    bool found = false;
    f32 stage_scale, distance, x, y;
    HSD_GObj* camera_gobj;
    int i;
    if (points == NULL || count <= 0 || count > GRCEM_MAX_PLAYERS ||
        !grCustomEditUIEnsureCamera(grCustomEditUIEntrySource)) return;
    stage_scale = grCustomEditUIStageScale();
    for (i = 0; i < count; i++) {
        x = points[i].x * stage_scale - cm_80453004.free_int_pos.x;
        y = points[i].y * stage_scale - cm_80453004.free_int_pos.y;
        /* Reserve the header/footer and marker labels: the usable center is
         * approximately x40..600, y120..350 in the 640x480 editor overlay. */
        x = cm_80453004.free_int_pos.x + x / 0.875F;
        y = cm_80453004.free_int_pos.y + y / (y >= 0.0F ? 0.50F : 0.45F);
        point_bounds.left = point_bounds.right = x;
        point_bounds.bottom = point_bounds.top = y;
        grCustomEditUICameraIncludeBounds(&bounds, &point_bounds, &found);
    }
    if (!found) return;
    distance = grCustomEditUICameraDistanceForBounds(&bounds,
        cm_80453004.free_int_pos.x, cm_80453004.free_int_pos.y,
        cm_80453004.free_fov, grCustomEditUICameraAspect());
    if (distance <= grCustomEditUICameraGetDistance()) return;
    /* Spawn groups and movement routes may extend beyond the stage art.
     * Call only at mode/committed-edit boundaries, retaining the piece-fit
     * reset view and any manual pan. Never shift the camera during a drag. */
    cm_80453004.free_eye_pos = cm_80453004.free_int_pos;
    cm_80453004.free_eye_pos.z += distance;
    if (distance > grCustomEditUICameraMaxDistance)
        grCustomEditUICameraMaxDistance = distance;
    camera_gobj = Camera_80030A50();
    if (camera_gobj != NULL && GET_COBJ(camera_gobj) != NULL) {
        HSD_CObjSetEyePosition(GET_COBJ(camera_gobj), &cm_80453004.free_eye_pos);
        HSD_CObjSetFar(GET_COBJ(camera_gobj),
            grCustomEditUICameraMaxDistance + 4000.0F);
    }
    grCustomEditUIUpdateCameraTelemetry();
}

static void grCustomEditUIReleaseCamera(void)
{
    if (grCustomEditUICameraOwned != 0 &&
        Camera_80030178())
    {
        Camera_800300F0();
    }
    grCustomEditUICameraOwned = 0;
    grCustomEditUICameraControlActive = 0;
    grCustomEditUIBoundsCameraActive = 0;
}

static void grCustomEditUISetBoundsCamera(
    const GrCustomEditModelBounds* bounds)
{
    f32 stage_scale;
    f32 half_width;
    f32 half_height;
    f32 tangent;
    f32 distance;
    f32 horizontal_distance;
    if (grCustomEditUICameraOwned == 0 || !Camera_80030178()) return;
    if (bounds == NULL) {
        if (!grCustomEditUIBoundsCameraActive) return;
        cm_80453004.free_int_pos = grCustomEditUIBoundsReturnInterest;
        cm_80453004.free_eye_pos = grCustomEditUIBoundsReturnEye;
        cm_80453004.free_fov = grCustomEditUIBoundsReturnFov;
        grCustomEditUIBoundsCameraActive = 0;
        grCustomEditUIUpdateCameraTelemetry();
        return;
    }
    if (!grCustomEditUIBoundsCameraActive) {
        grCustomEditUIBoundsReturnInterest = cm_80453004.free_int_pos;
        grCustomEditUIBoundsReturnEye = cm_80453004.free_eye_pos;
        grCustomEditUIBoundsReturnFov = cm_80453004.free_fov;
        grCustomEditUIBoundsCameraActive = 1;
    }
    /* Bounds controls edit the whole stage rectangle. Fit it into the central
     * canvas with space for the top and bottom strips, then restore the exact
     * user's view when they return to piece editing. */
    stage_scale = grCustomEditUIStageScale();
    half_width = (bounds->right - bounds->left) * stage_scale * 0.5F;
    half_height = (bounds->top - bounds->bottom) * stage_scale * 0.5F;
    cm_80453004.free_fov = grCustomEditUIClamp(
        grCustomEditUIBoundsReturnFov, 10.0F, 100.0F);
    tangent = tanf(cm_80453004.free_fov * 0.00872664626F);
    distance = half_height / (tangent * 0.65F);
    horizontal_distance = half_width / (tangent * (640.0F / 480.0F) * 0.80F);
    if (distance < horizontal_distance) distance = horizontal_distance;
    cm_80453004.free_int_pos.x = (bounds->left + bounds->right) * stage_scale * 0.5F;
    cm_80453004.free_int_pos.y = (bounds->top + bounds->bottom) * stage_scale * 0.5F;
    cm_80453004.free_int_pos.z = 0.0F;
    cm_80453004.free_eye_pos = cm_80453004.free_int_pos;
    cm_80453004.free_eye_pos.z = distance;
    grCustomEditUIUpdateCameraTelemetry();
}

static void grCustomEditUICameraResetView(void)
{
    if (grCustomEditUICameraOwned == 0 ||
        !Camera_80030178())
    {
        return;
    }
    cm_80453004.free_int_pos =
        grCustomEditUICameraResetInterest;
    cm_80453004.free_eye_pos =
        grCustomEditUICameraResetEye;
    cm_80453004.free_fov = grCustomEditUICameraResetFov;
    grCustomEditUICameraResetCount++;
    grCustomEditUIUpdateCameraTelemetry();
}

static void grCustomEditUIHandleCameraInput(
    HSD_PadStatus* pad)
{
    Vec3 offset;
    f32 distance;
    f32 target_distance;
    f32 scale;
    bool changed = false;

    if (!grCustomEditUIEnsureCamera(grCustomEditUIEntrySource))
    {
        grCustomEditUIStatus =
            "CAMERA CONTROL UNAVAILABLE";
        return;
    }
    if (pad->trigger & HSD_PAD_X) {
        grCustomEditUICameraResetView();
        grCustomEditUILastAction =
            GR_CUSTOM_EDIT_UI_ACTION_CAMERA_RESET;
        grCustomEditUIStatus = "CAMERA VIEW RESET";
        return;
    }
    if (grCustomEditUIAbs(pad->nml_stickX) >
        GR_CUSTOM_EDIT_UI_STICK_DEADZONE)
    {
        f32 delta = pad->nml_stickX *
                    GR_CUSTOM_EDIT_UI_CAMERA_PAN_SPEED;

        cm_80453004.free_int_pos.x += delta;
        cm_80453004.free_eye_pos.x += delta;
        changed = true;
    }
    if (grCustomEditUIAbs(pad->nml_stickY) >
        GR_CUSTOM_EDIT_UI_STICK_DEADZONE)
    {
        f32 delta = pad->nml_stickY *
                    GR_CUSTOM_EDIT_UI_CAMERA_PAN_SPEED;

        cm_80453004.free_int_pos.y += delta;
        cm_80453004.free_eye_pos.y += delta;
        changed = true;
    }
    if (grCustomEditUIAbs(pad->nml_subStickY) >
        GR_CUSTOM_EDIT_UI_CSTICK_DEADZONE)
    {
        offset.x = cm_80453004.free_eye_pos.x -
                   cm_80453004.free_int_pos.x;
        offset.y = cm_80453004.free_eye_pos.y -
                   cm_80453004.free_int_pos.y;
        offset.z = cm_80453004.free_eye_pos.z -
                   cm_80453004.free_int_pos.z;
        distance = sqrtf(offset.x * offset.x +
                         offset.y * offset.y +
                         offset.z * offset.z);
        if (distance > 0.001F) {
            target_distance = grCustomEditUIClamp(
                distance -
                    pad->nml_subStickY *
                        GR_CUSTOM_EDIT_UI_CAMERA_ZOOM_SPEED,
                grCustomEditUICameraMinDistance,
                grCustomEditUICameraMaxDistance);
            scale = target_distance / distance;
            cm_80453004.free_eye_pos.x =
                cm_80453004.free_int_pos.x +
                offset.x * scale;
            cm_80453004.free_eye_pos.y =
                cm_80453004.free_int_pos.y +
                offset.y * scale;
            cm_80453004.free_eye_pos.z =
                cm_80453004.free_int_pos.z +
                offset.z * scale;
            changed = true;
        }
    }
    if (changed) {
        grCustomEditUILastAction =
            GR_CUSTOM_EDIT_UI_ACTION_CAMERA;
        grCustomEditUIStatus =
            "CAMERA MOVED - RELEASE L AND R TO EDIT";
        grCustomEditUIUpdateCameraTelemetry();
    }
}

static void grCustomEditUISetMatchMessagesSuppressed(bool suppressed)
{
    s32 i;

    if (suppressed) {
        for (i = 0; i < 8; i++) {
            HSD_GObj* gobj = ifStatus_803F9628[i].x0;
            HSD_JObj* jobj;

            if (gobj == NULL || gobj->hsd_obj == NULL) {
                continue;
            }
            jobj = gobj->hsd_obj;
            if (grCustomEditUISuppressedMessages[i] != gobj) {
                grCustomEditUISuppressedMessages[i] = gobj;
                if ((HSD_JObjGetFlags(jobj) & JOBJ_HIDDEN) == 0) {
                    grCustomEditUIPreviouslyVisibleMessageMask |= 1 << i;
                } else {
                    grCustomEditUIPreviouslyVisibleMessageMask &= ~(1 << i);
                }
            }
            HSD_JObjSetFlagsAll(jobj, JOBJ_HIDDEN);
        }
        return;
    }

    for (i = 0; i < 8; i++) {
        HSD_GObj* gobj = grCustomEditUISuppressedMessages[i];

        if (gobj != NULL && ifStatus_803F9628[i].x0 == gobj &&
            gobj->hsd_obj != NULL &&
            (grCustomEditUIPreviouslyVisibleMessageMask & (1 << i)) != 0)
        {
            HSD_JObjClearFlagsAll(gobj->hsd_obj, JOBJ_HIDDEN);
        }
        grCustomEditUISuppressedMessages[i] = NULL;
    }
    grCustomEditUIPreviouslyVisibleMessageMask = 0;
}

static void grCustomEditUISuppressStockInterface(void)
{
    ifAll_802F3394();
    grCustomEditUISetMatchMessagesSuppressed(true);
    gm_801A10FC(grCustomEditUIControllerPort);
    grCustomEditUIStockInterfaceSuppressed = true;
}

static void grCustomEditUIPauseMusic(u8 entry_source)
{
    if (entry_source == GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NONE ||
        entry_source == GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NORMAL_LAUNCH ||
        grCustomEditUIMusicPauseOwned != 0)
    {
        return;
    }
    if (lbAudioAx_80024E50(true)) {
        grCustomEditUIMusicPauseOwned = 1;
    }
}

static void grCustomEditUIResumeMusic(void)
{
    if (grCustomEditUIMusicPauseOwned == 0 &&
        (grCustomEditUIEntrySource ==
             GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NONE ||
         grCustomEditUIEntrySource ==
             GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NORMAL_LAUNCH))
    {
        return;
    }
    lbAudioAx_80024E50(false);
    grCustomEditUIMusicPauseOwned = 0;
}

static void grCustomEditUIAcquireGameplayPause(u8 entry_source)
{
    gm_SetDbPauseFlag(GR_CUSTOM_EDIT_UI_PAUSE_BIT);
    grCustomEditUIPauseMusic(entry_source);
    grCustomEditUIEnsureCamera(entry_source);
    if (grCustomEditUIPauseOwned == 0) {
        grCustomEditUIAuthoredPosePending = true;
        grCustomEditUICameraFitPending = true;
        HSD_PadRumblePauseAll();
        grCustomEditUIPauseOwned = 1;
        grCustomEditUIFrozenMotionFrame =
            grCustomMetaRuntimeMotionFrame;
        grCustomEditUIFreezeAcquireCount++;
    }
    grCustomEditUIEntrySource = entry_source;
}

static void grCustomEditUIReleaseGameplayPause(void)
{
    grCustomEditUIResumeMusic();
    grCustomEditUIReleaseCamera();
    if (grCustomEditUIPauseOwned == 0) {
        return;
    }
    gm_ClearDbPauseFlag(GR_CUSTOM_EDIT_UI_PAUSE_BIT);
    if (grCustomEditUIStockInterfaceSuppressed) {
        grCustomEditUISetMatchMessagesSuppressed(false);
        ifAll_802F33CC();
        gm_801A10FC(grCustomEditUIControllerPort);
        grCustomEditUIStockInterfaceSuppressed = false;
    }
    HSD_PadRumbleUnpauseAll();
    grCustomEditUIPauseOwned = 0;
    grCustomEditUIResumeCount++;
}

static bool grCustomEditUIEnsureWorkspace(void)
{
    if (grCustomEditUIWorkspace != NULL) {
        return true;
    }
    grCustomEditUIWorkspaceHeap = HSD_GetHeap();
    grCustomEditUIWorkspace = OSAllocFromHeap(
        grCustomEditUIWorkspaceHeap, sizeof(*grCustomEditUIWorkspace));
    if (grCustomEditUIWorkspace == NULL) {
        grCustomEditUIEntryFailure = GR_CUSTOM_EDIT_UI_ENTRY_NO_MEMORY;
        return false;
    }
    memset(grCustomEditUIWorkspace, 0,
           sizeof(*grCustomEditUIWorkspace));
    grCustomEditUIWorkspaceActive = 1;
    return true;
}

static void grCustomEditUIReleaseWorkspace(void)
{
    if (grCustomEditUIWorkspace != NULL) {
        OSFreeToHeap(grCustomEditUIWorkspaceHeap, grCustomEditUIWorkspace);
        grCustomEditUIWorkspace = NULL;
    }
    grCustomEditUIWorkspaceHeap = -1;
    grCustomEditUIWorkspaceActive = 0;
}

static f32 grCustomEditUIAbs(f32 value)
{
    return value < 0.0F ? -value : value;
}

static f32 grCustomEditUIClamp(f32 value, f32 minimum, f32 maximum)
{
    if (value < minimum) {
        return minimum;
    }
    if (value > maximum) {
        return maximum;
    }
    return value;
}

static HSD_Text* grCustomEditUICreateBox(f32 x, f32 y, f32 width,
                                         f32 height, GXColor color)
{
    HSD_Text* text =
        HSD_SisLib_803A6754(0, grCustomEditUITextContext);

    if (text != NULL) {
        text->pos_x = x;
        text->pos_y = y;
        text->box_size_x = width;
        text->box_size_y = height;
        text->bg_color = color;
        text->default_fitting = 1;
        text->default_kerning = 1;
        text->default_alignment = 0;
    }
    return text;
}

static HSD_Text* grCustomEditUICreateLabel(
    f32 x, f32 y, f32 width, const char* label, f32 scale, GXColor color,
    s32* entry_id)
{
    HSD_Text* text = grCustomEditUICreateBox(
        x, y, width, 32.0F, (GXColor) { 0, 0, 0, 0 });
    s32 entry;

    if (text == NULL) {
        return NULL;
    }
    text->text_color = color;
    text->active_color = color;
    entry = HSD_SisLib_803A6B98(text, 0.0F, 0.0F, "%s", label);
    HSD_SisLib_803A7548(text, entry, scale, scale);
    HSD_SisLib_803A74F0(text, entry, &color);
    if (entry_id != NULL) {
        *entry_id = entry;
    }
    return text;
}

static void grCustomEditUIHideSelectionHighlight(void)
{
    s32 i;

    for (i = GR_CUSTOM_EDIT_UI_TEXT_SELECTION_TOP;
         i <= GR_CUSTOM_EDIT_UI_TEXT_SELECTION_RIGHT; i++)
    {
        if (grCustomEditUITexts[i] != NULL) {
            grCustomEditUITexts[i]->hidden = 1;
        }
    }
    grCustomEditUISelectionHighlightLive = 0;
}

static void grCustomEditUIUpdateSelectionHighlight(
    const GrCustomEditUIItem* item)
{
    GrCustomMetaBounds bounds;
    S32Vec2 screen[4] = { { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } };
    Vec3 world;
    f32 left;
    f32 right;
    f32 top;
    f32 bottom;
    f32 width;
    f32 height;
    u16 clone_slot;
    s32 i;

    if (item == NULL || !item->present ||
        grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_PICKER)
    {
        grCustomEditUIHideSelectionHighlight();
        return;
    }
    clone_slot = item->is_clone ? item->clone_slot
                                : GR_CUSTOM_META_NO_INDEX;
    if (!grCustomMetaGetRuntimeComponentBounds(
            item->component_index, clone_slot, &bounds))
    {
        grCustomEditUIHideSelectionHighlight();
        return;
    }

    world.z = 0.0F;
    for (i = 0; i < 4; i++) {
        world.x = (i & 1) ? bounds.right : bounds.left;
        world.y = (i & 2) ? bounds.bottom : bounds.top;
        Camera_80030BBC(&world, &screen[i]);
    }
    left = right = screen[0].x;
    top = bottom = screen[0].y;
    for (i = 1; i < 4; i++) {
        if (screen[i].x < left) {
            left = screen[i].x;
        }
        if (screen[i].x > right) {
            right = screen[i].x;
        }
        if (screen[i].y < top) {
            top = screen[i].y;
        }
        if (screen[i].y > bottom) {
            bottom = screen[i].y;
        }
    }
    left = grCustomEditUIClamp(left - 6.0F, 3.0F, 634.0F);
    right = grCustomEditUIClamp(right + 6.0F, 6.0F, 637.0F);
    top = grCustomEditUIClamp(top - 6.0F, 3.0F, 474.0F);
    bottom = grCustomEditUIClamp(bottom + 6.0F, 6.0F, 477.0F);
    width = right - left;
    height = bottom - top;
    if (width < 6.0F || height < 6.0F) {
        grCustomEditUIHideSelectionHighlight();
        return;
    }
    for (i = GR_CUSTOM_EDIT_UI_TEXT_SELECTION_TOP;
         i <= GR_CUSTOM_EDIT_UI_TEXT_SELECTION_RIGHT; i++)
    {
        if (grCustomEditUITexts[i] == NULL) {
            grCustomEditUIHideSelectionHighlight();
            return;
        }
    }

    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_TOP]->pos_x = left;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_TOP]->pos_y = top;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_TOP]->box_size_x =
        width;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_TOP]->box_size_y =
        3.0F;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_BOTTOM]->pos_x =
        left;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_BOTTOM]->pos_y =
        bottom - 3.0F;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_BOTTOM]->box_size_x =
        width;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_BOTTOM]->box_size_y =
        3.0F;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_LEFT]->pos_x = left;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_LEFT]->pos_y = top;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_LEFT]->box_size_x =
        3.0F;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_LEFT]->box_size_y =
        height;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_RIGHT]->pos_x =
        right - 3.0F;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_RIGHT]->pos_y = top;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_RIGHT]->box_size_x =
        3.0F;
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SELECTION_RIGHT]->box_size_y =
        height;
    for (i = GR_CUSTOM_EDIT_UI_TEXT_SELECTION_TOP;
         i <= GR_CUSTOM_EDIT_UI_TEXT_SELECTION_RIGHT; i++)
    {
        if (grCustomEditUITexts[i] != NULL) {
            grCustomEditUITexts[i]->hidden = 0;
        }
    }
    grCustomEditUISelectionHighlightLeft = left;
    grCustomEditUISelectionHighlightRight = right;
    grCustomEditUISelectionHighlightTop = top;
    grCustomEditUISelectionHighlightBottom = bottom;
    grCustomEditUISelectionHighlightLive = 1;
}

static void grCustomEditUICloseOverlay(void)
{
    s32 i;

    grCustomEditDrawDestroy();
    grCustomEditUIHidePickerPreview();
    for (i = 0; i < GR_CUSTOM_EDIT_UI_TEXT_COUNT; i++) {
        if (grCustomEditUITexts[i] != NULL) {
            HSD_SisLib_803A5CC4(grCustomEditUITexts[i]);
            grCustomEditUITexts[i] = NULL;
        }
    }
    grCustomEditUIComponentEntry = -1;
    grCustomEditUITransformEntry = -1;
    grCustomEditUISurfaceEntry = -1;
    grCustomEditUIStatusEntry = -1;
    grCustomEditUIHelpPrimaryEntry = -1;
    grCustomEditUIHelpSecondaryEntry = -1;
    grCustomEditUIHelpTertiaryEntry = -1;
    grCustomEditUISelectionHighlightLive = 0;
    grCustomEditUIHudLive = 0;
}

static void grCustomEditUIUpdateFallbackVisibility(void)
{
    s32 i;
    bool controls = grCustomEditUIHelpOpen || grCustomEditUIResetConfirmPending;
    bool properties = grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_SURFACE;
    for (i = GR_CUSTOM_EDIT_UI_TEXT_PANEL; i < GR_CUSTOM_EDIT_UI_TEXT_COUNT; ++i) {
        if (grCustomEditUITexts[i] != NULL)
            grCustomEditUITexts[i]->hidden =
                !controls && i != GR_CUSTOM_EDIT_UI_TEXT_STATUS &&
                !(properties && i <= GR_CUSTOM_EDIT_UI_TEXT_SURFACE);
    }
}

static void grCustomEditUICreateOverlay(void)
{
    GXColor panel = { 9, 14, 24, 244 };
    GXColor help_panel = { 12, 21, 34, 244 };
    GXColor title = { 255, 231, 125, 255 };
    GXColor primary = { 250, 252, 255, 255 };
    GXColor secondary = { 126, 238, 218, 255 };
    GXColor muted = { 222, 228, 238, 255 };
    GXColor selection = { 255, 220, 70, 235 };
    f32 text_left = GR_MENU_SAFE_LEFT + 16.0F;
    f32 text_width = GR_MENU_SAFE_WIDTH - 32.0F;
    s32 i;

    if (grCustomEditUIPauseOwned == 0 ||
        grCustomMetaRuntimeStageActive == 0 ||
        grCustomEditUIWorkspace == NULL)
    {
        return;
    }
    if (grCustomEditUITextContext < 0) {
        grCustomEditUITextContext =
            HSD_SisLib_803A611C(0, NULL, 9, 0xD, 0, 0xE, 0, 0x13);
    }
    for (i = GR_CUSTOM_EDIT_UI_TEXT_SELECTION_TOP;
         i <= GR_CUSTOM_EDIT_UI_TEXT_SELECTION_RIGHT; i++)
    {
        grCustomEditUITexts[i] =
            grCustomEditUICreateBox(0.0F, 0.0F, 1.0F, 1.0F, selection);
        if (grCustomEditUITexts[i] != NULL) {
            grCustomEditUITexts[i]->hidden = 1;
        }
    }
    /* The SIS fallback remains reachable when the model view is unavailable.
     * Give the selected part its own row instead of squeezing it beside the
     * title, and keep both cards inside the same CRT-safe frame as the GX UI. */
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_PANEL] =
        grCustomEditUICreateBox(GR_MENU_SAFE_LEFT, GR_MENU_SAFE_TOP,
                               GR_MENU_SAFE_WIDTH, 198.0F, panel);
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_TITLE] =
        grCustomEditUICreateLabel(text_left, GR_MENU_SAFE_TOP + 12.0F,
                                 text_width, "STAGE BUILDER", 0.42F,
                                 title, NULL);
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_COMPONENT] =
        grCustomEditUICreateLabel(
            text_left, GR_MENU_SAFE_TOP + 48.0F, text_width, "", 0.33F, primary,
            &grCustomEditUIComponentEntry);
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_TRANSFORM] =
        grCustomEditUICreateLabel(
            text_left, GR_MENU_SAFE_TOP + 84.0F, text_width, "", 0.34F, secondary,
            &grCustomEditUITransformEntry);
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SURFACE] =
        grCustomEditUICreateLabel(
            text_left, GR_MENU_SAFE_TOP + 120.0F, text_width, "", 0.34F, primary,
            &grCustomEditUISurfaceEntry);
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_STATUS] =
        grCustomEditUICreateLabel(
            text_left, GR_MENU_SAFE_TOP + 156.0F, text_width, "", 0.32F, muted,
            &grCustomEditUIStatusEntry);
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_PANEL] =
        grCustomEditUICreateBox(GR_MENU_SAFE_LEFT, GR_MENU_SAFE_BOTTOM - 118.0F,
                               GR_MENU_SAFE_WIDTH, 118.0F, help_panel);
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_PRIMARY] =
        grCustomEditUICreateLabel(
            text_left, GR_MENU_SAFE_BOTTOM - 106.0F, text_width,
            "D-PAD SELECT  STICK MOVE  C-STICK ROTATE/SCALE",
            0.33F, primary, &grCustomEditUIHelpPrimaryEntry);
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_SECONDARY] =
        grCustomEditUICreateLabel(
            text_left, GR_MENU_SAFE_BOTTOM - 74.0F, text_width,
            "A PROPERTIES  X COPY  R+X PARTS  Y DELETE  Z HIDE",
            0.33F, secondary, &grCustomEditUIHelpSecondaryEntry);
    grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_TERTIARY] =
        grCustomEditUICreateLabel(
            text_left, GR_MENU_SAFE_BOTTOM - 42.0F, text_width,
            grCustomTestLaunchIsActive()
                ? "L+R CAMERA  B DISCARD  START PLAY TEST"
                : "L+R CAMERA  B DISCARD  START SAVE + PLAY",
            0.33F, primary, &grCustomEditUIHelpTertiaryEntry);
    grCustomEditUIHudLive = 1;
    grCustomEditUIUpdateFallbackVisibility();
    grCustomEditUIOverlayCreateCount++;
}

static const char* grCustomEditUICardResultName(GrCustomEditCardResult result)
{
    switch (result) {
    case GR_CUSTOM_EDIT_CARD_OK:
        return "CARD READY";
    case GR_CUSTOM_EDIT_CARD_BUSY:
        return "MEMORY CARD BUSY";
    case GR_CUSTOM_EDIT_CARD_LIMIT:
        return "MEMORY CARD STAGE LIMIT";
    case GR_CUSTOM_EDIT_CARD_STALE:
        return "MEMORY CARD CHANGED - RELOAD REQUIRED";
    case GR_CUSTOM_EDIT_CARD_CORRUPT:
        return "MEMORY CARD EDIT FILE IS CORRUPT";
    case GR_CUSTOM_EDIT_CARD_BAD_FILE_SIZE:
        return "MEMORY CARD EDIT FILE HAS THE WRONG SIZE";
    case GR_CUSTOM_EDIT_CARD_FORMAT_ERROR:
        return "MEMORY CARD EDIT FILE FORMAT IS INVALID";
    case GR_CUSTOM_EDIT_CARD_LEGACY_FORMAT:
        return "LEGACY V1 EDITS LACK A PACKAGE HASH";
    case GR_CUSTOM_EDIT_CARD_UNSUPPORTED_SECTOR:
        return "MEMORY CARD SECTOR SIZE IS UNSUPPORTED";
    case GR_CUSTOM_EDIT_CARD_NO_MEMORY:
        return "NOT ENOUGH MEMORY FOR MEMORY CARD WORKSPACE";
    case GR_CUSTOM_EDIT_CARD_TIMEOUT:
        return "MEMORY CARD OPERATION TIMED OUT";
    default:
        return "MEMORY CARD UNAVAILABLE";
    }
}

static bool grCustomEditUICardNeedsRecovery(
    GrCustomEditCardResult result)
{
    return result == GR_CUSTOM_EDIT_CARD_CORRUPT ||
           result == GR_CUSTOM_EDIT_CARD_BAD_FILE_SIZE ||
           result == GR_CUSTOM_EDIT_CARD_FORMAT_ERROR ||
           result == GR_CUSTOM_EDIT_CARD_LEGACY_FORMAT;
}

static const char* grCustomEditUISurfacePropertyName(u8 property)
{
    switch (property) {
    case GR_CUSTOM_EDIT_UI_SURFACE_DROP_THROUGH:
        return "DROP";
    case GR_CUSTOM_EDIT_UI_SURFACE_LEFT_LEDGE:
        return "LEFT LEDGE";
    case GR_CUSTOM_EDIT_UI_SURFACE_RIGHT_LEDGE:
        return "RIGHT LEDGE";
    case GR_CUSTOM_EDIT_UI_SURFACE_TECHABLE:
        return "TECH";
    case GR_CUSTOM_EDIT_UI_SURFACE_MATERIAL:
        return "MATERIAL";
    case GR_CUSTOM_EDIT_UI_SURFACE_TRACTION:
        return "TRACTION";
    default:
        return "SURFACE";
    }
}

static const char* grCustomEditUIOnOff(u8 value)
{
    return value ? "ON" : "OFF";
}

static const char* grCustomEditUIFallbackMaterial(u16 material, u8 overridden)
{
    if (!overridden) return "NATIVE";
    switch (material) {
    case 0: return "BASIC";
    case 2: return "RUBBER";
    case 3: return "GRASS";
    case 4: return "WOOD";
    case 6: return "METAL";
    case 12: return "ICE";
    default: return "OTHER";
    }
}

static const char* grCustomEditUIFallbackTraction(u16 code)
{
    static const char* values[] = {
        "NATIVE", "0.05x", "0.10x", "0.20x", "0.35x", "0.50x", "0.70x",
        "0.90x", "1.00x", "1.15x", "1.30x", "1.50x", "1.75x"
    };
    return code < 13 ? values[code] : "UNAVAILABLE";
}

static const GrCustomMetaComponent* grCustomEditUIGetPickerComponent(void)
{
    const GrCustomMetaHeader* package =
        grCustomMetaGetActiveStagePackage();

    if (package == NULL ||
        grCustomEditUIPickerIndex >= grCustomEditUIPickerCount)
    {
        return NULL;
    }
    return grCustomMetaGetComponent(
        package,
        grCustomEditUIPaletteComponents[grCustomEditUIPickerIndex]);
}

static void grCustomEditUIPopulatePalette(void)
{
    const GrCustomMetaHeader* package =
        grCustomMetaGetActiveStagePackage();
    u32 i;

    grCustomEditUIPickerIndex = 0;
    grCustomEditUIPickerCount = 0;
    grCustomEditUIPickerComponentIdHash = 0;
    if (package == NULL) {
        return;
    }
    for (i = 0;
         i < package->component_count &&
         grCustomEditUIPickerCount < GR_CUSTOM_EDIT_UI_MAX_PALETTE_ITEMS;
         i++)
    {
        const GrCustomMetaComponent* component =
            grCustomMetaGetComponent(package, i);

        if (component != NULL &&
            (component->flags &
             GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_PALETTE) != 0 &&
            grCustomMetaGetCloneCapacityForComponent(i) > 0)
        {
            grCustomEditUIPaletteComponents[
                grCustomEditUIPickerCount++] = i;
        }
    }
}

/* Card operations keep the same visual language as the canvas.  These views
 * only describe the existing state machine; input and card writes stay there. */
static bool grCustomEditUICardOverlay(void)
{
    GrCustomEditDrawView* view = &grCustomEditUIWorkspace->view;
    s32 i;

    if (grCustomEditUIState == GR_CUSTOM_EDIT_UI_EDITING &&
        !grCustomEditUIResetConfirmPending)
    {
        return false;
    }
    if (!grCustomEditDrawCreate()) {
        return false;
    }
    memset(view, 0, sizeof(*view));
    view->visible = 1;
    view->mode = GR_CUSTOM_EDIT_DRAW_DIALOG;
    view->dialog_busy = 1;
    view->dialog_detail = "KEEP THE MEMORY CARD IN SLOT A.";

    if (grCustomEditUIResetConfirmPending) {
        view->dialog_busy = 0;
        view->dialog_warning = 1;
        view->dialog_title = "RESET THIS STAGE?";
        view->dialog_message = "RESTORE THIS STAGE'S ORIGINAL LAYOUT.";
        view->dialog_detail = "OTHER STAGES WILL NOT BE CHANGED.";
        view->dialog_primary = "RESET STAGE";
        view->dialog_secondary = "CANCEL";
    } else if (grCustomEditUIEntrySource ==
               GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NORMAL_LAUNCH)
    {
        /* Applying edits during a normal match launch has no editor overlay. */
        view->visible = 0;
    } else {
        switch (grCustomEditUIState) {
        case GR_CUSTOM_EDIT_UI_SAVING_FAVORITES:
            view->dialog_title = "SAVING FAVORITES";
            view->dialog_message = "SAVING YOUR FAVORITES TO SLOT A.";
            break;
        case GR_CUSTOM_EDIT_UI_SAVING_CARD:
            view->dialog_title = "SAVING STAGE";
            view->dialog_message = "PLAY STARTS WHEN SAVING FINISHES.";
            break;
        case GR_CUSTOM_EDIT_UI_WAITING_CARD_LOAD:
        case GR_CUSTOM_EDIT_UI_LOADING_CARD:
            view->dialog_title = grCustomTestLaunchIsActive()
                ? "PREPARING TEST STAGE" : "LOADING SAVED STAGE";
            view->dialog_message = grCustomTestLaunchIsActive()
                ? "IN-GAME EDITS ARE TEMPORARY."
                : "READING YOUR STAGE EDITS FROM SLOT A.";
            break;
        case GR_CUSTOM_EDIT_UI_RECOVERING_CARD:
            view->dialog_title = "PREPARING EDITOR SAVE FILE";
            view->dialog_message = "OTHER GAME SAVES WILL NOT BE CHANGED.";
            break;
        case GR_CUSTOM_EDIT_UI_RESETTING_STAGE:
            view->dialog_title = "RESETTING STAGE";
            view->dialog_message = "RESTORING THIS STAGE'S PACKAGED VERSION.";
            break;
        case GR_CUSTOM_EDIT_UI_SHUTTING_DOWN_CARD:
            view->dialog_title = "STARTING PLAY";
            view->dialog_message = "FINISHING THE MEMORY CARD OPERATION.";
            break;
        case GR_CUSTOM_EDIT_UI_ERROR:
            view->dialog_busy = 0;
            view->dialog_warning = 1;
            view->dialog_title = "MEMORY CARD UNAVAILABLE";
            view->dialog_message =
                grCustomEditUILastCardResult == GR_CUSTOM_EDIT_CARD_OK
                    ? grCustomEditUIStatus
                    : grCustomEditUICardResultName(grCustomEditUILastCardResult);
            view->dialog_detail = "RELOAD THE CARD TO TRY AGAIN.";
            view->dialog_primary = "RELOAD CARD";
            view->dialog_secondary = "PLAY WITHOUT SAVE";
            if (grCustomEditUIDiscardPending) {
                view->dialog_title = "PLAY WITHOUT SAVING";
                view->dialog_message = "RELEASE B TO PLAY.";
                view->dialog_detail = NULL;
                view->dialog_primary = NULL;
                view->dialog_secondary = NULL;
            } else if (grCustomEditUIBaseReplaceConfirmPending) {
                view->dialog_title = "STAGE VERSION CHANGED";
                view->dialog_message = "SAVED EDITS BELONG TO ANOTHER VERSION.";
                view->dialog_detail = "THE OLD SAVE IS KEPT UNTIL YOU SAVE AGAIN.";
                view->dialog_primary = "USE THIS VERSION";
            } else if (grCustomEditUICardNeedsRecovery(
                           grCustomEditUILastCardResult))
            {
                if (grCustomEditUIEraseConfirmPending) {
                    view->dialog_title = "ERASE EDITOR SAVES?";
                    view->dialog_message = "ALL SAVED STAGE EDITS WILL BE REMOVED.";
                    view->dialog_detail = "OTHER GAME SAVES WILL NOT BE CHANGED.";
                    view->dialog_primary = "ERASE EDITOR SAVES";
                } else {
                    view->dialog_title = "EDITOR SAVE UNAVAILABLE";
                    view->dialog_detail = "NO SAVES HAVE BEEN ERASED.";
                    view->dialog_primary = "ERASE OPTIONS";
                }
            } else if (grCustomEditUIRetryPreservesEdits) {
                view->dialog_detail = "EDITS KEPT: RELOAD, THEN PRESS START TO SAVE.";
            }
            if (grCustomEditUILastCardResult == GR_CUSTOM_EDIT_CARD_OK &&
                !grCustomEditUIBaseReplaceConfirmPending &&
                !grCustomEditUIDiscardPending)
            {
                view->dialog_title = "STAGE EDITS UNAVAILABLE";
            }
            break;
        default:
            return false;
        }
    }
    for (i = 0; i < GR_CUSTOM_EDIT_UI_TEXT_COUNT; i++) {
        if (grCustomEditUITexts[i] != NULL) {
            grCustomEditUITexts[i]->hidden = 1;
        }
    }
    grCustomEditUIHideSelectionHighlight();
    grCustomEditDrawSetView(view->visible ? view : NULL);
    return true;
}

static void grCustomEditUIUpdateOverlay(void)
{
    u32 phase_started = 0;
    bool measure_shape;
    const GrCustomMetaHeader* package =
        grCustomMetaGetActiveStagePackage();
    GrCustomEditUIItem* item = NULL;
    const GrCustomMetaComponent* component = NULL;
    const char* name = "NO EDITABLE COMPONENT";
    const char* state = "";

    if (grCustomEditUIWorkspace == NULL) {
        return;
    }
    if (grCustomEditUICardOverlay()) {
        return;
    }
    if (grCustomEditUIState == GR_CUSTOM_EDIT_UI_EDITING &&
        !grCustomEditUIResetConfirmPending &&
        grCustomEditUIPrototypeInit())
    {
        s32 i;
        if (!grCustomEditUIPrepareAuthoredPose()) {
            grCustomEditUIState = GR_CUSTOM_EDIT_UI_ERROR;
            grCustomEditUIStatus = "COULD NOT PREPARE PIECES - B PLAYS CURRENT";
            return;
        }
        if (grCustomEditUICameraFitPending && grCustomEditUIFitStageCamera()) {
            grCustomEditUICameraFitPending = false;
            if (grCustomEditUIWorkspace->model.mode == GRCEM_SPAWNS) {
                GrCustomEditModel* model = &grCustomEditUIWorkspace->model;
                grCustomEditUIEnsureSpawnPointsVisible(
                    model->spawn_kind == GRCEM_SPAWN_RESPAWN ? model->stage.respawns : model->stage.spawns,
                    model->spawn_kind == GRCEM_SPAWN_RESPAWN ? model->stage.respawn_count : model->stage.spawn_count);
            } else if (grCustomEditUIWorkspace->model.mode == GRCEM_ROUTE) {
                grCustomEditUIEnsureRoutePointsVisible(&grCustomEditUIWorkspace->model);
            }
        }
        for (i = 0; i < GR_CUSTOM_EDIT_UI_TEXT_COUNT; i++) {
            if (grCustomEditUITexts[i] != NULL) {
                grCustomEditUITexts[i]->hidden = 1;
            }
        }
        measure_shape = grCustomEditUIWorkspace->model.mode == GRCEM_SHAPE;
        if (measure_shape) phase_started = OSGetTick();
        grCustomEditUIPrototypeOverlay();
        if (measure_shape) {
            grCustomEditUIShapeViewTicks += OSGetTick() - phase_started;
            grCustomEditUIShapeViewCalls++;
        }
        return;
    } else {
        grCustomEditDrawSetView(NULL);
        grCustomEditUIUpdateFallbackVisibility();
    }
    if (grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_PICKER) {
        grCustomEditUIUpdatePickerPreviewPosition();
    }
    if (grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_PICKER) {
        component = grCustomEditUIGetPickerComponent();
        if (component != NULL) {
            name = grCustomMetaGetStringByOffset(
                package, component->name_string);
            if (name == NULL || name[0] == '\0') {
                name = "PORTABLE PART";
            }
        } else {
            name = "NO PARTS AVAILABLE";
        }
    } else if (grCustomEditUISelectedItem < grCustomEditUIItemCount) {
        item = &grCustomEditUIItems[grCustomEditUISelectedItem];
        component =
            grCustomMetaGetComponent(package, item->component_index);
        if (component != NULL) {
            name = grCustomMetaGetStringByOffset(
                package, component->name_string);
            if (name == NULL || name[0] == '\0') {
                name = grCustomMetaGetStringByOffset(
                    package, component->id_string);
            }
            if (name == NULL || name[0] == '\0') {
                name = "COMPONENT";
            }
        }
        if (item->deleted) {
            state = "  [DELETED]";
        } else if (item->hidden) {
            state = "  [HIDDEN]";
        } else if (item->is_clone) {
            state = "  [DUPLICATE]";
        }
    }

    if (grCustomEditUIResetConfirmPending != 0) {
        if (grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_COMPONENT] != NULL &&
            grCustomEditUIComponentEntry >= 0)
        {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_COMPONENT],
                grCustomEditUIComponentEntry, "RESET THIS STAGE");
        }
        if (grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_TRANSFORM] != NULL &&
            grCustomEditUITransformEntry >= 0)
        {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_TRANSFORM],
                grCustomEditUITransformEntry,
                "RESTORE THE PACKAGED STAGE?");
        }
        if (grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SURFACE] != NULL &&
            grCustomEditUISurfaceEntry >= 0)
        {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SURFACE],
                grCustomEditUISurfaceEntry,
                "REMOVES SAVED AND UNSAVED EDITS FOR THIS STAGE");
        }
        if (grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_PRIMARY] != NULL &&
            grCustomEditUIHelpPrimaryEntry >= 0)
        {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_PRIMARY],
                grCustomEditUIHelpPrimaryEntry,
                "A CONFIRM RESET   B CANCEL");
        }
        if (grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_SECONDARY] != NULL &&
            grCustomEditUIHelpSecondaryEntry >= 0)
        {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_SECONDARY],
                grCustomEditUIHelpSecondaryEntry,
                "OTHER STAGES ON THE MEMORY CARD ARE UNCHANGED");
        }
        if (grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_TERTIARY] != NULL &&
            grCustomEditUIHelpTertiaryEntry >= 0)
        {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_TERTIARY],
                grCustomEditUIHelpTertiaryEntry,
                "THIS CANNOT BE UNDONE IN THE EDITOR");
        }
        if (grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_STATUS] != NULL &&
            grCustomEditUIStatusEntry >= 0)
        {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_STATUS],
                grCustomEditUIStatusEntry, "%s", grCustomEditUIStatus);
        }
        grCustomEditUIHideSelectionHighlight();
        return;
    }

    if (grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_COMPONENT] != NULL &&
        grCustomEditUIComponentEntry >= 0)
    {
        if (grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_PICKER) {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_COMPONENT],
                grCustomEditUIComponentEntry,
                "%d OF %d   PART PICKER   %s",
                grCustomEditUIPickerCount == 0
                    ? 0
                    : grCustomEditUIPickerIndex + 1,
                grCustomEditUIPickerCount, name);
        } else {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_COMPONENT],
                grCustomEditUIComponentEntry, "%d OF %d   %s   %s%s",
                grCustomEditUISelectedItem == GR_CUSTOM_EDIT_UI_NO_SELECTION
                    ? 0
                    : grCustomEditUISelectedItem + 1,
                grCustomEditUIItemCount,
                grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_SURFACE
                    ? "PROPERTIES"
                    : "MOVE",
                name, state);
        }
    }
    if (grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_TRANSFORM] != NULL &&
        grCustomEditUITransformEntry >= 0)
    {
        if (grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_PICKER) {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_TRANSFORM],
                grCustomEditUITransformEntry,
                "LIVE PREVIEW   X %.1f   Y %.1f",
                cm_80453004.free_int_pos.x,
                cm_80453004.free_int_pos.y);
        } else if (grCustomEditUICameraControlActive != 0) {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_TRANSFORM],
                grCustomEditUITransformEntry,
                "CAMERA PAN   X %.1f   Y %.1f",
                grCustomEditUICameraPanX,
                grCustomEditUICameraPanY);
        } else if (item != NULL &&
                   grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_SURFACE)
        {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_TRANSFORM],
                grCustomEditUITransformEntry,
                "SELECT %s   DROP %s   LEDGES L %s   R %s",
                grCustomEditUISurfacePropertyName(
                    grCustomEditUISurfaceProperty),
                grCustomEditUIOnOff(item->surface.drop_through),
                grCustomEditUIOnOff(item->surface.left_ledge),
                grCustomEditUIOnOff(item->surface.right_ledge));
        } else if (item != NULL) {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_TRANSFORM],
                grCustomEditUITransformEntry,
                "POSITION   X %.1f   Y %.1f   ROT %.1f",
                item->x, item->y, item->rotation);
        }
    }
    if (grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SURFACE] != NULL &&
        grCustomEditUISurfaceEntry >= 0)
    {
        if (grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_PICKER) {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SURFACE],
                grCustomEditUISurfaceEntry,
                "A ADDS THIS VISUAL AND COLLISION COMPONENT");
        } else if (grCustomEditUICameraControlActive != 0) {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SURFACE],
                grCustomEditUISurfaceEntry,
                "ZOOM DISTANCE   %.0f",
                grCustomEditUICameraDistance);
        } else if (item != NULL && grCustomEditUIMode ==
                   GR_CUSTOM_EDIT_UI_MODE_SURFACE)
        {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SURFACE],
                grCustomEditUISurfaceEntry,
                "TECH %s   MATERIAL %s   TRACTION %s",
                grCustomEditUIOnOff(item->surface.techable),
                grCustomEditUIFallbackMaterial(item->surface.material,
                    (item->surface_overrides & GRCEM_MATERIAL) != 0),
                grCustomEditUIFallbackTraction(item->surface.traction_code));
        } else if (item != NULL) {
            HSD_SisLib_803A70A0(
                grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_SURFACE],
                grCustomEditUISurfaceEntry,
                "SCALE   %.2f BY %.2f",
                item->scale_x, item->scale_y);
        }
    }
    if (grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_PRIMARY] != NULL &&
        grCustomEditUIHelpPrimaryEntry >= 0)
    {
        HSD_SisLib_803A70A0(
            grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_PRIMARY],
            grCustomEditUIHelpPrimaryEntry, "%s",
            grCustomEditUICameraControlActive != 0
                ? "STICK PAN   C-STICK UP DOWN ZOOM"
            : grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_PICKER
                ? "D-PAD CHOOSE PART"
            : grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_SURFACE
                ? "D-PAD UP DOWN PROPERTY   LEFT RIGHT CHANGE"
                : "D-PAD SELECT  STICK MOVE  C-STICK ROTATE/SCALE");
    }
    if (grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_SECONDARY] != NULL &&
        grCustomEditUIHelpSecondaryEntry >= 0)
    {
        HSD_SisLib_803A70A0(
            grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_SECONDARY],
            grCustomEditUIHelpSecondaryEntry, "%s",
            grCustomEditUICameraControlActive != 0
                ? "X RESET VIEW   RELEASE L AND R TO EDIT"
            : grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_PICKER
                ? "A ADD PART AT CAMERA CENTER"
            : grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_SURFACE
                ? "A MOVE   Y DELETE   Z HIDE"
                : "A PROPERTIES  X COPY  R+X PARTS  Y DELETE  Z HIDE");
    }
    if (grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_TERTIARY] != NULL &&
        grCustomEditUIHelpTertiaryEntry >= 0)
    {
        HSD_SisLib_803A70A0(
            grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_HELP_TERTIARY],
            grCustomEditUIHelpTertiaryEntry, "%s",
            grCustomTestLaunchIsActive()
                ? (grCustomEditUICameraControlActive == 0 &&
                   grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_PICKER
                       ? "B BACK TO EDITOR"
                       : "TEMPORARY EDITS   B DISCARD   START PLAY TEST")
            : grCustomEditUICameraControlActive != 0
                ? "START SAVE AND PLAY   B DISCARD"
            : grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_PICKER
                ? "B BACK TO EDITOR"
                : "LR CAMERA   LRB RESET   B DISCARD   START SAVE");
    }
    if (item != NULL) {
        grCustomEditUISelectedComponentIdHash = item->component_id_hash;
        grCustomEditUISelectedX = item->x;
        grCustomEditUISelectedY = item->y;
        grCustomEditUISelectedRotation = item->rotation;
        grCustomEditUISelectedScaleX = item->scale_x;
        grCustomEditUISelectedScaleY = item->scale_y;
        grCustomEditUISelectedMaterial = item->surface.material;
        grCustomEditUISelectedTractionCode =
            item->surface.traction_code;
        grCustomEditUISelectedDropThrough =
            item->surface.drop_through;
        grCustomEditUISelectedLeftLedge = item->surface.left_ledge;
        grCustomEditUISelectedRightLedge = item->surface.right_ledge;
        grCustomEditUISelectedTechable = item->surface.techable;
        grCustomEditUISelectedHidden = item->hidden;
        grCustomEditUISelectedDeleted = item->deleted;
        grCustomEditUISelectedIsClone = item->is_clone;
    } else {
        grCustomEditUISelectedComponentIdHash = 0;
        grCustomEditUISelectedX = 0.0F;
        grCustomEditUISelectedY = 0.0F;
        grCustomEditUISelectedRotation = 0.0F;
        grCustomEditUISelectedScaleX = 0.0F;
        grCustomEditUISelectedScaleY = 0.0F;
        grCustomEditUISelectedMaterial = 0;
        grCustomEditUISelectedTractionCode = 0;
        grCustomEditUISelectedDropThrough = 0;
        grCustomEditUISelectedLeftLedge = 0;
        grCustomEditUISelectedRightLedge = 0;
        grCustomEditUISelectedTechable = 0;
        grCustomEditUISelectedHidden = 0;
        grCustomEditUISelectedDeleted = 0;
        grCustomEditUISelectedIsClone = 0;
    }
    if (grCustomEditUIMode == GR_CUSTOM_EDIT_UI_MODE_PICKER &&
        component != NULL)
    {
        grCustomEditUIPickerComponentIdHash = component->prototype_hash;
    } else {
        grCustomEditUIPickerComponentIdHash = 0;
    }
    grCustomEditUIUpdateSelectionHighlight(item);
    if (grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_STATUS] != NULL &&
        grCustomEditUIStatusEntry >= 0)
    {
        HSD_SisLib_803A70A0(
            grCustomEditUITexts[GR_CUSTOM_EDIT_UI_TEXT_STATUS],
            grCustomEditUIStatusEntry, "%s", grCustomEditUIStatus);
    }
}

static HSD_JObj* grCustomEditUIGetJObjByPreorderIndex(HSD_JObj* jobj,
                                                       s32 child_index)
{
    s32 i;
    HSD_JObj* cur;

    for (cur = HSD_JObjGetChild(jobj), i = 0;
         cur != NULL && i != child_index; i++)
    {
        if (!(cur->flags & JOBJ_INSTANCE) &&
            HSD_JObjGetChild(cur) != NULL)
        {
            cur = HSD_JObjGetChild(cur);
            continue;
        }
        if (HSD_JObjGetNext(cur) != NULL) {
            cur = HSD_JObjGetNext(cur);
            continue;
        }
        while (true) {
            if (HSD_JObjGetParent(cur) == NULL) {
                cur = NULL;
            } else if (HSD_JObjGetNext(HSD_JObjGetParent(cur)) != NULL) {
                cur = HSD_JObjGetNext(HSD_JObjGetParent(cur));
            } else {
                cur = HSD_JObjGetParent(cur);
                continue;
            }
            break;
        }
    }
    return cur;
}

static HSD_JObj* grCustomEditUIGetComponentWrapperJObj(HSD_JObj* root,
                                                       u16 child_index)
{
    HSD_JObj* descriptor_root;
    HSD_JObj* wrapper;
    u16 direct_index;

    if ((child_index & GR_CUSTOM_META_WRAPPER_DIRECT_CHILD_FLAG) == 0) {
        return grCustomEditUIGetJObjByPreorderIndex(root, child_index);
    }

    descriptor_root = HSD_JObjGetChild(root);
    if (descriptor_root == NULL) {
        return NULL;
    }
    direct_index = child_index & GR_CUSTOM_META_WRAPPER_CHILD_INDEX_MASK;
    for (wrapper = HSD_JObjGetChild(descriptor_root);
         wrapper != NULL && direct_index != 0;
         wrapper = HSD_JObjGetNext(wrapper), direct_index--)
    {
    }
    return wrapper;
}

static HSD_JObj* grCustomEditUIGetComponentWrapper(
    const GrCustomMetaComponent* component)
{
    HSD_GObj* gobj;

    if (component == NULL) {
        return NULL;
    }
    gobj = Ground_GetMapGObj(component->wrapper_map_id);
    if (gobj == NULL) {
        return NULL;
    }
    return grCustomEditUIGetComponentWrapperJObj(
        (HSD_JObj*) gobj->hsd_obj, component->wrapper_child_index);
}

static HSD_JObj* grCustomEditUICreateCloneWrapper(
    const GrCustomMetaComponent* component)
{
    HSD_JObj* source = grCustomEditUIGetComponentWrapper(component);
    HSD_JObj* visual;
    HSD_JObj* wrapper;
    HSD_JObj* instance;

    if (source == NULL || HSD_JObjGetParent(source) == NULL) {
        return NULL;
    }
    if (!grCustomMetaEnsureComponentVisual(component)) {
        return NULL;
    }
    visual = HSD_JObjGetChild(source);
    if (visual == NULL) {
        grCustomMetaReleaseUnusedComponentVisuals();
        return NULL;
    }
    wrapper = HSD_JObjAlloc();
    if (wrapper == NULL) {
        grCustomMetaReleaseUnusedComponentVisuals();
        return NULL;
    }
    instance = HSD_JObjAlloc();
    if (instance == NULL) {
        HSD_JObjUnref(wrapper);
        grCustomMetaReleaseUnusedComponentVisuals();
        return NULL;
    }

    // Match the source wrapper frame while preserving its visual child's
    // local offset; collision is localized against the outer wrapper.
    instance->flags |= JOBJ_INSTANCE | (visual->flags & JOBJ_ROOT_MASK);
    instance->child = visual;
    HSD_JObjRef(visual);
    instance->rotate = visual->rotate;
    instance->scale = visual->scale;
    instance->translate = visual->translate;
    PSMTXIdentity(instance->mtx);
    instance->scl = NULL;
    HSD_JObjSetMtxDirty(instance);

    wrapper->rotate = source->rotate;
    wrapper->scale = source->scale;
    wrapper->translate = source->translate;
    PSMTXIdentity(wrapper->mtx);
    wrapper->scl = NULL;
    HSD_JObjSetMtxDirty(wrapper);
    HSD_JObjAddChild(wrapper, instance);
    HSD_JObjAddChild(HSD_JObjGetParent(source), wrapper);
    return wrapper;
}

static void grCustomEditUIDestroyCloneWrapper(HSD_JObj* wrapper)
{
    if (wrapper == NULL) {
        return;
    }
    HSD_JObjReparent(wrapper, NULL);
    HSD_JObjUnref(wrapper);
    grCustomMetaReleaseUnusedComponentVisuals();
}

static void grCustomEditUIHidePickerPreview(void)
{
    if (grCustomEditUIPickerPreviewWrapper != NULL) {
        grCustomEditUIDestroyCloneWrapper(
            grCustomEditUIPickerPreviewWrapper);
    }
    grCustomEditUIPickerPreviewWrapper = NULL;
    grCustomEditUIPickerPreviewBaseX = 0.0F;
    grCustomEditUIPickerPreviewBaseY = 0.0F;
}

static bool grCustomEditUIUpdatePickerPreviewPosition(void)
{
    const GrCustomMetaComponent* component =
        grCustomEditUIGetPickerComponent();

    if (component == NULL ||
        grCustomEditUIPickerPreviewWrapper == NULL)
    {
        return false;
    }
    HSD_JObjSetTranslateX(
        grCustomEditUIPickerPreviewWrapper,
        grCustomEditUIPickerPreviewBaseX +
            cm_80453004.free_int_pos.x - component->x);
    HSD_JObjSetTranslateY(
        grCustomEditUIPickerPreviewWrapper,
        grCustomEditUIPickerPreviewBaseY +
            cm_80453004.free_int_pos.y - component->y);
    HSD_JObjSetMtxDirty(grCustomEditUIPickerPreviewWrapper);
    return true;
}

static bool grCustomEditUIShowPickerPreview(void)
{
    const GrCustomMetaComponent* component =
        grCustomEditUIGetPickerComponent();

    grCustomEditUIHidePickerPreview();
    if (component == NULL) {
        return false;
    }
    // This visual-only wrapper is never registered with a map collision joint.
    // Pressing A creates the real visual/collision clone through the normal path.
    grCustomEditUIPickerPreviewWrapper =
        grCustomEditUICreateCloneWrapper(component);
    if (grCustomEditUIPickerPreviewWrapper == NULL) {
        return false;
    }
    grCustomEditUIPickerPreviewBaseX =
        grCustomEditUIPickerPreviewWrapper->translate.x;
    grCustomEditUIPickerPreviewBaseY =
        grCustomEditUIPickerPreviewWrapper->translate.y;
    HSD_JObjClearFlags(
        grCustomEditUIPickerPreviewWrapper, JOBJ_HIDDEN);
    return grCustomEditUIUpdatePickerPreviewPosition();
}

static void grCustomEditUIReleaseCloneResources(GrCustomEditUIItem* item)
{
    if (item == NULL || !item->is_clone) {
        return;
    }
    if (item->clone_slot != GR_CUSTOM_META_NO_INDEX &&
        grCustomMetaRuntimeStageActive != 0)
    {
        grCustomMetaReleaseCloneSlot(item->clone_slot);
        grCustomEditUICloneSlotReleaseCount++;
    }
    if (item->clone_wrapper_owned &&
        item->clone_wrapper != NULL &&
        grCustomMetaRuntimeStageActive != 0)
    {
        grCustomEditUIDestroyCloneWrapper(item->clone_wrapper);
        grCustomEditUICloneWrapperDestroyCount++;
        if (grCustomEditUICloneWrapperLiveCount > 0) {
            grCustomEditUICloneWrapperLiveCount--;
        }
    }
    item->clone_slot = GR_CUSTOM_META_NO_INDEX;
    item->clone_wrapper = NULL;
    item->clone_wrapper_owned = 0;
}

static void grCustomEditUIReleaseCloneItem(GrCustomEditUIItem* item)
{
    if (item == NULL || !item->is_clone) {
        return;
    }
    grCustomEditUIReleaseCloneResources(item);
    item->present = 0;
}

static bool grCustomEditUIAcquireCloneResources(GrCustomEditUIItem* item)
{
    const GrCustomMetaComponent* component;
    HSD_JObj* wrapper;
    u16 slot;

    if (item == NULL || !item->present || !item->is_clone || item->deleted) {
        return false;
    }
    if (item->clone_slot != GR_CUSTOM_META_NO_INDEX) {
        return true;
    }
    component = grCustomMetaGetComponent(
        grCustomMetaGetActiveStagePackage(), item->component_index);
    if (component == NULL) {
        return false;
    }
    wrapper = grCustomEditUICreateCloneWrapper(component);
    if (wrapper == NULL) {
        return false;
    }
    if (!grCustomMetaAcquireCloneSlot(item->component_index, wrapper, &slot)) {
        grCustomEditUIDestroyCloneWrapper(wrapper);
        return false;
    }
    item->clone_slot = slot;
    item->clone_wrapper = wrapper;
    item->clone_wrapper_owned = 1;
    grCustomEditUICloneWrapperCreateCount++;
    grCustomEditUICloneWrapperLiveCount++;
    return true;
}

static void grCustomEditUIReleaseAllCloneItems(void)
{
    u16 i;

    for (i = 0; i < grCustomEditUIItemCount; i++) {
        if (grCustomEditUIItems[i].present &&
            grCustomEditUIItems[i].is_clone)
        {
            grCustomEditUIReleaseCloneItem(&grCustomEditUIItems[i]);
        }
    }
}

static bool grCustomEditUIPopulateBaseItems(void)
{
    const GrCustomMetaHeader* package =
        grCustomMetaGetActiveStagePackage();
    u32 i;

    if (package == NULL || grCustomEditUIWorkspace == NULL) {
        return false;
    }
    memset(grCustomEditUIItems, 0, sizeof(grCustomEditUIItems));
    grCustomEditUIWorkspace->model_ready = 0;
    grCustomEditUIItemCount = 0;
    for (i = 0; i < package->component_count &&
                grCustomEditUIItemCount < GR_CUSTOM_EDIT_UI_MAX_ITEMS;
         i++)
    {
        const GrCustomMetaComponent* component =
            grCustomMetaGetComponent(package, i);
        GrCustomEditUIItem* item;

        if (component == NULL ||
            (component->flags &
             GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WRAPPER) == 0 ||
            (component->flags &
             GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_PALETTE) != 0)
        {
            continue;
        }
        item = &grCustomEditUIItems[grCustomEditUIItemCount++];
        memset(item, 0, sizeof(*item));
        item->present = 1;
        item->is_base =
            grCustomLibraryIsBase(component);
        item->component_index = i;
        item->clone_slot = GR_CUSTOM_META_NO_INDEX;
        item->component_id_hash = component->id_hash;
        item->base_x = component->x;
        item->base_y = component->y;
        item->base_rotation = component->rotation;
        item->base_scale_x = component->scale_x;
        item->base_scale_y = component->scale_y;
        item->x = component->x;
        item->y = component->y;
        item->rotation = component->rotation;
        item->scale_x = component->scale_x;
        item->scale_y = component->scale_y;
        if (component->collision_count != 0 &&
            !grCustomMetaGetComponentDefaultSurface(i, &item->base_surface)) {
            return false;
        }
        item->surface = item->base_surface;
        if (!grCustomMetaGetDefaultComponentShape(i, &item->shape) ||
            !grCustomMetaGetDefaultComponentCollisionKinds(i, &item->collision_kinds)) return false;
        item->motion_editable = grCustomMetaGetDefaultComponentMotion(i, &item->motion);
        if (component->motion_index == GR_CUSTOM_META_NO_INDEX)
            memset(&item->motion, 0, sizeof(item->motion));
    }
    grCustomEditUISelectedItem =
        grCustomEditUIItemCount == 0 ? GR_CUSTOM_EDIT_UI_NO_SELECTION : 0;
    return true;
}

static bool grCustomEditUIResetItemsToPackage(void)
{
    u16 i;

    grCustomEditUIReleaseAllCloneItems();
    if (!grCustomEditUIPopulateBaseItems()) {
        return false;
    }
    for (i = 0; i < grCustomEditUIItemCount; i++) {
        if (!grCustomEditUIApplyItem(&grCustomEditUIItems[i])) {
            return false;
        }
    }
    grCustomEditUIWorkspace->bounds_dirty = 0;
    grCustomEditUICameraFitPending = true;
    return grCustomMetaResetBlastBounds() && grCustomMetaResetSpawnPoints();
}

static GrCustomEditUIItem* grCustomEditUIFindItemById(u32 id_hash)
{
    u16 i;

    for (i = 0; i < grCustomEditUIItemCount; i++) {
        if (grCustomEditUIItems[i].present &&
            grCustomEditUIItems[i].component_id_hash == id_hash)
        {
            return &grCustomEditUIItems[i];
        }
    }
    return NULL;
}

static s32 grCustomEditUIFindSourceComponent(u32 id_hash)
{
    const GrCustomMetaHeader* package =
        grCustomMetaGetActiveStagePackage();
    u32 i;

    if (package == NULL) {
        return -1;
    }
    for (i = 0; i < package->component_count; i++) {
        const GrCustomMetaComponent* component =
            grCustomMetaGetComponent(package, i);

        if (component != NULL &&
            (component->id_hash == id_hash ||
             component->prototype_hash == id_hash) &&
            (component->flags &
             GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WRAPPER) != 0)
        {
            return i;
        }
    }
    return -1;
}

static s32 grCustomEditUIFindBaseComponent(u32 id_hash)
{
    const GrCustomMetaHeader* package =
        grCustomMetaGetActiveStagePackage();
    u32 i;

    if (package == NULL) {
        return -1;
    }
    for (i = 0; i < package->component_count; i++) {
        const GrCustomMetaComponent* component =
            grCustomMetaGetComponent(package, i);

        if (component != NULL && component->id_hash == id_hash &&
            (component->flags &
             GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WRAPPER) != 0 &&
            (component->flags &
             GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_PALETTE) == 0)
        {
            return i;
        }
    }
    return -1;
}

static u16 grCustomEditUISurfaceRuntimeMask(u16 mask)
{
    return ((mask & GRCEM_MATERIAL) ? GR_CUSTOM_META_SURFACE_OVERRIDE_MATERIAL : 0) |
        ((mask & GRCEM_DROP_THROUGH) ? GR_CUSTOM_META_SURFACE_OVERRIDE_DROP_THROUGH : 0) |
        ((mask & GRCEM_LEFT_LEDGE) ? GR_CUSTOM_META_SURFACE_OVERRIDE_LEFT_LEDGE : 0) |
        ((mask & GRCEM_RIGHT_LEDGE) ? GR_CUSTOM_META_SURFACE_OVERRIDE_RIGHT_LEDGE : 0) |
        ((mask & GRCEM_TECHABLE) ? GR_CUSTOM_META_SURFACE_OVERRIDE_TECHABLE : 0) |
        ((mask & GRCEM_TRACTION) ? GR_CUSTOM_META_SURFACE_OVERRIDE_TRACTION : 0);
}

static u16 grCustomEditUISurfaceMaskFromRecord(u32 mask)
{
    return ((mask & GR_CUSTOM_EDIT_PROPERTY_MATERIAL) ? GRCEM_MATERIAL : 0) |
        ((mask & GR_CUSTOM_EDIT_PROPERTY_DROP_THROUGH) ? GRCEM_DROP_THROUGH : 0) |
        ((mask & GR_CUSTOM_EDIT_PROPERTY_LEFT_LEDGE) ? GRCEM_LEFT_LEDGE : 0) |
        ((mask & GR_CUSTOM_EDIT_PROPERTY_RIGHT_LEDGE) ? GRCEM_RIGHT_LEDGE : 0) |
        ((mask & GR_CUSTOM_EDIT_PROPERTY_TECHABLE) ? GRCEM_TECHABLE : 0) |
        ((mask & GR_CUSTOM_EDIT_PROPERTY_TRACTION) ? GRCEM_TRACTION : 0);
}

static u32 grCustomEditUISurfaceMaskToRecord(u16 mask)
{
    return ((mask & GRCEM_MATERIAL) ? GR_CUSTOM_EDIT_PROPERTY_MATERIAL : 0) |
        ((mask & GRCEM_DROP_THROUGH) ? GR_CUSTOM_EDIT_PROPERTY_DROP_THROUGH : 0) |
        ((mask & GRCEM_LEFT_LEDGE) ? GR_CUSTOM_EDIT_PROPERTY_LEFT_LEDGE : 0) |
        ((mask & GRCEM_RIGHT_LEDGE) ? GR_CUSTOM_EDIT_PROPERTY_RIGHT_LEDGE : 0) |
        ((mask & GRCEM_TECHABLE) ? GR_CUSTOM_EDIT_PROPERTY_TECHABLE : 0) |
        ((mask & GRCEM_TRACTION) ? GR_CUSTOM_EDIT_PROPERTY_TRACTION : 0);
}

static void grCustomEditUIResolveNativeSurface(GrCustomEditUIItem* item)
{
    u16 mask = item->surface_overrides;
    bool mirrored = (item->scale_x < 0.0F) != (item->base_scale_x < 0.0F);
    if (!(mask & GRCEM_MATERIAL)) item->surface.material = item->base_surface.material;
    if (!(mask & GRCEM_TRACTION)) item->surface.traction_code = item->base_surface.traction_code;
    if (!(mask & GRCEM_DROP_THROUGH)) item->surface.drop_through = item->base_surface.drop_through;
    if (!(mask & GRCEM_TECHABLE)) item->surface.techable = item->base_surface.techable;
    if (!(mask & GRCEM_LEFT_LEDGE)) item->surface.left_ledge = mirrored ?
        item->base_surface.right_ledge : item->base_surface.left_ledge;
    if (!(mask & GRCEM_RIGHT_LEDGE)) item->surface.right_ledge = mirrored ?
        item->base_surface.left_ledge : item->base_surface.right_ledge;
}

static bool grCustomEditUIApplyItemWithVisibility(GrCustomEditUIItem* item,
                                                bool apply_visibility)
{
    static const GrCustomEditCollisionKinds no_kinds = { 0 };
    const GrCustomMetaComponent* component;
    bool transformed;
    bool surface_updated = false;
    bool visibility_updated = false;
    bool acquired = false;

    if (item == NULL || !item->present) {
        return false;
    }
    grCustomEditUIResolveNativeSurface(item);
    if (item->is_clone && item->deleted) {
        /* History retains identity and edits, not live collision resources. */
        grCustomEditUIReleaseCloneResources(item);
        return true;
    }
    component = grCustomMetaGetComponent(
        grCustomMetaGetActiveStagePackage(), item->component_index);
    if (component == NULL) {
        return false;
    }
    if (item->is_clone) {
        acquired = item->clone_slot == GR_CUSTOM_META_NO_INDEX;
        if (!grCustomEditUIAcquireCloneResources(item)) {
            return false;
        }
        transformed = grCustomMetaSetCloneGeometryStateWithKinds(
            item->clone_slot, item->x, item->y, item->rotation,
            item->scale_x, item->scale_y,
            item->motion_editable ? &item->motion : NULL, &item->shape,
            &item->collision_kinds);
        if (transformed) {
            surface_updated = component->collision_count == 0 ||
                grCustomMetaSetCloneSurfaceOverrides(
                item->clone_slot, &item->surface,
                grCustomEditUISurfaceRuntimeMask(item->surface_overrides));
        }
        if (surface_updated) {
            visibility_updated = (!apply_visibility && !acquired) ||
                grCustomMetaSetCloneHidden(
                    item->clone_slot, item->hidden || item->deleted);
        }
    } else {
        transformed = grCustomMetaSetComponentGeometryStateWithKinds(
            item->component_index, item->x, item->y, item->rotation,
            item->scale_x, item->scale_y,
            item->motion_editable ? &item->motion : NULL,
            item->deleted ? NULL : &item->shape,
            item->deleted ? &no_kinds : &item->collision_kinds);
        if (transformed) {
            surface_updated = component->collision_count == 0 ||
                grCustomMetaSetComponentSurfaceOverrides(
                item->component_index, &item->surface,
                grCustomEditUISurfaceRuntimeMask(item->surface_overrides));
        }
        if (surface_updated) {
            visibility_updated = !apply_visibility ||
                grCustomMetaSetComponentHidden(
                    item->component_index, item->hidden || item->deleted);
        }
    }
    if (acquired && !(transformed && surface_updated && visibility_updated)) {
        grCustomEditUIReleaseCloneResources(item);
    }
    return transformed && surface_updated && visibility_updated;
}

static bool grCustomEditUIApplyItem(GrCustomEditUIItem* item)
{
    /* Loads, initialization and recovery retain the complete repair path. */
    return grCustomEditUIApplyItemWithVisibility(item, true);
}

/* The canvas edits authored geometry. A paused mover may be far along its
 * route; align its visible/collision pose before presenting hit handles. The
 * transform API clears carry deltas and arms a teleport on the first resumed
 * motion update. Neither the route phase nor the gameplay clock is reset. */
static bool grCustomEditUIPrepareAuthoredPose(void)
{
    u16 i;
    if (!grCustomEditUIAuthoredPosePending) return true;
    for (i = 0; i < grCustomEditUIItemCount; ++i) {
        if (grCustomEditUIItems[i].present &&
            !grCustomEditUIApplyItem(&grCustomEditUIItems[i])) return false;
    }
    grCustomEditUIAuthoredPosePending = false;
    return true;
}

static void grCustomEditUICaptureSavedState(void)
{
    u16 i;

    for (i = 0; i < grCustomEditUIItemCount; i++) {
        GrCustomEditUIItem* item = &grCustomEditUIItems[i];

        item->saved_present = item->present;
        item->saved_hidden = item->hidden;
        item->saved_deleted = item->deleted;
        item->saved_x = item->x;
        item->saved_y = item->y;
        item->saved_rotation = item->rotation;
        item->saved_scale_x = item->scale_x;
        item->saved_scale_y = item->scale_y;
        item->saved_surface = item->surface;
        item->dirty = 0;
    }
    if (grCustomEditUIWorkspace->model_ready) {
        grCustomEditModelMarkSaved(&grCustomEditUIWorkspace->model);
    }
}

static bool grCustomEditUICreateCloneItem(
    u16 source_component_index, u32 component_id_hash,
    u32 prototype_stage_id_hash, u32 prototype_component_id_hash,
    u16 duplicate_ordinal, GrCustomEditUIItem** out_item)
{
    const GrCustomMetaHeader* package =
        grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component;
    GrCustomEditUIItem* item;

    if (out_item != NULL) {
        *out_item = NULL;
    }
    if (package == NULL ||
        grCustomEditUIItemCount >= GR_CUSTOM_EDIT_UI_MAX_ITEMS)
    {
        return false;
    }
    component = grCustomMetaGetComponent(package, source_component_index);
    if (component == NULL) {
        return false;
    }
    item = &grCustomEditUIItems[grCustomEditUIItemCount++];
    memset(item, 0, sizeof(*item));
    item->present = 1;
    item->is_clone = 1;
    item->is_base =
        grCustomLibraryIsBase(component);
    item->component_index = source_component_index;
    item->clone_slot = GR_CUSTOM_META_NO_INDEX;
    item->duplicate_ordinal = duplicate_ordinal;
    item->component_id_hash = component_id_hash;
    item->prototype_stage_id_hash = prototype_stage_id_hash;
    item->prototype_component_id_hash = prototype_component_id_hash;
    item->base_x = component->x;
    item->base_y = component->y;
    item->base_rotation = component->rotation;
    item->base_scale_x = component->scale_x;
    item->base_scale_y = component->scale_y;
    item->x = component->x;
    item->y = component->y;
    item->rotation = component->rotation;
    item->scale_x = component->scale_x;
    item->scale_y = component->scale_y;
    if (!grCustomMetaGetDefaultComponentShape(source_component_index, &item->shape) ||
        !grCustomMetaGetDefaultComponentCollisionKinds(source_component_index, &item->collision_kinds) ||
        !grCustomEditUIAcquireCloneResources(item) ||
        (component->collision_count != 0 && !grCustomMetaGetComponentDefaultSurface(
            source_component_index, &item->base_surface)))
    {
        grCustomEditUIReleaseCloneItem(item);
        grCustomEditUIItemCount--;
        memset(item, 0, sizeof(*item));
        return false;
    }
    item->surface = item->base_surface;
    item->motion_editable = grCustomMetaGetDefaultComponentMotion(source_component_index, &item->motion);
    if (out_item != NULL) {
        *out_item = item;
    }
    return true;
}

static bool grCustomEditUIRecordDeletesClone(
    const GrCustomEditOverride* record)
{
    return record->prototype_stage_id_hash != 0 &&
           (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_DELETED) != 0 &&
           (record->property_values & GR_CUSTOM_EDIT_PROPERTY_DELETED) != 0;
}

static bool grCustomEditUIValidateRecords(
    const GrCustomEditOverride* records, u16 count)
{
    GrCustomEditBaseIdentity active_base;
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    u16 clone_count = 0;
    u16 i;

    if ((records == NULL && count != 0) ||
        count > GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE)
    {
        return false;
    }
    active_base.stage_id_hash = grCustomEditUIActiveStageIdHash;
    active_base.package_version = grCustomEditUIActivePackageVersion;
    active_base.identity_version =
        GR_CUSTOM_EDIT_BASE_IDENTITY_VERSION;
    memcpy(active_base.package_sha1,
           (const void*) grCustomEditUIActivePackageSha1,
           GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE);
    for (i = 0; i < count; i++) {
        const GrCustomEditOverride* record = &records[i];
        const GrCustomMetaComponent* source;
        s32 source_component_index;

        if (!grCustomEditFormatRecordMatchesBase(
                record, &active_base))
        {
            grCustomEditUIBaseCompatibility =
                GR_CUSTOM_EDIT_UI_BASE_MISMATCH;
            return false;
        }
        if (record->property_mask == GR_CUSTOM_EDIT_PROPERTY_SPAWN ||
            record->property_mask == GR_CUSTOM_EDIT_PROPERTY_RESPAWN) {
            if (record->duplicate_ordinal >= grCustomMetaGetSpawnPointCount(
                    record->property_mask == GR_CUSTOM_EDIT_PROPERTY_RESPAWN))
                return false;
            continue;
        }
        if (record->property_mask == GR_CUSTOM_EDIT_PROPERTY_BLAST_BOUNDS) {
            continue;
        }
        if (record->prototype_stage_id_hash == 0) {
            if (grCustomEditUIFindBaseComponent(
                    record->component_id_hash) < 0)
            {
                return false;
            }
            continue;
        }
        if (grCustomEditUIRecordDeletesClone(record)) {
            continue;
        }
        if (grCustomEditUIFindBaseComponent(
                record->component_id_hash) >= 0)
        {
            return false;
        }
        source_component_index = grCustomEditUIFindSourceComponent(
            record->prototype_component_id_hash);
        if (source_component_index < 0 ||
            source_component_index >=
                GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS)
        {
            return false;
        }
        source = grCustomMetaGetComponent(package, source_component_index);
        if (source == NULL) {
            return false;
        }
        /* Applying the card first releases all current clones. Sources share
         * one pool, so neither current free slots nor per-source counts apply. */
        clone_count++;
        if (clone_count > grCustomMetaRuntimeCloneCapacity)
        {
            return false;
        }
    }
    grCustomEditUIBaseCompatibility =
        count == 0 ? GR_CUSTOM_EDIT_UI_BASE_NO_RECORDS
                   : GR_CUSTOM_EDIT_UI_BASE_MATCH;
    return true;
}

static bool grCustomEditUIApplyRecord(
    const GrCustomEditOverride* record)
{
    GrCustomEditUIItem* item;
    s32 source_component_index;

    if (record->property_mask == GR_CUSTOM_EDIT_PROPERTY_SPAWN ||
        record->property_mask == GR_CUSTOM_EDIT_PROPERTY_RESPAWN) {
        return grCustomMetaSetSpawnPoint(
            record->property_mask == GR_CUSTOM_EDIT_PROPERTY_RESPAWN,
            record->duplicate_ordinal, record->x, record->y);
    }
    if (record->property_mask == GR_CUSTOM_EDIT_PROPERTY_BLAST_BOUNDS) {
        GrCustomMetaBounds bounds;
        bounds.left = record->x;
        bounds.right = record->y;
        bounds.top = record->rotation;
        bounds.bottom = record->scale_x;
        grCustomEditUIWorkspace->bounds_dirty = 1;
        return grCustomMetaSetBlastBounds(&bounds);
    }
    if (record->prototype_stage_id_hash != 0) {
        if (grCustomEditUIRecordDeletesClone(record)) {
            return true;
        }
        source_component_index = grCustomEditUIFindSourceComponent(
            record->prototype_component_id_hash);
        if (source_component_index < 0 ||
            !grCustomEditUICreateCloneItem(
                source_component_index, record->component_id_hash,
                record->prototype_stage_id_hash,
                record->prototype_component_id_hash,
                record->duplicate_ordinal, &item))
        {
            return false;
        }
    } else {
        item = grCustomEditUIFindItemById(record->component_id_hash);
        if (item == NULL) {
            return false;
        }
    }

    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_MOTION) {
        GrCustomEditMotion defaults;
        if (!item->motion_editable || !grCustomMetaGetDefaultComponentMotion(
            item->component_index, &defaults) || (record->motion.type != 0 &&
            record->motion.type != defaults.type)) return false;
        item->motion = record->motion;
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_SHAPE) {
        item->shape = record->shape;
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_COLLISION_KINDS) {
        item->collision_kinds = record->collision_kinds;
    }
    grCustomEditUICaptureRecordBaseline(&item->record, record);
    item->has_record = 1;
    item->surface_overrides = grCustomEditUISurfaceMaskFromRecord(record->property_mask);
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_OWNER) {
        item->owner_base_hash = record->owner_component_id_hash;
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_IS_BASE) {
        const GrCustomMetaComponent* definition = grCustomMetaGetComponent(
            grCustomMetaGetActiveStagePackage(), item->component_index);
        item->is_base =
            (record->property_values & GR_CUSTOM_EDIT_PROPERTY_IS_BASE) != 0 ||
            (definition != NULL && grCustomLibraryCategory(definition->prototype_hash) == 3);
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_POSITION) {
        item->x = record->x;
        item->y = record->y;
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_ROTATION) {
        item->rotation = record->rotation;
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_SCALE) {
        item->scale_x = record->scale_x;
        item->scale_y = record->scale_y;
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_HIDDEN) {
        item->hidden =
            (record->property_values & GR_CUSTOM_EDIT_PROPERTY_HIDDEN) != 0;
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_DELETED) {
        item->deleted =
            (record->property_values & GR_CUSTOM_EDIT_PROPERTY_DELETED) != 0;
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_DROP_THROUGH) {
        item->surface.drop_through =
            (record->property_values &
             GR_CUSTOM_EDIT_PROPERTY_DROP_THROUGH) != 0;
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_LEFT_LEDGE) {
        item->surface.left_ledge =
            (record->property_values &
             GR_CUSTOM_EDIT_PROPERTY_LEFT_LEDGE) != 0;
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_RIGHT_LEDGE) {
        item->surface.right_ledge =
            (record->property_values &
             GR_CUSTOM_EDIT_PROPERTY_RIGHT_LEDGE) != 0;
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_TECHABLE) {
        item->surface.techable =
            (record->property_values &
             GR_CUSTOM_EDIT_PROPERTY_TECHABLE) != 0;
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_MATERIAL) {
        item->surface.material = record->material;
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_TRACTION) {
        item->surface.traction_code = record->traction_code;
    }
    return grCustomEditUIApplyItem(item);
}

static bool grCustomEditUIApplyRecordsTransactionally(
    const GrCustomEditOverride* records, u16 count)
{
    u16 i;

    grCustomEditUILoadedRecordCount = 0;
    if (!grCustomEditUIValidateRecords(records, count) ||
        !grCustomEditUIResetItemsToPackage())
    {
        grCustomEditUIResetItemsToPackage();
        return false;
    }
    for (i = 0; i < count; i++) {
        if (!grCustomEditUIApplyRecord(&records[i])) {
            grCustomEditUIResetItemsToPackage();
            return false;
        }
    }
    grCustomEditUILoadedRecordCount = count;
    grCustomEditUICaptureSavedState();
    return true;
}

static bool grCustomEditUILoadSavedStage(void)
{
    u16 count;
    if (grCustomTestLaunchIgnoresSavedEdits()) {
        grCustomEditUILoadedRecordCount = 0;
        grCustomEditUICaptureSavedState();
        return true;
    }
    count = grCustomEditCardCopyStage(
        grCustomEditUIActiveStageIdHash, grCustomEditUILoadRecords,
        GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE);

    if (!grCustomEditUIApplyRecordsTransactionally(
            grCustomEditUILoadRecords, count))
    {
        grCustomEditUIStatus =
            "SAVED EDITS DO NOT MATCH THIS STAGE - NOTHING APPLIED";
        return false;
    }
    return true;
}

static bool grCustomEditUIRecordWasLoaded(u32 component_id_hash)
{
    u16 i;

    for (i = 0; i < grCustomEditUILoadedRecordCount; i++) {
        if (grCustomEditUILoadRecords[i].component_id_hash ==
            component_id_hash)
        {
            return true;
        }
    }
    return false;
}

static bool grCustomEditUIRefreshLoadedCardBaseline(void)
{
    u16 count;
    u16 i;

    if (grCustomTestLaunchIgnoresSavedEdits()) return true;
    count = grCustomEditCardCopyStage(
        grCustomEditUIActiveStageIdHash, grCustomEditUISaveRecords,
        GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE);
    if (!grCustomEditUIValidateRecords(
            grCustomEditUISaveRecords, count))
    {
        return false;
    }
    for (i = 0; i < count; i++) {
        const GrCustomEditOverride* record =
            &grCustomEditUISaveRecords[i];

        if (record->property_mask != GR_CUSTOM_EDIT_PROPERTY_BLAST_BOUNDS &&
            record->property_mask != GR_CUSTOM_EDIT_PROPERTY_SPAWN &&
            record->property_mask != GR_CUSTOM_EDIT_PROPERTY_RESPAWN &&
            !grCustomEditUIRecordDeletesClone(record) &&
            grCustomEditUIFindItemById(record->component_id_hash) == NULL &&
            !grCustomEditUIRecordWasLoaded(record->component_id_hash))
        {
            return false;
        }
    }
    for (i = 0; i < grCustomEditUIItemCount; i++) {
        grCustomEditUIItems[i].has_record = 0;
        memset(&grCustomEditUIItems[i].record, 0,
               sizeof(grCustomEditUIItems[i].record));
    }
    for (i = 0; i < count; i++) {
        GrCustomEditUIItem* item;
        const GrCustomEditOverride* record =
            &grCustomEditUISaveRecords[i];

        if (record->property_mask == GR_CUSTOM_EDIT_PROPERTY_BLAST_BOUNDS ||
            record->property_mask == GR_CUSTOM_EDIT_PROPERTY_SPAWN ||
            record->property_mask == GR_CUSTOM_EDIT_PROPERTY_RESPAWN ||
            grCustomEditUIRecordDeletesClone(record)) {
            continue;
        }
        item = grCustomEditUIFindItemById(record->component_id_hash);
        if (item != NULL) {
            grCustomEditUICaptureRecordBaseline(&item->record, record);
            item->has_record = 1;
        }
    }
    for (i = 0; i < grCustomEditUIItemCount; i++) {
        GrCustomEditUIItem* item = &grCustomEditUIItems[i];

        if (!item->has_record &&
            grCustomEditUIRecordWasLoaded(item->component_id_hash))
        {
            item->dirty = 1;
        }
    }
    memcpy(grCustomEditUILoadRecords, grCustomEditUISaveRecords,
           count * sizeof(grCustomEditUILoadRecords[0]));
    grCustomEditUILoadedRecordCount = count;
    return true;
}

static void grCustomEditUIUseCurrentPackageAsCardBaseline(void)
{
    u16 i;

    memset(grCustomEditUILoadRecords, 0,
           sizeof(grCustomEditUILoadRecords));
    grCustomEditUILoadedRecordCount = 0;
    for (i = 0; i < grCustomEditUIItemCount; i++) {
        grCustomEditUIItems[i].has_record = 0;
        memset(&grCustomEditUIItems[i].record, 0,
               sizeof(grCustomEditUIItems[i].record));
    }
    grCustomEditUIBaseReplaceConfirmPending = 0;
    grCustomEditUIBaseReplacementCount++;
    grCustomEditUIBaseCompatibility =
        GR_CUSTOM_EDIT_UI_BASE_NO_RECORDS;
    grCustomEditUICardLoaded = true;
    grCustomEditUIRetryPreservesEdits = false;
    grCustomEditUIState = GR_CUSTOM_EDIT_UI_EDITING;
    grCustomEditUIStatus =
        "BASE PACKAGE CHANGED - START REPLACES OLD DERIVATIVE";
}

static void grCustomEditUIOfferCurrentPackageAsCardBaseline(void)
{
    grCustomEditUIBaseReplaceConfirmPending = 1;
    grCustomEditUICardLoaded = false;
    grCustomEditUIState = GR_CUSTOM_EDIT_UI_ERROR;
    grCustomEditUIStatus =
        "STALE BASE - A USES CURRENT BASE / B PLAYS CURRENT";
}

static bool grCustomEditUIRestoreSavedStage(void)
{
    u16 count = grCustomEditUILoadedRecordCount;

    if (!grCustomEditUIApplyRecordsTransactionally(
            grCustomEditUILoadRecords, count))
    {
        grCustomEditUIStatus =
            "SAVED EDITS COULD NOT BE RESTORED - PACKAGE RESET";
        return false;
    }
    return true;
}

static u32 grCustomEditUIHashWord(u32 hash, u32 value)
{
    s32 shift;

    for (shift = 24; shift >= 0; shift -= 8) {
        hash ^= (value >> shift) & 0xFFU;
        hash *= 16777619U;
    }
    return hash;
}

static u32 grCustomEditUIComputeRuntimeFingerprint(void)
{
    u32 hash = 2166136261U;
    u16 i;
    GrCustomMetaBounds bounds;
    u16 kind;

    hash = grCustomEditUIHashWord(
        hash, grCustomEditUIActiveStageIdHash);
    hash = grCustomEditUIHashWord(hash, grCustomEditUIItemCount);
    hash = grCustomEditUIHashWord(
        hash, grCustomMetaRuntimeActiveCloneCount);
    hash = grCustomEditUIHashWord(
        hash, grCustomMetaRuntimeMotionFrame);
    if (grCustomEditUIWorkspace == NULL) {
        return hash;
    }
    if (grCustomMetaGetBlastBounds(&bounds)) {
        u32 words[4];
        memcpy(words, &bounds, sizeof(words));
        for (i = 0; i < 4; i++) hash = grCustomEditUIHashWord(hash, words[i]);
    }
    for (kind = 0; kind < 2; kind++) {
        u16 point_count = grCustomMetaGetSpawnPointCount(kind != 0);
        hash = grCustomEditUIHashWord(hash, point_count);
        for (i = 0; i < point_count; i++) {
            GrCustomMetaSpawn point;
            u32 words[2];
            if (!grCustomMetaGetSpawnPoint(kind != 0, i, &point)) continue;
            memcpy(words, &point, sizeof(words));
            hash = grCustomEditUIHashWord(hash, words[0]);
            hash = grCustomEditUIHashWord(hash, words[1]);
        }
    }
    for (i = 0; i < grCustomEditUIItemCount; i++) {
        const GrCustomEditUIItem* item = &grCustomEditUIItems[i];
        union {
            f32 value;
            u32 bits;
        } number;

        hash = grCustomEditUIHashWord(hash, item->component_id_hash);
        hash = grCustomEditUIHashWord(hash, item->owner_base_hash);
        hash = grCustomEditUIHashWord(hash, item->is_base);
        hash = grCustomEditUIHashWord(hash, item->surface_overrides);
        hash = grCustomEditUIHashWord(hash,
            grCustomEditFormatCrc32(&item->collision_kinds, sizeof(item->collision_kinds)));
        hash = grCustomEditUIHashWord(hash,
            grCustomEditFormatCrc32(&item->shape, sizeof(item->shape)));
        {
            u32 motion_words[10];
            u16 motion_word;
            memcpy(motion_words, &item->motion, sizeof(item->motion));
            for (motion_word = 0; motion_word < 10; ++motion_word)
                hash = grCustomEditUIHashWord(hash, motion_words[motion_word]);
        }
        hash = grCustomEditUIHashWord(
            hash, item->prototype_stage_id_hash);
        hash = grCustomEditUIHashWord(
            hash, item->prototype_component_id_hash);
        hash = grCustomEditUIHashWord(
            hash, ((u32) item->present << 24) |
                      ((u32) item->is_clone << 16) |
                      ((u32) item->hidden << 8) |
                      item->deleted);
        hash = grCustomEditUIHashWord(
            hash, ((u32) item->component_index << 16) |
                      item->clone_slot);
        hash = grCustomEditUIHashWord(
            hash, item->duplicate_ordinal);
        number.value = item->x;
        hash = grCustomEditUIHashWord(hash, number.bits);
        number.value = item->y;
        hash = grCustomEditUIHashWord(hash, number.bits);
        number.value = item->rotation;
        hash = grCustomEditUIHashWord(hash, number.bits);
        number.value = item->scale_x;
        hash = grCustomEditUIHashWord(hash, number.bits);
        number.value = item->scale_y;
        hash = grCustomEditUIHashWord(hash, number.bits);
        hash = grCustomEditUIHashWord(
            hash, ((u32) item->surface.material << 16) |
                      item->surface.traction_code);
        hash = grCustomEditUIHashWord(
            hash, ((u32) item->surface.drop_through << 24) |
                      ((u32) item->surface.left_ledge << 16) |
                      ((u32) item->surface.right_ledge << 8) |
                      item->surface.techable);
    }
    return hash;
}

static bool grCustomEditUIVerifyReentryPreserved(void)
{
    if (grCustomEditUIEntrySource !=
        GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_GAMEPLAY)
    {
        return true;
    }
    grCustomEditUIRuntimeFingerprint =
        grCustomEditUIComputeRuntimeFingerprint();
    if (grCustomEditUIRuntimeFingerprint !=
        grCustomEditUIReentryExpectedFingerprint)
    {
        grCustomEditUIReentryPreserved =
            GR_CUSTOM_EDIT_UI_REENTRY_MISMATCH;
        return false;
    }
    grCustomEditUIReentryPreserved =
        GR_CUSTOM_EDIT_UI_REENTRY_MATCH;
    return true;
}

static u32 grCustomEditUIMakeCloneId(u32 source_id, u16 ordinal)
{
    u32 hash = 2166136261U;

    hash = grCustomEditUIHashWord(hash, grCustomEditUIActiveStageIdHash);
    hash = grCustomEditUIHashWord(hash, source_id);
    hash = grCustomEditUIHashWord(hash, ordinal);
    return hash == 0 ? 1 : hash;
}

static u16 grCustomEditUINextDuplicateOrdinal(u32 source_id)
{
    u16 next = 1;
    u16 i;

    for (i = 0; i < grCustomEditUIItemCount; i++) {
        GrCustomEditUIItem* item = &grCustomEditUIItems[i];

        if (item->is_clone &&
            item->prototype_component_id_hash == source_id &&
            item->duplicate_ordinal >= next)
        {
            next = item->duplicate_ordinal + 1;
        }
    }
    return next;
}

static void grCustomEditUIDuplicateSelected(void)
{
    GrCustomEditUIItem* source;
    GrCustomEditUIItem* clone;
    const GrCustomMetaHeader* package =
        grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* source_component;
    u32 source_id;
    u16 source_index;
    u16 ordinal;
    u32 clone_id;

    if (grCustomEditUISelectedItem >= grCustomEditUIItemCount) {
        return;
    }
    source = &grCustomEditUIItems[grCustomEditUISelectedItem];
    source_index = source->component_index;
    source_component =
        grCustomMetaGetComponent(package, source_index);
    if (source_component == NULL) {
        return;
    }
    source_id = source_component->prototype_hash != 0
                    ? source_component->prototype_hash
                    : source_component->id_hash;
    ordinal = grCustomEditUINextDuplicateOrdinal(source_id);
    clone_id = grCustomEditUIMakeCloneId(source_id, ordinal);
    while (grCustomEditUIFindItemById(clone_id) != NULL) {
        ordinal++;
        clone_id = grCustomEditUIMakeCloneId(source_id, ordinal);
    }
    if (!grCustomEditUICreateCloneItem(
            source_index, clone_id, grCustomEditUIPackageStageIdHash,
            source_id, ordinal, &clone))
    {
        grCustomEditUIStatus = "NO VISUAL / COLLISION DUPLICATE SLOT AVAILABLE";
        lbAudioAx_80024030(0);
        return;
    }
    clone->x = source->x + 5.0F;
    clone->y = source->y;
    clone->rotation = source->rotation;
    clone->scale_x = source->scale_x;
    clone->scale_y = source->scale_y;
    clone->shape = source->shape;
    clone->collision_kinds = source->collision_kinds;
    clone->motion = source->motion;
    clone->surface = source->surface;
    clone->surface_overrides = source->surface_overrides;
    clone->is_base = source->is_base;
    clone->owner_base_hash = source->owner_base_hash;
    clone->dirty = 1;
    if (!grCustomEditUIApplyItem(clone)) {
        grCustomEditUIReleaseCloneItem(clone);
        grCustomEditUIItemCount--;
        memset(clone, 0, sizeof(*clone));
        grCustomEditUIStatus =
            "DUPLICATE COULD NOT APPLY VISUAL / COLLISION STATE";
        lbAudioAx_80024030(0);
        return;
    }
    grCustomEditUISelectedItem = grCustomEditUIItemCount - 1;
    grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_DUPLICATE;
    grCustomEditUIStatus = "DUPLICATED VISUAL AND COLLISION AS ONE COMPONENT";
    lbAudioAx_80024030(1);
}

static void grCustomEditUIEnterPicker(void)
{
    if (grCustomEditUIPickerCount == 0) {
        grCustomEditUIStatus = "NO PORTABLE PARTS AVAILABLE";
        lbAudioAx_80024030(0);
        return;
    }
    grCustomEditUIMode = GR_CUSTOM_EDIT_UI_MODE_PICKER;
    grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_PICKER;
    if (grCustomEditUIShowPickerPreview()) {
        grCustomEditUIStatus = "CHOOSE THE VISIBLE PART - A ADDS IT";
    } else {
        grCustomEditUIStatus = "PART PREVIEW COULD NOT BE DISPLAYED";
    }
    lbAudioAx_80024030(1);
}

static void grCustomEditUICyclePicker(s32 direction)
{
    s32 next;

    if (grCustomEditUIPickerCount == 0) {
        return;
    }
    next = (s32) grCustomEditUIPickerIndex + direction;
    if (next < 0) {
        next = grCustomEditUIPickerCount - 1;
    } else if (next >= grCustomEditUIPickerCount) {
        next = 0;
    }
    grCustomEditUIPickerIndex = next;
    grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_PICKER;
    if (grCustomEditUIShowPickerPreview()) {
        grCustomEditUIStatus = "CHOOSE THE VISIBLE PART - A ADDS IT";
        lbAudioAx_80024030(1);
    } else {
        grCustomEditUIStatus = "PART PREVIEW COULD NOT BE DISPLAYED";
        lbAudioAx_80024030(0);
    }
}

static void grCustomEditUIAddPickerPart(void)
{
    const GrCustomMetaHeader* package =
        grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* source_component =
        grCustomEditUIGetPickerComponent();
    GrCustomEditUIItem* clone;
    u32 source_id;
    u32 clone_id;
    u16 source_index;
    u16 ordinal;

    if (package == NULL || source_component == NULL ||
        grCustomEditUIPickerIndex >= grCustomEditUIPickerCount)
    {
        grCustomEditUIStatus = "PART IS NOT AVAILABLE";
        lbAudioAx_80024030(0);
        return;
    }
    source_index =
        grCustomEditUIPaletteComponents[grCustomEditUIPickerIndex];
    source_id = source_component->prototype_hash != 0
                    ? source_component->prototype_hash
                    : source_component->id_hash;
    ordinal = grCustomEditUINextDuplicateOrdinal(source_id);
    clone_id = grCustomEditUIMakeCloneId(source_id, ordinal);
    while (grCustomEditUIFindItemById(clone_id) != NULL) {
        ordinal++;
        clone_id = grCustomEditUIMakeCloneId(source_id, ordinal);
    }
    if (!grCustomEditUICreateCloneItem(
            source_index, clone_id, grCustomEditUIPackageStageIdHash,
            source_id, ordinal, &clone))
    {
        grCustomEditUIStatus = "NO FREE SLOT FOR THIS PART";
        lbAudioAx_80024030(0);
        return;
    }
    clone->x = cm_80453004.free_int_pos.x;
    clone->y = cm_80453004.free_int_pos.y;
    clone->dirty = 1;
    if (!grCustomEditUIApplyItem(clone)) {
        grCustomEditUIReleaseCloneItem(clone);
        grCustomEditUIItemCount--;
        memset(clone, 0, sizeof(*clone));
        grCustomEditUIStatus = "PART COULD NOT APPLY VISUAL AND COLLISION";
        lbAudioAx_80024030(0);
        return;
    }
    grCustomEditUISelectedItem = grCustomEditUIItemCount - 1;
    grCustomEditUIHidePickerPreview();
    grCustomEditUIMode = GR_CUSTOM_EDIT_UI_MODE_TRANSFORM;
    grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_ADD_PART;
    grCustomEditUIStatus = "PART ADDED - VISUAL AND COLLISION LOCKED";
    lbAudioAx_80024030(1);
}

static void grCustomEditUIDeleteSelectedClone(void)
{
    u16 selected = grCustomEditUISelectedItem;

    if (selected >= grCustomEditUIItemCount ||
        !grCustomEditUIItems[selected].is_clone)
    {
        return;
    }
    grCustomEditUIReleaseCloneItem(&grCustomEditUIItems[selected]);
    if (selected + 1 < grCustomEditUIItemCount) {
        memmove(
            &grCustomEditUIItems[selected],
            &grCustomEditUIItems[selected + 1],
            (grCustomEditUIItemCount - selected - 1) *
                sizeof(grCustomEditUIItems[0]));
    }
    grCustomEditUIItemCount--;
    memset(
        &grCustomEditUIItems[grCustomEditUIItemCount], 0,
        sizeof(grCustomEditUIItems[0]));
    if (grCustomEditUIItemCount == 0) {
        grCustomEditUISelectedItem = GR_CUSTOM_EDIT_UI_NO_SELECTION;
    } else if (selected >= grCustomEditUIItemCount) {
        grCustomEditUISelectedItem = grCustomEditUIItemCount - 1;
    } else {
        grCustomEditUISelectedItem = selected;
    }
    grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_DELETE;
    grCustomEditUIStatus = "DUPLICATE DELETED - SLOT RECLAIMED";
    lbAudioAx_80024030(1);
}

static u16 grCustomEditUIBuildSaveRecords(void)
{
    u16 count = 0;
    u16 i;
    u16 kind;

    for (i = 0; i < grCustomEditUIItemCount; i++) {
        GrCustomEditUIItem* item = &grCustomEditUIItems[i];
        GrCustomEditOverride* record;
        GrCustomEditCollisionKinds default_kinds;

        if (!item->present || (item->is_clone && item->deleted) ||
            (!item->is_clone && !item->dirty &&
                               !item->has_record))
        {
            continue;
        }
        if (count >= GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE) {
            return GR_CUSTOM_META_NO_INDEX;
        }
        record = &grCustomEditUISaveRecords[count++];
        if (item->has_record) {
            grCustomEditUIRestoreRecordBaseline(record, &item->record);
        } else {
            memset(record, 0, sizeof(*record));
        }
        record->stage_id_hash = grCustomEditUIActiveStageIdHash;
        record->base_package_version =
            grCustomEditUIActivePackageVersion;
        record->base_identity_version =
            GR_CUSTOM_EDIT_BASE_IDENTITY_VERSION;
        memcpy(record->base_package_sha1,
               (const void*) grCustomEditUIActivePackageSha1,
               GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE);
        record->component_id_hash = item->component_id_hash;
        record->prototype_stage_id_hash =
            item->is_clone ? item->prototype_stage_id_hash : 0;
        record->prototype_component_id_hash =
            item->is_clone ? item->prototype_component_id_hash : 0;
        record->duplicate_ordinal =
            item->is_clone ? item->duplicate_ordinal : 0;
        record->property_mask |= GR_CUSTOM_EDIT_UI_EDITED_PROPERTIES;
        record->property_mask &= ~GR_CUSTOM_EDIT_UI_SURFACE_PROPERTIES;
        record->property_mask |= grCustomEditUISurfaceMaskToRecord(item->surface_overrides);
        record->property_mask |= GR_CUSTOM_EDIT_PROPERTY_OWNER |
                                 GR_CUSTOM_EDIT_PROPERTY_IS_BASE;
        /* Bases own themselves in the interaction model only. */
        record->owner_component_id_hash =
            item->is_base || item->owner_base_hash == item->component_id_hash
                ? 0 : item->owner_base_hash;
        record->property_values &=
            ~(GR_CUSTOM_EDIT_PROPERTY_HIDDEN |
              GR_CUSTOM_EDIT_PROPERTY_DELETED |
              GR_CUSTOM_EDIT_PROPERTY_DROP_THROUGH |
              GR_CUSTOM_EDIT_PROPERTY_LEFT_LEDGE |
              GR_CUSTOM_EDIT_PROPERTY_RIGHT_LEDGE |
              GR_CUSTOM_EDIT_PROPERTY_TECHABLE |
              GR_CUSTOM_EDIT_PROPERTY_IS_BASE);
        if (item->is_base) {
            record->property_values |= GR_CUSTOM_EDIT_PROPERTY_IS_BASE;
        }
        if (item->hidden) {
            record->property_values |= GR_CUSTOM_EDIT_PROPERTY_HIDDEN;
        }
        if (item->deleted) {
            record->property_values |= GR_CUSTOM_EDIT_PROPERTY_DELETED;
        }
        if (item->surface.drop_through) {
            record->property_values |=
                GR_CUSTOM_EDIT_PROPERTY_DROP_THROUGH;
        }
        if (item->surface.left_ledge) {
            record->property_values |=
                GR_CUSTOM_EDIT_PROPERTY_LEFT_LEDGE;
        }
        if (item->surface.right_ledge) {
            record->property_values |=
                GR_CUSTOM_EDIT_PROPERTY_RIGHT_LEDGE;
        }
        if (item->surface.techable) {
            record->property_values |=
                GR_CUSTOM_EDIT_PROPERTY_TECHABLE;
        }
        record->property_values &= record->property_mask;
        if (item->motion_editable) {
            record->property_mask |= GR_CUSTOM_EDIT_PROPERTY_MOTION;
            record->motion = item->motion;
        }
        record->property_mask |= GR_CUSTOM_EDIT_PROPERTY_SHAPE;
        record->shape = item->shape;
        if (!grCustomMetaGetDefaultComponentCollisionKinds(item->component_index, &default_kinds))
            return GR_CUSTOM_META_NO_INDEX;
        if (item->collision_kinds.count != 0 || default_kinds.count != 0 ||
            (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_COLLISION_KINDS)) {
            record->property_mask |= GR_CUSTOM_EDIT_PROPERTY_COLLISION_KINDS;
            record->collision_kinds = item->collision_kinds;
        }
        record->x = item->x;
        record->y = item->y;
        record->rotation = item->rotation;
        record->scale_x = item->scale_x;
        record->scale_y = item->scale_y;
        record->material = (item->surface_overrides & GRCEM_MATERIAL) ?
            item->surface.material : 0;
        record->traction_code = (item->surface_overrides & GRCEM_TRACTION) ?
            item->surface.traction_code : 0;
    }
    if (grCustomEditUIWorkspace->bounds_dirty) {
        GrCustomMetaBounds bounds;
        GrCustomEditOverride* record;
        if (count >= GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE) {
            return GR_CUSTOM_META_NO_INDEX;
        }
        record = &grCustomEditUISaveRecords[count];
        if (grCustomMetaGetBlastBounds(&bounds)) {
            memset(record, 0, sizeof(*record));
            record->stage_id_hash = grCustomEditUIActiveStageIdHash;
            record->base_package_version = grCustomEditUIActivePackageVersion;
            record->base_identity_version = GR_CUSTOM_EDIT_BASE_IDENTITY_VERSION;
            memcpy(record->base_package_sha1,
                (const void*) grCustomEditUIActivePackageSha1,
                GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE);
            record->property_mask = GR_CUSTOM_EDIT_PROPERTY_BLAST_BOUNDS;
            record->x = bounds.left;
            record->y = bounds.right;
            record->rotation = bounds.top;
            record->scale_x = bounds.bottom;
            count++;
        }
    }
    for (kind = 0; kind < 2; kind++) {
        for (i = 0; i < grCustomMetaGetSpawnPointCount(kind != 0); i++) {
            GrCustomMetaSpawn point, original;
            GrCustomEditOverride* record;
            if (!grCustomMetaGetSpawnPoint(kind != 0, i, &point) ||
                !grCustomMetaGetDefaultSpawnPoint(kind != 0, i, &original))
                return GR_CUSTOM_META_NO_INDEX;
            if (point.x == original.x && point.y == original.y) continue;
            if (count >= GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE)
                return GR_CUSTOM_META_NO_INDEX;
            record = &grCustomEditUISaveRecords[count++];
            memset(record, 0, sizeof(*record));
            record->stage_id_hash = grCustomEditUIActiveStageIdHash;
            record->base_package_version = grCustomEditUIActivePackageVersion;
            record->base_identity_version = GR_CUSTOM_EDIT_BASE_IDENTITY_VERSION;
            memcpy(record->base_package_sha1,
                (const void*) grCustomEditUIActivePackageSha1,
                GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE);
            record->property_mask = kind ? GR_CUSTOM_EDIT_PROPERTY_RESPAWN :
                                          GR_CUSTOM_EDIT_PROPERTY_SPAWN;
            record->duplicate_ordinal = i;
            record->x = point.x;
            record->y = point.y;
        }
    }
    return count;
}

static void grCustomEditUIFinishResumeGameplay(void)
{
    grCustomEditUICloseOverlay();
    grCustomEditUISessionRetained =
        grCustomEditUIWorkspace != NULL ? 1 : 0;
    gmVs_ApplyCustomInitialSpawnPoints();
    grCustomEditUIReleaseGameplayPause();
    grCustomCameraInvalidateFit();
    grCustomCameraApplyGameplayMode();
    grCustomEditUIState = GR_CUSTOM_EDIT_UI_PLAYING;
}

static void grCustomEditUIResumeGameplay(void)
{
    if (!grCustomEditCardShutdown()) {
        grCustomEditUIState = GR_CUSTOM_EDIT_UI_SHUTTING_DOWN_CARD;
        grCustomEditUIStatus = "FINISHING MEMORY CARD OPERATION...";
        grCustomEditUIUpdateOverlay();
        return;
    }
    grCustomEditUIFinishResumeGameplay();
}

static void grCustomEditUIDiscardAndPlay(void)
{
    bool restored;

    grCustomEditUIConsumeGameplayInput(
        grCustomEditUIControllerPort);
    restored = grCustomEditUIRestoreSavedStage();
    grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_DISCARD;
    grCustomEditUIDiscardPending = true;
    grCustomEditUIStatus =
        restored ? "CHANGES DISCARDED - RELEASE B TO PLAY"
                 : "SAVED STATE INVALID - PACKAGE RESET - RELEASE B";
}

static void grCustomEditUIPlayWithoutSaving(void)
{
    grCustomEditUIConsumeGameplayInput(
        grCustomEditUIControllerPort);
    grCustomEditUILastAction =
        GR_CUSTOM_EDIT_UI_ACTION_PLAY_WITHOUT_SAVE;
    grCustomEditUIDiscardPending = true;
    grCustomEditUIStatus = grCustomTestLaunchIsActive()
        ? "PLAY TEST - TEMPORARY EDITS"
        : "PLAYING CURRENT STAGE WITHOUT SAVE - RELEASE B";
}

static void grCustomEditUIBeginSaveAndPlay(void)
{
    u16 count;

    if (!grCustomTestLaunchCanWriteStage()) {
        grCustomEditUIPlayWithoutSaving();
        return;
    }
    if (!grCustomEditUICardLoaded) {
        grCustomEditUIStatus = "NO LOADED MEMORY CARD - B DISCARDS";
        lbAudioAx_80024030(0);
        return;
    }
    count = grCustomEditUIBuildSaveRecords();
    if (count == GR_CUSTOM_META_NO_INDEX) {
        /* Keep the entire working stage; never submit a truncated card bank. */
        grCustomEditUIModelError = GRCEM_CAPACITY;
        grCustomEditUIStatus = "TOO MANY EDITS TO SAVE - DELETE PIECES OR UNDO";
        lbAudioAx_80024030(0);
        return;
    }
    grCustomEditUILoadFavorites();
    if (!grCustomEditCardBeginSaveStageAndFavorites(
            GR_CUSTOM_EDIT_UI_CARD_CHANNEL,
            grCustomEditUIActiveStageIdHash, grCustomEditUISaveRecords,
            count, grCustomEditUIWorkspace->favorite_keys,
            grCustomEditUIWorkspace->favorite_count))
    {
        grCustomEditUILastCardResult =
            grCustomEditCardGetResult();
        grCustomEditUIStatus =
            "SAVE FAILED - A RELOADS CARD / B PLAYS WITHOUT SAVE";
        grCustomEditUICardLoaded = false;
        grCustomEditUIRetryPreservesEdits = true;
        grCustomEditUIEraseConfirmPending = false;
        grCustomEditUIState = GR_CUSTOM_EDIT_UI_ERROR;
        lbAudioAx_80024030(0);
        return;
    }
    grCustomEditUIState = GR_CUSTOM_EDIT_UI_SAVING_CARD;
    grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_SAVE_AND_PLAY;
    grCustomEditUIStatus = "SAVING STAGE TO MEMORY CARD...";
    lbAudioAx_80024030(1);
}

static bool grCustomEditUIApplyStageReset(void)
{
    if (!grCustomEditUIResetItemsToPackage()) {
        return false;
    }
    memset(grCustomEditUILoadRecords, 0,
           sizeof(grCustomEditUILoadRecords));
    grCustomEditUILoadedRecordCount = 0;
    grCustomEditUICaptureSavedState();
    grCustomEditUIBaseCompatibility =
        GR_CUSTOM_EDIT_UI_BASE_NO_RECORDS;
    grCustomEditUIRetryPreservesEdits = false;
    return true;
}

static void grCustomEditUIBeginStageReset(void)
{
    u16 persisted_count;

    grCustomEditUIResetConfirmPending = 0;
    if (!grCustomTestLaunchCanWriteStage()) {
        grCustomEditUIStatus = "TEST STAGE - SAVED STAGE CANNOT BE RESET";
        lbAudioAx_80024030(0);
        return;
    }
    grCustomEditUILastAction =
        GR_CUSTOM_EDIT_UI_ACTION_RESET_STAGE;
    if (!grCustomEditUICardLoaded) {
        grCustomEditUIStatus =
            "NO LOADED MEMORY CARD - STAGE UNCHANGED";
        lbAudioAx_80024030(0);
        return;
    }
    persisted_count = grCustomEditCardCopyStage(
        grCustomEditUIActiveStageIdHash, NULL, 0);
    if (persisted_count == 0) {
        if (grCustomEditUIApplyStageReset()) {
            grCustomEditUIStageResetCount++;
            grCustomEditUIStatus =
                "STAGE RESET TO PACKAGE - NOTHING WAS SAVED";
            lbAudioAx_80024030(1);
        } else {
            grCustomEditUIStatus =
                "PACKAGE RESET FAILED - STAGE UNCHANGED";
            lbAudioAx_80024030(0);
        }
        return;
    }
    if (!grCustomEditCardBeginDeleteStage(
            GR_CUSTOM_EDIT_UI_CARD_CHANNEL,
            grCustomEditUIActiveStageIdHash))
    {
        grCustomEditUILastCardResult =
            grCustomEditCardGetResult();
        grCustomEditUICardLoaded = false;
        grCustomEditUIRetryPreservesEdits = true;
        grCustomEditUIState = GR_CUSTOM_EDIT_UI_ERROR;
        grCustomEditUIStatus =
            "RESET FAILED - A RELOADS CARD / B PLAYS CURRENT";
        lbAudioAx_80024030(0);
        return;
    }
    grCustomEditUIState = GR_CUSTOM_EDIT_UI_RESETTING_STAGE;
    grCustomEditUIStatus =
        "RESETTING THIS STAGE ON MEMORY CARD...";
    lbAudioAx_80024030(1);
}

static void grCustomEditUIBeginCardRecovery(void)
{
    grCustomEditUIEraseConfirmPending = false;
    if (!grCustomTestLaunchCanWriteStage()) {
        grCustomEditUIStatus = "TEST STAGE - MEMORY CARD CANNOT BE ERASED";
        lbAudioAx_80024030(0);
        return;
    }
    if (!grCustomEditCardBeginEraseAll(
            GR_CUSTOM_EDIT_UI_CARD_CHANNEL))
    {
        grCustomEditUILastCardResult =
            grCustomEditCardGetResult();
        grCustomEditUIStatus = grCustomEditUICardResultName(
            grCustomEditCardGetResult());
        lbAudioAx_80024030(0);
        return;
    }
    grCustomEditUIState = GR_CUSTOM_EDIT_UI_RECOVERING_CARD;
    grCustomEditUILastAction =
        GR_CUSTOM_EDIT_UI_ACTION_RECOVER_CARD;
    grCustomEditUIStatus =
        "REINITIALIZING STAGE BUILDER MEMORY CARD FILE...";
    lbAudioAx_80024030(1);
}

static void grCustomEditUIBeginCardReload(void)
{
    grCustomEditUIEraseConfirmPending = false;
    grCustomEditUIBaseReplaceConfirmPending = 0;
    grCustomEditUIResetConfirmPending = 0;
    if (grCustomEditUIRetryPreservesEdits &&
        grCustomEditUIEntrySource == GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_GAMEPLAY)
    {
        /* A retry protects the current edits, including changes made since
         * gameplay reentry. The original reentry check stays independent. */
        grCustomEditUIRuntimeFingerprint =
            grCustomEditUIComputeRuntimeFingerprint();
        grCustomEditUIReentryExpectedFingerprint =
            grCustomEditUIRuntimeFingerprint;
        grCustomEditUIReentryPreserved = GR_CUSTOM_EDIT_UI_REENTRY_UNCHECKED;
    }
    if (!grCustomEditCardInit() ||
        !grCustomEditCardBeginLoad(GR_CUSTOM_EDIT_UI_CARD_CHANNEL))
    {
        grCustomEditUILastCardResult =
            grCustomEditCardGetResult();
        grCustomEditUIStatus = grCustomEditUICardResultName(
            grCustomEditCardGetResult());
        grCustomEditUIState = GR_CUSTOM_EDIT_UI_ERROR;
        lbAudioAx_80024030(0);
        return;
    }
    grCustomEditUIState = GR_CUSTOM_EDIT_UI_LOADING_CARD;
    grCustomEditUIStatus = grCustomEditUIRetryPreservesEdits
                               ? "RELOADING MEMORY CARD BEFORE RETRY..."
                               : "RETRYING SAVED STAGE LOAD...";
    lbAudioAx_80024030(1);
}

static void grCustomEditUISelect(s32 direction)
{
    s32 selected;

    if (grCustomEditUIItemCount == 0) {
        return;
    }
    selected = grCustomEditUISelectedItem;
    if (selected < 0 || selected >= grCustomEditUIItemCount) {
        selected = 0;
    } else {
        selected += direction;
        if (selected < 0) {
            selected = grCustomEditUIItemCount - 1;
        } else if (selected >= grCustomEditUIItemCount) {
            selected = 0;
        }
    }
    grCustomEditUISelectedItem = selected;
    grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_SELECT;
    grCustomEditUIStatus = "SELECTED LOCKED VISUAL + COLLISION COMPONENT";
    lbAudioAx_80024030(2);
}

static void grCustomEditUISelectSurfaceProperty(s32 direction)
{
    s32 property = grCustomEditUISurfaceProperty + direction;

    if (property < 0) {
        property = GR_CUSTOM_EDIT_UI_SURFACE_COUNT - 1;
    } else if (property >= GR_CUSTOM_EDIT_UI_SURFACE_COUNT) {
        property = 0;
    }
    grCustomEditUISurfaceProperty = property;
    grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_SELECT;
    grCustomEditUIStatus =
        grCustomEditUISurfacePropertyName(property);
    lbAudioAx_80024030(2);
}

static void grCustomEditUIAdjustSurface(s32 direction)
{
    GrCustomEditUIItem* item;
    GrCustomMetaSurfaceState previous;
    u16 previous_overrides;

    if (grCustomEditUISelectedItem >= grCustomEditUIItemCount ||
        direction == 0)
    {
        return;
    }
    item = &grCustomEditUIItems[grCustomEditUISelectedItem];
    previous = item->surface;
    previous_overrides = item->surface_overrides;
    switch (grCustomEditUISurfaceProperty) {
    case GR_CUSTOM_EDIT_UI_SURFACE_DROP_THROUGH:
        item->surface_overrides |= GRCEM_DROP_THROUGH;
        item->surface.drop_through =
            !item->surface.drop_through;
        break;
    case GR_CUSTOM_EDIT_UI_SURFACE_LEFT_LEDGE:
        item->surface_overrides |= GRCEM_LEFT_LEDGE;
        item->surface.left_ledge =
            !item->surface.left_ledge;
        break;
    case GR_CUSTOM_EDIT_UI_SURFACE_RIGHT_LEDGE:
        item->surface_overrides |= GRCEM_RIGHT_LEDGE;
        item->surface.right_ledge =
            !item->surface.right_ledge;
        break;
    case GR_CUSTOM_EDIT_UI_SURFACE_TECHABLE:
        item->surface_overrides |= GRCEM_TECHABLE;
        item->surface.techable = !item->surface.techable;
        break;
    case GR_CUSTOM_EDIT_UI_SURFACE_MATERIAL:
        item->surface_overrides |= GRCEM_MATERIAL;
        if (direction < 0) {
            item->surface.material =
                item->surface.material == 0
                    ? GR_CUSTOM_META_MATERIAL_MAX
                    : item->surface.material - 1;
        } else {
            item->surface.material =
                item->surface.material >= GR_CUSTOM_META_MATERIAL_MAX
                    ? 0
                    : item->surface.material + 1;
        }
        break;
    case GR_CUSTOM_EDIT_UI_SURFACE_TRACTION:
        item->surface_overrides |= GRCEM_TRACTION;
        if (direction < 0) {
            item->surface.traction_code =
                item->surface.traction_code == 0
                    ? GR_CUSTOM_META_TRACTION_CODE_MAX
                    : item->surface.traction_code - 1;
        } else {
            item->surface.traction_code =
                item->surface.traction_code >=
                        GR_CUSTOM_META_TRACTION_CODE_MAX
                    ? 0
                    : item->surface.traction_code + 1;
        }
        break;
    default:
        return;
    }

    if (!grCustomEditUIApplyItem(item)) {
        item->surface = previous;
        item->surface_overrides = previous_overrides;
        grCustomEditUIApplyItem(item);
        grCustomEditUIStatus =
            "SURFACE CHANGE COULD NOT BE APPLIED";
        lbAudioAx_80024030(0);
        return;
    }
    item->dirty = 1;
    grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_SURFACE;
    grCustomEditUIStatus =
        "SURFACE FLAGS APPLIED TO VISUAL / COLLISION COMPONENT";
    lbAudioAx_80024030(1);
}

static void grCustomEditUIConsumeGameplayInput(s8 port)
{
    if (port < 0 || port >= PAD_MAX_CONTROLLERS) {
        return;
    }
    HSD_PadCopyStatus[port].button = 0;
    HSD_PadCopyStatus[port].trigger = 0;
    HSD_PadCopyStatus[port].repeat = 0;
    HSD_PadCopyStatus[port].stickX = 0;
    HSD_PadCopyStatus[port].stickY = 0;
    HSD_PadCopyStatus[port].subStickX = 0;
    HSD_PadCopyStatus[port].subStickY = 0;
    HSD_PadCopyStatus[port].nml_stickX = 0.0F;
    HSD_PadCopyStatus[port].nml_stickY = 0.0F;
    HSD_PadCopyStatus[port].nml_subStickX = 0.0F;
    HSD_PadCopyStatus[port].nml_subStickY = 0.0F;
    HSD_PadGameStatus[port] = HSD_PadCopyStatus[port];
}

static void grCustomEditUIConsumeAllGameplayInput(void)
{
    s8 port;

    for (port = 0; port < PAD_MAX_CONTROLLERS; port++) {
        grCustomEditUIConsumeGameplayInput(port);
    }
}

static bool grCustomEditUIIsLeaveMatchStartCombo(u32 button)
{
    return (button & GR_CUSTOM_EDIT_UI_LEAVE_MATCH_START_COMBO) ==
           GR_CUSTOM_EDIT_UI_LEAVE_MATCH_START_COMBO;
}

static bool grCustomEditUICameraChordHeld(
    HSD_PadStatus* pad, u32 held)
{
    bool left_held =
        (held & HSD_PAD_L) != 0 ||
        pad->nml_analogL >=
            GR_CUSTOM_EDIT_UI_CAMERA_TRIGGER_THRESHOLD;
    bool right_held =
        (held & HSD_PAD_R) != 0 ||
        pad->nml_analogR >=
            GR_CUSTOM_EDIT_UI_CAMERA_TRIGGER_THRESHOLD;

    return left_held && right_held;
}

static bool grCustomEditUIRightTriggerHeld(
    HSD_PadStatus* pad, u32 held)
{
    return (held & HSD_PAD_R) != 0 ||
           pad->nml_analogR >=
               GR_CUSTOM_EDIT_UI_CAMERA_TRIGGER_THRESHOLD;
}

#include "grcustomeditadapter.inc"
#include "grcustomeditview.inc"

static void grCustomEditUIHandleInput(void)
{
    HSD_PadStatus* pad;
    GrCustomEditUIItem* item;
    u32 trigger;
    u32 held;
    f32 move_speed;
    bool camera_control;
    bool transformed = false;

    if (grCustomEditUIControllerPort < 0 ||
        grCustomEditUIControllerPort >= PAD_MAX_CONTROLLERS)
    {
        grCustomEditUIControllerPort = 0;
    }
    pad = &HSD_PadMasterStatus[grCustomEditUIControllerPort];
    trigger = pad->trigger;
    held = pad->button;
    camera_control =
        grCustomEditUICameraChordHeld(pad, held);
    grCustomEditUICameraControlActive =
        camera_control &&
        grCustomEditUIEnsureCamera(grCustomEditUIEntrySource);

    if (grCustomEditUIDiscardPending) {
        if ((held & HSD_PAD_B) == 0) {
            grCustomEditUIDiscardPending = false;
            grCustomEditUIConsumeGameplayInput(
                grCustomEditUIControllerPort);
            grCustomEditUIResumeGameplay();
        }
        return;
    }
    if (grCustomEditUIResetConfirmPending != 0) {
        grCustomEditUICameraControlActive = 0;
        if (trigger & HSD_PAD_A) {
            grCustomEditUIBeginStageReset();
        } else if (trigger & HSD_PAD_B) {
            grCustomEditUIResetConfirmPending = 0;
            grCustomEditUIStatus =
                "RESET CANCELED - STAGE UNCHANGED";
            lbAudioAx_80024030(1);
        }
        return;
    }
    if (grCustomEditUIState == GR_CUSTOM_EDIT_UI_ERROR) {
        if (trigger & HSD_PAD_A) {
            if (grCustomEditUIBaseReplaceConfirmPending) {
                grCustomEditUIUseCurrentPackageAsCardBaseline();
                lbAudioAx_80024030(1);
            } else if (grCustomEditUICardNeedsRecovery(
                    grCustomEditUILastCardResult))
            {
                if (!grCustomEditUIEraseConfirmPending) {
                    grCustomEditUIEraseConfirmPending = true;
                    grCustomEditUIStatus =
                        "PRESS A AGAIN TO ERASE EDIT FILE / B PLAYS WITHOUT SAVE";
                    lbAudioAx_80024030(0);
                } else {
                    grCustomEditUIBeginCardRecovery();
                }
            } else {
                grCustomEditUIBeginCardReload();
            }
        } else if (trigger & HSD_PAD_B) {
            grCustomEditUIPlayWithoutSaving();
        }
        return;
    }
    if (grCustomEditUIPrototypeInit()) {
        grCustomHelpReset(&grCustomEditUIFallbackHelp);
        grCustomEditUIPrototypeInput(pad);
    } else {
        grCustomEditUIHelpOpen = grCustomHelpUpdate(&grCustomEditUIFallbackHelp,
            held & HSD_PAD_Z, 1.0F / 60.0F, pad->err != 0 || (trigger & HSD_PAD_B));
        grCustomEditUIUpdateOverlay();
    }
    return;
}

static void grCustomEditUIClearRequest(void)
{
    grCustomEditUIRequestedSssSlot = -1;
    grCustomEditUIRequestedStageIndex = GR_CUSTOM_META_NO_INDEX;
}

static bool grCustomEditUIPrepareActiveStage(void)
{
    const GrCustomMetaHeader* package;
    const GrCustomMetaMetadata* metadata;
    const GrCustomMetaBundleStage* bundle_stage;

    package = grCustomMetaGetActiveStagePackage();
    if (package == NULL) {
        grCustomEditUIEntryFailure = GR_CUSTOM_EDIT_UI_ENTRY_NO_PACKAGE;
        return false;
    }
    metadata = grCustomMetaGetMetadata(package);
    if (metadata == NULL) {
        grCustomEditUIEntryFailure = GR_CUSTOM_EDIT_UI_ENTRY_NO_METADATA;
        return false;
    }
    bundle_stage = grCustomMetaGetActiveBundleStage();
    if (bundle_stage == NULL) {
        grCustomEditUIEntryFailure =
            GR_CUSTOM_EDIT_UI_ENTRY_NO_METADATA;
        return false;
    }
    if (!grCustomMetaRegisterVisualWrappers()) {
        grCustomEditUIEntryFailure =
            GR_CUSTOM_EDIT_UI_ENTRY_WRAPPER_REGISTRATION;
        return false;
    }
    if (!grCustomEditUIEnsureWorkspace()) {
        return false;
    }

    grCustomEditUIActiveStageIdHash = grCustomMetaSelectedStageIdentity();
    grCustomEditUIPackageStageIdHash = metadata->stage_id_hash;
    grCustomEditUIActivePackageVersion = package->version;
    memcpy((void*) grCustomEditUIActivePackageSha1,
           bundle_stage->package_sha1,
           GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE);
    grCustomEditUIBaseCompatibility =
        GR_CUSTOM_EDIT_UI_BASE_UNCHECKED;
    if (!grCustomEditUIPopulateBaseItems()) {
        grCustomEditUIEntryFailure = GR_CUSTOM_EDIT_UI_ENTRY_NO_MEMORY;
        return false;
    }
    grCustomEditUIPopulatePalette();

    grCustomEditUICaptureSavedState();
    grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_NONE;
    grCustomEditUILastCardResult = GR_CUSTOM_EDIT_CARD_BUSY;
    grCustomEditUIEntryFailure = GR_CUSTOM_EDIT_UI_ENTRY_OK;
    grCustomEditUINormalOverridesApplied = 0;
    grCustomEditUILoadedRecordCount = 0;
    grCustomEditUIMode = GR_CUSTOM_EDIT_UI_MODE_TRANSFORM;
    grCustomEditUISurfaceProperty =
        GR_CUSTOM_EDIT_UI_SURFACE_DROP_THROUGH;
    grCustomEditUICardLoaded = false;
    grCustomEditUIDiscardPending = false;
    grCustomEditUIEraseConfirmPending = false;
    grCustomEditUIRetryPreservesEdits = false;
    grCustomEditUIBaseReplaceConfirmPending = 0;
    grCustomEditUIResetConfirmPending = 0;
    grCustomEditUISessionRetained = 1;
    grCustomEditUIResetReleasedCloneCount = 0;
    grCustomEditUICloneTeardownBalanced = 0;
    grCustomEditUIUpdateOverlay();
    return true;
}

void grCustomEditUIRequestFromStageSelect(s8 sss_slot, u16 stage_index,
                                          s8 controller_port)
{
    grCustomEditUIRequestedSssSlot = sss_slot;
    grCustomEditUIRequestedStageIndex = stage_index;
    grCustomEditUIControllerPort =
        controller_port >= 0 && controller_port < PAD_MAX_CONTROLLERS
            ? controller_port
            : 0;
    grCustomEditUIEntryFailure = GR_CUSTOM_EDIT_UI_ENTRY_OK;
    grCustomEditUIEntryDwellTicks = 0;
    grCustomEditUIEraseConfirmPending = false;
    grCustomEditUIRetryPreservesEdits = false;
    grCustomEditUIBaseReplaceConfirmPending = 0;
    grCustomEditUIResetConfirmPending = 0;
    grCustomEditUIEntrySource =
        GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_STAGE_SELECT;
    grCustomEditUIState = GR_CUSTOM_EDIT_UI_PENDING_STAGE;
}

void grCustomEditUIArmStageFreeze(void)
{
    u8 source;

    if (grCustomEditUIState == GR_CUSTOM_EDIT_UI_PENDING_STAGE) {
        grCustomEditUIInitialLoadConcealed = 1;
        grCustomEditUIAcquireGameplayPause(
            GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_STAGE_SELECT);
        grCustomEditUIConsumeAllGameplayInput();
        return;
    }
    if (grCustomMetaRuntimeStageActive == 0 ||
        grCustomEditUIState != GR_CUSTOM_EDIT_UI_IDLE)
    {
        return;
    }
    grCustomEditUIInitialLoadConcealed = 1;
    source = GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NORMAL_LAUNCH;
    grCustomEditUIAcquireGameplayPause(source);
    grCustomEditUIConsumeAllGameplayInput();
}

/* The pause bit stops gameplay, but stage cameras still render while CARD is
 * reading. Cover that interval after all scene cameras, including the very
 * first render after OnEnter. No extra allocation or synchronous I/O is needed.
 * Keep the completion render covered too: camera/fighter procs may have run
 * before the card result was applied in this frame. The following render then
 * uses the final transforms, initial spawns and editor/match camera. */
void grCustomEditUIDrawInitialLoad(void)
{
    bool ready;

    if (!grCustomEditUIInitialLoadConcealed) return;
    ready = grCustomEditUIState == GR_CUSTOM_EDIT_UI_PLAYING ||
            grCustomEditUIState == GR_CUSTOM_EDIT_UI_EDITING ||
            grCustomEditUIState == GR_CUSTOM_EDIT_UI_ERROR;
    if (ready && grCustomEditUIInitialLoadSettled) {
        grCustomEditUIInitialLoadConcealed = 0;
        grCustomEditUIInitialLoadSettled = false;
        return;
    }
    if (ready) {
        /* Normal play already does this before releasing its pause. Initial
         * editor entry also needs the saved spawns before its first reveal.
         * The match helper is one-shot, so later editor handoffs never warp. */
        gmVs_ApplyCustomInitialSpawnPoints();
    }
    grCustomEditUIInitialLoadSettled = ready;
    grCustomEditDrawLoading();
    grCustomEditUIInitialLoadCoverFrames++;
}

bool grCustomEditUIHasPendingRequest(void)
{
    return grCustomEditUIState == GR_CUSTOM_EDIT_UI_PENDING_STAGE;
}

static s32 grCustomEditUIPrepareOrWait(void)
{
    if (grCustomEditUIPrepareActiveStage()) {
        grCustomEditUIEntryDwellTicks = 0;
        return 1;
    }
    if (grCustomEditUIEntryFailure ==
            GR_CUSTOM_EDIT_UI_ENTRY_WRAPPER_REGISTRATION &&
        grCustomEditUIEntryDwellTicks <
            GR_CUSTOM_EDIT_UI_ENTRY_READY_RETRY_LIMIT)
    {
        grCustomEditUIEntryDwellTicks++;
        grCustomEditUIConsumeAllGameplayInput();
        return 0;
    }
    return -1;
}

bool grCustomEditUIBeginIfRequested(void)
{
    s32 prepare_result;

    if (!grCustomEditUIHasPendingRequest()) {
        return false;
    }
    if (grCustomMetaRuntimeStageActive == 0) {
        /* A missing/rejected package must not leave the initial cover and
         * gameplay freeze up forever. Allow deferred runtime registration the
         * same bounded grace period as visual-wrapper registration. */
        if (grCustomEditUIEntryDwellTicks <
            GR_CUSTOM_EDIT_UI_ENTRY_READY_RETRY_LIMIT) {
            grCustomEditUIEntryDwellTicks++;
            grCustomEditUIConsumeAllGameplayInput();
            return false;
        }
        grCustomEditUIEntryFailure = GR_CUSTOM_EDIT_UI_ENTRY_NO_PACKAGE;
        grCustomEditUIClearRequest();
        grCustomEditUIState = GR_CUSTOM_EDIT_UI_PLAYING;
        grCustomEditUIReleaseGameplayPause();
        return false;
    }
    grCustomEditUIAcquireGameplayPause(
        GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_STAGE_SELECT);
    grCustomEditUIConsumeAllGameplayInput();
    if (grCustomMetaRuntimeStageIndex !=
        grCustomEditUIRequestedStageIndex)
    {
        grCustomEditUIEntryFailure =
            GR_CUSTOM_EDIT_UI_ENTRY_STAGE_MISMATCH;
        grCustomEditUIClearRequest();
        grCustomEditUIState = GR_CUSTOM_EDIT_UI_IDLE;
        grCustomEditUIReleaseGameplayPause();
        return false;
    }
    prepare_result = grCustomEditUIPrepareOrWait();
    if (prepare_result == 0) {
        return false;
    }
    if (prepare_result < 0) {
        grCustomEditUIClearRequest();
        grCustomEditUIState = GR_CUSTOM_EDIT_UI_PLAYING;
        grCustomEditUIReleaseGameplayPause();
        return false;
    }

    grCustomEditUIClearRequest();
    grCustomEditUIStatus = grCustomTestLaunchIsActive()
        ? "PREPARING TEST STAGE - TEMPORARY EDITS"
        : "LOADING SAVED STAGE FROM MEMORY CARD...";
    grCustomEditUICreateOverlay();
    grCustomEditUIState = GR_CUSTOM_EDIT_UI_WAITING_CARD_LOAD;
    grCustomEditUIUpdateOverlay();
    return true;
}

bool grCustomEditUIBeginNormalLaunch(void)
{
    s32 prepare_result;

    if (grCustomEditUIState != GR_CUSTOM_EDIT_UI_IDLE ||
        grCustomMetaRuntimeStageActive == 0)
    {
        return false;
    }
    grCustomEditUIAcquireGameplayPause(
        GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NORMAL_LAUNCH);
    grCustomEditUIConsumeAllGameplayInput();
    prepare_result = grCustomEditUIPrepareOrWait();
    if (prepare_result == 0) {
        return false;
    }
    if (prepare_result < 0) {
        grCustomEditUIState = GR_CUSTOM_EDIT_UI_PLAYING;
        grCustomEditUIReleaseGameplayPause();
        return false;
    }

    grCustomEditUIStatus = grCustomTestLaunchIsActive()
        ? "PREPARING TEST STAGE - TEMPORARY EDITS"
        : "APPLYING SAVED STAGE...";
    grCustomEditUIState = GR_CUSTOM_EDIT_UI_WAITING_CARD_LOAD;
    return true;
}

static bool grCustomEditUIRestoreWorkspaceForGameplayReentry(void)
{
    if (grCustomEditUIWorkspace != NULL) {
        return true;
    }
    if (grCustomEditUIPrepareActiveStage()) {
        return true;
    }
    if (grCustomEditUIWorkspace != NULL) {
        grCustomEditUIReleaseAllCloneItems();
        grCustomEditUIReleaseWorkspace();
    }
    grCustomEditUIState = GR_CUSTOM_EDIT_UI_PLAYING;
    grCustomEditUIStatus =
        "EDITOR SESSION UNAVAILABLE - START USES STOCK PAUSE";
    return false;
}

bool grCustomEditUICanEnterFromPause(void)
{
    return grCustomMetaRuntimeStageActive != 0 &&
           !mnStageSel_CustomSelectionIsProtectedTemplate() &&
           grCustomEditUIState == GR_CUSTOM_EDIT_UI_PLAYING &&
           grCustomMetaGetActiveStagePackage() != NULL &&
           grCustomMetaGetActiveBundleStage() != NULL &&
           grCustomEditUIWorkspace != NULL && grCustomEditUIItemCount != 0;
}

void grCustomEditUIShowPauseHint(bool visible)
{
    /* Solo pause owns this action inside its Z help panel. Keep the old
     * standalone entry hint only for stock multiplayer pause. */
    if (!visible || grCustomCameraIsSoloPaused() ||
        !grCustomEditUICanEnterFromPause()) {
        if (grCustomEditUIPauseHintVisible) grCustomEditDrawSetView(NULL);
        grCustomEditUIPauseHintVisible = false;
        return;
    }
    memset(&grCustomEditUIPauseHintView, 0, sizeof(grCustomEditUIPauseHintView));
    grCustomEditUIPauseHintView.visible = 1;
    grCustomEditUIPauseHintView.mode = GR_CUSTOM_EDIT_DRAW_PAUSE;
    if (grCustomEditDrawCreate()) {
        grCustomEditDrawSetView(&grCustomEditUIPauseHintView);
        grCustomEditUIPauseHintVisible = true;
    }
}

#if defined(TARGET_PC)
#include <pc/net.h>
static s8 grCustomEditUIPendingPort = -1;
static s32 grCustomEditUIPendingPauseFlag;
static s32 grCustomEditUIPendingFrame = -1;
#endif

static bool grCustomEditUICommitGameplayReentry(s8 port, s32 stock_pause_flag)
{
    if (!grCustomEditUIRestoreWorkspaceForGameplayReentry()) {
        grCustomEditUIStockStartPassThroughCount++;
        return false;
    }
    grCustomEditUIStartInterceptedThisFrame = 1;
    grCustomEditUIStartInterceptCount++;
    grCustomEditUILastStartTriggerBeforeConsume =
        HSD_PadCopyStatus[port].trigger;
    grCustomEditUIControllerPort = port;
    grCustomEditUIShowPauseHint(false);
    /* Complete the stock camera/pause handoff before acquiring editor-owned
     * freeze. The two modes may use the same pause bit; no gameplay runs
     * between clearing it and acquiring it again here. */
    Ground_EnableMatchCamera();
    gm_ClearDbPauseFlag(stock_pause_flag);
    grCustomEditUIAcquireGameplayPause(
        GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_GAMEPLAY);
    grCustomEditUIConsumeAllGameplayInput();
    grCustomEditUILastStartTriggerAfterConsume =
        HSD_PadCopyStatus[port].trigger;

    grCustomEditUIReentryCount++;
    grCustomEditUILastAction =
        GR_CUSTOM_EDIT_UI_ACTION_REENTER;
    grCustomEditUISessionRetained = 1;
    grCustomEditUICardLoaded = false;
    grCustomEditUIRetryPreservesEdits = true;
    grCustomEditUIBaseReplaceConfirmPending = 0;
    grCustomEditUIResetConfirmPending = 0;
    grCustomEditUIBaseCompatibility =
        GR_CUSTOM_EDIT_UI_BASE_UNCHECKED;
    grCustomEditUIRuntimeFingerprint =
        grCustomEditUIComputeRuntimeFingerprint();
    grCustomEditUIReentryExpectedFingerprint =
        grCustomEditUIRuntimeFingerprint;
    grCustomEditUIReentryPreserved =
        GR_CUSTOM_EDIT_UI_REENTRY_UNCHECKED;
    grCustomEditUIStatus =
        "RELOADING CARD BASELINE - CURRENT STAGE HELD...";
    grCustomEditUICreateOverlay();
    grCustomEditUIState = GR_CUSTOM_EDIT_UI_WAITING_CARD_LOAD;
    grCustomEditUIUpdateOverlay();
    grCustomEditUISuppressStockInterface();
    return true;
}

static bool grCustomEditUIBeginGameplayReentry(s8 port, s32 stock_pause_flag)
{
    if (port < 0 || port >= PAD_MAX_CONTROLLERS ||
        HSD_PadCopyStatus[port].err != 0 ||
        (HSD_PadCopyStatus[port].button & GR_CUSTOM_EDIT_UI_PAUSE_ENTRY_CHORD) !=
            GR_CUSTOM_EDIT_UI_PAUSE_ENTRY_CHORD ||
        (HSD_PadCopyStatus[port].trigger & GR_CUSTOM_EDIT_UI_PAUSE_ENTRY_CHORD) == 0 ||
        (HSD_PadCopyStatus[port].button & HSD_PAD_START) != 0 ||
        gm_GetDbPauseFlag(stock_pause_flag) == 0 ||
        !grCustomEditUICanEnterFromPause())
    {
        return false;
    }

#if defined(TARGET_PC)
    /* Capture the trigger and a shared simulation deadline, even when the
     * local peer already has this tick's input. A late peer may discover the
     * same chord during rollback; both must leave PLAYING on the same fresh
     * tick, beyond the maximum prediction horizon, before editor I/O. */
    if (pc_net_active()) {
        if (grCustomEditUIPendingPort < 0) {
            grCustomEditUIPendingPort = port;
            grCustomEditUIPendingPauseFlag = stock_pause_flag;
            grCustomEditUIPendingFrame = pc_net_builder_edit_after();
        }
        return true;
    }
    /* Offline replay/synctest may not allocate editor resources either. */
    if (!pc_net_builder_edit_ready(-1)) return false;
    grCustomEditUIPendingPort = -1;
    grCustomEditUIPendingPauseFlag = 0;
    grCustomEditUIPendingFrame = -1;
#endif
    return grCustomEditUICommitGameplayReentry(port, stock_pause_flag);
}

#if defined(TARGET_PC)
static bool grCustomEditUIDrainGameplayReentry(void)
{
    if (grCustomEditUIPendingPort >= 0) {
        s8 port = grCustomEditUIPendingPort;
        s32 pause = grCustomEditUIPendingPauseFlag;
        if (!pc_net_active() || !grCustomEditUICanEnterFromPause() ||
            gm_GetDbPauseFlag(pause) == 0 || HSD_PadCopyStatus[port].err != 0) {
            grCustomEditUIPendingPort = -1;
            grCustomEditUIPendingPauseFlag = 0;
            grCustomEditUIPendingFrame = -1;
        } else if (pc_net_builder_edit_ready(grCustomEditUIPendingFrame)) {
            grCustomEditUIPendingPort = -1;
            grCustomEditUIPendingPauseFlag = 0;
            grCustomEditUIPendingFrame = -1;
            grCustomEditUICommitGameplayReentry(port, pause);
        }
    }
    return grCustomEditUIPendingPort >= 0;
}
#endif

bool grCustomEditUIWantsGameplayMatchExit(s8 port)
{
    if (port < 0 || port >= PAD_MAX_CONTROLLERS ||
        HSD_PadCopyStatus[port].err != 0 ||
        (HSD_PadCopyStatus[port].trigger & HSD_PAD_START) == 0 ||
        grCustomMetaRuntimeStageActive == 0 ||
        grCustomEditUIState != GR_CUSTOM_EDIT_UI_PLAYING ||
        !grCustomEditUIIsLeaveMatchStartCombo(HSD_PadCopyStatus[port].button))
    {
        return false;
    }
    grCustomEditUIStockStartPassThroughCount++;
    return true;
}

bool grCustomEditUITryGameplayReentry(s8 controller_port, s32 stock_pause_flag)
{
    return grCustomEditUIBeginGameplayReentry(controller_port, stock_pause_flag);
}

void grCustomEditUITick(void)
{
    bool applying_normal_launch;
    bool recovering_card;
    bool resetting_stage;
    GrCustomEditCardResult card_result;

    grCustomShapeRenderBeginFrame();
    grCustomEditUIStartInterceptedThisFrame = 0;
#if defined(TARGET_PC)
    if (grCustomEditUIDrainGameplayReentry()) return;
#endif
    if (grCustomEditUIState == GR_CUSTOM_EDIT_UI_PENDING_STAGE) {
        grCustomEditUIBeginIfRequested();
        if (grCustomEditUIIsEditing()) {
            grCustomEditUISuppressStockInterface();
        }
        return;
    }
    if (grCustomEditUIState == GR_CUSTOM_EDIT_UI_IDLE) {
        grCustomEditUIBeginNormalLaunch();
        return;
    }
    if (grCustomEditUIState == GR_CUSTOM_EDIT_UI_PLAYING) {
        return;
    }
    if (!grCustomEditUIBlocksGameplay()) {
        return;
    }

    applying_normal_launch =
        grCustomEditUIState == GR_CUSTOM_EDIT_UI_APPLYING_CARD;
    recovering_card =
        grCustomEditUIState == GR_CUSTOM_EDIT_UI_RECOVERING_CARD;
    resetting_stage =
        grCustomEditUIState == GR_CUSTOM_EDIT_UI_RESETTING_STAGE;
    grCustomEditUIAcquireGameplayPause(
        grCustomEditUIEntrySource);
    if (grCustomEditUIState == GR_CUSTOM_EDIT_UI_SHUTTING_DOWN_CARD) {
        grCustomEditUIConsumeAllGameplayInput();
        if (grCustomEditCardShutdown()) {
            grCustomEditUIFinishResumeGameplay();
        }
        return;
    }
    if (grCustomEditUIState == GR_CUSTOM_EDIT_UI_WAITING_CARD_LOAD) {
        grCustomEditUIConsumeAllGameplayInput();
        if (!grCustomEditCardInit()) {
            return;
        }
        if (grCustomEditCardBeginLoad(GR_CUSTOM_EDIT_UI_CARD_CHANNEL)) {
            grCustomEditUIState =
                grCustomEditUIEntrySource ==
                        GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NORMAL_LAUNCH
                    ? GR_CUSTOM_EDIT_UI_APPLYING_CARD
                    : GR_CUSTOM_EDIT_UI_LOADING_CARD;
            return;
        }
        grCustomEditUILastCardResult = grCustomEditCardGetResult();
        if (grCustomEditUIEntrySource ==
            GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NORMAL_LAUNCH)
        {
            grCustomEditUIResumeGameplay();
        } else {
            grCustomEditUIState = GR_CUSTOM_EDIT_UI_ERROR;
            grCustomEditUIStatus =
                "MEMORY CARD LOAD FAILED - A RETRIES / B PLAYS WITHOUT SAVE";
            grCustomEditUIUpdateOverlay();
        }
        return;
    }
    if (grCustomEditUIState == GR_CUSTOM_EDIT_UI_LOADING_CARD ||
        grCustomEditUIState == GR_CUSTOM_EDIT_UI_SAVING_CARD ||
        grCustomEditUIState == GR_CUSTOM_EDIT_UI_SAVING_FAVORITES ||
        recovering_card || resetting_stage || applying_normal_launch)
    {
        grCustomEditUILastCardResult =
            grCustomEditCardGetResult();
        if (!grCustomEditCardIsBusy()) {
            card_result = grCustomEditCardGetResult();
            if (card_result == GR_CUSTOM_EDIT_CARD_OK &&
                grCustomEditCardHasLoaded() &&
                (grCustomEditUIState == GR_CUSTOM_EDIT_UI_LOADING_CARD ||
                 recovering_card || applying_normal_launch) &&
                !grCustomEditUIRefreshFavorites())
            {
                /* Keep both the local choices and their old merge baseline
                 * intact if the combined set cannot fit. */
                grCustomEditUICardLoaded = false;
                grCustomEditUIRetryPreservesEdits = true;
                grCustomEditUILastCardResult = GR_CUSTOM_EDIT_CARD_LIMIT;
                grCustomEditUIState = GR_CUSTOM_EDIT_UI_ERROR;
                grCustomEditUIStatus =
                    "FAVORITES FULL - A RELOADS / B PLAYS WITHOUT SAVE";
            } else if (grCustomEditUIState == GR_CUSTOM_EDIT_UI_SAVING_FAVORITES) {
                if (card_result == GR_CUSTOM_EDIT_CARD_OK &&
                    grCustomEditCardHasLoaded()) {
                    grCustomEditUIFavoritesSaved();
                    grCustomEditUIState = GR_CUSTOM_EDIT_UI_EDITING;
                    grCustomEditUIStatus = "FAVORITES SAVED";
                } else {
                    grCustomEditUICardLoaded = false;
                    grCustomEditUIRetryPreservesEdits = true;
                    grCustomEditUIState = GR_CUSTOM_EDIT_UI_ERROR;
                    grCustomEditUIStatus =
                        "FAVORITES NOT SAVED - A RELOADS / B PLAYS";
                }
            } else if (resetting_stage) {
                grCustomEditUIResetConfirmPending = 0;
                if (card_result == GR_CUSTOM_EDIT_CARD_OK &&
                    grCustomEditCardHasLoaded())
                {
                    grCustomEditUICardLoaded = true;
                    if (grCustomEditUIApplyStageReset()) {
                        grCustomEditUIStageResetCount++;
                        grCustomEditUIState =
                            GR_CUSTOM_EDIT_UI_EDITING;
                        grCustomEditUIStatus =
                            "STAGE RESET TO PACKAGE - OTHER STAGES KEPT";
                        lbAudioAx_80024030(1);
                    } else {
                        grCustomEditUIState =
                            GR_CUSTOM_EDIT_UI_ERROR;
                        grCustomEditUIStatus =
                            "RESET SAVED - A RELOADS CARD / B PLAYS CURRENT";
                        lbAudioAx_80024030(0);
                    }
                } else {
                    grCustomEditUICardLoaded = false;
                    grCustomEditUIRetryPreservesEdits = true;
                    grCustomEditUIState =
                        GR_CUSTOM_EDIT_UI_ERROR;
                    grCustomEditUIStatus =
                        "RESET FAILED - A RELOADS CARD / B PLAYS CURRENT";
                    lbAudioAx_80024030(0);
                }
            } else if (recovering_card) {
                if (card_result == GR_CUSTOM_EDIT_CARD_OK &&
                    grCustomEditCardHasLoaded())
                {
                    grCustomEditUICardLoaded = true;
                    grCustomEditUILoadedRecordCount = 0;
                    grCustomEditUIEraseConfirmPending = false;
                    if (grCustomEditUIRetryPreservesEdits) {
                        grCustomEditUIRetryPreservesEdits = false;
                        grCustomEditUIState =
                            GR_CUSTOM_EDIT_UI_EDITING;
                        grCustomEditUIStatus =
                            "CARD REINITIALIZED - PRESS START TO SAVE";
                    } else if (
                        grCustomEditUIResetItemsToPackage())
                    {
                        grCustomEditUICaptureSavedState();
                        grCustomEditUIState =
                            GR_CUSTOM_EDIT_UI_EDITING;
                        grCustomEditUIStatus =
                            "MEMORY CARD REINITIALIZED - READY TO SAVE";
                    } else {
                        grCustomEditUICardLoaded = false;
                        grCustomEditUIState =
                            GR_CUSTOM_EDIT_UI_ERROR;
                        grCustomEditUIStatus =
                            "PACKAGE RESET FAILED - B PLAYS WITHOUT SAVE";
                    }
                } else {
                    grCustomEditUICardLoaded = false;
                    grCustomEditUIEraseConfirmPending = false;
                    grCustomEditUIState =
                        GR_CUSTOM_EDIT_UI_ERROR;
                    grCustomEditUIStatus =
                        "RECOVERY FAILED - A RETRIES / B PLAYS WITHOUT SAVE";
                }
            } else if (applying_normal_launch) {
                grCustomEditUINormalOverridesApplied = 0;
                if (card_result == GR_CUSTOM_EDIT_CARD_OK &&
                    grCustomEditCardHasLoaded())
                {
                    grCustomEditUICardLoaded = true;
                    if (grCustomEditUILoadSavedStage()) {
                        grCustomEditUINormalOverridesApplied =
                            !grCustomTestLaunchIgnoresSavedEdits();
                        grCustomEditUIStatus =
                            grCustomTestLaunchIgnoresSavedEdits()
                                ? "TEST STAGE - TEMPORARY EDITS"
                                : "SAVED STAGE APPLIED";
                    } else {
                        grCustomEditUICardLoaded = false;
                        grCustomEditUIResetItemsToPackage();
                        grCustomEditUILoadedRecordCount = 0;
                        grCustomEditUIStatus =
                            "SAVED EDITS REJECTED - NOTHING APPLIED";
                    }
                } else {
                    grCustomEditUICardLoaded = false;
                    grCustomEditUIStatus =
                        "SAVED EDITS UNAVAILABLE - PACKAGE STAGE USED";
                }
                grCustomEditUIUpdateOverlay();
                grCustomEditUIConsumeAllGameplayInput();
                grCustomEditUIResumeGameplay();
                return;
            } else if (
                grCustomEditUIState == GR_CUSTOM_EDIT_UI_LOADING_CARD)
            {
                if (card_result == GR_CUSTOM_EDIT_CARD_OK &&
                    grCustomEditCardHasLoaded())
                {
                    if (grCustomEditUIRetryPreservesEdits) {
                        if (!grCustomEditUIVerifyReentryPreserved()) {
                            grCustomEditUICardLoaded = false;
                            grCustomEditUIState =
                                GR_CUSTOM_EDIT_UI_ERROR;
                            grCustomEditUIStatus =
                                "REENTRY RUNTIME CHANGED - A RETRIES / B PLAYS CURRENT";
                        } else if (
                            grCustomEditUIRefreshLoadedCardBaseline())
                        {
                            grCustomEditUICardLoaded = true;
                            grCustomEditUIRetryPreservesEdits = false;
                            grCustomEditUIState =
                                GR_CUSTOM_EDIT_UI_EDITING;
                            grCustomEditUIStatus =
                                "CARD RELOADED - PRESS START TO SAVE";
                        } else {
                            if (grCustomEditUIBaseCompatibility ==
                                GR_CUSTOM_EDIT_UI_BASE_MISMATCH)
                            {
                                grCustomEditUIOfferCurrentPackageAsCardBaseline();
                            } else {
                                grCustomEditUICardLoaded = false;
                                grCustomEditUIState =
                                    GR_CUSTOM_EDIT_UI_ERROR;
                                grCustomEditUIStatus =
                                    "CARD EDITS DO NOT MATCH STAGE - B PLAYS WITHOUT SAVE";
                            }
                        }
                    } else if (grCustomEditUILoadSavedStage()) {
                        grCustomEditUICardLoaded = true;
                        grCustomEditUIState =
                            GR_CUSTOM_EDIT_UI_EDITING;
                        grCustomEditUIStatus =
                            "READY - VISUAL AND COLLISION ARE LOCKED";
                    } else {
                        if (grCustomEditUIBaseCompatibility ==
                            GR_CUSTOM_EDIT_UI_BASE_MISMATCH)
                        {
                            grCustomEditUIOfferCurrentPackageAsCardBaseline();
                        } else {
                            grCustomEditUICardLoaded = false;
                            grCustomEditUIState =
                                GR_CUSTOM_EDIT_UI_ERROR;
                            grCustomEditUIStatus =
                                "SAVED EDITS REJECTED - B PLAYS PACKAGE STAGE";
                        }
                    }
                } else {
                    grCustomEditUICardLoaded = false;
                    grCustomEditUIState =
                        GR_CUSTOM_EDIT_UI_ERROR;
                    grCustomEditUIStatus =
                        grCustomEditUICardNeedsRecovery(card_result)
                            ? "CARD FILE ERROR - A FOR ERASE OPTIONS / B PLAYS WITHOUT SAVE"
                            : "CARD LOAD FAILED - A RETRIES / B PLAYS WITHOUT SAVE";
                }
                grCustomEditUIEraseConfirmPending = false;
            } else if (card_result == GR_CUSTOM_EDIT_CARD_OK) {
                grCustomEditUIFavoritesSaved();
                grCustomEditUICaptureSavedState();
                grCustomEditUIResumeGameplay();
                return;
            } else {
                grCustomEditUICardLoaded = false;
                grCustomEditUIRetryPreservesEdits = true;
                grCustomEditUIEraseConfirmPending = false;
                grCustomEditUIState = GR_CUSTOM_EDIT_UI_ERROR;
                grCustomEditUIStatus =
                    "SAVE FAILED - A RELOADS CARD / B PLAYS WITHOUT SAVE";
            }
        }
    } else if (grCustomEditUIState == GR_CUSTOM_EDIT_UI_EDITING ||
               grCustomEditUIState == GR_CUSTOM_EDIT_UI_ERROR)
    {
        grCustomEditUIHandleInput();
    }

    if (applying_normal_launch) {
        grCustomEditUIConsumeAllGameplayInput();
    } else if (grCustomEditUIIsEditing()) {
        grCustomEditUIConsumeGameplayInput(
            grCustomEditUIControllerPort);
        grCustomEditUISuppressStockInterface();
        grCustomEditUIUpdateOverlay();
    }
}

void grCustomEditUIObserveStartBeforeStockPause(void)
{
    s8 port;

    if (grCustomEditUIStartInterceptedThisFrame != 0) {
        return;
    }
    for (port = 0; port < PAD_MAX_CONTROLLERS; port++) {
        if (HSD_PadCopyStatus[port].err == 0 &&
            (HSD_PadCopyStatus[port].trigger &
             HSD_PAD_START) != 0)
        {
            grCustomEditUIStockStartPassThroughCount++;
            return;
        }
    }
}

bool grCustomEditUIIsEditing(void)
{
    return grCustomEditUIState == GR_CUSTOM_EDIT_UI_WAITING_CARD_LOAD ||
           grCustomEditUIState == GR_CUSTOM_EDIT_UI_SHUTTING_DOWN_CARD ||
           grCustomEditUIState == GR_CUSTOM_EDIT_UI_LOADING_CARD ||
           grCustomEditUIState == GR_CUSTOM_EDIT_UI_EDITING ||
           grCustomEditUIState == GR_CUSTOM_EDIT_UI_SAVING_CARD ||
           grCustomEditUIState == GR_CUSTOM_EDIT_UI_SAVING_FAVORITES ||
           grCustomEditUIState == GR_CUSTOM_EDIT_UI_RESETTING_STAGE ||
           grCustomEditUIState == GR_CUSTOM_EDIT_UI_RECOVERING_CARD ||
           grCustomEditUIState == GR_CUSTOM_EDIT_UI_ERROR;
}

bool grCustomEditUIBlocksGameplay(void)
{
    return grCustomEditUIPauseOwned != 0 ||
           grCustomEditUIIsEditing() ||
           grCustomEditUIState == GR_CUSTOM_EDIT_UI_APPLYING_CARD;
}

void grCustomEditUIMatchLeaveCleanup(void)
{
    if (grCustomEditUIState == GR_CUSTOM_EDIT_UI_IDLE &&
        grCustomEditUIWorkspace == NULL && grCustomEditUIPauseOwned == 0 &&
        grCustomEditUIRequestedStageIndex == GR_CUSTOM_META_NO_INDEX)
    {
        return;
    }
    grCustomEditUIReset();
}

void grCustomEditUIReset(void)
{
    u16 clone_live_before =
        grCustomEditUICloneWrapperLiveCount;
    u32 clone_destroy_before =
        grCustomEditUICloneWrapperDestroyCount;
    u32 clone_slot_release_before =
        grCustomEditUICloneSlotReleaseCount;

    /* CARD retains its buffers until shutdown completes. Scene exit must drain
     * that shutdown before recreating the HSD heap. */
    grCustomCameraInvalidateFit();
    grCustomEditCardShutdown();
    if (grCustomEditUIWorkspace != NULL) {
        grCustomEditUIReleaseAllCloneItems();
    }
    grCustomEditUIResetReleasedCloneCount = clone_live_before;
    grCustomEditUICloneTeardownBalanced =
        grCustomEditUICloneWrapperLiveCount == 0 &&
        grCustomEditUICloneWrapperDestroyCount -
                clone_destroy_before ==
            clone_live_before &&
        grCustomEditUICloneSlotReleaseCount -
                clone_slot_release_before ==
            clone_live_before;
    grCustomEditUICloseOverlay();
    grCustomEditUIReleaseWorkspace();
    grCustomEditUITextContext = -1;
    grCustomEditUIReleaseGameplayPause();
    grCustomEditUIState = GR_CUSTOM_EDIT_UI_IDLE;
    grCustomEditUIInitialLoadConcealed = 0;
    grCustomEditUIInitialLoadSettled = false;
    grCustomEditUIInitialLoadCoverFrames = 0;
    grCustomEditUIMode = GR_CUSTOM_EDIT_UI_MODE_TRANSFORM;
    grCustomEditUISurfaceProperty =
        GR_CUSTOM_EDIT_UI_SURFACE_DROP_THROUGH;
    grCustomEditUIControllerPort = 0;
    grCustomEditUIRequestedSssSlot = -1;
    grCustomEditUIRequestedStageIndex = GR_CUSTOM_META_NO_INDEX;
    grCustomEditUISelectedItem = GR_CUSTOM_EDIT_UI_NO_SELECTION;
    grCustomEditUIItemCount = 0;
    grCustomEditUIActiveStageIdHash = 0;
    grCustomEditUIPackageStageIdHash = 0;
    grCustomEditUISelectedComponentIdHash = 0;
    grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_NONE;
    grCustomEditUILastCardResult = GR_CUSTOM_EDIT_CARD_OK;
    grCustomEditUIEntryFailure = GR_CUSTOM_EDIT_UI_ENTRY_OK;
    grCustomEditUINormalOverridesApplied = 0;
    grCustomEditUILoadedRecordCount = 0;
    grCustomEditUISelectedX = 0.0F;
    grCustomEditUISelectedY = 0.0F;
    grCustomEditUISelectedRotation = 0.0F;
    grCustomEditUISelectedScaleX = 0.0F;
    grCustomEditUISelectedScaleY = 0.0F;
    grCustomEditUISelectedMaterial = 0;
    grCustomEditUISelectedTractionCode = 0;
    grCustomEditUISelectedDropThrough = 0;
    grCustomEditUISelectedLeftLedge = 0;
    grCustomEditUISelectedRightLedge = 0;
    grCustomEditUISelectedTechable = 0;
    grCustomEditUISelectedHidden = 0;
    grCustomEditUISelectedDeleted = 0;
    grCustomEditUISelectedIsClone = 0;
    grCustomEditUIPickerIndex = 0;
    grCustomEditUIPickerCount = 0;
    grCustomEditUIPickerComponentIdHash = 0;
    grCustomEditUIPickerPreviewWrapper = NULL;
    grCustomEditUIPickerPreviewBaseX = 0.0F;
    grCustomEditUIPickerPreviewBaseY = 0.0F;
    grCustomEditUISelectionHighlightLive = 0;
    grCustomEditUISelectionHighlightLeft = 0.0F;
    grCustomEditUISelectionHighlightRight = 0.0F;
    grCustomEditUISelectionHighlightTop = 0.0F;
    grCustomEditUISelectionHighlightBottom = 0.0F;
    grCustomEditUICursorX = grCustomEditUICursorY = 0.0F;
    grCustomEditUISelectionCount = 0;
    grCustomEditUIPrototypeMode = 0;
    grCustomEditUIHelpOpen = 0;
    grCustomHelpReset(&grCustomEditUIFallbackHelp);
    grCustomEditUIHistoryCount = grCustomEditUIHistoryPosition = 0;
    grCustomEditUIModelRevision = 0;
    grCustomEditUIModelError = 0;
    grCustomEditUIShapePointCount = grCustomEditUIShapeTriangleCount = 0;
    grCustomEditUIShapeSelectedPoint = GR_CUSTOM_META_NO_INDEX;
    grCustomEditUIShapeMirrorPoint = GR_CUSTOM_META_NO_INDEX;
    grCustomEditUIOutlinePointCount = 0;
    grCustomEditUISnapEnabled = 1;
    grCustomEditUISnapFlags = grCustomEditUISnapLabel = 0;
    grCustomEditUISnapX = grCustomEditUISnapY = grCustomEditUISnapAngle = 0;
    grCustomEditUISourceLine = GR_CUSTOM_META_NO_INDEX;
    grCustomEditUICollisionKind = grCustomEditUICollisionEffectiveKind = 0;
    grCustomEditUIShapeHash = 0;
    grCustomEditUIActiveBaseId = 0;
    grCustomEditUIHoldKind = 0;
    grCustomEditUIPinX = grCustomEditUIPinY = 0.0F;
    grCustomEditUIBlastLeft = grCustomEditUIBlastRight = 0.0F;
    grCustomEditUIBlastTop = grCustomEditUIBlastBottom = 0.0F;
    grCustomEditUICatalogIndex = grCustomEditUICatalogCount = 0;
    grCustomEditUIDraftPrototypeHash = 0;
    grCustomEditUIDraftVisualLive = 0;
    grCustomEditUIEntryDwellTicks = 0;
    grCustomEditUIEntrySource =
        GR_CUSTOM_EDIT_UI_ENTRY_SOURCE_NONE;
    grCustomEditUIMusicPauseOwned = 0;
    grCustomEditUICameraOwned = 0;
    grCustomEditUICameraControlActive = 0;
    grCustomEditUICameraPanX = 0.0F;
    grCustomEditUICameraPanY = 0.0F;
    grCustomEditUICameraDistance = 0.0F;
    grCustomEditUICameraResetCount = 0;
    grCustomEditUICameraFitPending = false;
    grCustomEditUISpawnKind = grCustomEditUISpawnIndex = grCustomEditUISpawnCount = 0;
    grCustomEditUISpawnX = grCustomEditUISpawnY = 0.0F;
    grCustomEditUICameraResetInterest.x = 0.0F;
    grCustomEditUICameraResetInterest.y = 0.0F;
    grCustomEditUICameraResetInterest.z = 0.0F;
    grCustomEditUICameraResetEye.x = 0.0F;
    grCustomEditUICameraResetEye.y = 0.0F;
    grCustomEditUICameraResetEye.z = 0.0F;
    grCustomEditUICameraResetFov = 0.0F;
    grCustomEditUICameraMinDistance = 0.0F;
    grCustomEditUICameraMaxDistance = 0.0F;
    grCustomEditUISessionRetained = 0;
    grCustomEditUIBaseCompatibility =
        GR_CUSTOM_EDIT_UI_BASE_UNCHECKED;
    grCustomEditUIActivePackageVersion = 0;
    memset((void*) grCustomEditUIActivePackageSha1, 0,
           GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE);
    grCustomEditUIFrozenMotionFrame = 0;
    grCustomEditUIRuntimeFingerprint = 0;
    grCustomEditUIReentryExpectedFingerprint = 0;
    grCustomEditUIReentryPreserved =
        GR_CUSTOM_EDIT_UI_REENTRY_UNCHECKED;
    grCustomEditUICardLoaded = false;
    grCustomEditUIDiscardPending = false;
    grCustomEditUIEraseConfirmPending = false;
    grCustomEditUIRetryPreservesEdits = false;
    grCustomEditUIBaseReplaceConfirmPending = 0;
    grCustomEditUIResetConfirmPending = 0;
    grCustomEditUIStartInterceptedThisFrame = 0;
    grCustomEditUIStockInterfaceSuppressed = false;
    grCustomEditUIPauseHintVisible = false;
    grCustomEditUIAuthoredPosePending = false;
    grCustomEditUIStatus = "";
#if defined(TARGET_PC)
    grCustomEditUIPendingPort = -1;
    grCustomEditUIPendingPauseFlag = 0;
    grCustomEditUIPendingFrame = -1;
#endif
}

#if defined(TARGET_PC)
#include "grcustomeditvaluehash.inc"
bool grCustomEditUIWantsLockstep(void)
{
    return grCustomEditUIPendingPort >= 0 || grCustomEditUIHasPendingRequest() || grCustomEditUIBlocksGameplay() ||
        grCustomEditCardIsBusy() || grCustomEditUIInitialLoadConcealed != 0;
}

u32 grCustomEditUIStateHash(void)
{
    /* A hidden editor is immutable during normal play. Its history is checked
     * again as soon as reentry becomes pending; match geometry is hashed by
     * grCustomMetaStateHash separately at the network boundary. */
    bool detailed = grCustomEditUIState != GR_CUSTOM_EDIT_UI_PLAYING ||
        grCustomEditUIWantsLockstep();
    u32 h = detailed ? grCustomEditCardStateHash() : grCustomEditNativeStateHash();
    u16 i;
#define UW(name) h = grCustomValueWord(h, grCustomEditUI##name)
#define UF(name) h = grCustomValueFloat(h, grCustomEditUI##name)
    UW(State); UW(Mode); UW(ControllerPort); UW(RequestedStageIndex);
    UW(PendingPort); UW(PendingPauseFlag); UW(PendingFrame);
    UW(ActiveStageIdHash); UW(ItemCount); UW(SelectedItem); UW(PickerIndex);
    UW(EntrySource); UW(PauseOwned); UW(InitialLoadConcealed);
    UW(SurfaceProperty); UW(BaseReplaceConfirmPending); UW(ResetConfirmPending);
    UF(CameraPanX); UF(CameraPanY); UF(CameraDistance);
#undef UW
#undef UF
    if (detailed && grCustomEditUIWorkspace && grCustomEditUIWorkspace->model_ready) {
        const GrCustomEditModel* m = &grCustomEditUIWorkspace->model;
        h = grCustomValue_GrCustomEditModel(h, m);
        /* The catalog pointer is local; hash its authoritative value entries. */
        for (i = 0; m->catalog && i < m->catalog_count && i < GRCEM_MAX_CATALOG; ++i)
            h = grCustomValue_GrCustomEditModelCatalogEntry(h, &m->catalog[i]);
    }
    return h;
}
#endif

#endif
