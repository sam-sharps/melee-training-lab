#include <melee/gr/grcustommeta.h>

#if MELEE_STAGE_BUILDER_MOD

#include <melee/gr/grdatfiles.h>
#include <melee/gr/grdisplay.h>
#include <melee/gr/grcustomhost.h>
#include <melee/gr/grcustomeditui.h>
#include <melee/gr/grcustomhazard.h>
#include <melee/lb/forward.h>
#include <melee/gr/grcustomshapecollision.h>
#include <melee/gr/grcustomshaperender.h>
#include <melee/gr/ground.h>
#include <melee/gr/inlines.h>
#include <melee/gr/types.h>
#include <melee/lb/lbdvd.h>
#include <melee/mp/types.h>
#include <melee/mp/mplib.h>

#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/pobj.h>
#include <sysdolphin/baselib/tobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/initialize.h>
#include <sysdolphin/baselib/mtx.h>
#include <sysdolphin/baselib/video.h>
#include <dolphin/mtx.h>
#include <dolphin/os.h>
#include <dolphin/dvd.h>
#include <math.h>
#include <string.h>
#include <stdio.h>

#define GR_CUSTOM_META_HEADER_SIZE ((u32) sizeof(GrCustomMetaHeader))
#define GR_CUSTOM_META_BUNDLE_HEADER_SIZE                                      \
    ((u32) sizeof(GrCustomMetaBundleHeader))
#define GR_CUSTOM_META_BUNDLE_STAGE_SIZE                                       \
    ((u32) sizeof(GrCustomMetaBundleStage))
#define GR_CUSTOM_META_METADATA_SIZE ((u32) sizeof(GrCustomMetaMetadata))
#define GR_CUSTOM_META_COMPONENT_SIZE ((u32) sizeof(GrCustomMetaComponent))
#define GR_CUSTOM_META_VISUAL_SIZE ((u32) sizeof(GrCustomMetaVisual))
#define GR_CUSTOM_META_VERTEX_SIZE ((u32) sizeof(GrCustomMetaVertex))
#define GR_CUSTOM_META_LINE_SIZE ((u32) sizeof(GrCustomMetaLine))
#define GR_CUSTOM_META_MOTION_SIZE ((u32) sizeof(GrCustomMetaMotion))
#define GR_CUSTOM_META_MOTION_POINT_SIZE                                       \
    ((u32) sizeof(GrCustomMetaMotionPoint))
#define GR_CUSTOM_META_SPAWN_SIZE ((u32) sizeof(GrCustomMetaSpawn))
#define GR_CUSTOM_META_STRING_RECORD_SIZE                                      \
    ((u32) sizeof(GrCustomMetaStringRecord))
#define GR_CUSTOM_META_LINE_KIND_MASK 0x000FU
#define GR_CUSTOM_META_LINE_FLOOR 0x0001U
#define GR_CUSTOM_META_LINE_CEILING 0x0002U
#define GR_CUSTOM_META_LINE_RIGHT_WALL 0x0004U
#define GR_CUSTOM_META_LINE_LEFT_WALL 0x0008U
#define GR_CUSTOM_META_MOTION_TYPE_PATH 2U
#define GR_CUSTOM_META_MAX_RUNTIME_MAP_OBJECTS 64U
#define GR_CUSTOM_META_COLLISION_INSTALL_OK 1U
#define GR_CUSTOM_META_COLLISION_FAIL_NO_ACTIVE_PACKAGE 2U
#define GR_CUSTOM_META_COLLISION_FAIL_INVALID_COUNTS 3U
#define GR_CUSTOM_META_COLLISION_FAIL_BAD_VERTEX 4U
#define GR_CUSTOM_META_COLLISION_FAIL_BAD_LINE 5U
#define GR_CUSTOM_META_COLLISION_FAIL_LINE_RANGES 6U
#define GR_CUSTOM_META_COLLISION_FAIL_BAD_LINE_RANGES 7U
#define GR_CUSTOM_META_COLLISION_FAIL_TOO_MANY_COMPONENTS 8U
#define GR_CUSTOM_META_COLLISION_FAIL_RUNTIME_CAPACITY 9U
#define GR_CUSTOM_META_COLLISION_FAIL_BAD_OWNER 10U
#define GR_CUSTOM_META_COLLISION_FAIL_JOINT_RANGES 11U
#define GR_CUSTOM_META_DEG_TO_RAD 0.017453292519943295F
#define GR_CUSTOM_META_DREAM_LAND_BASE_HASH 0x2F70A354U
#define GR_CUSTOM_META_FINAL_DESTINATION_BASE_HASH 0x1E94DD12U
#define GR_CUSTOM_META_YOSHIS_STORY_BASE_HASH 0x508AADA0U
#define GR_CUSTOM_META_MAX_LINKED_VISUALS 4U

STATIC_ASSERT(sizeof(GrCustomMetaMetadata) == 0x34);
STATIC_ASSERT(sizeof(GrCustomMetaComponent) == 0x40);
STATIC_ASSERT(sizeof(GrCustomMetaSurfaceState) == 0x8);

typedef struct GrCustomMetaRuntimeComponent {
    HSD_JObj* wrapper;
    HSD_Joint* visual_desc;
    HSD_MatAnimJoint* actor_matanim;
    GR_CUSTOM_PTR_TABLE(HSD_MatAnimJoint) actor_matanims;
    GR_CUSTOM_PTR_TABLE(HSD_AnimJoint) actor_jointanims;
    HSD_MatAnimJoint* actor_bound_matanim;
    HSD_JObj* actor_visual;
    HSD_JObj* actor_face;
    void* visual_data;
    s32 visual_heap;
    u32 visual_data_size;
    u32 visual_generation;
    s16 joint_id;
    u8 registered;
    u8 hidden;
    u32 render_flags;
    f32 base_x;
    f32 base_y;
    f32 base_rotation;
    f32 base_scale_x;
    f32 base_scale_y;
    f32 edit_x;
    f32 edit_y;
    f32 edit_rotation;
    f32 edit_scale_x;
    f32 edit_scale_y;
    GrCustomMetaSurfaceState base_surface;
    u8 surface_overrides;
    u8 reset_motion_previous;
    u8 motion_override;
    u8 collision_kind_slot; /* 0: package; 1..33: sparse pool; 255: explicit Auto. */
    GrCustomEditMotion motion;
} GrCustomMetaRuntimeComponent;

typedef struct GrCustomMetaRuntimeClone {
    HSD_JObj* wrapper;
    u16 source_component_index;
    s16 joint_id;
    u8 reserved;
    u8 active;
    u8 hidden;
    u8 surface_overrides;
    u16 vertex_capacity;
    u16 line_capacity;
    u16 line_start;
    u8 reset_motion_previous;
    u8 motion_override;
    u8 collision_kind_slot;
    GrCustomEditMotion motion;
    u32 render_flags;
    f32 base_x;
    f32 base_y;
    f32 base_rotation;
    f32 base_scale_x;
    f32 base_scale_y;
    f32 edit_x;
    f32 edit_y;
    f32 edit_rotation;
    f32 edit_scale_x;
    f32 edit_scale_y;
    GrCustomMetaSurfaceState base_surface;
} GrCustomMetaRuntimeClone;

typedef struct GrCustomMetaLinkedVisual {
    HSD_JObj* wrapper;
    u32 render_flags;
    f32 base_x;
    f32 base_y;
    f32 base_rotation;
    f32 base_scale_x;
    f32 base_scale_y;
} GrCustomMetaLinkedVisual;

typedef union GrCustomMetaFloatBits {
    f32 value;
    u32 bits;
} GrCustomMetaFloatBits;

typedef struct GrCustomMetaShapeSlot {
    GrCustomEditShape shape;
    const GrCustomEditShape* artwork_profile;
    const GrCustomEditShape* artwork_profile_source;
    const GrCustomShapeRenderArtworkBinding* artwork_mesh_binding;
    const GrCustomShapeRenderArtworkBinding* artwork_mesh_source;
    HSD_PObj* artwork_mesh_pobj;
    HSD_JObj* artwork_mesh_root;
    GrCustomMetaBounds bounds;
    MapJoint original_joint;
    f32 normals[GR_CUSTOM_META_SHAPE_LINES][2];
    u16 line_start, vertex_start, line_count;
    u16 component_index, clone_slot;
    s16 joint_id;
    u8 reserved, active, artwork_profile_checked, artwork_mesh_checked;
} GrCustomMetaShapeSlot;

typedef struct GrCustomMetaKindSlot {
    GrCustomEditCollisionKinds kinds;
    u8 active;
} GrCustomMetaKindSlot;

/* OS heap blocks are 32-byte aligned; verts and lines retain that alignment. */
typedef struct GrCustomMetaCollisionStorage {
    GR_CUSTOM_DISC_VEC2 verts[GR_CUSTOM_META_MAX_COLLISION_VERTICES];
    MapLine lines[GR_CUSTOM_META_MAX_COLLISION_LINES];
    MapJoint joints[GR_CUSTOM_META_MAX_RUNTIME_JOINTS];
    GrCustomMetaRuntimeComponent components[GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS];
    GrCustomMetaRuntimeClone clones[GR_CUSTOM_META_MAX_RUNTIME_CLONES];
    u8 joint_mirrored[GR_CUSTOM_META_MAX_RUNTIME_JOINTS];
    u16 line_package_index[GR_CUSTOM_META_MAX_COLLISION_LINES];
    u16 line_component_index[GR_CUSTOM_META_MAX_COLLISION_LINES];
    u16 line_clone_slot[GR_CUSTOM_META_MAX_COLLISION_LINES];
    u16 line_joint_index[GR_CUSTOM_META_MAX_COLLISION_LINES];
    GrCustomMetaSurfaceState component_surface[GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS];
    u8 component_surface_valid[GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS];
    GrCustomMetaSurfaceState clone_surface[GR_CUSTOM_META_MAX_RUNTIME_CLONES];
    u8 clone_surface_valid[GR_CUSTOM_META_MAX_RUNTIME_CLONES];
    u8 line_ledge_endpoints[GR_CUSTOM_META_MAX_COLLISION_LINES];
    u16 vertex_package_index[GR_CUSTOM_META_MAX_COLLISION_VERTICES];
    GrCustomMetaShapeSlot shapes[GR_CUSTOM_META_MAX_SHAPED_COMPONENTS];
    f32 component_frame[GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS][3][4];
    u8 component_frame_valid[GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS];
    u8 line_inactive[GR_CUSTOM_META_MAX_COLLISION_LINES];
    u8 line_source_endpoints[GR_CUSTOM_META_MAX_COLLISION_LINES];
    GrCustomMetaKindSlot collision_kinds[GR_CUSTOM_META_MAX_SHAPED_COMPONENTS];
    u8 kind_orientation_dirty[GR_CUSTOM_META_MAX_RUNTIME_JOINTS]; /* Dirty/ever-used bits. */
    const u8* component_kind_defaults[GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS];
} GrCustomMetaCollisionStorage;

STATIC_ASSERT(sizeof(GrCustomMetaCollisionStorage) <= 0xB0000);
STATIC_ASSERT((sizeof(Vec2) * GR_CUSTOM_META_MAX_RUNTIME_VERTICES) % 32 == 0);

static bool grCustomMetaFloatIsFinite(f32 value);
static void grCustomMetaClearActors(void);
static bool grCustomMetaApplyWrapperTransformInternal(
    HSD_JObj* wrapper, s16 joint_id,
    const GrCustomMetaComponent* component, f32 base_x, f32 base_y,
    f32 base_rotation, f32 base_scale_x, f32 base_scale_y, f32 x, f32 y,
    f32 rotation, f32 scale_x, f32 scale_y, bool reset_previous);
static bool grCustomMetaApplyWrapperTransform(
    HSD_JObj* wrapper, s16 joint_id,
    const GrCustomMetaComponent* component, f32 base_x, f32 base_y,
    f32 base_rotation, f32 base_scale_x, f32 base_scale_y, f32 x, f32 y,
    f32 rotation, f32 scale_x, f32 scale_y);
static bool grCustomMetaApplyLinkedVisualTransform(
    u16 component_index, const GrCustomMetaComponent* component, f32 x,
    f32 y, f32 rotation, f32 scale_x, f32 scale_y);
static bool grCustomMetaRegisterLinkedVisuals(
    u16 component_index, const GrCustomMetaComponent* component,
    const GrCustomMetaRuntimeComponent* runtime_component);
static bool grCustomMetaSetLinkedVisualsHidden(u16 component_index,
                                                bool hidden);
static bool grCustomMetaLineKindMatches(
    const GrCustomMetaLine* line, u16 kind);
static bool grCustomMetaApplySurfaceToLines(
    u16 component_index, u16 clone_slot,
    const GrCustomMetaSurfaceState* surface);

static bool grCustomMetaShapeTransformSafe(s16 joint_id, HSD_JObj* wrapper,
    f32 x, f32 y, f32 rotation, f32 sx, f32 sy);
static bool grCustomMetaShapeMotionSafe(s16 joint_id, const GrCustomEditMotion* motion);
static MapJoint* grCustomMetaOriginalJoint(s16 joint_id);
static bool grCustomMetaShapeLineActive(u16 line_index);
static bool grCustomMetaShapeSurfaceRange(u16 component, u16 clone,
    u16* start, u16* end);
static u8 grCustomMetaShapeLineEndpoints(u16 line_index);
static u32 grCustomMetaShapeLineKind(s32 line_id, u32 fallback);
static bool grCustomMetaCaptureShapeFrame(u16 component_index);
static bool grCustomMetaInstallDefaultShape(u16 component_index);
static bool grCustomMetaEnsureDefaultGeometry(u16 component_index);
static bool grCustomMetaPackageLineEmpty(
    const GrCustomMetaHeader* package, const GrCustomMetaLine* line);
static u32 grCustomMetaForcedLineKind(s32 line_id);
static bool grCustomMetaOrientJointKinds(s16 joint_id);
static void grCustomMetaDirtyJointKinds(s16 joint_id);
static bool grCustomMetaJointHasKinds(s16 joint_id);

u8 grCustomMetaBundleBuffer[GR_CUSTOM_META_BUNDLE_BUFFER_SIZE]
    ATTRIBUTE_ALIGN(32) = { 0 };
u32 grCustomMetaBundleSize = 0;
u16 grCustomMetaSelectedBundleStageIndex = 0;
static u32 grCustomMetaSelectedLogicalStageId = 0;
u8 grCustomMetaBundleReady = 0;
/* The bundle bytes are immutable between installation/selection boundaries.
 * Cache the validated view so engine and UI getters do not rescan every
 * component's collision ownership on every frame. Explicit validation APIs
 * remain uncached for callers inspecting newly supplied package bytes. */
static const GrCustomMetaHeader* grCustomMetaValidatedPackage = NULL;
static u32 grCustomMetaValidatedPackageSize = 0;
static GrCustomMetaHeader grCustomMetaValidatedHeader;
static GrCustomMetaBundleStage grCustomMetaValidatedStage;
u8 grCustomMetaRuntimeStageActive = 0;
/* Effective world bounds belong to this match. Lifecycle callbacks may rebuild
 * stage_info after card load or countdown, but must retain authored edits. */
static GrCustomMetaBounds grCustomMetaRuntimeBlastOverride;
static u8 grCustomMetaRuntimeBlastOverrideValid = 0;
u16 grCustomMetaRuntimeStageIndex = 0;
u16 grCustomMetaRuntimeComponentCount = 0;
u16 grCustomMetaRuntimeVisualCount = 0;
u16 grCustomMetaRuntimeLineCount = 0;
u16 grCustomMetaRuntimeMotionCount = 0;
u16 grCustomMetaRuntimeSpawnCount = 0;
u16 grCustomMetaRuntimeRespawnCount = 0;
u8 grCustomMetaRuntimeCollisionInstalled = 0;
u32 grCustomMetaRuntimePaletteLoadCount = 0;
u32 grCustomMetaRuntimePaletteLoadFailureCount = 0;
u32 grCustomMetaRuntimePaletteResidentBytes = 0;
u32 grCustomMetaRuntimePalettePeakResidentBytes = 0;
u32 grCustomMetaRuntimePaletteLastPrototypeHash = 0;
/* Allocation identities survive stage resets. A wrapped identity is reused
 * only after every retained renderer certificate has been invalidated. */
static u32 grCustomMetaVisualGeneration;
u16 grCustomMetaRuntimeCollisionVertexCount = 0;
u16 grCustomMetaRuntimeCollisionLineCount = 0;
u16 grCustomMetaRuntimeCollisionJointCount = 0;
u16 grCustomMetaRuntimeMotionFrame = 0;
/* Keep the legacy 16-bit telemetry while long matches use a continuous clock. */
static u32 grCustomMetaRuntimeMotionClock = 0;
u16 grCustomMetaRuntimeMotionAppliedCount = 0;
u8 grCustomMetaRuntimeVisualMotionValid[GR_CUSTOM_META_MAX_RUNTIME_MOTIONS] = {
    0
};
HSD_JObj*
    grCustomMetaRuntimeVisualMotionJObj[GR_CUSTOM_META_MAX_RUNTIME_MOTIONS] = {
        NULL
    };
u16 grCustomMetaRuntimeVisualMotionFrame[GR_CUSTOM_META_MAX_RUNTIME_MOTIONS] = {
    0
};
f32 grCustomMetaRuntimeVisualMotionX[GR_CUSTOM_META_MAX_RUNTIME_MOTIONS] = {
    0.0F
};
f32 grCustomMetaRuntimeVisualMotionY[GR_CUSTOM_META_MAX_RUNTIME_MOTIONS] = {
    0.0F
};
u16 grCustomMetaRuntimeEditableCount = 0;
u16 grCustomMetaRuntimeRegisteredWrapperCount = 0;
u16 grCustomMetaRuntimeCloneCapacity = 0;
u16 grCustomMetaRuntimeActiveCloneCount = 0;
u8 grCustomMetaRuntimeLastClearReason = GR_CUSTOM_META_CLEAR_NONE;

static GrCustomMetaCollisionStorage* grCustomMetaCollisionStorage = NULL;
static OSHeapHandle grCustomMetaCollisionStorageHeap = -1;
static u32 grCustomMetaCollisionStorageGeneration = 0;
static GR_CUSTOM_DISC_VEC2* grCustomMetaRuntimeVerts = NULL;
static MapLine* grCustomMetaRuntimeLines = NULL;
static MapJoint* grCustomMetaRuntimeJoints = NULL;
static MapCollData grCustomMetaRuntimeCollData = { 0 };
static GrCustomMetaRuntimeComponent* grCustomMetaRuntimeComponents = NULL;
static GrCustomMetaRuntimeClone* grCustomMetaRuntimeClones = NULL;
static u8* grCustomMetaRuntimeJointMirrored = NULL;
static GrCustomMetaLinkedVisual
    grCustomMetaRuntimeLinkedVisuals[GR_CUSTOM_META_MAX_LINKED_VISUALS] = {
        { 0 }
    };
static u16 grCustomMetaRuntimeLinkedVisualComponent = GR_CUSTOM_META_NO_INDEX;
static u16 grCustomMetaRuntimeLinkedVisualCount = 0;
u16* grCustomMetaRuntimeLinePackageIndex = NULL;
u16* grCustomMetaRuntimeLineComponentIndex = NULL;
u16* grCustomMetaRuntimeLineCloneSlot = NULL;
u16* grCustomMetaRuntimeLineJointIndex = NULL;
GrCustomMetaSurfaceState*
    grCustomMetaRuntimeComponentSurface = NULL;
u8* grCustomMetaRuntimeComponentSurfaceValid = NULL;
GrCustomMetaSurfaceState*
    grCustomMetaRuntimeCloneSurface = NULL;
u8* grCustomMetaRuntimeCloneSurfaceValid = NULL;
u8* grCustomMetaRuntimeLineLedgeEndpoints = NULL;
static u16* grCustomMetaRuntimeVertexPackageIndex = NULL;

static bool grCustomMetaCollisionStorageIsLive(void)
{
    return grCustomMetaCollisionStorage != NULL &&
           grCustomMetaCollisionStorageGeneration == lbDvdMainHeapGeneration;
}

static void grCustomMetaBindCollisionStorage(GrCustomMetaCollisionStorage* storage)
{
    grCustomMetaRuntimeVerts = storage != NULL ? storage->verts : NULL;
    grCustomMetaRuntimeLines = storage != NULL ? storage->lines : NULL;
    grCustomMetaRuntimeJoints = storage != NULL ? storage->joints : NULL;
    grCustomMetaRuntimeComponents = storage != NULL ? storage->components : NULL;
    grCustomMetaRuntimeClones = storage != NULL ? storage->clones : NULL;
    grCustomMetaRuntimeJointMirrored = storage != NULL ? storage->joint_mirrored : NULL;
    grCustomMetaRuntimeLinePackageIndex = storage != NULL ? storage->line_package_index : NULL;
    grCustomMetaRuntimeLineComponentIndex = storage != NULL ? storage->line_component_index : NULL;
    grCustomMetaRuntimeLineCloneSlot = storage != NULL ? storage->line_clone_slot : NULL;
    grCustomMetaRuntimeLineJointIndex = storage != NULL ? storage->line_joint_index : NULL;
    grCustomMetaRuntimeComponentSurface = storage != NULL ? storage->component_surface : NULL;
    grCustomMetaRuntimeComponentSurfaceValid = storage != NULL ? storage->component_surface_valid : NULL;
    grCustomMetaRuntimeCloneSurface = storage != NULL ? storage->clone_surface : NULL;
    grCustomMetaRuntimeCloneSurfaceValid = storage != NULL ? storage->clone_surface_valid : NULL;
    grCustomMetaRuntimeLineLedgeEndpoints = storage != NULL ? storage->line_ledge_endpoints : NULL;
    grCustomMetaRuntimeVertexPackageIndex = storage != NULL ? storage->vertex_package_index : NULL;
}

static void grCustomMetaReleaseCollisionStorage(void)
{
    GrCustomMetaCollisionStorage* storage = grCustomMetaCollisionStorage;
    bool allocation_is_live = grCustomMetaCollisionStorageIsLive();

    grCustomMetaCollisionStorage = NULL;
    grCustomMetaBindCollisionStorage(NULL);
    memset(&grCustomMetaRuntimeCollData, 0, sizeof(grCustomMetaRuntimeCollData));
    /* Scene transitions may already have destroyed and recreated this heap. */
    if (allocation_is_live) {
        OSFreeToHeap(grCustomMetaCollisionStorageHeap, storage);
    }
    grCustomMetaCollisionStorageHeap = -1;
    grCustomMetaCollisionStorageGeneration = 0;
}

static bool grCustomMetaEnsureCollisionStorage(void)
{
    if (grCustomMetaCollisionStorageIsLive()) {
        return true;
    }
    grCustomMetaReleaseCollisionStorage();
    grCustomMetaCollisionStorageHeap = HSD_GetHeap();
    grCustomMetaCollisionStorage = OSAllocFromHeap(
        grCustomMetaCollisionStorageHeap, sizeof(GrCustomMetaCollisionStorage));
    if (grCustomMetaCollisionStorage == NULL) {
        grCustomMetaCollisionStorageHeap = -1;
        return false;
    }
    grCustomMetaCollisionStorageGeneration = lbDvdMainHeapGeneration;
    memset(grCustomMetaCollisionStorage, 0, sizeof(*grCustomMetaCollisionStorage));
    grCustomMetaBindCollisionStorage(grCustomMetaCollisionStorage);
    return true;
}

u32 grCustomMetaTableEnd(u32 offset, u32 count, u32 stride)
{
    if (count != 0 && stride > (0xFFFFFFFFU - offset) / count) {
        return 0xFFFFFFFFU;
    }
    return offset + count * stride;
}

static bool grCustomMetaRangeIsValid(u32 offset, u32 count, u32 stride,
                                     u32 size)
{
    u32 end;

    if (count == 0) {
        return offset == 0 || offset <= size;
    }
    if (offset < GR_CUSTOM_META_HEADER_SIZE || offset > size) {
        return false;
    }
    end = grCustomMetaTableEnd(offset, count, stride);
    return end >= offset && end <= size;
}

static bool grCustomMetaBundleRangeIsValid(u32 offset, u32 count, u32 stride,
                                           u32 size)
{
    u32 end;

    if (count == 0) {
        return offset == 0 || offset <= size;
    }
    if (offset < GR_CUSTOM_META_BUNDLE_HEADER_SIZE || offset > size) {
        return false;
    }
    end = grCustomMetaTableEnd(offset, count, stride);
    return end >= offset && end <= size;
}

static const void* grCustomMetaTableEntryUnchecked(
    const GrCustomMetaHeader* header, u32 offset, u32 stride, u32 index)
{
    const u8* base = (const u8*) header;
    return base + offset + index * stride;
}

