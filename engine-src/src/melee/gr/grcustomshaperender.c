#include "grcustomshaperender.h"
#include "grcustomplatform.h"

#include <math.h>
#include <string.h>
#include <dolphin/gx.h>
#include <dolphin/os.h>
#include <dolphin/os/OSAlloc.h>
#include <dolphin/os/OSCache.h>
#include <melee/lb/lbdvd.h>
#include <sysdolphin/baselib/aobj.h>
#include <sysdolphin/baselib/cobj.h>
#include <sysdolphin/baselib/displayfunc.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/initialize.h>
#include <sysdolphin/baselib/list.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/mtx.h>
#include <sysdolphin/baselib/pobj.h>
#include <sysdolphin/baselib/state.h>
#include <sysdolphin/baselib/tobj.h>
#include <sysdolphin/baselib/video.h>

/* The original DObj has already installed its material when this renderer is
 * entered. Only geometry/matrix state is replaced. Generated display lists
 * retain their storage through the existing HSD XFB draw-done fence. No source
 * JObj/PObj, animation, display list or texture is modified.
 */
typedef struct ShapeContext {
    GrCustomEditShape shape;
    const GrCustomEditShape* shape_owner;
    GrCustomShapeRenderSourceArchive source_archive;
    bool warm_only;
    HSD_JObj* warm_preview_owner;
    u32 warm_preview_revision;
    const GrCustomEditShape* profile;
    const GrCustomShapeRenderArtworkBinding* artwork;
    f32 bounds[4];
    Mtx to_view;
    Mtx from_view;
    Mtx view;
    Mtx world;
    Mtx from_world;
} ShapeContext;

typedef struct ShapeVertex {
    f32 p[3];
    f32 normal[9];
    f32 color[2][4];
    f32 uv[8][2];
    u8 tex_matrix[8];
} ShapeVertex;

/* Each domain is convex: a source triangle, one boundary strip, or a corner.
 * Plane convention: a*x+b*y+c >= 0. Clipping occurs BEFORE the cell affine.
 */
typedef struct ShapeCell {
    f32 affine[6];
    f32 plane[3][3];
    u16 profile_cell;
    u8 planes;
    u8 source_cell;
} ShapeCell;

typedef struct ShapeFormat {
    HSD_VtxDescList* attributes[27];
    u8 normal_count;
    u8 color_mask;
    u8 uv_mask;
    u8 tex_matrix_mask;
    u8 reflected_matrix_mask;
    u8 affine_packet;
    u16 stride;
} ShapeFormat;

#define SHAPE_BASE_CELLS (GRCES_MAX_TRIANGLES + GRCES_MAX_POINTS + 4)
#define SHAPE_MAX_CELLS 384
/* A triangle clipped by six planes has at most nine vertices. */
#define SHAPE_MAX_CLIPPED 10

static ShapeContext contexts[GR_CUSTOM_SHAPE_RENDER_MAX_CONTEXTS];
static u16 context_count;
/* Tag-owned snapshots stay immutable until BeginFrame. A successful cell
 * preparation can serve their later materials until another caller replaces
 * the shared cells. Mutable effective-artwork scratch is never certified. */
static const ShapeContext* cells_context;
static const GrCustomEditShape* shape_warm_owner;
static HSD_JObj* shape_warm_preview_owner;
static u32 shape_warm_preview_revision;
static bool shape_warm_started;
u32 grCustomShapeRenderWarmBuilds;
u32 grCustomShapeRenderWarmHits;
u32 grCustomShapeRenderWarmFallbacks;
u32 grCustomShapeRenderWarmCalls;
u32 grCustomShapeRenderWarmTicks;
u32 grCustomShapeRenderWarmPeakTicks;
/* Synchronous draw scratch; never mutate a deferred transparent snapshot. */
static ShapeContext artwork_context;
static bool artwork_coverage_check;
/* Draw calls are synchronous; scratch is never retained by GX or the ZList. */
static ShapeCell cells[SHAPE_MAX_CELLS];
/* Cell construction and topology encoding never run simultaneously. Reuse
 * their scratch rather than taking another allocation from the stage heap. */
#define SHAPE_TOPOLOGY_BLOCK_VERTICES 1008U
#define SHAPE_TOPOLOGY_UNIQUE_LIMIT 252U
#define SHAPE_TOPOLOGY_HASH_SIZE 512U
#define SHAPE_TOPOLOGY_SCRATCH_BYTES \
    (SHAPE_BASE_CELLS * sizeof(ShapeCell) - SHAPE_TOPOLOGY_BLOCK_VERTICES - \
     SHAPE_TOPOLOGY_HASH_SIZE * sizeof(u16))
static union {
    ShapeCell source[SHAPE_BASE_CELLS];
    struct {
        u8 records[SHAPE_TOPOLOGY_SCRATCH_BYTES];
        u8 indices[SHAPE_TOPOLOGY_BLOCK_VERTICES];
        u16 hash[SHAPE_TOPOLOGY_HASH_SIZE];
    } topology;
} shape_scratch;
#define source_cells shape_scratch.source
static ShapeCell profile_cells[SHAPE_BASE_CELLS];
/* Default and mesh-family charts repeatedly use the same old/current cage.
 * Cache only its exact source-cell affines; planes and target safety still
 * follow the existing construction path. Two owned snapshots use 11.7 KiB
 * static storage, with no stage/GX heap allocation. */
typedef struct ShapeSourceAffines {
    GrCustomEditShape shape;
    f32 affine[SHAPE_BASE_CELLS][6];
    int count;
} ShapeSourceAffines;
static ShapeSourceAffines source_affines[2];
static unsigned int source_affines_recent;

static GrCustomEditShape cells_shape;
static const GrCustomEditShape* cells_profile;
static const GrCustomShapeRenderArtworkBinding* cells_artwork;
static const GrCustomEditShape* prepared_profile;
static int profile_cell_count;
static int cells_count;
static bool cells_using_profile;
/* Immutable source overlays are shared across target edits and material/profile
 * switches. Keep ordered ownership pairs, not another bank of target cells.
 * Four bounded plans use 6.5 KiB of static storage and no stage/GX heap bytes. */
#define SHAPE_OVERLAY_PLANS 4
typedef char ShapeOverlayCellIndexFits[SHAPE_BASE_CELLS <= 256 ? 1 : -1];
typedef struct ShapeOverlayPair {
    u8 source, profile;
} ShapeOverlayPair;
typedef struct ShapeOverlayPlan {
    const GrCustomEditShape* profile;
    const GrCustomShapeRenderArtworkBinding* artwork;
    f32 source[GRCES_MAX_POINTS][2];
    GrCustomEditShapeTriangle triangles[GRCES_MAX_TRIANGLES];
    ShapeOverlayPair pairs[SHAPE_MAX_CELLS];
    u16 point_count, triangle_count, count;
    u8 recent, capped;
} ShapeOverlayPlan;
static ShapeOverlayPlan overlay_plans[SHAPE_OVERLAY_PLANS];
/* Binary-exact sixteenth-unit bins cover normalized source artwork. A
 * mask is used only if one closed bin contains the entire triangle bounds;
 * every excluded cell then has one plane rejecting all original vertices. */
#define SHAPE_GRID_SIDE 16U
#define SHAPE_GRID_STEP 0.0625F
#define SHAPE_GRID_WORDS ((SHAPE_MAX_CELLS + 31U) / 32U)
#define SHAPE_GRID_BINS ((SHAPE_GRID_SIDE * SHAPE_GRID_SIDE * 4U - 1U) / 3U)
static u32 shape_cell_grid[SHAPE_GRID_BINS][SHAPE_GRID_WORDS];
static bool shape_cell_grid_valid;
/* A material can switch artwork profiles without querying the grid. Preserve
 * the single populated grid until a query proves its owned source key changed. */
static bool shape_cell_grid_owned;
static GrCustomEditShape shape_grid_shape;
static const GrCustomEditShape* shape_grid_profile;
static const GrCustomShapeRenderArtworkBinding* shape_grid_artwork;
static int shape_grid_count;
static bool shape_grid_using_profile;
static u8 shape_cell_grid_bins[SHAPE_GRID_BINS];
typedef struct ShapeTriangleBounds {
    f32 min_x, max_x, min_y, max_y;
    bool finite;
} ShapeTriangleBounds;

static const u32* shape_grid_candidates(const ShapeTriangleBounds* bounds,
                                         int count);
static bool shape_topology_equal(const GrCustomEditShape* a,
                                const GrCustomEditShape* b);
static bool shape_bytes_equal(const void* left, const void* right, u32 bytes);
static u32 shape_packet_word(const u8* source);
/* Retarget scratch is shared by consecutive meshes of the same component.
 * Exact cage pairs preserve source-cell ordering and never depend on view. */
static GrCustomEditShape retarget_previous, retarget_current;
static const GrCustomEditShape* retarget_profile;
static const GrCustomShapeRenderArtworkBinding* retarget_artwork;
static f32 retarget_old_affines[SHAPE_MAX_CELLS][6];
static u8 retarget_changed[SHAPE_MAX_CELLS];
static bool retarget_valid;
typedef struct ShapeWarp {
    f32 position[6], normal[4];
} ShapeWarp;
static ShapeWarp retarget_warp[SHAPE_MAX_CELLS];
/* Ready bits: 1 = physical normal, 2 = condition bounds, 4 = singular inverse.
 * All are reset with the existing exact coefficient/bounds warp epoch. */
static u8 retarget_normal_ready[SHAPE_MAX_CELLS];
static f32 retarget_normal_bounds[SHAPE_MAX_CELLS][2];
static Mtx shape_normal_view_key, shape_normal_view_matrix;
static f32 shape_normal_view_condition;
static bool shape_normal_view_valid, shape_normal_view_result;
static f32 retarget_bounds[4];
static bool retarget_warp_valid;
#define SHAPE_NORMAL_MEMO_SIZE 128U
typedef struct ShapeNormalMemo {
    u32 input[3];
    f32 output[3];
    u16 cell, epoch;
} ShapeNormalMemo;
static ShapeNormalMemo shape_normal_memo[SHAPE_NORMAL_MEMO_SIZE];
static u16 shape_normal_epoch;
/* Borrow no queued GPU storage: exact packed matrices are copied into each
 * packet's own fenced palette. A warp rebuild clears readiness directly, so
 * even normal-epoch wrap cannot make another source/profile/target look equal. */
#define SHAPE_AFFINE_MEMO_SIZE 128U
static u32 shape_affine_memo_position[SHAPE_AFFINE_MEMO_SIZE][12];
static u32 shape_affine_memo_normal[SHAPE_AFFINE_MEMO_SIZE][9];
static u16 shape_affine_memo_cell[SHAPE_AFFINE_MEMO_SIZE];
static u8 shape_affine_memo_ready[SHAPE_AFFINE_MEMO_SIZE];
static Mtx shape_affine_memo_view;
static bool shape_affine_memo_valid;
static ShapeVertex clip_a[SHAPE_MAX_CLIPPED];
static ShapeVertex clip_b[SHAPE_MAX_CLIPPED];
static Mtx pose[10];
static Mtx pose_normal[10];
u32 grCustomShapeRenderArtworkDraws;
u32 grCustomShapeRenderArtworkFallbacks;
u32 grCustomShapeRenderFailures;
u32 grCustomShapeRenderCollapsedSources;
u32 grCustomShapeRenderDraws;
u32 grCustomShapeRenderTriangles;
u32 grCustomShapeRenderCacheHits;
u32 grCustomShapeRenderCacheMisses;
u32 grCustomShapeRenderCacheBytes;
u32 grCustomShapeRenderCacheFallbacks;
u32 grCustomShapeRenderDecodedVertices;
u32 grCustomShapeRenderCellTests;
u32 grCustomShapeRenderPacketBytes;
u32 grCustomShapeRenderPacketHits;
u32 grCustomShapeRenderPacketBuilds;
u32 grCustomShapeRenderPacketVertices;
u32 grCustomShapeRenderPacketFallbacks;
u32 grCustomShapeRenderPacketPatchedVertices;
u32 grCustomShapeRenderAffinePacketVertices;
u32 grCustomShapeRenderAffineMatrixBuilds;
u32 grCustomShapeRenderAffinePositionMemoHits;
u32 grCustomShapeRenderAffineNormalMemoHits;
u32 grCustomShapeRenderProfileFallbacks;
u32 grCustomShapeRenderWarpedVertices;
u32 grCustomShapeRenderNormalMemoHits;
u32 grCustomShapeRenderNormalMemoMisses;
u32 grCustomShapeRenderNormalCellBuilds;
u32 grCustomShapeRenderNormalConditionBuilds;
u32 grCustomShapeRenderNormalViewBuilds;
u32 grCustomShapeRenderWarpPrepTicks;
u32 grCustomShapeRenderWarpPrepCalls;
u32 grCustomShapeRenderGridTriangles;
u32 grCustomShapeRenderGridPoints;
u32 grCustomShapeRenderGridRejectedCells;
u32 grCustomShapeRenderGridBuilds;
u32 grCustomShapeRenderGridResets;
u32 grCustomShapeRenderGridContextReuses;
u32 grCustomShapeRenderCountTicks;
u32 grCustomShapeRenderCountCalls;
u32 grCustomShapeRenderFillTicks;
u32 grCustomShapeRenderFillCalls;
u32 grCustomShapeRenderStageBytes;
u32 grCustomShapeRenderStageSuccesses;
u32 grCustomShapeRenderStageFallbacks;
u32 grCustomShapeRenderStageOverflows;
/* Inclusive timing samples use unsigned deltas, including counter wrap.
 * Draw contains lookup/cells/replay; lookup contains source comparison; replay
 * contains warp. Fence samples belong to the update/teardown boundary. */
u32 grCustomShapeRenderFenceTicks;
u32 grCustomShapeRenderFenceCalls;
u32 grCustomShapeRenderCellsTicks;
u32 grCustomShapeRenderCellsCalls;
u32 grCustomShapeRenderWarpTicks;
u32 grCustomShapeRenderWarpCalls;
u32 grCustomShapeRenderIndexedReplayTicks;
u32 grCustomShapeRenderIndexedReplayCalls;
u32 grCustomShapeRenderSourceTicks;
u32 grCustomShapeRenderSourceCalls;
u32 grCustomShapeRenderImmutableSourceHits;
u32 grCustomShapeRenderLookupTicks;
u32 grCustomShapeRenderLookupCalls;
u32 grCustomShapeRenderLookupCandidates;
u32 grCustomShapeRenderLookupHintHits;
u32 grCustomShapeRenderDrawTicks;
u32 grCustomShapeRenderDrawCalls;
u32 grCustomShapeRenderCellsHits;
u32 grCustomShapeRenderContextCellsHits;
u32 grCustomShapeRenderCellsRetargets;
u32 grCustomShapeRenderCellsColdBuilds;
u32 grCustomShapeRenderCellsColdProfileBuilds;
u32 grCustomShapeRenderOverlayPlanHits;
u32 grCustomShapeRenderOverlayPlanBuilds;
u32 grCustomShapeRenderOverlayCapHits;
u32 grCustomShapeRenderOverlayCapBuilds;
u32 grCustomShapeRenderSourceAffineHits;
u32 grCustomShapeRenderSourceAffineBuilds;


#define SHAPE_CACHE_LIMIT (1024U * 1024U + GR_CUSTOM_SHAPE_RENDER_CACHE_EXTRA_BYTES)
#define SHAPE_CACHE_REJECT_COUNT 64
#define SHAPE_CACHE_RETRY_FRAMES 30U
#define SHAPE_PACKET_LIMIT (512U * 1024U)
/* A NOP plus the three-byte primitive header word-aligns selector-free XYZ. */
#define SHAPE_PACKET_HEADER_BYTES 4U
typedef struct ShapePacket {
    struct ShapePacket* next;
    int heap;
    u32 bytes, length, vertices, submitted_epoch, initialized;
    u32 storage_length, indexed;
    /* Kind 2 borrows source XYZ and owns a cell-ID map plus view-composed
     * matrices. They share this packet's ordinary submission fence. */
    u32 palette_count;
    Mtx to_view;
} ShapePacket;
/* Indexed GPU lists borrow immutable color/UV records from this cache. Once
 * submitted, the complete entry stays charged and alive until the GPU fence. */
typedef struct ShapeSnapshot {
    struct ShapeSnapshot* next;
    int heap;
    u32 references, bytes;
    GrCustomEditShape shape;
} ShapeSnapshot;
static ShapeSnapshot* shape_snapshots;

typedef struct ShapeCache {
    struct ShapeCache* next;
    HSD_PObj* pobj;
    HSD_JObj* joint;
    ShapeSnapshot* snapshot;
    const GrCustomEditShape* profile;
    const GrCustomShapeRenderArtworkBinding* artwork;
    f32 bounds[4];
    Mtx* pending_matrices;
    u32 pending_bytes;
    u32 bytes, source_bytes, vertices, stamp, used_render;
    int heap;
    u16 display_blocks, descriptor_count;
    u8 matrix_count, pending_matrix_count, pending_capacity, reserved;
    u32 pending_frame;
    ShapePacket* packet;
    u32 packet_retry_frame;
    u32 submitted_epoch, topology_flushed;
    u8 packet_reflected_matrix_mask;
    u8 packet_rejected;
    u8 topology_indexed;
    u8 topology_reserved;
    f32 normal_min_squared, normal_max_squared;
    u32 source_generation;
    const u8* source_display;
    /* Active matrices, active descriptors, source snapshots, then topology. */
    u8 data[1];
} ShapeCache;

static Mtx* shape_cache_matrices(const ShapeCache* entry)
{
    return (Mtx*) entry->data;
}
static HSD_VtxDescList* shape_cache_descriptors(const ShapeCache* entry)
{
    return (HSD_VtxDescList*) (entry->data + entry->matrix_count * sizeof(Mtx));
}
static u8* shape_cache_data(const ShapeCache* entry)
{
    return (u8*) entry->data + entry->matrix_count * sizeof(Mtx) +
        entry->descriptor_count * sizeof(HSD_VtxDescList);
}
static u32 shape_allocation_bytes(u32 payload)
{
    /* OS heap header, alignment and a possible absorbed minimum fragment. */
    return ((payload + 31U) & ~31U) + 64U;
}
static ShapeSnapshot* shape_snapshot_acquire(const GrCustomEditShape* shape)
{
    ShapeSnapshot* snapshot;
    u32 bytes = shape_allocation_bytes(sizeof(ShapeSnapshot));
    for (snapshot = shape_snapshots; snapshot != NULL; snapshot = snapshot->next)
        if (grCustomEditShapeEqual(&snapshot->shape, shape)) {
            ++snapshot->references;
            return snapshot;
        }
    if (bytes > SHAPE_CACHE_LIMIT - grCustomShapeRenderCacheBytes) return NULL;
    snapshot = OSAllocFromHeap(HSD_GetHeap(), bytes - 64U);
    if (snapshot == NULL) return NULL;
    snapshot->heap = HSD_GetHeap(); snapshot->bytes = bytes;
    snapshot->references = 1; snapshot->shape = *shape;
    snapshot->next = shape_snapshots; shape_snapshots = snapshot;
    grCustomShapeRenderCacheBytes += bytes;
    return snapshot;
}
static void shape_snapshot_release(ShapeSnapshot* snapshot)
{
    ShapeSnapshot** cursor;
    if (snapshot == NULL || --snapshot->references != 0) return;
    for (cursor = &shape_snapshots; *cursor != snapshot; cursor = &(*cursor)->next) {}
    *cursor = snapshot->next;
    grCustomShapeRenderCacheBytes -= snapshot->bytes;
    OSFreeToHeap(snapshot->heap, snapshot);
}

static ShapeCache* shape_cache;
static ShapeCache* shape_cache_retired;
/* Nonowning candidates in the previous update's lookup order. Every hit still
 * validates the complete source key; changed order or passes fall back to the
 * authoritative retained-entry list. After saturation, later lookups use the
 * list without a hint. */
#define SHAPE_CACHE_HINT_COUNT 256U
static ShapeCache* shape_cache_hint[SHAPE_CACHE_HINT_COUNT];
static unsigned int shape_cache_hint_cursor;
static u32 shape_cache_stamp;
static u32 shape_cache_frame;
/* Updates can outnumber rendered frames during a slow draw. Working-set age
 * follows actual draws, while pose settling and retry delays follow updates. */
static u32 shape_cache_render;
static bool shape_cache_render_pending;
static u32 shape_cache_generation;
static bool shape_cache_budget_blocked;
static struct {
    HSD_PObj* pobj;
    HSD_JObj* joint;
    u32 frame;
} shape_cache_rejected[SHAPE_CACHE_REJECT_COUNT];
static unsigned int shape_cache_reject_cursor;
typedef enum {
    SHAPE_OUTPUT_IMMEDIATE,
    SHAPE_OUTPUT_COUNT,
    SHAPE_OUTPUT_TOPOLOGY,
    SHAPE_OUTPUT_INDEX_COUNT,
    SHAPE_OUTPUT_INDEX_TOPOLOGY,
    SHAPE_OUTPUT_PACKET
} ShapeOutputMode;
static ShapeOutputMode shape_output_mode;
static u8* shape_output;
static u32 shape_output_vertices;
static u32 shape_topology_bytes, shape_topology_stride_bytes;
static u16 shape_topology_count, shape_topology_unique, shape_topology_limit;
#define SHAPE_DICTIONARY_FIELDS 21U
static u8 shape_topology_widths[SHAPE_DICTIONARY_FIELDS];
static u32 shape_topology_fields;
static f32 shape_topology_normal_min, shape_topology_normal_max;
/* Optional count-pass capture. This is charged to the existing CPU budget,
 * never referenced by GX, and released before replay or live fallback. */
#define SHAPE_STAGE_LIMIT (256U * 1024U)
static struct {
    u8* data;
    u32 used;
    int heap;
    bool overflow;
} shape_stage;
static ShapePacket* shape_packet_retired;
static u32 shape_packet_epoch = 1;
static bool shape_packet_submitted;
static bool shape_packet_growth_started;

static void shape_stage_release(void)
{
    if (shape_stage.data != NULL) {
        grCustomShapeRenderCacheBytes -= grCustomShapeRenderStageBytes + 64U;
        OSFreeToHeap(shape_stage.heap, shape_stage.data);
    }
    shape_stage.data = NULL;
    shape_stage.used = grCustomShapeRenderStageBytes = 0;
    shape_stage.overflow = false;
}

static u8* shape_packet_data(ShapePacket* packet)
{
    return (u8*) (((uintptr_t) (packet + 1) + 31UL) & ~(uintptr_t) 31);
}

static void shape_packet_free(ShapePacket* packet)
{
    grCustomShapeRenderPacketBytes -= packet->bytes;
    OSFreeToHeap(packet->heap, packet);
}

static void shape_packet_release(ShapePacket* packet)
{
    if (packet == NULL) return;
    if (packet->submitted_epoch == shape_packet_epoch) {
        /* Another transparent pass can still refer to this list. Update ticks
         * are not GPU completion: one render can span several retraces. */
        packet->next = shape_packet_retired;
        shape_packet_retired = packet;
    } else {
        shape_packet_free(packet);
    }
}

static void shape_cache_discard(ShapeCache* entry)
{
    shape_snapshot_release(entry->snapshot);
    if (entry->pending_matrices != NULL) {
        grCustomShapeRenderCacheBytes -= entry->pending_bytes;
        OSFreeToHeap(entry->heap, entry->pending_matrices);
    }
    OSFreeToHeap(entry->heap, entry);
}

static void shape_cache_free(ShapeCache* entry)
{
    grCustomShapeRenderCacheBytes -= entry->bytes;
    shape_cache_budget_blocked = false;
    shape_cache_discard(entry);
}

static void shape_cache_release(ShapeCache* entry)
{
    unsigned int slot;
    /* Repeated passes can retain this candidate at several ordinals. Clear
     * all of them before retirement or free; hints never own GPU lifetimes. */
    for (slot = 0; slot < SHAPE_CACHE_HINT_COUNT; ++slot)
        if (shape_cache_hint[slot] == entry) shape_cache_hint[slot] = NULL;
    shape_packet_release(entry->packet);
    entry->packet = NULL;
    if (entry->submitted_epoch == shape_packet_epoch) {
        entry->next = shape_cache_retired;
        shape_cache_retired = entry;
    } else shape_cache_free(entry);
}

/* Only call at an update/teardown boundary, after the previous render queued
 * HSD_VICopyXFBAsync. Do not manufacture a GXDrawDone callback: HSD owns its
 * XFB status transition. Lists retired inside a draw remain charged until here.
 */
static void shape_packet_fence_timed_body(void)
{
    if (shape_packet_submitted) {
        HSD_VIWaitForDrawDone();
        shape_packet_submitted = false;
    }
    ++shape_packet_epoch;
    shape_packet_growth_started = false;
    while (shape_packet_retired != NULL) {
        ShapePacket* next = shape_packet_retired->next;
        shape_packet_free(shape_packet_retired);
        shape_packet_retired = next;
    }
    while (shape_cache_retired != NULL) {
        ShapeCache* next = shape_cache_retired->next;
        shape_cache_free(shape_cache_retired);
        shape_cache_retired = next;
    }
}

static void shape_packet_fence(void)
{
    u32 started = OSGetTick();
    grCustomShapeRenderFenceCalls++;
    shape_packet_fence_timed_body();
    grCustomShapeRenderFenceTicks += OSGetTick() - started;
}

void grCustomShapeRenderInvalidate(void)
{
    /* This must precede the heap-generation branch, which cannot dereference
     * or release allocations from a heap that has already been recreated. */
    memset(shape_cache_hint, 0, sizeof(shape_cache_hint));
    shape_cache_hint_cursor = 0;
    /* Major-scene cleanup can run after the main heap has been recreated. */
    if (shape_cache_generation != lbDvdMainHeapGeneration) {
        shape_cache = NULL;
        shape_snapshots = NULL;
        shape_cache_retired = NULL;
        shape_packet_retired = NULL;
        grCustomShapeRenderPacketBytes = 0;
    }
    shape_packet_fence();
    while (shape_cache != NULL) {
        ShapeCache* next = shape_cache->next;
        shape_cache_release(shape_cache);
        shape_cache = next;
    }
    grCustomShapeRenderCacheBytes = 0;
    cells_count = 0;
    cells_context = NULL;
    grCustomMetaClearShapeWarm();
    shape_warm_owner = NULL; shape_warm_preview_owner = NULL;
    shape_warm_started = false;
    memset(source_affines, 0, sizeof(source_affines));
    source_affines_recent = 0;
    memset(overlay_plans, 0, sizeof(overlay_plans));
    shape_cell_grid_valid = shape_cell_grid_owned = false;
    shape_grid_profile = NULL;
    shape_grid_artwork = NULL;
    cells_profile = prepared_profile = NULL;
    cells_artwork = retarget_artwork = NULL;
    artwork_coverage_check = false;
    profile_cell_count = 0;
    cells_using_profile = false;
    retarget_profile = NULL;
    retarget_valid = false;
    retarget_warp_valid = false;
    shape_normal_view_valid = false;
    shape_affine_memo_valid = false;
    memset(shape_affine_memo_ready, 0, sizeof(shape_affine_memo_ready));
    memset(retarget_normal_ready, 0, sizeof(retarget_normal_ready));
    shape_cache_budget_blocked = false;
    memset(shape_cache_rejected, 0, sizeof(shape_cache_rejected));
    shape_cache_reject_cursor = 0;
    shape_cache_render = 0;
    shape_cache_render_pending = true;
    shape_cache_generation = lbDvdMainHeapGeneration;
}

void grCustomShapeRenderBeginFrame(void)
{
    if (shape_cache_generation != lbDvdMainHeapGeneration) grCustomShapeRenderInvalidate();
    else shape_packet_fence();
    context_count = 0;
    shape_cache_hint_cursor = 0;
    cells_context = NULL;
    shape_warm_owner = NULL; shape_warm_preview_owner = NULL;
    shape_warm_started = false;
    ++shape_cache_frame;
    shape_cache_render_pending = true;
}

void grCustomShapeRenderRequestWarm(const GrCustomEditShape* shape_owner)
{
    shape_warm_owner = shape_owner;
    shape_warm_preview_owner = NULL;
}

void grCustomShapeRenderRequestWarmPreview(HSD_JObj* owner)
{
    shape_warm_owner = NULL;
    shape_warm_preview_owner = owner;
    /* Only same-frame contexts can draw. A new request also invalidates old
     * deferred preview tokens without borrowing the caller's candidate. */
    if (++shape_warm_preview_revision == 0) {
        grCustomShapeRenderInvalidate();
        context_count = 0;
    }
}

