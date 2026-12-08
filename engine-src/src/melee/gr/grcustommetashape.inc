#include "grcustomeditlibrary.inc"

#include "grcustomartworkprofiles.inc"

u32 grCustomMetaArtworkProfileFallbacks;

/* Coarse, non-overlapping changed-cage Apply phases. Reset/equal-cage paths,
 * owner lookup and slot admission are outside these counters. Source includes
 * local bounds and every primary/linked visual capability check; Publish ends
 * after local joint bounds, before engine collision enable/surface updates. */
u32 grCustomMetaShapeApplyValidateCalls, grCustomMetaShapeApplyValidateTicks;
u32 grCustomMetaShapeApplySourceCalls, grCustomMetaShapeApplySourceTicks;
u32 grCustomMetaShapeApplyBuildCalls, grCustomMetaShapeApplyBuildTicks;
u32 grCustomMetaShapeApplyWorldCalls, grCustomMetaShapeApplyWorldTicks;
u32 grCustomMetaShapeApplyPublishCalls, grCustomMetaShapeApplyPublishTicks;
u32 grCustomMetaShapeApplyEnableCalls, grCustomMetaShapeApplyEnableTicks;

static GrCustomMetaShapeSlot* grCustomMetaShapeForOwner(u16 component, u16 clone);

/* Shape edits use their own collision arena. The original package geometry and
 * original joint vertices remain untouched, including while a clone is made. */
static GrCustomMetaShapeSlot* grCustomMetaShapeForJoint(s16 joint_id)
{
    u16 i;
    if (!grCustomMetaCollisionStorageIsLive() || joint_id < 0) { return NULL; }
    for (i = 0; i < GR_CUSTOM_META_MAX_SHAPED_COMPONENTS; i++) {
        GrCustomMetaShapeSlot* slot = &grCustomMetaCollisionStorage->shapes[i];
        if (slot->active && slot->joint_id == joint_id) { return slot; }
    }
    return NULL;
}

static MapJoint* grCustomMetaOriginalJoint(s16 joint_id)
{
    GrCustomMetaShapeSlot* slot = grCustomMetaShapeForJoint(joint_id);
    return slot != NULL ? &slot->original_joint : &grCustomMetaRuntimeJoints[joint_id];
}

static bool grCustomMetaShapeLineActive(u16 line_index)
{
    return !grCustomMetaCollisionStorageIsLive() ||
           !grCustomMetaCollisionStorage->line_inactive[line_index];
}

static u8 grCustomMetaShapeLineEndpoints(u16 line_index)
{
    u8 endpoints;
    if (!grCustomMetaCollisionStorageIsLive()) { return 3; }
    endpoints = grCustomMetaCollisionStorage->line_source_endpoints[line_index];
    if (!(endpoints & 4)) { endpoints |= 3; } /* Original unsplit line. */
    endpoints &= 3;
    if (grCustomMetaCollisionStorage->line_source_endpoints[line_index] & 8) {
        endpoints = ((endpoints & 1) << 1) | ((endpoints & 2) >> 1);
    }
    if (grCustomMetaRuntimeLineJointIndex[line_index] >= 0 &&
        grCustomMetaRuntimeJointMirrored[grCustomMetaRuntimeLineJointIndex[line_index]]) {
        endpoints = ((endpoints & 1) << 1) | ((endpoints & 2) >> 1);
    }
    return endpoints;
}

static bool grCustomMetaCaptureShapeFrame(u16 component_index)
{
    const GrCustomMetaComponent* component = grCustomMetaGetComponent(
        grCustomMetaGetActiveStagePackage(), component_index);
    HSD_JObj* wrapper = grCustomMetaRuntimeComponents[component_index].wrapper;
    Mtx authored, inverse;
    f32 c, s, scale;
    if (component == NULL || wrapper == NULL) { return false; }
    c = cosf(component->rotation * GR_CUSTOM_META_DEG_TO_RAD);
    s = sinf(component->rotation * GR_CUSTOM_META_DEG_TO_RAD);
    scale = Ground_801C0498();
    PSMTXIdentity(authored);
    authored[0][0] = scale * c * component->scale_x;
    authored[0][1] = -scale * s * component->scale_y;
    authored[1][0] = scale * s * component->scale_x;
    authored[1][1] = scale * c * component->scale_y;
    authored[2][2] = scale;
    authored[0][3] = scale * component->x;
    authored[1][3] = scale * component->y;
    HSD_JObjSetupMatrix(wrapper);
    if (!PSMTXInverse(HSD_JObjGetMtxPtr(wrapper), inverse)) { return false; }
    PSMTXConcat(inverse, authored,
        grCustomMetaCollisionStorage->component_frame[component_index]);
    grCustomMetaCollisionStorage->component_frame_valid[component_index] = 1;
    return true;
}

static bool grCustomMetaShapeContains(HSD_JObj* ancestor, HSD_JObj* node)
{
    for (; node != NULL; node = node->parent) {
        if (ancestor == node) { return true; }
    }
    return false;
}

/* Collision and artwork share ownership, including clone and linked native
 * roots. Profiles are immutable source metadata, independent of saved edits. */
static GrCustomMetaShapeSlot* grCustomMetaShapeRenderSlot(HSD_JObj* root,
    HSD_JObj** owner)
{
    u16 i;
    if (!grCustomMetaCollisionStorageIsLive() || root == NULL) { return NULL; }
    for (i = 0; i < GR_CUSTOM_META_MAX_SHAPED_COMPONENTS; i++) {
        GrCustomMetaShapeSlot* slot = &grCustomMetaCollisionStorage->shapes[i];
        HSD_JObj* wrapper;
        bool matches;
        u16 linked;
        if (!slot->active) { continue; }
        wrapper = slot->clone_slot == GR_CUSTOM_META_NO_INDEX
            ? grCustomMetaRuntimeComponents[slot->component_index].wrapper
            : grCustomMetaRuntimeClones[slot->clone_slot].wrapper;
        if (wrapper == NULL) { continue; }
        matches = grCustomMetaShapeContains(wrapper, root);
        if (slot->clone_slot == GR_CUSTOM_META_NO_INDEX &&
            slot->component_index == grCustomMetaRuntimeLinkedVisualComponent)
        {
            for (linked = 0; linked < grCustomMetaRuntimeLinkedVisualCount; linked++) {
                if (grCustomMetaShapeContains(grCustomMetaRuntimeLinkedVisuals[linked].wrapper, root)) {
                    matches = true;
                }
            }
        }
        if (!matches) { continue; }
        if (owner != NULL) { *owner = wrapper; }
        return slot;
    }
    return NULL;
}

bool grCustomMetaGetShapeRenderBinding(HSD_JObj* root,
    const GrCustomEditShape** out, f32 bounds[4], Mtx component_to_world)
{
    HSD_JObj* wrapper;
    GrCustomMetaShapeSlot* slot;
    if (out == NULL || bounds == NULL || component_to_world == NULL) { return false; }
    slot = grCustomMetaShapeRenderSlot(root, &wrapper);
    if (slot == NULL) { return false; }
    HSD_JObjSetupMatrix(wrapper);
    PSMTXConcat(HSD_JObjGetMtxPtr(wrapper),
        grCustomMetaCollisionStorage->component_frame[slot->component_index],
        component_to_world);
    *out = &slot->shape;
    bounds[0] = slot->bounds.left; bounds[1] = slot->bounds.bottom;
    bounds[2] = slot->bounds.right; bounds[3] = slot->bounds.top;
    return true;
}

/* The allocation belongs to the canonical palette component, while a shape
 * belongs to one current original/clone slot. A renderer still has to prove
 * that the particular source PObj and its byte spans belong to this tree and
 * allocation. Native archives and arbitrary source memory receive no lease. */
bool grCustomMetaGetShapeSourceArchive(const GrCustomEditShape* owner,
    GrCustomShapeRenderSourceArchive* out)
{
    const GrCustomMetaRuntimeComponent* component;
    const HSD_ArchiveHeader* archive;
    const GrCustomMetaShapeSlot* slot = NULL;
    HSD_JObj* visual;
    u16 i;
    if (!grCustomMetaCollisionStorageIsLive() || owner == NULL || out == NULL)
        return false;
    for (i = 0; i < GR_CUSTOM_META_MAX_SHAPED_COMPONENTS; ++i) {
        const GrCustomMetaShapeSlot* candidate = &grCustomMetaCollisionStorage->shapes[i];
        if (candidate->active && &candidate->shape == owner) {
            slot = candidate;
            break;
        }
    }
    if (slot == NULL || !slot->reserved || slot->joint_id < 0 ||
        slot->joint_id >= grCustomMetaRuntimeCollisionJointCount ||
        slot->component_index >= grCustomMetaRuntimeComponentCount ||
        slot->component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS)
        return false;
    component = &grCustomMetaRuntimeComponents[slot->component_index];
    if (!component->registered || component->wrapper == NULL ||
        component->visual_data == NULL ||
        component->visual_data_size < sizeof(HSD_ArchiveHeader) ||
        component->visual_generation == 0 || component->visual_desc == NULL)
        return false;
    archive = (const HSD_ArchiveHeader*) component->visual_data;
    if (archive->file_size < sizeof(HSD_ArchiveHeader) ||
        archive->file_size > component->visual_data_size) return false;
    if (slot->clone_slot == GR_CUSTOM_META_NO_INDEX) {
        if (slot->joint_id != component->joint_id) return false;
    } else {
        const GrCustomMetaRuntimeClone* clone;
        if (slot->clone_slot >= grCustomMetaRuntimeCloneCapacity) return false;
        clone = &grCustomMetaRuntimeClones[slot->clone_slot];
        if (!clone->active || clone->wrapper == NULL ||
            clone->source_component_index != slot->component_index ||
            clone->joint_id != slot->joint_id) return false;
    }
    visual = HSD_JObjGetChild(component->wrapper);
    if (visual == NULL || visual->parent != component->wrapper) return false;
    out->data = component->visual_data;
    /* Parsing relocates the data region, never this validated header. Do not
     * certify the DVD allocation's alignment padding as source content. */
    out->bytes = archive->file_size;
    out->generation = component->visual_generation;
    out->root = visual;
    return true;
}

/* Every affine chart fragment of every immutable collision segment must be
 * pinned. Checking endpoints alone misses a chart crossing in the middle.
 * This runs once per shaped owner; target drags and ordinary draws reuse it. */