bool grCustomMetaValidateBindings(const GrCustomMetaHeader* header)
{
    u32 i;

    if (header == NULL) {
        return false;
    }
    if (header->motion_count > GR_CUSTOM_META_MAX_RUNTIME_MOTIONS) {
        return false;
    }
    if (!grCustomMetaRangeIsValid(header->components_offset,
                                  header->component_count,
                                  GR_CUSTOM_META_COMPONENT_SIZE,
                                  header->total_size))
    {
        return false;
    }
    if (!grCustomMetaRangeIsValid(header->visuals_offset,
                                  header->visual_count,
                                  GR_CUSTOM_META_VISUAL_SIZE,
                                  header->total_size))
    {
        return false;
    }
    if (!grCustomMetaRangeIsValid(header->lines_offset, header->line_count,
                                  GR_CUSTOM_META_LINE_SIZE,
                                  header->total_size))
    {
        return false;
    }
    if (!grCustomMetaRangeIsValid(header->motions_offset,
                                  header->motion_count,
                                  GR_CUSTOM_META_MOTION_SIZE,
                                  header->total_size))
    {
        return false;
    }
    if (!grCustomMetaRangeIsValid(header->motion_points_offset,
                                  header->motion_point_count,
                                  GR_CUSTOM_META_MOTION_POINT_SIZE,
                                  header->total_size))
    {
        return false;
    }

    for (i = 0; i < header->component_count; i++) {
        const GrCustomMetaComponent* component =
            grCustomMetaTableEntryUnchecked(header, header->components_offset,
                                            GR_CUSTOM_META_COMPONENT_SIZE, i);

        if (component->traction_code > GR_CUSTOM_META_TRACTION_CODE_MAX) {
            return false;
        }
        if (!grCustomMetaFloatIsFinite(component->x) ||
            !grCustomMetaFloatIsFinite(component->y) ||
            !grCustomMetaFloatIsFinite(component->rotation) ||
            !grCustomMetaFloatIsFinite(component->scale_x) ||
            !grCustomMetaFloatIsFinite(component->scale_y) ||
            component->scale_x <= 0.0F || component->scale_y <= 0.0F)
        {
            return false;
        }

        if ((component->flags & GR_CUSTOM_META_COMPONENT_FLAG_VISUAL) != 0) {
            const GrCustomMetaVisual* visual;

            if (component->visual_binding_index >= header->visual_count) {
                return false;
            }
            visual = grCustomMetaTableEntryUnchecked(
                header, header->visuals_offset, GR_CUSTOM_META_VISUAL_SIZE,
                component->visual_binding_index);
            if (visual->component_index != i) {
                return false;
            }
        } else {
            if (component->visual_binding_index != GR_CUSTOM_META_NO_INDEX) {
                return false;
            }
        }

        if (component->collision_count == 0) {
            if ((component->flags & GR_CUSTOM_META_COMPONENT_FLAG_COLLISION) !=
                0)
            {
                return false;
            }
            if (component->collision_start != GR_CUSTOM_META_NO_INDEX) {
                return false;
            }
        } else {
            u32 first_line = GR_CUSTOM_META_NO_INDEX;
            u32 line_index;
            u32 owned_line_count = 0;

            if ((component->flags & GR_CUSTOM_META_COMPONENT_FLAG_COLLISION) ==
                0)
            {
                return false;
            }
            if (component->collision_start == GR_CUSTOM_META_NO_INDEX) {
                return false;
            }
            if (component->collision_start >= header->line_count) {
                return false;
            }
            for (line_index = 0; line_index < header->line_count; line_index++) {
                const GrCustomMetaLine* line = grCustomMetaTableEntryUnchecked(
                    header, header->lines_offset, GR_CUSTOM_META_LINE_SIZE,
                    line_index);
                if (line->component_index == i) {
                    if (first_line == GR_CUSTOM_META_NO_INDEX) {
                        first_line = line_index;
                    }
                    owned_line_count++;
                }
            }
            if (first_line != component->collision_start ||
                owned_line_count != component->collision_count)
            {
                return false;
            }
        }

        if (component->motion_index != GR_CUSTOM_META_NO_INDEX) {
            const GrCustomMetaMotion* motion;

            if (component->motion_index >= header->motion_count) {
                return false;
            }
            motion = grCustomMetaTableEntryUnchecked(
                header, header->motions_offset, GR_CUSTOM_META_MOTION_SIZE,
                component->motion_index);
            if (motion->component_index != i) {
                return false;
            }
            if ((component->flags & GR_CUSTOM_META_COMPONENT_FLAG_VISUAL) != 0 &&
                (component->flags &
                 GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WRAPPER) == 0)
            {
                return false;
            }
        }

        if ((component->flags &
             GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WRAPPER) != 0)
        {
            if ((component->flags & GR_CUSTOM_META_COMPONENT_FLAG_VISUAL) == 0 ||
                component->wrapper_map_id == GR_CUSTOM_META_NO_INDEX ||
                component->wrapper_map_id >=
                    GR_CUSTOM_META_MAX_RUNTIME_MAP_OBJECTS ||
                component->wrapper_child_index == GR_CUSTOM_META_NO_INDEX)
            {
                return false;
            }
        } else if (component->wrapper_map_id != GR_CUSTOM_META_NO_INDEX ||
                   component->wrapper_child_index != GR_CUSTOM_META_NO_INDEX)
        {
            return false;
        }
    }

    for (i = 0; i < header->line_count; i++) {
        const GrCustomMetaLine* line = grCustomMetaTableEntryUnchecked(
            header, header->lines_offset, GR_CUSTOM_META_LINE_SIZE, i);
        if (line->v0 >= header->vertex_count ||
            line->v1 >= header->vertex_count ||
            (line->component_index != GR_CUSTOM_META_NO_INDEX &&
             line->component_index >= header->component_count))
        {
            return false;
        }
    }

    for (i = 0; i < header->motion_count; i++) {
        const GrCustomMetaMotion* motion = grCustomMetaTableEntryUnchecked(
            header, header->motions_offset, GR_CUSTOM_META_MOTION_SIZE, i);
        u32 point_end;

        if (motion->component_index >= header->component_count) {
            return false;
        }
        point_end = grCustomMetaTableEnd(motion->point_start,
                                         motion->point_count, 1);
        if (point_end < motion->point_start ||
            point_end > header->motion_point_count)
        {
            return false;
        }
        if (motion->type == GR_CUSTOM_META_MOTION_TYPE_PATH &&
            motion->point_count < 2)
        {
            return false;
        }
    }

    for (i = 0; i < header->visual_count; i++) {
        const GrCustomMetaVisual* visual = grCustomMetaTableEntryUnchecked(
            header, header->visuals_offset, GR_CUSTOM_META_VISUAL_SIZE, i);
        if (visual->component_index >= header->component_count) {
            return false;
        }
    }

    return true;
}

#include "grcustommetashapeformat.inc"

bool grCustomMetaValidateHeader(const GrCustomMetaHeader* header, u32 size)
{
    if (header == NULL) {
        return false;
    }
    if (size < GR_CUSTOM_META_HEADER_SIZE) {
        return false;
    }
    if (header->magic != GR_CUSTOM_META_MAGIC) {
        return false;
    }
    if (header->version != GR_CUSTOM_META_VERSION &&
        header->version != GR_CUSTOM_META_SHAPE_VERSION &&
        header->version != GR_CUSTOM_META_COLLISION_KIND_VERSION) {
        return false;
    }
    if (header->header_size != GR_CUSTOM_META_HEADER_SIZE) {
        return false;
    }
    if (header->total_size < GR_CUSTOM_META_HEADER_SIZE ||
        header->total_size > size)
    {
        return false;
    }
    size = header->total_size;

    if (!grCustomMetaRangeIsValid(header->metadata_offset, 1,
                                  GR_CUSTOM_META_METADATA_SIZE, size))
    {
        return false;
    }
    if (!grCustomMetaRangeIsValid(header->components_offset,
                                  header->component_count,
                                  GR_CUSTOM_META_COMPONENT_SIZE, size))
    {
        return false;
    }
    if (!grCustomMetaRangeIsValid(header->visuals_offset,
                                  header->visual_count,
                                  GR_CUSTOM_META_VISUAL_SIZE, size))
    {
        return false;
    }
    if (!grCustomMetaRangeIsValid(header->vertices_offset,
                                  header->vertex_count,
                                  GR_CUSTOM_META_VERTEX_SIZE, size))
    {
        return false;
    }
    if (!grCustomMetaRangeIsValid(header->lines_offset, header->line_count,
                                  GR_CUSTOM_META_LINE_SIZE, size))
    {
        return false;
    }
    if (!grCustomMetaRangeIsValid(header->motions_offset, header->motion_count,
                                  GR_CUSTOM_META_MOTION_SIZE, size))
    {
        return false;
    }
    if (!grCustomMetaRangeIsValid(header->motion_points_offset,
                                  header->motion_point_count,
                                  GR_CUSTOM_META_MOTION_POINT_SIZE, size))
    {
        return false;
    }
    if (!grCustomMetaRangeIsValid(header->spawns_offset, header->spawn_count,
                                  GR_CUSTOM_META_SPAWN_SIZE, size))
    {
        return false;
    }
    if (!grCustomMetaRangeIsValid(header->respawns_offset,
                                  header->respawn_count,
                                  GR_CUSTOM_META_SPAWN_SIZE, size))
    {
        return false;
    }
    if (!grCustomMetaRangeIsValid(header->strings_offset, header->string_count,
                                  GR_CUSTOM_META_STRING_RECORD_SIZE, size))
    {
        return false;
    }
    return header->string_data_offset <= size &&
           grCustomMetaValidateBindings(header) &&
           grCustomMetaValidateShapes(header, size);
}

bool grCustomMetaReadHeader(const u8* data, u32 size,
                            const GrCustomMetaHeader** out_header)
{
    const GrCustomMetaHeader* header;

    if (out_header == NULL) {
        return false;
    }
    *out_header = NULL;
    if (data == NULL) {
        return false;
    }
    header = (const GrCustomMetaHeader*) data;
    if (!grCustomMetaValidateHeader(header, size)) {
        return false;
    }
    *out_header = header;
    return true;
}

bool grCustomMetaReadPackageRecord(const GrCustomMetaPackageRecord* record,
                                   const GrCustomMetaHeader** out_header)
{
    if (record == NULL) {
        if (out_header != NULL) {
            *out_header = NULL;
        }
        return false;
    }
    return grCustomMetaReadHeader(record->data, record->size, out_header);
}

static const void* grCustomMetaGetBundleTableEntry(
    const GrCustomMetaBundleHeader* header, u32 offset, u32 count, u32 stride,
    u32 index)
{
    const u8* base;

    if (header == NULL || index >= count) {
        return NULL;
    }
    if (!grCustomMetaBundleRangeIsValid(offset, count, stride,
                                        header->total_size))
    {
        return NULL;
    }
    base = (const u8*) header;
    return base + offset + index * stride;
}

const GrCustomMetaBundleStage* grCustomMetaGetBundleStage(
    const GrCustomMetaBundleHeader* header, u32 index)
{
    if (header == NULL) {
        return NULL;
    }
    if (header->magic != GR_CUSTOM_META_BUNDLE_MAGIC ||
        header->version != GR_CUSTOM_META_BUNDLE_VERSION ||
        header->header_size != GR_CUSTOM_META_BUNDLE_HEADER_SIZE)
    {
        return NULL;
    }
    return grCustomMetaGetBundleTableEntry(
        header, header->records_offset, header->stage_count,
        GR_CUSTOM_META_BUNDLE_STAGE_SIZE, index);
}

static const GrCustomMetaStringRecord* grCustomMetaGetBundleStringRecord(
    const GrCustomMetaBundleHeader* header, u32 index)
{
    if (header == NULL) {
        return NULL;
    }
    return grCustomMetaGetBundleTableEntry(
        header, header->strings_offset, header->string_count,
        GR_CUSTOM_META_STRING_RECORD_SIZE, index);
}

bool grCustomMetaValidateBundleHeader(const GrCustomMetaBundleHeader* header,
                                      u32 size)
{
    u32 i;

    if (header == NULL) {
        return false;
    }
    if (size < GR_CUSTOM_META_BUNDLE_HEADER_SIZE) {
        return false;
    }
    if (header->magic != GR_CUSTOM_META_BUNDLE_MAGIC) {
        return false;
    }
    if (header->version != GR_CUSTOM_META_BUNDLE_VERSION) {
        return false;
    }
    if (header->header_size != GR_CUSTOM_META_BUNDLE_HEADER_SIZE) {
        return false;
    }
    if (header->total_size < GR_CUSTOM_META_BUNDLE_HEADER_SIZE ||
        header->total_size > size)
    {
        return false;
    }
    size = header->total_size;

    if (!grCustomMetaBundleRangeIsValid(header->records_offset,
                                        header->stage_count,
                                        GR_CUSTOM_META_BUNDLE_STAGE_SIZE, size))
    {
        return false;
    }
    if (!grCustomMetaBundleRangeIsValid(header->strings_offset,
                                        header->string_count,
                                        GR_CUSTOM_META_STRING_RECORD_SIZE,
                                        size))
    {
        return false;
    }
    if (header->strings_offset > header->string_data_offset ||
        header->string_data_offset > header->packages_offset ||
        header->packages_offset > size)
    {
        return false;
    }

    for (i = 0; i < header->stage_count; i++) {
        const GrCustomMetaBundleStage* stage;
        u32 package_end;

        stage = grCustomMetaGetBundleStage(header, i);
        if (stage == NULL) {
            return false;
        }
        if (stage->package_offset < header->packages_offset ||
            stage->package_size < GR_CUSTOM_META_HEADER_SIZE)
        {
            return false;
        }
        package_end = grCustomMetaTableEnd(stage->package_offset, 1,
                                           stage->package_size);
        if (package_end < stage->package_offset || package_end > size) {
            return false;
        }
    }

    return true;
}

bool grCustomMetaReadBundleHeader(const u8* data, u32 size,
                                  const GrCustomMetaBundleHeader** out_header)
{
    const GrCustomMetaBundleHeader* header;

    if (out_header == NULL) {
        return false;
    }
    *out_header = NULL;
    if (data == NULL) {
        return false;
    }
    header = (const GrCustomMetaBundleHeader*) data;
    if (!grCustomMetaValidateBundleHeader(header, size)) {
        return false;
    }
    *out_header = header;
    return true;
}

const GrCustomMetaHeader* grCustomMetaGetBundlePackageHeader(
    const GrCustomMetaBundleHeader* header, u32 index)
{
    const GrCustomMetaBundleStage* stage;
    const GrCustomMetaHeader* package_header;

    stage = grCustomMetaGetBundleStage(header, index);
    if (stage == NULL) {
        return NULL;
    }
    if (stage->package_offset < header->packages_offset ||
        grCustomMetaTableEnd(stage->package_offset, 1, stage->package_size) >
            header->total_size)
    {
        return NULL;
    }
    package_header =
        (const GrCustomMetaHeader*) (((const u8*) header) +
                                     stage->package_offset);
    if (!grCustomMetaValidateHeader(package_header, stage->package_size)) {
        return NULL;
    }
    if (package_header->total_size != stage->package_size) {
        return NULL;
    }
    return package_header;
}

const char* grCustomMetaGetBundleStringByOffset(
    const GrCustomMetaBundleHeader* header, u32 offset)
{
    const u8* base;
    const char* text;
    u32 string_data_size;
    u32 i;

    if (header == NULL ||
        header->string_data_offset > header->packages_offset ||
        header->packages_offset > header->total_size)
    {
        return NULL;
    }
    string_data_size = header->packages_offset - header->string_data_offset;
    if (offset >= string_data_size) {
        return NULL;
    }

    base = (const u8*) header;
    text = (const char*) (base + header->string_data_offset + offset);
    for (i = offset; i < string_data_size; i++) {
        if (base[header->string_data_offset + i] == '\0') {
            return text;
        }
    }
    return NULL;
}

const char* grCustomMetaGetBundleStringByIndex(
    const GrCustomMetaBundleHeader* header, u32 index)
{
    const GrCustomMetaStringRecord* record;
    u32 string_data_size;

    record = grCustomMetaGetBundleStringRecord(header, index);
    if (record == NULL || header == NULL ||
        header->string_data_offset > header->packages_offset ||
        header->packages_offset > header->total_size)
    {
        return NULL;
    }

    string_data_size = header->packages_offset - header->string_data_offset;
    if (record->offset > string_data_size ||
        record->length >= string_data_size - record->offset)
    {
        return NULL;
    }
    if (((const u8*) header)[header->string_data_offset + record->offset +
                             record->length] != '\0')
    {
        return NULL;
    }
    return grCustomMetaGetBundleStringByOffset(header, record->offset);
}

static void grCustomMetaClearRuntimeVisualMotion(void)
{
    u32 i;

    for (i = 0; i < GR_CUSTOM_META_MAX_RUNTIME_MOTIONS; i++) {
        grCustomMetaRuntimeVisualMotionValid[i] = 0;
        grCustomMetaRuntimeVisualMotionJObj[i] = NULL;
        grCustomMetaRuntimeVisualMotionFrame[i] = 0;
        grCustomMetaRuntimeVisualMotionX[i] = 0.0F;
        grCustomMetaRuntimeVisualMotionY[i] = 0.0F;
    }
}

static void grCustomMetaClearLinkedVisuals(void)
{
    memset(grCustomMetaRuntimeLinkedVisuals, 0,
           sizeof(grCustomMetaRuntimeLinkedVisuals));
    grCustomMetaRuntimeLinkedVisualComponent = GR_CUSTOM_META_NO_INDEX;
    grCustomMetaRuntimeLinkedVisualCount = 0;
}

static void grCustomMetaClearRuntimeComponentState(void)
{
    u32 i;

    if (!grCustomMetaCollisionStorageIsLive()) {
        return;
    }
    memset(grCustomMetaCollisionStorage->collision_kinds, 0,
           sizeof(grCustomMetaCollisionStorage->collision_kinds));
    memset(grCustomMetaCollisionStorage->kind_orientation_dirty, 0,
           sizeof(grCustomMetaCollisionStorage->kind_orientation_dirty));
    memset(grCustomMetaCollisionStorage->component_kind_defaults, 0,
           sizeof(grCustomMetaCollisionStorage->component_kind_defaults));
    memset(grCustomMetaCollisionStorage->shapes, 0,
           sizeof(grCustomMetaCollisionStorage->shapes));
    memset(grCustomMetaCollisionStorage->component_frame_valid, 0,
           sizeof(grCustomMetaCollisionStorage->component_frame_valid));
    memset(grCustomMetaCollisionStorage->line_inactive, 0,
           sizeof(grCustomMetaCollisionStorage->line_inactive));
    memset(grCustomMetaCollisionStorage->line_source_endpoints, 0,
           sizeof(grCustomMetaCollisionStorage->line_source_endpoints));
    for (i = 0; i < GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS; i++) {
        memset(&grCustomMetaRuntimeComponents[i], 0,
               sizeof(grCustomMetaRuntimeComponents[i]));
        grCustomMetaRuntimeComponents[i].joint_id = -1;
        memset(&grCustomMetaRuntimeComponentSurface[i], 0,
               sizeof(grCustomMetaRuntimeComponentSurface[i]));
        grCustomMetaRuntimeComponentSurfaceValid[i] = 0;
    }
    for (i = 0; i < GR_CUSTOM_META_MAX_RUNTIME_CLONES; i++) {
        memset(&grCustomMetaRuntimeClones[i], 0,
               sizeof(grCustomMetaRuntimeClones[i]));
        grCustomMetaRuntimeClones[i].joint_id = -1;
        grCustomMetaRuntimeClones[i].source_component_index =
            GR_CUSTOM_META_NO_INDEX;
        memset(&grCustomMetaRuntimeCloneSurface[i], 0,
               sizeof(grCustomMetaRuntimeCloneSurface[i]));
        grCustomMetaRuntimeCloneSurfaceValid[i] = 0;
    }
    for (i = 0; i < GR_CUSTOM_META_MAX_RUNTIME_LINES; i++) {
        grCustomMetaRuntimeLineLedgeEndpoints[i] = 0;
    }
}

static void grCustomMetaInvalidatePackageCache(void)
{
    grCustomMetaValidatedPackage = NULL;
    grCustomMetaValidatedPackageSize = 0;
    memset(&grCustomMetaValidatedHeader, 0, sizeof(grCustomMetaValidatedHeader));
    memset(&grCustomMetaValidatedStage, 0, sizeof(grCustomMetaValidatedStage));
}

void grCustomMetaClearRuntimeState(u8 reason)
{
    grCustomShapeRenderInvalidate();
    grCustomMetaInvalidatePackageCache();
    grCustomMetaClearActors();
    grCustomMetaRuntimeBlastOverrideValid = 0;
    grCustomMetaClearSpawnPointOverrides();
    grCustomMetaRuntimePaletteLoadCount = 0;
    grCustomMetaRuntimePaletteLoadFailureCount = 0;
    grCustomMetaRuntimePaletteResidentBytes = 0;
    grCustomMetaRuntimePalettePeakResidentBytes = 0;
    grCustomMetaRuntimePaletteLastPrototypeHash = 0;
    grCustomMetaRuntimeStageActive = 0;
    grCustomMetaRuntimeStageIndex = 0;
    grCustomMetaRuntimeComponentCount = 0;
    grCustomMetaRuntimeVisualCount = 0;
    grCustomMetaRuntimeLineCount = 0;
    grCustomMetaRuntimeMotionCount = 0;
    grCustomMetaRuntimeSpawnCount = 0;
    grCustomMetaRuntimeRespawnCount = 0;
    grCustomMetaRuntimeCollisionInstalled = 0;
    grCustomMetaRuntimeCollisionVertexCount = 0;
    grCustomMetaRuntimeCollisionLineCount = 0;
    grCustomMetaRuntimeCollisionJointCount = 0;
    grCustomMetaRuntimeMotionFrame = 0;
    grCustomMetaRuntimeMotionClock = 0;
    grCustomMetaRuntimeMotionAppliedCount = 0;
    grCustomMetaRuntimeEditableCount = 0;
    grCustomMetaRuntimeRegisteredWrapperCount = 0;
    grCustomMetaRuntimeCloneCapacity = 0;
    grCustomMetaRuntimeActiveCloneCount = 0;
    grCustomMetaClearRuntimeVisualMotion();
    grCustomMetaClearLinkedVisuals();
    grCustomMetaReleaseCollisionStorage();
    grCustomMetaRuntimeLastClearReason = reason;
}

void grCustomMetaClearBundleBuffer(void)
{
    grCustomMetaBundleSize = 0;
    grCustomMetaSelectedBundleStageIndex = 0;
    grCustomMetaSelectedLogicalStageId = 0;
    grCustomMetaBundleReady = 0;
    grCustomMetaClearRuntimeState(GR_CUSTOM_META_CLEAR_BUNDLE_BUFFER);
}

bool grCustomMetaAdoptEmbeddedBundle(void)
{
    const GrCustomMetaBundleHeader* raw_header;
    const GrCustomMetaBundleHeader* bundle;
    u32 size;

    if (grCustomMetaBundleReady != 0 && grCustomMetaBundleSize != 0 &&
        grCustomMetaBundleSize <= GR_CUSTOM_META_BUNDLE_BUFFER_SIZE)
    {
        return true;
    }

    grCustomMetaInvalidatePackageCache();
    raw_header = (const GrCustomMetaBundleHeader*) grCustomMetaBundleBuffer;
    if (raw_header->magic != GR_CUSTOM_META_BUNDLE_MAGIC ||
        raw_header->version != GR_CUSTOM_META_BUNDLE_VERSION)
    {
        return false;
    }

    size = raw_header->total_size;
    if (size == 0 || size > GR_CUSTOM_META_BUNDLE_BUFFER_SIZE) {
        return false;
    }

    if (!grCustomMetaReadBundleHeader(grCustomMetaBundleBuffer, size, &bundle)) {
        return false;
    }

    grCustomMetaBundleSize = size;
    if (grCustomMetaSelectedBundleStageIndex >= bundle->stage_count) {
        grCustomMetaSelectedBundleStageIndex = 0;
    }
    grCustomMetaBundleReady = 1;
    grCustomMetaClearRuntimeState(GR_CUSTOM_META_CLEAR_BUNDLE_ADOPTED);
    return true;
}

bool grCustomMetaUseBundleBuffer(u32 size, u16 stage_index)
{
    const GrCustomMetaBundleHeader* bundle;

    grCustomMetaInvalidatePackageCache();
    grCustomMetaClearShapeWarm();

    if (size == 0 || size > GR_CUSTOM_META_BUNDLE_BUFFER_SIZE) {
        return false;
    }
    if (!grCustomMetaReadBundleHeader(grCustomMetaBundleBuffer, size, &bundle)) {
        return false;
    }
    if (stage_index >= bundle->stage_count) {
        return false;
    }

    grCustomMetaBundleSize = size;
    grCustomMetaSelectedBundleStageIndex = stage_index;
    grCustomMetaSelectedLogicalStageId = 0;
    grCustomMetaBundleReady = 1;
    return true;
}

bool grCustomMetaSelectBundleStage(u16 stage_index)
{
    const GrCustomMetaBundleHeader* bundle;

    if (!grCustomMetaAdoptEmbeddedBundle()) {
        return false;
    }
    if (grCustomMetaBundleReady == 0 || grCustomMetaBundleSize == 0 ||
        grCustomMetaBundleSize > GR_CUSTOM_META_BUNDLE_BUFFER_SIZE)
    {
        return false;
    }
    bundle = grCustomMetaGetActiveBundle();
    if (bundle == NULL || stage_index >= bundle->stage_count) {
        return false;
    }

    grCustomMetaSelectedBundleStageIndex = stage_index;
    grCustomMetaSelectedLogicalStageId = 0;
    grCustomMetaClearRuntimeState(GR_CUSTOM_META_CLEAR_STAGE_SELECTION);
    return true;
}

bool grCustomMetaSelectStageIdentity(u16 stage_index, u32 logical_stage_id)
{
    if (!grCustomMetaSelectBundleStage(stage_index)) {
        return false;
    }
    grCustomMetaSelectedLogicalStageId = logical_stage_id;
    return true;
}

u32 grCustomMetaSelectedStageIdentity(void)
{
    const GrCustomMetaHeader* package;
    const GrCustomMetaMetadata* metadata;
    if (grCustomMetaSelectedLogicalStageId != 0) {
        return grCustomMetaSelectedLogicalStageId;
    }
    package = grCustomMetaGetActiveStagePackage();
    metadata = grCustomMetaGetMetadata(package);
    return metadata != NULL ? metadata->stage_id_hash : 0;
}

const GrCustomMetaBundleHeader* grCustomMetaGetActiveBundle(void)
{
    const GrCustomMetaBundleHeader* bundle;

    if (!grCustomMetaAdoptEmbeddedBundle()) {
        return NULL;
    }
    if (grCustomMetaBundleReady == 0 || grCustomMetaBundleSize == 0) {
        return NULL;
    }
    if (!grCustomMetaReadBundleHeader(grCustomMetaBundleBuffer,
                                      grCustomMetaBundleSize, &bundle))
    {
        return NULL;
    }
    return bundle;
}

const GrCustomMetaBundleStage* grCustomMetaGetActiveBundleStage(void)
{
    const GrCustomMetaBundleHeader* bundle;

    bundle = grCustomMetaGetActiveBundle();
    if (bundle == NULL) {
        return NULL;
    }
    return grCustomMetaGetBundleStage(bundle,
                                      grCustomMetaSelectedBundleStageIndex);
}

const GrCustomMetaHeader* grCustomMetaGetActiveStagePackage(void)
{
    const GrCustomMetaBundleHeader* bundle;
    const GrCustomMetaBundleStage* stage;
    const GrCustomMetaHeader* package_header;

    bundle = grCustomMetaGetActiveBundle();
    if (bundle == NULL) {
        return NULL;
    }

    stage = grCustomMetaGetBundleStage(bundle,
                                       grCustomMetaSelectedBundleStageIndex);
    if (stage == NULL) {
        return NULL;
    }
    if (stage->package_offset < bundle->packages_offset ||
        grCustomMetaTableEnd(stage->package_offset, 1, stage->package_size) >
            bundle->total_size)
    {
        return NULL;
    }

    package_header =
        (const GrCustomMetaHeader*) (((const u8*) bundle) +
                                     stage->package_offset);
    if (package_header == grCustomMetaValidatedPackage &&
        stage->package_size == grCustomMetaValidatedPackageSize &&
        memcmp(package_header, &grCustomMetaValidatedHeader,
               sizeof(grCustomMetaValidatedHeader)) == 0 &&
        memcmp(stage, &grCustomMetaValidatedStage,
               sizeof(grCustomMetaValidatedStage)) == 0) {
        return package_header;
    }
    if (!grCustomMetaValidateHeader(package_header, stage->package_size)) {
        return NULL;
    }
    if (package_header->total_size != stage->package_size) {
        return NULL;
    }
    grCustomMetaValidatedPackage = package_header;
    grCustomMetaValidatedPackageSize = stage->package_size;
    grCustomMetaValidatedHeader = *package_header;
    grCustomMetaValidatedStage = *stage;
    return package_header;
}

bool grCustomMetaBeginActiveStageRuntime(void)
{
    const GrCustomMetaHeader* package;

    package = grCustomMetaGetActiveStagePackage();
    if (package == NULL) {
        grCustomMetaClearRuntimeState(GR_CUSTOM_META_CLEAR_NO_ACTIVE_PACKAGE);
        grCustomMetaRuntimeCollisionInstalled =
            GR_CUSTOM_META_COLLISION_FAIL_NO_ACTIVE_PACKAGE;
        return false;
    }

    grCustomMetaRuntimeStageActive = 1;
    grCustomMetaRuntimeLastClearReason = GR_CUSTOM_META_CLEAR_NONE;
    grCustomMetaRuntimeStageIndex = grCustomMetaSelectedBundleStageIndex;
    grCustomMetaRuntimeComponentCount = package->component_count;
    grCustomMetaRuntimeVisualCount = package->visual_count;
    grCustomMetaRuntimeLineCount = package->line_count;
    grCustomMetaRuntimeMotionCount = package->motion_count;
    grCustomMetaRuntimeSpawnCount = package->spawn_count;
    grCustomMetaRuntimeRespawnCount = package->respawn_count;
    return true;
}

