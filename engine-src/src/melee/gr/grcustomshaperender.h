#ifndef MELEE_GR_GRCUSTOMSHAPERENDER_H
#define MELEE_GR_GRCUSTOMSHAPERENDER_H

#include <Runtime/platform.h>
#include <dolphin/mtx.h>
#include <sysdolphin/baselib/forward.h>
#include <melee/gr/grcustomeditshape.h>

/* Private per-draw identity, retained by HSD's deferred transparent ZList.
 * HSD material flags occupy bits 0..14 and 26..30; bit 31 is grdisplay culling.
 */
#define GR_CUSTOM_SHAPE_RENDER_TOKEN_MASK 0x00FF0000U
#define GR_CUSTOM_SHAPE_RENDER_MAX_CONTEXTS 255
/* Funded by the editor save/transaction scratch union; verified by PPC layout checks. */
#define GR_CUSTOM_SHAPE_RENDER_CACHE_EXTRA_BYTES (192U * 1024U)

/* Immutable reviewed source footprint in normalized component coordinates.
 * Every complete source primitive must fit inside one closed region. Regions
 * conservatively include source-pose roundoff; they never follow target edits. */
#define GR_CUSTOM_SHAPE_RENDER_MAX_REGIONS 8
typedef struct GrCustomShapeRenderRegion {
    f32 left, bottom, right, top;
} GrCustomShapeRenderRegion;
typedef struct GrCustomShapeRenderArtworkBinding {
    const GrCustomEditShape* profile;
    const GrCustomShapeRenderRegion* regions;
    u16 region_count;
} GrCustomShapeRenderArtworkBinding;

/* Palette loader-owned immutable bytes. A nonzero generation identifies one
 * allocation lifetime; release/reload changes it, including address reuse.
 * The renderer certifies canonical membership and every borrowed source span
 * before using this contract. Native and mutable sources have no certificate. */
typedef struct GrCustomShapeRenderSourceArchive {
    const void* data;
    u32 bytes, generation;
    HSD_JObj* root;
} GrCustomShapeRenderSourceArchive;
bool grCustomMetaGetShapeSourceArchive(const GrCustomEditShape* shape_owner,
    GrCustomShapeRenderSourceArchive* out);

/* Update boundary after the old ZList/XFB submission, before any new draw.
 * Waits for the existing HSD draw-done fence before recycling generated lists. */
void grCustomShapeRenderBeginFrame(void);
/* Update/teardown only: fence and release packets before source objects die. */
void grCustomShapeRenderInvalidate(void);
/* Editor-only, one-frame request for the selected actual identity cage. Reissue
 * after BeginFrame; NULL/Invalidate/next BeginFrame clears it. Warming builds at
 * most one CPU mesh and submits no GX geometry; the stock draw remains active. */
void grCustomShapeRenderRequestWarm(const GrCustomEditShape* shape_owner);
/* Pure prepared identity preview: owner is the live original/clone wrapper,
 * never the preview shape address. The frame context copies the candidate.
 * This is best-effort preparation, not a synchronous no-latency guarantee. */
void grCustomShapeRenderRequestWarmPreview(HSD_JObj* owner);
void grCustomMetaClearShapeWarm(void);
bool grCustomMetaShapeWarmLive(HSD_JObj* owner);
bool grCustomMetaGetShapeWarmRenderBinding(HSD_JObj* root, HSD_JObj* owner,
    const GrCustomEditShape** shape, const GrCustomEditShape** profile,
    f32 bounds[4], Mtx world);
const GrCustomShapeRenderArtworkBinding* grCustomMetaGetShapeWarmArtworkMeshBinding(
    HSD_JObj* owner, HSD_PObj* pobj, const GrCustomEditShape* snapshot,
    const Mtx* poses, int matrix_count, const f32 bounds[4]);
bool grCustomMetaShapeWarmArtworkMeshSourceValid(HSD_JObj* owner, HSD_PObj* pobj);
extern u32 grCustomShapeRenderWarmBuilds;
extern u32 grCustomShapeRenderWarmHits;
extern u32 grCustomShapeRenderWarmFallbacks;
extern u32 grCustomShapeRenderWarmCalls;
extern u32 grCustomShapeRenderWarmTicks;
extern u32 grCustomShapeRenderWarmPeakTicks;
u32 grCustomShapeRenderTag(HSD_JObj* root, Mtx view, u32 rendermode);
/* Returns true only when this draw was consumed. Unbound draws pass through. */
bool grCustomShapeRenderDraw(HSD_PObj* pobj, Mtx view, Mtx position,
                             u32 rendermode);
/* Read-only format preflight, also useful before accepting an editable mesh. */
bool grCustomShapeRenderCanDraw(HSD_PObj* pobj);
/* Editing boundary: refuse an artwork fold before accepting collision/shape
 * changes. This updates bounded renderer/source-plan scratch, never source
 * meshes or retained geometry/GPU caches. */
bool grCustomShapeRenderProfileSafe(const GrCustomEditShape* shape,
                                    const GrCustomEditShape* profile);

bool grCustomShapeRenderArtworkBindingSafe(const GrCustomEditShape* shape,
    const GrCustomShapeRenderArtworkBinding* binding);