static bool grCustomMetaArtworkPinsLine(const GrCustomEditShape* profile,
    const GrCustomMetaSourceLine* line)
{
    unsigned int i, edge;
    f32 dx, dy;
    /* SourceLine normalizes immutable endpoints to their component bounds.
     * A stale flat-floor definition can sit outside the fallback bounds and
     * miss every chart triangle. Allow only the same pin tolerance for float
     * inverse-rotation rounding, and verify that exterior endpoint explicitly. */
    if (!(line->x0 >= -0.00001F && line->x0 <= 1.00001F &&
          line->y0 >= -0.00001F && line->y0 <= 1.00001F &&
          line->x1 >= -0.00001F && line->x1 <= 1.00001F &&
          line->y1 >= -0.00001F && line->y1 <= 1.00001F)) {
        return false;
    }
    dx = line->x1 - line->x0; dy = line->y1 - line->y0;
    for (edge = 0; edge < 2; ++edge) {
        f32 x = edge == 0 ? line->x0 : line->x1;
        f32 y = edge == 0 ? line->y0 : line->y1;
        f32 qx, qy;
        if (!grCustomEditShapeMap(profile, x, y, &qx, &qy) ||
            fabsf(qx - x) > 0.00001F || fabsf(qy - y) > 0.00001F) { return false; }
    }
    for (i = 0; i < profile->triangle_count; ++i) {
        const GrCustomEditShapeTriangle* triangle = &profile->triangles[i];
        unsigned int indices[3];
        f32 low = 0, high = 1, affine[6];
        bool empty = false;
        indices[0] = triangle->a; indices[1] = triangle->b; indices[2] = triangle->c;
        if (!grCustomEditShapeCellAffine(profile, i, affine)) { return false; }
        for (edge = 0; edge < 3; ++edge) {
            const GrCustomEditShapePoint* a = &profile->points[indices[edge]];
            const GrCustomEditShapePoint* b = &profile->points[indices[(edge + 1) % 3]];
            f32 nx = a->source_y - b->source_y;
            f32 ny = b->source_x - a->source_x;
            f32 d0 = nx * (line->x0 - a->source_x) + ny * (line->y0 - a->source_y);
            f32 d1 = nx * (line->x1 - a->source_x) + ny * (line->y1 - a->source_y);
            if (d0 < 0 && d1 < 0) { empty = true; break; }
            if ((d0 < 0) != (d1 < 0)) {
                f32 t = d0 / (d0 - d1);
                if (d0 < 0 && t > low) { low = t; }
                if (d1 < 0 && t < high) { high = t; }
            }
        }
        if (empty || low > high) { continue; }
        for (edge = 0; edge < 2; ++edge) {
            f32 t = edge == 0 ? low : high;
            f32 x = line->x0 + t * dx, y = line->y0 + t * dy;
            f32 qx = affine[0] * x + affine[1] * y + affine[2];
            f32 qy = affine[3] * x + affine[4] * y + affine[5];
            if (fabsf(qx - x) > 0.00001F || fabsf(qy - y) > 0.00001F) { return false; }
        }
    }
    return true;
}

/* Shared source-chart proof for published edits and read-only warm previews. */
static const GrCustomEditShape* grCustomMetaArtworkSourceProfile(u16 index)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, index);
    const GrCustomEditShape* profile = component != NULL
        ? grCustomArtworkProfileForPrototype(component->prototype_hash) : NULL;
    GrCustomMetaSourceLine line;
    u16 cursor = 0, count = 0;
    if (profile == NULL) return NULL;
    while (grCustomMetaNextPackageComponentSourceLine(package, index, &cursor, &line)) {
        if (!grCustomMetaArtworkPinsLine(profile, &line)) {
            ++grCustomMetaArtworkProfileFallbacks;
            return NULL;
        }
        ++count;
    }
    if (count != 0) return profile;
    ++grCustomMetaArtworkProfileFallbacks;
    return NULL;
}

const GrCustomEditShape* grCustomMetaGetShapeArtworkProfile(HSD_JObj* root)
{
    GrCustomMetaShapeSlot* slot = grCustomMetaShapeRenderSlot(root, NULL);
    const GrCustomEditShape* profile;
    if (slot == NULL) return NULL;
    if (slot->artwork_profile_checked & 2) return slot->artwork_profile;
    if (!(slot->artwork_profile_checked & 1)) {
        slot->artwork_profile_checked = 1;
        slot->artwork_profile_source = grCustomMetaArtworkSourceProfile(slot->component_index);
    }
    slot->artwork_profile_checked |= 2;
    profile = slot->artwork_profile_source;
    slot->artwork_profile = profile;
    if (profile != NULL && !grCustomShapeRenderProfileSafe(&slot->shape, profile)) {
        slot->artwork_profile = NULL;
        ++grCustomMetaArtworkProfileFallbacks;
    }
    return slot->artwork_profile;
}

/* Source descriptors/bytes are immutable for the lifetime of a loaded visual.
 * Resolve against the original component tree, including when an instance draws
 * it for a clone. Never identify a clone by the shared source joint's parent. */
static u32 grCustomMetaArtworkHash(const u8* bytes, u32 size)
{
    u32 hash = 2166136261U, i;
    for (i = 0; i < size; ++i) { hash = (hash ^ bytes[i]) * 16777619U; }
    return hash;
}

static bool grCustomMetaArtworkMeshMatches(HSD_PObj* pobj,
    const GrCustomArtworkMeshSource* source)
{
    unsigned int i;
    HSD_VtxDescList* position;
    if (pobj == NULL || pobj->verts == NULL || pobj->display == NULL ||
        pobj->flags != source->flags || pobj->n_display != source->display_blocks) { return false; }
    for (i = 0; i < 3; ++i) {
        const HSD_VtxDescList* d = &pobj->verts[i];
        const u32* expected = source->descriptors[i];
        if (d->attr != expected[0] || d->attr_type != expected[1] ||
            d->comp_cnt != expected[2] || d->comp_type != expected[3] ||
            d->frac != expected[4] || d->stride != expected[5]) { return false; }
    }
    if (pobj->verts[3].attr != GX_VA_NULL) { return false; }
    position = &pobj->verts[0];
    if (position->vertex == 0) { return false; }
    return grCustomMetaArtworkHash(pobj->display, (u32) pobj->n_display * 32) == source->display_hash &&
        grCustomMetaArtworkHash(GR_CUSTOM_DP(u8, position->vertex) +
            (u32) source->position_first * position->stride,
            (u32) source->position_count * position->stride) == source->position_hash;
}

static HSD_PObj* grCustomMetaArtworkResolveMesh(HSD_JObj* root,
    const GrCustomArtworkMeshSource* source)
{
    unsigned int path, level, i;
    for (path = 0; path < source->path_count; ++path) {
        HSD_JObj* joint = root;
        HSD_DObj* dobj;
        HSD_PObj* pobj;
        for (level = 0; level < source->path_length[path] && joint != NULL; ++level) {
            joint = joint->child;
            for (i = 0; i < source->paths[path][level] && joint != NULL; ++i) { joint = joint->next; }
        }
        if (joint == NULL || (joint->flags & (JOBJ_PTCL | JOBJ_SPLINE))) { continue; }
        dobj = joint->u.dobj;
        for (i = 0; i < source->dobj_index && dobj != NULL; ++i) { dobj = dobj->next; }
        pobj = dobj != NULL ? dobj->pobj : NULL;
        for (i = 0; i < source->pobj_index && pobj != NULL; ++i) { pobj = pobj->next; }
        if (grCustomMetaArtworkMeshMatches(pobj, source)) { return pobj; }
    }
    return NULL;
}

static const GrCustomShapeRenderArtworkBinding* grCustomMetaArtworkSourceBinding(
    const GrCustomMetaHeader* package, u16 component,
    HSD_JObj* canonical, const GrCustomArtworkMeshSource* source, HSD_PObj** pobj)
{
    GrCustomMetaSourceLine line;
    u16 cursor = 0, count = 0;
    *pobj = grCustomMetaArtworkResolveMesh(canonical, source);
    if (*pobj == NULL) return NULL;
    while (grCustomMetaNextPackageComponentSourceLine(package, component, &cursor, &line)) {
        if (!grCustomMetaArtworkPinsLine(source->binding->profile, &line)) {
            ++grCustomMetaArtworkProfileFallbacks;
            return NULL;
        }
        ++count;
    }
    if (count != 0) return source->binding;
    ++grCustomMetaArtworkProfileFallbacks;
    return NULL;
}

static bool grCustomMetaArtworkMeshPose(const GrCustomArtworkMeshSource* source,
    const Mtx* poses, int count, const f32 bounds[4])
{
    unsigned int row, column;
    if (poses == NULL || bounds == NULL || count != 1) { return false; }
    for (row = 0; row < 2; ++row) {
        f32 size = bounds[row + 2] - bounds[row];
        if (!(size > 0 && size <= 3.402823466E38F)) { return false; }
        for (column = 0; column < 4; ++column) {
            f32 value = (poses[0][row][column] - (column == 3 ? bounds[row] : 0)) / size;
            /* Admit affine cancellation rounding on transformed copies. The
             * renderer separately proves whole-primitive footprint coverage;
             * a coefficient tolerance alone cannot bound error at every vertex. */
            if (!(fabsf(value - source->normalized_pose[row][column]) <= 0.000001F)) { return false; }
        }
    }
    return true;
}

/* grdisplay reflects culling with one synchronous stack copy. Recognize only
 * that exact source alias; it is never retained, used as an owner, or cached by
 * this provider. The original immutable PObj remains the signature authority. */
static bool grCustomMetaArtworkMeshAlias(const HSD_PObj* draw,
    const HSD_PObj* source)
{
    u16 cull = POBJ_CULLFRONT | POBJ_CULLBACK;
    if (draw == source) { return draw != NULL; }
    return draw != NULL && source != NULL &&
        ((source->flags & cull) == POBJ_CULLFRONT || (source->flags & cull) == POBJ_CULLBACK) &&
        (draw->flags ^ source->flags) == cull &&
        draw->next == source->next && draw->verts == source->verts &&
        draw->display == source->display && draw->n_display == source->n_display &&
        draw->u.jobj == source->u.jobj;
}

const GrCustomShapeRenderArtworkBinding* grCustomMetaGetShapeArtworkMeshBinding(
    HSD_JObj* draw_root, HSD_PObj* pobj, const GrCustomEditShape* shape_owner,
    const GrCustomEditShape* shape_snapshot, const Mtx* poses, int matrix_count,
    const f32 bounds[4])
{
    GrCustomMetaShapeSlot* slot = NULL;
    const GrCustomMetaHeader* package;
    const GrCustomMetaComponent* component;
    const GrCustomArtworkMeshSource* source;
    HSD_JObj* canonical;
    unsigned int i;
    (void) draw_root;
    if (!grCustomMetaCollisionStorageIsLive() || shape_owner == NULL || shape_snapshot == NULL) { return NULL; }
    for (i = 0; i < GR_CUSTOM_META_MAX_SHAPED_COMPONENTS; ++i) {
        GrCustomMetaShapeSlot* candidate = &grCustomMetaCollisionStorage->shapes[i];
        if (candidate->active && &candidate->shape == shape_owner) { slot = candidate; break; }
    }
    if (slot == NULL || slot->component_index >= grCustomMetaRuntimeComponentCount) { return NULL; }
    if (slot->clone_slot != GR_CUSTOM_META_NO_INDEX &&
        (slot->clone_slot >= grCustomMetaRuntimeCloneCapacity ||
         !grCustomMetaRuntimeClones[slot->clone_slot].active ||
         grCustomMetaRuntimeClones[slot->clone_slot].source_component_index != slot->component_index)) { return NULL; }
    canonical = grCustomMetaRuntimeComponents[slot->component_index].wrapper;
    if (canonical != slot->artwork_mesh_root) { slot->artwork_mesh_checked = 0; }
    /* A resolved source belongs to this live owner and canonical visual. Most
     * draws are other materials: reject them before revalidating the package
     * tables. Candidate body draws retain every source/pose/snapshot guard. */
    if ((slot->artwork_mesh_checked & 1) &&
        !grCustomMetaArtworkMeshAlias(pobj, slot->artwork_mesh_pobj)) { return NULL; }
    package = grCustomMetaGetActiveStagePackage();
    component = grCustomMetaGetComponent(package, slot->component_index);
    source = component != NULL ? grCustomArtworkMeshForPrototype(component->prototype_hash) : NULL;
    if (source == NULL) { return NULL; }
    if (!(slot->artwork_mesh_checked & 1)) {
        slot->artwork_mesh_checked = 1;
        slot->artwork_mesh_root = canonical;
        slot->artwork_mesh_source = grCustomMetaArtworkSourceBinding(package,
            slot->component_index, canonical, source, &slot->artwork_mesh_pobj);
        slot->artwork_mesh_binding = NULL;
    }
    if (!grCustomMetaArtworkMeshAlias(pobj, slot->artwork_mesh_pobj) || slot->artwork_mesh_source == NULL ||
        !grCustomMetaArtworkMeshPose(source, poses, matrix_count, bounds) ||
        !grCustomEditShapeEqual(&slot->shape, shape_snapshot)) { return NULL; }
    if (!(slot->artwork_mesh_checked & 2)) {
        slot->artwork_mesh_checked |= 2;
        slot->artwork_mesh_binding = grCustomShapeRenderArtworkBindingSafe(shape_snapshot, slot->artwork_mesh_source)
            ? slot->artwork_mesh_source : NULL;
        if (slot->artwork_mesh_binding == NULL) { ++grCustomMetaArtworkProfileFallbacks; }
    }
    return slot->artwork_mesh_binding;
}

