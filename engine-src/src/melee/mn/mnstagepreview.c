#include "mnstagepreview.h"
#if MELEE_STAGE_BUILDER_MOD
#include <melee/gr/grcustommeta.h>
#include <melee/gr/grcustomeditcard.h>
#include <melee/gr/grcustomshapecollision.h>
#include <sysdolphin/baselib/memory.h>
#include <dolphin/os/OSCache.h>
#include <dolphin/gx/GXTexture.h>
#include <math.h>
#include <string.h>

#define PREVIEW_CACHE_COUNT 24
#define PREVIEW_PIXELS (MN_STAGE_PREVIEW_WIDTH * MN_STAGE_PREVIEW_HEIGHT)
#define PREVIEW_RAD (0.017453292519943295F)

typedef struct PreviewCache {
    void* allocation;
    u16* pixels;
    u32 id, generation, used;
    u16 package;
} PreviewCache;

typedef struct PreviewCanvas {
    u16* pixels;
    f32 left, right, top, bottom, scale, cx, cy;
    u16 segments;
} PreviewCanvas;

static PreviewCache previewCache[PREVIEW_CACHE_COUNT];
static u32 previewClock;
static GrCustomEditOverride previewRecords[GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE];
/* A thumbnail is drawn synchronously into its owned texture; scratch never
 * reaches GX and does not adopt or modify the live stage collision runtime. */
static GrCustomEditShape previewShape;
static GrCustomShapeCollisionSegment previewShapeSegments[GR_CUSTOM_SHAPE_COLLISION_MAX_SEGMENTS];
/* Exported counters permit proving cache invalidation without guest writes. */
volatile u32 mnStagePreviewRenderCount;
volatile u32 mnStagePreviewLastId;

static bool previewFinite(f32 value)
{
    return value == value && value > -10000000.0F && value < 10000000.0F;
}

static void previewPixel(PreviewCanvas* out, int x, int y, u16 color)
{
    int offset;
    if (x < 0 || y < 0 || x >= MN_STAGE_PREVIEW_WIDTH ||
        y >= MN_STAGE_PREVIEW_HEIGHT) return;
    /* GX RGB565 uses row-major 4x4 tiles, not a linear framebuffer. */
    offset = ((y / 4) * (MN_STAGE_PREVIEW_WIDTH / 4) + x / 4) * 16 +
             (y % 4) * 4 + x % 4;
    out->pixels[offset] = color;
}

static void previewSegment(PreviewCanvas* out, f32 x0, f32 y0,
                           f32 x1, f32 y1, u16 color)
{
    int ax, ay, bx, by, dx, dy, steps, i;
    if (!previewFinite(x0) || !previewFinite(y0) ||
        !previewFinite(x1) || !previewFinite(y1)) return;
    if (out->pixels == NULL) {
        if (out->segments == 0) {
            out->left = out->right = x0; out->top = out->bottom = y0;
        }
        if (x0 < out->left) out->left = x0;
        if (x1 < out->left) out->left = x1;
        if (x0 > out->right) out->right = x0;
        if (x1 > out->right) out->right = x1;
        if (y0 < out->bottom) out->bottom = y0;
        if (y1 < out->bottom) out->bottom = y1;
        if (y0 > out->top) out->top = y0;
        if (y1 > out->top) out->top = y1;
        out->segments++;
        return;
    }
    ax = (int) (31.5F + (x0 - out->cx) * out->scale + 0.5F);
    ay = (int) (27.5F - (y0 - out->cy) * out->scale + 0.5F);
    bx = (int) (31.5F + (x1 - out->cx) * out->scale + 0.5F);
    by = (int) (27.5F - (y1 - out->cy) * out->scale + 0.5F);
    dx = bx - ax; dy = by - ay;
    steps = dx < 0 ? -dx : dx;
    if ((dy < 0 ? -dy : dy) > steps) steps = dy < 0 ? -dy : dy;
    if (steps == 0) steps = 1;
    for (i = 0; i <= steps; i++) {
        int x = ax + dx * i / steps;
        int y = ay + dy * i / steps;
        previewPixel(out, x, y, color);
        previewPixel(out, x, y + 1, color);
    }
}