u32 grCustomShapeRenderTag(HSD_JObj* root, Mtx view, u32 mode)
{
    const GrCustomEditShape* shape = NULL;
    const GrCustomEditShape* shape_owner = NULL;
    HSD_JObj* preview_owner = NULL;
    const GrCustomEditShape* profile = NULL;
    f32 bounds[4];
    GrCustomShapeRenderSourceArchive source_archive;
    Mtx world, combined;
    ShapeContext* context;
    unsigned int i;
    bool warm_only = false;
    if (grCustomMetaGetShapeRenderBinding(root, &shape, bounds, world))
        shape_owner = shape;
    /* A pure future rest may exist before any collision shape slot. Resolve
     * its actual selected wrapper independently; never publish that preview. */
    if (shape_warm_preview_owner != NULL &&
        grCustomMetaGetShapeWarmRenderBinding(root, shape_warm_preview_owner,
            &shape, &profile, bounds, world)) {
        preview_owner = shape_warm_preview_owner;
        warm_only = true;
    }
    if (shape == NULL) return mode;
    /* Inserting controls alone does not change the art. Keep native indexed
     * display lists until at least one target actually leaves its source. */
    if (shape->point_count >= 4 && shape->point_count <= GRCES_MAX_POINTS) {
        for (i = 0; i < shape->point_count; ++i) {
            if (shape->points[i].source_x != shape->points[i].target_x ||
                shape->points[i].source_y != shape->points[i].target_y) break;
        }
        if (i == shape->point_count) {
            if (!warm_only && (shape != shape_warm_owner || shape->point_count <= 4))
                return mode & ~GR_CUSTOM_SHAPE_RENDER_TOKEN_MASK;
            warm_only = true;
        }
    }
    memset(&source_archive, 0, sizeof(source_archive));
    if (preview_owner == NULL) {
        grCustomMetaGetShapeSourceArchive(shape_owner, &source_archive);
        profile = grCustomMetaGetShapeArtworkProfile(root);
    }
    /* An identity chart, including an unnecessarily subdivided one, must not
     * change the old source-cell order or expand otherwise native geometry. */
    if (profile != NULL && profile->point_count >= 4 &&
        profile->point_count <= GRCES_MAX_POINTS) {
        for (i = 0; i < profile->point_count; ++i)
            if (profile->points[i].source_x != profile->points[i].target_x ||
                profile->points[i].source_y != profile->points[i].target_y) break;
        if (i == profile->point_count) profile = NULL;
    }
    if (bounds[2] <= bounds[0] || bounds[3] <= bounds[1])
    {
        if (warm_only) ++grCustomShapeRenderWarmFallbacks;
        else ++grCustomShapeRenderFailures;
        return mode & ~GR_CUSTOM_SHAPE_RENDER_TOKEN_MASK;
    }
    if (view == NULL) {
        view = HSD_CObjGetViewingMtxPtrDirect(HSD_CObjGetCurrent());
    }
    PSMTXConcat(view, world, combined);
    /* Every descendant and render pass with the same deformation/frame may
     * share a snapshot. The live PObj pose is evaluated separately at draw
     * time; retaining its JObj identity here wastes tokens on dense scenery.
     * Distinct views, transforms or cage contents retain independent copies.
     * Match the already-validated snapshot before doing topology validation. */
    for (i = 0; i < context_count; ++i) {
        context = &contexts[i];
        if (context->shape_owner == shape_owner &&
            context->warm_preview_owner == preview_owner &&
            (preview_owner == NULL || context->warm_preview_revision == shape_warm_preview_revision) &&
            context->warm_only == warm_only && context->profile == profile &&
            memcmp(&context->source_archive, &source_archive, sizeof(source_archive)) == 0 &&
            memcmp(context->to_view, combined, sizeof(Mtx)) == 0 &&
            memcmp(context->view, view, sizeof(Mtx)) == 0 &&
            memcmp(context->world, world, sizeof(Mtx)) == 0 &&
            memcmp(context->bounds, bounds, sizeof(bounds)) == 0 &&
            grCustomEditShapeEqual(&context->shape, shape))
        {
            return (mode & ~GR_CUSTOM_SHAPE_RENDER_TOKEN_MASK) |
                   ((i + 1) << 16);
        }
    }
    if (!grCustomEditShapeValidate(shape) ||
        context_count == GR_CUSTOM_SHAPE_RENDER_MAX_CONTEXTS)
    {
        if (warm_only) ++grCustomShapeRenderWarmFallbacks;
        else ++grCustomShapeRenderFailures;
        return mode & ~GR_CUSTOM_SHAPE_RENDER_TOKEN_MASK;
    }
    context = &contexts[context_count];
    if (!PSMTXInverse(combined, context->from_view)) {
        if (warm_only) ++grCustomShapeRenderWarmFallbacks;
        else ++grCustomShapeRenderFailures;
        return mode & ~GR_CUSTOM_SHAPE_RENDER_TOKEN_MASK;
    }
    if (!PSMTXInverse(world, context->from_world)) {
        if (warm_only) ++grCustomShapeRenderWarmFallbacks;
        else ++grCustomShapeRenderFailures;
        return mode & ~GR_CUSTOM_SHAPE_RENDER_TOKEN_MASK;
    }
    context->shape = *shape;
    context->shape_owner = shape_owner;
    context->warm_preview_owner = preview_owner;
    context->warm_preview_revision = preview_owner != NULL ? shape_warm_preview_revision : 0;
    context->source_archive = source_archive;
    context->warm_only = warm_only;
    context->profile = profile;
    context->artwork = NULL;
    memcpy(context->bounds, bounds, sizeof(bounds));
    memcpy(context->to_view, combined, sizeof(Mtx));
    memcpy(context->view, view, sizeof(Mtx));
    memcpy(context->world, world, sizeof(Mtx));
    ++context_count;
    return (mode & ~GR_CUSTOM_SHAPE_RENDER_TOKEN_MASK) |
           ((u32) context_count << 16);
}

/* MWCC's fixed-size copy intrinsic emits aligned scalar loads without
 * imposing a new effective type on borrowed source storage. */
#if defined(__MWERKS__)
void* __memcpy(void* dst, const void* src, size_t bytes);
#define SHAPE_EQUAL_COPY __memcpy
#else
#define SHAPE_EQUAL_COPY memcpy
#endif

/* Affine records are six aligned words, not an arbitrary borrowed span. */
static void shape_affine_copy(f32 output[6], const f32 input[6])
{
    SHAPE_EQUAL_COPY(output, input, 6 * sizeof(f32));
}

/* BEGIN PORTABLE GEOMETRY: also compiled verbatim by host regression tests. */
static void shape_edge_plane(f32 out[3], f32 ax, f32 ay, f32 bx, f32 by)
{
    out[0] = ay - by;
    out[1] = bx - ax;
    out[2] = ax * by - ay * bx;
}

static int shape_fill_cells_known(const GrCustomEditShape* shape,
    ShapeCell* output, int capacity, const f32 (*known)[6])
{
    f32 outer[6];
    const GrCustomEditShapePoint* points = shape->points;
    unsigned int i, edge;
    int count = 0;
    /* A is defined by ORIGINAL controls 0,1,2, even after triangle insertion. */
    outer[0] = points[1].target_x - points[0].target_x;
    outer[1] = points[2].target_x - points[1].target_x;
    outer[2] = points[0].target_x;
    outer[3] = points[1].target_y - points[0].target_y;
    outer[4] = points[2].target_y - points[1].target_y;
    outer[5] = points[0].target_y;
    for (i = 0; i < shape->triangle_count; ++i) {
        const GrCustomEditShapeTriangle* tri = &shape->triangles[i];
        unsigned int indices[3];
        ShapeCell* cell;
        f32 affine[6];
        if (count >= capacity) return 0;
        cell = &output[count++];
        cell->profile_cell = 0; cell->source_cell = 0;
        indices[0] = tri->a; indices[1] = tri->b; indices[2] = tri->c;
        if (known != NULL) shape_affine_copy(affine, known[count - 1]);
        else if (!grCustomEditShapeCellAffine(shape, i, affine)) return 0;
        shape_affine_copy(cell->affine, affine);
        cell->planes = 3;
        for (edge = 0; edge < 3; ++edge) {
            const GrCustomEditShapePoint* a = &points[indices[edge]];
            const GrCustomEditShapePoint* b = &points[indices[(edge + 1) % 3]];
            shape_edge_plane(cell->plane[edge], a->source_x, a->source_y,
                             b->source_x, b->source_y);
        }
        for (edge = 0; edge < 3; ++edge) {
            const GrCustomEditShapePoint* a = &points[indices[edge]];
            const GrCustomEditShapePoint* b = &points[indices[(edge + 1) % 3]];
            f32 side, lo, hi;
            int vertical;
            ShapeCell* strip;
            /* Source controls on the rectangle boundary are exact 0/1. */
            if (a->source_x == b->source_x &&
                (a->source_x == 0 || a->source_x == 1)) vertical = 1;
            else if (a->source_y == b->source_y &&
                     (a->source_y == 0 || a->source_y == 1)) vertical = 0;
            else continue;
            if (count >= capacity) return 0;
            strip = &output[count++];
            strip->profile_cell = 0; strip->source_cell = 0;
            shape_affine_copy(strip->affine, affine);
            memset(strip->plane, 0, sizeof(strip->plane));
            strip->planes = 3;
            if (vertical) {
                side = a->source_x;
                lo = a->source_y < b->source_y ? a->source_y : b->source_y;
                hi = a->source_y > b->source_y ? a->source_y : b->source_y;
                strip->affine[0] = outer[0]; strip->affine[3] = outer[3];
                strip->affine[2] += side * (affine[0] - outer[0]);
                strip->affine[5] += side * (affine[3] - outer[3]);
                strip->plane[0][0] = side == 0 ? -1 : 1;
                strip->plane[0][2] = -side;
                strip->plane[1][1] = 1; strip->plane[1][2] = -lo;
                strip->plane[2][1] = -1; strip->plane[2][2] = hi;
            } else {
                side = a->source_y;
                lo = a->source_x < b->source_x ? a->source_x : b->source_x;
                hi = a->source_x > b->source_x ? a->source_x : b->source_x;
                strip->affine[1] = outer[1]; strip->affine[4] = outer[4];
                strip->affine[2] += side * (affine[1] - outer[1]);
                strip->affine[5] += side * (affine[4] - outer[4]);
                strip->plane[0][1] = side == 0 ? -1 : 1;
                strip->plane[0][2] = -side;
                strip->plane[1][0] = 1; strip->plane[1][2] = -lo;
                strip->plane[2][0] = -1; strip->plane[2][2] = hi;
            }
        }
    }
    for (i = 0; i < 4; ++i) {
        const GrCustomEditShapePoint* p = &points[i];
        ShapeCell* corner;
        if (count >= capacity) return 0;
        corner = &output[count++];
        corner->profile_cell = 0; corner->source_cell = 0;
        shape_affine_copy(corner->affine, outer);
        corner->affine[2] = p->target_x - outer[0] * p->source_x -
                           outer[1] * p->source_y;
        corner->affine[5] = p->target_y - outer[3] * p->source_x -
                           outer[4] * p->source_y;
        memset(corner->plane, 0, sizeof(corner->plane));
        corner->planes = 2;
        corner->plane[0][0] = p->source_x == 0 ? -1 : 1;
        corner->plane[0][2] = -p->source_x;
        corner->plane[1][1] = p->source_y == 0 ? -1 : 1;
        corner->plane[1][2] = -p->source_y;
    }
    return count;
}

static int shape_fill_cells(const GrCustomEditShape* shape,
                            ShapeCell* output, int capacity)
{
    return shape_fill_cells_known(shape, output, capacity, NULL);
}

static int shape_fill_source_cells(const GrCustomEditShape* shape,
                                   ShapeCell* output, int capacity)
{
    ShapeSourceAffines* entry;
    unsigned int i;
    int count;
    if (shape == NULL || shape->point_count < 4 ||
        shape->point_count > GRCES_MAX_POINTS || shape->triangle_count < 2 ||
        shape->triangle_count > GRCES_MAX_TRIANGLES) return 0;
    for (i = 0; i < 2; ++i) {
        entry = &source_affines[i];
        if (entry->count != 0 && grCustomEditShapeEqual(&entry->shape, shape)) {
            source_affines_recent = i;
            ++grCustomShapeRenderSourceAffineHits;
            return shape_fill_cells_known(shape, output, capacity, entry->affine);
        }
    }
    count = shape_fill_cells(shape, output, capacity);
    if (count == 0 || count > SHAPE_BASE_CELLS) return count;
    source_affines_recent ^= 1;
    entry = &source_affines[source_affines_recent];
    entry->count = 0;
    entry->shape = *shape;
    for (i = 0; i < count; ++i)
        shape_affine_copy(entry->affine[i], output[i].affine);
    entry->count = count;
    ++grCustomShapeRenderSourceAffineBuilds;
    return count;
}

static int shape_cell_planes(const ShapeCell* cell)
{
    return cell->planes + (cell->profile_cell == 0 ? 0 :
        profile_cells[cell->profile_cell - 1].planes);
}

static const f32* shape_cell_plane(const ShapeCell* cell, int plane)
{
    if (plane < cell->planes) return cell->plane[plane];
    return profile_cells[cell->profile_cell - 1].plane[plane - cell->planes];
}

static void shape_pull_plane(f32 out[3], const f32 plane[3], const f32 q[6])
{
    out[0] = plane[0] * q[0] + plane[1] * q[3];
    out[1] = plane[0] * q[1] + plane[1] * q[4];
    out[2] = plane[0] * q[2] + plane[1] * q[5] + plane[2];
}

/* Strict two-dimensional feasibility, including unbounded strips/corners.
 * Eliminate Y to bound X, then choose an interior Y. Constant zero planes
 * are redundant: a rank-deficient chart can map a whole physical face onto
 * a cage edge. Double intermediates only prepare this small cell table; no
 * per-vertex storage or settled-draw arithmetic is added. */
static bool shape_cell_witness(const ShapeCell* cell, double witness[2])
{
    double lo = -1.0E30, hi = 1.0E30, low_y = -1.0E30, high_y = 1.0E30;
    int i, j, count = shape_cell_planes(cell);
    for (i = 0; i < count; ++i) {
        const f32* p = shape_cell_plane(cell, i);
        if (p[1] == 0) {
            double bound;
            if (p[0] == 0) { if (p[2] < 0) return false; continue; }
            bound = -(double) p[2] / p[0];
            if (p[0] > 0) { if (bound > lo) lo = bound; }
            else if (bound < hi) hi = bound;
        }
        if (p[1] <= 0) continue;
        for (j = 0; j < count; ++j) {
            const f32* r = shape_cell_plane(cell, j);
            double a, c, bound;
            if (r[1] >= 0) continue;
            a = (double) r[0] * p[1] - (double) p[0] * r[1];
            c = (double) r[2] * p[1] - (double) p[2] * r[1];
            if (a == 0) { if (c <= 0) return false; continue; }
            bound = -c / a;
            if (a > 0) { if (bound > lo) lo = bound; }
            else if (bound < hi) hi = bound;
        }
    }
    if (lo >= hi) return false;
    if (lo <= -1.0E30) witness[0] = hi >= 1.0E30 ? 0 : hi - 1;
    else if (hi >= 1.0E30) witness[0] = lo + 1;
    else witness[0] = lo + (hi - lo) * 0.5;
    for (i = 0; i < count; ++i) {
        const f32* p = shape_cell_plane(cell, i);
        double bound;
        if (p[1] == 0) continue;
        bound = -((double) p[0] * witness[0] + p[2]) / p[1];
        if (p[1] > 0) { if (bound > low_y) low_y = bound; }
        else if (bound < high_y) high_y = bound;
    }
    if (low_y >= high_y) return false;
    if (low_y <= -1.0E30) witness[1] = high_y >= 1.0E30 ? 0 : high_y - 1;
    else if (high_y >= 1.0E30) witness[1] = low_y + 1;
    else witness[1] = low_y + (high_y - low_y) * 0.5;
    return true;
}

static int shape_profile_owner(const f32 q[6], const double witness[2],
                               int count)
{
    int i, p;
    for (i = 0; i < count; ++i) {
        for (p = 0; p < source_cells[i].planes; ++p) {
            f32 plane[3];
            shape_pull_plane(plane, source_cells[i].plane[p], q);
            if ((double) plane[0] * witness[0] +
                (double) plane[1] * witness[1] + plane[2] < 0) break;
        }
        if (p == source_cells[i].planes) return i;
    }
    return -1;
}

/* A local attachment band often leaves the rest of the chart exactly identity.
 * Its storage triangles must not cut the entire deep body into extra pieces.
 * Recognize a rectangle containing all nonidentity triangles. Every other
 * triangle must be wholly inside it or wholly outside one axis side; together
 * with the validated source tiling this proves coverage without tolerances,
 * guessed point indices or asset-specific rules. Four unbounded identity
 * regions replace the discarded triangles and all exterior strips/corners. */
static int shape_profile_local_band(const GrCustomEditShape* profile)
{
    f32 bounds[4] = { 1, 1, 0, 0 };
    u8 retain[GRCES_MAX_TRIANGLES];
    unsigned int i, j;
    int count = 0;
    for (i = 0; i < profile->point_count; ++i) {
        const GrCustomEditShapePoint* p = &profile->points[i];
        if ((p->source_x == 0 || p->source_x == 1 ||
             p->source_y == 0 || p->source_y == 1) &&
            (p->source_x != p->target_x || p->source_y != p->target_y)) return 0;
    }
    for (i = 0; i < profile->triangle_count; ++i) {
        const GrCustomEditShapeTriangle* t = &profile->triangles[i];
        unsigned int indices[3];
        bool changed = false;
        indices[0] = t->a; indices[1] = t->b; indices[2] = t->c;
        for (j = 0; j < 3; ++j) {
            const GrCustomEditShapePoint* p = &profile->points[indices[j]];
            if (p->source_x != p->target_x || p->source_y != p->target_y) changed = true;
        }
        if (!changed) continue;
        for (j = 0; j < 3; ++j) {
            const GrCustomEditShapePoint* p = &profile->points[indices[j]];
            if (p->source_x < bounds[0]) bounds[0] = p->source_x;
            if (p->source_y < bounds[1]) bounds[1] = p->source_y;
            if (p->source_x > bounds[2]) bounds[2] = p->source_x;
            if (p->source_y > bounds[3]) bounds[3] = p->source_y;
        }
    }
    if (bounds[0] >= bounds[2] || bounds[1] >= bounds[3]) return 0;
    for (i = 0; i < profile->triangle_count; ++i) {
        const GrCustomEditShapeTriangle* t = &profile->triangles[i];
        unsigned int indices[3];
        f32 lo_x = 1, lo_y = 1, hi_x = 0, hi_y = 0;
        indices[0] = t->a; indices[1] = t->b; indices[2] = t->c;
        for (j = 0; j < 3; ++j) {
            const GrCustomEditShapePoint* p = &profile->points[indices[j]];
            if (p->source_x < lo_x) lo_x = p->source_x;
            if (p->source_x > hi_x) hi_x = p->source_x;
            if (p->source_y < lo_y) lo_y = p->source_y;
            if (p->source_y > hi_y) hi_y = p->source_y;
        }
        retain[i] = lo_x >= bounds[0] && hi_x <= bounds[2] &&
                    lo_y >= bounds[1] && hi_y <= bounds[3];
        if (!retain[i] && !(hi_x <= bounds[0] || lo_x >= bounds[2] ||
                           hi_y <= bounds[1] || lo_y >= bounds[3])) return 0;
    }
    for (i = 0; i < profile->triangle_count; ++i) if (retain[i]) {
        const GrCustomEditShapeTriangle* t = &profile->triangles[i];
        unsigned int indices[3];
        ShapeCell* cell = &profile_cells[count++];
        memset(cell, 0, sizeof(*cell));
        if (!grCustomEditShapeCellAffine(profile, i, cell->affine)) return 0;
        indices[0] = t->a; indices[1] = t->b; indices[2] = t->c;
        cell->planes = 3;
        for (j = 0; j < 3; ++j) {
            const GrCustomEditShapePoint* a = &profile->points[indices[j]];
            const GrCustomEditShapePoint* b = &profile->points[indices[(j + 1) % 3]];
            shape_edge_plane(cell->plane[j], a->source_x, a->source_y,
                             b->source_x, b->source_y);
            /* The new exterior uses exact axis planes. Use their opposites
             * on the retained boundary too: subtracting products for the same
             * edge can otherwise leave a sub-ULP gap at a rectangle side.
             * Interior edges retain their original arithmetic exactly. */
            if (a->source_x == b->source_x &&
                (a->source_x == bounds[0] || a->source_x == bounds[2])) {
                cell->plane[j][0] = a->source_y < b->source_y ? -1 : 1;
                cell->plane[j][1] = 0;
                cell->plane[j][2] = -cell->plane[j][0] * a->source_x;
            } else if (a->source_y == b->source_y &&
                (a->source_y == bounds[1] || a->source_y == bounds[3])) {
                cell->plane[j][0] = 0;
                cell->plane[j][1] = a->source_x < b->source_x ? 1 : -1;
                cell->plane[j][2] = -cell->plane[j][1] * a->source_y;
            }
        }
    }
    for (i = 0; i < 4; ++i) {
        ShapeCell* cell = &profile_cells[count++];
        memset(cell, 0, sizeof(*cell));
        cell->affine[0] = cell->affine[4] = 1;
        if (i < 2) {
            cell->planes = 1;
            cell->plane[0][0] = i == 0 ? -1 : 1;
            cell->plane[0][2] = i == 0 ? bounds[0] : -bounds[2];
        } else {
            cell->planes = 3;
            cell->plane[0][0] = 1; cell->plane[0][2] = -bounds[0];
            cell->plane[1][0] = -1; cell->plane[1][2] = bounds[2];
            cell->plane[2][1] = i == 2 ? -1 : 1;
            cell->plane[2][2] = i == 2 ? bounds[1] : -bounds[3];
        }
    }
    return count;
}

static int shape_prepare_profile(const GrCustomEditShape* profile)
{
    GrCustomEditShape source;
    unsigned int i;
    f32 affine[6];
    bool validated = false;
    if (prepared_profile == profile) return profile_cell_count;
    prepared_profile = profile;
    profile_cell_count = 0;
    if (profile->point_count < 4 || profile->point_count > GRCES_MAX_POINTS ||
        profile->triangle_count < 2 || profile->triangle_count > GRCES_MAX_TRIANGLES)
        return 0;
    for (i = 0; i < SHAPE_OVERLAY_PLANS; ++i)
        if ((overlay_plans[i].count != 0 || overlay_plans[i].capped) && overlay_plans[i].profile == profile) {
            validated = true;
            break;
        }
    if (!validated) {
        source = *profile;
        for (i = 0; i < source.point_count; ++i) {
            const GrCustomEditShapePoint* point = &profile->points[i];
            if (!(point->target_x >= -3.402823466E38F &&
                  point->target_x <= 3.402823466E38F &&
                  point->target_y >= -3.402823466E38F &&
                  point->target_y <= 3.402823466E38F)) return 0;
            source.points[i].target_x = point->source_x;
            source.points[i].target_y = point->source_y;
        }
        if (!grCustomEditShapeValidate(&source)) return 0;
    }
    /* Thin section normalization is usually one affine chart. Represent it as
     * one unbounded domain, avoiding artificial cuts at its storage triangles
     * or unit-box edges. Exact comparisons keep a genuine small feature. */
    if (!grCustomEditShapeCellAffine(profile, 0, affine)) return 0;
    for (i = 0; i < profile->point_count; ++i) {
        const GrCustomEditShapePoint* point = &profile->points[i];
        if (affine[0] * point->source_x + affine[1] * point->source_y + affine[2] != point->target_x ||
            affine[3] * point->source_x + affine[4] * point->source_y + affine[5] != point->target_y) break;
    }
    if (i == profile->point_count) {
        memset(&profile_cells[0], 0, sizeof(profile_cells[0]));
        shape_affine_copy(profile_cells[0].affine, affine);
        profile_cell_count = 1;
        return 1;
    }
    profile_cell_count = shape_profile_local_band(profile);
    if (profile_cell_count == 0)
        profile_cell_count = shape_fill_cells(profile, profile_cells, SHAPE_BASE_CELLS);
    return profile_cell_count;
}

static void shape_compose_affine(f32 out[6], const f32 a[6], const f32 q[6])
{
    out[0] = 1 + (a[0] - 1) * q[0] + a[1] * q[3];
    out[1] = (a[0] - 1) * q[1] + a[1] * q[4];
    out[2] = (a[0] - 1) * q[2] + a[1] * q[5] + a[2];
    out[3] = a[3] * q[0] + (a[4] - 1) * q[3];
    out[4] = 1 + a[3] * q[1] + (a[4] - 1) * q[4];
    out[5] = a[3] * q[2] + (a[4] - 1) * q[5] + a[5];
}

static bool shape_artwork_valid(const GrCustomShapeRenderArtworkBinding* binding)
{
    unsigned int i;
    if (binding == NULL || binding->profile == NULL ||
        binding->regions == NULL || binding->region_count == 0 ||
        binding->region_count > GR_CUSTOM_SHAPE_RENDER_MAX_REGIONS) return false;
    for (i = 0; i < binding->region_count; ++i) {
        const GrCustomShapeRenderRegion* r = &binding->regions[i];
        if (!(r->left >= -3.402823466E38F && r->right <= 3.402823466E38F &&
              r->bottom >= -3.402823466E38F && r->top <= 3.402823466E38F &&
              r->left <= r->right && r->bottom <= r->top)) return false;
    }
    return true;
}

static bool shape_artwork_cell(const ShapeCell* cell,
    const GrCustomShapeRenderArtworkBinding* binding)
{
    unsigned int i;
    int p;
    if (binding == NULL) return true;
    for (i = 0; i < binding->region_count; ++i) {
        const GrCustomShapeRenderRegion* r = &binding->regions[i];
        for (p = 0; p < shape_cell_planes(cell); ++p) {
            const f32* plane = shape_cell_plane(cell, p);
            f32 x = plane[0] < 0 ? r->left : r->right;
            f32 y = plane[1] < 0 ? r->bottom : r->top;
            if (plane[0] * x + plane[1] * y + plane[2] < 0) break;
        }
        if (p == shape_cell_planes(cell)) return true;
    }
    return false;
}

static bool shape_artwork_contains(const ShapeTriangleBounds* bounds,
    const GrCustomShapeRenderArtworkBinding* binding)
{
    unsigned int i;
    if (!bounds->finite || binding == NULL) return false;
    for (i = 0; i < binding->region_count; ++i) {
        const GrCustomShapeRenderRegion* r = &binding->regions[i];
        if (bounds->min_x >= r->left && bounds->max_x <= r->right &&
            bounds->min_y >= r->bottom && bounds->max_y <= r->top) return true;
    }
    return false;
}

/* Touch ranks are bounded, so LRU has no frame-counter wrap ambiguity. */
static void shape_overlay_touch(ShapeOverlayPlan* plan)
{
    unsigned int i;
    u8 previous = plan->recent;
    for (i = 0; i < SHAPE_OVERLAY_PLANS; ++i)
        if (&overlay_plans[i] != plan && (overlay_plans[i].count != 0 || overlay_plans[i].capped) &&
            overlay_plans[i].recent < previous) ++overlay_plans[i].recent;
    plan->recent = 0;
}

static ShapeOverlayPlan* shape_overlay_find(const GrCustomEditShape* shape,
    const GrCustomEditShape* profile,
    const GrCustomShapeRenderArtworkBinding* artwork)
{
    unsigned int i, p;
    for (i = 0; i < SHAPE_OVERLAY_PLANS; ++i) {
        ShapeOverlayPlan* plan = &overlay_plans[i];
        if ((plan->count == 0 && !plan->capped) || plan->profile != profile ||
            plan->artwork != artwork || plan->point_count != shape->point_count ||
            plan->triangle_count != shape->triangle_count ||
            !shape_bytes_equal(plan->triangles, shape->triangles,
                shape->triangle_count * sizeof(shape->triangles[0]))) continue;
        for (p = 0; p < shape->point_count; ++p)
            if (!shape_bytes_equal(plan->source[p], &shape->points[p].source_x,
                                    sizeof(plan->source[p]))) break;
        if (p == shape->point_count) return plan;
    }
    return NULL;
}