extern u32 grCustomShapeRenderArtworkDraws;
extern u32 grCustomShapeRenderArtworkFallbacks;
extern u32 grCustomShapeRenderFailures;
/* Authored zero-scale rigid branches with nonfinite inherited child matrices. */
extern u32 grCustomShapeRenderCollapsedSources;
extern u32 grCustomShapeRenderDraws;
extern u32 grCustomShapeRenderTriangles;
extern u32 grCustomShapeRenderCacheHits;
extern u32 grCustomShapeRenderCacheMisses;
extern u32 grCustomShapeRenderCacheBytes;
extern u32 grCustomShapeRenderCacheFallbacks;
extern u32 grCustomShapeRenderDecodedVertices;
extern u32 grCustomShapeRenderCellTests;
extern u32 grCustomShapeRenderPacketBytes;
extern u32 grCustomShapeRenderPacketHits;
extern u32 grCustomShapeRenderPacketBuilds;
extern u32 grCustomShapeRenderPacketVertices;
extern u32 grCustomShapeRenderPacketFallbacks;
extern u32 grCustomShapeRenderPacketPatchedVertices;
extern u32 grCustomShapeRenderAffinePacketVertices;
extern u32 grCustomShapeRenderAffineMatrixBuilds;
extern u32 grCustomShapeRenderAffinePositionMemoHits;
extern u32 grCustomShapeRenderAffineNormalMemoHits;
extern u32 grCustomShapeRenderProfileFallbacks;
extern u32 grCustomShapeRenderWarpedVertices;
extern u32 grCustomShapeRenderNormalMemoHits;
extern u32 grCustomShapeRenderNormalMemoMisses;
extern u32 grCustomShapeRenderNormalCellBuilds;
extern u32 grCustomShapeRenderNormalConditionBuilds;
extern u32 grCustomShapeRenderNormalViewBuilds;
extern u32 grCustomShapeRenderWarpPrepTicks;
extern u32 grCustomShapeRenderWarpPrepCalls;
extern u32 grCustomShapeRenderGridTriangles;
extern u32 grCustomShapeRenderGridPoints;
extern u32 grCustomShapeRenderGridRejectedCells;
extern u32 grCustomShapeRenderGridBuilds;
extern u32 grCustomShapeRenderGridResets;
extern u32 grCustomShapeRenderGridContextReuses;
extern u32 grCustomShapeRenderCountTicks;
extern u32 grCustomShapeRenderCountCalls;
extern u32 grCustomShapeRenderFillTicks;
extern u32 grCustomShapeRenderFillCalls;
/* Temporary count-pass capture is included in CacheBytes, never in GPU lists. */
extern u32 grCustomShapeRenderStageBytes;
extern u32 grCustomShapeRenderStageSuccesses;
extern u32 grCustomShapeRenderStageFallbacks;
extern u32 grCustomShapeRenderStageOverflows;
/* Cumulative OS ticks/calls; compare unsigned deltas across a bounded sample. */
extern u32 grCustomShapeRenderFenceTicks;
extern u32 grCustomShapeRenderFenceCalls;
extern u32 grCustomShapeRenderCellsTicks;
extern u32 grCustomShapeRenderCellsCalls;
extern u32 grCustomShapeRenderWarpTicks;
extern u32 grCustomShapeRenderWarpCalls;
extern u32 grCustomShapeRenderIndexedReplayTicks;
extern u32 grCustomShapeRenderIndexedReplayCalls;
extern u32 grCustomShapeRenderSourceTicks;
extern u32 grCustomShapeRenderSourceCalls;
extern u32 grCustomShapeRenderImmutableSourceHits;
extern u32 grCustomShapeRenderLookupTicks;
extern u32 grCustomShapeRenderLookupCalls;
extern u32 grCustomShapeRenderLookupCandidates;
extern u32 grCustomShapeRenderLookupHintHits;
extern u32 grCustomShapeRenderDrawTicks;
extern u32 grCustomShapeRenderDrawCalls;
extern u32 grCustomShapeRenderCellsHits;
extern u32 grCustomShapeRenderContextCellsHits;
extern u32 grCustomShapeRenderCellsRetargets;
extern u32 grCustomShapeRenderCellsColdBuilds;
extern u32 grCustomShapeRenderCellsColdProfileBuilds;
extern u32 grCustomShapeRenderOverlayPlanHits;
extern u32 grCustomShapeRenderOverlayPlanBuilds;
extern u32 grCustomShapeRenderOverlayCapHits;
extern u32 grCustomShapeRenderOverlayCapBuilds;
extern u32 grCustomShapeRenderSourceAffineHits;
extern u32 grCustomShapeRenderSourceAffineBuilds;


/* Implemented by meta: bounds are left,bottom,right,top in the unwarped
 * component frame, not necessarily in the render wrapper's local frame.
 * The returned matrix includes the current affine transform and route motion.
 */
bool grCustomMetaGetShapeRenderBinding(HSD_JObj* draw_root,
    const GrCustomEditShape** shape, f32 bounds[4], Mtx component_to_world);
/* Immutable source-space artwork chart, shared across every material of a
 * component. NULL means identity. Source triangles cover the unit rectangle;
 * target triangles may collapse. The pointer/content remain stable until the
 * next grCustomShapeRenderInvalidate, including deferred transparent draws. */
const GrCustomEditShape* grCustomMetaGetShapeArtworkProfile(HSD_JObj* draw_root);

/* Returns a reviewed family only after source identity, normalized pose and
 * snapshot target safety pass. shape_owner identifies clones independently;
 * draw_root may be the shared canonical source joint of an HSD instance.
 * NULL retains the component default. Descriptor and regions are immutable. */
const GrCustomShapeRenderArtworkBinding* grCustomMetaGetShapeArtworkMeshBinding(
    HSD_JObj* draw_root, HSD_PObj* pobj,
    const GrCustomEditShape* shape_owner,
    const GrCustomEditShape* shape_snapshot, const Mtx* poses,
    int matrix_count, const f32 bounds[4]);

/* Cold family path only: recheck mutable source bytes after a cache miss.
 * Warm cache reuse already compares exact descriptors, display and attributes. */
bool grCustomMetaShapeArtworkMeshSourceValid(
    const GrCustomEditShape* shape_owner, HSD_PObj* pobj);

#endif