static const GrCustomEditOverride* previewRecord(u32 component, u16 count)
{
    u16 i;
    for (i = 0; i < count; i++)
        if (previewRecords[i].component_id_hash == component &&
            previewRecords[i].prototype_stage_id_hash == 0)
            return &previewRecords[i];
    return NULL;
}

static void previewComponent(PreviewCanvas* out,
    const GrCustomMetaHeader* package, u16 index,
    const GrCustomEditOverride* record, bool clone)
{
    const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, index);
    f32 x, y, sx, sy, c0, s0, c1, s1, rotation;
    GrCustomMetaBounds bounds;
    const GrCustomEditShape* shape = NULL;
    u16 i;
    if (component == NULL || (!clone &&
        (component->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_PALETTE))) return;
    if (record != NULL && (record->property_mask & record->property_values &
        (GR_CUSTOM_EDIT_PROPERTY_HIDDEN | GR_CUSTOM_EDIT_PROPERTY_DELETED))) return;
    x = component->x; y = component->y; rotation = component->rotation;
    sx = component->scale_x; sy = component->scale_y;
    if (record != NULL) {
        if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_POSITION) {
            x = record->x; y = record->y;
        }
        if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_ROTATION)
            rotation = record->rotation;
        if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_SCALE) {
            sx = record->scale_x; sy = record->scale_y;
        }
    }
    if (!previewFinite(x) || !previewFinite(y) || !previewFinite(rotation) ||
        !previewFinite(sx) || !previewFinite(sy) ||
        component->scale_x <= 0.0F || component->scale_y <= 0.0F) return;
    /* Explicit card reset is an empty shape and must override an authored
     * cage. Clones use their own record, never the source's saved override. */
    if (record != NULL && (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_SHAPE)) {
        shape = &record->shape;
    } else {
        if (!grCustomMetaGetPackageComponentShape(package, index, &previewShape)) return;
        shape = &previewShape;
    }
    if (shape->point_count == 0) shape = NULL;
    else if (!grCustomMetaGetPackageComponentLocalBounds(package, index, &bounds)) return;
    c0 = cosf(component->rotation * PREVIEW_RAD);
    s0 = sinf(component->rotation * PREVIEW_RAD);
    c1 = cosf(rotation * PREVIEW_RAD); s1 = sinf(rotation * PREVIEW_RAD);
    for (i = 0; i < package->line_count; i++) {
        const GrCustomMetaLine* line = grCustomMetaGetLine(package, i);
        f32 px[2], py[2];
        u16 endpoint, color;
        bool valid = true, drop;
        if (line == NULL || line->component_index != index) continue;
        for (endpoint = 0; endpoint < 2; endpoint++) {
            const GrCustomMetaVertex* vertex = grCustomMetaGetVertex(package,
                endpoint == 0 ? line->v0 : line->v1);
            f32 vx, vy, lx, ly;
            if (vertex == NULL) { valid = false; break; }
            vx = vertex->x; vy = vertex->y;
            /* Motion components store local-origin collision vertices. */
            if (component->motion_index == GR_CUSTOM_META_NO_INDEX) {
                vx -= component->x; vy -= component->y;
            }
            lx = (vx * c0 + vy * s0) / component->scale_x;
            ly = (-vx * s0 + vy * c0) / component->scale_y;
            px[endpoint] = lx;
            py[endpoint] = ly;
        }
        if (!valid) continue;
        drop = (line->lo_flags & 0x100) != 0;
        if (record != NULL && (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_DROP_THROUGH))
            drop = (record->property_values & GR_CUSTOM_EDIT_PROPERTY_DROP_THROUGH) != 0;
        color = (line->hi_flags & 1) ? (drop ? 0xFECC : 0x67DB) :
                (line->hi_flags & 2) ? 0x6C7A : 0xE396;
        if (shape != NULL) {
            f32 width = bounds.right - bounds.left;
            f32 height = bounds.top - bounds.bottom;
            int n, segment;
            for (endpoint = 0; endpoint < 2; endpoint++) {
                px[endpoint] = (px[endpoint] - bounds.left) / width;
                py[endpoint] = (py[endpoint] - bounds.bottom) / height;
            }
            n = grCustomShapeCollisionSplit(shape, px[0], py[0], px[1], py[1],
                previewShapeSegments, GR_CUSTOM_SHAPE_COLLISION_MAX_SEGMENTS);
            /* Splitting is essential: a new mid-edge point may make a peak
             * without changing either original endpoint of this line. */
            for (segment = 0; segment < n; segment++) {
                const GrCustomShapeCollisionSegment* piece = &previewShapeSegments[segment];
                f32 ax = bounds.left + width * piece->x0;
                f32 ay = bounds.bottom + height * piece->y0;
                f32 bx = bounds.left + width * piece->x1;
                f32 by = bounds.bottom + height * piece->y1;
                previewSegment(out, x + ax * sx * c1 - ay * sy * s1,
                    y + ax * sx * s1 + ay * sy * c1,
                    x + bx * sx * c1 - by * sy * s1,
                    y + bx * sx * s1 + by * sy * c1, color);
            }
        } else {
            previewSegment(out, x + px[0] * sx * c1 - py[0] * sy * s1,
                y + px[0] * sx * s1 + py[0] * sy * c1,
                x + px[1] * sx * c1 - py[1] * sy * s1,
                y + px[1] * sx * s1 + py[1] * sy * c1, color);
        }
    }
}

