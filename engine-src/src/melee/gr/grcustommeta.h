#ifndef MELEE_GR_GRCUSTOMMETA_H
#define MELEE_GR_GRCUSTOMMETA_H

#include <melee/gr/grcustomplatform.h>

#include <Runtime/platform.h>
#if defined(__MWERKS__)
#include <melee/gr/grcustomeditmotion.h>
#include <melee/gr/grcustomeditshape.h>
#include <melee/gr/grcustomeditcollision.h>
#else
#include "grcustomeditmotion.h"
#include "grcustomeditshape.h"
#include "grcustomeditcollision.h"
#endif

#if MELEE_STAGE_BUILDER_MOD

#include <sysdolphin/baselib/forward.h>
#include <melee/mp/forward.h>

#define GR_CUSTOM_META_MAGIC 0x47524353U
#define GR_CUSTOM_META_VERSION 5
#define GR_CUSTOM_META_SHAPE_VERSION 6
#define GR_CUSTOM_META_COLLISION_KIND_VERSION 7
#define GR_CUSTOM_META_KIND_AUTO_SLOT 255U
#define GR_CUSTOM_META_BUNDLE_MAGIC 0x47524342U
#define GR_CUSTOM_META_BUNDLE_VERSION 1
#ifndef GR_CUSTOM_META_BUNDLE_BUFFER_SIZE
#define GR_CUSTOM_META_BUNDLE_BUFFER_SIZE 0x10000U
#endif
#define GR_CUSTOM_META_MAX_PACKAGE_VERTICES 2048
#define GR_CUSTOM_META_MAX_PACKAGE_LINES 1536
#define GR_CUSTOM_META_MAX_RUNTIME_VERTICES 4096
#define GR_CUSTOM_META_MAX_RUNTIME_LINES 3072
#define GR_CUSTOM_META_MAX_SHAPED_COMPONENTS 33
#define GR_CUSTOM_META_SHAPE_LINES 256
#define GR_CUSTOM_META_SHAPE_VERTICES (GR_CUSTOM_META_SHAPE_LINES * 2)
#define GR_CUSTOM_META_MAX_COLLISION_VERTICES \
    (GR_CUSTOM_META_MAX_RUNTIME_VERTICES + GR_CUSTOM_META_MAX_SHAPED_COMPONENTS * GR_CUSTOM_META_SHAPE_VERTICES)
#define GR_CUSTOM_META_MAX_COLLISION_LINES \
    (GR_CUSTOM_META_MAX_RUNTIME_LINES + GR_CUSTOM_META_MAX_SHAPED_COMPONENTS * GR_CUSTOM_META_SHAPE_LINES)
#define GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS 128
#define GR_CUSTOM_META_MAX_RUNTIME_CLONES 33
#define GR_CUSTOM_META_MAX_RUNTIME_MOTIONS 128
#define GR_CUSTOM_META_MAX_RUNTIME_JOINTS                                  \
    (GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS + GR_CUSTOM_META_MAX_RUNTIME_CLONES + 1)
#define GR_CUSTOM_META_NO_INDEX 0xFFFFU
#define GR_CUSTOM_META_WRAPPER_DIRECT_CHILD_FLAG 0x8000U
#define GR_CUSTOM_META_WRAPPER_CHILD_INDEX_MASK 0x7FFFU
#define GR_CUSTOM_META_COMPONENT_FLAG_VISUAL 0x0001U
#define GR_CUSTOM_META_COMPONENT_FLAG_COLLISION 0x0002U
#define GR_CUSTOM_META_COMPONENT_FLAG_NON_TECHABLE 0x0020U
#define GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WRAPPER 0x0040U
#define GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_PALETTE 0x0080U
#define GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_BASE 0x0100U
#define GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WALL 0x0200U
#define GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_HAZARD 0x0400U
#define GR_CUSTOM_META_MATERIAL_MAX 255U
#define GR_CUSTOM_META_TRACTION_CODE_MAX 12U
#define GR_CUSTOM_META_LEDGE_ENDPOINT_V0 0x01U
#define GR_CUSTOM_META_LEDGE_ENDPOINT_V1 0x02U
#define GR_CUSTOM_META_SURFACE_OVERRIDE_MATERIAL 0x01U
#define GR_CUSTOM_META_SURFACE_OVERRIDE_DROP_THROUGH 0x02U
#define GR_CUSTOM_META_SURFACE_OVERRIDE_LEFT_LEDGE 0x04U
#define GR_CUSTOM_META_SURFACE_OVERRIDE_RIGHT_LEDGE 0x08U
#define GR_CUSTOM_META_SURFACE_OVERRIDE_TECHABLE 0x10U
#define GR_CUSTOM_META_SURFACE_OVERRIDE_TRACTION 0x20U
#define GR_CUSTOM_META_SURFACE_OVERRIDE_ALL 0x3FU