/* Cold family cache misses revalidate immutable-source provenance before any
 * generated topology is published. Warm source-byte equality already proves
 * these bytes unchanged, so ordinary draws do not repeat the signature scan. */
bool grCustomMetaShapeArtworkMeshSourceValid(const GrCustomEditShape* shape_owner,
    HSD_PObj* pobj)
{
    const GrCustomMetaHeader* package;
    unsigned int i;
    if (!grCustomMetaCollisionStorageIsLive() || shape_owner == NULL) { return false; }
    package = grCustomMetaGetActiveStagePackage();
    for (i = 0; i < GR_CUSTOM_META_MAX_SHAPED_COMPONENTS; ++i) {
        GrCustomMetaShapeSlot* slot = &grCustomMetaCollisionStorage->shapes[i];
        const GrCustomMetaComponent* component;
        const GrCustomArtworkMeshSource* source;
        if (!slot->active || &slot->shape != shape_owner ||
            !grCustomMetaArtworkMeshAlias(pobj, slot->artwork_mesh_pobj)) { continue; }
        component = grCustomMetaGetComponent(package, slot->component_index);
        source = component != NULL ? grCustomArtworkMeshForPrototype(component->prototype_hash) : NULL;
        return source != NULL && slot->artwork_mesh_source == source->binding &&
            grCustomMetaArtworkMeshMatches(slot->artwork_mesh_pobj, source);
    }
    return false;
}

bool grCustomMetaGetPackageComponentShape(const GrCustomMetaHeader* package,
    u16 component_index, GrCustomEditShape* out)
{
    return grCustomMetaDecodeDefaultShape(package, component_index, out);
}

bool grCustomMetaGetDefaultComponentShape(u16 component_index, GrCustomEditShape* out)
{
    return grCustomMetaGetPackageComponentShape(grCustomMetaGetActiveStagePackage(), component_index, out);
}

bool grCustomMetaGetComponentShape(u16 component_index, GrCustomEditShape* out)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    GrCustomMetaShapeSlot* slot;
    if (out == NULL || !grCustomMetaCollisionStorageIsLive() || package == NULL ||
        component_index >= package->component_count) { return false; }
    memset(out, 0, sizeof(*out));
    slot = grCustomMetaShapeForOwner(component_index, GR_CUSTOM_META_NO_INDEX);
    if (slot != NULL) { *out = slot->shape; }
    return true;
}

bool grCustomMetaGetCloneShape(u16 clone_slot, GrCustomEditShape* out)
{
    GrCustomMetaShapeSlot* slot;
    if (out == NULL || !grCustomMetaCollisionStorageIsLive() ||
        clone_slot >= grCustomMetaRuntimeCloneCapacity ||
        !grCustomMetaRuntimeClones[clone_slot].active) { return false; }
    memset(out, 0, sizeof(*out));
    slot = grCustomMetaShapeForOwner(grCustomMetaRuntimeClones[clone_slot].source_component_index, clone_slot);
    if (slot != NULL) { *out = slot->shape; }
    return true;
}

static bool grCustomMetaShapeNormal(Mtx matrix, f32 x, f32 y, f32* nx, f32* ny)
{
    f32 determinant = matrix[0][0] * matrix[1][1] - matrix[0][1] * matrix[1][0];
    if (!grCustomMetaFloatIsFinite(determinant) || fabsf(determinant) < 1.0e-12F) { return false; }
    *nx = (matrix[1][1] * x - matrix[1][0] * y) / determinant;
    *ny = (-matrix[0][1] * x + matrix[0][0] * y) / determinant;
    return grCustomMetaFloatIsFinite(*nx) && grCustomMetaFloatIsFinite(*ny);
}

static u32 grCustomMetaShapeLineKind(s32 line_id, u32 fallback)
{
    GrCustomMetaShapeSlot* slot;
    HSD_JObj* wrapper;
    f32 nx, ny;
    u16 local;
    if (line_id < 0 || line_id >= grCustomMetaRuntimeCollisionLineCount ||
        !grCustomMetaShapeLineActive(line_id)) { return fallback; }
    slot = grCustomMetaShapeForJoint(grCustomMetaRuntimeLineJointIndex[line_id]);
    if (slot == NULL || line_id < slot->line_start ||
        line_id >= slot->line_start + slot->line_count) { return fallback; }
    local = line_id - slot->line_start;
    wrapper = slot->clone_slot == GR_CUSTOM_META_NO_INDEX
        ? grCustomMetaRuntimeComponents[slot->component_index].wrapper
        : grCustomMetaRuntimeClones[slot->clone_slot].wrapper;
    if (wrapper == NULL) { return fallback; }
    HSD_JObjSetupMatrix(wrapper);
    if (!grCustomMetaShapeNormal(HSD_JObjGetMtxPtr(wrapper),
        slot->normals[local][0], slot->normals[local][1], &nx, &ny)) { return fallback; }
    if (fabsf(ny) >= fabsf(nx)) {
        return ny >= 0 ? GR_CUSTOM_META_LINE_FLOOR : GR_CUSTOM_META_LINE_CEILING;
    }
    return nx >= 0 ? GR_CUSTOM_META_LINE_RIGHT_WALL : GR_CUSTOM_META_LINE_LEFT_WALL;
}

static bool grCustomMetaShapeCanDrawTree(HSD_JObj* node)
{
    HSD_DObj* dobj;
    HSD_JObj* child;
    if (node == NULL) { return true; }
    if (!(node->flags & (JOBJ_PTCL | JOBJ_SPLINE))) {
        for (dobj = node->u.dobj; dobj != NULL; dobj = dobj->next) {
            HSD_PObj* pobj;
            for (pobj = dobj->pobj; pobj != NULL; pobj = pobj->next) {
                if (!grCustomShapeRenderCanDraw(pobj)) { return false; }
            }
        }
    }
    for (child = node->child; child != NULL; child = child->next) {
        if (!grCustomMetaShapeCanDrawTree(child)) { return false; }
    }
    return true;
}

/* Scratch is shared only during a synchronous edit. No published state changes
 * until all segments, references, matrices and capacity have been checked. */
typedef struct GrCustomMetaShapeBuild {
    Vec2 vertices[GR_CUSTOM_META_SHAPE_VERTICES];
    u16 package_vertices[GR_CUSTOM_META_SHAPE_VERTICES];
    MapLine lines[GR_CUSTOM_META_SHAPE_LINES];
    u16 package_lines[GR_CUSTOM_META_SHAPE_LINES];
    u8 endpoints[GR_CUSTOM_META_SHAPE_LINES];
    f32 normals[GR_CUSTOM_META_SHAPE_LINES][2];
    u16 line_count, vertex_count;
} GrCustomMetaShapeBuild;
static bool grCustomMetaKindsWorldSafe(const GrCustomEditCollisionKinds* kinds,
    const GrCustomMetaShapeBuild* build, const MapJoint* joint, Mtx matrix, f32 margin);
static GrCustomMetaShapeBuild grCustomMetaShapeScratch;
static GrCustomShapeCollisionSegment grCustomMetaShapeSegments[GR_CUSTOM_META_SHAPE_LINES];

typedef struct GrCustomMetaGeometryState {
    f32 edit[5];
    f32 target[5];
    f32 linked[GR_CUSTOM_META_MAX_LINKED_VISUALS][5];
    Mtx world;
    const GrCustomEditMotion* motion;
    const GrCustomEditCollisionKinds* kinds;
} GrCustomMetaGeometryState;

/* Pure final-state transform preparation: do not update collision using the
 * previously installed cage while a saved cage/route is still being loaded. */
static bool grCustomMetaShapeTarget(const GrCustomMetaComponent* component,
    f32 bx, f32 by, f32 br, f32 bsx, f32 bsy, const f32 edit[5], f32 out[5])
{
    f32 old, angle, lx, ly, old_c, old_s, c, s;
    u16 i;
    for (i = 0; i < 5; i++) if (!grCustomMetaFloatIsFinite(edit[i])) return false;
    if (component->scale_x <= 0 || component->scale_y <= 0 ||
        fabsf(edit[3]) <= .01F || edit[4] <= .01F) return false;
    old = component->rotation * GR_CUSTOM_META_DEG_TO_RAD;
    angle = edit[2] * GR_CUSTOM_META_DEG_TO_RAD;
    old_c = cosf(old); old_s = sinf(old);
    c = cosf(angle); s = sinf(angle);
    lx = ((bx - component->x) * old_c + (by - component->y) * old_s) / component->scale_x;
    ly = (-(bx - component->x) * old_s + (by - component->y) * old_c) / component->scale_y;
    out[0] = edit[0] + lx * edit[3] * c - ly * edit[4] * s;
    out[1] = edit[1] + lx * edit[3] * s + ly * edit[4] * c;
    out[2] = br + angle - old;
    out[3] = bsx * edit[3] / component->scale_x;
    out[4] = bsy * edit[4] / component->scale_y;
    for (i = 0; i < 5; i++) if (!grCustomMetaFloatIsFinite(out[i])) return false;
    return out[3] != 0 && out[4] != 0;
}

static bool grCustomMetaShapeTargetWorld(HSD_JObj* wrapper, const f32 target[5], Mtx world)
{
    Mtx local, inverse, parent;
    Vec3 scale, angles, translation;
    if (wrapper == NULL) return false;
    HSD_JObjSetupMatrix(wrapper);
    scale = wrapper->scale; translation = wrapper->translate;
    angles.x = wrapper->rotate.x; angles.y = wrapper->rotate.y; angles.z = wrapper->rotate.z;
    HSD_MtxSRT(local, &scale, &angles, &translation, NULL);
    if (!PSMTXInverse(local, inverse)) return false;
    /* A cage-only edit retains the current affine transform. SetupMatrix and
     * the inverse check still refresh parents and reject singular local SRTs.
     * Keep malformed unedited fields on the original reconstruction path. */
    if (translation.x == target[0] && translation.y == target[1] &&
        angles.z == target[2] && scale.x == target[3] && scale.y == target[4] &&
        grCustomMetaFloatIsFinite(translation.z) &&
        grCustomMetaFloatIsFinite(angles.x) &&
        grCustomMetaFloatIsFinite(angles.y) &&
        grCustomMetaFloatIsFinite(scale.z)) {
        memcpy(world, HSD_JObjGetMtxPtr(wrapper), sizeof(Mtx));
        return true;
    }
    PSMTXConcat(HSD_JObjGetMtxPtr(wrapper), inverse, parent);
    translation.x = target[0]; translation.y = target[1]; angles.z = target[2];
    scale.x = target[3]; scale.y = target[4];
    HSD_MtxSRT(local, &scale, &angles, &translation, NULL);
    PSMTXConcat(parent, local, world);
    return true;
}