/* Match the editor's base/source lookup, including palette prototype aliases. */
static s32 previewFindComponent(const GrCustomMetaHeader* package, u32 id, bool source)
{
    u16 i;
    for (i = 0; i < package->component_count; i++) {
        const GrCustomMetaComponent* c = grCustomMetaGetComponent(package, i);
        if (c != NULL && (c->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WRAPPER) &&
            (c->id_hash == id || (source && c->prototype_hash == id)) &&
            (source || !(c->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_PALETTE))) return i;
    }
    return -1;
}

static bool previewRecordsValid(const GrCustomMetaHeader* package,
    const GrCustomEditBaseIdentity* identity, u16 count)
{
    u16 i, clones = 0;
    for (i = 0; i < count; i++) {
        const GrCustomEditOverride* r = &previewRecords[i];
        if (!grCustomEditFormatRecordMatchesBase(r, identity)) return false;
        if (r->property_mask == GR_CUSTOM_EDIT_PROPERTY_BLAST_BOUNDS) continue;
        if (r->property_mask == GR_CUSTOM_EDIT_PROPERTY_SPAWN ||
            r->property_mask == GR_CUSTOM_EDIT_PROPERTY_RESPAWN) {
            if (r->duplicate_ordinal >= (r->property_mask == GR_CUSTOM_EDIT_PROPERTY_SPAWN ?
                package->spawn_count : package->respawn_count)) return false;
            continue;
        }
        if (r->prototype_stage_id_hash == 0) {
            if (previewFindComponent(package, r->component_id_hash, false) < 0) return false;
        } else {
            if (r->property_mask & r->property_values & GR_CUSTOM_EDIT_PROPERTY_DELETED) continue;
            if (previewFindComponent(package, r->component_id_hash, false) >= 0 ||
                previewFindComponent(package, r->prototype_component_id_hash, true) < 0 ||
                ++clones > GR_CUSTOM_META_MAX_RUNTIME_CLONES) return false;
        }
    }
    return true;
}

static void previewGeometry(PreviewCanvas* out,
    const GrCustomMetaHeader* package, u16 count)
{
    u16 i;
    for (i = 0; i < package->component_count; i++) {
        const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, i);
        if (component != NULL)
            previewComponent(out, package, i, previewRecord(component->id_hash, count), false);
    }
    for (i = 0; i < count; i++) {
        const GrCustomEditOverride* record = &previewRecords[i];
        if (record->prototype_stage_id_hash == 0) continue;
        {
            s32 source = previewFindComponent(package, record->prototype_component_id_hash, true);
            if (source >= 0) previewComponent(out, package, (u16) source, record, true);
        }
    }
}