typedef struct GrCustomMetaSurfaceState {
    u16 material;
    u16 traction_code;
    u8 drop_through;
    u8 left_ledge;
    u8 right_ledge;
    u8 techable;
} GrCustomMetaSurfaceState;

typedef struct GrCustomMetaBounds {
    f32 left;
    f32 right;
    f32 top;
    f32 bottom;
} GrCustomMetaBounds;

typedef struct GR_CUSTOM_DISC_STRUCT GrCustomMetaHeader {
    u32 magic;
    u16 version;
    u16 header_size;
    u32 total_size;
    u16 component_count;
    u16 visual_count;
    u16 vertex_count;
    u16 line_count;
    u16 motion_count;
    u16 motion_point_count;
    u16 spawn_count;
    u16 respawn_count;
    u16 string_count;
    u16 flags;
    u16 reserved0;
    u16 reserved1;
    u32 metadata_offset;
    u32 components_offset;
    u32 visuals_offset;
    u32 vertices_offset;
    u32 lines_offset;
    u32 motions_offset;
    u32 motion_points_offset;
    u32 spawns_offset;
    u32 respawns_offset;
    u32 strings_offset;
    u32 string_data_offset;
    u32 reserved_offset;
} GrCustomMetaHeader;

typedef struct GR_CUSTOM_DISC_STRUCT GrCustomMetaMetadata {
    u32 stage_id_string;
    u32 stage_name_string;
    u32 base_template_string;
    u32 flags;
    f32 camera_left;
    f32 camera_right;
    f32 camera_top;
    f32 camera_bottom;
    f32 blast_left;
    f32 blast_right;
    f32 blast_top;
    f32 blast_bottom;
    u32 stage_id_hash;
} GrCustomMetaMetadata;

typedef struct GR_CUSTOM_DISC_STRUCT GrCustomMetaComponent {
    u32 id_hash;
    u32 id_string;
    u32 name_string;
    u16 kind;
    u16 flags;
    u16 visual_binding_index;
    u16 collision_start;
    u16 collision_count;
    u16 motion_index;
    f32 x;
    f32 y;
    f32 rotation;
    u32 source_string;
    u16 material;
    u16 traction_code;
    u32 prototype_hash;
    u32 prototype_string;
    f32 scale_x;
    f32 scale_y;
    u16 wrapper_map_id;
    u16 wrapper_child_index;
} GrCustomMetaComponent;

typedef struct GR_CUSTOM_DISC_STRUCT GrCustomMetaVisual {
    u16 component_index;
    u16 kind;
    u32 asset_string;
    u32 role_string;
    f32 width;
    f32 height;
    f32 depth;
    u32 color_rgba;
    u16 flags;
    u16 reserved;
} GrCustomMetaVisual;

typedef struct GR_CUSTOM_DISC_STRUCT GrCustomMetaVertex {
    f32 x;
    f32 y;
} GrCustomMetaVertex;

typedef struct GR_CUSTOM_DISC_STRUCT GrCustomMetaLine {
    u16 v0;
    u16 v1;
    u16 hi_flags;
    u16 lo_flags;
    s16 prev0;
    s16 next0;
    u16 component_index;
    u16 reserved;
} GrCustomMetaLine;

/* Immutable package provenance in the same normalized source cage as shape
 * controls. Runtime-generated split vertices/lines are never editor IDs. */