static void grCustomMetaShapeApplyTarget(HSD_JObj* wrapper, const f32 target[5])
{
    /* Native setters dirty the descendant tree even when the value is equal. */
    if (wrapper->translate.x != target[0]) HSD_JObjSetTranslateX(wrapper, target[0]);
    if (wrapper->translate.y != target[1]) HSD_JObjSetTranslateY(wrapper, target[1]);
    if (wrapper->rotate.z != target[2]) HSD_JObjSetRotationZ(wrapper, target[2]);
    if (wrapper->scale.x != target[3]) HSD_JObjSetScaleX(wrapper, target[3]);
    if (wrapper->scale.y != target[4]) HSD_JObjSetScaleY(wrapper, target[4]);
}

static void grCustomMetaShapeCommitGeometry(u16 component_index, u16 clone_slot,
    s16 joint_id, const GrCustomMetaGeometryState* state)
{
    u16 i;
    if (state == NULL) return;
    if (clone_slot == GR_CUSTOM_META_NO_INDEX) {
        GrCustomMetaRuntimeComponent* item = &grCustomMetaRuntimeComponents[component_index];
        grCustomMetaShapeApplyTarget(item->wrapper, state->target);
        item->edit_x = state->edit[0]; item->edit_y = state->edit[1]; item->edit_rotation = state->edit[2];
        item->edit_scale_x = state->edit[3]; item->edit_scale_y = state->edit[4]; item->reset_motion_previous = 1;
        if (state->motion != NULL) { item->motion = *state->motion; item->motion_override = 1; }
        if (component_index == grCustomMetaRuntimeLinkedVisualComponent)
            for (i = 0; i < grCustomMetaRuntimeLinkedVisualCount; i++)
                grCustomMetaShapeApplyTarget(grCustomMetaRuntimeLinkedVisuals[i].wrapper, state->linked[i]);
    } else {
        GrCustomMetaRuntimeClone* item = &grCustomMetaRuntimeClones[clone_slot];
        grCustomMetaShapeApplyTarget(item->wrapper, state->target);
        item->edit_x = state->edit[0]; item->edit_y = state->edit[1]; item->edit_rotation = state->edit[2];
        item->edit_scale_x = state->edit[3]; item->edit_scale_y = state->edit[4]; item->reset_motion_previous = 1;
        if (state->motion != NULL) { item->motion = *state->motion; item->motion_override = 1; }
    }
    if (joint_id >= 0) grCustomMetaSetJointMirrored(joint_id, state->edit[3] < 0);
}

/* A positive cage area is not enough at large world coordinates: float32 can
 * round both ends of a short segment to one point. Bound rounding error over
 * the entire route, before publishing either geometry, transforms or motion. */
static f32 grCustomMetaShapeUlp(f32 magnitude)
{
    GrCustomMetaFloatBits bits;
    u32 exponent;
    bits.value = fabsf(magnitude);
    exponent = (bits.bits >> 23) & 255;
    bits.bits = exponent > 23 ? (exponent - 23) << 23 : 1;
    return bits.value;
}

static void grCustomMetaShapeMotionMargin(u16 component_index, u16 clone_slot,
    const GrCustomEditMotion* proposed, f32* margin)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, component_index);
    const GrCustomEditMotion* edit = proposed;
    const GrCustomMetaMotion* motion;
    f32 extent = 0;
    u16 i;
    if (edit == NULL) {
        if (clone_slot == GR_CUSTOM_META_NO_INDEX) {
            if (grCustomMetaRuntimeComponents[component_index].motion_override)
                edit = &grCustomMetaRuntimeComponents[component_index].motion;
        } else if (grCustomMetaRuntimeClones[clone_slot].motion_override) {
            edit = &grCustomMetaRuntimeClones[clone_slot].motion;
        }
    }
    if (edit != NULL) {
        for (i = 0; edit->type && i < edit->count; i++) {
            f32 value = fabsf(edit->points[i].x) + fabsf(edit->points[i].y);
            if (value > extent) { extent = value; }
        }
    } else if ((motion = grCustomMetaGetMotion(package, component->motion_index)) != NULL) {
        if (motion->type == GR_CUSTOM_META_MOTION_TYPE_PATH) {
            for (i = 0; i < motion->point_count; i++) {
                const GrCustomMetaMotionPoint* point = grCustomMetaGetMotionPoint(package, motion->point_start + i);
                f32 value = fabsf(point->x - component->x) + fabsf(point->y - component->y);
                if (value > extent) { extent = value; }
            }
        } else {
            f32 a = fabsf(motion->start_x - component->x) + fabsf(motion->start_y - component->y);
            f32 b = fabsf(motion->end_x - component->x) + fabsf(motion->end_y - component->y);
            extent = a > b ? a : b;
        }
    }
    /* Current pose can be anywhere on the route. Twice the maximum absolute
     * offset encloses every other interpolated position, including closed paths. */
    *margin = 2 * extent * fabsf(Ground_801C0498());
}

static bool grCustomMetaShapeWorldRangeSafe(const GrCustomMetaShapeBuild* build,
    u16 line_start, u16 count, Mtx matrix, f32 margin)
{
    u16 i;
    if (!grCustomMetaFloatIsFinite(margin)) { return false; }
    for (i = 0; i < count; i++) {
        const MapLine* line = build != NULL ? &build->lines[i] : &grCustomMetaRuntimeLines[line_start + i];
        Vec3 a, b, wa, wb;
        f32 dx, dy, max_x, max_y;
        if (line->hi_flags & LINE_FLAG_EMPTY) continue;
        if (build != NULL) {
            a.x = build->vertices[line->v0_idx].x; a.y = build->vertices[line->v0_idx].y;
            b.x = build->vertices[line->v1_idx].x; b.y = build->vertices[line->v1_idx].y;
        } else {
            CollVtx* vertices = mpGetGroundCollVtx();
            a.x = GR_CUSTOM_COLL_BASE_X(vertices[line->v0_idx]); a.y = GR_CUSTOM_COLL_BASE_Y(vertices[line->v0_idx]);
            b.x = GR_CUSTOM_COLL_BASE_X(vertices[line->v1_idx]); b.y = GR_CUSTOM_COLL_BASE_Y(vertices[line->v1_idx]);
        }
        a.z = b.z = 0;
        PSMTXMultVec(matrix, &a, &wa); PSMTXMultVec(matrix, &b, &wb);
        if (!grCustomMetaFloatIsFinite(wa.x) || !grCustomMetaFloatIsFinite(wa.y) ||
            !grCustomMetaFloatIsFinite(wb.x) || !grCustomMetaFloatIsFinite(wb.y)) { return false; }
        /* Difference before translation avoids cancellation in the test itself. */
        dx = fabsf(matrix[0][0] * (b.x - a.x) + matrix[0][1] * (b.y - a.y));
        dy = fabsf(matrix[1][0] * (b.x - a.x) + matrix[1][1] * (b.y - a.y));
        max_x = (fabsf(wa.x) > fabsf(wb.x) ? fabsf(wa.x) : fabsf(wb.x)) + margin;
        max_y = (fabsf(wa.y) > fabsf(wb.y) ? fabsf(wa.y) : fabsf(wb.y)) + margin;
        if ((!grCustomMetaFloatIsFinite(max_x) || !grCustomMetaFloatIsFinite(max_y)) ||
            (wa.x == wb.x && wa.y == wb.y) ||
            !(dx > 2 * grCustomMetaShapeUlp(max_x) || dy > 2 * grCustomMetaShapeUlp(max_y))) { return false; }
    }
    return true;
}

static bool grCustomMetaShapeWorldSafe(const GrCustomMetaShapeSlot* slot,
    const GrCustomMetaShapeBuild* build, Mtx matrix, f32 margin)
{
    return grCustomMetaShapeWorldRangeSafe(build, slot != NULL ? slot->line_start : 0,
        build != NULL ? build->line_count : slot->line_count, matrix, margin);
}

static bool grCustomMetaShapeOriginalWorldSafe(s16 joint_id, Mtx matrix, f32 margin)
{
    const MapJoint* joint;
    u16 group;
    if (joint_id < 0) return true;
    joint = grCustomMetaOriginalJoint(joint_id);
    for (group = 0; group < MapLineGroup_Count; group++) {
        const struct MapLineRange* range = &joint->ranges[group];
        if (range->start < 0 || range->count < 0 ||
            (u32) range->start + range->count > grCustomMetaRuntimeCollisionLineCount ||
            !grCustomMetaShapeWorldRangeSafe(NULL, range->start, range->count, matrix, margin)) return false;
    }
    return true;
}

static bool grCustomMetaShapeTransformSafe(s16 joint_id, HSD_JObj* wrapper,
    f32 x, f32 y, f32 rotation, f32 sx, f32 sy)
{
    GrCustomMetaShapeSlot* slot = grCustomMetaShapeForJoint(joint_id);
    Mtx local, inverse, parent, world;
    Vec3 scale, angles, translation;
    f32 margin;
    if (slot == NULL && !grCustomMetaJointHasKinds(joint_id)) { return true; }
    HSD_JObjSetupMatrix(wrapper);
    scale = wrapper->scale; translation = wrapper->translate;
    angles.x = wrapper->rotate.x; angles.y = wrapper->rotate.y; angles.z = wrapper->rotate.z;
    HSD_MtxSRT(local, &scale, &angles, &translation, NULL);
    if (!PSMTXInverse(local, inverse)) { return false; }
    PSMTXConcat(HSD_JObjGetMtxPtr(wrapper), inverse, parent);
    scale.x = sx; scale.y = sy; angles.z = rotation; translation.x = x; translation.y = y;
    HSD_MtxSRT(local, &scale, &angles, &translation, NULL);
    PSMTXConcat(parent, local, world);
    if (slot != NULL) {
        grCustomMetaShapeMotionMargin(slot->component_index, slot->clone_slot, NULL, &margin);
        if (!grCustomMetaShapeWorldSafe(slot, NULL, world, margin)) return false;
    } else { margin = 0; }
    {
        const MapJoint* joint = &grCustomMetaRuntimeJoints[joint_id];
        GrCustomEditCollisionKinds kinds;
        u16 group;
        for (group = 0; group < MapLineGroup_Count; group++) {
            const struct MapLineRange* range = &joint->ranges[group];
            if (range->count > 0) {
                u16 first = range->start;
                grCustomMetaShapeMotionMargin(grCustomMetaRuntimeLineComponentIndex[first],
                    grCustomMetaRuntimeLineCloneSlot[first], NULL, &margin);
                return grCustomMetaGetCollisionKinds(grCustomMetaRuntimeLineComponentIndex[first],
                    grCustomMetaRuntimeLineCloneSlot[first], &kinds) &&
                    grCustomMetaKindsWorldSafe(&kinds, NULL, joint, world, margin);
            }
        }
    }
    return true;
}