static bool previewRender(u16* pixels, const GrCustomMetaHeader* package, u16 count)
{
    PreviewCanvas canvas;
    f32 width, height, scaleY;
    int x, y;
    memset(&canvas, 0, sizeof(canvas));
    previewGeometry(&canvas, package, count);
    width = canvas.right - canvas.left;
    height = canvas.top - canvas.bottom;
    if (width < 1.0F) width = 1.0F;
    if (height < 1.0F) height = 1.0F;
    /* A padded bounding box of actual geometry, independent of blast zones. */
    canvas.scale = 54.0F / width;
    scaleY = 44.0F / height;
    if (scaleY < canvas.scale) canvas.scale = scaleY;
    canvas.cx = (canvas.left + canvas.right) * 0.5F;
    canvas.cy = (canvas.top + canvas.bottom) * 0.5F;
    canvas.pixels = pixels;
    for (y = 0; y < MN_STAGE_PREVIEW_HEIGHT; y++)
        for (x = 0; x < MN_STAGE_PREVIEW_WIDTH; x++)
            previewPixel(&canvas, x, y, (x % 8 == 0 || y % 8 == 0) ? 0x10E6 : 0x0864);
    previewGeometry(&canvas, package, count);
    return true;
}

void mnStagePreviewReset(void)
{
    int i;
    for (i = 0; i < PREVIEW_CACHE_COUNT; i++)
        if (previewCache[i].allocation != NULL) HSD_Free(previewCache[i].allocation);
    memset(previewCache, 0, sizeof(previewCache));
    previewClock = 0;
}

const u16* mnStagePreviewTexture(u16 package_index, u32 logical_id)
{
    const GrCustomMetaBundleHeader* bundle;
    const GrCustomMetaBundleStage* stage;
    const GrCustomMetaHeader* package;
    GrCustomEditBaseIdentity identity;
    PreviewCache* cache = NULL;
    u32 generation = grCustomEditCardGetGeneration();
    u16 count, i;
    if (logical_id == 0) return NULL;
    for (i = 0; i < PREVIEW_CACHE_COUNT; i++) {
        PreviewCache* item = &previewCache[i];
        if (item->id == logical_id && item->package == package_index &&
            item->generation == generation) {
            item->used = ++previewClock;
            return item->pixels;
        }
        if (cache == NULL || item->used < cache->used) cache = item;
    }
    /* Read the embedded bundle directly: GetActiveBundle adopts/reset runtime. */
    if (!grCustomMetaReadBundleHeader(grCustomMetaBundleBuffer,
        GR_CUSTOM_META_BUNDLE_BUFFER_SIZE, &bundle)) return NULL;
    stage = grCustomMetaGetBundleStage(bundle, package_index);
    package = grCustomMetaGetBundlePackageHeader(bundle, package_index);
    if (stage == NULL || package == NULL) return NULL;
    count = grCustomEditCardCopyStage(logical_id, previewRecords,
                                    GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE);
    identity.stage_id_hash = logical_id;
    identity.package_version = package->version;
    identity.identity_version = GR_CUSTOM_EDIT_BASE_IDENTITY_VERSION;
    memcpy(identity.package_sha1, stage->package_sha1, sizeof(identity.package_sha1));
    if (!previewRecordsValid(package, &identity, count))
        count = 0; /* Match runtime's transactional rejection of stale edits. */
    if (cache->allocation == NULL) {
        cache->allocation = HSD_MemAlloc(PREVIEW_PIXELS * sizeof(u16) + 31);
        if (cache->allocation == NULL) return NULL;
        cache->pixels = (u16*) ((u8*) cache->allocation +
            ((32 - ((unsigned long) cache->allocation & 31)) & 31));
    }
    if (!previewRender(cache->pixels, package, count)) {
        cache->id = 0;
        return NULL;
    }
    DCFlushRange(cache->pixels, PREVIEW_PIXELS * sizeof(u16));
    GXInvalidateTexAll();
    cache->id = logical_id; cache->package = package_index;
    cache->generation = generation; cache->used = ++previewClock;
    mnStagePreviewLastId = logical_id;
    mnStagePreviewRenderCount++;
    return cache->pixels;
}
#endif