static bool grCustomMetaSurfaceStateIsValid(
    const GrCustomMetaSurfaceState* surface)
{
    return surface != NULL &&
           surface->material <= GR_CUSTOM_META_MATERIAL_MAX &&
           surface->traction_code <= GR_CUSTOM_META_TRACTION_CODE_MAX &&
           surface->drop_through <= 1 && surface->left_ledge <= 1 &&
           surface->right_ledge <= 1 && surface->techable <= 1;
}

static bool grCustomMetaInitSurfaceFromPackage(
    const GrCustomMetaHeader* package, u16 component_index,
    GrCustomMetaSurfaceState* surface)
{
    const GrCustomMetaComponent* component;
    s32 left_line = -1;
    s32 right_line = -1;
    f32 left_x = 0.0F;
    f32 right_x = 0.0F;
    bool material_found = false;
    u32 i;

    if (package == NULL || surface == NULL ||
        component_index >= package->component_count)
    {
        return false;
    }
    component = grCustomMetaGetComponent(package, component_index);
    if (component == NULL) {
        return false;
    }

    memset(surface, 0, sizeof(*surface));
    surface->traction_code = component->traction_code;
    surface->techable =
        (component->flags &
         GR_CUSTOM_META_COMPONENT_FLAG_NON_TECHABLE) == 0;
    for (i = 0; i < package->line_count; i++) {
        const GrCustomMetaLine* line = grCustomMetaGetLine(package, i);

        if (line == NULL || line->component_index != component_index) {
            continue;
        }
        if (!material_found) {
            surface->material = line->lo_flags & 0x00FFU;
            material_found = true;
        }
        if (!grCustomMetaLineKindMatches(
                line, GR_CUSTOM_META_LINE_FLOOR))
        {
            continue;
        }
        if (line->lo_flags & LINE_FLAG_PLATFORM) {
            surface->drop_through = 1;
        }
        if (line->prev0 < 0) {
            const GrCustomMetaVertex* vertex =
                grCustomMetaGetVertex(package, line->v0);

            if (vertex != NULL &&
                (left_line < 0 || vertex->x < left_x))
            {
                left_line = i;
                left_x = vertex->x;
            }
        }
        if (line->next0 < 0) {
            const GrCustomMetaVertex* vertex =
                grCustomMetaGetVertex(package, line->v1);

            if (vertex != NULL &&
                (right_line < 0 || vertex->x > right_x))
            {
                right_line = i;
                right_x = vertex->x;
            }
        }
    }
    if (left_line < 0 || right_line < 0) {
        for (i = 0; i < package->line_count; i++) {
            const GrCustomMetaLine* line =
                grCustomMetaGetLine(package, i);
            const GrCustomMetaVertex* v0;
            const GrCustomMetaVertex* v1;

            if (line == NULL ||
                line->component_index != component_index ||
                !grCustomMetaLineKindMatches(
                    line, GR_CUSTOM_META_LINE_FLOOR))
            {
                continue;
            }
            v0 = grCustomMetaGetVertex(package, line->v0);
            v1 = grCustomMetaGetVertex(package, line->v1);
            if (v0 != NULL &&
                (left_line < 0 || v0->x < left_x))
            {
                left_line = i;
                left_x = v0->x;
            }
            if (v1 != NULL &&
                (right_line < 0 || v1->x > right_x))
            {
                right_line = i;
                right_x = v1->x;
            }
        }
    }
    if (left_line >= 0) {
        const GrCustomMetaLine* line =
            grCustomMetaGetLine(package, left_line);

        surface->left_ledge =
            line != NULL && (line->lo_flags & LINE_FLAG_LEDGE) != 0;
    }
    if (right_line >= 0) {
        const GrCustomMetaLine* line =
            grCustomMetaGetLine(package, right_line);

        surface->right_ledge =
            line != NULL && (line->lo_flags & LINE_FLAG_LEDGE) != 0;
    }
    return grCustomMetaSurfaceStateIsValid(surface);
}

static const GrCustomMetaSurfaceState*
grCustomMetaGetRuntimeLineSurface(s32 line_id)
{
    u16 component_index;
    u16 clone_slot;

    if (!grCustomMetaCollisionStorageIsLive() ||
        line_id < 0 || grCustomMetaRuntimeStageActive == 0 ||
        grCustomMetaRuntimeCollisionInstalled != GR_CUSTOM_META_COLLISION_INSTALL_OK)
    {
        return NULL;
    }

    if ((u32) line_id >= grCustomMetaRuntimeCollisionLineCount)
    {
        return NULL;
    }

    component_index = grCustomMetaRuntimeLineComponentIndex[line_id];
    if (component_index == GR_CUSTOM_META_NO_INDEX ||
        component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS)
    {
        return NULL;
    }
    clone_slot = grCustomMetaRuntimeLineCloneSlot[line_id];
    if (clone_slot != GR_CUSTOM_META_NO_INDEX) {
        if (clone_slot >= GR_CUSTOM_META_MAX_RUNTIME_CLONES ||
            grCustomMetaRuntimeCloneSurfaceValid[clone_slot] == 0)
        {
            return NULL;
        }
        return &grCustomMetaRuntimeCloneSurface[clone_slot];
    }
    if (grCustomMetaRuntimeComponentSurfaceValid[component_index] == 0) {
        return NULL;
    }
    return &grCustomMetaRuntimeComponentSurface[component_index];
}

bool grCustomMetaLineIsTechable(s32 line_id)
{
    const GrCustomMetaSurfaceState* surface;

    surface = grCustomMetaGetRuntimeLineSurface(line_id);
    if (surface == NULL) {
        return true;
    }
    return surface->techable != 0;
}

static bool grCustomMetaTractionForCode(u16 code, f32* out)
{
    if (out == NULL || code == 0) {
        return false;
    }

    switch (code) {
    case 1:
        *out = 0.05F;
        return true;
    case 2:
        *out = 0.10F;
        return true;
    case 3:
        *out = 0.20F;
        return true;
    case 4:
        *out = 0.35F;
        return true;
    case 5:
        *out = 0.50F;
        return true;
    case 6:
        *out = 0.70F;
        return true;
    case 7:
        *out = 0.90F;
        return true;
    case 8:
        *out = 1.00F;
        return true;
    case 9:
        *out = 1.15F;
        return true;
    case 10:
        *out = 1.30F;
        return true;
    case 11:
        *out = 1.50F;
        return true;
    case 12:
        *out = 1.75F;
        return true;
    default:
        return false;
    }
}

bool grCustomMetaLineGetTraction(s32 line_id, f32* out)
{
    const GrCustomMetaSurfaceState* surface;

    surface = grCustomMetaGetRuntimeLineSurface(line_id);
    if (surface == NULL) {
        return false;
    }
    return grCustomMetaTractionForCode(surface->traction_code, out);
}

bool grCustomMetaLineHasLedge(s32 line_id, bool v0_endpoint)
{
    if (line_id < 0 ||
        (u32) line_id >= grCustomMetaRuntimeCollisionLineCount ||
        grCustomMetaGetRuntimeLineSurface(line_id) == NULL)
    {
        return true;
    }
    return (grCustomMetaRuntimeLineLedgeEndpoints[line_id] &
            (v0_endpoint ? GR_CUSTOM_META_LEDGE_ENDPOINT_V0
                         : GR_CUSTOM_META_LEDGE_ENDPOINT_V1)) != 0;
}

static bool grCustomMetaLineKindMatches(const GrCustomMetaLine* line, u16 kind)
{
    return (line->hi_flags & GR_CUSTOM_META_LINE_KIND_MASK) == kind;
}

static void grCustomMetaRuntimeCollisionClearInstall(void)
{
    grCustomMetaRuntimeCollisionInstalled = 0;
    grCustomMetaRuntimeCollisionVertexCount = 0;
    grCustomMetaRuntimeCollisionLineCount = 0;
    grCustomMetaRuntimeCollisionJointCount = 0;
}

static MapCollData* grCustomMetaRuntimeCollisionFail(u8 status)
{
    grCustomMetaRuntimeCollisionInstalled = status;
    grCustomMetaRuntimeCollisionVertexCount = 0;
    grCustomMetaRuntimeCollisionLineCount = 0;
    grCustomMetaRuntimeCollisionJointCount = 0;
    grCustomMetaRuntimeMotionFrame = 0;
    grCustomMetaRuntimeMotionClock = 0;
    grCustomMetaRuntimeMotionAppliedCount = 0;
    grCustomMetaRuntimeEditableCount = 0;
    grCustomMetaRuntimeRegisteredWrapperCount = 0;
    grCustomMetaRuntimeCloneCapacity = 0;
    grCustomMetaRuntimeActiveCloneCount = 0;
    grCustomMetaClearRuntimeVisualMotion();
    grCustomMetaClearLinkedVisuals();
    grCustomMetaReleaseCollisionStorage();
    return NULL;
}

static f32 grCustomMetaMotionLerp(u32 frame, u16 period, u16 phase)
{
    u16 wrapped;
    f32 half;

    if (period < 2) {
        return 0.0F;
    }
    wrapped = (u16) ((frame + phase) % period);
    half = (f32) period * 0.5F;
    if ((f32) wrapped <= half) {
        return (f32) wrapped / half;
    }
    return (f32) (period - wrapped) / half;
}

static void grCustomMetaMotionPosition(const GrCustomMetaHeader* package,
                                       const GrCustomMetaMotion* motion,
                                       u32 frame, f32* out_x, f32* out_y)
{
    f32 alpha;

    if (motion->type == GR_CUSTOM_META_MOTION_TYPE_PATH &&
        motion->point_count >= 2)
    {
        u16 wrapped;
        f32 scaled;
        u32 segment;
        u32 next_segment;
        const GrCustomMetaMotionPoint* p0;
        const GrCustomMetaMotionPoint* p1;

        if (motion->period < 2) {
            p0 = grCustomMetaGetMotionPoint(package, motion->point_start);
            if (p0 != NULL) {
                *out_x = p0->x;
                *out_y = p0->y;
                return;
            }
        } else {
            wrapped = (u16) ((frame + motion->phase) % motion->period);
            scaled = ((f32) wrapped * (f32) motion->point_count) /
                     (f32) motion->period;
            segment = (u32) scaled;
            if (segment >= motion->point_count) {
                segment = motion->point_count - 1;
            }
            next_segment = segment + 1;
            if (next_segment >= motion->point_count) {
                next_segment = 0;
            }
            alpha = scaled - (f32) segment;
            p0 = grCustomMetaGetMotionPoint(package,
                                            motion->point_start + segment);
            p1 = grCustomMetaGetMotionPoint(
                package, motion->point_start + next_segment);
            if (p0 != NULL && p1 != NULL) {
                *out_x = p0->x + (p1->x - p0->x) * alpha;
                *out_y = p0->y + (p1->y - p0->y) * alpha;
                return;
            }
        }
    }

    alpha = grCustomMetaMotionLerp(frame, motion->period, motion->phase);
    *out_x = motion->start_x + (motion->end_x - motion->start_x) * alpha;
    *out_y = motion->start_y + (motion->end_y - motion->start_y) * alpha;
}

/* Only the two portable moving definitions expose editable routes. */
bool grCustomMetaGetDefaultComponentMotion(u16 index, GrCustomEditMotion* out)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, index);
    const GrCustomMetaMotion* motion;
    const GrCustomMetaMotionPoint* point;
    u16 i;
    if (out == NULL) return false;
    memset(out, 0, sizeof(*out));
    if (component == NULL || (component->prototype_hash != 0x6CD0C100U &&
        component->prototype_hash != 0xD9135DE0U &&
        component->prototype_hash != 0x457C2E55U)) return false;
    if (component->motion_index == GR_CUSTOM_META_NO_INDEX) {
        const GrCustomMetaComponent* candidate;
        for (i = 0; i < package->component_count; ++i) {
            candidate = grCustomMetaGetComponent(package, i);
            if (candidate != NULL && candidate->prototype_hash == component->prototype_hash &&
                candidate->motion_index != GR_CUSTOM_META_NO_INDEX) {
                component = candidate; break;
            }
        }
    }
    motion = grCustomMetaGetMotion(package, component->motion_index);
    if (motion == NULL || motion->period < 2) return false;
    out->type = component->prototype_hash == 0x6CD0C100U ? 2 : 1;
    out->count = out->type == 2 ? motion->point_count : 2;
    if (out->count < 2 || out->count > 4 || motion->type != out->type) {
        memset(out, 0, sizeof(*out)); return false;
    }
    out->period = motion->period;
    out->phase = motion->phase;
    for (i = 0; i < out->count; ++i) {
        if (out->type == 2) {
            point = grCustomMetaGetMotionPoint(package, motion->point_start + i);
            if (point == NULL) { memset(out, 0, sizeof(*out)); return false; }
            out->points[i].x = point->x - component->x;
            out->points[i].y = point->y - component->y;
        } else {
            out->points[i].x = (i ? motion->end_x : motion->start_x) - component->x;
            out->points[i].y = (i ? motion->end_y : motion->start_y) - component->y;
        }
    }
    return true;
}
static bool grCustomMetaEditMotionIsValid(u16 source, const GrCustomEditMotion* motion)
{
    GrCustomEditMotion defaults;
    u16 i;
    if (motion == NULL || !grCustomMetaGetDefaultComponentMotion(source, &defaults)) return false;
    if (motion->type == 0) {
        if (motion->count || motion->period || motion->phase || motion->reserved) return false;
        for (i = 0; i < 4; ++i)
            if (motion->points[i].x != 0.0F || motion->points[i].y != 0.0F) return false;
        return true;
    }
    if (motion->type != defaults.type || motion->reserved || motion->count < 2 ||
        motion->count > 4 || (motion->type == 1 && motion->count != 2) ||
        motion->period < 2 || motion->phase >= motion->period) return false;
    for (i = 0; i < 4; ++i) {
        if (!(motion->points[i].x >= -GR_CUSTOM_EDIT_MOTION_LIMIT &&
              motion->points[i].x <= GR_CUSTOM_EDIT_MOTION_LIMIT &&
              motion->points[i].y >= -GR_CUSTOM_EDIT_MOTION_LIMIT &&
              motion->points[i].y <= GR_CUSTOM_EDIT_MOTION_LIMIT) ||
            (i >= motion->count && (motion->points[i].x || motion->points[i].y))) return false;
    }
    return true;
}
bool grCustomMetaSetComponentMotion(u16 index, const GrCustomEditMotion* motion)
{
    GrCustomMetaRuntimeComponent* runtime;
    if (!grCustomMetaCollisionStorageIsLive() || index >= grCustomMetaRuntimeComponentCount ||
        !grCustomMetaEditMotionIsValid(index, motion)) return false;
    runtime = &grCustomMetaRuntimeComponents[index];
    if (!grCustomMetaShapeMotionSafe(runtime->joint_id, motion)) return false;
    if (!runtime->motion_override || memcmp(&runtime->motion, motion, sizeof(*motion)))
        runtime->reset_motion_previous = 1;
    runtime->motion = *motion;
    runtime->motion_override = 1;
    return true;
}
bool grCustomMetaSetCloneMotion(u16 slot, const GrCustomEditMotion* motion)
{
    GrCustomMetaRuntimeClone* clone;
    if (!grCustomMetaCollisionStorageIsLive() || slot >= grCustomMetaRuntimeCloneCapacity) return false;
    clone = &grCustomMetaRuntimeClones[slot];
    if (!clone->active || !grCustomMetaEditMotionIsValid(clone->source_component_index, motion)) return false;
    if (!grCustomMetaShapeMotionSafe(clone->joint_id, motion)) return false;
    if (!clone->motion_override || memcmp(&clone->motion, motion, sizeof(*motion)))
        clone->reset_motion_previous = 1;
    clone->motion = *motion;
    clone->motion_override = 1;
    return true;
}
static void grCustomMetaEditMotionPosition(const GrCustomEditMotion* motion,
    u32 frame, f32* out_x, f32* out_y)
{
    f32 alpha, scaled;
    u16 start = 0, end = 1;
    if (!motion->type) { *out_x = *out_y = 0.0F; return; }
    if (motion->type == 2) {
        scaled = (f32) ((frame + motion->phase) % motion->period) *
            motion->count / motion->period;
        start = (u16) scaled;
        end = (start + 1) % motion->count;
        alpha = scaled - start;
    } else alpha = grCustomMetaMotionLerp(frame, motion->period, motion->phase);
    *out_x = motion->points[start].x + (motion->points[end].x - motion->points[start].x) * alpha;
    *out_y = motion->points[start].y + (motion->points[end].y - motion->points[start].y) * alpha;
}

bool grCustomMetaRuntimeOwnsMotionCollision(void)
{
    return grCustomMetaCollisionStorageIsLive() &&
           grCustomMetaRuntimeStageActive != 0 &&
           grCustomMetaRuntimeCollisionInstalled ==
               GR_CUSTOM_META_COLLISION_INSTALL_OK &&
           grCustomMetaRuntimeMotionCount > 0;
}

static void grCustomMetaRecordRuntimeVisualMotion(
    u32 motion_index, u16 frame, HSD_JObj* wrapper)
{
    MtxPtr world_mtx;

    if (motion_index >= GR_CUSTOM_META_MAX_RUNTIME_MOTIONS ||
        wrapper == NULL)
    {
        return;
    }
    HSD_JObjSetupMatrix(wrapper);
    world_mtx = HSD_JObjGetMtxPtr(wrapper);
    grCustomMetaRuntimeVisualMotionValid[motion_index] = 1;
    grCustomMetaRuntimeVisualMotionJObj[motion_index] = wrapper;
    grCustomMetaRuntimeVisualMotionFrame[motion_index] = frame;
    grCustomMetaRuntimeVisualMotionX[motion_index] = world_mtx[0][3];
    grCustomMetaRuntimeVisualMotionY[motion_index] = world_mtx[1][3];
}

static bool grCustomMetaLineMatchesRuntimeKind(
    const GrCustomMetaLine* line, u32 kind_index)
{
    /* Editable lines must be reclassified after rotation or reflection. */
    if (line->component_index < GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS &&
        grCustomMetaRuntimeComponents[line->component_index].joint_id >= 0)
    {
        return kind_index == 4;
    }
    switch (kind_index) {
    case 0:
        return grCustomMetaLineKindMatches(line, GR_CUSTOM_META_LINE_FLOOR);
    case 1:
        return grCustomMetaLineKindMatches(line, GR_CUSTOM_META_LINE_CEILING);
    case 2:
        return grCustomMetaLineKindMatches(
            line, GR_CUSTOM_META_LINE_RIGHT_WALL);
    case 3:
        return grCustomMetaLineKindMatches(
            line, GR_CUSTOM_META_LINE_LEFT_WALL);
    default:
        return !grCustomMetaLineKindMatches(
                   line, GR_CUSTOM_META_LINE_FLOOR) &&
               !grCustomMetaLineKindMatches(
                   line, GR_CUSTOM_META_LINE_CEILING) &&
               !grCustomMetaLineKindMatches(
                   line, GR_CUSTOM_META_LINE_RIGHT_WALL) &&
               !grCustomMetaLineKindMatches(
                   line, GR_CUSTOM_META_LINE_LEFT_WALL);
    }
}

static s16 grCustomMetaJointForPackageLine(
    const GrCustomMetaLine* line, s16 residual_joint)
{
    s16 joint_id;

    if (line->component_index == GR_CUSTOM_META_NO_INDEX) {
        return residual_joint;
    }
    if (line->component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS) {
        return -1;
    }
    joint_id =
        grCustomMetaRuntimeComponents[line->component_index].joint_id;
    return joint_id >= 0 ? joint_id : residual_joint;
}

static s16 grCustomMetaRuntimeVertexForPackageVertex(
    s16 joint_id, u16 package_vertex_index)
{
    MapJoint* joint;
    s32 end;
    s32 i;

    if (joint_id < 0 ||
        joint_id >= GR_CUSTOM_META_MAX_RUNTIME_JOINTS)
    {
        return -1;
    }
    joint = grCustomMetaOriginalJoint(joint_id);
    end = joint->vtx_start + joint->vtx_count;
    for (i = joint->vtx_start; i < end; i++) {
        if (grCustomMetaRuntimeVertexPackageIndex[i] ==
            package_vertex_index)
        {
            return (s16) i;
        }
    }
    return -1;
}

static bool grCustomMetaBuildJointVertices(
    const GrCustomMetaHeader* package, s16 joint_id, u16 component_index,
    s16 source_joint_id, u16* vertex_count)
{
    const GrCustomMetaComponent* component = NULL;
    u16 package_vertex_by_local[GR_CUSTOM_META_MAX_RUNTIME_VERTICES];
    u16 local_count = 0;
    u32 i;

    if (component_index != GR_CUSTOM_META_NO_INDEX) {
        component = grCustomMetaGetComponent(package, component_index);
        if (component == NULL) {
            return false;
        }
    }
    if (source_joint_id >= 0) {
        MapJoint* source_joint = &grCustomMetaRuntimeJoints[source_joint_id];

        for (i = 0; i < source_joint->vtx_count; i++) {
            package_vertex_by_local[local_count++] =
                grCustomMetaRuntimeVertexPackageIndex[
                    source_joint->vtx_start + i];
        }
    } else {
        for (i = 0; i < package->line_count; i++) {
            const GrCustomMetaLine* line = grCustomMetaGetLine(package, i);
            u16 endpoints[2];
            u32 endpoint;

            bool matches_component;

            if (line == NULL) {
                continue;
            }
            if (component_index == GR_CUSTOM_META_NO_INDEX) {
                matches_component =
                    line->component_index == GR_CUSTOM_META_NO_INDEX ||
                    (line->component_index <
                         GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS &&
                     grCustomMetaRuntimeComponents[line->component_index]
                             .joint_id < 0);
            } else {
                matches_component =
                    line->component_index == component_index;
            }
            if (!matches_component) {
                continue;
            }
            endpoints[0] = line->v0;
            endpoints[1] = line->v1;
            for (endpoint = 0; endpoint < 2; endpoint++) {
                u32 existing;
                bool seen = false;

                for (existing = 0; existing < local_count; existing++) {
                    if (package_vertex_by_local[existing] ==
                        endpoints[endpoint])
                    {
                        seen = true;
                        break;
                    }
                }
                if (!seen) {
                    if (local_count >=
                        GR_CUSTOM_META_MAX_RUNTIME_VERTICES)
                    {
                        return false;
                    }
                    package_vertex_by_local[local_count++] =
                        endpoints[endpoint];
                }
            }
        }
    }

    if ((u32) *vertex_count + local_count >
        GR_CUSTOM_META_MAX_RUNTIME_VERTICES)
    {
        return false;
    }
    grCustomMetaRuntimeJoints[joint_id].vtx_start = *vertex_count;
    grCustomMetaRuntimeJoints[joint_id].vtx_count = local_count;
    for (i = 0; i < local_count; i++) {
        const GrCustomMetaVertex* vertex =
            grCustomMetaGetVertex(package, package_vertex_by_local[i]);
        f32 x;
        f32 y;

        if (vertex == NULL) {
            return false;
        }
        x = vertex->x;
        y = vertex->y;
        if (component != NULL &&
            component->motion_index != GR_CUSTOM_META_NO_INDEX)
        {
            x += component->x;
            y += component->y;
        }
        grCustomMetaRuntimeVerts[*vertex_count + i].x = x;
        grCustomMetaRuntimeVerts[*vertex_count + i].y = y;
        grCustomMetaRuntimeVertexPackageIndex[*vertex_count + i] =
            package_vertex_by_local[i];
    }
    *vertex_count += local_count;
    return local_count != 0;
}

static s16 grCustomMetaFindRuntimeLine(u16 package_line_index,
                                      u16 clone_slot, u16 line_count)
{
    u32 i;

    for (i = 0; i < line_count; i++) {
        if (grCustomMetaRuntimeLinePackageIndex[i] ==
                package_line_index &&
            grCustomMetaRuntimeLineCloneSlot[i] == clone_slot)
        {
            return (s16) i;
        }
    }
    return -1;
}

static bool grCustomMetaAppendRuntimeLine(
    const GrCustomMetaHeader* package, u16 package_line_index, s16 joint_id,
    u16 component_index, u16 clone_slot, u16* line_count)
{
    const GrCustomMetaLine* line =
        grCustomMetaGetLine(package, package_line_index);
    MapLine* runtime_line;
    s16 v0;
    s16 v1;

    if (line == NULL || *line_count >= GR_CUSTOM_META_MAX_RUNTIME_LINES) {
        return false;
    }
    v0 = grCustomMetaRuntimeVertexForPackageVertex(joint_id, line->v0);
    v1 = grCustomMetaRuntimeVertexForPackageVertex(joint_id, line->v1);
    if (v0 < 0 || v1 < 0) {
        return false;
    }

    runtime_line = &grCustomMetaRuntimeLines[*line_count];
    runtime_line->v0_idx = v0;
    runtime_line->v1_idx = v1;
    runtime_line->prev_id0 = line->prev0;
    runtime_line->next_id0 = line->next0;
    runtime_line->prev_id1 = -1;
    runtime_line->next_id1 = -1;
    runtime_line->hi_flags = line->hi_flags;
    runtime_line->lo_flags = line->lo_flags;
    grCustomMetaRuntimeLinePackageIndex[*line_count] = package_line_index;
    grCustomMetaRuntimeLineComponentIndex[*line_count] = component_index;
    grCustomMetaRuntimeLineCloneSlot[*line_count] = clone_slot;
    grCustomMetaRuntimeLineJointIndex[*line_count] = joint_id;
    (*line_count)++;
    return true;
}

static bool grCustomMetaRuntimeLineTargetsSurface(
    u16 line_index, u16 component_index, u16 clone_slot)
{
    return line_index < grCustomMetaRuntimeCollisionLineCount &&
           grCustomMetaShapeLineActive(line_index) &&
           grCustomMetaRuntimeLineComponentIndex[line_index] ==
               component_index &&
           grCustomMetaRuntimeLineCloneSlot[line_index] == clone_slot;
}

static f32 grCustomMetaRuntimeLineEndpointX(u16 line_index,
                                            bool v0_endpoint)
{
    const MapLine* line = &grCustomMetaRuntimeLines[line_index];
    u16 vertex_index =
        v0_endpoint ? line->v0_idx : line->v1_idx;
    CollVtx* coll_vtx = NULL;

    if (grCustomMetaRuntimeCollisionInstalled ==
        GR_CUSTOM_META_COLLISION_INSTALL_OK)
    {
        coll_vtx = mpGetGroundCollVtx();
    }
    if (coll_vtx != NULL) {
        return coll_vtx[vertex_index].pos.x;
    }
    return grCustomMetaRuntimeVerts[vertex_index].x;
}