typedef struct GrCustomMetaSourceLine {
    u16 line_id, v0, v1;
    f32 x0, y0, x1, y1;
    u8 kind;
} GrCustomMetaSourceLine;

/* Current visible straight collision run in package coordinates. Original and
 * clone owners remain distinct; collinear fragments of one source edge merge. */
typedef struct GrCustomMetaRuntimeSurface {
    f32 x0, y0, x1, y1;
    u16 component, clone, source_line;
    u8 source_kind; /* Immutable package kind, GRCECK_*, before overrides. */
} GrCustomMetaRuntimeSurface;

/* Start cursor at zero. No allocation; restart after geometry changes. */
bool grCustomMetaNextRuntimeSurface(u16* cursor, GrCustomMetaRuntimeSurface* out);

typedef struct GR_CUSTOM_DISC_STRUCT GrCustomMetaMotion {
    u16 component_index;
    u16 type;
    u16 period;
    u16 phase;
    f32 start_x;
    f32 start_y;
    f32 end_x;
    f32 end_y;
    u16 point_start;
    u16 point_count;
    u32 reserved;
} GrCustomMetaMotion;

typedef struct GR_CUSTOM_DISC_STRUCT GrCustomMetaMotionPoint {
    f32 x;
    f32 y;
} GrCustomMetaMotionPoint;

typedef struct GR_CUSTOM_DISC_STRUCT GrCustomMetaSpawn {
    f32 x;
    f32 y;
} GrCustomMetaSpawn;

typedef struct GR_CUSTOM_DISC_STRUCT GrCustomMetaStringRecord {
    u32 offset;
    u32 length;
} GrCustomMetaStringRecord;

typedef struct GrCustomMetaPackageRecord {
    const char* stage_id;
    const char* stage_name;
    const u8* data;
    u32 size;
    const char* sha1;
} GrCustomMetaPackageRecord;

typedef struct GR_CUSTOM_DISC_STRUCT GrCustomMetaBundleHeader {
    u32 magic;
    u16 version;
    u16 header_size;
    u32 total_size;
    u16 stage_count;
    u16 string_count;
    u16 flags;
    u16 reserved;
    u32 records_offset;
    u32 strings_offset;
    u32 string_data_offset;
    u32 packages_offset;
} GrCustomMetaBundleHeader;

typedef struct GR_CUSTOM_DISC_STRUCT GrCustomMetaBundleStage {
    u32 stage_id_string;
    u32 stage_name_string;
    u32 base_template_string;
    u32 source_string;
    u32 package_offset;
    u32 package_size;
    u8 package_sha1[20];
    u16 slot_index;
    u16 flags;
} GrCustomMetaBundleStage;

#if defined(TARGET_PC)
u32 grCustomMetaStateHash(void);
#endif

extern u8 grCustomMetaBundleBuffer[];
extern u32 grCustomMetaBundleSize;
extern u16 grCustomMetaSelectedBundleStageIndex;
extern u8 grCustomMetaBundleReady;
extern u8 grCustomMetaRuntimeStageActive;
extern u16 grCustomMetaRuntimeStageIndex;
extern u16 grCustomMetaRuntimeComponentCount;
extern u16 grCustomMetaRuntimeVisualCount;
extern u16 grCustomMetaRuntimeLineCount;
extern u16 grCustomMetaRuntimeMotionCount;
extern u16 grCustomMetaRuntimeSpawnCount;
extern u16 grCustomMetaRuntimeRespawnCount;
extern u8 grCustomMetaRuntimeCollisionInstalled;
extern u32 grCustomMetaRuntimePaletteLoadCount;
extern u32 grCustomMetaRuntimePaletteLoadFailureCount;
extern u32 grCustomMetaRuntimePaletteResidentBytes;
extern u32 grCustomMetaRuntimePalettePeakResidentBytes;
extern u32 grCustomMetaRuntimePaletteLastPrototypeHash;
extern u16 grCustomMetaRuntimeCollisionVertexCount;
extern u16 grCustomMetaRuntimeCollisionLineCount;
extern u16 grCustomMetaRuntimeCollisionJointCount;
extern u16 grCustomMetaRuntimeMotionFrame;
extern u16 grCustomMetaRuntimeMotionAppliedCount;
extern u8 grCustomMetaRuntimeVisualMotionValid
    [GR_CUSTOM_META_MAX_RUNTIME_MOTIONS];