static void shape_overlay_store(const GrCustomEditShape* shape,
    const GrCustomEditShape* profile,
    const GrCustomShapeRenderArtworkBinding* artwork, int count)
{
    ShapeOverlayPlan* plan = &overlay_plans[0];
    unsigned int i;
    for (i = 0; i < SHAPE_OVERLAY_PLANS; ++i) {
        if (overlay_plans[i].count == 0 && !overlay_plans[i].capped) { plan = &overlay_plans[i]; break; }
        if (overlay_plans[i].recent > plan->recent) plan = &overlay_plans[i];
    }
    /* Publish either a complete ordered overlay or an explicit source-domain
     * cap rejection (count zero). Other partial/invalid results never enter
     * this cache; successful plans retain rank-deficient first ownership. */
    plan->count = 0;
    plan->capped = 0;
    plan->profile = profile;
    plan->artwork = artwork;
    plan->point_count = shape->point_count;
    plan->triangle_count = shape->triangle_count;
    for (i = 0; i < shape->point_count; ++i)
        memcpy(plan->source[i], &shape->points[i].source_x, sizeof(plan->source[i]));
    memcpy(plan->triangles, shape->triangles,
        shape->triangle_count * sizeof(shape->triangles[0]));
    for (i = 0; i < count; ++i) {
        plan->pairs[i].source = cells[i].source_cell;
        plan->pairs[i].profile = cells[i].profile_cell - 1;
    }
    plan->recent = SHAPE_OVERLAY_PLANS;
    plan->capped = count == 0;
    plan->count = count;
    shape_overlay_touch(plan);
    if (count != 0) ++grCustomShapeRenderOverlayPlanBuilds;
    else ++grCustomShapeRenderOverlayCapBuilds;
}

static int shape_overlay_restore(ShapeOverlayPlan* plan,
                                  const GrCustomEditShape* shape)
{
    int i, p, charts = shape_prepare_profile(plan->profile);
    int sources = shape_fill_source_cells(shape, source_cells, SHAPE_BASE_CELLS);
    if (charts == 0 || sources == 0) return 0;
    for (i = 0; i < plan->count; ++i) {
        const ShapeOverlayPair* pair = &plan->pairs[i];
        const ShapeCell* source;
        const f32* q;
        ShapeCell* cell = &cells[i];
        if (pair->source >= sources || pair->profile >= charts) return 0;
        source = &source_cells[pair->source];
        q = profile_cells[pair->profile].affine;
        cell->source_cell = pair->source;
        cell->profile_cell = pair->profile + 1;
        cell->planes = source->planes;
        for (p = 0; p < source->planes; ++p)
            shape_pull_plane(cell->plane[p], source->plane[p], q);
        shape_compose_affine(cell->affine, source->affine, q);
    }
    shape_overlay_touch(plan);
    ++grCustomShapeRenderOverlayPlanHits;
    return plan->count;
}

static int shape_make_profile_cells_timed_body(const GrCustomEditShape* shape,
    const GrCustomEditShape* profile,
    const GrCustomShapeRenderArtworkBinding* artwork)
{
    int count = 0, source_count, charts, i, j, p;
    ShapeOverlayPlan* plan;
    if (shape->point_count < 4 || shape->point_count > GRCES_MAX_POINTS ||
        shape->triangle_count < 2 || shape->triangle_count > GRCES_MAX_TRIANGLES)
        return 0;
    if (cells_count != 0 && cells_profile == profile && cells_artwork == artwork &&
        grCustomEditShapeEqual(&cells_shape, shape)) {
        grCustomShapeRenderCellsHits++;
        return cells_count;
    }
    cells_context = NULL;
    /* The overlay and its source-cell ownership depend only on source topology.
     * A drag updates bounded affine coefficients without rebuilding/clipping
     * the chart, changing cell IDs, or touching any source vertex metadata. */
    if (profile != NULL && cells_count != 0 && cells_profile == profile && cells_artwork == artwork &&
        shape_topology_equal(&cells_shape, shape)) {
        grCustomShapeRenderCellsRetargets++;
        retarget_warp_valid = false;
        if (cells_using_profile) {
            if (!shape_fill_source_cells(shape, source_cells, SHAPE_BASE_CELLS)) return 0;
            for (i = 0; i < cells_count; ++i)
                shape_compose_affine(cells[i].affine,
                    source_cells[cells[i].source_cell].affine,
                    profile_cells[cells[i].profile_cell - 1].affine);
        } else {
            cells_count = shape_fill_source_cells(shape, cells, SHAPE_MAX_CELLS);
        }
        cells_shape = *shape;
        return cells_count;
    }
    shape_cell_grid_valid = false;
    cells_count = 0;
    cells_using_profile = false;
    retarget_warp_valid = false;
    if (profile != NULL && (plan = shape_overlay_find(shape, profile, artwork)) != NULL) {
        if (plan->capped) {
            shape_overlay_touch(plan);
            ++grCustomShapeRenderOverlayCapHits;
            goto fallback;
        }
        count = shape_overlay_restore(plan, shape);
        if (count != 0) {
            cells_using_profile = true;
            goto ready;
        }
        plan->count = 0;
    }
    grCustomShapeRenderCellsColdBuilds++;
    if (profile != NULL) grCustomShapeRenderCellsColdProfileBuilds++;
    if (profile == NULL) {
        count = shape_fill_source_cells(shape, cells, SHAPE_MAX_CELLS);
    } else {
        if (artwork != NULL && (!shape_artwork_valid(artwork) ||
            artwork->profile != profile)) goto fallback;
        charts = shape_prepare_profile(profile);
        source_count = shape_fill_source_cells(shape, source_cells, SHAPE_BASE_CELLS);
        if (charts == 0 || source_count == 0) goto fallback;
        for (i = 0; i < charts; ++i) {
            const f32* q = profile_cells[i].affine;
            for (j = 0; j < source_count; ++j) {
                const ShapeCell* source = &source_cells[j];
                ShapeCell candidate;
                double witness[2];
                candidate.profile_cell = i + 1;
                candidate.planes = source->planes;
                candidate.source_cell = j;
                for (p = 0; p < source->planes; ++p)
                    shape_pull_plane(candidate.plane[p], source->plane[p], q);
                if (!shape_cell_witness(&candidate, witness)) continue;
                /* An entire region can land exactly on a cage edge or vertex.
                 * Use the first source-cell owner once, including transparent
                 * faces. Evaluate pulled planes to keep collapsed edges exact. */
                if (shape_profile_owner(q, witness, source_count) != j) continue;
                if (!shape_artwork_cell(&candidate, artwork)) continue;
                if (count == SHAPE_MAX_CELLS) {
                    /* Only this explicit source-domain overflow is reusable
                     * across target edits. Invalid geometry never publishes a
                     * rejection certificate. Keep the current target fallback. */
                    shape_overlay_store(shape, profile, artwork, 0);
                    goto fallback;
                }
                shape_compose_affine(candidate.affine, source->affine, q);
                cells[count++] = candidate;
            }
        }
        if (count == 0) goto fallback;
        cells_using_profile = true;
        shape_overlay_store(shape, profile, artwork, count);
    }
ready:
    cells_shape = *shape;
    cells_profile = profile;
    cells_artwork = artwork;
    cells_count = count;
    return count;
fallback:
    /* Optional artwork binding must never remove visible geometry or suppress
     * the authored cage. Retain the existing deformation if a chart is invalid
     * or the bounded overlay cannot fit; the counter makes this measurable. */
    ++grCustomShapeRenderProfileFallbacks;
    count = shape_fill_source_cells(shape, cells, SHAPE_MAX_CELLS);
    cells_shape = *shape;
    cells_profile = profile;
    cells_artwork = artwork;
    cells_count = count;
    return count;
}

static int shape_make_artwork_cells(const GrCustomEditShape* shape,
    const GrCustomEditShape* profile,
    const GrCustomShapeRenderArtworkBinding* artwork)
{
    int result;
    u32 started = OSGetTick();
    grCustomShapeRenderCellsCalls++;
    result = shape_make_profile_cells_timed_body(shape, profile, artwork);
    grCustomShapeRenderCellsTicks += OSGetTick() - started;
    return result;
}

static int shape_make_profile_cells(const GrCustomEditShape* shape,
    const GrCustomEditShape* profile)
{
    return shape_make_artwork_cells(shape, profile, NULL);
}

static int shape_make_cells(const GrCustomEditShape* shape)
{
    return shape_make_profile_cells(shape, NULL);
}

static bool shape_artwork_safe(const GrCustomEditShape* shape,
    const GrCustomEditShape* profile,
    const GrCustomShapeRenderArtworkBinding* artwork)
{
    int i, count;
    ShapeOverlayPlan* plan;
    /* An exact source-domain cap certificate cannot become safe by changing
     * targets. Refuse without disturbing the active draw's default cells. */
    if (profile != NULL && shape != NULL &&
        shape->point_count >= 4 && shape->point_count <= GRCES_MAX_POINTS &&
        shape->triangle_count >= 2 && shape->triangle_count <= GRCES_MAX_TRIANGLES &&
        (plan = shape_overlay_find(shape, profile, artwork)) != NULL && plan->capped) {
        shape_overlay_touch(plan);
        ++grCustomShapeRenderOverlayCapHits;
        ++grCustomShapeRenderProfileFallbacks;
        return false;
    }
    if (!grCustomEditShapeValidate(shape)) return false;
    if (profile == NULL) return true;
    count = shape_make_artwork_cells(shape, profile, artwork);
    if (count == 0 || !cells_using_profile) return false;
    for (i = 0; i < count; ++i) {
        const f32* a = cells[i].affine;
        f32 determinant = a[0] * a[4] - a[1] * a[3];
        if (!(determinant > GRCES_MIN_AREA &&
              determinant <= 3.402823466E38F)) return false;
    }
    return true;
}

bool grCustomShapeRenderProfileSafe(const GrCustomEditShape* shape,
    const GrCustomEditShape* profile)
{
    return shape_artwork_safe(shape, profile, NULL);
}

bool grCustomShapeRenderArtworkBindingSafe(const GrCustomEditShape* shape,
    const GrCustomShapeRenderArtworkBinding* binding)
{
    return shape_artwork_valid(binding) &&
        shape_artwork_safe(shape, binding->profile, binding);
}

static int shape_context_cells(const ShapeContext* context)
{
    int result;
    uintptr_t offset;
    if (context == cells_context) {
        ++grCustomShapeRenderCellsCalls;
        ++grCustomShapeRenderCellsHits;
        ++grCustomShapeRenderContextCellsHits;
        return cells_count;
    }
    result = context->profile == NULL ? shape_make_cells(&context->shape) :
        shape_make_artwork_cells(&context->shape, context->profile, context->artwork);
    offset = (uintptr_t) context - (uintptr_t) contexts;
    if (result != 0 && offset % sizeof(ShapeContext) == 0 &&
        offset / sizeof(ShapeContext) < context_count)
        cells_context = context;
    return result;
}

static void shape_lerp(ShapeVertex* out, const ShapeVertex* a,
                       const ShapeVertex* b, f32 t, const ShapeFormat* format)
{
    unsigned int i, j;
    for (i = 0; i < 3; ++i) out->p[i] = a->p[i] + t * (b->p[i] - a->p[i]);
    /* Cache identity serializes only this format's emitted attributes. Omitted
     * fields are neither read by later clips nor included in record keys. */
    for (i = 0; i < format->normal_count; ++i)
        out->normal[i] = a->normal[i] + t * (b->normal[i] - a->normal[i]);
    for (i = 0; i < 2; ++i) if (format->color_mask & (1 << i))
        for (j = 0; j < 4; ++j)
            out->color[i][j] = a->color[i][j] + t * (b->color[i][j] - a->color[i][j]);
    for (i = 0; i < 8; ++i) {
        if (format->uv_mask & (1 << i)) for (j = 0; j < 2; ++j)
            out->uv[i][j] = a->uv[i][j] + t * (b->uv[i][j] - a->uv[i][j]);
        if (format->tex_matrix_mask & (1 << i)) out->tex_matrix[i] = a->tex_matrix[i];
    }
}

static int shape_clip(const ShapeVertex* input, int count, ShapeVertex* output,
                       const f32 plane[3], const ShapeFormat* format)
{
    int i, n = 0;
    bool contained = true;
    f32 distances[SHAPE_MAX_CLIPPED];
    const ShapeVertex* previous = &input[count - 1];
    f32 previous_d;
    for (i = 0; i < count; ++i) {
        distances[i] = plane[0] * input[i].p[0] + plane[1] * input[i].p[1] + plane[2];
        if (!(distances[i] >= 0)) contained = false;
    }
    /* A no-op plane keeps the current polygon and buffer identity. */
    if (contained) return -2;
    previous_d = distances[count - 1];
    for (i = 0; i < count; ++i) {
        const ShapeVertex* current = &input[i];
        f32 d = distances[i];
        if ((d >= 0) != (previous_d >= 0)) {
            if (n >= SHAPE_MAX_CLIPPED) return -1;
            shape_lerp(&output[n++], previous, current, previous_d / (previous_d - d), format);
        }
        if (d >= 0) {
            if (n >= SHAPE_MAX_CLIPPED) return -1;
            output[n++] = *current;
        }
        previous = current;
        previous_d = d;
    }
    return n;
}

/* Return the next set bit without scanning every rejected cell. Binary
 * steps are portable to the console compiler and preserve ascending IDs. */
static int shape_grid_next(const u32* candidates, int first, int count)
{
    unsigned int word = first >> 5, bit = first & 31, offset;
    u32 bits;
    if (first >= count) return count;
    bits = candidates[word] & (~0U << bit);
    while (bits == 0) {
        ++word;
        if (word * 32 >= count) return count;
        bits = candidates[word];
    }
    offset = 0;
    if ((bits & 0xFFFFU) == 0) { offset += 16; bits >>= 16; }
    if ((bits & 0xFFU) == 0) { offset += 8; bits >>= 8; }
    if ((bits & 0xFU) == 0) { offset += 4; bits >>= 4; }
    if ((bits & 3U) == 0) { offset += 2; bits >>= 2; }
    if ((bits & 1U) == 0) ++offset;
    return word * 32 + offset < count ? word * 32 + offset : count;
}

/* A face whose XY projection is a line can lie exactly on a cage boundary
 * while retaining real area in Z. Only one adjacent cell owns that face;
 * otherwise transparent side walls would be drawn twice. */
static int shape_cell_owner(f32 x, f32 y, int count)
{
    int i, p, profile_group = -1;
    bool profile_outside = false;
    ShapeTriangleBounds bounds;
    const u32* candidates;
    bounds.min_x = bounds.max_x = x; bounds.min_y = bounds.max_y = y;
    bounds.finite = x >= -3.402823466E38F && x <= 3.402823466E38F &&
        y >= -3.402823466E38F && y <= 3.402823466E38F;
    candidates = shape_grid_candidates(&bounds, count);
    if (candidates != NULL) ++grCustomShapeRenderGridPoints;
    for (i = 0; i < count; ++i) {
        int inside = 1;
        if (candidates != NULL) {
            i = shape_grid_next(candidates, i, count);
            if (i == count) break;
        }
        if (cells[i].profile_cell != profile_group) {
            profile_group = cells[i].profile_cell;
            profile_outside = false;
            if (profile_group != 0) {
                const ShapeCell* profile = &profile_cells[profile_group - 1];
                for (p = 0; p < profile->planes; ++p) {
                    const f32* plane = profile->plane[p];
                    if (plane[0] * x + plane[1] * y + plane[2] < 0) {
                        profile_outside = true;
                        break;
                    }
                }
            }
        }
        if (profile_outside) continue;
        /* The shared profile planes have already accepted this point. */
        for (p = 0; p < cells[i].planes; ++p) {
            const f32* plane = cells[i].plane[p];
            /* Ownership must use the same half-plane rule as clipping. A
             * tolerance here can give a nearby face to a cell that rejected
             * it, leaving camera-dependent holes in flat scenery. */
            if (plane[0] * x + plane[1] * y + plane[2] < 0) {
                inside = 0; break;
            }
        }
        if (inside) return i;
    }
    return -1;
}
/* END PORTABLE GEOMETRY */

static u16 shape_u16(const u8* p) { return (u16) ((p[0] << 8) | p[1]); }
static u32 shape_u32(const u8* p)
{
    return ((u32) p[0] << 24) | ((u32) p[1] << 16) | ((u32) p[2] << 8) | p[3];
}

static int shape_scalar_size(GXCompType type)
{
    if (type == GX_U8 || type == GX_S8) return 1;
    if (type == GX_U16 || type == GX_S16) return 2;
    if (type == GX_F32) return 4;
    return 0;
}

static f32 shape_scalar(const u8* p, GXCompType type, int fraction)
{
    f32 value;
    u32 bits;
    if (type == GX_F32) {
        bits = shape_u32(p); memcpy(&value, &bits, sizeof(value)); return value;
    }
    if (type == GX_U8) value = p[0];
    else if (type == GX_S8) value = (s8) p[0];
    else if (type == GX_U16) value = shape_u16(p);
    else value = (s16) shape_u16(p);
    return value / (f32) (1U << fraction);
}

static int shape_attribute_size(const HSD_VtxDescList* d)
{
    int count;
    if (d->attr_type == GX_INDEX8) return d->comp_cnt == GX_NRM_NBT3 &&
        (d->attr == GX_VA_NRM || d->attr == GX_VA_NBT) ? 3 : 1;
    if (d->attr_type == GX_INDEX16) return d->comp_cnt == GX_NRM_NBT3 &&
        (d->attr == GX_VA_NRM || d->attr == GX_VA_NBT) ? 6 : 2;
    if (d->attr_type != GX_DIRECT) return 0;
    if (d->attr <= GX_VA_TEX7MTXIDX) return 1;
    if (d->attr == GX_VA_CLR0 || d->attr == GX_VA_CLR1) {
        if (d->comp_type == GX_RGB565 || d->comp_type == GX_RGBA4) return 2;
        if (d->comp_type == GX_RGB8 || d->comp_type == GX_RGBA6) return 3;
        if (d->comp_type == GX_RGBX8 || d->comp_type == GX_RGBA8) return 4;
        return 0;
    }
    if (d->attr == GX_VA_POS) count = d->comp_cnt == GX_POS_XY ? 2 : 3;
    else if (d->attr == GX_VA_NRM || d->attr == GX_VA_NBT)
        count = d->comp_cnt == GX_NRM_XYZ ? 3 : 9;
    else if (d->attr >= GX_VA_TEX0 && d->attr <= GX_VA_TEX7)
        count = d->comp_cnt == GX_TEX_S ? 1 : 2;
    else return 0;
    return count * shape_scalar_size(d->comp_type);
}

static bool shape_format(HSD_PObj* pobj, ShapeFormat* format)
{
    unsigned int i;
    memset(format, 0, sizeof(*format));
    if (pobj == NULL || pobj->verts == NULL || pobj->display == NULL) return false;
    for (i = 0; i < 27; ++i) {
        HSD_VtxDescList* d = &pobj->verts[i];
        int size;
        if (d->attr == GX_VA_NULL) return format->attributes[GX_VA_POS] != NULL;
        if ((unsigned int) d->attr >= 27 || format->attributes[d->attr] != NULL ||
            d->frac >= 31) return false;
        if (d->attr <= GX_VA_TEX7MTXIDX && d->attr_type != GX_DIRECT) return false;
        if (d->attr == GX_VA_POS && d->comp_cnt != GX_POS_XY && d->comp_cnt != GX_POS_XYZ) return false;
        if ((d->attr == GX_VA_NRM || d->attr == GX_VA_NBT) &&
            d->comp_cnt != GX_NRM_XYZ && d->comp_cnt != GX_NRM_NBT && d->comp_cnt != GX_NRM_NBT3) return false;
        size = shape_attribute_size(d);
        if (size == 0 || (d->attr_type != GX_DIRECT && d->vertex == 0)) return false;
        format->attributes[d->attr] = d;
        format->stride += size;
        if (d->attr == GX_VA_NRM || d->attr == GX_VA_NBT)
            format->normal_count = d->comp_cnt == GX_NRM_XYZ ? 3 : 9;
        if (d->attr == GX_VA_CLR0 || d->attr == GX_VA_CLR1)
            format->color_mask |= 1 << (d->attr - GX_VA_CLR0);
        if (d->attr >= GX_VA_TEX0 && d->attr <= GX_VA_TEX7)
            format->uv_mask |= 1 << (d->attr - GX_VA_TEX0);
        if (d->attr >= GX_VA_TEX0MTXIDX && d->attr <= GX_VA_TEX7MTXIDX)
            format->tex_matrix_mask |= 1 << (d->attr - GX_VA_TEX0MTXIDX);
    }
    return false;
}

bool grCustomShapeRenderCanDraw(HSD_PObj* pobj)
{
    ShapeFormat format;
    const u8* p;
    const u8* end;
    if (!shape_format(pobj, &format)) return false;
    if (pobj_type(pobj) != POBJ_SKIN && pobj_type(pobj) != POBJ_ENVELOPE &&
        pobj_type(pobj) != POBJ_SHAPEANIM) return false;
    if (pobj_type(pobj) == POBJ_SHAPEANIM &&
        (pobj->u.shape_set == NULL || format.attributes[GX_VA_POS]->attr_type == GX_DIRECT)) return false;
    p = pobj->display; end = p + ((u32) pobj->n_display << 5);
    while (p < end) {
        u32 count, bytes;
        u8 primitive = *p & 0xF8;
        if (*p == 0) { ++p; continue; }
        if (end - p < 3 || (*p & 7) != 0) return false;
        if (primitive != GX_QUADS && primitive != GX_TRIANGLES &&
            primitive != GX_TRIANGLESTRIP && primitive != GX_TRIANGLEFAN)
            return false;
        count = shape_u16(p + 1); bytes = count * format.stride;
        p += 3;
        if ((u32) (end - p) < bytes) return false;
        if ((primitive == GX_QUADS && count % 4 != 0) ||
            (primitive == GX_TRIANGLES && count % 3 != 0)) return false;
        p += bytes;
    }
    return true;
}

static void shape_transform(Mtx m, const f32* input, f32* out, int normal)
{
    f32 v[3];
    unsigned int i;
    for (i = 0; i < 3; ++i) v[i] = m[i][0] * input[0] + m[i][1] * input[1] +
        m[i][2] * input[2] + (normal ? 0 : m[i][3]);
    memcpy(out, v, sizeof(v));
}

static int shape_pose(HSD_PObj* pobj, Mtx view, Mtx position, ShapeContext* context,
                       bool* cacheable)
{
    HSD_JObj* current = HSD_JObjGetCurrent();
    int count = 1;
    bool canonical;
    Mtx m, right_buffer;
    if (current == NULL) return 0;
    if (view == NULL) view = HSD_CObjGetViewingMtxPtrDirect(HSD_CObjGetCurrent());
    /* Cancel the camera algebraically, before floating-point matrix products.
     * Billboard/custom position matrices and instance-remapped views retain
     * the original evaluated pose. Cache reuse separately requires that exact
     * complete pose, source bytes and source topology to match. */
    PSMTXConcat(view, current->mtx, m);
    canonical = pobj_type(pobj) != POBJ_SHAPEANIM &&
        !(current->flags & (JOBJ_BILLBOARD_FIELD | JOBJ_PBILLBOARD)) &&
        memcmp(view, context->view, sizeof(Mtx)) == 0 &&
        memcmp(position, m, sizeof(Mtx)) == 0;
    *cacheable = canonical || (pobj_type(pobj) != POBJ_SHAPEANIM &&
                               HSD_POBJ_METHOD(pobj) == &hsdPObj);
    if (pobj_type(pobj) == POBJ_ENVELOPE) {
        HSD_SList* list;
        MtxPtr right = _HSD_mkEnvelopeModelNodeMtx(current, right_buffer);
        count = 0;
        for (list = pobj->u.envelope_list; list != NULL && count < 10; list = list->next) {
            HSD_Envelope* envelope = list->data;
            Mtx blended, tmp;
            unsigned int r, c;
            if (envelope == NULL) return 0;
            if (envelope->weight >= 1.0F - 0.0000000001F) {
                HSD_JObjSetupMatrix(envelope->jobj);
                if (right != NULL) {
                    if (envelope->jobj->envelopemtx == NULL) return 0;
                    PSMTXConcat(envelope->jobj->mtx, envelope->jobj->envelopemtx, blended);
                } else memcpy(blended, envelope->jobj->mtx, sizeof(Mtx));
            } else {
                memset(blended, 0, sizeof(Mtx));
                for (; envelope != NULL; envelope = envelope->next) {
                    if (envelope->jobj == NULL || envelope->jobj->envelopemtx == NULL) return 0;
                    HSD_JObjSetupMatrix(envelope->jobj);
                    PSMTXConcat(envelope->jobj->mtx, envelope->jobj->envelopemtx, tmp);
                    for (r = 0; r < 3; ++r) for (c = 0; c < 4; ++c)
                        blended[r][c] += tmp[r][c] * envelope->weight;
                }
            }
            if (right != NULL) PSMTXConcat(blended, right, blended);
            if (canonical) PSMTXConcat(context->from_world, blended, pose[count++]);
            else {
                PSMTXConcat(view, blended, m);
                PSMTXConcat(context->from_view, m, pose[count++]);
            }
        }
        if (list != NULL || count == 0) return 0;
    } else {
        if (canonical) PSMTXConcat(context->from_world, current->mtx, pose[0]);
        else PSMTXConcat(context->from_view, position, pose[0]);
        if (pobj_type(pobj) == POBJ_SKIN && pobj->u.jobj != NULL) {
            HSD_JObjSetupMatrix(pobj->u.jobj);
            if (canonical) PSMTXConcat(context->from_world, pobj->u.jobj->mtx, pose[1]);
            else {
                PSMTXConcat(view, pobj->u.jobj->mtx, m);
                PSMTXConcat(context->from_view, m, pose[1]);
            }
            count = 2;
        }
    }
    return count;
}

/* Cached topology already contains these transformed normals. Only source
 * decoding needs inverse-transposes; the live GX normal/reflection matrices
 * are still installed by shape_setup on every draw. */
static bool shape_pose_normals(int count)
{
    int i;
    for (i = 0; i < count; ++i) {
        Mtx inverse;
        unsigned int r, c;
        if (!PSMTXInverse(pose[i], inverse)) return false;
        for (r = 0; r < 3; ++r) {
            for (c = 0; c < 3; ++c) pose_normal[i][r][c] = inverse[c][r];
            pose_normal[i][r][3] = 0;
        }
    }
    return true;
}

static bool shape_values_finite(const f32* values, unsigned int count)
{
    unsigned int i;
    for (i = 0; i < count; ++i)
        if (!(values[i] >= -3.402823466E38F && values[i] <= 3.402823466E38F)) return false;
    return true;
}

/* HSD's inherited-scale compensation divides by the parent's accumulated
 * scale. An authored zero-scale branch can therefore have nonfinite child
 * matrices even though its rigid geometry has no area. Recognize only that
 * proven empty branch after an ordinary draw has failed; arbitrary invalid
 * source/camera transforms must still fail. No cache or source state changes.
 */
static bool shape_source_collapsed(HSD_PObj* pobj, Mtx view, Mtx position,
                                   const ShapeContext* context, int matrices)
{
    HSD_JObj* joint = HSD_JObjGetCurrent();
    unsigned int depth, r, c;
    if (pobj == NULL || HSD_POBJ_METHOD(pobj) != &hsdPObj ||
        pobj_type(pobj) != POBJ_SKIN || pobj->u.jobj != NULL ||
        matrices != 1 || joint == NULL || position == NULL ||
        shape_values_finite((const f32*) pose[0], 12) ||
        shape_values_finite((const f32*) position, 12) ||
        shape_values_finite((const f32*) joint->mtx, 12)) return false;
    if (view == NULL) view = HSD_CObjGetViewingMtxPtrDirect(HSD_CObjGetCurrent());
    if (view == NULL || !shape_values_finite((const f32*) view, 12) ||
        !shape_values_finite((const f32*) context->view, 12) ||
        !shape_values_finite((const f32*) context->to_view, 12) ||
        !shape_values_finite((const f32*) context->from_view, 12) ||
        !shape_values_finite((const f32*) context->world, 12) ||
        !shape_values_finite((const f32*) context->from_world, 12)) return false;
    for (depth = 0; joint != NULL && depth < 64; ++depth, joint = joint->parent) {
        if (HSD_JOBJ_METHOD(joint) != &hsdJObj ||
            (joint->flags & (JOBJ_USER_DEF_MTX | JOBJ_MTX_INDEP_PARENT |
                             JOBJ_MTX_INDEP_SRT | JOBJ_INSTANCE | JOBJ_JOINT)) ||
            joint->robj != NULL || (joint->aobj != NULL && joint->aobj->hsd_obj != NULL) ||
            !shape_values_finite(&joint->rotate.x, 4) ||
            !shape_values_finite(&joint->scale.x, 3) ||
            !shape_values_finite(&joint->translate.x, 3)) return false;
        if (joint->scale.x != 0 || joint->scale.y != 0 || joint->scale.z != 0 ||
            !shape_values_finite((const f32*) joint->mtx, 12)) continue;
        for (r = 0; r < 3; ++r) for (c = 0; c < 3; ++c)
            if (joint->mtx[r][c] != 0) return false;
        return true;
    }
    return false;
}