static bool grCustomMetaApplySurfaceToLines(
    u16 component_index, u16 clone_slot,
    const GrCustomMetaSurfaceState* surface)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    u16 overrides;
    s32 left_line = -1;
    s32 right_line = -1;
    bool left_v0 = true;
    bool right_v0 = false;
    f32 left_x = 0.0F;
    f32 right_x = 0.0F;
    u16 start = 0, end = grCustomMetaRuntimeCollisionLineCount;
    u16 i;

    if (package == NULL || !grCustomMetaSurfaceStateIsValid(surface) ||
        component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS ||
        (clone_slot != GR_CUSTOM_META_NO_INDEX &&
         clone_slot >= grCustomMetaRuntimeCloneCapacity))
    {
        return false;
    }
    overrides = clone_slot == GR_CUSTOM_META_NO_INDEX
        ? grCustomMetaRuntimeComponents[component_index].surface_overrides
        : grCustomMetaRuntimeClones[clone_slot].surface_overrides;
    /* A published shaped owner has one contiguous live arena. Preserve the
     * full scan for original/reset geometry and any inconsistent range. */
    grCustomMetaShapeSurfaceRange(component_index, clone_slot, &start, &end);

    for (i = start; i < end; i++) {
        MapLine* line = &grCustomMetaRuntimeLines[i];
        const GrCustomMetaLine* source;

        if (!grCustomMetaRuntimeLineTargetsSurface(
                i, component_index, clone_slot))
        {
            continue;
        }
        source = grCustomMetaGetLine(package, grCustomMetaRuntimeLinePackageIndex[i]);
        if (source == NULL) { continue; } /* Unassigned clone capacity. */
        /* Restore native per-line values on every application, including
         * undo and return to NATIVE after a uniform property override. */
        line->lo_flags = (line->lo_flags &
            (u16) ~(0x00FFU | LINE_FLAG_PLATFORM | LINE_FLAG_LEDGE)) |
            (source->lo_flags & (0x00FFU | LINE_FLAG_PLATFORM | LINE_FLAG_LEDGE));
        if (overrides & GR_CUSTOM_META_SURFACE_OVERRIDE_MATERIAL) {
            line->lo_flags =
                (line->lo_flags & (u16) ~0x00FFU) |
                (surface->material & 0x00FFU);
        }
        grCustomMetaRuntimeLineLedgeEndpoints[i] =
            (line->lo_flags & LINE_FLAG_LEDGE)
                ? grCustomMetaShapeLineEndpoints(i)
                : 0;
        if ((line->hi_flags & GR_CUSTOM_META_LINE_KIND_MASK) !=
            GR_CUSTOM_META_LINE_FLOOR)
        {
            continue;
        }
        if (overrides & GR_CUSTOM_META_SURFACE_OVERRIDE_DROP_THROUGH) {
            if (surface->drop_through) {
                line->lo_flags |= LINE_FLAG_PLATFORM;
            } else {
                line->lo_flags &= (u16) ~LINE_FLAG_PLATFORM;
            }
        }
        if (!(overrides & (GR_CUSTOM_META_SURFACE_OVERRIDE_LEFT_LEDGE |
                           GR_CUSTOM_META_SURFACE_OVERRIDE_RIGHT_LEDGE))) {
            continue;
        }
        if (line->prev_id0 < 0) {
            f32 x = grCustomMetaRuntimeLineEndpointX(i, true);

            if (left_line < 0 || x < left_x) {
                left_line = i;
                left_v0 = true;
                left_x = x;
            }
        }
        if (line->next_id0 < 0) {
            f32 x = grCustomMetaRuntimeLineEndpointX(i, false);

            if (right_line < 0 || x > right_x) {
                right_line = i;
                right_v0 = false;
                right_x = x;
            }
        }
    }

    if (!(overrides & (GR_CUSTOM_META_SURFACE_OVERRIDE_LEFT_LEDGE |
                       GR_CUSTOM_META_SURFACE_OVERRIDE_RIGHT_LEDGE))) {
        return true;
    }
    if (left_line < 0 || right_line < 0) {
        for (i = start; i < end; i++) {
            const MapLine* line = &grCustomMetaRuntimeLines[i];
            f32 x;

            if (!grCustomMetaRuntimeLineTargetsSurface(
                    i, component_index, clone_slot) ||
                (line->hi_flags & GR_CUSTOM_META_LINE_KIND_MASK) !=
                    GR_CUSTOM_META_LINE_FLOOR)
            {
                continue;
            }
            x = grCustomMetaRuntimeLineEndpointX(i, true);
            if (left_line < 0 || x < left_x) {
                left_line = i;
                left_v0 = true;
                left_x = x;
            }
            if (right_line < 0 || x > right_x) {
                right_line = i;
                right_v0 = true;
                right_x = x;
            }
            x = grCustomMetaRuntimeLineEndpointX(i, false);
            if (left_line < 0 || x < left_x) {
                left_line = i;
                left_v0 = false;
                left_x = x;
            }
            if (right_line < 0 || x > right_x) {
                right_line = i;
                right_v0 = false;
                right_x = x;
            }
        }
    }

    if ((overrides & GR_CUSTOM_META_SURFACE_OVERRIDE_LEFT_LEDGE) && left_line >= 0) {
        u8 bit = left_v0 ? GR_CUSTOM_META_LEDGE_ENDPOINT_V0
                        : GR_CUSTOM_META_LEDGE_ENDPOINT_V1;
        if (surface->left_ledge) {
            grCustomMetaRuntimeLineLedgeEndpoints[left_line] |= bit;
        } else {
            grCustomMetaRuntimeLineLedgeEndpoints[left_line] &= (u8) ~bit;
        }
    }
    if ((overrides & GR_CUSTOM_META_SURFACE_OVERRIDE_RIGHT_LEDGE) && right_line >= 0) {
        u8 bit = right_v0 ? GR_CUSTOM_META_LEDGE_ENDPOINT_V0
                         : GR_CUSTOM_META_LEDGE_ENDPOINT_V1;
        if (surface->right_ledge) {
            grCustomMetaRuntimeLineLedgeEndpoints[right_line] |= bit;
        } else {
            grCustomMetaRuntimeLineLedgeEndpoints[right_line] &= (u8) ~bit;
        }
    }
    for (i = start; i < end; i++) {
        MapLine* line = &grCustomMetaRuntimeLines[i];
        if (!grCustomMetaRuntimeLineTargetsSurface(i, component_index, clone_slot)) {
            continue;
        }
        if (grCustomMetaRuntimeLineLedgeEndpoints[i]) {
            line->lo_flags |= LINE_FLAG_LEDGE;
        } else {
            line->lo_flags &= (u16) ~LINE_FLAG_LEDGE;
        }
    }
    return true;
}

static bool grCustomMetaSetJointLineRange(s16 joint_id, u32 kind_index,
                                          s16 kind_start, s16 kind_count)
{
    MapJoint* joint = &grCustomMetaRuntimeJoints[joint_id];
    s16 start = 0;
    s16 count = 0;
    bool closed = false;
    s32 i;

    for (i = kind_start; i < kind_start + kind_count; i++) {
        if (grCustomMetaRuntimeLineJointIndex[i] == joint_id) {
            if (closed) {
                return false;
            }
            if (count == 0) {
                start = i;
            }
            count++;
        } else if (count != 0) {
            closed = true;
        }
    }

    switch (kind_index) {
    case 0:
        joint->ranges[MapLineGroup_Floor].start = start;
        joint->ranges[MapLineGroup_Floor].count = count;
        break;
    case 1:
        joint->ranges[MapLineGroup_Ceiling].start = start;
        joint->ranges[MapLineGroup_Ceiling].count = count;
        break;
    case 2:
        joint->ranges[MapLineGroup_RightWall].start = start;
        joint->ranges[MapLineGroup_RightWall].count = count;
        break;
    case 3:
        joint->ranges[MapLineGroup_LeftWall].start = start;
        joint->ranges[MapLineGroup_LeftWall].count = count;
        break;
    default:
        joint->ranges[MapLineGroup_Dynamic].start = start;
        joint->ranges[MapLineGroup_Dynamic].count = count;
        break;
    }
    return true;
}

static void grCustomMetaSetJointBounds(s16 joint_id)
{
    MapJoint* joint = &grCustomMetaRuntimeJoints[joint_id];
    f32 left = 1000000.0F;
    f32 right = -1000000.0F;
    f32 top = -1000000.0F;
    f32 bottom = 1000000.0F;
    s32 end = joint->vtx_start + joint->vtx_count;
    s32 i;

    for (i = joint->vtx_start; i < end; i++) {
        GR_CUSTOM_DISC_VEC2* vertex = &grCustomMetaRuntimeVerts[i];

        if (vertex->x < left) {
            left = vertex->x;
        }
        if (vertex->x > right) {
            right = vertex->x;
        }
        if (vertex->y < bottom) {
            bottom = vertex->y;
        }
        if (vertex->y > top) {
            top = vertex->y;
        }
    }
    joint->left_bound = left - 8.0F;
    joint->bottom_bound = bottom - 8.0F;
    joint->right_bound = right + 8.0F;
    joint->top_bound = top + 8.0F;
}

static void grCustomMetaReserveClonePool(
    const GrCustomMetaHeader* package, u16* vertex_count,
    u16* clone_line_count, u16* joint_count)
{
    u16 max_vertices = 2;
    u16 max_lines = 1;
    u16 i;

    for (i = 0; i < package->component_count; i++) {
        const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, i);
        s16 joint_id = grCustomMetaRuntimeComponents[i].joint_id;
        if (component == NULL ||
            (component->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WRAPPER) == 0)
        {
            continue;
        }
        if (joint_id >= 0 && grCustomMetaRuntimeJoints[joint_id].vtx_count > max_vertices) {
            max_vertices = grCustomMetaRuntimeJoints[joint_id].vtx_count;
        }
        if (component->collision_count > max_lines) { max_lines = component->collision_count; }
    }
    while (grCustomMetaRuntimeCloneCapacity < GR_CUSTOM_META_MAX_RUNTIME_CLONES &&
           (u32) *vertex_count + max_vertices <= GR_CUSTOM_META_MAX_RUNTIME_VERTICES &&
           (u32) package->line_count + *clone_line_count + max_lines <= GR_CUSTOM_META_MAX_RUNTIME_LINES &&
           *joint_count < GR_CUSTOM_META_MAX_RUNTIME_JOINTS)
    {
        GrCustomMetaRuntimeClone* clone = &grCustomMetaRuntimeClones[grCustomMetaRuntimeCloneCapacity++];
        MapJoint* joint = &grCustomMetaRuntimeJoints[*joint_count];
        clone->source_component_index = GR_CUSTOM_META_NO_INDEX;
        clone->joint_id = (*joint_count)++;
        clone->reserved = 1;
        clone->vertex_capacity = max_vertices;
        clone->line_capacity = max_lines;
        joint->vtx_start = *vertex_count;
        joint->vtx_count = max_vertices;
        for (i = 0; i < max_vertices; i++) {
            grCustomMetaRuntimeVerts[*vertex_count + i].x = (f32) i;
            grCustomMetaRuntimeVerts[*vertex_count + i].y = 0.0F;
        }
        *vertex_count += max_vertices;
        *clone_line_count += max_lines;
    }
}

MapCollData* grCustomMetaBuildActiveStageCollision(void)
{
    const GrCustomMetaHeader* package;
    s16 residual_joint = -1;
    s16 kind_starts[5];
    s16 kind_counts[5];
    u16 vertex_count = 0;
    u16 line_count = 0;
    u16 joint_count = 0;
    u16 clone_line_count = 0;
    u32 i;
    u32 kind_index;
    u32 runtime_joint_index;
    bool has_residual = false;

    if (grCustomMetaCollisionStorageIsLive() &&
        grCustomMetaRuntimeCollisionInstalled ==
        GR_CUSTOM_META_COLLISION_INSTALL_OK)
    {
        return &grCustomMetaRuntimeCollData;
    }
    grCustomMetaRuntimeCollisionClearInstall();
    grCustomMetaClearActors();

    if (!grCustomMetaBeginActiveStageRuntime()) {
        return grCustomMetaRuntimeCollisionFail(
            GR_CUSTOM_META_COLLISION_FAIL_NO_ACTIVE_PACKAGE);
    }
    package = grCustomMetaGetActiveStagePackage();
    if (package == NULL || package->vertex_count == 0 ||
        package->line_count == 0 ||
        package->component_count > GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS ||
        package->vertex_count > GR_CUSTOM_META_MAX_PACKAGE_VERTICES ||
        package->line_count > GR_CUSTOM_META_MAX_PACKAGE_LINES)
    {
        return grCustomMetaRuntimeCollisionFail(
            package != NULL &&
                    package->component_count >
                        GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS
                ? GR_CUSTOM_META_COLLISION_FAIL_TOO_MANY_COMPONENTS
                : GR_CUSTOM_META_COLLISION_FAIL_INVALID_COUNTS);
    }

    if (!grCustomMetaEnsureCollisionStorage()) {
        return grCustomMetaRuntimeCollisionFail(
            GR_CUSTOM_META_COLLISION_FAIL_ALLOCATION);
    }

    grCustomMetaRuntimeEditableCount = 0;
    grCustomMetaRuntimeRegisteredWrapperCount = 0;
    grCustomMetaRuntimeCloneCapacity = 0;
    grCustomMetaRuntimeActiveCloneCount = 0;
    grCustomMetaClearLinkedVisuals();
    grCustomMetaClearRuntimeComponentState();
    memset(grCustomMetaRuntimeJointMirrored, 0,
           sizeof(grCustomMetaCollisionStorage->joint_mirrored));

    for (i = 0; i < package->component_count; i++) {
        const GrCustomMetaComponent* component =
            grCustomMetaGetComponent(package, i);
        GrCustomMetaRuntimeComponent* runtime_component =
            &grCustomMetaRuntimeComponents[i];

        if (component == NULL) {
            return grCustomMetaRuntimeCollisionFail(
                GR_CUSTOM_META_COLLISION_FAIL_BAD_OWNER);
        }
        runtime_component->edit_x = component->x;
        runtime_component->edit_y = component->y;
        runtime_component->edit_rotation = component->rotation;
        runtime_component->edit_scale_x = component->scale_x;
        runtime_component->edit_scale_y = component->scale_y;
        if ((component->flags &
             GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WRAPPER) != 0)
        {
            grCustomMetaRuntimeEditableCount++;
        }
        if (component->collision_count == 0 ||
            ((component->flags &
              GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WRAPPER) == 0 &&
             component->motion_index == GR_CUSTOM_META_NO_INDEX))
        {
            continue;
        }
        if (joint_count >= GR_CUSTOM_META_MAX_RUNTIME_JOINTS) {
            return grCustomMetaRuntimeCollisionFail(
                GR_CUSTOM_META_COLLISION_FAIL_RUNTIME_CAPACITY);
        }
        runtime_component->joint_id = joint_count;
        if (!grCustomMetaBuildJointVertices(
                package, joint_count, i, -1, &vertex_count))
        {
            return grCustomMetaRuntimeCollisionFail(
                GR_CUSTOM_META_COLLISION_FAIL_RUNTIME_CAPACITY);
        }
        joint_count++;
    }

    for (i = 0; i < package->line_count; i++) {
        const GrCustomMetaLine* line = grCustomMetaGetLine(package, i);

        if (line == NULL) {
            return grCustomMetaRuntimeCollisionFail(
                GR_CUSTOM_META_COLLISION_FAIL_BAD_LINE);
        }
        if (line->component_index == GR_CUSTOM_META_NO_INDEX ||
            (line->component_index < package->component_count &&
             grCustomMetaRuntimeComponents[line->component_index].joint_id <
                 0))
        {
            has_residual = true;
        } else if (line->component_index >= package->component_count ||
                   grCustomMetaRuntimeComponents[line->component_index]
                           .joint_id < 0)
        {
            return grCustomMetaRuntimeCollisionFail(
                GR_CUSTOM_META_COLLISION_FAIL_BAD_OWNER);
        }
    }
    if (has_residual) {
        if (joint_count >= GR_CUSTOM_META_MAX_RUNTIME_JOINTS) {
            return grCustomMetaRuntimeCollisionFail(
                GR_CUSTOM_META_COLLISION_FAIL_RUNTIME_CAPACITY);
        }
        residual_joint = joint_count;
        if (!grCustomMetaBuildJointVertices(
                package, joint_count, GR_CUSTOM_META_NO_INDEX, -1,
                &vertex_count))
        {
            return grCustomMetaRuntimeCollisionFail(
                GR_CUSTOM_META_COLLISION_FAIL_RUNTIME_CAPACITY);
        }
        joint_count++;
    }

    /* Preallocate storage once; assign its prototype only when acquired. */
    grCustomMetaReserveClonePool(package, &vertex_count, &clone_line_count,
                                 &joint_count);

    for (kind_index = 0; kind_index < 5; kind_index++) {
        kind_starts[kind_index] = line_count;
        for (runtime_joint_index = 0; runtime_joint_index < joint_count;
             runtime_joint_index++)
        {
            for (i = 0; i < package->line_count; i++) {
                const GrCustomMetaLine* line =
                    grCustomMetaGetLine(package, i);
                s16 joint_id;

                if (line == NULL ||
                    !grCustomMetaLineMatchesRuntimeKind(line, kind_index))
                {
                    continue;
                }
                joint_id =
                    grCustomMetaJointForPackageLine(line, residual_joint);
                if (joint_id != runtime_joint_index) {
                    continue;
                }
                if (!grCustomMetaAppendRuntimeLine(
                        package, i, joint_id, line->component_index,
                        GR_CUSTOM_META_NO_INDEX, &line_count))
                {
                    return grCustomMetaRuntimeCollisionFail(
                        GR_CUSTOM_META_COLLISION_FAIL_RUNTIME_CAPACITY);
                }
            }
            for (i = 0; i < grCustomMetaRuntimeCloneCapacity; i++) {
                GrCustomMetaRuntimeClone* clone =
                    &grCustomMetaRuntimeClones[i];
                u16 j;

                if (kind_index != 4 || clone->joint_id != runtime_joint_index) {
                    continue;
                }
                clone->line_start = line_count;
                for (j = 0; j < clone->line_capacity; j++) {
                    MapLine* line = &grCustomMetaRuntimeLines[line_count];
                    memset(line, 0, sizeof(*line));
                    line->v0_idx = grCustomMetaRuntimeJoints[clone->joint_id].vtx_start;
                    line->v1_idx = line->v0_idx + 1;
                    line->prev_id0 = line->next_id0 = -1;
                    line->prev_id1 = line->next_id1 = -1;
                    line->hi_flags = GR_CUSTOM_META_LINE_FLOOR;
                    grCustomMetaRuntimeLinePackageIndex[line_count] = GR_CUSTOM_META_NO_INDEX;
                    grCustomMetaRuntimeLineComponentIndex[line_count] = GR_CUSTOM_META_NO_INDEX;
                    grCustomMetaRuntimeLineCloneSlot[line_count] = i;
                    grCustomMetaRuntimeLineJointIndex[line_count++] = clone->joint_id;
                }
            }
        }
        kind_counts[kind_index] =
            line_count - kind_starts[kind_index];
    }

    for (i = 0; i < line_count; i++) {
        const GrCustomMetaLine* source_line =
            grCustomMetaGetLine(
                package, grCustomMetaRuntimeLinePackageIndex[i]);
        u16 clone_slot = grCustomMetaRuntimeLineCloneSlot[i];

        if (clone_slot != GR_CUSTOM_META_NO_INDEX) { continue; }

        if (source_line == NULL) {
            return grCustomMetaRuntimeCollisionFail(
                GR_CUSTOM_META_COLLISION_FAIL_BAD_LINE);
        }
        grCustomMetaRuntimeLines[i].prev_id0 =
            source_line->prev0 < 0
                ? -1
                : grCustomMetaFindRuntimeLine(
                      source_line->prev0, clone_slot, line_count);
        grCustomMetaRuntimeLines[i].next_id0 =
            source_line->next0 < 0
                ? -1
                : grCustomMetaFindRuntimeLine(
                      source_line->next0, clone_slot, line_count);
    }

    for (i = 0; i < joint_count; i++) {
        for (kind_index = 0; kind_index < 5; kind_index++) {
            if (!grCustomMetaSetJointLineRange(
                    i, kind_index, kind_starts[kind_index],
                    kind_counts[kind_index]))
            {
                return grCustomMetaRuntimeCollisionFail(
                    GR_CUSTOM_META_COLLISION_FAIL_JOINT_RANGES);
            }
        }
        grCustomMetaSetJointBounds(i);
    }

    GR_CUSTOM_DP_SET(grCustomMetaRuntimeCollData.verts, grCustomMetaRuntimeVerts);
    grCustomMetaRuntimeCollData.vert_count = vertex_count;
    GR_CUSTOM_DP_SET(grCustomMetaRuntimeCollData.lines, grCustomMetaRuntimeLines);
    grCustomMetaRuntimeCollData.line_count = line_count;
    grCustomMetaRuntimeCollData.ranges[MapLineGroup_Floor].start = kind_starts[0];
    grCustomMetaRuntimeCollData.ranges[MapLineGroup_Floor].count = kind_counts[0];
    grCustomMetaRuntimeCollData.ranges[MapLineGroup_Ceiling].start = kind_starts[1];
    grCustomMetaRuntimeCollData.ranges[MapLineGroup_Ceiling].count = kind_counts[1];
    grCustomMetaRuntimeCollData.ranges[MapLineGroup_RightWall].start = kind_starts[2];
    grCustomMetaRuntimeCollData.ranges[MapLineGroup_RightWall].count = kind_counts[2];
    grCustomMetaRuntimeCollData.ranges[MapLineGroup_LeftWall].start = kind_starts[3];
    grCustomMetaRuntimeCollData.ranges[MapLineGroup_LeftWall].count = kind_counts[3];
    grCustomMetaRuntimeCollData.ranges[MapLineGroup_Dynamic].start = kind_starts[4];
    grCustomMetaRuntimeCollData.ranges[MapLineGroup_Dynamic].count = kind_counts[4];
    GR_CUSTOM_DP_SET(grCustomMetaRuntimeCollData.joints, grCustomMetaRuntimeJoints);
    grCustomMetaRuntimeCollData.joint_count = joint_count;
    grCustomMetaRuntimeCollData.x2C = 0;

    grCustomMetaRuntimeCollisionVertexCount = vertex_count;
    grCustomMetaRuntimeCollisionLineCount = line_count;
    grCustomMetaRuntimeCollisionJointCount = joint_count;
    for (i = 0; i < package->component_count; i++) {
        GrCustomMetaSurfaceState surface;

        if (!grCustomMetaInitSurfaceFromPackage(package, i, &surface)) {
            return grCustomMetaRuntimeCollisionFail(
                GR_CUSTOM_META_COLLISION_FAIL_BAD_OWNER);
        }
        grCustomMetaRuntimeComponents[i].base_surface = surface;
        grCustomMetaRuntimeComponentSurface[i] = surface;
        grCustomMetaRuntimeComponentSurfaceValid[i] = 1;
        if (!grCustomMetaApplySurfaceToLines(
                i, GR_CUSTOM_META_NO_INDEX, &surface))
        {
            return grCustomMetaRuntimeCollisionFail(
                GR_CUSTOM_META_COLLISION_FAIL_BAD_OWNER);
        }
    }
    for (i = 0; i < grCustomMetaRuntimeCloneCapacity; i++) {
        GrCustomMetaRuntimeClone* clone =
            &grCustomMetaRuntimeClones[i];

        memset(&clone->base_surface, 0, sizeof(clone->base_surface));
        grCustomMetaRuntimeCloneSurface[i] = clone->base_surface;
        grCustomMetaRuntimeCloneSurfaceValid[i] = 0;
    }
    grCustomMetaRuntimeCollisionInstalled = GR_CUSTOM_META_COLLISION_INSTALL_OK;
    grCustomMetaRuntimeMotionFrame = 0;
    grCustomMetaRuntimeMotionClock = 0;
    grCustomMetaRuntimeMotionAppliedCount = 0;
    return &grCustomMetaRuntimeCollData;
}

/* Each clone owns its authored transform. Motion supplies only the offset
 * from the prototype's origin, so cloning a hidden palette item cannot pull
 * the instance back to the palette or inherit another instance's edits. */
static u16 grCustomMetaUpdateCloneMotion(const GrCustomMetaHeader* package,
                                         u32 frame)
{
    u16 applied = 0;
    u16 i;

    for (i = 0; i < grCustomMetaRuntimeCloneCapacity; i++) {
        GrCustomMetaRuntimeClone* clone = &grCustomMetaRuntimeClones[i];
        const GrCustomMetaComponent* component;
        const GrCustomMetaMotion* motion;
        f32 x;
        f32 y;

        if (!clone->active || clone->hidden) {
            continue;
        }
        component = grCustomMetaGetComponent(package,
                                             clone->source_component_index);
        if (component == NULL) continue;
        motion = grCustomMetaGetMotion(package, component->motion_index);
        if (motion == NULL && !clone->motion_override) continue;
        if (clone->motion_override) {
            grCustomMetaEditMotionPosition(&clone->motion, frame, &x, &y);
            x += component->x; y += component->y;
        } else grCustomMetaMotionPosition(package, motion, frame, &x, &y);
        if (grCustomMetaApplyWrapperTransformInternal(
                clone->wrapper, clone->joint_id, component, clone->base_x,
                clone->base_y, clone->base_rotation, clone->base_scale_x,
                clone->base_scale_y, clone->edit_x + x - component->x,
                clone->edit_y + y - component->y, clone->edit_rotation,
                clone->edit_scale_x, clone->edit_scale_y,
                clone->reset_motion_previous))
        {
            clone->reset_motion_previous = 0;
            applied++;
        }
    }
    return applied;
}

#include "grcustomhazard.inc"

void grCustomMetaUpdateActiveStageMotion(void)
{
    const GrCustomMetaHeader* package;
    CollVtx* coll_vtx;
    f32 scale;
    u32 component_index;
    u16 applied = 0;

    if (!grCustomMetaCollisionStorageIsLive() ||
        grCustomMetaRuntimeStageActive == 0 ||
        grCustomMetaRuntimeCollisionInstalled != GR_CUSTOM_META_COLLISION_INSTALL_OK)
    {
        return;
    }

    package = grCustomMetaGetActiveStagePackage();
    if (package == NULL ||
        package->vertex_count > GR_CUSTOM_META_MAX_PACKAGE_VERTICES)
    {
        grCustomMetaRuntimeMotionAppliedCount = 0;
        return;
    }

    coll_vtx = mpGetGroundCollVtx();
    if (coll_vtx == NULL) {
        grCustomMetaRuntimeMotionAppliedCount = 0;
        return;
    }

    scale = Ground_801C0498();

    for (component_index = 0; component_index < package->component_count; component_index++) {
        const GrCustomMetaMotion* motion;
        const GrCustomMetaComponent* component;
        GrCustomMetaRuntimeComponent* runtime_component;
        f32 motion_x;
        f32 motion_y;
        MapJoint* joint;
        s32 vertex_index;
        s32 vertex_end;

        component = grCustomMetaGetComponent(package, component_index);
        if (component == NULL) continue;
        motion = grCustomMetaGetMotion(package, component->motion_index);
        runtime_component = &grCustomMetaRuntimeComponents[component_index];
        if (motion == NULL && !runtime_component->motion_override) continue;
        if (component == NULL ||
            (!runtime_component->registered &&
             (component->collision_start == GR_CUSTOM_META_NO_INDEX ||
              component->collision_count == 0 ||
              runtime_component->joint_id < 0)))
        {
            continue;
        }
        if (runtime_component->motion_override) {
            grCustomMetaEditMotionPosition(&runtime_component->motion,
                grCustomMetaRuntimeMotionClock, &motion_x, &motion_y);
            motion_x += component->x; motion_y += component->y;
        } else {
            grCustomMetaMotionPosition(package, motion,
                grCustomMetaRuntimeMotionClock, &motion_x, &motion_y);
        }
        if ((component->flags & GR_CUSTOM_META_COMPONENT_FLAG_VISUAL) != 0 &&
            !runtime_component->registered)
        {
            continue;
        }
        if (runtime_component->registered) {
            if (grCustomMetaApplyWrapperTransformInternal(
                    runtime_component->wrapper,
                    runtime_component->joint_id, component,
                    runtime_component->base_x, runtime_component->base_y,
                    runtime_component->base_rotation,
                    runtime_component->base_scale_x,
                    runtime_component->base_scale_y,
                    motion_x + runtime_component->edit_x - component->x,
                    motion_y + runtime_component->edit_y - component->y,
                    runtime_component->edit_rotation,
                    runtime_component->edit_scale_x,
                    runtime_component->edit_scale_y,
                    runtime_component->reset_motion_previous))
            {
                runtime_component->reset_motion_previous = 0;
                grCustomMetaRecordRuntimeVisualMotion(
                    component->motion_index, grCustomMetaRuntimeMotionFrame,
                    runtime_component->wrapper);
                applied++;
            }
            continue;
        }

        joint = &grCustomMetaRuntimeJoints[runtime_component->joint_id];
        vertex_end = joint->vtx_start + joint->vtx_count;
        for (vertex_index = joint->vtx_start;
             vertex_index < vertex_end; vertex_index++)
        {
            const GrCustomMetaVertex* vertex =
                grCustomMetaGetVertex(
                    package,
                    grCustomMetaRuntimeVertexPackageIndex[vertex_index]);

            if (vertex == NULL) {
                continue;
            }
            GR_CUSTOM_COLL_PREV_X(coll_vtx[vertex_index]) =
                coll_vtx[vertex_index].pos.x;
            GR_CUSTOM_COLL_PREV_Y(coll_vtx[vertex_index]) =
                coll_vtx[vertex_index].pos.y;
            coll_vtx[vertex_index].pos.x =
                (vertex->x + motion_x) * scale;
            coll_vtx[vertex_index].pos.y =
                (vertex->y + motion_y) * scale;
        }
        mpLib_8005667C(runtime_component->joint_id);
        applied++;
    }

    applied += grCustomMetaUpdateCloneMotion(package,
                                             grCustomMetaRuntimeMotionClock);
    grCustomMetaRuntimeMotionAppliedCount = applied;
    grCustomMetaActorSampleClock = grCustomMetaRuntimeMotionClock;
    grCustomMetaUpdateActors(package);
    grCustomMetaRuntimeMotionFrame++;
    grCustomMetaRuntimeMotionClock++;
}