extern HSD_JObj* grCustomMetaRuntimeVisualMotionJObj
    [GR_CUSTOM_META_MAX_RUNTIME_MOTIONS];
extern u16 grCustomMetaRuntimeVisualMotionFrame
    [GR_CUSTOM_META_MAX_RUNTIME_MOTIONS];
extern f32 grCustomMetaRuntimeVisualMotionX
    [GR_CUSTOM_META_MAX_RUNTIME_MOTIONS];
extern f32 grCustomMetaRuntimeVisualMotionY
    [GR_CUSTOM_META_MAX_RUNTIME_MOTIONS];
extern u16 grCustomMetaRuntimeEditableCount;
extern u16 grCustomMetaRuntimeRegisteredWrapperCount;
extern u16 grCustomMetaRuntimeCloneCapacity;
extern u16 grCustomMetaRuntimeActiveCloneCount;
extern u8 grCustomMetaRuntimeLastClearReason;
/* Stage-lifetime buffers: NULL outside installed/preparing stage collision.
 * Telemetry must dereference these pointer symbols before indexing. */
extern u16* grCustomMetaRuntimeLinePackageIndex;
extern u16* grCustomMetaRuntimeLineComponentIndex;
extern u16* grCustomMetaRuntimeLineCloneSlot;
extern u16* grCustomMetaRuntimeLineJointIndex;
extern GrCustomMetaSurfaceState* grCustomMetaRuntimeComponentSurface;
extern u8* grCustomMetaRuntimeComponentSurfaceValid;
extern GrCustomMetaSurfaceState* grCustomMetaRuntimeCloneSurface;
extern u8* grCustomMetaRuntimeCloneSurfaceValid;
extern u8* grCustomMetaRuntimeLineLedgeEndpoints;

#define GR_CUSTOM_META_COLLISION_FAIL_ALLOCATION 12U

enum GrCustomMetaRuntimeClearReason {
    GR_CUSTOM_META_CLEAR_NONE = 0,
    GR_CUSTOM_META_CLEAR_BUNDLE_BUFFER = 1,
    GR_CUSTOM_META_CLEAR_BUNDLE_ADOPTED = 2,
    GR_CUSTOM_META_CLEAR_STAGE_SELECTION = 3,
    GR_CUSTOM_META_CLEAR_NO_ACTIVE_PACKAGE = 4,
    GR_CUSTOM_META_CLEAR_INVALID_METADATA = 5,
    GR_CUSTOM_META_CLEAR_RESULTS_SCENE = 6,
    GR_CUSTOM_META_CLEAR_MATCH_LEAVE = 7,
};

bool grCustomMetaReadHeader(const u8* data, u32 size,
                            const GrCustomMetaHeader** out_header);
bool grCustomMetaReadPackageRecord(const GrCustomMetaPackageRecord* record,
                                   const GrCustomMetaHeader** out_header);
bool grCustomMetaValidateHeader(const GrCustomMetaHeader* header, u32 size);
bool grCustomMetaValidateBindings(const GrCustomMetaHeader* header);
u32 grCustomMetaTableEnd(u32 offset, u32 count, u32 stride);
const GrCustomMetaMetadata* grCustomMetaGetMetadata(
    const GrCustomMetaHeader* header);
const GrCustomMetaComponent* grCustomMetaGetComponent(
    const GrCustomMetaHeader* header, u32 index);
const GrCustomMetaVisual* grCustomMetaGetVisual(
    const GrCustomMetaHeader* header, u32 index);
const GrCustomMetaVertex* grCustomMetaGetVertex(
    const GrCustomMetaHeader* header, u32 index);
const GrCustomMetaLine* grCustomMetaGetLine(
    const GrCustomMetaHeader* header, u32 index);
const GrCustomMetaMotion* grCustomMetaGetMotion(
    const GrCustomMetaHeader* header, u32 index);