static const u8* shape_attribute_data(const HSD_VtxDescList* d, const u8* record,
                                      unsigned int* index)
{
    *index = 0;
    if (d->attr_type == GX_DIRECT) return record;
    *index = d->attr_type == GX_INDEX16 ? shape_u16(record) : record[0];
    return GR_CUSTOM_DP(u8, d->vertex) + *index * d->stride;
}

static void shape_values(const HSD_VtxDescList* d, const u8* data, f32* values,
                          int count, int normal)
{
    int i, size = shape_scalar_size(d->comp_type);
    int fraction = d->frac;
    if (normal && d->comp_type == GX_S8) fraction = 6;
    if (normal && d->comp_type == GX_S16) fraction = 14;
    for (i = 0; i < count; ++i)
        values[i] = shape_scalar(data + i * size, d->comp_type, fraction);
}

static bool shape_morph_sample(HSD_ShapeSet* set, int shape, unsigned int index,
                               int normal, f32* output, int count)
{
    HSD_VtxDescList* d = normal ? set->normal_desc : set->vertex_desc;
    GR_CUSTOM_PTR_TABLE(u8) list = normal ? set->normal_idx_list : set->vertex_idx_list;
    const u8* indices;
    unsigned int source_index;
    int limit = normal ? set->nb_normal_index : set->nb_vertex_index;
    if (d == NULL || list == NULL || (int) index >= limit || d->vertex == 0) return false;
    indices = GR_CUSTOM_PTR_AT(u8, list, shape);
    if (indices == NULL) return false;
    source_index = d->attr_type == GX_INDEX16 ? shape_u16(indices + index * 2) : indices[index];
    /* Morph descriptors use their authored frac, including normals, exactly
     * as HSD's get_shape_* routines do. */
    shape_values(d, GR_CUSTOM_DP(u8, d->vertex) + source_index * d->stride, output, count, 0);
    return true;
}

static bool shape_morph(HSD_ShapeSet* set, unsigned int index, int normal,
                        f32* output, int count)
{
    int i, j, first, second;
    f32 blend, a[9], b[9];
    if (set == NULL || set->nb_shape == 0) return false;
    if (set->flags & SHAPESET_AVERAGE) {
        first = (int) set->blend.bl;
        if (first < 0) first = 0;
        if (first >= set->nb_shape) first = set->nb_shape - 1;
        second = first + 1 < set->nb_shape ? first + 1 : first;
        blend = set->blend.bl - first;
        if (blend < 0) blend = 0; if (blend > 1) blend = 1;
        if (!shape_morph_sample(set, first, index, normal, a, count) ||
            !shape_morph_sample(set, second, index, normal, b, count)) return false;
        for (i = 0; i < count; ++i) output[i] = a[i] + blend * (b[i] - a[i]);
    } else {
        if (set->blend.bp == NULL || !shape_morph_sample(set, 0, index, normal, output, count)) return false;
        for (j = 0; j < set->nb_shape; ++j) {
            blend = set->blend.bp[j]; if (blend < 0) blend = 0;
            if (!shape_morph_sample(set, j + 1, index, normal, a, count)) return false;
            for (i = 0; i < count; ++i) output[i] += a[i] * blend;
        }
    }
    return true;
}

static void shape_color(const HSD_VtxDescList* d, const u8* data, f32* out)
{
    u32 value;
    out[3] = 255;
    switch (d->comp_type) {
    case GX_RGB565:
        value = shape_u16(data);
        out[0] = ((value >> 11) & 31) * (255.0F / 31);
        out[1] = ((value >> 5) & 63) * (255.0F / 63);
        out[2] = (value & 31) * (255.0F / 31); break;
    case GX_RGBA4:
        value = shape_u16(data);
        out[0] = ((value >> 12) & 15) * 17; out[1] = ((value >> 8) & 15) * 17;
        out[2] = ((value >> 4) & 15) * 17; out[3] = (value & 15) * 17; break;
    case GX_RGBA6:
        value = ((u32) data[0] << 16) | ((u32) data[1] << 8) | data[2];
        out[0] = ((value >> 18) & 63) * (255.0F / 63);
        out[1] = ((value >> 12) & 63) * (255.0F / 63);
        out[2] = ((value >> 6) & 63) * (255.0F / 63);
        out[3] = (value & 63) * (255.0F / 63); break;
    default:
        out[0] = data[0]; out[1] = data[1]; out[2] = data[2];
        if (d->comp_type == GX_RGBA8) out[3] = data[3]; break;
    }
}

static bool shape_vertex(HSD_PObj* pobj, const ShapeFormat* format,
                          const u8* record, int matrices, ShapeContext* context,
                          ShapeVertex* vertex)
{
    int i, matrix = 0;
    grCustomShapeRenderDecodedVertices++;
    memset(vertex, 0, sizeof(*vertex));
    for (i = 0; pobj->verts[i].attr != GX_VA_NULL; ++i) {
        HSD_VtxDescList* d = &pobj->verts[i];
        unsigned int index;
        const u8* data = shape_attribute_data(d, record, &index);
        if (d->attr == GX_VA_PNMTXIDX) {
            if (data[0] % 3 != 0) return false;
            matrix = data[0] / 3;
        } else if (d->attr >= GX_VA_TEX0MTXIDX && d->attr <= GX_VA_TEX7MTXIDX) {
            vertex->tex_matrix[d->attr - GX_VA_TEX0MTXIDX] = data[0];
        } else if (d->attr == GX_VA_POS) {
            if (pobj_type(pobj) == POBJ_SHAPEANIM) {
                if (!shape_morph(pobj->u.shape_set, index, 0, vertex->p, 3)) return false;
            } else shape_values(d, data, vertex->p, d->comp_cnt == GX_POS_XY ? 2 : 3, 0);
        } else if (d->attr == GX_VA_NRM || d->attr == GX_VA_NBT) {
            if (pobj_type(pobj) == POBJ_SHAPEANIM) {
                if (!shape_morph(pobj->u.shape_set, index, 1, vertex->normal, format->normal_count)) return false;
            } else if (d->comp_cnt == GX_NRM_NBT3 && d->attr_type != GX_DIRECT) {
                int n, size = d->attr_type == GX_INDEX16 ? 2 : 1;
                for (n = 0; n < 3; ++n) {
                    data = shape_attribute_data(d, record + n * size, &index);
                    shape_values(d, data, &vertex->normal[n * 3], 3, 1);
                }
            } else shape_values(d, data, vertex->normal, format->normal_count, 1);
        } else if (d->attr == GX_VA_CLR0 || d->attr == GX_VA_CLR1)
            shape_color(d, data, vertex->color[d->attr - GX_VA_CLR0]);
        else if (d->attr >= GX_VA_TEX0 && d->attr <= GX_VA_TEX7)
            shape_values(d, data, vertex->uv[d->attr - GX_VA_TEX0], d->comp_cnt == GX_TEX_S ? 1 : 2, 0);
        record += shape_attribute_size(d);
    }
    if (matrix >= matrices) return false;
    shape_transform(pose[matrix], vertex->p, vertex->p, 0);
    for (i = 0; i < format->normal_count; i += 3)
        shape_transform(pose_normal[matrix], &vertex->normal[i], &vertex->normal[i], 1);
    vertex->p[0] = (vertex->p[0] - context->bounds[0]) / (context->bounds[2] - context->bounds[0]);
    vertex->p[1] = (vertex->p[1] - context->bounds[1]) / (context->bounds[3] - context->bounds[1]);
    for (i = 0; i < 3; ++i)
        if (!(vertex->p[i] >= -3.402823466E38F && vertex->p[i] <= 3.402823466E38F)) return false;
    return true;
}

/* Raw source positions differ from CPU-warped positions before texgen and
 * lighting. Admit only stock, unlit, explicit-UV materials, including HSD's
 * temporary shadow/toon additions which are unlinked before the PObj draw. */
static bool shape_gpu_affine_material_safe(const ShapeFormat* format, u32 mode)
{
    HSD_MObj* material = HSD_MObjGetCurrent();
    HSD_TObj* texture;
    u32 flags;
    if (material == NULL || HSD_MOBJ_METHOD(material) != &hsdMObj ||
        (mode & 0x04000000U) || (format->normal_count != 0 && format->normal_count != 3) ||
        format->tex_matrix_mask != 0) return false;
    flags = material->rendermode;
    if (!format->normal_count && (flags & (RENDER_DIFFUSE | RENDER_SPECULAR))) return false;
    if ((flags & RENDER_SHADOW) && tobj_shadows != NULL) return false;
    if ((flags & RENDER_TOON) && tobj_toon != NULL && tobj_toon->imagedesc != NULL) return false;
    for (texture = material->tobj; texture != NULL; texture = texture->next) {
        if (HSD_TOBJ_METHOD(texture) != &hsdTObj ||
            tobj_coord(texture) != TEX_COORD_UV || tobj_bump(texture) ||
            texture->src < GX_TG_TEX0 || texture->src > GX_TG_TEX7) return false;
        if (!(format->uv_mask & (1U << (texture->src - GX_TG_TEX0)))) return false;
    }
    return true;
}

static void shape_setup(ShapeContext* context, ShapeFormat* format,
                        HSD_PObj* pobj, Mtx view, Mtx position, u32 mode)
{
    unsigned int i;
    Mtx n;
    /* Preserve original material-driven normal/reflection setup, then collapse
     * CPU-evaluated geometry to one component matrix. */
    HSD_POBJ_METHOD(pobj)->setup_mtx(pobj, view, position, mode);
    format->affine_packet = HSD_POBJ_METHOD(pobj) == &hsdPObj &&
        shape_gpu_affine_material_safe(format, mode);
    HSD_ClearVtxDesc();
    GXSetCurrentMtx(GX_PNMTX0);
    GXLoadPosMtxImm(context->to_view, GX_PNMTX0);
    HSD_MtxInverseTranspose(context->to_view, n);
    GXLoadNrmMtxImm(n, GX_PNMTX0);
    if (_HSD_TObjGetCurrentByType(NULL, TEX_COORD_REFLECTION) ||
        _HSD_TObjGetCurrentByType(NULL, TEX_COORD_HILIGHT))
    {
        unsigned int mapping;
        /* CPU skinning has collapsed positions/normals to matrix zero. Only
         * reflection/hilight selectors follow that collapse; matrix nine is
         * also used by bump UVs and must retain the material's own transform. */
        GXLoadTexMtxImm(n, GX_TEXMTX0, GX_MTX3x4);
        for (mapping = TEX_COORD_REFLECTION; mapping <= TEX_COORD_HILIGHT; ++mapping) {
            HSD_TObj* texture = NULL;
            while ((texture = _HSD_TObjGetCurrentByType(texture, mapping)) != NULL) {
                if ((unsigned int) texture->coord < 8) {
                    format->reflected_matrix_mask |= 1 << texture->coord;
                }
            }
        }
    }
    for (i = 0; i < 8; ++i) if (format->tex_matrix_mask & (1 << i))
        GXSetVtxDesc(GX_VA_TEX0MTXIDX + i, GX_DIRECT);
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    if (format->normal_count) {
        GXSetVtxDesc(format->normal_count == 9 ? GX_VA_NBT : GX_VA_NRM, GX_DIRECT);
        GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_NRM,
                        format->normal_count == 3 ? GX_NRM_XYZ : GX_NRM_NBT, GX_F32, 0);
    }
    for (i = 0; i < 2; ++i) if (format->color_mask & (1 << i)) {
        GXSetVtxDesc(GX_VA_CLR0 + i, GX_DIRECT);
        GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0 + i, GX_CLR_RGBA, GX_RGBA8, 0);
    }
    for (i = 0; i < 8; ++i) if (format->uv_mask & (1 << i)) {
        GXSetVtxDesc(GX_VA_TEX0 + i, GX_DIRECT);
        GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0 + i, GX_TEX_ST, GX_F32, 0);
    }
    i = pobj->flags & (POBJ_CULLFRONT | POBJ_CULLBACK);
    if (i == 0) HSD_StateSetCullMode(GX_CULL_NONE);
    else HSD_StateSetCullMode(i == POBJ_CULLFRONT ? GX_CULL_FRONT : GX_CULL_BACK);
}

/* Both private topology and GX packets use big-endian bytes. Union conversion
 * avoids a library memcpy per scalar on MWCC; byte stores support unaligned
 * topology and packets whose texture selectors offset their float attributes. */
static void shape_write_float(u8* output, f32 value)
{
    union { f32 value; u32 bits; } scalar;
    u32 bits;
    scalar.value = value;
    /* The byte destination may alias the union's stack storage to MWCC.
     * Detach the integer first so stores cannot force four reloads. */
    bits = scalar.bits;
    output[0] = bits >> 24;
    output[1] = bits >> 16;
    output[2] = bits >> 8;
    output[3] = bits;
}

/* Only called for word-aligned packet attributes. Keep host-side FIFO tests
 * byte-exact on little-endian machines while Gekko uses a direct float store. */