static HSD_JObj* grCustomMetaGetJObjByPreorderIndex(HSD_JObj* jobj,
                                                    s32 child_index)
{
    s32 i;
    HSD_JObj* cur;

    for (cur = HSD_JObjGetChild(jobj), i = 0; cur != NULL && i != child_index;
         i++)
    {
        if (!(cur->flags & JOBJ_INSTANCE) && HSD_JObjGetChild(cur) != NULL) {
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

static HSD_JObj* grCustomMetaGetComponentWrapperJObj(HSD_JObj* root,
                                                     u16 child_index)
{
    HSD_JObj* descriptor_root;
    HSD_JObj* wrapper;
    u16 direct_index;

    if ((child_index & GR_CUSTOM_META_WRAPPER_DIRECT_CHILD_FLAG) == 0) {
        return grCustomMetaGetJObjByPreorderIndex(root, child_index);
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

/* Keep palette definitions in the archive, but instantiate only their cheap
 * transform/collision wrappers until the user previews or places that part.
 * Descriptor links are restored before returning from map construction. */
static void grCustomMetaPaletteDescriptorChildren(HSD_Joint* root, u16 map_id,
                                                   bool restore)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    u32 i;

    if (package == NULL || root == NULL) {
        return;
    }
    for (i = 0; i < package->component_count; i++) {
        const GrCustomMetaComponent* component =
            grCustomMetaGetComponent(package, i);
        HSD_Joint* wrapper;
        u16 index;

        if (component == NULL || component->wrapper_map_id != map_id ||
            !(component->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_PALETTE) ||
            !(component->wrapper_child_index &
              GR_CUSTOM_META_WRAPPER_DIRECT_CHILD_FLAG)) {
            continue;
        }
        index = component->wrapper_child_index &
            GR_CUSTOM_META_WRAPPER_CHILD_INDEX_MASK;
        for (wrapper = GR_CUSTOM_DP(HSD_Joint, root->child); wrapper != NULL && index != 0;
             wrapper = GR_CUSTOM_DP(HSD_Joint, wrapper->next), index--) {
        }
        if (wrapper == NULL) {
            continue;
        }
        if (restore) {
            GR_CUSTOM_DP_SET(wrapper->child, grCustomMetaRuntimeComponents[i].visual_desc);
        } else {
            grCustomMetaRuntimeComponents[i].visual_desc = GR_CUSTOM_DP(HSD_Joint, wrapper->child);
            GR_CUSTOM_DP_SET(wrapper->child, NULL);
        }
    }
}

/* Admission accounting includes rounded HSD objects, materials, compiled
 * render expressions and allocator bookkeeping. Texture/display payloads stay
 * in the archive. This intentionally overestimates live metadata, protecting
 * HSD's asserting allocator from a user-requested oversized placement. */
static bool grCustomMetaVisualBudget(HSD_Joint* joint, u32* bytes, u32 depth)
{
    for (; joint != NULL; joint = GR_CUSTOM_DP(HSD_Joint, joint->next)) {
        HSD_DObjDesc* dobj;
        if (depth > 128 || *bytes > 0x1000000U - 512U) {
            return false;
        }
        *bytes += 512U;
        if (!(joint->flags & JOBJ_INSTANCE) &&
            !grCustomMetaVisualBudget(GR_CUSTOM_DP(HSD_Joint, joint->child), bytes, depth + 1)) {
            return false;
        }
        if (joint->flags & (JOBJ_PTCL | JOBJ_SPLINE)) {
            continue;
        }
        for (dobj = GR_CUSTOM_DP(HSD_DObjDesc, joint->u.dobjdesc); dobj != NULL; dobj = GR_CUSTOM_DP(HSD_DObjDesc, dobj->next)) {
            HSD_PObjDesc* pobj;
            HSD_TObjDesc* tobj;
            if (*bytes > 0x1000000U - 2048U) {
                return false;
            }
            *bytes += 2048U;
            for (pobj = GR_CUSTOM_DP(HSD_PObjDesc, dobj->pobjdesc); pobj != NULL; pobj = GR_CUSTOM_DP(HSD_PObjDesc, pobj->next)) {
                if (*bytes > 0x1000000U - 512U) {
                    return false;
                }
                *bytes += 512U;
            }
            if (GR_CUSTOM_DP(HSD_MObjDesc, dobj->mobjdesc) == NULL) {
                continue;
            }
            for (tobj = GR_CUSTOM_DP(HSD_TObjDesc, GR_CUSTOM_DP(HSD_MObjDesc, dobj->mobjdesc)->texdesc); tobj != NULL;
                 tobj = GR_CUSTOM_DP(HSD_TObjDesc, tobj->next)) {
                if (*bytes > 0x1000000U - 512U) {
                    return false;
                }
                *bytes += 512U;
            }
        }
    }
    return true;
}

static bool grCustomMetaPaletteArchiveValid(const u8* data, u32 size)
{
    const HSD_ArchiveHeader* header;
    const GR_CUSTOM_DISC_U32* reloc;
    u32 remaining;
    u32 offset;
    u32 i;

    if (size < sizeof(HSD_ArchiveHeader)) {
        return false;
    }
    header = (const HSD_ArchiveHeader*) data;
    if (header->file_size != size || header->nb_extern != 0 ||
        header->data_size > size - sizeof(HSD_ArchiveHeader) ||
        (header->data_size & 3U) != 0) {
        return false;
    }
    offset = sizeof(HSD_ArchiveHeader) + header->data_size;
    remaining = size - offset;
    if (header->nb_reloc > remaining / sizeof(u32)) {
        return false;
    }
    reloc = (const GR_CUSTOM_DISC_U32*) (data + offset);
    offset += header->nb_reloc * sizeof(u32);
    remaining = size - offset;
    if (header->nb_public > remaining / sizeof(HSD_ArchivePublicInfo)) {
        return false;
    }
    offset += header->nb_public * sizeof(HSD_ArchivePublicInfo);
    if (offset >= size) {
        return false;
    }
    for (i = 0; i < header->nb_reloc; i++) {
        u32 field = GR_CUSTOM_U32_AT(reloc, i);
        if ((field & 3U) != 0 || header->data_size < sizeof(u32) ||
            field > header->data_size - sizeof(u32) ||
            GR_CUSTOM_U32_AT((const GR_CUSTOM_DISC_U32*) (data + sizeof(HSD_ArchiveHeader) + field), 0) >=
                header->data_size) {
            return false;
        }
    }
    {
        const HSD_ArchivePublicInfo* publics =
            (const HSD_ArchivePublicInfo*) (reloc + header->nb_reloc);
        for (i = 0; i < header->nb_public; i++) {
            if (publics[i].offset >= header->data_size ||
                publics[i].symbol >= size - offset ||
                memchr(data + offset + publics[i].symbol, 0,
                       size - offset - publics[i].symbol) == NULL) {
                return false;
            }
        }
    }
    return true;
}

static u32 grCustomMetaNextVisualGeneration(void)
{
    if (++grCustomMetaVisualGeneration == 0) {
        grCustomShapeRenderInvalidate();
        grCustomMetaVisualGeneration = 1;
    }
    return grCustomMetaVisualGeneration;
}

/* A palette asset is an ordinary scene-owned allocation. Its archive metadata
 * is needed only while resolving the root; every descriptor/texture points
 * into the one raw buffer retained alongside the shared live visual tree. */
static bool grCustomMetaLoadPaletteVisual(
    const GrCustomMetaComponent* component, GrCustomMetaRuntimeComponent* runtime)
{
    char filename[16];
    DVDFileInfo file;
    HSD_Archive archive;
    s32 entry;
    s32 heap = HSD_GetHeap();
    s32 free_bytes;
    u32 size;
    u32 aligned_size;
    long transferred;
    u8* data;
    HSD_Joint* root;

    sprintf(filename, "Ep%08X.dat", component->prototype_hash);
    entry = DVDConvertPathToEntrynum(filename);
    if (entry < 0 || !DVDFastOpen(entry, &file)) {
        return false;
    }
    size = file.length;
    free_bytes = OSCheckHeap(heap);
    if (size < sizeof(HSD_ArchiveHeader) || size > 0x7FFFFFE0U ||
        free_bytes < 0x10000 ||
        OSRoundUp32B(size) > (u32) free_bytes - 0x10000U) {
        DVDClose(&file);
        return false;
    }
    aligned_size = OSRoundUp32B(size);
    data = OSAllocFromHeap(heap, aligned_size);
    if (data == NULL) {
        DVDClose(&file);
        return false;
    }
    transferred = DVDReadPrio(&file, data, aligned_size, 0, 2);
    DVDClose(&file);
    if (transferred < (long) size ||
        !grCustomMetaPaletteArchiveValid(data, size) ||
        HSD_ArchiveParse(&archive, data, size) != 0) {
        OSFreeToHeap(heap, data);
        return false;
    }
    root = HSD_ArchiveGetPublicAddress(&archive, "editor_visual");
    if (root == NULL || archive.header.data_size < sizeof(HSD_Joint) ||
        ((uintptr_t) root & 3U) != 0 ||
        (uintptr_t) root < (uintptr_t) archive.data ||
        (uintptr_t) root > (uintptr_t) archive.data + archive.header.data_size -
            sizeof(HSD_Joint) || root->next != 0) {
        OSFreeToHeap(heap, data);
        return false;
    }
    runtime->actor_matanim = HSD_ArchiveGetPublicAddress(&archive, "editor_actor_matanim");
    runtime->actor_matanims = HSD_ArchiveGetPublicAddress(&archive, "editor_whispy_matanims");
    runtime->actor_jointanims = HSD_ArchiveGetPublicAddress(&archive, "editor_whispy_jointanims");
    runtime->actor_bound_matanim = NULL;
    runtime->actor_visual = NULL;
    runtime->actor_face = NULL;
    runtime->visual_desc = root;
    runtime->visual_data = data;
    runtime->visual_heap = heap;
    runtime->visual_data_size = aligned_size;
    runtime->visual_generation = grCustomMetaNextVisualGeneration();
    grCustomMetaRuntimePaletteResidentBytes += aligned_size;
    if (grCustomMetaRuntimePaletteResidentBytes >
        grCustomMetaRuntimePalettePeakResidentBytes) {
        grCustomMetaRuntimePalettePeakResidentBytes =
            grCustomMetaRuntimePaletteResidentBytes;
    }
    return true;
}

bool grCustomMetaEnsureComponentVisual(const GrCustomMetaComponent* component)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    GrCustomMetaRuntimeComponent* runtime = NULL;
    HSD_JObj* visual;
    u32 budget = 0;
    s32 free_bytes;
    u32 i;

    if (component == NULL || !grCustomMetaCollisionStorageIsLive() ||
        package == NULL) {
        return false;
    }
    for (i = 0; i < package->component_count; i++) {
        if (grCustomMetaGetComponent(package, i) == component) {
            runtime = &grCustomMetaRuntimeComponents[i];
            break;
        }
    }
    if (runtime == NULL || !runtime->registered || runtime->wrapper == NULL) {
        return false;
    }
    if (HSD_JObjGetChild(runtime->wrapper) != NULL) {
        return true;
    }
    grCustomMetaRuntimePaletteLastPrototypeHash = component->prototype_hash;
    if (runtime->visual_desc == NULL &&
        ((component->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_PALETTE) == 0 ||
         !grCustomMetaLoadPaletteVisual(component, runtime))) {
        grCustomMetaRuntimePaletteLoadFailureCount++;
        return false;
    }
    if (!grCustomMetaVisualBudget(runtime->visual_desc, &budget, 0)) {
        grCustomMetaRuntimePaletteLoadFailureCount++;
        grCustomMetaReleaseUnusedComponentVisuals();
        return false;
    }
    free_bytes = OSCheckHeap(HSD_GetHeap());
    /* Freed class pieces can be reused by compatible allocation sizes, but
     * they are not interchangeable. Credit only the general heap here so
     * fragmented class pools cannot admit a tree that will assert mid-load. */
    if (free_bytes < 0x10000 ||
        budget > (u32) free_bytes - 0x10000U) {
        OSReport("Editor palette visual %u: needs %u bytes, heap free %d\n",
                 i, budget, free_bytes);
        grCustomMetaRuntimePaletteLoadFailureCount++;
        grCustomMetaReleaseUnusedComponentVisuals();
        return false;
    }
    visual = HSD_JObjLoadJoint(runtime->visual_desc);
    if (visual == NULL) {
        grCustomMetaRuntimePaletteLoadFailureCount++;
        grCustomMetaReleaseUnusedComponentVisuals();
        return false;
    }
    HSD_JObjAddChild(runtime->wrapper, visual);
    /* A palette tree can first load while gameplay is paused. Native actor
     * faces have zero-scale bind meshes, so evaluate their current pose once
     * before a draft or shared instance is drawn. This neither advances the
     * motion clock nor changes editor items or visual ownership. */
    if (component->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_HAZARD) {
        grCustomMetaUpdateActors(package);
    }
    grCustomMetaRuntimePaletteLoadCount++;
    runtime->render_flags = runtime->wrapper->flags & JOBJ_ROOT_MASK;
    OSReport("Editor palette visual %u: budget %u, heap free %d -> %d\n",
             i, budget, free_bytes, OSCheckHeap(HSD_GetHeap()));
    return true;
}

void grCustomMetaReleaseUnusedComponentVisuals(void)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    u32 i;

    if (!grCustomMetaCollisionStorageIsLive() || package == NULL) {
        return;
    }
    for (i = 0; i < package->component_count; i++) {
        GrCustomMetaRuntimeComponent* runtime = &grCustomMetaRuntimeComponents[i];
        HSD_JObj* visual;
        if (runtime->visual_desc == NULL || runtime->wrapper == NULL) {
            continue;
        }
        visual = HSD_JObjGetChild(runtime->wrapper);
        /* The parent owns the initial reference; every preview/placed
         * instance adds one. Leave shared geometry alive until the last one
         * is destroyed, then return its objects to the normal class pools. */
        if (visual == NULL || visual->object.ref_count == 0) {
            if (visual != NULL) {
                if (runtime->visual_data != NULL) {
                    /* The prior rendered frame can still read this archive.
                     * Respect HSD's existing XFB completion lifecycle. */
                    HSD_VIWaitForDrawDone();
                }
                runtime->actor_visual = NULL;
                runtime->actor_face = NULL;
                runtime->actor_bound_matanim = NULL;
                HSD_JObjReparent(visual, NULL);
                HSD_JObjUnref(visual);
            }
            if (runtime->visual_data != NULL) {
                runtime->visual_generation = grCustomMetaNextVisualGeneration();
                OSFreeToHeap(runtime->visual_heap, runtime->visual_data);
                grCustomMetaRuntimePaletteResidentBytes -= runtime->visual_data_size;
                runtime->visual_data_size = 0;
                runtime->visual_data = NULL;
                runtime->visual_desc = NULL;
                runtime->actor_matanim = NULL;
                runtime->actor_matanims = NULL;
                runtime->actor_jointanims = NULL;
                runtime->actor_visual = NULL;
            }
        }
    }
}

static HSD_GObj* grCustomMetaEnsureWrapperMapObject(u16 map_id)
{
    UnkArchiveStruct* archive;
    HSD_GObj* gobj = Ground_GetMapGObj(map_id);

    if (gobj != NULL) {
        return gobj;
    }
    archive = grDatFiles_GetArchive();
    if (archive == NULL || archive->unk4 == NULL ||
        map_id >= archive->unk4->unkC ||
        GR_CUSTOM_DP(HSD_Joint, GR_CUSTOM_MAP_DESC(archive->unk4, map_id)->unk0) == NULL)
    {
        return NULL;
    }

    grCustomMetaPaletteDescriptorChildren(
        GR_CUSTOM_DP(HSD_Joint, GR_CUSTOM_MAP_DESC(archive->unk4, map_id)->unk0), map_id, false);
    gobj = Ground_801C1A20(GR_CUSTOM_DP(HSD_Joint, GR_CUSTOM_MAP_DESC(archive->unk4, map_id)->unk0), map_id);
    grCustomMetaPaletteDescriptorChildren(
        GR_CUSTOM_DP(HSD_Joint, GR_CUSTOM_MAP_DESC(archive->unk4, map_id)->unk0), map_id, true);
    if (gobj == NULL) {
        return NULL;
    }
    /* Ground_801C1A20 leaves these bitfields uninitialized. A stale camera
     * route prevents the otherwise valid wrapper model from being drawn. */
    GET_GROUND(gobj)->x10_flags.b6 = 0;
    GET_GROUND(gobj)->x10_flags.b7 = 0;
    GET_GROUND(gobj)->x11_flags.b012 = 0;
    stage_info.map_gobjs[map_id] = gobj;
    GObj_SetupGXLink(gobj, grDisplay_801C5DB0, 3, 0);
    return gobj;
}

static void grCustomMetaSetLocalJointBounds(MapJoint* joint,
                                            CollVtx* coll_vtx)
{
    f32 left = 1000000.0F;
    f32 right = -1000000.0F;
    f32 top = -1000000.0F;
    f32 bottom = 1000000.0F;
    s32 end = joint->vtx_start + joint->vtx_count;
    s32 i;

    for (i = joint->vtx_start; i < end; i++) {
        if (GR_CUSTOM_COLL_BASE_X(coll_vtx[i]) < left) {
            left = GR_CUSTOM_COLL_BASE_X(coll_vtx[i]);
        }
        if (GR_CUSTOM_COLL_BASE_X(coll_vtx[i]) > right) {
            right = GR_CUSTOM_COLL_BASE_X(coll_vtx[i]);
        }
        if (GR_CUSTOM_COLL_BASE_Y(coll_vtx[i]) < bottom) {
            bottom = GR_CUSTOM_COLL_BASE_Y(coll_vtx[i]);
        }
        if (GR_CUSTOM_COLL_BASE_Y(coll_vtx[i]) > top) {
            top = GR_CUSTOM_COLL_BASE_Y(coll_vtx[i]);
        }
    }
    joint->left_bound = left - 8.0F;
    joint->bottom_bound = bottom - 8.0F;
    joint->right_bound = right + 8.0F;
    joint->top_bound = top + 8.0F;
}

static bool grCustomMetaBindJointToWrapper(s16 joint_id, HSD_JObj* wrapper,
                                           bool world_to_local)
{
    MapJoint* joint;
    CollVtx* coll_vtx;
    Mtx inverse;
    s32 end;
    s32 i;

    if (joint_id < 0 ||
        joint_id >= grCustomMetaRuntimeCollisionJointCount ||
        wrapper == NULL)
    {
        return false;
    }
    coll_vtx = mpGetGroundCollVtx();
    if (coll_vtx == NULL || mpGetGroundCollJoint() == NULL) {
        return false;
    }

    joint = &grCustomMetaRuntimeJoints[joint_id];
    HSD_JObjSetupMatrix(wrapper);
    if (world_to_local) {
        HSD_MtxInverse(HSD_JObjGetMtxPtr(wrapper), inverse);
        end = joint->vtx_start + joint->vtx_count;
        for (i = joint->vtx_start; i < end; i++) {
            Vec3 world;
            Vec3 local;

            world.x = coll_vtx[i].pos.x;
            world.y = coll_vtx[i].pos.y;
            world.z = 0.0F;
            PSMTXMultVec(inverse, &world, &local);
            GR_CUSTOM_COLL_BASE_X(coll_vtx[i]) = local.x;
            GR_CUSTOM_COLL_BASE_Y(coll_vtx[i]) = local.y;
            GR_CUSTOM_COLL_PREV_X(coll_vtx[i]) = world.x;
            GR_CUSTOM_COLL_PREV_Y(coll_vtx[i]) = world.y;
        }
        grCustomMetaSetLocalJointBounds(joint, coll_vtx);
    }
    mpJointSetJObj(joint_id, wrapper);
    mpLib_80055E9C(joint_id);
    mpLib_80057424(joint_id);
    return true;
}

static void grCustomMetaCaptureWrapperTransform(
    HSD_JObj* wrapper, f32* x, f32* y, f32* rotation, f32* scale_x,
    f32* scale_y)
{
    *x = wrapper->translate.x;
    *y = wrapper->translate.y;
    *rotation = wrapper->rotate.z;
    *scale_x = wrapper->scale.x;
    *scale_y = wrapper->scale.y;
}

static bool grCustomMetaApplyLinkedVisualTransform(
    u16 component_index, const GrCustomMetaComponent* component, f32 x,
    f32 y, f32 rotation, f32 scale_x, f32 scale_y)
{
    u32 i;

    if (grCustomMetaRuntimeLinkedVisualComponent != component_index) {
        return true;
    }
    if (component == NULL || component->scale_x <= 0.0F ||
        component->scale_y <= 0.0F || !grCustomMetaFloatIsFinite(x) ||
        !grCustomMetaFloatIsFinite(y) ||
        !grCustomMetaFloatIsFinite(rotation) ||
        !grCustomMetaFloatIsFinite(scale_x) ||
        !grCustomMetaFloatIsFinite(scale_y) ||
        (scale_x >= -0.01F && scale_x <= 0.01F) ||
        scale_y <= 0.01F)
    {
        return false;
    }


    for (i = 0; i < grCustomMetaRuntimeLinkedVisualCount; i++) {
        GrCustomMetaLinkedVisual* visual =
            &grCustomMetaRuntimeLinkedVisuals[i];

        if (visual->wrapper == NULL) {
            return false;
        }
        if (!grCustomMetaApplyWrapperTransform(
                visual->wrapper, -1, component, visual->base_x,
                visual->base_y, visual->base_rotation, visual->base_scale_x,
                visual->base_scale_y, x, y, rotation, scale_x, scale_y))
        {
            return false;
        }
    }
    return true;
}

/* Pak E. Derm is map 3's fifth native child, with a separate walking
 * animation installed by grStory before visual registration. Keep that live
 * skeleton in its native map object, under an unanimated base-owned parent.
 * Moving the whole map would also move the independent platforms and waves;
 * editing the actor root itself would be overwritten by its animation. */
static bool grCustomMetaRegisterYoshiActor(
    u16 component_index, const GrCustomMetaComponent* component,
    const GrCustomMetaRuntimeComponent* runtime_component)
{
    UnkArchiveStruct* archive;
    HSD_Joint* native_root;
    HSD_Joint* actor_desc;
    HSD_GObj* gobj;
    HSD_JObj* candidate;
    HSD_JObj* actor;
    HSD_JObj* wrapper;
    HSD_JObj* parent;
    HSD_JObj* previous;
    HSD_JObj* following;
    HSD_JObj* tail;
    HSD_JObj* inner;
    GrCustomMetaLinkedVisual visual;
    f32 angle;
    bool created = false;
    u32 i;

    if (grCustomHostPhysicalStageId != Gr_Kind_Story) {
        return true;
    }
    if (grCustomMetaRuntimeLinkedVisualComponent == component_index &&
        grCustomMetaRuntimeLinkedVisualCount == 1)
    {
        return true;
    }
    if (runtime_component == NULL || runtime_component->wrapper == NULL ||
        runtime_component->wrapper->child == NULL)
    {
        return false;
    }
    inner = runtime_component->wrapper->child;
    archive = grDatFiles_801C6330(3);
    gobj = Ground_GetMapGObj(3);
    if (archive == NULL || archive->unk4 == NULL ||
        archive->unk4->unkC <= 3 || archive->unk4->unk8 == 0 ||
        gobj == NULL || gobj->hsd_obj == NULL)
    {
        return false;
    }
    native_root = GR_CUSTOM_DP(HSD_Joint, GR_CUSTOM_MAP_DESC(archive->unk4, 3)->unk0);
    actor_desc = native_root != NULL ? GR_CUSTOM_DP(HSD_Joint, native_root->child) : NULL;
    for (i = 0; actor_desc != NULL && i < 4; i++) {
        actor_desc = GR_CUSTOM_DP(HSD_Joint, actor_desc->next);
    }
    candidate = Ground_801C3FA4(gobj, 5);
    if (actor_desc == NULL || candidate == NULL) {
        return false;
    }
    wrapper = NULL;
    actor = candidate;
    /* Collision reinstallation can clear the linked-visual cache while the
     * native tree is still live. Recognize our existing parent by the exact
     * DAT joint identity of its only child, never by a stale saved pointer. */
    if (candidate->id == 0 && candidate->aobj == NULL &&
        candidate->u.dobj == NULL && candidate->child != NULL &&
        candidate->child->next == NULL &&
        candidate->child->parent == candidate &&
        candidate->child->id == (HSD_IDKey) actor_desc)
    {
        wrapper = candidate;
        actor = candidate->child;
    }
    if (actor->id != (HSD_IDKey) actor_desc || actor->child == NULL ||
        candidate->parent == NULL ||
        candidate->parent->id != (HSD_IDKey) native_root)
    {
        return false;
    }
    parent = candidate->parent;
    previous = NULL;
    for (tail = parent->child;
         tail != NULL && tail != candidate; tail = tail->next)
    {
        previous = tail;
    }
    if (tail == NULL) {
        return false;
    }
    while (tail->next != NULL) {
        tail = tail->next;
    }

    /* The compiled inner base wrapper already encodes its source origin and
     * authored scale. Compose that with the authored outer frame so web-baked
     * transforms and later card/editor deltas use the same affine transform. */
    angle = component->rotation * GR_CUSTOM_META_DEG_TO_RAD;
    visual.base_x = component->x + inner->translate.x * cosf(angle) -
                    inner->translate.y * sinf(angle);
    visual.base_y = component->y + inner->translate.x * sinf(angle) +
                    inner->translate.y * cosf(angle);
    visual.base_rotation = angle + inner->rotate.z;
    visual.base_scale_x = inner->scale.x;
    visual.base_scale_y = inner->scale.y;
    if (wrapper == NULL) {
        wrapper = HSD_JObjAlloc();
        if (wrapper == NULL) {
            return false;
        }
        created = true;
    }
    /* Validate and apply before changing tree ownership. A failed attempt
     * leaves the actor, its animation and its sibling order untouched. */
    if (!grCustomMetaApplyWrapperTransform(
            wrapper, -1, component, visual.base_x, visual.base_y,
            visual.base_rotation, visual.base_scale_x, visual.base_scale_y,
            runtime_component->edit_x, runtime_component->edit_y,
            runtime_component->edit_rotation, runtime_component->edit_scale_x,
            runtime_component->edit_scale_y))
    {
        if (created) {
            HSD_JObjUnref(wrapper);
        }
        return false;
    }
    HSD_JObjSetTranslateZ(wrapper, inner->translate.z);
    if (created) {
        following = HSD_JObjReparent(actor, NULL);
        HSD_JObjAddChild(wrapper, actor);
        HSD_JObjAddChild(parent, wrapper);
        /* AddChild propagates render flags and transfers ownership without
         * extra references. Move the newly appended parent to the actor's old
         * sibling position, retaining the order of every other native node. */
        if (following != NULL) {
            tail->next = NULL;
            wrapper->next = following;
            if (previous != NULL) {
                previous->next = wrapper;
            } else {
                parent->child = wrapper;
            }
        }
        HSD_JObjSetMtxDirty(wrapper);
    }
    visual.wrapper = wrapper;
    /* Derive restored render flags from the live actor, including when an
     * existing parent was hidden before registration was retried. */
    visual.render_flags =
        (actor->flags | (actor->flags << 10)) & JOBJ_ROOT_MASK;
    grCustomMetaClearLinkedVisuals();
    grCustomMetaRuntimeLinkedVisuals[0] = visual;
    grCustomMetaRuntimeLinkedVisualComponent = component_index;
    grCustomMetaRuntimeLinkedVisualCount = 1;
    return true;
}

static bool grCustomMetaRegisterLinkedVisuals(
    u16 component_index, const GrCustomMetaComponent* component,
    const GrCustomMetaRuntimeComponent* runtime_component)
{
    static const u16 dream_land_map_ids[GR_CUSTOM_META_MAX_LINKED_VISUALS] = {
        4, 5, 6, 7
    };
    static const u16 final_destination_map_ids[3] = { 1, 2, 3 };
    const u16* map_ids;
    u16 count;
    u32 i;

    if (component == NULL ||
        (component->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_PALETTE) != 0)
    {
        return true;
    }
    if (component->prototype_hash == GR_CUSTOM_META_YOSHIS_STORY_BASE_HASH) {
        return grCustomMetaRegisterYoshiActor(
            component_index, component, runtime_component);
    } else if (component->prototype_hash == GR_CUSTOM_META_DREAM_LAND_BASE_HASH) {
        map_ids = dream_land_map_ids;
        count = GR_CUSTOM_META_MAX_LINKED_VISUALS;
    } else if (component->prototype_hash ==
               GR_CUSTOM_META_FINAL_DESTINATION_BASE_HASH) {
        map_ids = final_destination_map_ids;
        count = 3;
    } else {
        return true;
    }
    if (grCustomMetaRuntimeLinkedVisualComponent == component_index &&
        grCustomMetaRuntimeLinkedVisualCount == count)
    {
        return true;
    }

    grCustomMetaClearLinkedVisuals();
    for (i = 0; i < count; i++) {
        HSD_GObj* gobj = Ground_GetMapGObj(map_ids[i]);
        HSD_JObj* wrapper;
        GrCustomMetaLinkedVisual* visual =
            &grCustomMetaRuntimeLinkedVisuals[i];

        if (gobj == NULL) {
            gobj = grCustomMetaEnsureWrapperMapObject(
                map_ids[i]);
        }
        if (gobj == NULL || gobj->hsd_obj == NULL) {
            grCustomMetaClearLinkedVisuals();
            return false;
        }
        wrapper = (HSD_JObj*) gobj->hsd_obj;
        visual->wrapper = wrapper;
        visual->render_flags = wrapper->flags & JOBJ_ROOT_MASK;
        grCustomMetaCaptureWrapperTransform(
            wrapper, &visual->base_x, &visual->base_y,
            &visual->base_rotation, &visual->base_scale_x,
            &visual->base_scale_y);
    }
    grCustomMetaRuntimeLinkedVisualComponent = component_index;
    grCustomMetaRuntimeLinkedVisualCount = count;
    return grCustomMetaApplyLinkedVisualTransform(
        component_index, component, runtime_component->edit_x,
        runtime_component->edit_y, runtime_component->edit_rotation,
        runtime_component->edit_scale_x, runtime_component->edit_scale_y);
}

static bool grCustomMetaSetLinkedVisualsHidden(u16 component_index,
                                                bool hidden)
{
    u32 i;

    if (grCustomMetaRuntimeLinkedVisualComponent != component_index) {
        return true;
    }
    for (i = 0; i < grCustomMetaRuntimeLinkedVisualCount; i++) {
        GrCustomMetaLinkedVisual* visual =
            &grCustomMetaRuntimeLinkedVisuals[i];

        if (visual->wrapper == NULL) {
            return false;
        }
        if (hidden) {
            HSD_JObjSetFlags(visual->wrapper, JOBJ_HIDDEN);
            HSD_JObjClearFlags(visual->wrapper, JOBJ_ROOT_MASK);
        } else {
            HSD_JObjSetFlags(visual->wrapper, visual->render_flags);
            HSD_JObjClearFlags(visual->wrapper, JOBJ_HIDDEN);
        }
    }
    return true;
}

static void grCustomMetaResetCloneWrapperBaseline(
    HSD_JObj* wrapper, const GrCustomMetaRuntimeComponent* source)
{
    HSD_JObjSetTranslateX(wrapper, source->base_x);
    HSD_JObjSetTranslateY(wrapper, source->base_y);
    HSD_JObjSetRotationZ(wrapper, source->base_rotation);
    HSD_JObjSetScaleX(wrapper, source->base_scale_x);
    HSD_JObjSetScaleY(wrapper, source->base_scale_y);
}

static bool grCustomMetaFloatIsFinite(f32 value)
{
    GrCustomMetaFloatBits bits;

    bits.value = value;
    return (bits.bits & 0x7F800000U) != 0x7F800000U;
}

static void grCustomMetaSetJointMirrored(s16 joint_id, bool mirrored)
{
    u16 i;

    if (grCustomMetaRuntimeJointMirrored[joint_id] == mirrored) { return; }
    for (i = 0; i < grCustomMetaRuntimeCollisionLineCount; i++) {
        MapLine* line = &grCustomMetaRuntimeLines[i];
        u16 vertex;
        s16 neighbor;
        if (grCustomMetaRuntimeLineJointIndex[i] != joint_id) { continue; }
        vertex = line->v0_idx;
        line->v0_idx = line->v1_idx;
        line->v1_idx = vertex;
        neighbor = line->prev_id0;
        line->prev_id0 = line->next_id0;
        line->next_id0 = neighbor;
        neighbor = line->prev_id1;
        line->prev_id1 = line->next_id1;
        line->next_id1 = neighbor;
    }
    grCustomMetaRuntimeJointMirrored[joint_id] = mirrored;
}

u32 grCustomMetaResolveDynamicLineKind(s32 line_id, u32 inferred_kind)
{
    const GrCustomMetaHeader* package;
    const GrCustomMetaComponent* component;
    const GrCustomMetaLine* line;
    const GrCustomMetaRuntimeComponent* source;
    HSD_JObj* wrapper;
    u16 component_index;
    u16 clone_slot;
    f32 base_rotation;
    f32 base_scale_x;
    f32 base_scale_y;
    f32 nx = 0.0F;
    f32 ny = 0.0F;
    f32 local_x;
    f32 local_y;

    if (!grCustomMetaCollisionStorageIsLive() ||
        grCustomMetaRuntimeStageActive == 0 || line_id < 0 ||
        line_id >= grCustomMetaRuntimeCollisionLineCount)
    {
        return inferred_kind;
    }
    /* Explicit world-space choices take precedence over every Auto policy,
     * including the shaped-normal and native FD/Yoshi special cases below. */
    {
        u32 forced = grCustomMetaForcedLineKind(line_id);
        if (forced != 0) { return forced; }
    }
    if (line_id >= GR_CUSTOM_META_MAX_RUNTIME_LINES ||
        grCustomMetaRuntimeLinePackageIndex[line_id] == GR_CUSTOM_META_NO_INDEX)
    {
        return grCustomMetaShapeLineKind(line_id, inferred_kind);
    }
    {
        u32 shaped = grCustomMetaShapeLineKind(line_id, 0);
        if (shaped != 0) { return shaped; }
    }
    package = grCustomMetaGetActiveStagePackage();
    component_index = grCustomMetaRuntimeLineComponentIndex[line_id];
    component = grCustomMetaGetComponent(package, component_index);
    if (component == NULL ||
        component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS ||
        (component->prototype_hash != GR_CUSTOM_META_FINAL_DESTINATION_BASE_HASH &&
         component->prototype_hash != GR_CUSTOM_META_YOSHIS_STORY_BASE_HASH))
    {
        return inferred_kind;
    }
    line = grCustomMetaGetLine(package,
        grCustomMetaRuntimeLinePackageIndex[line_id]);
    if (line == NULL) { return inferred_kind; }
    source = &grCustomMetaRuntimeComponents[component_index];
    wrapper = source->wrapper;
    base_rotation = source->base_rotation;
    base_scale_x = source->base_scale_x;
    base_scale_y = source->base_scale_y;
    clone_slot = grCustomMetaRuntimeLineCloneSlot[line_id];
    if (clone_slot != GR_CUSTOM_META_NO_INDEX) {
        const GrCustomMetaRuntimeClone* clone;
        if (clone_slot >= grCustomMetaRuntimeCloneCapacity) {
            return inferred_kind;
        }
        clone = &grCustomMetaRuntimeClones[clone_slot];
        if (!clone->active) { return inferred_kind; }
        wrapper = clone->wrapper;
        base_rotation = clone->base_rotation;
        base_scale_x = clone->base_scale_x;
        base_scale_y = clone->base_scale_y;
    }
    if (wrapper == NULL) {
        /* Initial binding updates collision before recording its wrapper.
         * No runtime edit has been applied yet; immutable package directions
         * already include the authored transform in world space. */
        return line->hi_flags & GR_CUSTOM_META_LINE_KIND_MASK;
    }
    if (wrapper->scale.x == 0.0F || wrapper->scale.y == 0.0F)
    {
        return inferred_kind;
    }
    /* Retail FD labels shallow underside edges as walls, and Yoshi's Story
     * includes diagonal connectors in its continuous side walls. Generic
     * dynamic slope tests turn these into ceilings or floors, changing
     * recovery even after a translation-only edit. Transform the declared
     * normal instead, as the native-base package compiler does.
     * Use the wrapper already applied by the caller: edit_* is committed
     * only after this collision update. Inverse scale also handles mirrors. */
    switch (line->hi_flags & GR_CUSTOM_META_LINE_KIND_MASK) {
    case GR_CUSTOM_META_LINE_FLOOR: ny = 1.0F; break;
    case GR_CUSTOM_META_LINE_CEILING: ny = -1.0F; break;
    case GR_CUSTOM_META_LINE_RIGHT_WALL: nx = 1.0F; break;
    case GR_CUSTOM_META_LINE_LEFT_WALL: nx = -1.0F; break;
    default: return inferred_kind;
    }
    local_x = (nx * cosf(base_rotation) + ny * sinf(base_rotation)) *
        base_scale_x / wrapper->scale.x;
    local_y = (-nx * sinf(base_rotation) + ny * cosf(base_rotation)) *
        base_scale_y / wrapper->scale.y;
    nx = local_x * cosf(wrapper->rotate.z) -
        local_y * sinf(wrapper->rotate.z);
    ny = local_x * sinf(wrapper->rotate.z) +
        local_y * cosf(wrapper->rotate.z);
    if (!grCustomMetaFloatIsFinite(nx) || !grCustomMetaFloatIsFinite(ny) ||
        (nx == 0.0F && ny == 0.0F))
    {
        return inferred_kind;
    }
    if (fabsf(ny) >= fabsf(nx)) {
        return ny >= 0.0F ? GR_CUSTOM_META_LINE_FLOOR :
                           GR_CUSTOM_META_LINE_CEILING;
    }
    return nx >= 0.0F ? GR_CUSTOM_META_LINE_RIGHT_WALL :
                       GR_CUSTOM_META_LINE_LEFT_WALL;
}

static void grCustomMetaRefreshJointKinds(s16 joint_id)
{
    CollLine* lines = mpGetGroundCollLine();
    u16 i, group;

    if (lines == NULL) { return; }
    if (grCustomMetaOrientJointKinds(joint_id)) { mpJointUpdateDynamics(joint_id); }
    for (group = 0; group < MapLineGroup_Count; group++) {
        const struct MapLineRange* range = &grCustomMetaRuntimeJoints[joint_id].ranges[group];
        for (i = range->start; i < range->start + range->count &&
             i < grCustomMetaRuntimeCollisionLineCount; i++) {
            if (grCustomMetaRuntimeLineJointIndex[i] == joint_id &&
                grCustomMetaShapeLineActive(i)) {
                grCustomMetaRuntimeLines[i].hi_flags =
                    (grCustomMetaRuntimeLines[i].hi_flags &
                     (u16) ~GR_CUSTOM_META_LINE_KIND_MASK) |
                    (lines[i].flags & GR_CUSTOM_META_LINE_KIND_MASK);
            }
        }
    }
}

static bool grCustomMetaApplyWrapperTransformInternal(
    HSD_JObj* wrapper, s16 joint_id, const GrCustomMetaComponent* component,
    f32 base_x, f32 base_y, f32 base_rotation, f32 base_scale_x,
    f32 base_scale_y, f32 x, f32 y, f32 rotation, f32 scale_x, f32 scale_y,
    bool reset_previous)
{
    f32 old_angle;
    f32 new_angle;
    f32 local_x;
    f32 local_y;
    f32 target_x;
    f32 target_y;
    f32 target_rotation;
    f32 target_scale_x;
    f32 target_scale_y;

    if (wrapper == NULL || component == NULL ||
        !grCustomMetaFloatIsFinite(x) ||
        !grCustomMetaFloatIsFinite(y) ||
        !grCustomMetaFloatIsFinite(rotation) ||
        !grCustomMetaFloatIsFinite(scale_x) ||
        !grCustomMetaFloatIsFinite(scale_y) ||
        (scale_x >= -0.01F && scale_x <= 0.01F) || scale_y <= 0.01F ||
        component->scale_x <= 0.0F || component->scale_y <= 0.0F)
    {
        return false;
    }

    old_angle = component->rotation * GR_CUSTOM_META_DEG_TO_RAD;
    new_angle = rotation * GR_CUSTOM_META_DEG_TO_RAD;
    local_x = ((base_x - component->x) * cosf(old_angle) +
               (base_y - component->y) * sinf(old_angle)) /
              component->scale_x;
    local_y = (-(base_x - component->x) * sinf(old_angle) +
               (base_y - component->y) * cosf(old_angle)) /
              component->scale_y;
    target_x = x + local_x * scale_x * cosf(new_angle) -
                   local_y * scale_y * sinf(new_angle);
    target_y = y + local_x * scale_x * sinf(new_angle) +
                   local_y * scale_y * cosf(new_angle);
    target_rotation = base_rotation + new_angle - old_angle;
    target_scale_x = base_scale_x * scale_x / component->scale_x;
    target_scale_y = base_scale_y * scale_y / component->scale_y;
    if (!grCustomMetaFloatIsFinite(target_x) ||
        !grCustomMetaFloatIsFinite(target_y) ||
        !grCustomMetaFloatIsFinite(target_rotation) ||
        !grCustomMetaFloatIsFinite(target_scale_x) ||
        !grCustomMetaFloatIsFinite(target_scale_y) ||
        target_scale_x == 0.0F || target_scale_y == 0.0F)
    {
        return false;
    }
    if (!grCustomMetaShapeTransformSafe(joint_id, wrapper, target_x,
            target_y, target_rotation, target_scale_x, target_scale_y))
    {
        return false;
    }
    if (joint_id >= 0 && grCustomMetaJointHasKinds(joint_id) &&
        (wrapper->rotate.z != target_rotation ||
         wrapper->scale.x != target_scale_x || wrapper->scale.y != target_scale_y))
    {
        grCustomMetaDirtyJointKinds(joint_id);
    }
    HSD_JObjSetTranslateX(wrapper, target_x);
    HSD_JObjSetTranslateY(wrapper, target_y);
    HSD_JObjSetRotationZ(wrapper, target_rotation);
    HSD_JObjSetScaleX(wrapper, target_scale_x);
    HSD_JObjSetScaleY(wrapper, target_scale_y);
    if (joint_id >= 0) {
        grCustomMetaSetJointMirrored(joint_id, scale_x < 0.0F);
        mpLib_80055E9C(joint_id);
        mpJointUpdateBounding(joint_id);
        grCustomMetaRefreshJointKinds(joint_id);
        /* Gameplay motion needs the previous vertex positions retained by
         * mpLib_80055E9C so mpGetSpeed can carry standing fighters. Editor
         * transforms are teleports and must instead clear that displacement. */
        if (reset_previous) {
            mpLib_80057424(joint_id);
        }
    }
    return true;
}

static bool grCustomMetaApplyWrapperTransform(
    HSD_JObj* wrapper, s16 joint_id, const GrCustomMetaComponent* component,
    f32 base_x, f32 base_y, f32 base_rotation, f32 base_scale_x,
    f32 base_scale_y, f32 x, f32 y, f32 rotation, f32 scale_x, f32 scale_y)
{
    return grCustomMetaApplyWrapperTransformInternal(
        wrapper, joint_id, component, base_x, base_y, base_rotation,
        base_scale_x, base_scale_y, x, y, rotation, scale_x, scale_y, true);
}

static bool grCustomMetaSetWrapperHidden(HSD_JObj* wrapper, s16 joint_id,
                                         u32 render_flags, bool hidden)
{
    if (wrapper == NULL ||
        joint_id >= grCustomMetaRuntimeCollisionJointCount)
    {
        return false;
    }
    if (hidden) {
        HSD_JObjSetFlags(wrapper, JOBJ_HIDDEN);
        HSD_JObjClearFlags(wrapper, JOBJ_ROOT_MASK);
        if (joint_id >= 0) {
            mpLib_80057BC0(joint_id);
        }
    } else {
        HSD_JObjSetFlags(wrapper, render_flags);
        HSD_JObjClearFlags(wrapper, JOBJ_HIDDEN);
        if (joint_id >= 0) {
            mpJointListAdd(joint_id);
        }
    }
    if (joint_id >= 0) {
        mpLib_80055E9C(joint_id);
        mpJointUpdateBounding(joint_id);
        grCustomMetaRefreshJointKinds(joint_id);
        mpLib_80057424(joint_id);
    }
    return true;
}

bool grCustomMetaRegisterVisualWrappers(void)
{
    const GrCustomMetaHeader* package;
    u16 registered = 0;
    u32 i;

    if (!grCustomMetaCollisionStorageIsLive() ||
        grCustomMetaRuntimeCollisionInstalled !=
            GR_CUSTOM_META_COLLISION_INSTALL_OK ||
        mpGetGroundCollJoint() == NULL || mpGetGroundCollVtx() == NULL)
    {
        return false;
    }
    package = grCustomMetaGetActiveStagePackage();
    if (package == NULL ||
        package->component_count > GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS)
    {
        return false;
    }

    for (i = 0; i < grCustomMetaRuntimeCloneCapacity; i++) {
        GrCustomMetaRuntimeClone* clone = &grCustomMetaRuntimeClones[i];

        if (clone->reserved && !clone->active) {
            mpLib_80057BC0(clone->joint_id);
        }
    }

    for (i = 0; i < package->component_count; i++) {
        const GrCustomMetaComponent* component =
            grCustomMetaGetComponent(package, i);
        GrCustomMetaRuntimeComponent* runtime_component =
            &grCustomMetaRuntimeComponents[i];
        HSD_GObj* gobj;
        HSD_JObj* root;
        HSD_JObj* wrapper;

        if (component == NULL ||
            (component->flags &
             GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WRAPPER) == 0)
        {
            continue;
        }
        if (runtime_component->registered) {
            if (!grCustomMetaRegisterLinkedVisuals(
                    i, component, runtime_component))
            {
                continue;
            }
            /* A motion owner can bind its wrapper before this registration
             * pass. Install package geometry once, never over later edits. */
            if (!grCustomMetaEnsureDefaultGeometry(i)) {
                runtime_component->registered = 0;
                return false;
            }
            if (component->motion_index != GR_CUSTOM_META_NO_INDEX) {
                grCustomMetaRecordRuntimeVisualMotion(
                    component->motion_index, grCustomMetaRuntimeMotionFrame,
                    runtime_component->wrapper);
            }
            registered++;
            continue;
        }
        gobj = Ground_GetMapGObj(component->wrapper_map_id);
        if (gobj == NULL &&
            (component->wrapper_child_index &
             GR_CUSTOM_META_WRAPPER_DIRECT_CHILD_FLAG) != 0)
        {
            gobj =
                grCustomMetaEnsureWrapperMapObject(component->wrapper_map_id);
        }
        if (gobj == NULL) {
            continue;
        }
        root = (HSD_JObj*) gobj->hsd_obj;
        wrapper = grCustomMetaGetComponentWrapperJObj(
            root, component->wrapper_child_index);
        if (wrapper == NULL ||
            (runtime_component->joint_id >= 0 &&
             !grCustomMetaBindJointToWrapper(
                 runtime_component->joint_id, wrapper, true)))
        {
            continue;
        }
        runtime_component->wrapper = wrapper;
        runtime_component->registered = 1;
        runtime_component->reset_motion_previous = 1;
        runtime_component->hidden = 0;
        runtime_component->render_flags =
            wrapper->flags & JOBJ_ROOT_MASK;
        grCustomMetaCaptureWrapperTransform(
            wrapper, &runtime_component->base_x,
            &runtime_component->base_y,
            &runtime_component->base_rotation,
            &runtime_component->base_scale_x,
            &runtime_component->base_scale_y);
        if (!grCustomMetaCaptureShapeFrame(i))
        {
            runtime_component->registered = 0;
            return false;
        }
        if (!grCustomMetaRegisterLinkedVisuals(
                i, component, runtime_component))
        {
            continue;
        }
        if (!grCustomMetaInstallDefaultShape(i)) {
            runtime_component->registered = 0;
            return false;
        }
        if ((component->flags &
             GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_PALETTE) != 0)
        {
            if (!grCustomMetaSetWrapperHidden(
                    wrapper, runtime_component->joint_id,
                    runtime_component->render_flags, true))
            {
                return false;
            }
            runtime_component->hidden = 1;
        }
        if (component->motion_index != GR_CUSTOM_META_NO_INDEX) {
            grCustomMetaRecordRuntimeVisualMotion(
                component->motion_index, grCustomMetaRuntimeMotionFrame,
                wrapper);
        }
        registered++;
    }
    grCustomMetaRuntimeRegisteredWrapperCount = registered;
    return registered == grCustomMetaRuntimeEditableCount;
}

bool grCustomMetaBindRuntimeVisualMotion(u32 motion_index, HSD_JObj* jobj)
{
    const GrCustomMetaHeader* package;
    const GrCustomMetaMotion* motion;
    const GrCustomMetaComponent* component;
    GrCustomMetaRuntimeComponent* runtime_component;

    if (!grCustomMetaRuntimeOwnsMotionCollision() || jobj == NULL ||
        motion_index >= GR_CUSTOM_META_MAX_RUNTIME_MOTIONS)
    {
        return false;
    }
    package = grCustomMetaGetActiveStagePackage();
    if (package == NULL || motion_index >= package->motion_count) {
        return false;
    }
    motion = grCustomMetaGetMotion(package, motion_index);
    if (motion == NULL ||
        motion->component_index >= package->component_count)
    {
        return false;
    }
    component = grCustomMetaGetComponent(package, motion->component_index);
    runtime_component =
        &grCustomMetaRuntimeComponents[motion->component_index];
    if (component == NULL ||
        (component->flags &
         GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WRAPPER) == 0 ||
        runtime_component->joint_id < 0)
    {
        return false;
    }
    if (runtime_component->registered) {
        if (runtime_component->wrapper != jobj) {
            return false;
        }
        grCustomMetaRecordRuntimeVisualMotion(
            motion_index, grCustomMetaRuntimeMotionFrame, jobj);
        return true;
    }
    if (!grCustomMetaBindJointToWrapper(
            runtime_component->joint_id, jobj, true))
    {
        return false;
    }
    runtime_component->wrapper = jobj;
    runtime_component->registered = 1;
    runtime_component->reset_motion_previous = 1;
    runtime_component->hidden = 0;
    runtime_component->render_flags = jobj->flags & JOBJ_ROOT_MASK;
    grCustomMetaCaptureWrapperTransform(
        jobj, &runtime_component->base_x, &runtime_component->base_y,
        &runtime_component->base_rotation,
        &runtime_component->base_scale_x,
        &runtime_component->base_scale_y);
    if (grCustomMetaRuntimeRegisteredWrapperCount <
        grCustomMetaRuntimeEditableCount)
    {
        grCustomMetaRuntimeRegisteredWrapperCount++;
    }
    grCustomMetaRecordRuntimeVisualMotion(
        motion_index, grCustomMetaRuntimeMotionFrame, jobj);
    return true;
}

bool grCustomMetaSetPreviewTransform(u16 component_index, HSD_JObj* preview,
                                    f32 x, f32 y, f32 rotation,
                                    f32 scale_x, f32 scale_y)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component;
    const GrCustomMetaRuntimeComponent* source;

    if (!grCustomMetaCollisionStorageIsLive() ||
        package == NULL || component_index >= package->component_count ||
        component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS)
    {
        return false;
    }
    source = &grCustomMetaRuntimeComponents[component_index];
    component = grCustomMetaGetComponent(package, component_index);
    return source->registered && grCustomMetaApplyWrapperTransform(
        preview, -1, component, source->base_x, source->base_y,
        source->base_rotation, source->base_scale_x, source->base_scale_y,
        x, y, rotation, scale_x, scale_y);
}

bool grCustomMetaSetComponentTransform(u16 component_index, f32 x, f32 y,
                                       f32 rotation, f32 scale_x,
                                       f32 scale_y)
{
    const GrCustomMetaHeader* package =
        grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component;
    GrCustomMetaRuntimeComponent* runtime_component;

    if (!grCustomMetaCollisionStorageIsLive() ||
        package == NULL || component_index >= package->component_count ||
        component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS)
    {
        return false;
    }
    component = grCustomMetaGetComponent(package, component_index);
    runtime_component = &grCustomMetaRuntimeComponents[component_index];
    if (!runtime_component->registered) {
        return false;
    }
    if (!grCustomMetaApplyWrapperTransform(
            runtime_component->wrapper, runtime_component->joint_id, component,
            runtime_component->base_x, runtime_component->base_y,
            runtime_component->base_rotation, runtime_component->base_scale_x,
            runtime_component->base_scale_y, x, y, rotation, scale_x,
            scale_y) ||
        !grCustomMetaApplyLinkedVisualTransform(
            component_index, component, x, y, rotation, scale_x, scale_y))
    {
        return false;
    }
    runtime_component->edit_x = x;
    runtime_component->edit_y = y;
    runtime_component->edit_rotation = rotation;
    runtime_component->edit_scale_x = scale_x;
    runtime_component->edit_scale_y = scale_y;
    /* Editing displays the path origin. Resuming at the frozen phase is
     * also a teleport; only subsequent motion samples carry fighters. */
    runtime_component->reset_motion_previous = 1;
    if (component->motion_index != GR_CUSTOM_META_NO_INDEX) {
        grCustomMetaRecordRuntimeVisualMotion(
            component->motion_index, grCustomMetaRuntimeMotionFrame,
            runtime_component->wrapper);
    }
    return component->collision_count == 0 || grCustomMetaApplySurfaceToLines(
        component_index, GR_CUSTOM_META_NO_INDEX,
        &grCustomMetaRuntimeComponentSurface[component_index]);
}

bool grCustomMetaSetComponentHidden(u16 component_index, bool hidden)
{
    const GrCustomMetaHeader* package =
        grCustomMetaGetActiveStagePackage();
    GrCustomMetaRuntimeComponent* runtime_component;

    if (!grCustomMetaCollisionStorageIsLive() ||
        package == NULL || component_index >= package->component_count ||
        component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS)
    {
        return false;
    }
    runtime_component = &grCustomMetaRuntimeComponents[component_index];
    if (!runtime_component->registered ||
        !grCustomMetaSetWrapperHidden(
            runtime_component->wrapper, runtime_component->joint_id,
            runtime_component->render_flags, hidden) ||
        !grCustomMetaSetLinkedVisualsHidden(component_index, hidden))
    {
        return false;
    }
    runtime_component->hidden = hidden;
    return runtime_component->joint_id < 0 || grCustomMetaApplySurfaceToLines(
        component_index, GR_CUSTOM_META_NO_INDEX,
        &grCustomMetaRuntimeComponentSurface[component_index]);
}

bool grCustomMetaGetComponentSurface(
    u16 component_index, GrCustomMetaSurfaceState* out_surface)
{
    if (!grCustomMetaCollisionStorageIsLive() || out_surface == NULL ||
        component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS ||
        grCustomMetaRuntimeComponentSurfaceValid[component_index] == 0)
    {
        return false;
    }
    *out_surface =
        grCustomMetaRuntimeComponentSurface[component_index];
    return true;
}

bool grCustomMetaSetComponentSurface(
    u16 component_index, const GrCustomMetaSurfaceState* surface)
{
    return grCustomMetaSetComponentSurfaceOverrides(
        component_index, surface, GR_CUSTOM_META_SURFACE_OVERRIDE_ALL);
}

bool grCustomMetaGetComponentDefaultSurface(
    u16 component_index, GrCustomMetaSurfaceState* out_surface)
{
    if (!grCustomMetaCollisionStorageIsLive() || out_surface == NULL ||
        component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS ||
        !grCustomMetaRuntimeComponentSurfaceValid[component_index]) {
        return false;
    }
    *out_surface = grCustomMetaRuntimeComponents[component_index].base_surface;
    return true;
}

static bool grCustomMetaSurfaceStateEqual(const GrCustomMetaSurfaceState* a,
                                           const GrCustomMetaSurfaceState* b)
{
    return a->material == b->material &&
        a->traction_code == b->traction_code &&
        a->drop_through == b->drop_through &&
        a->left_ledge == b->left_ledge &&
        a->right_ledge == b->right_ledge && a->techable == b->techable;
}

static GrCustomMetaSurfaceState grCustomMetaResolveSurfaceOverrides(
    const GrCustomMetaSurfaceState* base,
    const GrCustomMetaSurfaceState* surface, u16 overrides)
{
    GrCustomMetaSurfaceState effective = *base;
    if (overrides & GR_CUSTOM_META_SURFACE_OVERRIDE_MATERIAL) {
        effective.material = surface->material;
    }
    if (overrides & GR_CUSTOM_META_SURFACE_OVERRIDE_DROP_THROUGH) {
        effective.drop_through = surface->drop_through;
    }
    if (overrides & GR_CUSTOM_META_SURFACE_OVERRIDE_LEFT_LEDGE) {
        effective.left_ledge = surface->left_ledge;
    }
    if (overrides & GR_CUSTOM_META_SURFACE_OVERRIDE_RIGHT_LEDGE) {
        effective.right_ledge = surface->right_ledge;
    }
    if (overrides & GR_CUSTOM_META_SURFACE_OVERRIDE_TECHABLE) {
        effective.techable = surface->techable;
    }
    if (overrides & GR_CUSTOM_META_SURFACE_OVERRIDE_TRACTION) {
        effective.traction_code = surface->traction_code;
    }
    return effective;
}

bool grCustomMetaSetComponentSurfaceOverrides(
    u16 component_index, const GrCustomMetaSurfaceState* surface, u16 overrides)
{
    GrCustomMetaRuntimeComponent* component;
    GrCustomMetaSurfaceState effective;
    u8 previous;

    if (!grCustomMetaCollisionStorageIsLive() ||
        grCustomMetaGetActiveStagePackage() == NULL ||
        component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS ||
        grCustomMetaRuntimeComponentSurfaceValid[component_index] == 0 ||
        !grCustomMetaSurfaceStateIsValid(surface) ||
        (overrides & ~GR_CUSTOM_META_SURFACE_OVERRIDE_ALL) != 0)
    {
        return false;
    }
    component = &grCustomMetaRuntimeComponents[component_index];
    effective = grCustomMetaResolveSurfaceOverrides(&component->base_surface, surface, overrides);
    previous = component->surface_overrides;
    /* Geometry/shape setters reapply the stored surface to every rebuilt line.
     * A shape-only UI edit therefore needs no second pass over all lines. */
    if (previous == overrides && grCustomMetaSurfaceStateEqual(
            &grCustomMetaRuntimeComponentSurface[component_index], &effective))
    {
        return true;
    }
    component->surface_overrides = (u8) overrides;
    if (!grCustomMetaApplySurfaceToLines(component_index, GR_CUSTOM_META_NO_INDEX, &effective)) {
        component->surface_overrides = previous;
        return false;
    }
    grCustomMetaRuntimeComponentSurface[component_index] = effective;
    return true;
}

static bool grCustomMetaPackageLineEmpty(
    const GrCustomMetaHeader* package, const GrCustomMetaLine* line)
{
    const GrCustomMetaVertex* v0 = grCustomMetaGetVertex(package, line->v0);
    const GrCustomMetaVertex* v1 = grCustomMetaGetVertex(package, line->v1);
    return (line->hi_flags & LINE_FLAG_EMPTY) != 0 ||
        (v0 != NULL && v1 != NULL && v0->x == v1->x && v0->y == v1->y);
}

static s16 grCustomMetaCloneNeighbor(const GrCustomMetaHeader* package,
                                      s16 index, u16 slot, bool previous)
{
    u32 steps = 0;
    while (index >= 0 && steps++ < package->line_count) {
        const GrCustomMetaLine* line = grCustomMetaGetLine(package, index);
        if (line == NULL) {
            return -1;
        }
        if (!grCustomMetaPackageLineEmpty(package, line)) {
            return grCustomMetaFindRuntimeLine(
                index, slot, grCustomMetaRuntimeCollisionLineCount);
        }
        index = previous ? line->prev0 : line->next0;
    }
    return -1;
}

bool grCustomMetaAcquireCloneSlot(u16 component_index, HSD_JObj* wrapper,
                                  u16* out_slot)
{
    const GrCustomMetaHeader* package =
        grCustomMetaGetActiveStagePackage();
    GrCustomMetaRuntimeComponent* source;
    GrCustomMetaRuntimeClone* clone = NULL;
    MapJoint* source_joint;
    MapJoint* clone_joint;
    CollVtx* coll_vtx;
    CollLine* coll_lines;
    const GrCustomMetaComponent* component;
    u16 used_lines = 0;
    u16 used_vertices = 0;
    u16 clone_slot;
    u32 i;

    if (out_slot == NULL) {
        return false;
    }
    *out_slot = GR_CUSTOM_META_NO_INDEX;
    if (!grCustomMetaCollisionStorageIsLive() ||
        package == NULL || wrapper == NULL ||
        component_index >= package->component_count ||
        component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS)
    {
        return false;
    }
    source = &grCustomMetaRuntimeComponents[component_index];
    component = grCustomMetaGetComponent(package, component_index);
    if (!source->registered || component == NULL)
    {
        return false;
    }
    for (i = 0; i < grCustomMetaRuntimeCloneCapacity; i++) {
        if (grCustomMetaRuntimeClones[i].reserved &&
            !grCustomMetaRuntimeClones[i].active)
        {
            clone = &grCustomMetaRuntimeClones[i];
            clone_slot = i;
            *out_slot = clone_slot;
            break;
        }
    }
    if (clone == NULL) {
        return false;
    }

    source_joint = source->joint_id >= 0 ?
        grCustomMetaOriginalJoint(source->joint_id) : NULL;
    if (source_joint != NULL) { used_vertices = source_joint->vtx_count; }
    clone_joint = &grCustomMetaRuntimeJoints[clone->joint_id];
    coll_vtx = mpGetGroundCollVtx();
    coll_lines = mpGetGroundCollLine();
    if (coll_vtx == NULL || coll_lines == NULL ||
        used_vertices > clone->vertex_capacity ||
        component->collision_count > clone->line_capacity)
    {
        *out_slot = GR_CUSTOM_META_NO_INDEX;
        return false;
    }
    clone_joint->vtx_count = used_vertices;
    clone_joint->ranges[MapLineGroup_Dynamic].start = clone->line_start;
    clone_joint->ranges[MapLineGroup_Dynamic].count = component->collision_count;
    for (i = 0; i < used_vertices; i++) {
        CollVtx* source_vertex =
            &coll_vtx[source_joint->vtx_start + i];
        CollVtx* clone_vertex =
            &coll_vtx[clone_joint->vtx_start + i];

        GR_CUSTOM_COLL_BASE_X(*clone_vertex) = GR_CUSTOM_COLL_BASE_X(*source_vertex);
        GR_CUSTOM_COLL_BASE_Y(*clone_vertex) = GR_CUSTOM_COLL_BASE_Y(*source_vertex);
        clone_vertex->pos = source_vertex->pos;
        GR_CUSTOM_COLL_PREV_X(*clone_vertex) = GR_CUSTOM_COLL_PREV_X(*source_vertex);
        GR_CUSTOM_COLL_PREV_Y(*clone_vertex) = GR_CUSTOM_COLL_PREV_Y(*source_vertex);
    }
    for (i = 0; i < package->line_count; i++) {
        const GrCustomMetaLine* line = grCustomMetaGetLine(package, i);
        MapLine* target;
        u16 index;
        if (line == NULL || line->component_index != component_index) { continue; }
        index = clone->line_start + used_lines++;
        target = &grCustomMetaRuntimeLines[index];
        target->v0_idx = clone_joint->vtx_start +
            grCustomMetaRuntimeVertexForPackageVertex(source->joint_id, line->v0) - source_joint->vtx_start;
        target->v1_idx = clone_joint->vtx_start +
            grCustomMetaRuntimeVertexForPackageVertex(source->joint_id, line->v1) - source_joint->vtx_start;
        target->hi_flags = line->hi_flags;
        if (grCustomMetaPackageLineEmpty(package, line)) {
            target->hi_flags |= LINE_FLAG_EMPTY;
        }
        target->lo_flags = line->lo_flags;
        target->prev_id1 = target->next_id1 = -1;
        grCustomMetaRuntimeLinePackageIndex[index] = i;
        grCustomMetaRuntimeLineComponentIndex[index] = component_index;
        coll_lines[index].flags = target->hi_flags | LINE_FLAG_ENABLED;
    }
    for (i = 0; i < clone->line_capacity; i++) {
        u16 index = clone->line_start + i;
        MapLine* target = &grCustomMetaRuntimeLines[index];
        grCustomMetaRuntimeLineLedgeEndpoints[index] = 0;
        if (i < used_lines) {
            const GrCustomMetaLine* line = grCustomMetaGetLine(
                package, grCustomMetaRuntimeLinePackageIndex[index]);
            /* Preserve the engine's empty-record topology in each clone.
             * IDs remain present; neighbours bypass point placeholders. */
            if (target->hi_flags & LINE_FLAG_EMPTY) {
                target->prev_id0 = target->next_id0 = -1;
            } else {
                target->prev_id0 = grCustomMetaCloneNeighbor(
                    package, line->prev0, clone_slot, true);
                target->next_id0 = grCustomMetaCloneNeighbor(
                    package, line->next0, clone_slot, false);
            }
        } else {
            grCustomMetaRuntimeLinePackageIndex[index] = GR_CUSTOM_META_NO_INDEX;
            grCustomMetaRuntimeLineComponentIndex[index] = GR_CUSTOM_META_NO_INDEX;
            coll_lines[index].flags = 0;
        }
    }
    if (used_vertices != 0) { grCustomMetaSetLocalJointBounds(clone_joint, coll_vtx); }
    grCustomMetaRuntimeJointMirrored[clone->joint_id] = 0;
    clone->source_component_index = component_index;
    /* Acquisition starts with unshaped source collision. The caller installs
     * its complete shape/default kinds atomically before publishing the item. */
    clone->collision_kind_slot = GR_CUSTOM_META_KIND_AUTO_SLOT;
    clone->motion_override = 0;
    memset(&clone->motion, 0, sizeof(clone->motion));
    clone->base_surface = source->base_surface;
    clone->surface_overrides = 0;

    grCustomMetaResetCloneWrapperBaseline(wrapper, source);
    clone->wrapper = wrapper;
    clone->active = 1;
    clone->reset_motion_previous = 1;
    clone->hidden = 0;
    clone->render_flags = wrapper->flags & JOBJ_ROOT_MASK;
    clone->base_x = source->base_x;
    clone->base_y = source->base_y;
    clone->base_rotation = source->base_rotation;
    clone->base_scale_x = source->base_scale_x;
    clone->base_scale_y = source->base_scale_y;
    clone->edit_x = component->x;
    clone->edit_y = component->y;
    clone->edit_rotation = component->rotation;
    clone->edit_scale_x = component->scale_x;
    clone->edit_scale_y = component->scale_y;
    mpJointSetJObj(clone->joint_id, wrapper);
    mpJointListAdd(clone->joint_id);
    HSD_JObjClearFlags(wrapper, JOBJ_HIDDEN);
    mpLib_80055E9C(clone->joint_id);
    mpJointUpdateBounding(clone->joint_id);
    grCustomMetaRefreshJointKinds(clone->joint_id);
    mpLib_80057424(clone->joint_id);
    grCustomMetaRuntimeCloneSurface[clone_slot] = clone->base_surface;
    grCustomMetaRuntimeCloneSurfaceValid[clone_slot] = 1;
    if (!grCustomMetaApplySurfaceToLines(
            clone->source_component_index, clone_slot,
            &grCustomMetaRuntimeCloneSurface[clone_slot]))
    {
        grCustomMetaRuntimeCloneSurfaceValid[clone_slot] = 0;
        mpLib_80057BC0(clone->joint_id);
        mpJointSetJObj(clone->joint_id, NULL);
        clone->wrapper = NULL;
        clone->active = 0;
        clone->hidden = 1;
        *out_slot = GR_CUSTOM_META_NO_INDEX;
        return false;
    }
    grCustomMetaRuntimeActiveCloneCount++;
    return true;
}

u16 grCustomMetaGetCloneCapacityForComponent(u16 component_index)
{
    const GrCustomMetaHeader* package =
        grCustomMetaGetActiveStagePackage();
    u16 capacity = 0;
    u16 i;

    if (!grCustomMetaCollisionStorageIsLive() ||
        package == NULL || component_index >= package->component_count ||
        component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS)
    {
        return 0;
    }
    if (!grCustomMetaRuntimeComponents[component_index].registered)
    {
        return 0;
    }
    for (i = 0; i < grCustomMetaRuntimeCloneCapacity; i++) {
        const GrCustomMetaRuntimeClone* clone =
            &grCustomMetaRuntimeClones[i];

        if (clone->reserved && !clone->active)
        {
            capacity++;
        }
    }
    return capacity;
}

bool grCustomMetaSetCloneTransform(u16 slot, f32 x, f32 y, f32 rotation,
                                   f32 scale_x, f32 scale_y)
{
    const GrCustomMetaHeader* package =
        grCustomMetaGetActiveStagePackage();
    GrCustomMetaRuntimeClone* clone;
    const GrCustomMetaComponent* component;

    if (!grCustomMetaCollisionStorageIsLive() ||
        package == NULL || slot >= grCustomMetaRuntimeCloneCapacity) {
        return false;
    }
    clone = &grCustomMetaRuntimeClones[slot];
    if (!clone->active ||
        clone->source_component_index >= package->component_count)
    {
        return false;
    }
    component = grCustomMetaGetComponent(
        package, clone->source_component_index);
    if (!grCustomMetaApplyWrapperTransform(
            clone->wrapper, clone->joint_id, component, clone->base_x,
            clone->base_y, clone->base_rotation, clone->base_scale_x,
            clone->base_scale_y, x, y, rotation, scale_x, scale_y))
    {
        return false;
    }
    clone->edit_x = x;
    clone->edit_y = y;
    clone->edit_rotation = rotation;
    clone->edit_scale_x = scale_x;
    clone->edit_scale_y = scale_y;
    clone->reset_motion_previous = 1;
    return grCustomMetaApplySurfaceToLines(
        clone->source_component_index, slot,
        &grCustomMetaRuntimeCloneSurface[slot]);
}

bool grCustomMetaSetCloneHidden(u16 slot, bool hidden)
{
    GrCustomMetaRuntimeClone* clone;

    if (!grCustomMetaCollisionStorageIsLive() ||
        slot >= grCustomMetaRuntimeCloneCapacity) {
        return false;
    }
    clone = &grCustomMetaRuntimeClones[slot];
    if (!clone->active ||
        !grCustomMetaSetWrapperHidden(
            clone->wrapper, clone->joint_id, clone->render_flags, hidden))
    {
        return false;
    }
    if (clone->hidden != hidden) {
        clone->reset_motion_previous = 1;
    }
    clone->hidden = hidden;
    return grCustomMetaApplySurfaceToLines(
        clone->source_component_index, slot,
        &grCustomMetaRuntimeCloneSurface[slot]);
}

bool grCustomMetaGetCloneSurface(
    u16 slot, GrCustomMetaSurfaceState* out_surface)
{
    if (!grCustomMetaCollisionStorageIsLive() || out_surface == NULL ||
        slot >= GR_CUSTOM_META_MAX_RUNTIME_CLONES ||
        grCustomMetaRuntimeCloneSurfaceValid[slot] == 0)
    {
        return false;
    }
    *out_surface = grCustomMetaRuntimeCloneSurface[slot];
    return true;
}

bool grCustomMetaSetCloneSurface(
    u16 slot, const GrCustomMetaSurfaceState* surface)
{
    return grCustomMetaSetCloneSurfaceOverrides(
        slot, surface, GR_CUSTOM_META_SURFACE_OVERRIDE_ALL);
}

bool grCustomMetaSetCloneSurfaceOverrides(
    u16 slot, const GrCustomMetaSurfaceState* surface, u16 overrides)
{
    GrCustomMetaRuntimeClone* clone;
    GrCustomMetaSurfaceState effective;
    u8 previous;

    if (!grCustomMetaCollisionStorageIsLive() ||
        grCustomMetaGetActiveStagePackage() == NULL ||
        slot >= grCustomMetaRuntimeCloneCapacity ||
        slot >= GR_CUSTOM_META_MAX_RUNTIME_CLONES ||
        !grCustomMetaSurfaceStateIsValid(surface) ||
        (overrides & ~GR_CUSTOM_META_SURFACE_OVERRIDE_ALL) != 0)
    {
        return false;
    }
    clone = &grCustomMetaRuntimeClones[slot];
    if (!clone->active || grCustomMetaRuntimeCloneSurfaceValid[slot] == 0)
    {
        return false;
    }
    effective = grCustomMetaResolveSurfaceOverrides(&clone->base_surface, surface, overrides);
    previous = clone->surface_overrides;
    /* Geometry/shape setters reapply the stored surface to every rebuilt line.
     * A shape-only UI edit therefore needs no second pass over all lines. */
    if (previous == overrides && grCustomMetaSurfaceStateEqual(
            &grCustomMetaRuntimeCloneSurface[slot], &effective))
    {
        return true;
    }
    clone->surface_overrides = (u8) overrides;
    if (!grCustomMetaApplySurfaceToLines(clone->source_component_index, slot, &effective)) {
        clone->surface_overrides = previous;
        return false;
    }
    grCustomMetaRuntimeCloneSurface[slot] = effective;
    return true;
}

bool grCustomMetaReleaseCloneSlot(u16 slot)
{
    GrCustomMetaRuntimeClone* clone;
    GrCustomEditCollisionKinds empty;

    if (!grCustomMetaCollisionStorageIsLive() ||
        slot >= grCustomMetaRuntimeCloneCapacity) {
        return false;
    }
    clone = &grCustomMetaRuntimeClones[slot];
    if (!clone->active) {
        return false;
    }
    memset(&empty, 0, sizeof(empty));
    if (!grCustomMetaSetCloneGeometryStateWithKinds(slot, clone->edit_x,
            clone->edit_y, clone->edit_rotation, clone->edit_scale_x,
            clone->edit_scale_y, NULL, NULL, &empty)) { return false; }
    grCustomMetaClearShapeWarm();
    grCustomMetaSetWrapperHidden(
        clone->wrapper, clone->joint_id, clone->render_flags, true);
    mpLib_80057BC0(clone->joint_id);
    mpJointSetJObj(clone->joint_id, NULL);
    clone->wrapper = NULL;
    clone->active = 0;
    clone->hidden = 1;
    clone->surface_overrides = 0;
    clone->collision_kind_slot = 0;
    grCustomMetaRuntimeCloneSurface[slot] = clone->base_surface;
    grCustomMetaRuntimeCloneSurfaceValid[slot] = 0;
    if (grCustomMetaRuntimeActiveCloneCount > 0) {
        grCustomMetaRuntimeActiveCloneCount--;
    }
    return true;
}

static bool grCustomMetaBoundsAreValid(const GrCustomMetaBounds* bounds)
{
    return bounds != NULL &&
           grCustomMetaFloatIsFinite(bounds->left) &&
           grCustomMetaFloatIsFinite(bounds->right) &&
           grCustomMetaFloatIsFinite(bounds->top) &&
           grCustomMetaFloatIsFinite(bounds->bottom) &&
           bounds->left >= -10000.0F && bounds->right <= 10000.0F &&
           bounds->bottom >= -10000.0F && bounds->top <= 10000.0F &&
           bounds->right - bounds->left >= 1.0F &&
           bounds->top - bounds->bottom >= 1.0F;
}

bool grCustomMetaGetBlastBounds(GrCustomMetaBounds* out_bounds)
{
    if (out_bounds == NULL || !grCustomMetaRuntimeStageActive ||
        grCustomMetaGetActiveStagePackage() == NULL)
    {
        return false;
    }
    out_bounds->left = stage_info.blast_zone.left + stage_info.cam_info.cam_x_offset;
    out_bounds->right = stage_info.blast_zone.right + stage_info.cam_info.cam_x_offset;
    out_bounds->top = stage_info.blast_zone.top + stage_info.cam_info.cam_y_offset;
    out_bounds->bottom = stage_info.blast_zone.bottom + stage_info.cam_info.cam_y_offset;
    return grCustomMetaBoundsAreValid(out_bounds);
}

static bool grCustomMetaWriteBlastBounds(const GrCustomMetaBounds* bounds)
{
    GrCustomMetaBounds stored;

    if (!grCustomMetaRuntimeStageActive ||
        grCustomMetaGetActiveStagePackage() == NULL ||
        !grCustomMetaBoundsAreValid(bounds))
    {
        return false;
    }
    stored.left = bounds->left - stage_info.cam_info.cam_x_offset;
    stored.right = bounds->right - stage_info.cam_info.cam_x_offset;
    stored.top = bounds->top - stage_info.cam_info.cam_y_offset;
    stored.bottom = bounds->bottom - stage_info.cam_info.cam_y_offset;
    if (!grCustomMetaFloatIsFinite(stored.left) ||
        !grCustomMetaFloatIsFinite(stored.right) ||
        !grCustomMetaFloatIsFinite(stored.top) ||
        !grCustomMetaFloatIsFinite(stored.bottom) ||
        stored.left >= stored.right || stored.bottom >= stored.top)
    {
        return false;
    }
    stage_info.blast_zone.left = stored.left;
    stage_info.blast_zone.right = stored.right;
    stage_info.blast_zone.top = stored.top;
    stage_info.blast_zone.bottom = stored.bottom;
    return true;
}

bool grCustomMetaSetBlastBounds(const GrCustomMetaBounds* bounds)
{
    if (!grCustomMetaWriteBlastBounds(bounds)) {
        return false;
    }
    grCustomMetaRuntimeBlastOverride = *bounds;
    grCustomMetaRuntimeBlastOverrideValid = 1;
    return true;
}

bool grCustomMetaApplyBlastBounds(void)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaMetadata* metadata;
    GrCustomMetaBounds bounds;

    if (grCustomMetaRuntimeBlastOverrideValid) {
        return grCustomMetaWriteBlastBounds(&grCustomMetaRuntimeBlastOverride);
    }
    metadata = grCustomMetaGetMetadata(package);
    if (metadata == NULL) {
        return false;
    }
    bounds.left = metadata->blast_left;
    bounds.right = metadata->blast_right;
    bounds.top = metadata->blast_top;
    bounds.bottom = metadata->blast_bottom;
    return grCustomMetaWriteBlastBounds(&bounds);
}