static bool grCustomMetaShapeMotionSafe(s16 joint_id, const GrCustomEditMotion* motion)
{
    GrCustomEditCollisionKinds kinds;
    GrCustomMetaShapeSlot* slot = grCustomMetaShapeForJoint(joint_id);
    HSD_JObj* wrapper;
    u16 component, clone, group;
    f32 margin;
    if (slot == NULL && !grCustomMetaJointHasKinds(joint_id)) { return true; }
    component = clone = GR_CUSTOM_META_NO_INDEX;
    if (slot != NULL) { component = slot->component_index; clone = slot->clone_slot; }
    else {
        const MapJoint* joint = &grCustomMetaRuntimeJoints[joint_id];
        for (group = 0; group < MapLineGroup_Count; group++) {
            const struct MapLineRange* range = &joint->ranges[group];
            if (range->count > 0) {
                component = grCustomMetaRuntimeLineComponentIndex[range->start];
                clone = grCustomMetaRuntimeLineCloneSlot[range->start]; break;
            }
        }
    }
    if (component == GR_CUSTOM_META_NO_INDEX) return false;
    wrapper = clone == GR_CUSTOM_META_NO_INDEX
        ? grCustomMetaRuntimeComponents[component].wrapper
        : grCustomMetaRuntimeClones[clone].wrapper;
    if (wrapper == NULL) { return false; }
    HSD_JObjSetupMatrix(wrapper);
    grCustomMetaShapeMotionMargin(component, clone, motion, &margin);
    return (slot == NULL || grCustomMetaShapeWorldSafe(slot, NULL, HSD_JObjGetMtxPtr(wrapper), margin)) &&
        grCustomMetaGetCollisionKinds(component, clone, &kinds) &&
        grCustomMetaKindsWorldSafe(&kinds, NULL,
            &grCustomMetaRuntimeJoints[joint_id], HSD_JObjGetMtxPtr(wrapper), margin);
}

static s16 grCustomMetaShapeVertex(GrCustomMetaShapeBuild* build,
    u16 package_vertex, f32 x, f32 y)
{
    u16 i;
    if (!grCustomMetaFloatIsFinite(x) || !grCustomMetaFloatIsFinite(y)) { return -1; }
    if (package_vertex != GR_CUSTOM_META_NO_INDEX) {
        for (i = 0; i < build->vertex_count; i++) {
            if (build->package_vertices[i] == package_vertex) { return i; }
        }
    }
    if (build->vertex_count == GR_CUSTOM_META_SHAPE_VERTICES) { return -1; }
    i = build->vertex_count++;
    build->vertices[i].x = x; build->vertices[i].y = y;
    build->package_vertices[i] = package_vertex;
    return i;
}

static void grCustomMetaShapeSourcePointRotated(const GrCustomMetaComponent* component,
    const GrCustomMetaVertex* source, f32 c, f32 s, f32* x, f32* y)
{
    f32 sx = source->x, sy = source->y;
    if (component->motion_index == GR_CUSTOM_META_NO_INDEX) {
        sx -= component->x; sy -= component->y;
    }
    *x = (sx * c + sy * s) / component->scale_x;
    *y = (-sx * s + sy * c) / component->scale_y;
}

static void grCustomMetaShapeSourcePoint(const GrCustomMetaComponent* component,
    const GrCustomMetaVertex* source, f32* x, f32* y)
{
    grCustomMetaShapeSourcePointRotated(component, source,
        cosf(component->rotation * GR_CUSTOM_META_DEG_TO_RAD),
        sinf(component->rotation * GR_CUSTOM_META_DEG_TO_RAD), x, y);
}

#include "grcustommetacollision.inc"

static s16 grCustomMetaShapeNeighbor(GrCustomMetaShapeBuild* build,
    const GrCustomMetaHeader* package, s16 source_id, bool previous)
{
    u16 steps;
    for (steps = 0; source_id >= 0 && steps < package->line_count; steps++) {
        const GrCustomMetaLine* source = grCustomMetaGetLine(package, source_id);
        s16 i;
        if (source == NULL) { return -1; }
        if (previous) {
            for (i = build->line_count - 1; i >= 0; i--) {
                if (build->package_lines[i] == source_id) { return i; }
            }
        } else {
            for (i = 0; i < build->line_count; i++) {
                if (build->package_lines[i] == source_id) { return i; }
            }
        }
        if (!grCustomMetaPackageLineEmpty(package, source)) { return -1; }
        source_id = previous ? source->prev0 : source->next0;
    }
    return -1;
}

/* A protected base side can stay geometrically fixed while adjacent cage cells
 * shear. Its source axis normal is semantic metadata, not necessarily the exact
 * perpendicular of a diagonal imported edge. Transforming that normal through
 * the shear can turn an unchanged wall into a floor and extend the ledge chain.
 * Keep its source normal only when every emitted fragment is still unchanged;
 * old unrestricted shapes and other pieces retain ordinary classification. */
static bool grCustomMetaShapeKeepsBaseSide(const GrCustomMetaComponent* component,
    const GrCustomMetaLine* source, int count,
    f32 x0, f32 y0, f32 x1, f32 y1)
{
    int i;
    if (!grCustomLibraryIsBase(component) ||
        (source->hi_flags & GR_CUSTOM_META_LINE_KIND_MASK) == GR_CUSTOM_META_LINE_FLOOR) {
        return false;
    }
    for (i = 0; i < count; i++) {
        const GrCustomShapeCollisionSegment* p = &grCustomMetaShapeSegments[i];
        if (fabsf(p->x0 - (x0 + p->t0 * (x1 - x0))) > 16 * GRCES_EPSILON ||
            fabsf(p->y0 - (y0 + p->t0 * (y1 - y0))) > 16 * GRCES_EPSILON ||
            fabsf(p->x1 - (x0 + p->t1 * (x1 - x0))) > 16 * GRCES_EPSILON ||
            fabsf(p->y1 - (y0 + p->t1 * (y1 - y0))) > 16 * GRCES_EPSILON) {
            return false;
        }
    }
    return count > 0;
}

static bool grCustomMetaBuildShape(u16 component_index, const GrCustomEditShape* shape,
    const GrCustomMetaBounds* bounds, GrCustomMetaShapeBuild* build)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, component_index);
    GrCustomShapeCollisionContext split;
    Mtx frame;
    f32 width = bounds->right - bounds->left, height = bounds->top - bounds->bottom;
    f32 c = cosf(component->rotation * GR_CUSTOM_META_DEG_TO_RAD);
    f32 s = sinf(component->rotation * GR_CUSTOM_META_DEG_TO_RAD);
    u16 source_id, i;
    if (!grCustomShapeCollisionPrepare(&split, shape)) return false;
    memcpy(frame, grCustomMetaCollisionStorage->component_frame[component_index], sizeof(frame));
    memset(build, 0, sizeof(*build));
    for (source_id = 0; source_id < package->line_count; source_id++) {
        const GrCustomMetaLine* source = grCustomMetaGetLine(package, source_id);
        f32 x0, y0, x1, y1, nx = 0, ny = 0, local_nx, local_ny;
        int count, segment;
        bool keep_side;
        s16 previous_vertex = -1;
        if (source->component_index != component_index || grCustomMetaPackageLineEmpty(package, source)) { continue; }
        grCustomMetaShapeSourcePointRotated(component, grCustomMetaGetVertex(package, source->v0), c, s, &x0, &y0);
        grCustomMetaShapeSourcePointRotated(component, grCustomMetaGetVertex(package, source->v1), c, s, &x1, &y1);
        count = grCustomShapeCollisionSplitPrepared(&split,
            (x0 - bounds->left) / width, (y0 - bounds->bottom) / height,
            (x1 - bounds->left) / width, (y1 - bounds->bottom) / height,
            grCustomMetaShapeSegments, GR_CUSTOM_META_SHAPE_LINES - build->line_count);
        if (count < 0 || count == 0) { return false; }
        keep_side = grCustomMetaShapeKeepsBaseSide(component, source, count,
            (x0 - bounds->left) / width, (y0 - bounds->bottom) / height,
            (x1 - bounds->left) / width, (y1 - bounds->bottom) / height);
        switch (source->hi_flags & GR_CUSTOM_META_LINE_KIND_MASK) {
        case GR_CUSTOM_META_LINE_FLOOR: ny = 1; break;
        case GR_CUSTOM_META_LINE_CEILING: ny = -1; break;
        case GR_CUSTOM_META_LINE_RIGHT_WALL: nx = 1; break;
        case GR_CUSTOM_META_LINE_LEFT_WALL: nx = -1; break;
        default: return false;
        }
        local_nx = (nx * c + ny * s) * component->scale_x;
        local_ny = (-nx * s + ny * c) * component->scale_y;
        for (segment = 0; segment < count; segment++) {
            const GrCustomShapeCollisionSegment* part = &grCustomMetaShapeSegments[segment];
            Vec3 input, output;
            Mtx jacobian;
            s16 v0, v1;
            MapLine* target;
            u16 index = build->line_count;
            input.x = bounds->left + part->x0 * width;
            input.y = bounds->bottom + part->y0 * height; input.z = 0;
            PSMTXMultVec(frame, &input, &output);
            v0 = previous_vertex >= 0 ? previous_vertex : grCustomMetaShapeVertex(build, source->v0, output.x, output.y);
            input.x = bounds->left + part->x1 * width;
            input.y = bounds->bottom + part->y1 * height;
            PSMTXMultVec(frame, &input, &output);
            v1 = grCustomMetaShapeVertex(build, segment == count - 1 ? source->v1 : GR_CUSTOM_META_NO_INDEX, output.x, output.y);
            if (v0 < 0 || v1 < 0) { return false; }
            previous_vertex = v1;
            PSMTXIdentity(jacobian);
            jacobian[0][0] = part->jacobian[0];
            jacobian[0][1] = part->jacobian[1] * width / height;
            jacobian[1][0] = part->jacobian[2] * height / width;
            jacobian[1][1] = part->jacobian[3];
            nx = local_nx; ny = local_ny;
            if ((!keep_side && !grCustomMetaShapeNormal(jacobian, local_nx, local_ny, &nx, &ny)) ||
                !grCustomMetaShapeNormal(frame, nx, ny, &build->normals[index][0], &build->normals[index][1])) { return false; }
            target = &build->lines[index];
            target->v0_idx = v0; target->v1_idx = v1;
            target->hi_flags = source->hi_flags; target->lo_flags = source->lo_flags;
            target->prev_id0 = segment == 0 ? -1 : index - 1;
            target->next_id0 = segment == count - 1 ? -1 : index + 1;
            target->prev_id1 = target->next_id1 = -1;
            build->package_lines[index] = source_id;
            build->endpoints[index] = 4 | (segment == 0 ? 1 : 0) | (segment == count - 1 ? 2 : 0);
            build->line_count++;
        }
    }
    for (i = 0; i < build->line_count; i++) {
        const GrCustomMetaLine* source = grCustomMetaGetLine(package, build->package_lines[i]);
        if (build->endpoints[i] & 1) { build->lines[i].prev_id0 = grCustomMetaShapeNeighbor(build, package, source->prev0, true); }
        if (build->endpoints[i] & 2) { build->lines[i].next_id0 = grCustomMetaShapeNeighbor(build, package, source->next0, false); }
    }
    return true;
}

static void grCustomMetaShapeDisableJoint(s16 joint_id)
{
    u16 i, group;
    if (joint_id < 0) { return; }
    mpLib_80057BC0(joint_id);
    /* Clone acquisition may leave unused original capacity outside its live
     * ranges. Retire every owned line once before relying on active ranges. */
    if (grCustomMetaShapeForJoint(joint_id) == NULL) {
        for (i = 0; i < grCustomMetaRuntimeCollisionLineCount; i++) {
            if (grCustomMetaRuntimeLineJointIndex[i] != joint_id) { continue; }
            grCustomMetaCollisionStorage->line_inactive[i] = 1;
            mpGetGroundCollLine()[i].flags &= ~LINE_FLAG_ENABLED;
        }
        return;
    }
    /* An active shape's retired arena tails are already inactive. */
    for (group = 0; group < MapLineGroup_Count; group++) {
        const struct MapLineRange* range = &grCustomMetaRuntimeJoints[joint_id].ranges[group];
        for (i = range->start; i < range->start + range->count &&
             i < grCustomMetaRuntimeCollisionLineCount; i++) {
            if (grCustomMetaRuntimeLineJointIndex[i] != joint_id) { continue; }
            grCustomMetaCollisionStorage->line_inactive[i] = 1;
            mpGetGroundCollLine()[i].flags &= ~LINE_FLAG_ENABLED;
        }
    }
}