const GrCustomMetaMotionPoint* grCustomMetaGetMotionPoint(
    const GrCustomMetaHeader* header, u32 index);
const GrCustomMetaSpawn* grCustomMetaGetSpawn(
    const GrCustomMetaHeader* header, u32 index);
const GrCustomMetaSpawn* grCustomMetaGetRespawn(
    const GrCustomMetaHeader* header, u32 index);
const char* grCustomMetaGetStringByOffset(const GrCustomMetaHeader* header,
                                          u32 offset);
const char* grCustomMetaGetStringByIndex(const GrCustomMetaHeader* header,
                                         u32 index);
bool grCustomMetaReadBundleHeader(const u8* data, u32 size,
                                  const GrCustomMetaBundleHeader** out_header);
bool grCustomMetaValidateBundleHeader(
    const GrCustomMetaBundleHeader* header, u32 size);
const GrCustomMetaBundleStage* grCustomMetaGetBundleStage(
    const GrCustomMetaBundleHeader* header, u32 index);
const GrCustomMetaHeader* grCustomMetaGetBundlePackageHeader(
    const GrCustomMetaBundleHeader* header, u32 index);
const char* grCustomMetaGetBundleStringByOffset(
    const GrCustomMetaBundleHeader* header, u32 offset);
const char* grCustomMetaGetBundleStringByIndex(
    const GrCustomMetaBundleHeader* header, u32 index);
bool grCustomMetaAdoptEmbeddedBundle(void);
void grCustomMetaClearBundleBuffer(void);
bool grCustomMetaUseBundleBuffer(u32 size, u16 stage_index);
bool grCustomMetaSelectBundleStage(u16 stage_index);
/* Multiple card-backed stages may share one immutable package and its DAT. */
bool grCustomMetaSelectStageIdentity(u16 stage_index, u32 logical_stage_id);
u32 grCustomMetaSelectedStageIdentity(void);
const GrCustomMetaBundleHeader* grCustomMetaGetActiveBundle(void);
const GrCustomMetaBundleStage* grCustomMetaGetActiveBundleStage(void);
const GrCustomMetaHeader* grCustomMetaGetActiveStagePackage(void);
void grCustomMetaClearRuntimeState(u8 reason);
bool grCustomMetaBeginActiveStageRuntime(void);
bool grCustomMetaLineIsTechable(s32 line_id);
bool grCustomMetaLineGetTraction(s32 line_id, f32* out);
bool grCustomMetaLineHasLedge(s32 line_id, bool v0_endpoint);
u32 grCustomMetaResolveDynamicLineKind(s32 line_id, u32 inferred_kind);
MapCollData* grCustomMetaBuildActiveStageCollision(void);
MapCollData* grCustomMetaPrepareActiveStageCollision(void);
bool grCustomMetaRuntimeOwnsMotionCollision(void);
bool grCustomMetaBindRuntimeVisualMotion(u32 motion_index, HSD_JObj* jobj);
bool grCustomMetaRegisterVisualWrappers(void);
/* Palette visual trees are shared by live instances and released when idle. */
bool grCustomMetaEnsureComponentVisual(const GrCustomMetaComponent* component);
void grCustomMetaReleaseUnusedComponentVisuals(void);
bool grCustomMetaSetComponentTransform(u16 component_index, f32 x, f32 y,
                                       f32 rotation, f32 scale_x, f32 scale_y);
/* Draft wrapper only: immutable source baseline, no collision/clone allocation. */
bool grCustomMetaSetPreviewTransform(u16 component_index, HSD_JObj* preview,
                                    f32 x, f32 y, f32 rotation,
                                    f32 scale_x, f32 scale_y);
bool grCustomMetaSetComponentHidden(u16 component_index, bool hidden);
/* Routes are relative to the immutable authored component origin. Scaling and
 * rotation affect geometry only; edit_x/edit_y translate the entire route. */
bool grCustomMetaGetDefaultComponentMotion(u16 index, GrCustomEditMotion* out);
bool grCustomMetaSetComponentMotion(u16 index, const GrCustomEditMotion* motion);
/* Atomically validate/apply one final affine + route + cage. NULL motion keeps
 * the current route; NULL/empty shape clears the cage. No intermediate cage
 * is evaluated by collision dynamics. */