bool grCustomMetaResetBlastBounds(void)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaMetadata* metadata;
    GrCustomMetaBounds bounds;

    if (package == NULL) {
        return false;
    }
    metadata = grCustomMetaGetMetadata(package);
    if (metadata == NULL) {
        return false;
    }
    bounds.left = metadata->blast_left;
    bounds.right = metadata->blast_right;
    bounds.top = metadata->blast_top;
    bounds.bottom = metadata->blast_bottom;
    return grCustomMetaSetBlastBounds(&bounds);
}

static void grCustomMetaBoundsInclude(GrCustomMetaBounds* bounds, f32 x, f32 y)
{
    if (x < bounds->left) { bounds->left = x; }
    if (x > bounds->right) { bounds->right = x; }
    if (y < bounds->bottom) { bounds->bottom = y; }
    if (y > bounds->top) { bounds->top = y; }
}

bool grCustomMetaGetPackageComponentLocalBounds(
    const GrCustomMetaHeader* package, u16 component_index,
    GrCustomMetaBounds* out_bounds)
{
    const GrCustomMetaComponent* component;
    GrCustomMetaBounds bounds = { 1000000.0F, -1000000.0F,
                                 -1000000.0F, 1000000.0F };
    f32 c;
    f32 s;
    bool found = false;
    u32 i;

    if (out_bounds == NULL || package == NULL ||
        component_index >= package->component_count)
    {
        return false;
    }
    component = grCustomMetaGetComponent(package, component_index);
    if (component == NULL || !grCustomMetaFloatIsFinite(component->rotation) ||
        !grCustomMetaFloatIsFinite(component->scale_x) ||
        !grCustomMetaFloatIsFinite(component->scale_y) ||
        component->scale_x <= 0.0F || component->scale_y <= 0.0F)
    {
        return false;
    }
    c = cosf(component->rotation * GR_CUSTOM_META_DEG_TO_RAD);
    s = sinf(component->rotation * GR_CUSTOM_META_DEG_TO_RAD);
    for (i = 0; i < package->line_count; i++) {
        const GrCustomMetaLine* line = grCustomMetaGetLine(package, i);
        u16 endpoint;

        if (line == NULL || line->component_index != component_index) {
            continue;
        }
        for (endpoint = 0; endpoint < 2; endpoint++) {
            const GrCustomMetaVertex* vertex = grCustomMetaGetVertex(
                package, endpoint == 0 ? line->v0 : line->v1);
            f32 x;
            f32 y;
            f32 local_x;
            f32 local_y;

            if (vertex == NULL) { return false; }
            x = vertex->x;
            y = vertex->y;
            if (component->motion_index == GR_CUSTOM_META_NO_INDEX) {
                x -= component->x;
                y -= component->y;
            }
            local_x = (x * c + y * s) / component->scale_x;
            local_y = (-x * s + y * c) / component->scale_y;
            if (!grCustomMetaFloatIsFinite(local_x) ||
                !grCustomMetaFloatIsFinite(local_y))
            {
                return false;
            }
            grCustomMetaBoundsInclude(&bounds, local_x, local_y);
            found = true;
        }
    }
    if (!found || bounds.right - bounds.left < 0.0001F ||
        bounds.top - bounds.bottom < 0.0001F)
    {
        const GrCustomMetaVisual* visual = grCustomMetaGetVisual(
            package, component->visual_binding_index);
        if (visual == NULL || !grCustomMetaFloatIsFinite(visual->width) ||
            !grCustomMetaFloatIsFinite(visual->height) ||
            visual->width <= 0.0F || visual->height <= 0.0F)
        {
            return false;
        }
        /* A floor-only collider has no thickness. Use its declared visual
         * dimension for handles without manufacturing collision geometry. */
        if (!found || bounds.right - bounds.left < 0.0001F) {
            bounds.right = visual->width * 0.5F / component->scale_x;
            bounds.left = -bounds.right;
        }
        if (!found || bounds.top - bounds.bottom < 0.0001F) {
            bounds.top = visual->height * 0.5F / component->scale_y;
            bounds.bottom = -bounds.top;
        }
    }
    if (!grCustomMetaFloatIsFinite(bounds.left) ||
        !grCustomMetaFloatIsFinite(bounds.right) ||
        !grCustomMetaFloatIsFinite(bounds.top) ||
        !grCustomMetaFloatIsFinite(bounds.bottom))
    {
        return false;
    }
    *out_bounds = bounds;
    return true;
}