static void grCustomMetaShapeEnableJoint(s16 joint_id, bool hidden)
{
    if (joint_id < 0) { return; }
    if (!hidden) { mpJointListAdd(joint_id); }
    mpLib_80055E9C(joint_id);
    mpJointUpdateBounding(joint_id);
    grCustomMetaRefreshJointKinds(joint_id);
    mpLib_80057424(joint_id);
}

static GrCustomMetaShapeSlot* grCustomMetaShapeForOwner(u16 component, u16 clone)
{
    u16 i;
    for (i = 0; i < GR_CUSTOM_META_MAX_SHAPED_COMPONENTS; i++) {
        GrCustomMetaShapeSlot* slot = &grCustomMetaCollisionStorage->shapes[i];
        if (slot->active && slot->component_index == component && slot->clone_slot == clone) { return slot; }
    }
    return NULL;
}

static bool grCustomMetaShapeSurfaceRange(u16 component, u16 clone,
    u16* start, u16* end)
{
    GrCustomMetaShapeSlot* slot;
    const MapJoint* joint;
    s16 joint_id;
    u16 group;
    if (!grCustomMetaCollisionStorageIsLive() ||
        component >= grCustomMetaRuntimeComponentCount ||
        component >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS) return false;
    if (clone == GR_CUSTOM_META_NO_INDEX) {
        if (!grCustomMetaRuntimeComponents[component].registered) return false;
        joint_id = grCustomMetaRuntimeComponents[component].joint_id;
    } else {
        if (clone >= grCustomMetaRuntimeCloneCapacity ||
            !grCustomMetaRuntimeClones[clone].active ||
            grCustomMetaRuntimeClones[clone].source_component_index != component)
            return false;
        joint_id = grCustomMetaRuntimeClones[clone].joint_id;
    }
    slot = grCustomMetaShapeForOwner(component, clone);
    if (slot == NULL || !slot->reserved || slot->joint_id != joint_id ||
        joint_id < 0 || joint_id >= grCustomMetaRuntimeCollisionJointCount ||
        slot->line_count > GR_CUSTOM_META_SHAPE_LINES ||
        (u32) slot->line_start + slot->line_count > grCustomMetaRuntimeCollisionLineCount)
        return false;
    joint = &grCustomMetaRuntimeJoints[joint_id];
    for (group = 0; group < MapLineGroup_Count; group++) {
        const struct MapLineRange* range = &joint->ranges[group];
        if (group == MapLineGroup_Dynamic) {
            if (range->start != slot->line_start || range->count != slot->line_count)
                return false;
        } else if (range->count != 0) return false;
    }
    *start = slot->line_start;
    *end = slot->line_start + slot->line_count;
    return true;
}

bool grCustomMetaGetShapeCollisionRange(u16 component, u16 clone,
    u16* start, u16* end)
{
    return start != NULL && end != NULL &&
        grCustomMetaShapeSurfaceRange(component, clone, start, end);
}

/* One optional identity preparation, owned independently of saved shape slots.
 * Source proofs share the published-binding helpers above. Invalidate clears
 * this key before source storage can be recycled at the same address. */
typedef struct GrCustomMetaShapeWarm {
    GrCustomEditShape shape;
    const GrCustomMetaHeader* package;
    GrCustomMetaBounds bounds;
    HSD_JObj* wrapper;
    HSD_JObj* canonical;
    HSD_JObj* visual;
    const GrCustomEditShape* profile;
    const GrCustomArtworkMeshSource* mesh_source;
    const GrCustomShapeRenderArtworkBinding* mesh_binding;
    HSD_PObj* mesh_pobj;
    u32 visual_generation;
    u16 component, clone;
    bool valid, ready;
} GrCustomMetaShapeWarm;
static GrCustomMetaShapeWarm grCustomMetaShapeWarm;

void grCustomMetaClearShapeWarm(void)
{
    grCustomShapeRenderRequestWarm(NULL);
    memset(&grCustomMetaShapeWarm, 0, sizeof(grCustomMetaShapeWarm));
}

static HSD_JObj* grCustomMetaShapeWarmOwner(u16 component, u16 clone)
{
    const GrCustomMetaRuntimeComponent* source;
    s16 joint;
    HSD_JObj* wrapper;
    if (!grCustomMetaCollisionStorageIsLive() ||
        component >= grCustomMetaRuntimeComponentCount ||
        component >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS) return NULL;
    source = &grCustomMetaRuntimeComponents[component];
    if (!source->registered || source->wrapper == NULL ||
        !grCustomMetaCollisionStorage->component_frame_valid[component]) return NULL;
    if (clone == GR_CUSTOM_META_NO_INDEX) {
        joint = source->joint_id; wrapper = source->wrapper;
    } else {
        const GrCustomMetaRuntimeClone* copy;
        if (clone >= grCustomMetaRuntimeCloneCapacity) return NULL;
        copy = &grCustomMetaRuntimeClones[clone];
        if (!copy->active || copy->source_component_index != component) return NULL;
        joint = copy->joint_id; wrapper = copy->wrapper;
    }
    return joint >= 0 && joint < grCustomMetaRuntimeCollisionJointCount ? wrapper : NULL;
}

static bool grCustomMetaShapeIdentity(const GrCustomEditShape* shape)
{
    unsigned int i;
    if (shape == NULL || shape->point_count < 4 || shape->point_count > GRCES_MAX_POINTS)
        return false;
    for (i = 0; i < shape->point_count; ++i)
        if (shape->points[i].source_x != shape->points[i].target_x ||
            shape->points[i].source_y != shape->points[i].target_y) return false;
    return true;
}

bool grCustomMetaShapeWarmLive(HSD_JObj* owner)
{
    const GrCustomMetaShapeWarm* warm = &grCustomMetaShapeWarm;
    const GrCustomMetaRuntimeComponent* source;
    GrCustomMetaShapeSlot* slot;
    if (!warm->valid || !warm->ready || owner == NULL || warm->wrapper != owner ||
        grCustomMetaShapeWarmOwner(warm->component, warm->clone) != owner) return false;
    source = &grCustomMetaRuntimeComponents[warm->component];
    if (source->wrapper != warm->canonical || source->wrapper->child != warm->visual ||
        source->visual_generation != warm->visual_generation) return false;
    slot = grCustomMetaShapeForOwner(warm->component, warm->clone);
    /* A real edit is always authoritative, even after a deferred warm tag. */
    return slot == NULL || grCustomMetaShapeIdentity(&slot->shape);
}

void grCustomMetaRequestShapeWarm(u16 component, u16 clone,
    const GrCustomEditShape* prepared)
{
    GrCustomMetaShapeSlot* slot = NULL;
    GrCustomMetaShapeWarm* warm = &grCustomMetaShapeWarm;
    const GrCustomMetaHeader* package;
    const GrCustomMetaComponent* definition;
    const GrCustomMetaRuntimeComponent* source;
    HSD_JObj* owner;
    u16 start, end;
    grCustomShapeRenderRequestWarm(NULL);
    if (prepared == NULL) {
        if (grCustomMetaShapeSurfaceRange(component, clone, &start, &end))
            slot = grCustomMetaShapeForOwner(component, clone);
        grCustomShapeRenderRequestWarm(slot != NULL ? &slot->shape : NULL);
        return;
    }
    owner = grCustomMetaShapeWarmOwner(component, clone);
    if (owner == NULL || !grCustomMetaShapeIdentity(prepared)) return;
    slot = grCustomMetaShapeForOwner(component, clone);
    if (slot != NULL && !grCustomMetaShapeIdentity(&slot->shape)) return;
    package = grCustomMetaGetActiveStagePackage();
    definition = grCustomMetaGetComponent(package, component);
    if (definition == NULL) return;
    source = &grCustomMetaRuntimeComponents[component];
    if (!warm->valid || warm->package != package || warm->component != component ||
        warm->clone != clone || warm->wrapper != owner || warm->canonical != source->wrapper ||
        warm->visual != source->wrapper->child || warm->visual_generation != source->visual_generation ||
        !grCustomEditShapeEqual(&warm->shape, prepared)) {
        grCustomMetaClearShapeWarm();
        if (!grCustomEditShapeValidate(prepared) ||
            !grCustomMetaGetPackageComponentLocalBounds(package, component, &warm->bounds)) return;
        warm->shape = *prepared;
        warm->ready = true;
        warm->package = package; warm->component = component; warm->clone = clone;
        warm->wrapper = owner; warm->canonical = source->wrapper;
        warm->visual = source->wrapper->child; warm->visual_generation = source->visual_generation;
        warm->profile = grCustomMetaArtworkSourceProfile(component);
        if (warm->profile != NULL && !grCustomShapeRenderProfileSafe(prepared, warm->profile))
            warm->profile = NULL;
        warm->mesh_source = grCustomArtworkMeshForPrototype(definition->prototype_hash);
        if (warm->mesh_source != NULL) {
            warm->mesh_binding = grCustomMetaArtworkSourceBinding(package, component,
                warm->canonical, warm->mesh_source, &warm->mesh_pobj);
            if (warm->mesh_binding == NULL) warm->ready = false;
            if (warm->mesh_binding != NULL &&
                !grCustomShapeRenderArtworkBindingSafe(prepared, warm->mesh_binding))
                warm->mesh_binding = NULL;
        }
        warm->valid = true;
    }
    if (warm->ready) grCustomShapeRenderRequestWarmPreview(owner);
}

bool grCustomMetaGetShapeWarmRenderBinding(HSD_JObj* root, HSD_JObj* owner,
    const GrCustomEditShape** shape, const GrCustomEditShape** profile,
    f32 bounds[4], Mtx world)
{
    const GrCustomMetaShapeWarm* warm = &grCustomMetaShapeWarm;
    bool matches;
    u16 linked;
    if (root == NULL || shape == NULL || profile == NULL || bounds == NULL || world == NULL ||
        !grCustomMetaShapeWarmLive(owner)) return false;
    matches = grCustomMetaShapeContains(owner, root);
    if (warm->clone == GR_CUSTOM_META_NO_INDEX &&
        warm->component == grCustomMetaRuntimeLinkedVisualComponent) {
        for (linked = 0; linked < grCustomMetaRuntimeLinkedVisualCount; ++linked)
            if (grCustomMetaShapeContains(grCustomMetaRuntimeLinkedVisuals[linked].wrapper, root))
                matches = true;
    }
    if (!matches) return false;
    HSD_JObjSetupMatrix(owner);
    PSMTXConcat(HSD_JObjGetMtxPtr(owner),
        grCustomMetaCollisionStorage->component_frame[warm->component], world);
    bounds[0] = warm->bounds.left; bounds[1] = warm->bounds.bottom;
    bounds[2] = warm->bounds.right; bounds[3] = warm->bounds.top;
    *shape = &warm->shape; *profile = warm->profile;
    return true;
}

const GrCustomShapeRenderArtworkBinding* grCustomMetaGetShapeWarmArtworkMeshBinding(
    HSD_JObj* owner, HSD_PObj* pobj, const GrCustomEditShape* snapshot,
    const Mtx* poses, int matrix_count, const f32 bounds[4])
{
    const GrCustomMetaShapeWarm* warm = &grCustomMetaShapeWarm;
    if (!grCustomMetaShapeWarmLive(owner) || warm->mesh_binding == NULL ||
        !grCustomMetaArtworkMeshAlias(pobj, warm->mesh_pobj) ||
        !grCustomMetaArtworkMeshPose(warm->mesh_source, poses, matrix_count, bounds) ||
        !grCustomEditShapeEqual(snapshot, &warm->shape)) return NULL;
    return warm->mesh_binding;
}