bool grCustomMetaSetComponentGeometryState(u16 index, f32 x, f32 y,
    f32 rotation, f32 scale_x, f32 scale_y, const GrCustomEditMotion* motion,
    const GrCustomEditShape* shape);
bool grCustomMetaSetCloneGeometryState(u16 slot, f32 x, f32 y,
    f32 rotation, f32 scale_x, f32 scale_y, const GrCustomEditMotion* motion,
    const GrCustomEditShape* shape);
/* NULL kinds retains the instance's overrides; an empty set restores Auto.
 * Geometry and kinds are validated together before either is published. */
bool grCustomMetaSetComponentGeometryStateWithKinds(u16 index, f32 x, f32 y,
    f32 rotation, f32 scale_x, f32 scale_y, const GrCustomEditMotion* motion,
    const GrCustomEditShape* shape, const GrCustomEditCollisionKinds* kinds);
bool grCustomMetaSetCloneGeometryStateWithKinds(u16 slot, f32 x, f32 y,
    f32 rotation, f32 scale_x, f32 scale_y, const GrCustomEditMotion* motion,
    const GrCustomEditShape* shape, const GrCustomEditCollisionKinds* kinds);
bool grCustomMetaGetPackageComponentSourceLine(const GrCustomMetaHeader* package,
    u16 component, u16 line_id, GrCustomMetaSourceLine* out);
bool grCustomMetaNextPackageComponentSourceLine(const GrCustomMetaHeader* package,
    u16 component, u16* cursor, GrCustomMetaSourceLine* out);
bool grCustomMetaGetCollisionKinds(u16 component, u16 clone,
    GrCustomEditCollisionKinds* out);
bool grCustomMetaGetPackageComponentCollisionKinds(const GrCustomMetaHeader* package,
    u16 component, GrCustomEditCollisionKinds* out);
bool grCustomMetaGetDefaultComponentCollisionKinds(u16 component,
    GrCustomEditCollisionKinds* out);
/* GRCECK_AUTO denotes mixed fragments or an unavailable live edge. */
u8 grCustomMetaGetEffectiveLineKind(u16 component, u16 clone, u16 line_id);
bool grCustomMetaSetCloneMotion(u16 slot, const GrCustomEditMotion* motion);
bool grCustomMetaGetComponentSurface(
    u16 component_index, GrCustomMetaSurfaceState* out_surface);
bool grCustomMetaGetComponentDefaultSurface(
    u16 component_index, GrCustomMetaSurfaceState* out_surface);
bool grCustomMetaSetComponentSurface(
    u16 component_index, const GrCustomMetaSurfaceState* surface);
/* Unset properties inherit the package's individual collision-line values. */
bool grCustomMetaSetComponentSurfaceOverrides(
    u16 component_index, const GrCustomMetaSurfaceState* surface, u16 overrides);
bool grCustomMetaAcquireCloneSlot(u16 component_index, HSD_JObj* wrapper,
                                  u16* out_slot);
u16 grCustomMetaGetCloneCapacityForComponent(u16 component_index);
bool grCustomMetaSetCloneTransform(u16 slot, f32 x, f32 y, f32 rotation,
                                   f32 scale_x, f32 scale_y);
bool grCustomMetaSetCloneHidden(u16 slot, bool hidden);
bool grCustomMetaGetCloneSurface(
    u16 slot, GrCustomMetaSurfaceState* out_surface);
bool grCustomMetaSetCloneSurface(
    u16 slot, const GrCustomMetaSurfaceState* surface);
bool grCustomMetaSetCloneSurfaceOverrides(
    u16 slot, const GrCustomMetaSurfaceState* surface, u16 overrides);
bool grCustomMetaReleaseCloneSlot(u16 slot);
/* Empty shapes clear a warp; default lookup succeeds with an empty result
 * for a valid component with no authored shape. */
/* Read-only package helpers: safe for SSS previews without adopting runtime. */
bool grCustomMetaGetPackageComponentShape(const GrCustomMetaHeader* package,
    u16 component_index, GrCustomEditShape* out);