bool grCustomMetaGetComponentLocalBounds(
    u16 component_index, GrCustomMetaBounds* out_bounds)
{
    return grCustomMetaGetPackageComponentLocalBounds(
        grCustomMetaGetActiveStagePackage(), component_index, out_bounds);
}

bool grCustomMetaGetRuntimeComponentBounds(
    u16 component_index, u16 clone_slot, GrCustomMetaBounds* out_bounds)
{
    CollVtx* vertices = mpGetGroundCollVtx();
    bool found = false;
    u16 i;

    if (!grCustomMetaCollisionStorageIsLive() ||
        out_bounds == NULL || vertices == NULL ||
        component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS ||
        (clone_slot != GR_CUSTOM_META_NO_INDEX &&
         clone_slot >= GR_CUSTOM_META_MAX_RUNTIME_CLONES))
    {
        return false;
    }
    out_bounds->left = 1000000.0F;
    out_bounds->right = -1000000.0F;
    out_bounds->top = -1000000.0F;
    out_bounds->bottom = 1000000.0F;
    for (i = 0; i < grCustomMetaRuntimeCollisionLineCount; i++) {
        const MapLine* line;
        const CollVtx* endpoints[2];
        u16 endpoint_index;

        if (!grCustomMetaShapeLineActive(i) ||
            grCustomMetaRuntimeLineComponentIndex[i] != component_index ||
            grCustomMetaRuntimeLineCloneSlot[i] != clone_slot)
        {
            continue;
        }
        line = &grCustomMetaRuntimeLines[i];
        endpoints[0] = &vertices[line->v0_idx];
        endpoints[1] = &vertices[line->v1_idx];
        for (endpoint_index = 0; endpoint_index < 2; endpoint_index++) {
            const Vec2* point = &endpoints[endpoint_index]->pos;

            if (point->x < out_bounds->left) {
                out_bounds->left = point->x;
            }
            if (point->x > out_bounds->right) {
                out_bounds->right = point->x;
            }
            if (point->y < out_bounds->bottom) {
                out_bounds->bottom = point->y;
            }
            if (point->y > out_bounds->top) {
                out_bounds->top = point->y;
            }
            found = true;
        }
    }
    if (!found) {
        HSD_JObj* wrapper;
        f32 scale_x;
        found = grCustomMetaActorBounds(component_index, clone_slot,
            out_bounds, &wrapper, &scale_x, NULL);
    }
    return found;
}