static void shape_write_aligned_float(u8* output, f32 value)
{
#if defined(__PPCGEKKO__) || \
    (defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
    *(f32*) output = value;
#else
    shape_write_float(output, value);
#endif
}

static void shape_fifo_float(f32 value)
{
    u8* output = shape_output;
    shape_write_float(output, value);
    shape_output = output + 4;
}

static void shape_source_packet(const ShapeVertex* vertex, const ShapeCell* cell,
                                 const ShapeFormat* format)
{
    unsigned int i;
    u16 index = cell - cells;
    shape_output[0] = index >> 8; shape_output[1] = index; shape_output += 2;
    for (i = 0; i < 8; ++i) if (format->tex_matrix_mask & (1 << i))
        *shape_output++ = vertex->tex_matrix[i];
    for (i = 0; i < 3; ++i) shape_fifo_float(vertex->p[i]);
    for (i = 0; i < format->normal_count; ++i) shape_fifo_float(vertex->normal[i]);
    /* Clipping is finished: these colors will never interpolate again. Keep
     * the exact final conversion once instead of retaining four floats. */
    for (i = 0; i < 2; ++i) if (format->color_mask & (1 << i)) {
        unsigned int j;
        for (j = 0; j < 4; ++j) *shape_output++ = (u8) (vertex->color[i][j] + 0.5F);
    }
    for (i = 0; i < 8; ++i) if (format->uv_mask & (1 << i)) {
        shape_fifo_float(vertex->uv[i][0]); shape_fifo_float(vertex->uv[i][1]);
    }
}

/* A block preserves the original full-record IDs and emitted order. Optional
 * field dictionaries contain exact byte strings, never quantized attributes.
 * Descriptor offsets make GPU arrays borrow their immutable field directly. */
static u32 shape_dictionary_bits(u32 count)
{
    if (count <= 1) return 0;
    if (count <= 2) return 1;
    if (count <= 4) return 2;
    if (count <= 16) return 4;
    return 8;
}

static u32 shape_dictionary_field(u32 offset, u32 width, u8* values, u8* map)
{
    u32 vertex, unique = 0;
    memset(shape_scratch.topology.hash, 0, sizeof(shape_scratch.topology.hash));
    for (vertex = 0; vertex < shape_topology_unique; ++vertex) {
        const u8* source = shape_scratch.topology.records +
            vertex * shape_topology_stride_bytes + offset;
        u32 hash = 2166136261U, i, slot, previous;
        for (i = 0; i + 4 <= width; i += 4)
            hash = (hash ^ shape_packet_word(source + i)) * 16777619U;
        for (; i < width; ++i) hash = (hash ^ source[i]) * 16777619U;
        hash ^= hash >> 16; hash ^= hash >> 8;
        slot = hash & (SHAPE_TOPOLOGY_HASH_SIZE - 1U);
        for (;;) {
            previous = shape_scratch.topology.hash[slot];
            if (previous == 0) {
                shape_scratch.topology.hash[slot] = vertex + 1;
                map[vertex] = unique++;
                if (values != NULL) {
                    memcpy(values, source, width);
                    values += width;
                }
                break;
            }
            --previous;
            if (shape_bytes_equal(source, shape_scratch.topology.records +
                previous * shape_topology_stride_bytes + offset, width)) {
                map[vertex] = map[previous];
                break;
            }
            slot = (slot + 1) & (SHAPE_TOPOLOGY_HASH_SIZE - 1U);
        }
    }
    return unique;
}

static void shape_topology_flush(void)
{
    u32 records, bytes, indices, dictionary, field, offset = 0;
    u8 counts[SHAPE_DICTIONARY_FIELDS], map[SHAPE_TOPOLOGY_UNIQUE_LIMIT];
    u8* output = NULL;
    bool compressed;
    if (shape_topology_count == 0) return;
    records = shape_topology_unique * shape_topology_stride_bytes;
    indices = (shape_topology_count + 1U) & ~1U;
    bytes = (4 + indices + records + 1U) & ~1U;
    dictionary = 8 + indices + 4 * shape_topology_fields;
    for (field = 0; field < shape_topology_fields; ++field) {
        u32 width = shape_topology_widths[field];
        counts[field] = shape_dictionary_field(offset, width, NULL, map);
        dictionary += counts[field] * width +
            ((shape_topology_unique * shape_dictionary_bits(counts[field]) + 7U) >> 3);
        offset += width;
    }
    dictionary = (dictionary + 1U) & ~1U;
    compressed = shape_topology_fields != 0 && offset == shape_topology_stride_bytes && dictionary < bytes;
    if (compressed) bytes = dictionary;
    if (shape_topology_bytes > SHAPE_CACHE_LIMIT - bytes)
        shape_topology_bytes = SHAPE_CACHE_LIMIT + 1U;
    else shape_topology_bytes += bytes;
    if (shape_output_mode == SHAPE_OUTPUT_INDEX_TOPOLOGY) output = shape_output;
    else if (shape_output_mode == SHAPE_OUTPUT_INDEX_COUNT &&
             shape_stage.data != NULL && !shape_stage.overflow) {
        if (bytes > grCustomShapeRenderStageBytes - shape_stage.used) {
            shape_stage.overflow = true;
            ++grCustomShapeRenderStageOverflows;
        } else output = shape_stage.data + shape_stage.used;
    }
    if (output != NULL) {
        u8* block = output;
        *output++ = shape_topology_count >> 8;
        *output++ = shape_topology_count;
        *output++ = shape_topology_unique;
        *output++ = compressed ? shape_topology_fields : 0;
        memmove(output, shape_scratch.topology.indices, shape_topology_count);
        output += shape_topology_count;
        if (indices != shape_topology_count) *output++ = 0;
        if (compressed) {
            u8* descriptors;
            output[0] = bytes >> 8; output[1] = bytes;
            output[2] = output[3] = 0;
            descriptors = output + 4;
            output = descriptors + 4 * shape_topology_fields;
            offset = 0;
            for (field = 0; field < shape_topology_fields; ++field) {
                u32 width = shape_topology_widths[field], bits = shape_dictionary_bits(counts[field]);
                u32 map_bytes = (shape_topology_unique * bits + 7U) >> 3, i;
                descriptors[0] = width; descriptors[1] = counts[field];
                descriptors[2] = (output - block) >> 8; descriptors[3] = output - block;
                descriptors += 4;
                shape_dictionary_field(offset, width, output, map);
                output += counts[field] * width;
                memset(output, 0, map_bytes);
                if (bits) for (i = 0; i < shape_topology_unique; ++i)
                    output[(i * bits) >> 3] |= map[i] << (8U - bits - ((i * bits) & 7U));
                output += map_bytes;
                offset += width;
            }
        } else {
            memmove(output, shape_scratch.topology.records, records);
            output += records;
        }
        if (output != block + bytes) *output++ = 0;
        if (shape_output_mode == SHAPE_OUTPUT_INDEX_TOPOLOGY) shape_output = output;
        else shape_stage.used += bytes;
    }
    shape_topology_count = shape_topology_unique = 0;
    memset(shape_scratch.topology.hash, 0, sizeof(shape_scratch.topology.hash));
}

static void shape_topology_begin(u32 stride)
{
    u32 limit = sizeof(shape_scratch.topology.records) / stride;
    if (limit > SHAPE_TOPOLOGY_UNIQUE_LIMIT) limit = SHAPE_TOPOLOGY_UNIQUE_LIMIT;
    shape_topology_limit = limit - limit % 3U;
    shape_topology_stride_bytes = stride;
    shape_topology_fields = 0;
    shape_topology_normal_min = 3.402823466E38F;
    shape_topology_normal_max = 0;
    shape_topology_bytes = shape_topology_count = shape_topology_unique = 0;
    memset(shape_scratch.topology.hash, 0, sizeof(shape_scratch.topology.hash));
}

static void shape_topology_emit(const ShapeVertex* vertex, const ShapeCell* cell,
                                const ShapeFormat* format)
{
    /* Word padding permits the SDK's bounded block copy to access its
     * surrounding source word even for the largest 130-byte record. */
    u32 record_words[33];
    u8* record = (u8*) record_words;
    u8* output = shape_output;
    u32 hash = 2166136261U, i, slot, index;
    if (format->normal_count == 3) {
        f32 length = vertex->normal[0] * vertex->normal[0] +
            vertex->normal[1] * vertex->normal[1] + vertex->normal[2] * vertex->normal[2];
        if (!(length >= 0.000244140625F && length <= 4096.0F))
            shape_topology_normal_min = -1.0F;
        else if (length < shape_topology_normal_min) shape_topology_normal_min = length;
        if (length > shape_topology_normal_max) shape_topology_normal_max = length;
    }
    if (shape_topology_fields == 0) {
        shape_topology_widths[shape_topology_fields++] = 2;
        for (i = 0; i < 8; ++i) if (format->tex_matrix_mask & (1 << i))
            shape_topology_widths[shape_topology_fields++] = 1;
        shape_topology_widths[shape_topology_fields++] = 12;
        if (format->normal_count) shape_topology_widths[shape_topology_fields++] = 4 * format->normal_count;
        for (i = 0; i < 2; ++i) if (format->color_mask & (1 << i))
            shape_topology_widths[shape_topology_fields++] = 4;
        for (i = 0; i < 8; ++i) if (format->uv_mask & (1 << i))
            shape_topology_widths[shape_topology_fields++] = 8;
    }
    /* Reserve room for all three corners before a triangle starts. A block
     * can contain many duplicate indices while its unique table stays bounded
     * for GX INDEX8, the fixed scratch, and the <=50%-occupied hash table. */
    if (shape_topology_count % 3U == 0 &&
        shape_topology_unique + 3U > shape_topology_limit)
        shape_topology_flush();
    output = shape_output;
    shape_output = record;
    shape_source_packet(vertex, cell, format);
    shape_output = output;
    /* Hash words, but keep full-record equality as the only identity test.
     * Fold high bits into the bucket because float words often end in zeros.
     * Hash collisions never alter first-occurrence record/index ordering. */
    for (i = 0; i + 4 <= shape_topology_stride_bytes; i += 4)
        hash = (hash ^ shape_packet_word(record + i)) * 16777619U;
    for (; i < shape_topology_stride_bytes; ++i)
        hash = (hash ^ record[i]) * 16777619U;
    hash ^= hash >> 16; hash ^= hash >> 8;
    slot = hash & (SHAPE_TOPOLOGY_HASH_SIZE - 1U);
    for (;;) {
        index = shape_scratch.topology.hash[slot];
        if (index == 0) {
            index = shape_topology_unique++;
            memmove(shape_scratch.topology.records + index * shape_topology_stride_bytes,
                    record, shape_topology_stride_bytes);
            shape_scratch.topology.hash[slot] = index + 1;
            break;
        }
        --index;
        if (shape_bytes_equal(shape_scratch.topology.records + index * shape_topology_stride_bytes,
                              record, shape_topology_stride_bytes)) break;
        slot = (slot + 1) & (SHAPE_TOPOLOGY_HASH_SIZE - 1U);
    }
    shape_scratch.topology.indices[shape_topology_count++] = index;
    if (shape_topology_count == SHAPE_TOPOLOGY_BLOCK_VERTICES) shape_topology_flush();
}

static void shape_emit(const ShapeVertex* vertex, const ShapeCell* cell,
                        ShapeContext* context, const ShapeFormat* format)
{
    unsigned int i;
    const f32* a = cell->affine;
    f32 w, h, determinant, x, y;
    ++shape_output_vertices;
    if (shape_output_mode == SHAPE_OUTPUT_COUNT) return;
    if (shape_output_mode == SHAPE_OUTPUT_INDEX_COUNT ||
        shape_output_mode == SHAPE_OUTPUT_INDEX_TOPOLOGY) {
        shape_topology_emit(vertex, cell, format);
        return;
    }
    if (shape_output_mode == SHAPE_OUTPUT_TOPOLOGY) {
        shape_source_packet(vertex, cell, format);
        return;
    }
    grCustomShapeRenderWarpedVertices++;
    w = context->bounds[2] - context->bounds[0];
    h = context->bounds[3] - context->bounds[1];
    determinant = a[0] * a[4] - a[1] * a[3];
    x = context->bounds[0] + w * (a[0] * vertex->p[0] + a[1] * vertex->p[1] + a[2]);
    y = context->bounds[1] + h * (a[3] * vertex->p[0] + a[4] * vertex->p[1] + a[5]);
    for (i = 0; i < 8; ++i) if (format->tex_matrix_mask & (1 << i)) {
        u8 index = format->reflected_matrix_mask & (1 << i)
            ? GX_TEXMTX0 : vertex->tex_matrix[i];
        GXTexCoord1u8(index);
    }
    GXPosition3f32(x, y, vertex->p[2]);
    for (i = 0; i < format->normal_count; i += 3) {
        f32 x, y, z, length;
        if (fabsf(determinant) > 0.0000001F) {
            x = (a[4] * vertex->normal[i] - a[3] * h / w * vertex->normal[i + 1]) / determinant;
            y = (-a[1] * w / h * vertex->normal[i] + a[0] * vertex->normal[i + 1]) / determinant;
        } else {
            x = vertex->normal[i]; y = vertex->normal[i + 1];
        }
        z = vertex->normal[i + 2];
        length = sqrtf(x * x + y * y + z * z);
        if (length > 0.000001F) { x /= length; y /= length; z /= length; }
        GXNormal3f32(x, y, z);
    }
    for (i = 0; i < 2; ++i) if (format->color_mask & (1 << i)) {
        GXColor4u8((u8) (vertex->color[i][0] + 0.5F), (u8) (vertex->color[i][1] + 0.5F),
                    (u8) (vertex->color[i][2] + 0.5F), (u8) (vertex->color[i][3] + 0.5F));
    }
    for (i = 0; i < 8; ++i) if (format->uv_mask & (1 << i)) {
        GXTexCoord2f32(vertex->uv[i][0], vertex->uv[i][1]);
    }
}

static void shape_triangle_bounds(ShapeTriangleBounds* bounds,
                                  const ShapeVertex* a, const ShapeVertex* b,
                                  const ShapeVertex* c)
{
    const ShapeVertex* vertices[3];
    unsigned int i;
    vertices[0] = a; vertices[1] = b; vertices[2] = c;
    bounds->min_x = bounds->max_x = a->p[0];
    bounds->min_y = bounds->max_y = a->p[1];
    bounds->finite = true;
    for (i = 0; i < 3; ++i) {
        f32 x = vertices[i]->p[0], y = vertices[i]->p[1];
        if (!(x >= -3.402823466E38F && x <= 3.402823466E38F &&
              y >= -3.402823466E38F && y <= 3.402823466E38F)) bounds->finite = false;
        if (x < bounds->min_x) bounds->min_x = x;
        if (x > bounds->max_x) bounds->max_x = x;
        if (y < bounds->min_y) bounds->min_y = y;
        if (y > bounds->max_y) bounds->max_y = y;
    }
}

static bool shape_triangle_outside(const ShapeTriangleBounds* bounds,
                                    const f32 plane[3])
{
    f32 x, y;
    if (!bounds->finite) return false;
    x = plane[0] < 0 ? bounds->min_x : bounds->max_x;
    y = plane[1] < 0 ? bounds->min_y : bounds->max_y;
    /* The maximizing corner bounds every vertex using the same monotone
     * floating-point expression as clipping. No epsilon or inverted chart
     * bounds can omit a sliver, including rank-deficient/unbounded domains. */
    return plane[0] * x + plane[1] * y + plane[2] < 0;
}

static bool shape_grid_source_equal(void)
{
    unsigned int i;
    if (!shape_cell_grid_owned || shape_grid_count != cells_count ||
        shape_grid_profile != cells_profile || shape_grid_artwork != cells_artwork ||
        shape_grid_using_profile != cells_using_profile ||
        shape_grid_shape.point_count != cells_shape.point_count ||
        shape_grid_shape.triangle_count != cells_shape.triangle_count ||
        !shape_bytes_equal(shape_grid_shape.triangles, cells_shape.triangles,
            cells_shape.triangle_count * sizeof(cells_shape.triangles[0]))) return false;
    for (i = 0; i < cells_shape.point_count; ++i)
        if (!shape_bytes_equal(&shape_grid_shape.points[i].source_x,
            &cells_shape.points[i].source_x, 2 * sizeof(f32))) return false;
    return true;
}

static const u32* shape_grid_candidates(const ShapeTriangleBounds* bounds,
                                         int count)
{
    unsigned int row, column, word, side, offset = 0, index;
    f32 step = SHAPE_GRID_STEP;
    int i, plane;
    ShapeTriangleBounds bin;
    u32* mask;
    if (!bounds->finite || bounds->min_x < 0 || bounds->max_x > 1 ||
        bounds->min_y < 0 || bounds->max_y > 1 || count != cells_count)
        return NULL;
    /* Choose the finest SINGLE closed rectangle containing the whole AABB.
     * A coarser level handles triangles crossing a fine grid line. Never union
     * masks: one original plane must reject the complete containing rectangle
     * before a cell can be skipped without changing tiny clipping slivers. */
    for (side = SHAPE_GRID_SIDE; side != 0; side >>= 1, step *= 2) {
        column = (unsigned int) (bounds->max_x * side);
        row = (unsigned int) (bounds->max_y * side);
        /* Exact boundary points keep the first adjacent bin, including 1. */
        if (column != 0 && bounds->max_x == column * step) --column;
        if (row != 0 && bounds->max_y == row * step) --row;
        bin.min_x = column * step; bin.max_x = bin.min_x + step;
        bin.min_y = row * step; bin.max_y = bin.min_y + step;
        if (column < side && row < side &&
            bounds->min_x >= bin.min_x && bounds->max_x <= bin.max_x &&
            bounds->min_y >= bin.min_y && bounds->max_y <= bin.max_y) break;
        offset += side * side;
    }
    if (side == 0) return NULL;
    index = offset + row * side + column;
    if (index >= SHAPE_GRID_BINS) return NULL;
    if (!shape_cell_grid_valid) {
        if (shape_grid_source_equal()) {
            ++grCustomShapeRenderGridContextReuses;
        } else {
            memset(shape_cell_grid_bins, 0, sizeof(shape_cell_grid_bins));
            shape_grid_shape = cells_shape;
            shape_grid_profile = cells_profile;
            shape_grid_artwork = cells_artwork;
            shape_grid_using_profile = cells_using_profile;
            shape_grid_count = cells_count;
            shape_cell_grid_owned = true;
            ++grCustomShapeRenderGridResets;
        }
        shape_cell_grid_valid = true;
    }
    if (!shape_cell_grid_bins[index]) {
        mask = shape_cell_grid[index]; bin.finite = true;
        for (word = 0; word < SHAPE_GRID_WORDS; ++word) mask[word] = 0;
        for (i = 0; i < count; ++i) {
            for (plane = 0; plane < shape_cell_planes(&cells[i]); ++plane)
                if (shape_triangle_outside(&bin, shape_cell_plane(&cells[i], plane))) break;
            if (plane == shape_cell_planes(&cells[i])) mask[i >> 5] |= 1U << (i & 31);
        }
        shape_cell_grid_bins[index] = 1;
        ++grCustomShapeRenderGridBuilds;
    }
    return shape_cell_grid[index];
}

static bool shape_triangle(const ShapeVertex* a, const ShapeVertex* b,
                            const ShapeVertex* c, int cell_count,
                            ShapeContext* context, const ShapeFormat* format)
{
    int cell_index, profile_group = -1;
    bool profile_outside = false;
    ShapeTriangleBounds bounds;
    const u32* candidates;
    u32 grid_rejected = 0;
    bool projected_line = (b->p[0] - a->p[0]) * (c->p[1] - a->p[1]) ==
                          (b->p[1] - a->p[1]) * (c->p[0] - a->p[0]);
    shape_triangle_bounds(&bounds, a, b, c);
    if (artwork_coverage_check)
        return shape_artwork_contains(&bounds, context->artwork);
    candidates = shape_grid_candidates(&bounds, cell_count);
    if (candidates != NULL) ++grCustomShapeRenderGridTriangles;
    for (cell_index = 0; cell_index < cell_count; ++cell_index) {
        ShapeCell* cell;
        ShapeVertex* input = clip_a;
        ShapeVertex* output = clip_b;
        int plane, count = 3, i;
        bool contained = true, rejected = false;
        if (candidates != NULL) {
            int next = shape_grid_next(candidates, cell_index, cell_count);
            grid_rejected += next - cell_index;
            cell_index = next;
            if (cell_index == cell_count) break;
        }
        cell = &cells[cell_index];
        /* Combined cells retain profile-group ordering. Distant chart domains
         * can reject all their source intersections with one bounds test. */
        if (cell->profile_cell != profile_group) {
            profile_group = cell->profile_cell;
            profile_outside = false;
            if (profile_group != 0) {
                const ShapeCell* profile = &profile_cells[profile_group - 1];
                for (plane = 0; plane < profile->planes; ++plane)
                    if (shape_triangle_outside(&bounds, profile->plane[plane])) {
                        profile_outside = true;
                        break;
                    }
            }
        }
        if (profile_outside) continue;
        grCustomShapeRenderCellTests++;
        /* Most dense native-art triangles fit wholly inside a single cell.
         * Reject with three scalar distances before copying/interpolating any
         * attribute records; emit contained triangles without scratch at all. */
        for (plane = 0; plane < shape_cell_planes(cell); ++plane) {
            const f32* p = shape_cell_plane(cell, plane);
            f32 da, db, dc;
            if (shape_triangle_outside(&bounds, p)) { rejected = true; break; }
            da = p[0] * a->p[0] + p[1] * a->p[1] + p[2];
            db = p[0] * b->p[0] + p[1] * b->p[1] + p[2];
            dc = p[0] * c->p[0] + p[1] * c->p[1] + p[2];
            if (da < 0 && db < 0 && dc < 0) { rejected = true; break; }
            if (da < 0 || db < 0 || dc < 0) contained = false;
        }
        if (rejected) continue;
        if (contained) {
            if (projected_line && shape_cell_owner((a->p[0] + b->p[0] + c->p[0]) / 3,
                (a->p[1] + b->p[1] + c->p[1]) / 3, cell_count) != cell_index) continue;
            if (shape_output_mode == SHAPE_OUTPUT_IMMEDIATE) GXBegin(GX_TRIANGLES, GX_VTXFMT0, 3);
            shape_emit(a, cell, context, format);
            shape_emit(b, cell, context, format);
            shape_emit(c, cell, context, format);
            if (shape_output_mode == SHAPE_OUTPUT_IMMEDIATE) { GXEnd(); grCustomShapeRenderTriangles++; }
            grCustomShapeRenderGridRejectedCells += grid_rejected;
            return true;
        }
        input[0] = *a; input[1] = *b; input[2] = *c;
        for (plane = 0; plane < shape_cell_planes(cell) && count > 0; ++plane) {
            ShapeVertex* swap;
            int clipped = shape_clip(input, count, output, shape_cell_plane(cell, plane), format);
            if (clipped == -2) continue;
            count = clipped;
            if (count < 0) return false;
            swap = input; input = output; output = swap;
        }
        for (i = 1; i + 1 < count; ++i) {
            f32 ax = input[i].p[0] - input[0].p[0];
            f32 ay = input[i].p[1] - input[0].p[1];
            f32 az = input[i].p[2] - input[0].p[2];
            f32 bx = input[i + 1].p[0] - input[0].p[0];
            f32 by = input[i + 1].p[1] - input[0].p[1];
            f32 bz = input[i + 1].p[2] - input[0].p[2];
            /* Reject only 3D degeneracy: vertical sides can have zero XY area. */
            if (ax * by == ay * bx && ax * bz == az * bx && ay * bz == az * by) continue;
            if (projected_line &&
                shape_cell_owner((input[0].p[0] + input[i].p[0] + input[i + 1].p[0]) / 3,
                                 (input[0].p[1] + input[i].p[1] + input[i + 1].p[1]) / 3,
                                 cell_count) != cell_index) continue;
            if (shape_output_mode == SHAPE_OUTPUT_IMMEDIATE) GXBegin(GX_TRIANGLES, GX_VTXFMT0, 3);
            shape_emit(&input[0], cell, context, format);
            shape_emit(&input[i], cell, context, format);
            shape_emit(&input[i + 1], cell, context, format);
            if (shape_output_mode == SHAPE_OUTPUT_IMMEDIATE) { GXEnd(); grCustomShapeRenderTriangles++; }
        }
    }
    grCustomShapeRenderGridRejectedCells += grid_rejected;
    return true;
}


static bool shape_stream(HSD_PObj* pobj, ShapeFormat* format, int matrices,
                          int cell_count, ShapeContext* context)
{
    const u8* p;
    const u8* end;
    ShapeVertex recent[4];
    p = pobj->display; end = p + ((u32) pobj->n_display << 5);
    while (p < end) {
        unsigned int i, count;
        u8 primitive;
        if (*p == 0) { ++p; continue; }
        primitive = *p & 0xF8; count = shape_u16(p + 1); p += 3;
        for (i = 0; i < count; ++i, p += format->stride) {
            ShapeVertex next;
            if (!shape_vertex(pobj, format, p, matrices, context, &next)) return false;
            if (primitive == GX_TRIANGLEFAN) {
                if (i == 0) recent[0] = next;
                else if (i >= 2 && !shape_triangle(&recent[0], &recent[1], &next, cell_count, context, format)) return false;
                recent[1] = next;
            } else if (primitive == GX_TRIANGLESTRIP) {
                if (i >= 2 && !shape_triangle(&recent[0], &recent[1], &next,
                    cell_count, context, format)) return false;
                /* Alternate the first two corners to preserve GX strip winding. */
                recent[i & 1] = next;
            } else {
                unsigned int n = primitive == GX_QUADS ? 4 : 3;
                recent[i % n] = next;
                if (i % n == n - 1) {
                    if (!shape_triangle(&recent[0], &recent[1], &recent[2], cell_count, context, format)) return false;
                    if (n == 4 && !shape_triangle(&recent[0], &recent[2], &recent[3], cell_count, context, format)) return false;
                }
            }
        }
    }
    return true;
}

static u32 shape_packet_stride(const ShapeFormat* format)
{
    unsigned int i;
    u32 size = 12 + 4 * format->normal_count;
    for (i = 0; i < 8; ++i) {
        if (format->tex_matrix_mask & (1 << i)) ++size;
        if (format->uv_mask & (1 << i)) size += 8;
    }
    for (i = 0; i < 2; ++i) if (format->color_mask & (1 << i)) size += 4;
    return size;
}

static u32 shape_topology_stride(const ShapeFormat* format)
{
    return shape_packet_stride(format) + 2;
}

typedef struct ShapeTopologyCursor {
    const u8* block;
    u32 stride, index, record_index;
    bool indexed;
    u8 record[132];
} ShapeTopologyCursor;

static u32 shape_topology_block_count(const u8* block)
{
    return shape_u16(block);
}

static const u8* shape_topology_block_records(const u8* block)
{
    return block + 4 + ((shape_topology_block_count(block) + 1U) & ~1U);
}

static u32 shape_topology_block_bytes(const u8* block, u32 stride)
{
    if (block[3]) return shape_u16(shape_topology_block_records(block));
    return (4 + ((shape_topology_block_count(block) + 1U) & ~1U) + block[2] * stride + 1U) & ~1U;
}

/* Return a borrowed field array and its exact per-record index. Raw blocks
 * retain the old interleaved stride; dictionaries use their field width. */
static const u8* shape_topology_field(const u8* block, u32 stride, u32 offset,
                                     u32 record, u32* array_stride, u32* index)
{
    const u8* fields = shape_topology_block_records(block);
    u32 field, begin = 0;
    *array_stride = stride; *index = record;
    if (block[3] == 0) return fields + offset;
    fields += 4;
    for (field = 0; field < block[3]; ++field, fields += 4) {
        u32 width = fields[0], count = fields[1];
        if (begin == offset) {
            const u8* values = block + shape_u16(fields + 2);
            const u8* map = values + width * count;
            u32 bits = shape_dictionary_bits(count), bit = record * bits;
            *array_stride = width;
            *index = bits ? (map[bit >> 3] >> (8U - bits - (bit & 7U))) & ((1U << bits) - 1U) : 0;
            return values;
        }
        begin += width;
    }
    return NULL; /* Only internally generated complete field boundaries occur. */
}

static const u8* shape_topology_record(const u8* block, u32 stride, u32 record,
                                      u8* scratch)
{
    const u8* fields = shape_topology_block_records(block);
    u32 field, offset = 0;
    if (block[3] == 0) return fields + record * stride;
    fields += 4;
    for (field = 0; field < block[3]; ++field, fields += 4) {
        u32 width, index;
        const u8* array = shape_topology_field(block, stride, offset, record, &width, &index);
        memcpy(scratch + offset, array + index * width, width);
        offset += width;
    }
    return scratch;
}

static u16 shape_topology_cell(const u8* block, u32 stride, u32 record)
{
    u32 width, index;
    const u8* array = shape_topology_field(block, stride, 0, record, &width, &index);
    return shape_u16(array + index * width);
}

static void shape_topology_cursor(ShapeTopologyCursor* cursor,
                                  const ShapeCache* entry, u32 stride, u32 first)
{
    cursor->block = shape_cache_data(entry) + entry->source_bytes;
    cursor->stride = stride;
    cursor->indexed = entry->topology_indexed;
    if (!cursor->indexed) {
        cursor->block += first * stride;
        cursor->index = 0;
        return;
    }
    while (first >= shape_topology_block_count(cursor->block)) {
        first -= shape_topology_block_count(cursor->block);
        cursor->block += shape_topology_block_bytes(cursor->block, stride);
    }
    cursor->index = first;
}

static const u8* shape_topology_next(ShapeTopologyCursor* cursor)
{
    const u8* source;
    if (!cursor->indexed) {
        source = cursor->block;
        cursor->block += cursor->stride;
        return source;
    }
    if (cursor->index == shape_topology_block_count(cursor->block)) {
        cursor->block += shape_topology_block_bytes(cursor->block, cursor->stride);
        cursor->index = 0;
    }
    cursor->record_index = cursor->block[4 + cursor->index++];
    source = shape_topology_record(cursor->block, cursor->stride,
        cursor->record_index, cursor->record);
    return source;
}

static f32 shape_packet_read(const u8** p)
{
    const u8* source = *p;
    union { f32 value; u32 bits; } scalar;
    *p = source + 4;
#if defined(__PPCGEKKO__) || \
    (defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
    /* Compact topology adds a two-byte cell ID per vertex. Read naturally
     * aligned floats directly; a halfword-aligned float needs two safe loads.
     * Odd source addresses retain the byte decoder below. */
    if (((uintptr_t) source & 3U) == 0) return *(const f32*) source;
    if (((uintptr_t) source & 1U) == 0) {
        scalar.bits = ((u32) *(const u16*) source << 16) |
                      *(const u16*) (source + 2);
        return scalar.value;
    }
#endif
    scalar.bits = shape_u32(source);
    return scalar.value;
}

/* Immutable color/UV words go straight to GX without float conversion. */
static u32 shape_packet_word(const u8* source)
{
#if defined(__PPCGEKKO__) || \
    (defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
    if (((uintptr_t) source & 3U) == 0) return *(const u32*) source;
    if (((uintptr_t) source & 1U) == 0)
        return ((u32) *(const u16*) source << 16) |
               *(const u16*) (source + 2);
#endif
    return shape_u32(source);
}

static bool shape_topology_equal(const GrCustomEditShape* a, const GrCustomEditShape* b)
{
    unsigned int i;
    if (a->point_count != b->point_count || a->triangle_count != b->triangle_count ||
        !shape_bytes_equal(a->triangles, b->triangles, a->triangle_count * sizeof(a->triangles[0]))) return false;
    for (i = 0; i < a->point_count; ++i)
        if (a->points[i].source_x != b->points[i].source_x ||
            a->points[i].source_y != b->points[i].source_y) return false;
    return true;
}

static bool shape_retarget_artwork_cells(const GrCustomEditShape* previous,
    const GrCustomEditShape* current, const GrCustomEditShape* profile,
    const GrCustomShapeRenderArtworkBinding* artwork)
{
    unsigned int i;
    int before, after;
    if (retarget_valid && retarget_profile == profile && retarget_artwork == artwork &&
        grCustomEditShapeEqual(&retarget_previous, previous) &&
        grCustomEditShapeEqual(&retarget_current, current))
        return shape_make_artwork_cells(current, profile, artwork) != 0;
    retarget_valid = false;
    before = shape_make_artwork_cells(previous, profile, artwork);
    if (before == 0) return false;
    for (i = 0; i < before; ++i)
        shape_affine_copy(retarget_old_affines[i], cells[i].affine);
    after = shape_make_artwork_cells(current, profile, artwork);
    if (after == 0 || after != before) return false;
    for (i = 0; i < after; ++i)
        retarget_changed[i] = !shape_bytes_equal(retarget_old_affines[i], cells[i].affine,
                                              sizeof(cells[i].affine));
    retarget_previous = *previous;
    retarget_current = *current;
    retarget_profile = profile;
    retarget_artwork = artwork;
    retarget_valid = true;
    return true;
}

static bool shape_retarget_profile_cells(const GrCustomEditShape* previous,
    const GrCustomEditShape* current, const GrCustomEditShape* profile)
{
    return shape_retarget_artwork_cells(previous, current, profile, NULL);
}

static bool shape_retarget_cells(const GrCustomEditShape* previous,
                                 const GrCustomEditShape* current)
{
    return shape_retarget_profile_cells(previous, current, NULL);
}

static void shape_retarget_prepare_warp(const ShapeContext* context)
{
    unsigned int i;
    u32 started;
    f32 w = context->bounds[2] - context->bounds[0];
    f32 h = context->bounds[3] - context->bounds[1];
    if (retarget_warp_valid && memcmp(retarget_bounds, context->bounds, sizeof(retarget_bounds)) == 0) return;
    started = OSGetTick();
    ++grCustomShapeRenderWarpPrepCalls;
    memset(shape_affine_memo_ready, 0, sizeof(shape_affine_memo_ready));
    /* Every coefficient/bounds change starts a new exact normal-key epoch.
     * Source/profile switches invalidate retarget_warp_valid before this point. */
    if (++shape_normal_epoch == 0) {
        memset(shape_normal_memo, 0, sizeof(shape_normal_memo));
        shape_normal_epoch = 1;
    }
    for (i = 0; i < cells_count; ++i) {
        const f32* a = cells[i].affine;
        ShapeWarp* warp = &retarget_warp[i];
        retarget_normal_ready[i] = 0;
        warp->position[0] = w * a[0]; warp->position[1] = w * a[1];
        warp->position[2] = context->bounds[0] + w * a[2];
        warp->position[3] = h * a[3]; warp->position[4] = h * a[4];
        warp->position[5] = context->bounds[1] + h * a[5];
    }
    memcpy(retarget_bounds, context->bounds, sizeof(retarget_bounds));
    retarget_warp_valid = true;
    grCustomShapeRenderWarpPrepTicks += OSGetTick() - started;
}

/* Many artwork meshes contain positions/colors/UVs but no normals. Prepare
 * the identical inverse transpose only when a cell actually emits a normal;
 * source/target/profile/bounds switches reset readiness with the warp epoch. */
static void shape_retarget_prepare_normal(u16 cell)
{
    const f32* a;
    ShapeWarp* warp;
    f32 w, h, determinant;
    if (retarget_normal_ready[cell]) return;
    a = cells[cell].affine;
    warp = &retarget_warp[cell];
    w = retarget_bounds[2] - retarget_bounds[0];
    h = retarget_bounds[3] - retarget_bounds[1];
    determinant = a[0] * a[4] - a[1] * a[3];
    if (fabsf(determinant) > 0.0000001F) {
        warp->normal[0] = a[4] / determinant;
        warp->normal[1] = -(a[3] * h / w) / determinant;
        warp->normal[2] = -(a[1] * w / h) / determinant;
        warp->normal[3] = a[0] / determinant;
    } else {
        warp->normal[0] = warp->normal[3] = 1;
        warp->normal[1] = warp->normal[2] = 0;
    }
    retarget_normal_ready[cell] = 1;
    ++grCustomShapeRenderNormalCellBuilds;
}

/* UV/material seams duplicate normal triples even after whole-record
 * deduplication. Cache their exact transformed values across blocks, keyed by
 * all source bits and cell within the current coefficient epoch. */
static const f32* shape_warp_normal(u16 cell, const u8* source)
{
    u32 a = shape_packet_word(source), b = shape_packet_word(source + 4);
    u32 c = shape_packet_word(source + 8);
    u32 hash = a ^ ((b << 23) | (b >> 9)) ^ ((c << 13) | (c >> 19)) ^
        ((u32) cell * 0x9E3779B9U);
    ShapeNormalMemo* memo;
    const ShapeWarp* warp = &retarget_warp[cell];
    f32 nx, ny, x, y, z, length;
    union { u32 bits; f32 value; } scalar;
    hash ^= hash >> 16; hash ^= hash >> 8;
    memo = &shape_normal_memo[hash & (SHAPE_NORMAL_MEMO_SIZE - 1U)];
    if (memo->epoch == shape_normal_epoch && memo->cell == cell &&
        memo->input[0] == a && memo->input[1] == b && memo->input[2] == c) {
        ++grCustomShapeRenderNormalMemoHits;
        return memo->output;
    }
    ++grCustomShapeRenderNormalMemoMisses;
    shape_retarget_prepare_normal(cell);
    /* The exact memo key already decoded these source words. Reuse them
     * without repeating unaligned loads; arithmetic is unchanged. */
    scalar.bits = a; nx = scalar.value;
    scalar.bits = b; ny = scalar.value;
    scalar.bits = c; z = scalar.value;
    x = warp->normal[0] * nx + warp->normal[1] * ny;
    y = warp->normal[2] * nx + warp->normal[3] * ny;
    length = sqrtf(x * x + y * y + z * z);
    if (length > 0.000001F) { x /= length; y /= length; z /= length; }
    memo->cell = cell; memo->epoch = shape_normal_epoch;
    memo->input[0] = a; memo->input[1] = b; memo->input[2] = c;
    memo->output[0] = x; memo->output[1] = y; memo->output[2] = z;
    return memo->output;
}

/* Indexed corners repeat the same position and normal computations. Transform
 * each exact unique record once per bounded block, reusing construction scratch.
 * The transformed record is smaller than its source (no cell ID), so the
 * encoder's existing scratch bound also bounds this workspace. */
/* A geometry-only rewrite needs three fields, independent of colors/UVs.
 * Resolve their immutable dictionary arrays once per block, then decode each
 * record index directly. Raw blocks retain their existing interleaved stride. */
typedef struct ShapeTopologyField {
    const u8* values;
    const u8* map;
    u32 width, bits;
} ShapeTopologyField;

static void shape_topology_field_view(ShapeTopologyField* view,
    const u8* block, u32 stride, u32 offset)
{
    const u8* descriptor = shape_topology_block_records(block);
    u32 field, begin = 0;
    view->map = NULL; view->width = stride; view->bits = 0;
    if (block[3] == 0) { view->values = descriptor + offset; return; }
    descriptor += 4;
    for (field = 0; field < block[3]; ++field, descriptor += 4) {
        u32 width = descriptor[0];
        if (begin == offset) {
            view->values = block + shape_u16(descriptor + 2);
            view->map = view->values + width * descriptor[1];
            view->width = width;
            view->bits = shape_dictionary_bits(descriptor[1]);
            return;
        }
        begin += width;
    }
    view->values = NULL; /* Only internally generated complete fields occur. */
}

static const u8* shape_topology_field_record(const ShapeTopologyField* view,
    u32 record)
{
    u32 index = record;
    if (view->map != NULL) {
        u32 bit = record * view->bits;
        index = view->bits ? (view->map[bit >> 3] >>
            (8U - view->bits - (bit & 7U))) & ((1U << view->bits) - 1U) : 0;
    }
    return view->values + index * view->width;
}

static bool shape_warp_block_timed_body(const u8* block, const ShapeFormat* format,
                             bool changed_only, u8* geometry)
{
    u32 stride = shape_packet_stride(format), i, vertex, selectors = 0;
    u32 warped = 0, geometry_stride = 12 + 4 * format->normal_count;
    const u8* source;
    u8 record[132];
    bool aligned;
    ShapeTopologyField cell_field,position_field,normal_field;
    for (i = 0; i < 8; ++i) if (format->tex_matrix_mask & (1 << i)) ++selectors;
    if (geometry != NULL) {
        shape_topology_field_view(&cell_field, block, stride + 2, 0);
        shape_topology_field_view(&position_field, block, stride + 2, 2 + selectors);
        if (format->normal_count)
            shape_topology_field_view(&normal_field, block, stride + 2, 14 + selectors);
    }
    aligned = geometry != NULL || (selectors & 3U) == 0;
    for (vertex = 0; vertex < block[2]; ++vertex) {
        u16 cell;
        const ShapeWarp* warp;
        const u8* p;
        u8* output;
        f32 x, y;
        unsigned int offset = 0;
        if (geometry != NULL) {
            cell = shape_u16(shape_topology_field_record(&cell_field, vertex));
            if (changed_only && !retarget_changed[cell]) continue;
            p = shape_topology_field_record(&position_field, vertex);
        } else {
            source = shape_topology_record(block, stride + 2, vertex, record);
            cell = shape_u16(source); p = source + 2 + selectors;
            if (changed_only && !retarget_changed[cell]) continue;
        }
        warp = &retarget_warp[cell];
        if (geometry != NULL) {
            /* Indexed packets already retain static attributes. Write their
             * aligned geometry arrays directly, without copying whole records
             * through scratch or touching selectors/UVs/colors. */
            output = geometry + vertex * geometry_stride;
            if (!changed_only) {
                output[8] = p[8]; output[9] = p[9];
                output[10] = p[10]; output[11] = p[11];
            }
        } else {
            output = shape_scratch.topology.records + vertex * stride;
            memcpy(output, source + 2, stride);
            for (i = 0; i < 8; ++i) if (format->tex_matrix_mask & (1 << i)) {
                if (format->reflected_matrix_mask & (1 << i)) output[offset] = GX_TEXMTX0;
                ++offset;
            }
            output += selectors;
        }
        x = shape_packet_read(&p); y = shape_packet_read(&p);
        if (aligned) {
            shape_write_aligned_float(output, warp->position[0] * x + warp->position[1] * y + warp->position[2]);
            shape_write_aligned_float(output + 4, warp->position[3] * x + warp->position[4] * y + warp->position[5]);
        } else {
            shape_write_float(output, warp->position[0] * x + warp->position[1] * y + warp->position[2]);
            shape_write_float(output + 4, warp->position[3] * x + warp->position[4] * y + warp->position[5]);
        }
        p += 4; output += 12; /* Z stays byte-exact from initialization. */
        if (geometry != NULL && format->normal_count)
            p = shape_topology_field_record(&normal_field, vertex);
        for (i = 0; i < format->normal_count; i += 3) {
            const f32* normal = shape_warp_normal(cell, p);
            if (aligned) {
                shape_write_aligned_float(output, normal[0]); shape_write_aligned_float(output + 4, normal[1]);
                shape_write_aligned_float(output + 8, normal[2]);
            } else {
                shape_write_float(output, normal[0]); shape_write_float(output + 4, normal[1]);
                shape_write_float(output + 8, normal[2]);
            }
            p += 12; output += 12;
        }
        ++warped;
    }
    grCustomShapeRenderWarpedVertices += warped;
    if (geometry != NULL && changed_only) grCustomShapeRenderPacketPatchedVertices += warped;
    return warped != 0;
}
static void shape_warp_block(const u8* block, const ShapeFormat* format, bool changed_only)
{
    u32 started = OSGetTick();
    grCustomShapeRenderWarpCalls++;
    shape_warp_block_timed_body(block, format, changed_only, NULL);
    grCustomShapeRenderWarpTicks += OSGetTick() - started;
}

static bool shape_warp_block_geometry(const u8* block, const ShapeFormat* format,
                                      bool changed_only, u8* geometry)
{
    bool changed;
    u32 started = OSGetTick();
    grCustomShapeRenderWarpCalls++;
    changed = shape_warp_block_timed_body(block, format, changed_only, geometry);
    grCustomShapeRenderWarpTicks += OSGetTick() - started;
    return changed;
}

/* INDEX8 commands share each bounded source block's exact unique records.
 * Only target-dependent XYZ/normals are duplicated; static arrays borrow the
 * immutable topology, whose owner is fenced alongside the submitted packet. */
typedef struct ShapeIndexedFormat {
    u8 attr[12], offset[12];
    u32 count, selectors, topology_stride, geometry_stride;
} ShapeIndexedFormat;

static void shape_indexed_format(const ShapeFormat* format, ShapeIndexedFormat* indexed)
{
    u32 i, offset;
    memset(indexed, 0, sizeof(*indexed));
    for (i = 0; i < 8; ++i) if (format->tex_matrix_mask & (1 << i)) ++indexed->selectors;
    indexed->topology_stride = shape_topology_stride(format);
    indexed->geometry_stride = 12 + 4 * format->normal_count;
    indexed->attr[indexed->count++] = GX_VA_POS;
    if (format->normal_count) {
        indexed->offset[indexed->count] = 12;
        indexed->attr[indexed->count++] = GX_VA_NRM;
    }
    offset = 2 + indexed->selectors + indexed->geometry_stride;
    for (i = 0; i < 2; ++i) if (format->color_mask & (1 << i)) {
        indexed->offset[indexed->count] = offset;
        indexed->attr[indexed->count++] = GX_VA_CLR0 + i;
        offset += 4;
    }
    for (i = 0; i < 8; ++i) if (format->uv_mask & (1 << i)) {
        indexed->offset[indexed->count] = offset;
        indexed->attr[indexed->count++] = GX_VA_TEX0 + i;
        offset += 8;
    }
}

static void shape_indexed_cp(u8** output, u8 reg, u32 value)
{
    u8* p = *output;
    p[0] = 8; p[1] = reg;
    p[2] = value >> 24; p[3] = value >> 16; p[4] = value >> 8; p[5] = value;
    *output = p + 6;
}

static void shape_packet_descriptors(const ShapeFormat* format, GXAttrType type)
{
    unsigned int i;
    GXSetVtxDesc(GX_VA_POS, type);
    if (format->normal_count)
        GXSetVtxDesc(format->normal_count == 9 ? GX_VA_NBT : GX_VA_NRM, type);
    for (i = 0; i < 2; ++i) if (format->color_mask & (1 << i)) GXSetVtxDesc(GX_VA_CLR0 + i, type);
    for (i = 0; i < 8; ++i) if (format->uv_mask & (1 << i)) GXSetVtxDesc(GX_VA_TEX0 + i, type);
}

static bool shape_packet_indexed_write(ShapeCache* entry, ShapeContext* context,
                                       const ShapeFormat* format, bool geometry, bool initial)
{
    ShapePacket* packet = entry->packet;
    ShapeIndexedFormat indexed;
    const u8* block = shape_cache_data(entry) + entry->source_bytes;
    u8* command = shape_packet_data(packet);
    u8* array = command + packet->length;
    u32 i, vertices = 0;
    bool reflection = entry->packet_reflected_matrix_mask != format->reflected_matrix_mask;
    bool changed = initial;
    shape_indexed_format(format, &indexed);
    if (initial) {
        uintptr_t begin, end;
        memset(command, 0, packet->storage_length);
        *command++ = 0x48; /* Array contents may have changed since the last list. */
        if (!entry->topology_flushed) {
            entry->topology_flushed = 1;
            begin = (uintptr_t) block & ~(uintptr_t) 31;
            end = ((uintptr_t) entry + entry->bytes - 64U + 31UL) & ~(uintptr_t) 31;
            DCStoreRange((void*) begin, end - begin);
        }
    } else command += 1;
    if (initial || geometry) shape_retarget_prepare_warp(context);
    while (vertices < packet->vertices) {
        u8 record[132];
        u32 vertex, unique = block[2], count = shape_topology_block_count(block);
        if (initial) {
            for (i = 0; i < indexed.count; ++i) {
                u32 width = indexed.geometry_stride, index;
                const u8* base = array + indexed.offset[i];
                if (indexed.attr[i] > GX_VA_NRM)
                    base = shape_topology_field(block, indexed.topology_stride, indexed.offset[i], 0, &width, &index);
                shape_indexed_cp(&command, 0xB0 + indexed.attr[i] - GX_VA_POS, width);
                shape_indexed_cp(&command, 0xA0 + indexed.attr[i] - GX_VA_POS,
                    (u32) OSCachedToPhysical(base));
            }
            *command++ = GX_TRIANGLES | GX_VTXFMT0;
            *command++ = count >> 8; *command++ = count;
        } else command += 12 * indexed.count + 3;
        if (initial || reflection) {
            for (vertex = 0; vertex < count; ++vertex) {
                u8 index = block[4 + vertex];
                const u8* source = shape_topology_record(block, indexed.topology_stride, index, record) + 2;
                for (i = 0; i < 8; ++i) if (format->tex_matrix_mask & (1 << i)) {
                    *command++ = format->reflected_matrix_mask & (1 << i) ? GX_TEXMTX0 : *source;
                    ++source;
                }
                if (initial) for (i = 0; i < indexed.count; ++i) {
                    u32 width, attribute_index = index;
                    if (indexed.attr[i] > GX_VA_NRM)
                        shape_topology_field(block, indexed.topology_stride, indexed.offset[i], index, &width, &attribute_index);
                    *command++ = attribute_index;
                }
                else command += indexed.count;
            }
            if (indexed.selectors) changed = true;
        } else command += count * (indexed.count + indexed.selectors);
        if (initial || geometry) {
            if (shape_warp_block_geometry(block, format, !initial, array)) changed = true;
        }
        array += unique * indexed.geometry_stride;
        vertices += count;
        block += shape_topology_block_bytes(block, indexed.topology_stride);
    }
    return changed;
}

static bool shape_packet_indexed_layout(const ShapeCache* entry, const ShapeFormat* format,
                                        u32 available, u32 overhead,
                                        u32* vertices, u32* length, u32* storage)
{
    ShapeIndexedFormat indexed;
    const u8* block = shape_cache_data(entry) + entry->source_bytes;
    u32 commands, arrays = 0;
    *vertices = 0;
    if (!entry->topology_indexed || entry->bytes == 0) return false;
    shape_indexed_format(format, &indexed);
    if (indexed.topology_stride > 255) return false;
    commands = 1;
    while (*vertices < entry->vertices) {
        u32 next_commands = commands + 12 * indexed.count + 3 +
            shape_topology_block_count(block) * (indexed.count + indexed.selectors);
        u32 next_arrays = arrays + block[2] * indexed.geometry_stride;
        u32 next_length = (next_commands + 31U) & ~31U;
        u32 next_storage = next_length + ((next_arrays + 31U) & ~31U);
        if (next_storage + overhead > available) break;
        commands = next_commands; arrays = next_arrays;
        *vertices += shape_topology_block_count(block); *length = next_length; *storage = next_storage;
        block += shape_topology_block_bytes(block, indexed.topology_stride);
    }
    /* Small/all-unique records can be cheaper as an ordinary direct packet. */
    return *vertices != 0 && *storage <
        ((SHAPE_PACKET_HEADER_BYTES + *vertices * shape_packet_stride(format) + 31U) & ~31U);
}

/* Preserve source triangle order while batching at most ten distinct position
 * matrices. Normal-free, unlit UV materials can borrow immutable source XYZ;
 * target edits then update one matrix per used cell, not every clipped vertex.
 * The packet owns its matrix palette and cell map, under the same GPU budget
 * and fence as ordinary indexed arrays. Scratch is never submitted to GX. */
#define SHAPE_PACKET_AFFINE 2U
#define SHAPE_PACKET_AFFINE_NORMAL 3U
typedef struct ShapeAffineCursor {
    const u8* block;
    u32 index, vertices;
} ShapeAffineCursor;
static u16 shape_affine_map[SHAPE_MAX_CELLS];

static u32 shape_affine_segment(ShapeAffineCursor* cursor, u32 limit, u32 stride)
{
    u32 count = shape_topology_block_count(cursor->block) - cursor->index;
    if (count > limit - cursor->vertices) count = limit - cursor->vertices;
    cursor->index += count; cursor->vertices += count;
    if (cursor->index == shape_topology_block_count(cursor->block)) {
        cursor->block += shape_topology_block_bytes(cursor->block, stride);
        cursor->index = 0;
    }
    return count;
}

static bool shape_affine_batch(ShapeAffineCursor* cursor, u32 limit, u32 stride,
                               u16 palette[10], u32* size)
{
    *size = 0;
    while (cursor->vertices < limit) {
        const u8* block = cursor->block;
        u16 cell = shape_topology_cell(block, stride, block[4 + cursor->index]);
        u32 i;
        if (cell >= SHAPE_MAX_CELLS) return false;
        for (i = 1; i < 3; ++i)
            if (shape_topology_cell(block, stride, block[4 + cursor->index + i]) != cell) return false;
        for (i = 0; i < *size && palette[i] != cell; ++i) {}
        if (i == *size) {
            if (*size == 10) break;
            palette[(*size)++] = cell;
        }
        shape_affine_segment(cursor, cursor->vertices + 3, stride);
    }
    return *size != 0;
}

/* A fan is lossless only when the complete record IDs reproduce each ordered
 * triangle (a,b,c), (a,c,d), ... , including each triangle's third vertex.
 * Keep runs inside one source block and one existing matrix batch; callers
 * still count expanded triangle vertices for packet prefixes and CPU suffixes. */
static u32 shape_affine_fan(const u8* indices, u32 count)
{
    u32 vertices = 3;
    while (vertices < count && indices[vertices] == indices[0] &&
           indices[vertices + 1] == indices[vertices - 1]) vertices += 3;
    return vertices;
}

static u32 shape_affine_primitive(const u8* indices, u32 count, bool fans,
                                   u32* submitted)
{
    u32 vertices;
    if (!fans) { *submitted = count; return count; }
    vertices = shape_affine_fan(indices, count);
    if (vertices >= 6) { *submitted = vertices / 3 + 2; return vertices; }
    while (vertices < count && shape_affine_fan(indices + vertices, count - vertices) == 3)
        vertices += 3;
    *submitted = vertices;
    return vertices;
}

static u32 shape_affine_commands(const u8* indices, u32 count, u32 stride)
{
    u32 consumed = 0, commands = 0, raw = 3 + count * stride;
    while (consumed < count) {
        u32 submitted;
        consumed += shape_affine_primitive(indices + consumed, count - consumed, true, &submitted);
        commands += 3 + submitted * stride;
    }
    /* Extra primitive headers can outweigh a short fan among raw triangles. */
    return commands < raw ? commands : raw;
}

static u8* shape_affine_matrices(ShapePacket* packet)
{
    return shape_packet_data(packet) + packet->length + ((packet->palette_count * 2U + 31U) & ~31U);
}

static u8* shape_affine_normal_matrices(ShapePacket* packet)
{
    return shape_affine_matrices(packet) + ((packet->palette_count * 48U + 31U) & ~31U);
}

/* Source normals have already entered component-physical coordinates. Unlike
 * source XY positions, their local transform has no normalization scale.
 * Stock GX lighting normalizes after its normal matrix; the CPU's intermediate
 * positive normalization therefore cancels. Bounded lengths/condition numbers
 * exclude overflow, underflow and unstable cancellation from this shortcut. */
static bool shape_normal_view_bounds(const Mtx view, Mtx normal, f32* condition)
{
    Mtx inverse;
    f32 upper = 0, lower = 0;
    u32 row, column;
    HSD_MtxInverseTranspose((MtxPtr) view, normal);
    for (row = 0; row < 3; ++row) normal[row][3] = 0;
    if (!PSMTXInverse(normal, inverse)) return false;
    for (row = 0; row < 3; ++row) for (column = 0; column < 3; ++column) {
        upper += normal[row][column] * normal[row][column];
        lower += inverse[row][column] * inverse[row][column];
    }
    *condition = upper * lower;
    return upper > 0 && upper <= 16384.0F && lower > 0 && lower <= 16384.0F && *condition <= 4096.0F;
}

/* View changes do not invalidate physical cell coefficients. Keep a separate
 * exact view key, including translation, and retain negative guard results. */
static bool shape_normal_view_prepare(const Mtx view)
{
    if (!shape_normal_view_valid ||
        !shape_bytes_equal(view, shape_normal_view_key, sizeof(Mtx))) {
        memcpy(shape_normal_view_key, view, sizeof(Mtx));
        shape_normal_view_result = shape_normal_view_bounds(view,
            shape_normal_view_matrix, &shape_normal_view_condition);
        shape_normal_view_valid = true;
        ++grCustomShapeRenderNormalViewBuilds;
    }
    return shape_normal_view_result;
}

/* The caller prepares the exact current warp epoch before using these bounds.
 * Upper/lower stay separate to preserve the original multiplication order. */
static bool shape_affine_normal_write(u8* output, u16 cell, const Mtx normal_view, f32 view_condition)
{
    const f32* n;
    f32 inverse[4], upper, lower, det;
    u32 row, column;
    shape_retarget_prepare_normal(cell);
    n = retarget_warp[cell].normal;
    if (retarget_normal_ready[cell] & 4) return false;
    if (!(retarget_normal_ready[cell] & 2)) {
        ++grCustomShapeRenderNormalConditionBuilds;
        det = n[0] * n[3] - n[1] * n[2];
        if (!(fabsf(det) > 0.0000001F)) {
            retarget_normal_ready[cell] |= 4; return false;
        }
        inverse[0] = n[3] / det; inverse[1] = -n[1] / det;
        inverse[2] = -n[2] / det; inverse[3] = n[0] / det;
        upper = lower = 1;
        for (column = 0; column < 4; ++column) {
            upper += n[column] * n[column]; lower += inverse[column] * inverse[column];
        }
        retarget_normal_bounds[cell][0] = upper; retarget_normal_bounds[cell][1] = lower;
        retarget_normal_ready[cell] |= 2;
    }
    upper = retarget_normal_bounds[cell][0]; lower = retarget_normal_bounds[cell][1];
    if (!(upper <= 16384.0F && lower <= 16384.0F &&
          upper * lower * view_condition <= 4096.0F)) return false;
    for (row = 0; row < 3; ++row) {
        f32 values[3];
        values[0] = normal_view[row][0] * n[0] + normal_view[row][1] * n[2];
        values[1] = normal_view[row][0] * n[1] + normal_view[row][1] * n[3];
        values[2] = normal_view[row][2];
        for (column = 0; column < 3; ++column) {
            if (!(values[column] >= -3.402823466E38F && values[column] <= 3.402823466E38F)) return false;
            shape_write_aligned_float(output + row * 12 + column * 4, values[column]);
        }
    }
    return true;
}
static bool shape_packet_affine_layout(const ShapeCache* entry, const ShapeFormat* format,
    u32 available, u32 overhead, u32* vertices, u32* length, u32* storage, u32* palette_count)
{
    ShapeIndexedFormat indexed;
    ShapeAffineCursor cursor;
    u32 commands, mapped = 0;
    bool normals = format->normal_count == 3;
    *vertices = *palette_count = 0;
    if (!format->affine_packet || !entry->topology_indexed ||
        (format->normal_count != 0 && !normals) || format->tex_matrix_mask) return false;
    if (normals && !(entry->normal_min_squared >= 0.000244140625F && entry->normal_max_squared <= 4096.0F)) return false;
    shape_indexed_format(format, &indexed);
    memset(shape_affine_map, 0xFF, sizeof(shape_affine_map));
    cursor.block = shape_cache_data(entry) + entry->source_bytes;
    cursor.index = cursor.vertices = 0;
    commands = normals ? 25 : 13;
    while (cursor.vertices < entry->vertices) {
        ShapeAffineCursor begin = cursor;
        u16 palette[10];
        u32 size, i, next_commands = commands, next_length, next_storage;
        if (!shape_affine_batch(&cursor, entry->vertices, indexed.topology_stride, palette, &size)) return false;
        next_commands += (normals ? 10 : 5) * size;
        for (i = 0; i < size; ++i) if (shape_affine_map[palette[i]] == 0xFFFF) {
            shape_affine_map[palette[i]] = mapped++;
        }
        while (begin.vertices < cursor.vertices) {
            const u8* indices = begin.block + 4 + begin.index;
            u32 count = shape_affine_segment(&begin, cursor.vertices, indexed.topology_stride);
            next_commands += 12 * indexed.count + shape_affine_commands(indices, count, indexed.count + 1);
        }
        next_length = (next_commands + 31U) & ~31U;
        next_storage = next_length + ((mapped * 2U + 31U) & ~31U) + ((mapped * 48U + 31U) & ~31U);
        if (normals) next_storage += (mapped * 36U + 31U) & ~31U;
        if (next_storage + overhead > available) break;
        commands = next_commands;
        *vertices = cursor.vertices; *length = next_length; *storage = next_storage;
        *palette_count = mapped;
    }
    return *vertices != 0;
}

static bool shape_packet_affine_write(ShapeCache* entry, const ShapeContext* context,
                                      const ShapeFormat* format, bool initial)
{
    ShapePacket* packet = entry->packet;
    u8* data = shape_packet_data(packet);
    u8* ids = data + packet->length;
    u8* matrices = shape_affine_matrices(packet);
    u32 i, builds = 0;
    bool normals = packet->indexed == SHAPE_PACKET_AFFINE_NORMAL;
    f32 w = context->bounds[2] - context->bounds[0];
    f32 h = context->bounds[3] - context->bounds[1];
    if (normals) {
        if (!shape_normal_view_prepare(context->to_view)) return false;
    }
    shape_retarget_prepare_warp(context);
    if (!shape_affine_memo_valid ||
        !shape_bytes_equal(shape_affine_memo_view, context->to_view, sizeof(Mtx))) {
        memset(shape_affine_memo_ready, 0, sizeof(shape_affine_memo_ready));
        SHAPE_EQUAL_COPY(shape_affine_memo_view, context->to_view, sizeof(Mtx));
        shape_affine_memo_valid = true;
    }
    if (initial) {
        ShapeIndexedFormat indexed;
        ShapeAffineCursor cursor;
        u8* command = data;
        u32 mapped = 0;
        uintptr_t begin, end;
        shape_indexed_format(format, &indexed);
        indexed.offset[0] = 2; /* Source XYZ, rather than a transformed array. */
        if (normals) indexed.offset[1] = 14;
        memset(data, 0, packet->storage_length);
        memset(shape_affine_map, 0xFF, sizeof(shape_affine_map));
        cursor.block = shape_cache_data(entry) + entry->source_bytes;
        cursor.index = cursor.vertices = 0;
        *command++ = 0x48;
        shape_indexed_cp(&command, 0xAC, (u32) OSCachedToPhysical(matrices));
        shape_indexed_cp(&command, 0xBC, 48);
        if (normals) {
            shape_indexed_cp(&command, 0xAD, (u32) OSCachedToPhysical(shape_affine_normal_matrices(packet)));
            shape_indexed_cp(&command, 0xBD, 36);
        }
        while (cursor.vertices < packet->vertices) {
            ShapeAffineCursor emit = cursor;
            u16 palette[10];
            u32 size;
            if (!shape_affine_batch(&cursor, packet->vertices, indexed.topology_stride, palette, &size)) return false;
            for (i = 0; i < size; ++i) {
                u32 index = shape_affine_map[palette[i]], value;
                if (index == 0xFFFF) {
                    if (mapped >= packet->palette_count) return false;
                    index = mapped++; shape_affine_map[palette[i]] = index;
                    ids[index * 2] = palette[i] >> 8; ids[index * 2 + 1] = palette[i];
                }
                value = (index << 16) | 0xB000U | (i * 12U);
                *command++ = 0x20;
                *command++ = value >> 24; *command++ = value >> 16;
                *command++ = value >> 8; *command++ = value;
                if (normals) {
                    value = (index << 16) | 0x8400U | (i * 9U);
                    *command++ = 0x28;
                    *command++ = value >> 24; *command++ = value >> 16;
                    *command++ = value >> 8; *command++ = value;
                }
            }
            while (emit.vertices < cursor.vertices) {
                const u8* block = emit.block;
                const u8* indices = block + 4 + emit.index;
                u32 count, consumed = 0;
                bool fans;
                count = shape_affine_segment(&emit, cursor.vertices, indexed.topology_stride);
                fans = shape_affine_commands(indices, count, indexed.count + 1) < 3 + count * (indexed.count + 1);
                for (i = 0; i < indexed.count; ++i) {
                    u32 width, index;
                    const u8* base = shape_topology_field(block, indexed.topology_stride, indexed.offset[i], 0, &width, &index);
                    shape_indexed_cp(&command, 0xB0 + indexed.attr[i] - GX_VA_POS, width);
                    shape_indexed_cp(&command, 0xA0 + indexed.attr[i] - GX_VA_POS,
                        (u32) OSCachedToPhysical(base));
                }
                while (consumed < count) {
                    u32 submitted, vertex, source = consumed;
                    u32 expanded = shape_affine_primitive(indices + consumed, count - consumed, fans, &submitted);
                    bool fan = submitted != expanded;
                    *command++ = (fan ? GX_TRIANGLEFAN : GX_TRIANGLES) | GX_VTXFMT0;
                    *command++ = submitted >> 8; *command++ = submitted;
                    for (vertex = 0; vertex < submitted; ++vertex) {
                        u8 index = indices[source];
                        u16 cell = shape_topology_cell(block, indexed.topology_stride, index);
                        u32 slot;
                        for (slot = 0; slot < size && palette[slot] != cell; ++slot) {}
                        if (slot == size) return false;
                        *command++ = slot * 3;
                        for (i = 0; i < indexed.count; ++i) {
                            u32 width, attribute_index;
                            shape_topology_field(block, indexed.topology_stride, indexed.offset[i], index, &width, &attribute_index);
                            *command++ = attribute_index;
                        }
                        source += fan && vertex >= 2 ? 3 : 1;
                    }
                    consumed += expanded;
                }
            }
        }
        if (mapped != packet->palette_count || command > data + packet->length) return false;
        if (!entry->topology_flushed) {
            entry->topology_flushed = 1;
            begin = (uintptr_t) (shape_cache_data(entry) + entry->source_bytes) & ~(uintptr_t) 31;
            end = ((uintptr_t) entry + entry->bytes - 64U + 31UL) & ~(uintptr_t) 31;
            DCStoreRange((void*) begin, end - begin);
        }
    }
    for (i = 0; i < packet->palette_count; ++i) {
        u16 cell = shape_u16(ids + i * 2);
        const f32* a;
        f32 x[3], y[3];
        u32 row, slot = cell % SHAPE_AFFINE_MEMO_SIZE;
        if (cell >= cells_count) return false;
        if (shape_affine_memo_cell[slot] != cell) {
            shape_affine_memo_ready[slot] = 0;
            shape_affine_memo_cell[slot] = cell;
        }
        if (normals) {
            u8* output = shape_affine_normal_matrices(packet) + i * 36;
            if (shape_affine_memo_ready[slot] & 2) {
                SHAPE_EQUAL_COPY(output, shape_affine_memo_normal[slot], 36);
                ++grCustomShapeRenderAffineNormalMemoHits;
            } else {
                if (!shape_affine_normal_write(output, cell,
                    shape_normal_view_matrix, shape_normal_view_condition)) return false;
                SHAPE_EQUAL_COPY(shape_affine_memo_normal[slot], output, 36);
                shape_affine_memo_ready[slot] |= 2;
            }
        }
        if (shape_affine_memo_ready[slot] & 1) {
            SHAPE_EQUAL_COPY(matrices + i * 48, shape_affine_memo_position[slot], 48);
            ++grCustomShapeRenderAffinePositionMemoHits;
            continue;
        }
        a = cells[cell].affine;
        x[0] = w * a[0]; x[1] = w * a[1]; x[2] = context->bounds[0] + w * a[2];
        y[0] = h * a[3]; y[1] = h * a[4]; y[2] = context->bounds[1] + h * a[5];
        for (row = 0; row < 3; ++row) {
            const f32* view = context->to_view[row];
            f32 values[4];
            u32 column;
            values[0] = view[0] * x[0] + view[1] * y[0];
            values[1] = view[0] * x[1] + view[1] * y[1];
            values[2] = view[2];
            values[3] = view[0] * x[2] + view[1] * y[2] + view[3];
            for (column = 0; column < 4; ++column) {
                if (!(values[column] >= -3.402823466E38F && values[column] <= 3.402823466E38F)) return false;
                shape_write_aligned_float(matrices + i * 48 + row * 16 + column * 4, values[column]);
            }
        }
        SHAPE_EQUAL_COPY(shape_affine_memo_position[slot], matrices + i * 48, 48);
        shape_affine_memo_ready[slot] |= 1;
        ++builds;
    }
    memcpy(packet->to_view, context->to_view, sizeof(Mtx));
    grCustomShapeRenderAffineMatrixBuilds += builds;
    return true;
}

/* The existing list is fenced before entry. Only target-dependent XY/normals
 * and changed reflection selectors need rewriting. Z, colors, UVs, primitive
 * headers and NOP padding are immutable under a target-only edit. */
static bool shape_packet_retarget(ShapeCache* entry, ShapeContext* context,
                                   const ShapeFormat* format, bool geometry)
{
    ShapePacket* packet = entry->packet;
    u8* output = shape_packet_data(packet) + SHAPE_PACKET_HEADER_BYTES;
    ShapeTopologyCursor cursor;
    const u8* prepared = NULL;
    u32 stride = shape_packet_stride(format), vertex;
    unsigned int selectors = 0, i;
    bool reflection = entry->packet_reflected_matrix_mask != format->reflected_matrix_mask;
    bool changed = false;
    bool aligned;
    if (packet->indexed) return shape_packet_indexed_write(entry, context, format, geometry, false);
    shape_topology_cursor(&cursor, entry, stride + 2, 0);
    if (geometry) shape_retarget_prepare_warp(context);
    for (i = 0; i < 8; ++i) if (format->tex_matrix_mask & (1 << i)) ++selectors;
    aligned = (selectors & 3U) == 0;
    /* Every clipped triangle belongs to one source cell. Decide once for its
     * three vertices, preserving triangle order and each vertex's attributes. */
    for (vertex = 0; vertex < packet->vertices; vertex += 3) {
        const u8* source = shape_topology_next(&cursor);
        u16 cell_index = shape_u16(source);
        bool deform = geometry && retarget_changed[cell_index];
        const ShapeWarp* warp = &retarget_warp[cell_index];
        unsigned int corner;
        if (entry->topology_indexed && deform && prepared != cursor.block) {
            shape_warp_block(cursor.block, format, true);
            prepared = cursor.block;
        }
        if (!deform && !reflection) {
            shape_topology_next(&cursor); shape_topology_next(&cursor);
            output += 3 * stride;
            continue;
        }
        if (deform && !entry->topology_indexed && format->normal_count)
            shape_retarget_prepare_normal(cell_index);
        for (corner = 0; corner < 3; ++corner, output += stride) {
            if (corner != 0) source = shape_topology_next(&cursor);
            if (reflection) {
                unsigned int offset = 0;
                for (i = 0; i < 8; ++i) if (format->tex_matrix_mask & (1 << i)) {
                    output[offset] = format->reflected_matrix_mask & (1 << i)
                        ? GX_TEXMTX0 : source[2 + offset];
                    ++offset;
                }
            }
            if (deform) {
                const u8* p;
                f32 x, y, target_x, target_y;
                u8* target;
                if (entry->topology_indexed) {
                    p = shape_scratch.topology.records + cursor.record_index * stride + selectors;
                    target = output + selectors;
                    memcpy(target, p, 8);
                    memcpy(target + 12, p + 12, 4 * format->normal_count);
                    continue;
                }
                p = source + 2 + selectors;
                x = shape_packet_read(&p); y = shape_packet_read(&p);
                target = output + selectors;
                target_x = warp->position[0] * x + warp->position[1] * y + warp->position[2];
                target_y = warp->position[3] * x + warp->position[4] * y + warp->position[5];
                if (aligned) {
                    shape_write_aligned_float(target, target_x);
                    shape_write_aligned_float(target + 4, target_y);
                } else {
                    shape_write_float(target, target_x);
                    shape_write_float(target + 4, target_y);
                }
                p += 4; /* Z is already encoded and does not depend on the cage. */
                target += 12;
                for (i = 0; i < format->normal_count; i += 3) {
                    f32 nx = shape_packet_read(&p), ny = shape_packet_read(&p);
                    f32 nz = shape_packet_read(&p), length;
                    x = warp->normal[0] * nx + warp->normal[1] * ny;
                    y = warp->normal[2] * nx + warp->normal[3] * ny;
                    length = sqrtf(x * x + y * y + nz * nz);
                    if (length > 0.000001F) { x /= length; y /= length; nz /= length; }
                    if (aligned) {
                        shape_write_aligned_float(target, x);
                        shape_write_aligned_float(target + 4, y);
                        shape_write_aligned_float(target + 8, nz);
                    } else {
                        shape_write_float(target, x); shape_write_float(target + 4, y);
                        shape_write_float(target + 8, nz);
                    }
                    target += 12;
                }
                grCustomShapeRenderWarpedVertices++;
            }
        }
        changed = true;
        grCustomShapeRenderPacketPatchedVertices += 3;
    }
    return changed;
}

static void shape_replay_indexed_range_timed_body(const ShapeCache* entry, ShapeContext* context,
                                       const ShapeFormat* format, u32 first, u32 left)
{
    ShapeTopologyCursor cursor;
    const u8* prepared = NULL;
    u32 stride = shape_packet_stride(format), selectors = 0, words, i;
    bool packet = shape_output_mode == SHAPE_OUTPUT_PACKET;
    shape_topology_cursor(&cursor, entry, stride + 2, first);
    for (i = 0; i < 8; ++i) if (format->tex_matrix_mask & (1 << i)) ++selectors;
    words = (stride - selectors) / 4;
    shape_retarget_prepare_warp(context);
    while (left != 0) {
        u32 count = left > 65535 ? 65535 : left, vertex;
        if (packet) {
            *shape_output++ = GX_TRIANGLES | GX_VTXFMT0;
            *shape_output++ = count >> 8; *shape_output++ = count;
        } else GXBegin(GX_TRIANGLES, GX_VTXFMT0, count);
        for (vertex = 0; vertex < count; ++vertex) {
            const u8* p;
            shape_topology_next(&cursor);
            if (prepared != cursor.block) {
                shape_warp_block(cursor.block, format, false);
                prepared = cursor.block;
            }
            p = shape_scratch.topology.records + cursor.record_index * stride;
            if (packet) {
                memcpy(shape_output, p, stride); shape_output += stride;
                continue;
            }
            for (i = 0; i < selectors; ++i) GXTexCoord1u8(*p++);
            for (i = 0; i < words; ++i, p += 4) GXParam1u32(shape_packet_word(p));
        }
        shape_output_vertices += count;
        if (!packet) GXEnd();
        left -= count;
    }
}

static void shape_replay_indexed_range(const ShapeCache* entry, ShapeContext* context, const ShapeFormat* format, u32 first, u32 left)
{
    u32 started = OSGetTick();
    grCustomShapeRenderIndexedReplayCalls++;
    shape_replay_indexed_range_timed_body(entry, context, format, first, left);
    grCustomShapeRenderIndexedReplayTicks += OSGetTick() - started;
}

/* Replay already clipped topology without reconstructing ShapeVertex or
 * converting immutable colors/UVs back through floats. The native FIFO accepts
 * their original big-endian words verbatim, including unaligned source data.
 * Prefix creation uses the same coefficients as later fenced retargets. */
static void shape_replay_range(const ShapeCache* entry, ShapeContext* context,
                              const ShapeFormat* format, u32 first, u32 left)
{
    u32 stride = shape_topology_stride(format), selectors = 0, static_words;
    ShapeTopologyCursor cursor;
    unsigned int i;
    bool packet = shape_output_mode == SHAPE_OUTPUT_PACKET;
    if (entry->topology_indexed) {
        shape_replay_indexed_range(entry, context, format, first, left);
        return;
    }
    shape_topology_cursor(&cursor, entry, stride, first);
    for (i = 0; i < 8; ++i) if (format->tex_matrix_mask & (1 << i)) ++selectors;
    static_words = (stride - 2 - selectors - 12 - 4 * format->normal_count) / 4;
    shape_retarget_prepare_warp(context);
    while (left != 0) {
        u32 count = left > 65535 ? 65535 : left;
        u32 vertex;
        if (packet) {
            *shape_output++ = GX_TRIANGLES | GX_VTXFMT0;
            *shape_output++ = count >> 8;
            *shape_output++ = count;
        } else GXBegin(GX_TRIANGLES, GX_VTXFMT0, count);
        /* Clipping emits complete triangles in a single source cell. */
        for (vertex = 0; vertex < count; vertex += 3) {
            const u8* p = shape_topology_next(&cursor);
            const ShapeWarp* warp = &retarget_warp[shape_u16(p)];
            unsigned int corner;
            if (format->normal_count) shape_retarget_prepare_normal(shape_u16(p));
            for (corner = 0; corner < 3; ++corner) {
                f32 x, y, z, source_x, source_y;
                grCustomShapeRenderWarpedVertices++;
                if (corner != 0) p = shape_topology_next(&cursor);
                p += 2;
                for (i = 0; i < 8; ++i) if (format->tex_matrix_mask & (1 << i)) {
                    u8 index = format->reflected_matrix_mask & (1 << i)
                        ? GX_TEXMTX0 : *p;
                    ++p;
                    if (packet) *shape_output++ = index;
                    else GXTexCoord1u8(index);
                }
                source_x = shape_packet_read(&p); source_y = shape_packet_read(&p);
                z = shape_packet_read(&p);
                x = warp->position[0] * source_x + warp->position[1] * source_y + warp->position[2];
                y = warp->position[3] * source_x + warp->position[4] * source_y + warp->position[5];
                if (packet) {
                    shape_fifo_float(x); shape_fifo_float(y); shape_fifo_float(z);
                } else GXPosition3f32(x, y, z);
                for (i = 0; i < format->normal_count; i += 3) {
                    f32 nx = shape_packet_read(&p), ny = shape_packet_read(&p);
                    f32 nz = shape_packet_read(&p), length;
                    x = warp->normal[0] * nx + warp->normal[1] * ny;
                    y = warp->normal[2] * nx + warp->normal[3] * ny;
                    length = sqrtf(x * x + y * y + nz * nz);
                    if (length > 0.000001F) { x /= length; y /= length; nz /= length; }
                    if (packet) {
                        shape_fifo_float(x); shape_fifo_float(y); shape_fifo_float(nz);
                    } else GXNormal3f32(x, y, nz);
                }
                for (i = 0; i < static_words; ++i, p += 4) {
                    if (packet) {
                        u8* output = shape_output;
                        output[0] = p[0]; output[1] = p[1];
                        output[2] = p[2]; output[3] = p[3];
                        shape_output = output + 4;
                    } else GXParam1u32(shape_packet_word(p));
                }
            }
        }
        shape_output_vertices += count;
        if (!packet) GXEnd();
        left -= count;
    }
}

static ShapePacket* shape_packet_allocate(ShapeCache* entry, const ShapeFormat* format,
                                         bool complete)
{
    ShapePacket* packet;
    /* Charge alignment, the heap header and a possible absorbed remainder. */
    u32 overhead = ((sizeof(ShapePacket) + 31U + 31U) & ~31U) + 64U;
    u32 available = SHAPE_PACKET_LIMIT - grCustomShapeRenderPacketBytes;
    u32 stride = shape_packet_stride(format);
    u32 vertices = 0, length = 0, storage = 0, bytes, palette_count = 0;
    u32 indexed;
    if (available <= overhead + SHAPE_PACKET_HEADER_BYTES + 31U) return NULL;
    indexed = 0;
#ifndef TARGET_PC
    indexed = shape_packet_indexed_layout(entry, format, available, overhead,
                                          &vertices, &length, &storage);
    if (format->affine_packet) {
        u32 affine_vertices, affine_length, affine_storage, affine_palette;
        if (shape_packet_affine_layout(entry, format, available, overhead,
            &affine_vertices, &affine_length, &affine_storage, &affine_palette) &&
            (!indexed || affine_vertices > vertices ||
             (affine_vertices == vertices && affine_storage < storage))) {
            indexed = format->normal_count == 3 ? SHAPE_PACKET_AFFINE_NORMAL : SHAPE_PACKET_AFFINE;
            vertices = affine_vertices; length = affine_length; storage = affine_storage;
            palette_count = affine_palette;
        }
    }
#endif
    /* Aurora's array-base opcode contains a 64-bit pointer and size. The
     * console CP stream cannot describe that; retain canonical CPU-warped
     * packets, which contain positions/normals directly and no host pointers. */
    if (!indexed) {
        vertices = (available - overhead - SHAPE_PACKET_HEADER_BYTES - 31U) / stride;
        if (vertices > entry->vertices) vertices = entry->vertices;
        if (vertices > 65535U) vertices = 65535U;
        vertices -= vertices % 3U;
        if (vertices == 0) return NULL;
        storage = length = (SHAPE_PACKET_HEADER_BYTES + vertices * stride + 31U) & ~31U;
    }
    /* Recovery never allocates another partial prefix or releases a working
     * packet to make room. Its full replacement must fit alongside the old. */
    if (complete && vertices != entry->vertices) return NULL;
    bytes = overhead + storage;
    packet = OSAllocFromHeap(HSD_GetHeap(), bytes - 64U);
    if (packet == NULL) return NULL;
    packet->next = NULL;
    packet->heap = HSD_GetHeap();
    packet->bytes = bytes;
    packet->length = length;
    packet->storage_length = storage;
    packet->vertices = vertices;
    packet->indexed = indexed;
    packet->palette_count = palette_count;
    packet->submitted_epoch = shape_packet_epoch - 1U;
    packet->initialized = 0;
    grCustomShapeRenderPacketBytes += bytes;
    return packet;
}

static bool shape_packet_initialize(ShapeCache* entry, ShapeContext* context,
                                     const ShapeFormat* format)
{
    ShapePacket* packet = entry->packet;
    if (packet->indexed >= SHAPE_PACKET_AFFINE) {
        if (!shape_packet_affine_write(entry, context, format, true)) return false;
    } else if (packet->indexed) {
        shape_packet_indexed_write(entry, context, format, true, true);
    } else {
        shape_output = shape_packet_data(packet);
        memset(shape_output, 0, packet->length);
        shape_output_mode = SHAPE_OUTPUT_PACKET;
        *shape_output++ = 0;
        shape_replay_range(entry, context, format, 0, packet->vertices);
        shape_output_mode = SHAPE_OUTPUT_IMMEDIATE;
    }
    packet->initialized = 1;
    return true;
}

/* A prefix admitted under temporary pressure can outlive that pressure.
 * Retry one eligible mesh per draw batch, with the existing per-entry delay.
 * This applies to settled packets too and keeps both allocations charged until
 * the replacement is fully initialized for the current target and view. */
static void shape_packet_try_grow(ShapeCache* entry, ShapeContext* context,
                                  const ShapeFormat* format)
{
    ShapePacket* previous = entry->packet;
    ShapePacket* replacement;
    ShapeSnapshot* snapshot;
    u32 flushed = entry->topology_flushed;
    if (shape_packet_growth_started || previous == NULL ||
        !previous->initialized || previous->vertices >= entry->vertices ||
        previous->submitted_epoch == shape_packet_epoch ||
        (previous->indexed >= SHAPE_PACKET_AFFINE && !format->affine_packet) ||
        shape_cache_frame - entry->packet_retry_frame < SHAPE_CACHE_RETRY_FRAMES) return;
    shape_packet_growth_started = true;
    entry->packet_retry_frame = shape_cache_frame;
    replacement = shape_packet_allocate(entry, format, true);
    if (replacement == NULL) return;
    snapshot = shape_snapshot_acquire(&context->shape);
    if (snapshot == NULL) {
        shape_packet_free(replacement);
        return;
    }
    entry->packet = replacement;
    if (shape_context_cells(context) == 0 ||
        !shape_packet_initialize(entry, context, format)) {
        entry->packet = previous;
        entry->topology_flushed = flushed;
        shape_snapshot_release(snapshot);
        shape_packet_free(replacement);
        return;
    }
    DCStoreRange(shape_packet_data(replacement), replacement->storage_length);
    shape_snapshot_release(entry->snapshot);
    entry->snapshot = snapshot;
    entry->packet_reflected_matrix_mask = format->reflected_matrix_mask;
    shape_packet_release(previous);
    ++grCustomShapeRenderPacketBuilds;
}

static bool shape_replay(ShapeCache* entry, ShapeContext* context,
                         const ShapeFormat* format)
{
    ShapePacket* packet = entry->packet;
    bool ready;
    bool have_cells = false;
    u32 first = 0;
    if (packet != NULL && packet->vertices < entry->vertices) {
        shape_packet_try_grow(entry, context, format);
        packet = entry->packet;
    }
    ready = packet != NULL && packet->initialized &&
        (packet->indexed < SHAPE_PACKET_AFFINE ||
         (format->affine_packet && shape_bytes_equal(packet->to_view, context->to_view, sizeof(Mtx)))) &&
        entry->packet_reflected_matrix_mask == format->reflected_matrix_mask &&
        grCustomEditShapeEqual(&entry->snapshot->shape, &context->shape);
    if (!ready) {
        /* A second transparent pass can request another target/material before
         * the first pass's list has been consumed. Leave that list immutable;
         * the ordinary immediate renderer handles this pass correctly. */
        if (packet == NULL || (packet->submitted_epoch != shape_packet_epoch &&
            (packet->indexed < SHAPE_PACKET_AFFINE || format->affine_packet))) {
            if (packet == NULL && (!entry->packet_rejected ||
                shape_cache_frame - entry->packet_retry_frame >= SHAPE_CACHE_RETRY_FRAMES)) {
                packet = shape_packet_allocate(entry, format, false);
                entry->packet = packet;
                entry->packet_rejected = packet == NULL;
                entry->packet_retry_frame = shape_cache_frame;
            }
            if (packet != NULL) {
                bool changed;
                ShapeSnapshot* next_snapshot = shape_snapshot_acquire(&context->shape);
                u32 flush_start = 0, flush_end = packet->storage_length;
                if (next_snapshot == NULL) goto cpu_replay;
                if (packet->indexed >= SHAPE_PACKET_AFFINE) {
                    if (shape_context_cells(context) == 0) { shape_snapshot_release(next_snapshot); return false; }
                    have_cells = true;
                    if (packet->initialized) flush_start = (u32) (shape_affine_matrices(packet) - shape_packet_data(packet));
                    if (!shape_packet_affine_write(entry, context, format, !packet->initialized)) {
                        packet->initialized = 0;
                        /* Precomposition can overflow even when applying the
                         * two finite transforms sequentially remains valid.
                         * No GX command has consumed this new palette. */
                        ++grCustomShapeRenderPacketFallbacks;
                        shape_snapshot_release(next_snapshot);
                        goto cpu_replay;
                    }
                    packet->initialized = 1;
                    changed = true;
                } else if (packet->initialized) {
                    bool geometry = !grCustomEditShapeEqual(&entry->snapshot->shape, &context->shape);
                    if (packet->indexed) {
                        bool reflection = entry->packet_reflected_matrix_mask != format->reflected_matrix_mask;
                        if (!reflection) flush_start = packet->length;
                        else if (!geometry) flush_end = packet->length;
                    }
                    if (geometry) {
                        if (!(context->profile == NULL ?
                            shape_retarget_cells(&entry->snapshot->shape, &context->shape) :
                            shape_retarget_artwork_cells(&entry->snapshot->shape, &context->shape, context->profile, context->artwork))) { shape_snapshot_release(next_snapshot); return false; }
                        have_cells = true;
                    }
                    changed = shape_packet_retarget(entry, context, format, geometry);
                } else {
                    if (shape_context_cells(context) == 0) { shape_snapshot_release(next_snapshot); return false; }
                    have_cells = true;
                    shape_packet_initialize(entry, context, format);
                    changed = true;
                }
                if (changed) DCStoreRange(shape_packet_data(packet) + flush_start, flush_end - flush_start);
                shape_snapshot_release(entry->snapshot);
                entry->snapshot = next_snapshot;
                entry->packet_reflected_matrix_mask = format->reflected_matrix_mask;
                grCustomShapeRenderPacketBuilds++;
                ready = true;
            }
        }
    } else grCustomShapeRenderPacketHits++;
    if (ready) {
        if (packet->indexed) shape_packet_descriptors(format, GX_INDEX8);
        if (packet->indexed >= SHAPE_PACKET_AFFINE) GXSetVtxDesc(GX_VA_PNMTXIDX, GX_DIRECT);
        GXCallDisplayList(shape_packet_data(packet), packet->length);
        if (packet->indexed >= SHAPE_PACKET_AFFINE) {
            /* Even a full prefix must leave the component matrix installed
             * for later passes and for an ordinary CPU-warped suffix. */
            GXSetVtxDesc(GX_VA_PNMTXIDX, GX_NONE);
            GXSetCurrentMtx(GX_PNMTX0);
            GXLoadPosMtxImm(context->to_view, GX_PNMTX0);
            if (packet->indexed == SHAPE_PACKET_AFFINE_NORMAL) {
                Mtx normal;
                HSD_MtxInverseTranspose(context->to_view, normal);
                GXLoadNrmMtxImm(normal, GX_PNMTX0);
            }
            grCustomShapeRenderAffinePacketVertices += packet->vertices;
        }
        if (packet->indexed) {
            shape_packet_descriptors(format, GX_DIRECT);
            entry->submitted_epoch = shape_packet_epoch;
        }
        packet->submitted_epoch = shape_packet_epoch;
        shape_packet_submitted = true;
        first = packet->vertices;
        grCustomShapeRenderPacketVertices += first;
    } else grCustomShapeRenderPacketFallbacks++;
cpu_replay:
    if (first < entry->vertices) {
        if (!have_cells && shape_context_cells(context) == 0) return false;
        shape_replay_range(entry, context, format, first, entry->vertices - first);
    }
    grCustomShapeRenderTriangles += entry->vertices / 3;
    return true;
}

/* Retain exact bytes, not only pointers or hashes. This catches in-place
 * changes to a shared display list, indexed positions, colors, normals or UVs. */
/* Count/write exact referenced source runs. Display bytes and descriptors are
 * always compared first, so a changed index cannot redirect these owned spans.
 * Construction uses the idle source/topology scratch, never retained storage. */
typedef char ShapeSourceBitmapFits[sizeof(shape_scratch) >= 8192 ? 1 : -1];
static bool shape_source_snapshot(HSD_PObj* pobj, const ShapeFormat* format,
                                  u8* output, u16* descriptors, u32* total)
{
    unsigned int i, source_offset = 0;
    u32 display = (u32) pobj->n_display << 5;
    u8* bitmap = (u8*) &shape_scratch;
    for (i = 0; i < 27 && pobj->verts[i].attr != GX_VA_NULL; ++i) {}
    if (i == 27 || display > SHAPE_CACHE_LIMIT) goto fail;
    *descriptors = i + 1; *total = display;
    if (output != NULL) { memcpy(output, pobj->display, display); output += display; }
    for (i = 0; i < *descriptors; ++i) {
        const HSD_VtxDescList* d = &pobj->verts[i];
        u32 minimum = 65536U, maximum = 0, runs = 0, bytes = 4, width = 0;
        bool contiguous = false;
        if (d->attr != GX_VA_NULL && (d->attr_type == GX_INDEX8 || d->attr_type == GX_INDEX16)) {
            HSD_VtxDescList direct = *d;
            const u8* p = pobj->display;
            const u8* end = p + display;
            u32 indices = 1, index_width = d->attr_type == GX_INDEX16 ? 2 : 1, index;
            direct.attr_type = GX_DIRECT;
            if ((d->attr == GX_VA_NRM || d->attr == GX_VA_NBT) && d->comp_cnt == GX_NRM_NBT3) {
                indices = 3; direct.comp_cnt = GX_NRM_XYZ;
            }
            width = shape_attribute_size(&direct);
            memset(bitmap, 0, 8192);
            while (p < end) {
                u32 count, vertex;
                if (*p == 0) { ++p; continue; }
                count = shape_u16(p + 1); p += 3;
                for (vertex = 0; vertex < count; ++vertex, p += format->stride) {
                    u32 n;
                    for (n = 0; n < indices; ++n) {
                        const u8* at = p + source_offset + n * index_width;
                        index = index_width == 2 ? shape_u16(at) : *at;
                        if (d->stride != 0 && index > (SHAPE_CACHE_LIMIT - width) / d->stride) goto fail;
                        bitmap[index >> 3] |= 1U << (index & 7U);
                        if (index < minimum) minimum = index;
                        if (index > maximum) maximum = index;
                    }
                }
            }
            index = minimum;
            while (index <= maximum) {
                u32 first = index, count;
                while (index <= maximum && (bitmap[index >> 3] & (1U << (index & 7U))) && index - first < 65535U) ++index;
                count = index - first;
                if (count) { ++runs; bytes += 4 + (count - 1) * d->stride + width; }
                else ++index;
            }
            if (minimum <= maximum && maximum - minimum < 65535U &&
                8 + (maximum - minimum) * d->stride + width <= bytes) {
                contiguous = true; runs = 1;
                bytes = 8 + (maximum - minimum) * d->stride + width;
            }
        }
        if (bytes > SHAPE_CACHE_LIMIT - *total) goto fail;
        *total += bytes;
        if (output != NULL) {
            u32 index = minimum;
            output[0] = runs >> 8; output[1] = runs;
            output[2] = width >> 8; output[3] = width; output += 4;
            while (index <= maximum) {
                u32 first = index, count, length;
                if (contiguous) index = maximum + 1;
                else while (index <= maximum && (bitmap[index >> 3] & (1U << (index & 7U))) && index - first < 65535U) ++index;
                count = index - first;
                if (!count) { ++index; continue; }
                length = (count - 1) * d->stride + width;
                output[0] = first >> 8; output[1] = first;
                output[2] = count >> 8; output[3] = count; output += 4;
                memcpy(output, GR_CUSTOM_DP(u8, d->vertex) + first * d->stride, length);
                output += length;
            }
        }
        if (d->attr != GX_VA_NULL) source_offset += shape_attribute_size(d);
    }
    /* stage_begin is called after topology_begin; do not leave bitmap bits in
     * the record hash when its count stream starts. */
    memset(shape_scratch.topology.hash, 0, sizeof(shape_scratch.topology.hash));
    return true;
fail:
    memset(shape_scratch.topology.hash, 0, sizeof(shape_scratch.topology.hash));
    return false;
}

/* Equality only: the SDK memcmp compares one byte at a time. Aligned loads
 * retain exact source validation without reading beyond either recorded span.
 * memcpy avoids aliasing arbitrary position/normal/descriptor storage. */
static bool shape_bytes_equal(const void* left, const void* right, u32 bytes)
{
    const u8* a = left;
    const u8* b = right;
    uintptr_t different = (uintptr_t) a ^ (uintptr_t) b;
    if ((different & 1) == 0) {
        if (bytes != 0 && ((uintptr_t) a & 1) != 0) {
            if (*a++ != *b++) return false;
            --bytes;
        }
        if ((different & 2) == 0) {
            if (bytes >= 2 && ((uintptr_t) a & 2) != 0) {
                u16 x, y;
                SHAPE_EQUAL_COPY(&x, a, sizeof(x));
                SHAPE_EQUAL_COPY(&y, b, sizeof(y));
                if (x != y) return false;
                a += 2; b += 2; bytes -= 2;
            }
            while (bytes >= 16) {
                u32 x, y;
                SHAPE_EQUAL_COPY(&x, a + 0, sizeof(x));
                SHAPE_EQUAL_COPY(&y, b + 0, sizeof(y));
                if (x != y) return false;
                SHAPE_EQUAL_COPY(&x, a + 4, sizeof(x));
                SHAPE_EQUAL_COPY(&y, b + 4, sizeof(y));
                if (x != y) return false;
                SHAPE_EQUAL_COPY(&x, a + 8, sizeof(x));
                SHAPE_EQUAL_COPY(&y, b + 8, sizeof(y));
                if (x != y) return false;
                SHAPE_EQUAL_COPY(&x, a + 12, sizeof(x));
                SHAPE_EQUAL_COPY(&y, b + 12, sizeof(y));
                if (x != y) return false;
                a += 16; b += 16; bytes -= 16;
            }
            while (bytes >= 4) {
                u32 x, y;
                SHAPE_EQUAL_COPY(&x, a, sizeof(x));
                SHAPE_EQUAL_COPY(&y, b, sizeof(y));
                if (x != y) return false;
                a += 4; b += 4; bytes -= 4;
            }
        }
        while (bytes >= 2) {
            u16 x, y;
            SHAPE_EQUAL_COPY(&x, a, sizeof(x));
            SHAPE_EQUAL_COPY(&y, b, sizeof(y));
            if (x != y) return false;
            a += 2; b += 2; bytes -= 2;
        }
    }
    while (bytes != 0) {
        if (*a++ != *b++) return false;
        --bytes;
    }
    return true;
}

#undef SHAPE_EQUAL_COPY

/* This contract is granted only by the palette loader. Do not infer immutable
 * bytes from a PObj pointer, static pose or absence of animation alone. */
static bool shape_source_archive_live(const ShapeContext* context)
{
    GrCustomShapeRenderSourceArchive live;
    if (context->source_archive.generation == 0) return false;
    memset(&live, 0, sizeof(live));
    return grCustomMetaGetShapeSourceArchive(context->shape_owner, &live) &&
        memcmp(&live, &context->source_archive, sizeof(live)) == 0;
}

static bool shape_source_archive_span(const GrCustomShapeRenderSourceArchive* archive,
    const void* data, u32 offset, u32 bytes)
{
    uintptr_t base = (uintptr_t) archive->data;
    uintptr_t at = (uintptr_t) data;
    uintptr_t end = base + archive->bytes;
    if (archive->generation == 0 || base == 0 || archive->bytes == 0 || end < base ||
        at < base || at > end || offset > end - at) return false;
    at += offset;
    return bytes <= end - at;
}

static bool shape_source_archive_member(const GrCustomShapeRenderSourceArchive* archive,
    HSD_PObj* pobj)
{
    HSD_JObj* joint = HSD_JObjGetCurrent();
    HSD_JObj* ancestor = joint;
    HSD_DObj* dobj;
    u32 remaining = 1024;
    if (archive->root == NULL || HSD_POBJ_METHOD(pobj) != &hsdPObj ||
        pobj_type(pobj) == POBJ_SHAPEANIM) return false;
    while (ancestor != NULL && remaining-- != 0) {
        if (HSD_JOBJ_METHOD(ancestor) != &hsdJObj) return false;
        if (ancestor == archive->root) break;
        if (ancestor->flags & JOBJ_INSTANCE) return false;
        ancestor = ancestor->parent;
    }
    if (ancestor != archive->root) return false;
    remaining = 1024;
    for (dobj = HSD_JObjGetDObj(joint); dobj != NULL && remaining != 0; dobj = dobj->next) {
        HSD_PObj* source;
        --remaining;
        for (source = dobj->pobj; source != NULL && remaining != 0; source = source->next) {
            if (source == pobj) return true;
            --remaining;
        }
    }
    return false;
}

/* Walk the already validated, owned sparse snapshot once. NBT3 has one run
 * for each independently referenced normal index; direct fields live in the
 * display list. Every span is checked by subtraction before pointer addition. */
static bool shape_source_archive_certify(const ShapeCache* entry, HSD_PObj* pobj,
    const ShapeContext* context)
{
    const GrCustomShapeRenderSourceArchive* archive = &context->source_archive;
    const u8* p = shape_cache_data(entry);
    const u8* end = p + entry->source_bytes;
    u32 display = (u32) pobj->n_display << 5;
    unsigned int i;
    if (!shape_source_archive_live(context) ||
        !shape_source_archive_member(archive, pobj) ||
        !shape_source_archive_span(archive, pobj->verts, 0,
            entry->descriptor_count * sizeof(HSD_VtxDescList)) ||
        !shape_source_archive_span(archive, pobj->display, 0, display) ||
        display > entry->source_bytes) return false;
    p += display;
    for (i = 0; i < entry->descriptor_count; ++i) {
        u32 runs, width, run;
        if ((uintptr_t) (end - p) < 4) return false;
        runs = shape_u16(p); width = shape_u16(p + 2); p += 4;
        for (run = 0; run < runs; ++run) {
            u32 first, count, stride = pobj->verts[i].stride, length, offset;
            if ((uintptr_t) (end - p) < 4) return false;
            first = shape_u16(p); count = shape_u16(p + 2); p += 4;
            if (count == 0 || (stride != 0 &&
                (first > 0xFFFFFFFFU / stride || (count - 1U) > (0xFFFFFFFFU - width) / stride))) return false;
            offset = first * stride; length = (count - 1U) * stride + width;
            if (length > (uintptr_t) (end - p) ||
                !shape_source_archive_span(archive, GR_CUSTOM_DP(u8, pobj->verts[i].vertex), offset, length)) return false;
            p += length;
        }
    }
    return true;
}

static bool shape_source_equal_timed_body(const ShapeCache* entry, HSD_PObj* pobj,
    const ShapeContext* context)
{
    const u8* p = shape_cache_data(entry);
    u32 display_bytes = (u32) pobj->n_display << 5;
    unsigned int i;
    for (i = 0; i < 27 && pobj->verts[i].attr != GX_VA_NULL; ++i) {}
    if (i + 1 != entry->descriptor_count) return false;
    if (entry->display_blocks != pobj->n_display ||
        !shape_bytes_equal(shape_cache_descriptors(entry), pobj->verts,
                           entry->descriptor_count * sizeof(HSD_VtxDescList))) return false;
    if (context != NULL && entry->source_generation != 0) {
        const GrCustomShapeRenderSourceArchive* archive = &context->source_archive;
        if (!shape_source_archive_live(context) || archive->generation != entry->source_generation ||
            pobj->display != entry->source_display ||
            !shape_source_archive_member(archive, pobj) ||
            !shape_source_archive_span(archive, pobj->verts, 0,
                entry->descriptor_count * sizeof(HSD_VtxDescList))) return false;
        ++grCustomShapeRenderImmutableSourceHits;
        return true;
    }
    if (!shape_bytes_equal(p, pobj->display, display_bytes)) return false;
    p += display_bytes;
    for (i = 0; i < entry->descriptor_count; ++i) {
        u32 runs = shape_u16(p), width = shape_u16(p + 2), run;
        p += 4;
        for (run = 0; run < runs; ++run) {
            u32 first = shape_u16(p), count = shape_u16(p + 2);
            u32 length = (count - 1U) * pobj->verts[i].stride + width;
            p += 4;
            if (!shape_bytes_equal(p, GR_CUSTOM_DP(u8, pobj->verts[i].vertex) +
                first * pobj->verts[i].stride, length)) return false;
            p += length;
        }
    }
    return true;
}

static bool shape_source_equal_archived(const ShapeCache* entry, HSD_PObj* pobj,
    const ShapeContext* context)
{
    bool result;
    u32 started = OSGetTick();
    grCustomShapeRenderSourceCalls++;
    result = shape_source_equal_timed_body(entry, pobj, context);
    grCustomShapeRenderSourceTicks += OSGetTick() - started;
    return result;
}

static bool shape_cache_matches(const ShapeCache* entry, HSD_PObj* pobj,
    HSD_JObj* joint, const ShapeContext* context, int matrices)
{
    /* Most list candidates differ at the first pointer. Explicit exits keep
     * MWCC from materializing every later predicate into boolean temporaries. */
    if (entry->pobj != pobj) return false;
    if (entry->joint != joint) return false;
    if (entry->profile != context->profile) return false;
    if (entry->artwork != context->artwork) return false;
    if (entry->matrix_count != matrices) return false;
    if (!shape_bytes_equal(shape_cache_matrices(entry), pose,
                           matrices * sizeof(Mtx))) return false;
    if (!shape_bytes_equal(entry->bounds, context->bounds,
                           sizeof(entry->bounds))) return false;
    if (!shape_topology_equal(&entry->snapshot->shape,
                              &context->shape)) return false;
    return shape_source_equal_archived(entry, pobj, context);
}

static ShapeCache* shape_cache_find_timed_body(HSD_PObj* pobj, ShapeContext* context, int matrices)
{
    HSD_JObj* joint = HSD_JObjGetCurrent();
    unsigned int slot = shape_cache_hint_cursor;
    u32 candidates = 0;
    ShapeCache* hinted = NULL;
    ShapeCache* entry;
    if (slot < SHAPE_CACHE_HINT_COUNT) {
        shape_cache_hint_cursor = slot + 1;
        hinted = shape_cache_hint[slot];
    }
    entry = hinted;
    if (entry != NULL) {
        ++candidates;
        if (entry->pobj == pobj && entry->joint == joint &&
            shape_cache_matches(entry, pobj, joint, context, matrices)) {
            ++grCustomShapeRenderLookupHintHits;
            goto found;
        }
    }
    for (entry = shape_cache; entry != NULL; entry = entry->next) {
        /* Do not repeat a failed full source comparison on list fallback. */
        if (entry == hinted) continue;
        ++candidates;
        /* Keep cheap identity rejection outside the full validation helper
         * even when the compiler chooses not to inline that helper. */
        if (entry->pobj != pobj) continue;
        if (entry->joint != joint) continue;
        if (shape_cache_matches(entry, pobj, joint, context, matrices)) {
            if (slot < SHAPE_CACHE_HINT_COUNT) shape_cache_hint[slot] = entry;
            goto found;
        }
    }
    if (slot < SHAPE_CACHE_HINT_COUNT) shape_cache_hint[slot] = NULL;
    grCustomShapeRenderLookupCandidates += candidates;
    return NULL;
found:
    grCustomShapeRenderLookupCandidates += candidates;
    /* Optional preview warming has no authoritative archive owner. Only
     * promote its retained source after the real draw matched every byte and
     * the current owner proves the entire source belongs to its live archive. */
    if (!context->warm_only && entry->source_generation == 0 &&
        context->source_archive.generation != 0 &&
        shape_source_archive_certify(entry, pobj, context)) {
        entry->source_generation = context->source_archive.generation;
        entry->source_display = pobj->display;
    }
    entry->stamp = ++shape_cache_stamp;
    entry->used_render = shape_cache_render;
    return entry;
}

static ShapeCache* shape_cache_find(HSD_PObj* pobj, ShapeContext* context, int matrices)
{
    ShapeCache* result;
    u32 started = OSGetTick();
    grCustomShapeRenderLookupCalls++;
    result = shape_cache_find_timed_body(pobj, context, matrices);
    grCustomShapeRenderLookupTicks += OSGetTick() - started;
    return result;
}

/* A continuously animated pose should not pay both count and fill passes on
 * every frame. Once an existing mesh moves, require one settled frame before
 * admitting its new pose. The live uncached path remains authoritative. */
static bool shape_cache_pose_settled(HSD_PObj* pobj, int matrices)
{
    ShapeCache* entry;
    for (entry = shape_cache; entry != NULL; entry = entry->next) {
        if (entry->pobj != pobj || entry->joint != HSD_JObjGetCurrent()) continue;
        if (entry->matrix_count == matrices &&
            memcmp(shape_cache_matrices(entry), pose, matrices * sizeof(Mtx)) == 0) return true;
        if (entry->pending_matrix_count == matrices &&
            memcmp(entry->pending_matrices, pose, matrices * sizeof(Mtx)) == 0)
            return entry->pending_frame != shape_cache_frame;
        if (matrices < 1 || matrices > 10) return false;
        if (entry->pending_capacity < matrices) {
            u32 bytes = shape_allocation_bytes(matrices * sizeof(Mtx));
            Mtx* replacement;
            if (bytes > SHAPE_CACHE_LIMIT - grCustomShapeRenderCacheBytes) return false;
            replacement = OSAllocFromHeap(entry->heap, bytes - 64U);
            if (replacement == NULL) return false;
            grCustomShapeRenderCacheBytes += bytes;
            if (entry->pending_matrices != NULL) {
                grCustomShapeRenderCacheBytes -= entry->pending_bytes;
                OSFreeToHeap(entry->heap, entry->pending_matrices);
            }
            entry->pending_matrices = replacement;
            entry->pending_capacity = matrices;
            entry->pending_bytes = bytes;
        }
        memcpy(entry->pending_matrices, pose, matrices * sizeof(Mtx));
        entry->pending_matrix_count = matrices;
        entry->pending_frame = shape_cache_frame;
        return false;
    }
    return true;
}

/* A visible working set can exceed the budget. Keep its useful resident
 * subset instead of evicting every mesh before its next frame. Failed cache
 * constructions retry occasionally; live rendering remains correct meanwhile.
 */
static bool shape_cache_can_admit(HSD_PObj* pobj)
{
    ShapeCache* entry;
    unsigned int i;
    for (i = 0; i < SHAPE_CACHE_REJECT_COUNT; ++i) {
        if (shape_cache_rejected[i].pobj == pobj &&
            shape_cache_rejected[i].joint == HSD_JObjGetCurrent() &&
            shape_cache_frame - shape_cache_rejected[i].frame < SHAPE_CACHE_RETRY_FRAMES)
            return false;
    }
    if (!shape_cache_budget_blocked) return true;
    for (entry = shape_cache; entry != NULL; entry = entry->next) {
        if (shape_cache_render - entry->used_render > 1) {
            shape_cache_budget_blocked = false;
            return true;
        }
    }
    return false;
}

static void shape_cache_reject(HSD_PObj* pobj)
{
    unsigned int i = shape_cache_reject_cursor++ % SHAPE_CACHE_REJECT_COUNT;
    shape_cache_rejected[i].pobj = pobj;
    shape_cache_rejected[i].joint = HSD_JObjGetCurrent();
    shape_cache_rejected[i].frame = shape_cache_frame;
}

static bool shape_cache_evict_oldest(void)
{
    ShapeCache** oldest = NULL;
    ShapeCache** cursor;
    ShapeCache* entry;
    for (cursor = &shape_cache; *cursor != NULL; cursor = &(*cursor)->next) {
        if (shape_cache_render - (*cursor)->used_render <= 1 ||
            (*cursor)->submitted_epoch == shape_packet_epoch) continue;
        if (oldest == NULL || (*cursor)->stamp < (*oldest)->stamp) oldest = cursor;
    }
    if (oldest == NULL) return false;
    entry = *oldest;
    *oldest = entry->next;
    shape_cache_release(entry);
    return true;
}

static void shape_stage_begin(HSD_PObj* pobj, ShapeFormat* format, int matrices)
{
    u32 sources, capacity, overhead, minimum;
    u16 descriptors;
    if (!shape_source_snapshot(pobj, format, NULL, &descriptors, &sources) ||
        sources > SHAPE_CACHE_LIMIT - sizeof(ShapeCache)) return;
    overhead = shape_allocation_bytes(sizeof(ShapeCache) + matrices * sizeof(Mtx) +
        descriptors * sizeof(HSD_VtxDescList) + ((sources + 1U) & ~1U)) +
        shape_allocation_bytes(sizeof(ShapeSnapshot)) + 64U;
    if (overhead >= SHAPE_CACHE_LIMIT) return;
    /* Old source topologies otherwise linger until exact-size admission.
     * Reclaim only the same stale, fenced entries that admission can evict. */
    while (grCustomShapeRenderCacheBytes > SHAPE_CACHE_LIMIT - overhead ||
           (SHAPE_CACHE_LIMIT - grCustomShapeRenderCacheBytes - overhead) / 2U < SHAPE_STAGE_LIMIT) {
        if (!shape_cache_evict_oldest()) break;
    }
    if (grCustomShapeRenderCacheBytes >= SHAPE_CACHE_LIMIT - overhead) return;
    /* Leave room for both the capture and its final exact entry. Captures
     * include block padding; retired entries remain charged and untouched. */
    capacity = (SHAPE_CACHE_LIMIT - grCustomShapeRenderCacheBytes - overhead) / 2U;
    if (capacity > SHAPE_STAGE_LIMIT) capacity = SHAPE_STAGE_LIMIT;
    capacity &= ~31U;
    minimum = (4U + SHAPE_TOPOLOGY_BLOCK_VERTICES +
               shape_topology_limit * shape_topology_stride_bytes + 1U) & ~1U;
    if (capacity < minimum) return;
    shape_stage.heap = HSD_GetHeap();
    shape_stage.data = OSAllocFromHeap(shape_stage.heap, capacity);
    if (shape_stage.data == NULL) {
        bool reclaimed = false;
        /* Budget headroom can still be fragmented in the shared game heap.
         * Retry once after releasing only already-eligible stale entries. */
        while (shape_cache_evict_oldest()) reclaimed = true;
        if (reclaimed) shape_stage.data = OSAllocFromHeap(shape_stage.heap, capacity);
    }
    if (shape_stage.data == NULL) return;
    shape_stage.used = 0;
    shape_stage.overflow = false;
    grCustomShapeRenderStageBytes = capacity;
    grCustomShapeRenderCacheBytes += capacity + 64U;
}

static void shape_stage_copy(ShapeCache* entry, u32 stride)
{
    u8* output = shape_cache_data(entry) + entry->source_bytes;
    if (entry->topology_indexed) {
        memmove(output, shape_stage.data, shape_stage.used);
    } else {
        /* Raw storage can still be smaller than the captured blocks. Expand
         * exact records in their original index order, without clipping again. */
        const u8* block = shape_stage.data;
        const u8* end = block + shape_stage.used;
        while (block < end) {
            u8 record[132];
            unsigned int i;
            for (i = 0; i < shape_topology_block_count(block); ++i) {
                memmove(output, shape_topology_record(block, stride, block[4 + i], record), stride);
                output += stride;
            }
            block += shape_topology_block_bytes(block, stride);
        }
    }
}

static ShapeCache* shape_cache_allocate(HSD_PObj* pobj, ShapeContext* context,
                                         ShapeFormat* format, int matrices,
                                         u32 vertices, u32 topology_bytes)
{
    ShapeCache* entry;
    u32 sources, bytes, payload, stride = shape_topology_stride(format);
    ShapeSnapshot* snapshot;
    u16 descriptors;

    bool indexed = topology_bytes != 0;
    if (matrices < 1 || matrices > 10 ||
        !shape_source_snapshot(pobj, format, NULL, &descriptors, &sources) ||
        sources > SHAPE_CACHE_LIMIT - sizeof(ShapeCache)) return NULL;
    payload = sizeof(ShapeCache) + matrices * sizeof(Mtx) +
        descriptors * sizeof(HSD_VtxDescList);
    /* Common source records have even strides. Keep both raw and indexed
     * topology halfword-aligned even after an odd indexed source snapshot. */
    sources = (sources + 1U) & ~1U;
    if (payload > SHAPE_CACHE_LIMIT ||
        sources > SHAPE_CACHE_LIMIT - payload) return NULL;
    if (!indexed) {
        if (vertices > (SHAPE_CACHE_LIMIT - payload - sources) / stride) return NULL;
        topology_bytes = vertices * stride;
    }
    if (topology_bytes > SHAPE_CACHE_LIMIT - payload - sources) return NULL;
    bytes = shape_allocation_bytes(payload + sources + topology_bytes);
    if (bytes > SHAPE_CACHE_LIMIT) return NULL;
    if (grCustomShapeRenderCacheBytes > SHAPE_CACHE_LIMIT - bytes) {
        u32 available = SHAPE_CACHE_LIMIT - grCustomShapeRenderCacheBytes;
        for (entry = shape_cache; entry != NULL; entry = entry->next)
            if (shape_cache_render - entry->used_render > 1 &&
                entry->submitted_epoch != shape_packet_epoch) available += entry->bytes;
        if (available < bytes) {
            shape_cache_budget_blocked = true;
            return NULL;
        }
    }
    while (grCustomShapeRenderCacheBytes > SHAPE_CACHE_LIMIT - bytes) {
        if (!shape_cache_evict_oldest()) return NULL;
    }
    /* HSD_MemAlloc asserts on exhaustion. This optional acceleration must
     * instead fall back to the original renderer without failing the match. */
    entry = OSAllocFromHeap(HSD_GetHeap(), bytes - 64U);
    if (entry == NULL) {
        ShapeCache** cursor = &shape_cache;
        bool reclaimed = false;
        /* A new topology can fit this cache's byte limit but fail in the
         * shared heap because stale entries divide its free space. Reclaim
         * only entries already eligible for budget eviction, then retry once.
         * Submitted GPU lists retain their separate storage until the fence. */
        while (*cursor != NULL) {
            ShapeCache* stale = *cursor;
            if (shape_cache_render - stale->used_render <= 1) {
                cursor = &stale->next;
                continue;
            }
            *cursor = stale->next;
            if (stale->submitted_epoch != shape_packet_epoch) reclaimed = true;
            shape_cache_release(stale);
        }
        if (reclaimed) entry = OSAllocFromHeap(HSD_GetHeap(), bytes - 64U);
    }
    if (entry == NULL) return NULL;
    /* Reserve the entry while interning its immutable shape. The final caller
     * publishes this charge only after a complete topology has been written. */
    grCustomShapeRenderCacheBytes += bytes;
    snapshot = shape_snapshot_acquire(&context->shape);
    grCustomShapeRenderCacheBytes -= bytes;
    if (snapshot == NULL) { OSFreeToHeap(HSD_GetHeap(), entry); return NULL; }
    memset(entry, 0, sizeof(*entry));
    entry->heap = HSD_GetHeap();
    entry->submitted_epoch = shape_packet_epoch - 1U;
    entry->pobj = pobj; entry->joint = HSD_JObjGetCurrent();
    entry->snapshot = snapshot; entry->profile = context->profile;
    entry->artwork = context->artwork;
    entry->matrix_count = matrices;
    memcpy(entry->bounds, context->bounds, sizeof(entry->bounds));
    memcpy(shape_cache_matrices(entry), pose, matrices * sizeof(Mtx));
    memcpy(shape_cache_descriptors(entry), pobj->verts, descriptors * sizeof(HSD_VtxDescList));
    entry->bytes = bytes; entry->source_bytes = sources; entry->vertices = vertices;
    entry->topology_indexed = indexed;
    entry->normal_min_squared = shape_topology_normal_min;
    entry->normal_max_squared = shape_topology_normal_max;
    entry->display_blocks = pobj->n_display; entry->descriptor_count = descriptors;
    entry->stamp = ++shape_cache_stamp;
    entry->used_render = shape_cache_render;
    if (!shape_source_snapshot(pobj, format, shape_cache_data(entry), &descriptors, &sources)) {
        shape_cache_discard(entry);
        return NULL;
    }
    if (sources != entry->source_bytes) shape_cache_data(entry)[sources] = 0;
    if (shape_source_archive_certify(entry, pobj, context)) {
        entry->source_generation = context->source_archive.generation;
        entry->source_display = pobj->display;
    }
    return entry;
}

/* Count/fill are the only cold passes; no per-vertex timing overhead. */
static bool shape_topology_stream(HSD_PObj* pobj, ShapeFormat* format,
                                  int matrices, int cell_count,
                                  ShapeContext* context, bool fill,
                                  bool indexed)
{
    u32 started = OSGetTick();
    bool result = shape_stream(pobj, format, matrices, cell_count, context);
    if (result && indexed) shape_topology_flush();
    if (fill) {
        ++grCustomShapeRenderFillCalls;
        grCustomShapeRenderFillTicks += OSGetTick() - started;
    } else {
        ++grCustomShapeRenderCountCalls;
        grCustomShapeRenderCountTicks += OSGetTick() - started;
    }
    return result;
}

static bool grCustomShapeRenderDraw_timed_body(HSD_PObj* pobj, Mtx view, Mtx position, u32 mode)
{
    unsigned int token = (mode & GR_CUSTOM_SHAPE_RENDER_TOKEN_MASK) >> 16;
    ShapeContext* context;
    ShapeContext* default_context;
    const GrCustomShapeRenderArtworkBinding* artwork;
    ShapeFormat format;
    ShapeCache* entry = NULL;
    bool cacheable = false, pose_ready = false, warming = false, warm_attempt = false;
    int matrices, cell_count;
    const u8* p;
    const u8* end;
    shape_output_mode = SHAPE_OUTPUT_IMMEDIATE;
    if (shape_cache_generation != lbDvdMainHeapGeneration) grCustomShapeRenderInvalidate();
    if (token == 0) return false;
    if (token > context_count) goto fail;
    context = &contexts[token - 1];
    warming = context->warm_only;
    if (context->warm_preview_owner != NULL &&
        (context->warm_preview_owner != shape_warm_preview_owner ||
         context->warm_preview_revision != shape_warm_preview_revision ||
         !grCustomMetaShapeWarmLive(context->warm_preview_owner))) return false;
    if (!shape_format(pobj, &format)) goto fail;
    if ((pobj->flags & (POBJ_CULLFRONT | POBJ_CULLBACK)) == (POBJ_CULLFRONT | POBJ_CULLBACK)) return true;
    matrices = shape_pose(pobj, view, position, context, &cacheable);
    if (matrices == 0) goto fail;
    pose_ready = true;
    if (shape_cache_render_pending) {
        ++shape_cache_render;
        shape_cache_render_pending = false;
    }
    mode &= ~GR_CUSTOM_SHAPE_RENDER_TOKEN_MASK;
    default_context = context;
    /* A decoded static source pose can satisfy the reviewed family contract
     * independently of whether its exact pose is currently retained. */
    artwork = NULL;
    if (pobj_type(pobj) != POBJ_SHAPEANIM) {
        if (context->warm_preview_owner != NULL)
            artwork = grCustomMetaGetShapeWarmArtworkMeshBinding(
                context->warm_preview_owner, pobj, &context->shape,
                pose, matrices, context->bounds);
        else artwork = grCustomMetaGetShapeArtworkMeshBinding(
            HSD_JObjGetCurrent(), pobj, context->shape_owner, &context->shape,
            pose, matrices, context->bounds);
    }
    if (artwork != NULL) {
        if (shape_artwork_valid(artwork)) {
            memmove(&artwork_context, context, sizeof(artwork_context));
            artwork_context.profile = artwork->profile;
            artwork_context.artwork = artwork;
            context = &artwork_context;
        } else ++grCustomShapeRenderArtworkFallbacks;
    }
    if (cacheable) entry = shape_cache_find(pobj, context, matrices);
    if (entry == NULL && context->artwork != NULL) {
        bool covered = context->warm_preview_owner != NULL
            ? grCustomMetaShapeWarmArtworkMeshSourceValid(context->warm_preview_owner, pobj)
            : grCustomMetaShapeArtworkMeshSourceValid(context->shape_owner, pobj);
        if (covered) {
            if (!grCustomShapeRenderCanDraw(pobj) || !shape_pose_normals(matrices)) goto fail;
            artwork_coverage_check = true;
            covered = shape_stream(pobj, &format, matrices, 0, context);
            artwork_coverage_check = false;
        }
        if (!covered) {
            if (context->warm_preview_owner != NULL) {
                ++grCustomShapeRenderWarmFallbacks;
                return false;
            }
            ++grCustomShapeRenderArtworkFallbacks;
            context = default_context;
            if (cacheable) entry = shape_cache_find(pobj, context, matrices);
        }
    }
    if (entry != NULL) {
        if (warming) { ++grCustomShapeRenderWarmHits; return false; }
        grCustomShapeRenderCacheHits++;
        shape_setup(context, &format, pobj, view, position, mode);
        if (!shape_replay(entry, context, &format)) goto fail;
        goto done;
    }
    if (!shape_pose_normals(matrices)) goto fail;
    if (cacheable) grCustomShapeRenderCacheMisses++;
    if (cacheable && !shape_cache_pose_settled(pobj, matrices)) cacheable = false;
    if (cacheable && !shape_cache_can_admit(pobj)) cacheable = false;
    if (warming) {
        if (!cacheable || shape_warm_started) return false;
        shape_warm_started = warm_attempt = true;
    }
    if (!grCustomShapeRenderCanDraw(pobj)) goto fail;
    cell_count = shape_context_cells(context);
    if (cell_count == 0) goto fail;
    /* Cache counting below already decodes every reference without touching
     * the FIFO. Only uncached draws need a separate validation pass. */
    p = pobj->display; end = p + ((u32) pobj->n_display << 5);
    while (!cacheable && p < end) {
        unsigned int i, count;
        ShapeVertex vertex;
        if (*p == 0) { ++p; continue; }
        count = shape_u16(p + 1); p += 3;
        for (i = 0; i < count; ++i, p += format.stride)
            if (!shape_vertex(pobj, &format, p, matrices, context, &vertex)) goto fail;
    }
    if (cacheable) {
        bool captured;
        shape_output_mode = SHAPE_OUTPUT_INDEX_COUNT; shape_output_vertices = 0;
        shape_topology_begin(shape_topology_stride(&format));
        shape_stage_begin(pobj, &format, matrices);
        if (!shape_topology_stream(pobj, &format, matrices, cell_count, context, false, true)) goto fail;
        captured = shape_stage.data != NULL && !shape_stage.overflow &&
                   shape_stage.used == shape_topology_bytes;
        if (!captured) shape_stage_release();
        /* Unique records gain nothing from indexing. Preserve the old compact
         * layout whenever block headers/indices would make admission worse. */
        if (shape_output_vertices <= SHAPE_CACHE_LIMIT / shape_topology_stride(&format) &&
            shape_topology_bytes >= shape_output_vertices * shape_topology_stride(&format))
            shape_topology_bytes = 0;
        entry = shape_cache_allocate(pobj, context, &format, matrices,
                                     shape_output_vertices, shape_topology_bytes);
        if (entry == NULL && captured) {
            /* Shared-heap pressure from this optional capture must not block
             * an otherwise viable cache. Reuse the completed count after
             * releasing it, then perform the ordinary fill if allocation fits. */
            shape_stage_release();
            captured = false;
            entry = shape_cache_allocate(pobj, context, &format, matrices,
                                         shape_output_vertices, shape_topology_bytes);
        }
        if (captured && entry != NULL) {
            shape_stage_copy(entry, shape_topology_stride(&format));
            ++grCustomShapeRenderStageSuccesses;
        } else ++grCustomShapeRenderStageFallbacks;
        shape_stage_release();
        if (entry == NULL && shape_cache_retired == NULL) shape_cache_reject(pobj);
        if (entry != NULL) {
            if (!captured) {
                shape_output_mode = entry->topology_indexed ?
                    SHAPE_OUTPUT_INDEX_TOPOLOGY : SHAPE_OUTPUT_TOPOLOGY;
                shape_output_vertices = 0;
                if (entry->topology_indexed) shape_topology_begin(shape_topology_stride(&format));
                shape_output = shape_cache_data(entry) + entry->source_bytes;
                if (!shape_topology_stream(pobj, &format, matrices, cell_count, context, true, entry->topology_indexed)) {
                    shape_cache_discard(entry); goto fail;
                }
            }
            entry->next = shape_cache; shape_cache = entry;
            grCustomShapeRenderCacheBytes += entry->bytes;
            shape_output_mode = SHAPE_OUTPUT_IMMEDIATE;
            if (warming) { ++grCustomShapeRenderWarmBuilds; return false; }
            shape_setup(context, &format, pobj, view, position, mode);
            if (!shape_replay(entry, context, &format)) goto fail;
            goto done;
        }
    }
    if (warming) { ++grCustomShapeRenderWarmFallbacks; return false; }
    grCustomShapeRenderCacheFallbacks++;
    shape_output_mode = SHAPE_OUTPUT_IMMEDIATE;
    shape_setup(context, &format, pobj, view, position, mode);
    if (!shape_stream(pobj, &format, matrices, cell_count, context)) {
        /* Never overlay the original after a partially emitted stream. */
        HSD_ClearVtxDesc(); HSD_PObjClearMtxMark(NULL, 0);
        grCustomShapeRenderFailures++; return true;
    }
done:
    if (context->artwork != NULL) ++grCustomShapeRenderArtworkDraws;
    HSD_ClearVtxDesc(); HSD_PObjClearMtxMark(NULL, 0);
    grCustomShapeRenderDraws++;
    return true;
fail:
    artwork_coverage_check = false;
    shape_stage_release();
    shape_output_mode = SHAPE_OUTPUT_IMMEDIATE;
    if (warming) {
        /* One permanently invalid/oversized mesh must not monopolize the
         * optional cold slot. Other source meshes can warm on later frames. */
        if (warm_attempt) shape_cache_reject(pobj);
        ++grCustomShapeRenderWarmFallbacks;
        return false;
    }
    /* A nonfinite rigid pose cannot have passed source decoding or emitted
     * any FIFO vertices. Do not submit the stock NaN display list either. */
    if (pose_ready && shape_source_collapsed(pobj, view, position, context, matrices)) {
        ++grCustomShapeRenderCollapsedSources;
        return true;
    }
    grCustomShapeRenderFailures++;
    return false;
}

bool grCustomShapeRenderDraw(HSD_PObj* pobj, Mtx view, Mtx position, u32 mode)
{
    bool result, budget_blocked = shape_cache_budget_blocked;
    u32 token = (mode & GR_CUSTOM_SHAPE_RENDER_TOKEN_MASK) >> 16;
    bool warming = token != 0 && token <= context_count && contexts[token - 1].warm_only;
    u32 elapsed, started = OSGetTick();
    grCustomShapeRenderDrawCalls++;
    result = grCustomShapeRenderDraw_timed_body(pobj, view, position, mode);
    elapsed = OSGetTick() - started;
    grCustomShapeRenderDrawTicks += elapsed;
    if (warming) {
        ++grCustomShapeRenderWarmCalls;
        grCustomShapeRenderWarmTicks += elapsed;
        if (elapsed > grCustomShapeRenderWarmPeakTicks)
            grCustomShapeRenderWarmPeakTicks = elapsed;
        /* A failed optional warm may refuse that PObj, but must not globally
         * deny smaller later meshes or ordinary first-edit admission. */
        if (!budget_blocked) shape_cache_budget_blocked = false;
    }
    return result;
}