bool grCustomMetaShapeWarmArtworkMeshSourceValid(HSD_JObj* owner, HSD_PObj* pobj)
{
    const GrCustomMetaShapeWarm* warm = &grCustomMetaShapeWarm;
    return grCustomMetaShapeWarmLive(owner) && warm->mesh_binding != NULL &&
        grCustomMetaArtworkMeshAlias(pobj, warm->mesh_pobj) &&
        grCustomMetaArtworkMeshMatches(warm->mesh_pobj, warm->mesh_source);
}

static bool grCustomMetaSetShapeInternal(u16 component_index, u16 clone_slot,
    const GrCustomEditShape* shape, GrCustomMetaGeometryState* state)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    GrCustomMetaRuntimeComponent* component;
    GrCustomMetaShapeSlot* slot;
    GrCustomMetaShapeBuild* build = &grCustomMetaShapeScratch;
    GrCustomMetaBounds bounds;
    HSD_JObj* wrapper;
    s16 joint_id;
    bool hidden, valid;
    u32 started;
    f32 margin;
    u16 i, line_limit = GR_CUSTOM_META_SHAPE_LINES;
    u16 vertex_limit = GR_CUSTOM_META_SHAPE_VERTICES;
    s16 kind_slot;
    const GrCustomEditCollisionKinds* requested = state != NULL ? state->kinds : NULL;
    const GrCustomEditCollisionKinds* kinds;
    GrCustomEditCollisionKinds inherited_kinds;
    Mtx world;
    if (!grCustomMetaCollisionStorageIsLive() || package == NULL ||
        component_index >= package->component_count ||
        component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS) { return false; }
    component = &grCustomMetaRuntimeComponents[component_index];
    if (!component->registered || !grCustomMetaCollisionStorage->component_frame_valid[component_index]) { return false; }
    wrapper = component->wrapper; joint_id = component->joint_id; hidden = component->hidden;
    if (clone_slot != GR_CUSTOM_META_NO_INDEX) {
        GrCustomMetaRuntimeClone* clone;
        if (clone_slot >= grCustomMetaRuntimeCloneCapacity) { return false; }
        clone = &grCustomMetaRuntimeClones[clone_slot];
        if (!clone->active || clone->source_component_index != component_index) { return false; }
        wrapper = clone->wrapper; joint_id = clone->joint_id; hidden = clone->hidden;
    }
    kind_slot = grCustomMetaPrepareKinds(component_index, clone_slot, requested);
    if (kind_slot < 0) return false;
    kinds = requested;
    if (kinds == NULL) {
        if (!grCustomMetaGetCollisionKinds(component_index, clone_slot, &inherited_kinds)) return false;
        kinds = &inherited_kinds;
    }
    if (wrapper == NULL) return false;
    HSD_JObjSetupMatrix(wrapper);
    memcpy(world, state != NULL ? state->world : HSD_JObjGetMtxPtr(wrapper), sizeof(world));
    grCustomMetaShapeMotionMargin(component_index, clone_slot, state != NULL ? state->motion : NULL, &margin);
    slot = grCustomMetaShapeForOwner(component_index, clone_slot);
    if (shape == NULL || shape->point_count == 0) {
        if (!grCustomMetaKindsWorldSafe(kinds, NULL,
            joint_id < 0 ? NULL : grCustomMetaOriginalJoint(joint_id), world, margin)) return false;
        if (state != NULL) {
            if (!grCustomMetaShapeOriginalWorldSafe(joint_id, state->world, margin)) return false;
        }
        if (slot == NULL) {
            if (state != NULL) {
                grCustomMetaCommitKinds(component_index, clone_slot, kind_slot, requested, joint_id);
                grCustomMetaShapeCommitGeometry(component_index, clone_slot, joint_id, state);
                grCustomMetaShapeEnableJoint(joint_id, hidden);
                return joint_id < 0 || grCustomMetaApplySurfaceToLines(component_index, clone_slot,
                    clone_slot == GR_CUSTOM_META_NO_INDEX ? &grCustomMetaRuntimeComponentSurface[component_index]
                    : &grCustomMetaRuntimeCloneSurface[clone_slot]);
            }
            return true;
        }
        grCustomMetaCommitKinds(component_index, clone_slot, kind_slot, requested, joint_id);
        grCustomMetaShapeCommitGeometry(component_index, clone_slot, joint_id, state);
        grCustomMetaShapeDisableJoint(joint_id);
        if (joint_id >= 0) {
            grCustomMetaRuntimeJoints[joint_id] = slot->original_joint;
            for (i = 0; i < grCustomMetaRuntimeCollisionLineCount; i++) {
                u16 group;
                if (grCustomMetaRuntimeLineJointIndex[i] != joint_id) { continue; }
                for (group = 0; group < MapLineGroup_Count; group++) {
                    struct MapLineRange* range = &slot->original_joint.ranges[group];
                    if (i >= range->start && i < range->start + range->count) {
                        grCustomMetaCollisionStorage->line_inactive[i] = 0;
                    }
                }
            }
        }
        slot->active = 0;
        grCustomMetaShapeEnableJoint(joint_id, hidden);
        return joint_id < 0 || grCustomMetaApplySurfaceToLines(component_index, clone_slot,
            clone_slot == GR_CUSTOM_META_NO_INDEX ? &grCustomMetaRuntimeComponentSurface[component_index]
            : &grCustomMetaRuntimeCloneSurface[clone_slot]);
    }
    if (slot != NULL && grCustomEditShapeEqual(&slot->shape, shape)) {
        if (!grCustomMetaKindsWorldSafe(kinds, NULL, &grCustomMetaRuntimeJoints[joint_id], world, margin)) return false;
        if (state != NULL) {
            if (!grCustomMetaShapeWorldSafe(slot, NULL, state->world, margin)) return false;
            grCustomMetaCommitKinds(component_index, clone_slot, kind_slot, requested, joint_id);
            grCustomMetaShapeCommitGeometry(component_index, clone_slot, joint_id, state);
            grCustomMetaShapeEnableJoint(joint_id, hidden);
            return joint_id < 0 || grCustomMetaApplySurfaceToLines(component_index, clone_slot,
                clone_slot == GR_CUSTOM_META_NO_INDEX ? &grCustomMetaRuntimeComponentSurface[component_index]
                : &grCustomMetaRuntimeCloneSurface[clone_slot]);
        }
        return true;
    }
    started = OSGetTick();
    valid = grCustomEditShapeValidate(shape);
    grCustomMetaShapeApplyValidateTicks += OSGetTick() - started;
    grCustomMetaShapeApplyValidateCalls++;
    if (!valid) { return false; }
    started = OSGetTick();
    valid = grCustomMetaGetComponentLocalBounds(component_index, &bounds) &&
        grCustomMetaShapeCanDrawTree(wrapper);
    if (valid && clone_slot == GR_CUSTOM_META_NO_INDEX &&
        component_index == grCustomMetaRuntimeLinkedVisualComponent)
    {
        for (i = 0; i < grCustomMetaRuntimeLinkedVisualCount; i++) {
            if (!grCustomMetaShapeCanDrawTree(grCustomMetaRuntimeLinkedVisuals[i].wrapper)) {
                valid = false; break;
            }
        }
    }
    grCustomMetaShapeApplySourceTicks += OSGetTick() - started;
    grCustomMetaShapeApplySourceCalls++;
    if (!valid) { return false; }
    started = OSGetTick();
    valid = grCustomMetaBuildShape(component_index, shape, &bounds, build);
    grCustomMetaShapeApplyBuildTicks += OSGetTick() - started;
    grCustomMetaShapeApplyBuildCalls++;
    if (!valid) { return false; }
    started = OSGetTick();
    valid = grCustomMetaKindsWorldSafe(kinds, build, NULL, world, margin);
    if (valid) {
        HSD_JObjSetupMatrix(wrapper);
        valid = grCustomMetaShapeWorldSafe(NULL, build,
            state != NULL ? state->world : HSD_JObjGetMtxPtr(wrapper), margin);
    }
    grCustomMetaShapeApplyWorldTicks += OSGetTick() - started;
    grCustomMetaShapeApplyWorldCalls++;
    if (!valid) { return false; }
    if (slot == NULL) {
        for (i = 0; i < GR_CUSTOM_META_MAX_SHAPED_COMPONENTS; i++) {
            if (!grCustomMetaCollisionStorage->shapes[i].active) {
                slot = &grCustomMetaCollisionStorage->shapes[i]; break;
            }
        }
        if (slot == NULL) { return false; }
        if (!slot->reserved &&
            ((u32) grCustomMetaRuntimeCollisionLineCount + GR_CUSTOM_META_SHAPE_LINES > GR_CUSTOM_META_MAX_COLLISION_LINES ||
             (u32) grCustomMetaRuntimeCollisionVertexCount + GR_CUSTOM_META_SHAPE_VERTICES > GR_CUSTOM_META_MAX_COLLISION_VERTICES)) { return false; }
    }
    if (mpGetGroundCollLine() == NULL || mpGetGroundCollVtx() == NULL) { return false; }
    /* An active owner's unused arena tail was initialized on acquisition and
     * remains inactive. Rewrite the new extent and clear any shrinking tail;
     * first use, reset/reuse and owner reassignment still initialize it all. */
    if (slot->active && joint_id >= 0) {
        u16 old_vertices = grCustomMetaRuntimeJoints[joint_id].vtx_count;
        if (old_vertices <= GR_CUSTOM_META_SHAPE_VERTICES)
            vertex_limit = old_vertices > build->vertex_count ? old_vertices : build->vertex_count;
        line_limit = slot->line_count > build->line_count ? slot->line_count : build->line_count;
    }
    /* Commit begins here. */
    started = OSGetTick();
    grCustomMetaCommitKinds(component_index, clone_slot, kind_slot, requested, joint_id);
    grCustomMetaShapeCommitGeometry(component_index, clone_slot, joint_id, state);
    if (!slot->reserved) {
        slot->line_start = grCustomMetaRuntimeCollisionLineCount;
        slot->vertex_start = grCustomMetaRuntimeCollisionVertexCount;
        grCustomMetaRuntimeCollisionLineCount += GR_CUSTOM_META_SHAPE_LINES;
        grCustomMetaRuntimeCollisionVertexCount += GR_CUSTOM_META_SHAPE_VERTICES;
        grCustomMetaRuntimeCollData.line_count = grCustomMetaRuntimeCollisionLineCount;
        grCustomMetaRuntimeCollData.vert_count = grCustomMetaRuntimeCollisionVertexCount;
        grCustomMetaRuntimeCollData.ranges[MapLineGroup_Dynamic].count += GR_CUSTOM_META_SHAPE_LINES;
        slot->reserved = 1;
    }
    if (!slot->active) {
        slot->artwork_profile_checked = 0;
        slot->artwork_profile = NULL;
        slot->artwork_profile_source = NULL;
        slot->artwork_mesh_checked = 0;
        slot->artwork_mesh_binding = NULL;
        slot->artwork_mesh_source = NULL;
        slot->artwork_mesh_pobj = NULL;
        slot->artwork_mesh_root = NULL;
        if (joint_id >= 0) { slot->original_joint = grCustomMetaRuntimeJoints[joint_id]; }
    }
    grCustomMetaShapeDisableJoint(joint_id);
    slot->shape = *shape; slot->bounds = bounds;
    slot->artwork_profile_checked &= 1; /* Source pins remain valid; cage changed. */
    slot->artwork_mesh_checked &= 1;
    slot->component_index = component_index; slot->clone_slot = clone_slot;
    slot->joint_id = joint_id; slot->line_count = build->line_count; slot->active = 1;
    for (i = 0; i < vertex_limit; i++) {
        u16 index = slot->vertex_start + i;
        CollVtx* vertex = &mpGetGroundCollVtx()[index];
        memset(vertex, 0, sizeof(*vertex));
        grCustomMetaRuntimeVertexPackageIndex[index] = GR_CUSTOM_META_NO_INDEX;
        if (i < build->vertex_count) {
            GR_CUSTOM_COLL_BASE_X(*vertex) = build->vertices[i].x; GR_CUSTOM_COLL_BASE_Y(*vertex) = build->vertices[i].y;
            grCustomMetaRuntimeVerts[index].x = build->vertices[i].x;
            grCustomMetaRuntimeVerts[index].y = build->vertices[i].y;
        }
    }
    for (i = 0; i < line_limit; i++) {
        u16 index = slot->line_start + i;
        MapLine* line = &grCustomMetaRuntimeLines[index];
        CollLine* collision = &mpGetGroundCollLine()[index];
        memset(line, 0, sizeof(*line));
        GR_CUSTOM_COLL_LINE(*collision) = line; collision->flags = 0;
        grCustomMetaRuntimeLineJointIndex[index] = joint_id;
        grCustomMetaRuntimeLineComponentIndex[index] = component_index;
        grCustomMetaRuntimeLineCloneSlot[index] = clone_slot;
        grCustomMetaRuntimeLinePackageIndex[index] = GR_CUSTOM_META_NO_INDEX;
        grCustomMetaRuntimeLineLedgeEndpoints[index] = 0;
        grCustomMetaCollisionStorage->line_source_endpoints[index] = 4;
        grCustomMetaCollisionStorage->line_inactive[index] = 1;
        if (i >= build->line_count) { continue; }
        *line = build->lines[i];
        line->v0_idx += slot->vertex_start; line->v1_idx += slot->vertex_start;
        if (line->prev_id0 >= 0) { line->prev_id0 += slot->line_start; }
        if (line->next_id0 >= 0) { line->next_id0 += slot->line_start; }
        if (joint_id >= 0 && grCustomMetaRuntimeJointMirrored[joint_id]) {
            u16 vertex = line->v0_idx;
            s16 neighbor = line->prev_id0;
            line->v0_idx = line->v1_idx; line->v1_idx = vertex;
            line->prev_id0 = line->next_id0; line->next_id0 = neighbor;
        }
        grCustomMetaRuntimeLinePackageIndex[index] = build->package_lines[i];
        grCustomMetaCollisionStorage->line_source_endpoints[index] = build->endpoints[i];
        grCustomMetaCollisionStorage->line_inactive[index] = 0;
        slot->normals[i][0] = build->normals[i][0]; slot->normals[i][1] = build->normals[i][1];
        collision->flags = line->hi_flags;
        if (hidden) { collision->flags |= LINE_FLAG_HIDDEN; }
    }
    if (joint_id >= 0) {
        MapJoint* joint = &grCustomMetaRuntimeJoints[joint_id];
        memset(joint, 0, sizeof(*joint));
        joint->vtx_start = slot->vertex_start; joint->vtx_count = build->vertex_count;
        joint->ranges[MapLineGroup_Dynamic].start = slot->line_start;
        joint->ranges[MapLineGroup_Dynamic].count = build->line_count;
        if (build->vertex_count) { grCustomMetaSetLocalJointBounds(joint, mpGetGroundCollVtx()); }
    }
    grCustomMetaShapeApplyPublishTicks += OSGetTick() - started;
    grCustomMetaShapeApplyPublishCalls++;
    started = OSGetTick();
    grCustomMetaShapeEnableJoint(joint_id, hidden);
    valid = joint_id < 0 || grCustomMetaApplySurfaceToLines(component_index, clone_slot,
        clone_slot == GR_CUSTOM_META_NO_INDEX ? &grCustomMetaRuntimeComponentSurface[component_index]
        : &grCustomMetaRuntimeCloneSurface[clone_slot]);
    grCustomMetaShapeApplyEnableTicks += OSGetTick() - started;
    grCustomMetaShapeApplyEnableCalls++;
    return valid;
}