bool grCustomMetaGetPackageComponentLocalBounds(const GrCustomMetaHeader* package,
    u16 component_index, GrCustomMetaBounds* out_bounds);
bool grCustomMetaGetDefaultComponentShape(u16 component_index, GrCustomEditShape* out);
bool grCustomMetaGetComponentShape(u16 component_index, GrCustomEditShape* out);
bool grCustomMetaGetCloneShape(u16 slot, GrCustomEditShape* out);
bool grCustomMetaSetComponentShape(u16 component_index, const GrCustomEditShape* shape);
bool grCustomMetaSetCloneShape(u16 slot, const GrCustomEditShape* shape);
/* Current shaped collision occupies one validated live range [start,end).
 * False leaves outputs unchanged; original/reset geometry needs a full scan. */
bool grCustomMetaGetShapeCollisionRange(u16 component, u16 clone,
    u16* start, u16* end);
/* Optional preparation for one selected live outline owner. NULL uses its
 * published identity shape; prepared is a pure identity future-rest snapshot,
 * never a saved edit. Invalid owners/candidates clear the current request. */
void grCustomMetaRequestShapeWarm(u16 component, u16 clone,
    const GrCustomEditShape* prepared);
bool grCustomMetaGetShapeRenderBinding(HSD_JObj* root,
    const GrCustomEditShape** shape, f32 bounds[4], f32 component_to_world[3][4]);

bool grCustomMetaGetRuntimeComponentBounds(
    u16 component_index, u16 clone_slot, GrCustomMetaBounds* out_bounds);
/* Effective collision, full motion routes and spawn clearance in world space.
 * Decorative visuals and blast-zone extents do not participate. Read-only. */
bool grCustomMetaGetGameplayCameraBounds(GrCustomMetaBounds* out_bounds);
/* Local bounds precede authored/current position, rotation and signed scale. */
bool grCustomMetaGetComponentLocalBounds(
    u16 component_index, GrCustomMetaBounds* out_bounds);
/* World coordinates, independent of camera offsets; setter is atomic. */
bool grCustomMetaGetBlastBounds(GrCustomMetaBounds* out_bounds);
bool grCustomMetaSetBlastBounds(const GrCustomMetaBounds* bounds);
bool grCustomMetaApplyBlastBounds(void);
bool grCustomMetaResetBlastBounds(void);
/* Package/local stage coordinates (before Ground stage scale),
 * initial=false / respawn=true, player0..3.
 * Effective points include edits; defaults always come from the package.
 * Set/reset update the landmarks consumed by normal fighter spawning. */
u16 grCustomMetaGetSpawnPointCount(bool respawn);
bool grCustomMetaGetDefaultSpawnPoint(bool respawn, u16 index,
                                       GrCustomMetaSpawn* out_point);
bool grCustomMetaGetSpawnPoint(bool respawn, u16 index,
                                GrCustomMetaSpawn* out_point);
bool grCustomMetaSetSpawnPoint(bool respawn, u16 index, f32 x, f32 y);
bool grCustomMetaResetSpawnPoints(void);
/* Stage teardown/selection only: invalidate overrides without touching JObjs. */
void grCustomMetaClearSpawnPointOverrides(void);
bool grCustomMetaIsCloneVisualInstance(HSD_JObj* jobj);
void grCustomMetaUpdateActiveStageMotion(void);
/* Portable actors use the ordinary fighter wind and stage-damage paths. */
bool grCustomMetaGetActorWind(f32 x, f32 y, f32* wind_x, f32* wind_y);
struct HSD_GObj;
bool grCustomMetaGetActorHit(u16 fighter_slot, f32 x, f32 y,
    struct HSD_GObj** ground, void** hit);
extern u16 grCustomMetaRuntimeActorCount;
extern u16 grCustomMetaRuntimeWhispyCount;
extern u16 grCustomMetaRuntimeTornadoCount;
extern f32 grCustomMetaRuntimeWhispyWind;
extern u32 grCustomMetaRuntimeTornadoWindContacts;
extern u32 grCustomMetaRuntimeTornadoHits;
#endif

#endif