/* Translation envelope relative to the collision pose currently installed.
 * Read wrapper translation rather than the motion clock: the editor can hold
 * an authored pose while the gameplay clock remains at an arbitrary frame. */
static bool grCustomMetaCameraMotionBounds(u16 index, u16 slot,
    GrCustomMetaBounds* shifts)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component;
    const GrCustomMetaMotion* motion;
    const GrCustomEditMotion* edit_motion;
    GrCustomMetaRuntimeComponent* runtime;
    HSD_JObj* wrapper;
    f32 base_x, base_y, edit_x, edit_y, rotation, scale_x, scale_y;
    f32 current_x = 0.0F, current_y = 0.0F;
    f32 old_c, old_s, c, s, local_x, local_y, x, y;
    bool override;
    u16 i, count;

    shifts->left = shifts->right = shifts->top = shifts->bottom = 0.0F;
    /* Residual stage lines have no owner or clone slot. Reserved clone lines
     * also have no owner, but retain their slot and parked storage vertices. */
    if (index == GR_CUSTOM_META_NO_INDEX)
        return slot == GR_CUSTOM_META_NO_INDEX;
    component = grCustomMetaGetComponent(package, index);
    if (component == NULL || index >= grCustomMetaRuntimeComponentCount)
        return false;
    runtime = &grCustomMetaRuntimeComponents[index];
    if (slot == GR_CUSTOM_META_NO_INDEX) {
        if (runtime->hidden) return false;
        wrapper = runtime->wrapper;
        base_x = runtime->base_x; base_y = runtime->base_y;
        edit_x = runtime->edit_x; edit_y = runtime->edit_y;
        rotation = runtime->edit_rotation;
        scale_x = runtime->edit_scale_x; scale_y = runtime->edit_scale_y;
        override = runtime->motion_override;
        edit_motion = &runtime->motion;
    } else {
        GrCustomMetaRuntimeClone* clone;
        if (slot >= grCustomMetaRuntimeCloneCapacity) return false;
        clone = &grCustomMetaRuntimeClones[slot];
        if (!clone->active || clone->hidden) return false;
        wrapper = clone->wrapper;
        base_x = clone->base_x; base_y = clone->base_y;
        edit_x = clone->edit_x; edit_y = clone->edit_y;
        rotation = clone->edit_rotation;
        scale_x = clone->edit_scale_x; scale_y = clone->edit_scale_y;
        override = clone->motion_override;
        edit_motion = &clone->motion;
    }
    motion = grCustomMetaGetMotion(package, component->motion_index);
    if ((override && edit_motion->type == 0) || (!override && motion == NULL))
        return true;
    if (wrapper != NULL) {
        old_c = cosf(component->rotation * GR_CUSTOM_META_DEG_TO_RAD);
        old_s = sinf(component->rotation * GR_CUSTOM_META_DEG_TO_RAD);
        c = cosf(rotation * GR_CUSTOM_META_DEG_TO_RAD);
        s = sinf(rotation * GR_CUSTOM_META_DEG_TO_RAD);
        local_x = ((base_x - component->x) * old_c +
                   (base_y - component->y) * old_s) / component->scale_x;
        local_y = (-(base_x - component->x) * old_s +
                   (base_y - component->y) * old_c) / component->scale_y;
        current_x = wrapper->translate.x -
            (edit_x + local_x * scale_x * c - local_y * scale_y * s);
        current_y = wrapper->translate.y -
            (edit_y + local_x * scale_x * s + local_y * scale_y * c);
    } else if (grCustomMetaRuntimeMotionClock != 0) {
        if (override) {
            grCustomMetaEditMotionPosition(edit_motion,
                grCustomMetaRuntimeMotionClock - 1, &current_x, &current_y);
        } else {
            grCustomMetaMotionPosition(package, motion,
                grCustomMetaRuntimeMotionClock - 1, &current_x, &current_y);
            current_x -= component->x; current_y -= component->y;
        }
    }
    count = override ? edit_motion->count :
        (motion->type == GR_CUSTOM_META_MOTION_TYPE_PATH ? motion->point_count : 2);
    if (count == 0) return true;
    shifts->left = shifts->bottom = F32_MAX;
    shifts->right = shifts->top = -F32_MAX;
    for (i = 0; i < count; ++i) {
        if (override) {
            x = edit_motion->points[i].x; y = edit_motion->points[i].y;
        } else if (motion->type == GR_CUSTOM_META_MOTION_TYPE_PATH) {
            const GrCustomMetaMotionPoint* point = grCustomMetaGetMotionPoint(
                package, motion->point_start + i);
            if (point == NULL) return false;
            x = point->x - component->x; y = point->y - component->y;
        } else {
            x = (i ? motion->end_x : motion->start_x) - component->x;
            y = (i ? motion->end_y : motion->start_y) - component->y;
        }
        grCustomMetaBoundsInclude(shifts, x - current_x, y - current_y);
    }
    return true;
}

static bool grCustomMetaCameraCompatibilityFloor(
    const GrCustomMetaHeader* package, u16 line_index)
{
    const GrCustomMetaLine* line;
    const GrCustomMetaMetadata* metadata;
    const GrCustomMetaVertex *a, *b;
    const char* base;

    if (grCustomMetaRuntimeLineComponentIndex[line_index] != GR_CUSTOM_META_NO_INDEX ||
        grCustomMetaRuntimeLineCloneSlot[line_index] != GR_CUSTOM_META_NO_INDEX)
        return false;
    line = grCustomMetaGetLine(package,
        grCustomMetaRuntimeLinePackageIndex[line_index]);
    metadata = grCustomMetaGetMetadata(package);
    if (line == NULL || metadata == NULL ||
        line->component_index != GR_CUSTOM_META_NO_INDEX ||
        line->hi_flags != GR_CUSTOM_META_LINE_FLOOR ||
        (line->lo_flags != 0 && line->lo_flags != LINE_FLAG_PLATFORM) ||
        line->prev0 != -1 || line->next0 != -1)
        return false;
    base = grCustomMetaGetStringByOffset(package, metadata->base_template_string);
    if (base == NULL || strcmp(base, "yoshis_story") != 0) return false;
    a = grCustomMetaGetVertex(package, line->v0);
    b = grCustomMetaGetVertex(package, line->v1);
    /* _yoshi_special_floor_line/_yoshi_dummy_floor_line reserve native floor
     * IDs with this exact, ownerless segment. It is not playable geometry.
     * Recognize that legacy signature without changing GRCS/card identities
     * or imposing a height cutoff on authored pieces or other residual lines. */
    return a != NULL && b != NULL && a->x == 0.0F && a->y == -5000.0F &&
           b->x == 1.0F && b->y == -5000.0F;
}

bool grCustomMetaGetGameplayCameraBounds(GrCustomMetaBounds* out_bounds)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    CollVtx* vertices = mpGetGroundCollVtx();
    GrCustomMetaBounds bounds = { F32_MAX, -F32_MAX, -F32_MAX, F32_MAX };
    GrCustomMetaBounds shifts;
    f32 scale = Ground_801C0498();
    u16 i, endpoint, owner = GR_CUSTOM_META_NO_INDEX, slot = GR_CUSTOM_META_NO_INDEX;
    bool found = false, visible = true, have_owner = false;
    int respawn;
    if (out_bounds == NULL || package == NULL || !grCustomMetaRuntimeStageActive ||
        !grCustomMetaCollisionStorageIsLive() || vertices == NULL ||
        !grCustomMetaFloatIsFinite(scale) || scale <= 0.0F) return false;
    for (i = 0; i < grCustomMetaRuntimeCollisionLineCount; ++i) {
        const MapLine* line = &grCustomMetaRuntimeLines[i];
        u16 next_owner = grCustomMetaRuntimeLineComponentIndex[i];
        u16 next_slot = grCustomMetaRuntimeLineCloneSlot[i];
        if (!grCustomMetaShapeLineActive(i) ||
            grCustomMetaCameraCompatibilityFloor(package, i)) continue;
        if (!have_owner || owner != next_owner || slot != next_slot) {
            owner = next_owner; slot = next_slot; have_owner = true;
            visible = grCustomMetaCameraMotionBounds(owner, slot, &shifts);
        }
        if (!visible) continue;
        for (endpoint = 0; endpoint < 2; ++endpoint) {
            const Vec2* point = &vertices[endpoint ? line->v1_idx : line->v0_idx].pos;
            grCustomMetaBoundsInclude(&bounds, point->x + shifts.left * scale,
                point->y + shifts.bottom * scale);
            grCustomMetaBoundsInclude(&bounds, point->x + shifts.right * scale,
                point->y + shifts.top * scale);
            found = true;
        }
    }
    if (!found) {
        const GrCustomMetaMetadata* metadata = grCustomMetaGetMetadata(package);
        if (metadata == NULL) return false;
        bounds.left = metadata->camera_left; bounds.right = metadata->camera_right;
        bounds.top = metadata->camera_top; bounds.bottom = metadata->camera_bottom;
    }
    /* Fighter clearance above floors and around entry/halo positions; no
     * fighter tracking means a death/respawn never collapses the fixed view. */
    bounds.left -= 15.0F; bounds.right += 15.0F;
    bounds.bottom -= 15.0F; bounds.top += 30.0F;
    for (respawn = 0; respawn < 2; ++respawn) {
        u16 count = grCustomMetaGetSpawnPointCount(respawn != 0);
        for (i = 0; i < count; ++i) {
            GrCustomMetaSpawn point;
            if (!grCustomMetaGetSpawnPoint(respawn != 0, i, &point)) continue;
            grCustomMetaBoundsInclude(&bounds, point.x * scale - 15.0F,
                point.y * scale - 15.0F);
            grCustomMetaBoundsInclude(&bounds, point.x * scale + 15.0F,
                point.y * scale + 30.0F);
        }
    }
    if (!grCustomMetaBoundsAreValid(&bounds)) return false;
    *out_bounds = bounds;
    return true;
}

bool grCustomMetaIsCloneVisualInstance(HSD_JObj* jobj)
{
    u16 i;

    if (jobj == NULL) {
        return false;
    }
    for (i = 0; i < grCustomMetaRuntimeCloneCapacity; i++) {
        const GrCustomMetaRuntimeClone* clone =
            &grCustomMetaRuntimeClones[i];

        if (clone->active && clone->wrapper != NULL &&
            HSD_JObjGetChild(clone->wrapper) == jobj)
        {
            return true;
        }
    }
    /* Draft instances share the same immutable visual child without a slot. */
    if (grCustomMetaRuntimeStageActive && (jobj->flags & JOBJ_INSTANCE) != 0) {
        for (i = 0; i < GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS; i++) {
            const GrCustomMetaRuntimeComponent* source =
                &grCustomMetaRuntimeComponents[i];
            if (source->registered && source->wrapper != NULL &&
                HSD_JObjGetChild(jobj) != NULL &&
                HSD_JObjGetChild(jobj) == HSD_JObjGetChild(source->wrapper))
            {
                return true;
            }
        }
    }
    return false;
}

static const void* grCustomMetaGetTableEntry(const GrCustomMetaHeader* header,
                                             u32 offset, u32 count,
                                             u32 stride, u32 index)
{
    const u8* base;

    if (header == NULL || index >= count) {
        return NULL;
    }
    if (!grCustomMetaRangeIsValid(offset, count, stride, header->total_size)) {
        return NULL;
    }
    base = (const u8*) header;
    return base + offset + index * stride;
}

const GrCustomMetaMetadata* grCustomMetaGetMetadata(
    const GrCustomMetaHeader* header)
{
    if (header == NULL) {
        return NULL;
    }
    return grCustomMetaGetTableEntry(header, header->metadata_offset, 1,
                                     GR_CUSTOM_META_METADATA_SIZE, 0);
}

const GrCustomMetaComponent* grCustomMetaGetComponent(
    const GrCustomMetaHeader* header, u32 index)
{
    if (header == NULL) {
        return NULL;
    }
    return grCustomMetaGetTableEntry(header, header->components_offset,
                                     header->component_count,
                                     GR_CUSTOM_META_COMPONENT_SIZE, index);
}

const GrCustomMetaVisual* grCustomMetaGetVisual(
    const GrCustomMetaHeader* header, u32 index)
{
    if (header == NULL) {
        return NULL;
    }
    return grCustomMetaGetTableEntry(header, header->visuals_offset,
                                     header->visual_count,
                                     GR_CUSTOM_META_VISUAL_SIZE, index);
}

const GrCustomMetaVertex* grCustomMetaGetVertex(
    const GrCustomMetaHeader* header, u32 index)
{
    if (header == NULL) {
        return NULL;
    }
    return grCustomMetaGetTableEntry(header, header->vertices_offset,
                                     header->vertex_count,
                                     GR_CUSTOM_META_VERTEX_SIZE, index);
}

const GrCustomMetaLine* grCustomMetaGetLine(const GrCustomMetaHeader* header,
                                            u32 index)
{
    if (header == NULL) {
        return NULL;
    }
    return grCustomMetaGetTableEntry(header, header->lines_offset,
                                     header->line_count,
                                     GR_CUSTOM_META_LINE_SIZE, index);
}

const GrCustomMetaMotion* grCustomMetaGetMotion(
    const GrCustomMetaHeader* header, u32 index)
{
    if (header == NULL) {
        return NULL;
    }
    return grCustomMetaGetTableEntry(header, header->motions_offset,
                                     header->motion_count,
                                     GR_CUSTOM_META_MOTION_SIZE, index);
}

const GrCustomMetaMotionPoint* grCustomMetaGetMotionPoint(
    const GrCustomMetaHeader* header, u32 index)
{
    if (header == NULL) {
        return NULL;
    }
    return grCustomMetaGetTableEntry(header, header->motion_points_offset,
                                     header->motion_point_count,
                                     GR_CUSTOM_META_MOTION_POINT_SIZE, index);
}

const GrCustomMetaSpawn* grCustomMetaGetSpawn(const GrCustomMetaHeader* header,
                                              u32 index)
{
    if (header == NULL) {
        return NULL;
    }
    return grCustomMetaGetTableEntry(header, header->spawns_offset,
                                     header->spawn_count,
                                     GR_CUSTOM_META_SPAWN_SIZE, index);
}

const GrCustomMetaSpawn* grCustomMetaGetRespawn(
    const GrCustomMetaHeader* header, u32 index)
{
    if (header == NULL) {
        return NULL;
    }
    return grCustomMetaGetTableEntry(header, header->respawns_offset,
                                     header->respawn_count,
                                     GR_CUSTOM_META_SPAWN_SIZE, index);
}

static const GrCustomMetaStringRecord* grCustomMetaGetStringRecord(
    const GrCustomMetaHeader* header, u32 index)
{
    if (header == NULL) {
        return NULL;
    }
    return grCustomMetaGetTableEntry(header, header->strings_offset,
                                     header->string_count,
                                     GR_CUSTOM_META_STRING_RECORD_SIZE, index);
}

const char* grCustomMetaGetStringByOffset(const GrCustomMetaHeader* header,
                                          u32 offset)
{
    const u8* base;
    const char* text;
    u32 string_data_size;
    u32 i;

    if (header == NULL || header->string_data_offset > header->total_size) {
        return NULL;
    }
    string_data_size = header->total_size - header->string_data_offset;
    if (offset >= string_data_size) {
        return NULL;
    }

    base = (const u8*) header;
    text = (const char*) (base + header->string_data_offset + offset);
    for (i = offset; i < string_data_size; i++) {
        if (base[header->string_data_offset + i] == '\0') {
            return text;
        }
    }
    return NULL;
}

const char* grCustomMetaGetStringByIndex(const GrCustomMetaHeader* header,
                                         u32 index)
{
    const GrCustomMetaStringRecord* record;
    u32 string_data_size;

    record = grCustomMetaGetStringRecord(header, index);
    if (record == NULL || header == NULL ||
        header->string_data_offset > header->total_size)
    {
        return NULL;
    }

    string_data_size = header->total_size - header->string_data_offset;
    if (record->offset > string_data_size ||
        record->length >= string_data_size - record->offset)
    {
        return NULL;
    }
    if (((const u8*) header)[header->string_data_offset + record->offset +
                             record->length] != '\0')
    {
        return NULL;
    }
    return grCustomMetaGetStringByOffset(header, record->offset);
}


#include "grcustommetashape.inc"
#include "grcustommetasnap.inc"

#endif

#if defined(TARGET_PC)
#include "pc/stage_builder_bindings_grcustommeta.inc"
#endif

#if defined(TARGET_PC) && MELEE_STAGE_BUILDER_MOD
#include "grcustomeditmodel.h"
#include "grcustomeditformat.h"
#include "grcustomeditvaluehash.inc"
static u32 grCustomMetaHashSurface(u32 h, const GrCustomMetaSurfaceState* s)
{
    h = grCustomValueWord(h, s->material);
    h = grCustomValueWord(h, s->traction_code);
    h = grCustomValueWord(h, s->drop_through);
    h = grCustomValueWord(h, s->left_ledge);
    h = grCustomValueWord(h, s->right_ledge);
    return grCustomValueWord(h, s->techable);
}
u32 grCustomMetaStateHash(void)
{
    u32 h = 2166136261U, i;
    const CollVtx* vertices;
    const CollLine* lines;
    h = grCustomValueWord(h, grCustomMetaRuntimeStageActive);
    h = grCustomValueWord(h, grCustomMetaRuntimeStageIndex);
    if (!grCustomMetaRuntimeStageActive || !grCustomMetaCollisionStorageIsLive() ||
        grCustomMetaRuntimeCollisionInstalled != GR_CUSTOM_META_COLLISION_INSTALL_OK) return h;
    h = grCustomValueWord(h, grCustomMetaRuntimeMotionFrame);
    h = grCustomValueWord(h, grCustomMetaRuntimeBlastOverrideValid);
    if (grCustomMetaRuntimeBlastOverrideValid) {
        h = grCustomValueFloat(h, grCustomMetaRuntimeBlastOverride.left);
        h = grCustomValueFloat(h, grCustomMetaRuntimeBlastOverride.right);
        h = grCustomValueFloat(h, grCustomMetaRuntimeBlastOverride.top);
        h = grCustomValueFloat(h, grCustomMetaRuntimeBlastOverride.bottom);
    }
    h = grCustomValueWord(h, grCustomMetaRuntimeCollisionVertexCount);
    h = grCustomValueWord(h, grCustomMetaRuntimeCollisionLineCount);
    vertices = mpGetGroundCollVtx(); lines = mpGetGroundCollLine();
    if (!vertices || !lines) return grCustomValueWord(h, 0xFFFFFFFFU);
    for (i = 0; i < grCustomMetaRuntimeCollisionVertexCount; ++i) {
        h = grCustomValueFloat(h, GR_CUSTOM_COLL_BASE_X(vertices[i]));
        h = grCustomValueFloat(h, GR_CUSTOM_COLL_BASE_Y(vertices[i]));
        h = grCustomValueFloat(h, vertices[i].pos.x);
        h = grCustomValueFloat(h, vertices[i].pos.y);
        h = grCustomValueFloat(h, GR_CUSTOM_COLL_PREV_X(vertices[i]));
        h = grCustomValueFloat(h, GR_CUSTOM_COLL_PREV_Y(vertices[i]));
    }
    for (i = 0; i < grCustomMetaRuntimeCollisionLineCount; ++i) {
        const MapLine* l = &grCustomMetaRuntimeLines[i];
#define LW(field) h = grCustomValueWord(h, l->field)
        LW(v0_idx); LW(v1_idx); LW(prev_id0); LW(next_id0); LW(prev_id1); LW(next_id1); LW(hi_flags); LW(lo_flags);
#undef LW
        h = grCustomValueWord(h, lines[i].flags);
        h = grCustomValueWord(h, grCustomMetaRuntimeLinePackageIndex[i]);
        h = grCustomValueWord(h, grCustomMetaRuntimeLineComponentIndex[i]);
        h = grCustomValueWord(h, grCustomMetaRuntimeLineCloneSlot[i]);
        h = grCustomValueWord(h, grCustomMetaRuntimeLineLedgeEndpoints[i]);
    }
    for (i = 0; i < grCustomMetaRuntimeComponentCount; ++i) {
        const GrCustomMetaRuntimeComponent* c = &grCustomMetaRuntimeComponents[i];
        h = grCustomValueWord(h, c->registered); h = grCustomValueWord(h, c->hidden);
        h = grCustomValueWord(h, c->surface_overrides); h = grCustomValueWord(h, c->motion_override);
        h = grCustomValueWord(h, c->collision_kind_slot); h = grCustomValueWord(h, c->reset_motion_previous);
        h = grCustomMetaHashSurface(h, &c->base_surface);
        h = grCustomValueWord(h, grCustomMetaRuntimeComponentSurfaceValid[i]);
        if (grCustomMetaRuntimeComponentSurfaceValid[i])
            h = grCustomMetaHashSurface(h, &grCustomMetaRuntimeComponentSurface[i]);
        h = grCustomValue_GrCustomEditMotion(h, &c->motion);
        h = grCustomValueFloat(h, c->edit_x); h = grCustomValueFloat(h, c->edit_y);
        h = grCustomValueFloat(h, c->edit_rotation); h = grCustomValueFloat(h, c->edit_scale_x); h = grCustomValueFloat(h, c->edit_scale_y);
    }
    for (i = 0; i < grCustomMetaRuntimeCloneCapacity; ++i) {
        const GrCustomMetaRuntimeClone* c = &grCustomMetaRuntimeClones[i];
        h = grCustomValueWord(h, c->active); h = grCustomValueWord(h, c->hidden);
        h = grCustomValueWord(h, c->source_component_index); h = grCustomValueWord(h, c->surface_overrides);
        h = grCustomValueWord(h, c->motion_override); h = grCustomValueWord(h, c->collision_kind_slot);
        h = grCustomValueWord(h, c->reset_motion_previous);
        h = grCustomMetaHashSurface(h, &c->base_surface);
        h = grCustomValueWord(h, grCustomMetaRuntimeCloneSurfaceValid[i]);
        if (grCustomMetaRuntimeCloneSurfaceValid[i])
            h = grCustomMetaHashSurface(h, &grCustomMetaRuntimeCloneSurface[i]);
        h = grCustomValue_GrCustomEditMotion(h, &c->motion);
        h = grCustomValueFloat(h, c->edit_x); h = grCustomValueFloat(h, c->edit_y);
        h = grCustomValueFloat(h, c->edit_rotation); h = grCustomValueFloat(h, c->edit_scale_x); h = grCustomValueFloat(h, c->edit_scale_y);
    }
    return h;
}
#endif