bool grCustomMetaSetComponentShape(u16 component_index, const GrCustomEditShape* shape)
{
    return grCustomMetaSetShapeInternal(component_index, GR_CUSTOM_META_NO_INDEX, shape, NULL);
}

bool grCustomMetaSetCloneShape(u16 slot, const GrCustomEditShape* shape)
{
    if (!grCustomMetaCollisionStorageIsLive() || slot >= grCustomMetaRuntimeCloneCapacity ||
        !grCustomMetaRuntimeClones[slot].active) { return false; }
    return grCustomMetaSetShapeInternal(grCustomMetaRuntimeClones[slot].source_component_index, slot, shape, NULL);
}

static bool grCustomMetaSetGeometryState(u16 component_index, u16 clone_slot,
    f32 x, f32 y, f32 rotation, f32 scale_x, f32 scale_y,
    const GrCustomEditMotion* motion, const GrCustomEditShape* shape,
    const GrCustomEditCollisionKinds* kinds)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* source;
    GrCustomMetaRuntimeComponent* item;
    GrCustomMetaGeometryState state;
    HSD_JObj* wrapper;
    u16 i;
    if (!grCustomMetaCollisionStorageIsLive() || package == NULL ||
        component_index >= package->component_count || component_index >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS) return false;
    source = grCustomMetaGetComponent(package, component_index);
    item = &grCustomMetaRuntimeComponents[component_index];
    if (!item->registered || (motion != NULL && !grCustomMetaEditMotionIsValid(component_index, motion))) return false;
    state.edit[0] = x; state.edit[1] = y; state.edit[2] = rotation;
    state.edit[3] = scale_x; state.edit[4] = scale_y; state.motion = motion; state.kinds = kinds;
    wrapper = item->wrapper;
    if (clone_slot == GR_CUSTOM_META_NO_INDEX) {
        if (!grCustomMetaShapeTarget(source, item->base_x, item->base_y, item->base_rotation,
            item->base_scale_x, item->base_scale_y, state.edit, state.target)) return false;
        if (component_index == grCustomMetaRuntimeLinkedVisualComponent) {
            if (grCustomMetaRuntimeLinkedVisualCount > GR_CUSTOM_META_MAX_LINKED_VISUALS) return false;
            for (i = 0; i < grCustomMetaRuntimeLinkedVisualCount; i++) {
                const GrCustomMetaLinkedVisual* visual = &grCustomMetaRuntimeLinkedVisuals[i];
                if (visual->wrapper == NULL || !grCustomMetaShapeTarget(source,
                    visual->base_x, visual->base_y, visual->base_rotation, visual->base_scale_x,
                    visual->base_scale_y, state.edit, state.linked[i])) return false;
            }
        }
    } else {
        GrCustomMetaRuntimeClone* clone;
        if (clone_slot >= grCustomMetaRuntimeCloneCapacity) return false;
        clone = &grCustomMetaRuntimeClones[clone_slot];
        if (!clone->active || clone->source_component_index != component_index) return false;
        wrapper = clone->wrapper;
        if (!grCustomMetaShapeTarget(source, clone->base_x, clone->base_y, clone->base_rotation,
            clone->base_scale_x, clone->base_scale_y, state.edit, state.target)) return false;
    }
    if (!grCustomMetaSurfaceStateIsValid(clone_slot == GR_CUSTOM_META_NO_INDEX
            ? &grCustomMetaRuntimeComponentSurface[component_index] : &grCustomMetaRuntimeCloneSurface[clone_slot]) ||
        wrapper == NULL || mpGetGroundCollLine() == NULL || mpGetGroundCollVtx() == NULL ||
        !grCustomMetaShapeTargetWorld(wrapper, state.target, state.world)) return false;
    if (!grCustomMetaSetShapeInternal(component_index, clone_slot, shape, &state)) return false;
    if (clone_slot == GR_CUSTOM_META_NO_INDEX && source->motion_index != GR_CUSTOM_META_NO_INDEX)
        grCustomMetaRecordRuntimeVisualMotion(source->motion_index, grCustomMetaRuntimeMotionFrame, wrapper);
    return true;
}

bool grCustomMetaSetComponentGeometryState(u16 index, f32 x, f32 y,
    f32 rotation, f32 scale_x, f32 scale_y, const GrCustomEditMotion* motion,
    const GrCustomEditShape* shape)
{
    return grCustomMetaSetGeometryState(index, GR_CUSTOM_META_NO_INDEX, x, y,
        rotation, scale_x, scale_y, motion, shape, NULL);
}

bool grCustomMetaSetCloneGeometryState(u16 slot, f32 x, f32 y,
    f32 rotation, f32 scale_x, f32 scale_y, const GrCustomEditMotion* motion,
    const GrCustomEditShape* shape)
{
    if (!grCustomMetaCollisionStorageIsLive() || slot >= grCustomMetaRuntimeCloneCapacity) return false;
    return grCustomMetaSetGeometryState(grCustomMetaRuntimeClones[slot].source_component_index,
        slot, x, y, rotation, scale_x, scale_y, motion, shape, NULL);
}

bool grCustomMetaSetComponentGeometryStateWithKinds(u16 index, f32 x, f32 y,
    f32 rotation, f32 scale_x, f32 scale_y, const GrCustomEditMotion* motion,
    const GrCustomEditShape* shape, const GrCustomEditCollisionKinds* kinds)
{
    return grCustomMetaSetGeometryState(index, GR_CUSTOM_META_NO_INDEX, x, y,
        rotation, scale_x, scale_y, motion, shape, kinds);
}

bool grCustomMetaSetCloneGeometryStateWithKinds(u16 slot, f32 x, f32 y,
    f32 rotation, f32 scale_x, f32 scale_y, const GrCustomEditMotion* motion,
    const GrCustomEditShape* shape, const GrCustomEditCollisionKinds* kinds)
{
    if (!grCustomMetaCollisionStorageIsLive() || slot >= grCustomMetaRuntimeCloneCapacity) return false;
    return grCustomMetaSetGeometryState(grCustomMetaRuntimeClones[slot].source_component_index,
        slot, x, y, rotation, scale_x, scale_y, motion, shape, kinds);
}

static bool grCustomMetaInstallDefaultShape(u16 component_index)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, component_index);
    GrCustomEditShape shape;
    GrCustomEditCollisionKinds kinds;
    const u8* group;
    const u8* previous = grCustomMetaCollisionStorage->component_kind_defaults[component_index];
    bool installed;
    if (component == NULL || !grCustomMetaGetDefaultComponentShape(component_index, &shape) ||
        !grCustomMetaDecodePackageKinds(package, package->total_size, component_index, &kinds, &group)) return false;
    grCustomMetaCollisionStorage->component_kind_defaults[component_index] = group;
    if (kinds.count == 0) installed = shape.point_count == 0 || grCustomMetaSetComponentShape(component_index, &shape);
    else installed = grCustomMetaSetComponentGeometryStateWithKinds(component_index,
            component->x, component->y, component->rotation, component->scale_x,
            component->scale_y, NULL, &shape, &kinds);
    if (!installed) grCustomMetaCollisionStorage->component_kind_defaults[component_index] = previous;
    return installed;
}

static bool grCustomMetaEnsureDefaultGeometry(u16 component_index)
{
    if (grCustomMetaCollisionStorage->component_frame_valid[component_index]) return true;
    if (!grCustomMetaCaptureShapeFrame(component_index)) return false;
    if (grCustomMetaInstallDefaultShape(component_index)) return true;
    grCustomMetaCollisionStorage->component_frame_valid[component_index] = 0;
    return false;
}
