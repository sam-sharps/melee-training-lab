/* Source-edge kind overrides live independently of the deformation cage.
 * The pool is shared by edited instances, not reserved for every palette item. */
enum {
    GR_CUSTOM_META_KIND_ORIENTATION_DIRTY = 1,
    GR_CUSTOM_META_KIND_ORIENTATION_USED = 2
};
static u8 grCustomMetaKindFromBits(u32 bits)
{
    switch (bits & GR_CUSTOM_META_LINE_KIND_MASK) {
    case GR_CUSTOM_META_LINE_FLOOR: return GRCECK_FLOOR;
    case GR_CUSTOM_META_LINE_CEILING: return GRCECK_CEILING;
    case GR_CUSTOM_META_LINE_LEFT_WALL: return GRCECK_LEFT_WALL;
    case GR_CUSTOM_META_LINE_RIGHT_WALL: return GRCECK_RIGHT_WALL;
    default: return GRCECK_AUTO;
    }
}

static u32 grCustomMetaKindBits(u8 kind)
{
    switch (kind) {
    case GRCECK_FLOOR: return GR_CUSTOM_META_LINE_FLOOR;
    case GRCECK_CEILING: return GR_CUSTOM_META_LINE_CEILING;
    case GRCECK_LEFT_WALL: return GR_CUSTOM_META_LINE_LEFT_WALL;
    case GRCECK_RIGHT_WALL: return GR_CUSTOM_META_LINE_RIGHT_WALL;
    default: return 0;
    }
}

bool grCustomMetaGetPackageComponentSourceLine(const GrCustomMetaHeader* package,
    u16 component_index, u16 line_id, GrCustomMetaSourceLine* out)
{
    const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, component_index);
    const GrCustomMetaLine* line = grCustomMetaGetLine(package, line_id);
    const GrCustomMetaVertex* a;
    const GrCustomMetaVertex* b;
    GrCustomMetaBounds bounds;
    GrCustomMetaSourceLine result;
    f32 width, height;
    if (out == NULL || component == NULL || line == NULL ||
        line->component_index != component_index ||
        grCustomMetaPackageLineEmpty(package, line) ||
        !grCustomMetaGetPackageComponentLocalBounds(package, component_index, &bounds)) return false;
    a = grCustomMetaGetVertex(package, line->v0);
    b = grCustomMetaGetVertex(package, line->v1);
    if (a == NULL || b == NULL) return false;
    width = bounds.right - bounds.left; height = bounds.top - bounds.bottom;
    if (width <= 0 || height <= 0) return false;
    grCustomMetaShapeSourcePoint(component, a, &result.x0, &result.y0);
    grCustomMetaShapeSourcePoint(component, b, &result.x1, &result.y1);
    result.x0 = (result.x0 - bounds.left) / width;
    result.y0 = (result.y0 - bounds.bottom) / height;
    result.x1 = (result.x1 - bounds.left) / width;
    result.y1 = (result.y1 - bounds.bottom) / height;
    if (!grCustomMetaFloatIsFinite(result.x0) || !grCustomMetaFloatIsFinite(result.y0) ||
        !grCustomMetaFloatIsFinite(result.x1) || !grCustomMetaFloatIsFinite(result.y1)) return false;
    result.line_id = line_id; result.v0 = line->v0; result.v1 = line->v1;
    result.kind = grCustomMetaKindFromBits(line->hi_flags);
    if (result.kind == GRCECK_AUTO) return false;
    *out = result;
    return true;
}

bool grCustomMetaNextPackageComponentSourceLine(const GrCustomMetaHeader* package,
    u16 component, u16* cursor, GrCustomMetaSourceLine* out)
{
    if (package == NULL || cursor == NULL || out == NULL ||
        component >= package->component_count) return false;
    while (*cursor < package->line_count) {
        u16 line = (*cursor)++;
        if (grCustomMetaGetPackageComponentSourceLine(package, component, line, out)) return true;
    }
    return false;
}

static u8* grCustomMetaKindOwner(u16 component, u16 clone)
{
    if (!grCustomMetaCollisionStorageIsLive() || component >= grCustomMetaRuntimeComponentCount ||
        component >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS) return NULL;
    if (clone == GR_CUSTOM_META_NO_INDEX)
        return &grCustomMetaRuntimeComponents[component].collision_kind_slot;
    if (clone >= grCustomMetaRuntimeCloneCapacity || !grCustomMetaRuntimeClones[clone].active ||
        grCustomMetaRuntimeClones[clone].source_component_index != component) return NULL;
    return &grCustomMetaRuntimeClones[clone].collision_kind_slot;
}

static const GrCustomEditCollisionKinds* grCustomMetaOwnerKinds(u16 component, u16 clone)
{
    u8* owner = grCustomMetaKindOwner(component, clone);
    if (owner == NULL || *owner == 0 || *owner == GR_CUSTOM_META_KIND_AUTO_SLOT) return NULL;
    return &grCustomMetaCollisionStorage->collision_kinds[*owner - 1].kinds;
}

static const u8* grCustomMetaDefaultKindGroup(u16 component)
{
    return grCustomMetaCollisionStorageIsLive() && component < GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS
        ? grCustomMetaCollisionStorage->component_kind_defaults[component] : NULL;
}

static u8 grCustomMetaPackedKind(const u8* group, u16 source)
{
    u16 lo = 0, hi;
    if (group == NULL) return GRCECK_AUTO;
    hi = grCustomMetaShapeRead16(group + 2);
    while (lo < hi) {
        u16 mid = lo + (hi - lo) / 2;
        if (grCustomMetaShapeRead16(group + 4 + mid * 4) < source) lo = mid + 1;
        else hi = mid;
    }
    return lo < grCustomMetaShapeRead16(group + 2) &&
        grCustomMetaShapeRead16(group + 4 + lo * 4) == source ? group[6 + lo * 4] : GRCECK_AUTO;
}

static bool grCustomMetaKindsAreDefault(u16 component, const GrCustomEditCollisionKinds* kinds)
{
    const u8* group = grCustomMetaDefaultKindGroup(component);
    u16 i, count = group != NULL ? grCustomMetaShapeRead16(group + 2) : 0;
    if (kinds->count != count) return false;
    for (i = 0; i < count; i++)
        if (kinds->entries[i].line_id != grCustomMetaShapeRead16(group + 4 + i * 4) ||
            kinds->entries[i].kind != group[6 + i * 4]) return false;
    return true;
}

static u8 grCustomMetaFindKind(const GrCustomEditCollisionKinds* kinds, u16 source)
{
    u16 lo = 0, hi;
    if (kinds == NULL) return GRCECK_AUTO;
    hi = kinds->count;
    while (lo < hi) {
        u16 mid = lo + (hi - lo) / 2;
        if (kinds->entries[mid].line_id < source) lo = mid + 1;
        else hi = mid;
    }
    return lo < kinds->count && kinds->entries[lo].line_id == source
        ? kinds->entries[lo].kind : GRCECK_AUTO;
}

bool grCustomMetaGetCollisionKinds(u16 component, u16 clone, GrCustomEditCollisionKinds* out)
{
    const GrCustomEditCollisionKinds* kinds;
    const u8* group;
    u8* owner;
    u16 i;
    if (out == NULL || (owner = grCustomMetaKindOwner(component, clone)) == NULL) return false;
    kinds = grCustomMetaOwnerKinds(component, clone);
    memset(out, 0, sizeof(*out));
    if (kinds != NULL) *out = *kinds;
    else if (*owner == 0 && (group = grCustomMetaDefaultKindGroup(component)) != NULL) {
        out->count = grCustomMetaShapeRead16(group + 2);
        for (i = 0; i < out->count; i++) {
            out->entries[i].line_id = grCustomMetaShapeRead16(group + 4 + i * 4);
            out->entries[i].kind = group[6 + i * 4];
        }
    }
    return true;
}

static u32 grCustomMetaForcedLineKind(s32 line_id)
{
    u16 component, clone, source;
    u8* owner;
    if (!grCustomMetaCollisionStorageIsLive() || line_id < 0 ||
        line_id >= grCustomMetaRuntimeCollisionLineCount || !grCustomMetaShapeLineActive(line_id)) return 0;
    component = grCustomMetaRuntimeLineComponentIndex[line_id];
    clone = grCustomMetaRuntimeLineCloneSlot[line_id];
    source = grCustomMetaRuntimeLinePackageIndex[line_id];
    owner = grCustomMetaKindOwner(component, clone);
    if (owner != NULL && *owner == 0)
        return grCustomMetaKindBits(grCustomMetaPackedKind(grCustomMetaDefaultKindGroup(component), source));
    return grCustomMetaKindBits(grCustomMetaFindKind(grCustomMetaOwnerKinds(component, clone), source));
}

u8 grCustomMetaGetEffectiveLineKind(u16 component, u16 clone, u16 line_id)
{
    CollLine* lines = mpGetGroundCollLine();
    u16 i;
    u8 result = 0;
    bool found = false;
    if (lines == NULL || grCustomMetaKindOwner(component, clone) == NULL) return GRCECK_AUTO;
    for (i = 0; i < grCustomMetaRuntimeCollisionLineCount; i++) {
        u8 kind;
        if (!grCustomMetaRuntimeLineTargetsSurface(i, component, clone) ||
            grCustomMetaRuntimeLinePackageIndex[i] != line_id ||
            (lines[i].flags & LINE_FLAG_EMPTY)) continue;
        kind = grCustomMetaKindFromBits(lines[i].flags);
        if (found && kind != result) return GRCECK_AUTO;
        result = kind; found = true;
    }
    return result;
}

static s16 grCustomMetaPrepareKinds(u16 component, u16 clone,
    const GrCustomEditCollisionKinds* kinds)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    u8* owner = grCustomMetaKindOwner(component, clone);
    u16 i;
    if (owner == NULL || package == NULL) return -1;
    if (kinds == NULL) return *owner;
    if (kinds->count > GRCECK_MAX_ENTRIES || kinds->reserved) return -1;
    for (i = 0; i < kinds->count; i++) {
        const GrCustomEditCollisionKindEntry* entry = &kinds->entries[i];
        const GrCustomMetaLine* line = grCustomMetaGetLine(package, entry->line_id);
        if (entry->reserved || !grCustomMetaKindBits(entry->kind) ||
            (i && kinds->entries[i - 1].line_id >= entry->line_id) || line == NULL ||
            line->component_index != component || grCustomMetaPackageLineEmpty(package, line)) return -1;
    }
    if (grCustomMetaKindsAreDefault(component, kinds)) return 0;
    if (kinds->count == 0) return GR_CUSTOM_META_KIND_AUTO_SLOT;
    if (*owner && *owner != GR_CUSTOM_META_KIND_AUTO_SLOT) return *owner;
    for (i = 0; i < GR_CUSTOM_META_MAX_SHAPED_COMPONENTS; i++)
        if (!grCustomMetaCollisionStorage->collision_kinds[i].active) return i + 1;
    return -1;
}

static void grCustomMetaCommitKinds(u16 component, u16 clone, s16 slot,
    const GrCustomEditCollisionKinds* kinds, s16 joint_id)
{
    u8* owner = grCustomMetaKindOwner(component, clone);
    if (joint_id >= 0 && (*owner || slot || grCustomMetaDefaultKindGroup(component) != NULL ||
            (grCustomMetaCollisionStorage->kind_orientation_dirty[joint_id] & GR_CUSTOM_META_KIND_ORIENTATION_USED)))
        grCustomMetaCollisionStorage->kind_orientation_dirty[joint_id] =
            GR_CUSTOM_META_KIND_ORIENTATION_DIRTY | GR_CUSTOM_META_KIND_ORIENTATION_USED;
    if (kinds == NULL) return;
    if (*owner && *owner != GR_CUSTOM_META_KIND_AUTO_SLOT && *owner != slot)
        memset(&grCustomMetaCollisionStorage->collision_kinds[*owner - 1], 0, sizeof(GrCustomMetaKindSlot));
    *owner = slot;
    if (slot && slot != GR_CUSTOM_META_KIND_AUTO_SLOT) {
        GrCustomMetaKindSlot* target = &grCustomMetaCollisionStorage->collision_kinds[slot - 1];
        target->kinds = *kinds; target->active = 1;
    }
}

static bool grCustomMetaOwnerHasKinds(u16 component, u16 clone)
{
    u8* owner = grCustomMetaKindOwner(component, clone);
    return owner != NULL && *owner != GR_CUSTOM_META_KIND_AUTO_SLOT &&
        (*owner != 0 || grCustomMetaDefaultKindGroup(component) != NULL);
}

static bool grCustomMetaJointHasKinds(s16 joint_id)
{
    u16 i;
    if (!grCustomMetaCollisionStorageIsLive() || joint_id < 0) return false;
    for (i = 0; i < grCustomMetaRuntimeComponentCount; i++)
        if (grCustomMetaRuntimeComponents[i].joint_id == joint_id)
            return grCustomMetaOwnerHasKinds(i, GR_CUSTOM_META_NO_INDEX);
    for (i = 0; i < grCustomMetaRuntimeCloneCapacity; i++)
        if (grCustomMetaRuntimeClones[i].active && grCustomMetaRuntimeClones[i].joint_id == joint_id)
            return grCustomMetaOwnerHasKinds(grCustomMetaRuntimeClones[i].source_component_index, i);
    return false;
}

/* This preflight uses the final projected endpoints, including current/final
 * parent transform. An axis that rounds away is not a usable native surface. */
static bool grCustomMetaKindSpanSafe(u8 kind, Vec2 a, Vec2 b, Mtx matrix, f32 margin)
{
    Vec3 p, q, wa, wb;
    f32 first, second, magnitude;
    if (kind == GRCECK_AUTO) return true;
    p.x = a.x; p.y = a.y; p.z = 0;
    q.x = b.x; q.y = b.y; q.z = 0;
    PSMTXMultVec(matrix, &p, &wa); PSMTXMultVec(matrix, &q, &wb);
    if (kind == GRCECK_FLOOR || kind == GRCECK_CEILING) { first = wa.x; second = wb.x; }
    else { first = wa.y; second = wb.y; }
    magnitude = (fabsf(first) > fabsf(second) ? fabsf(first) : fabsf(second)) + margin;
    return grCustomMetaFloatIsFinite(first) && grCustomMetaFloatIsFinite(second) &&
        grCustomMetaFloatIsFinite(magnitude) &&
        fabsf(second - first) > 2 * grCustomMetaShapeUlp(magnitude);
}

static bool grCustomMetaKindsWorldSafe(const GrCustomEditCollisionKinds* kinds,
    const GrCustomMetaShapeBuild* build, const MapJoint* joint, Mtx matrix, f32 margin)
{
    u16 i, group;
    if (kinds == NULL || kinds->count == 0) return true;
    if (build != NULL) {
        for (i = 0; i < build->line_count; i++) {
            const MapLine* line = &build->lines[i];
            if (!grCustomMetaKindSpanSafe(grCustomMetaFindKind(kinds, build->package_lines[i]),
                build->vertices[line->v0_idx], build->vertices[line->v1_idx], matrix, margin)) return false;
        }
        return true;
    }
    if (joint == NULL) return false;
    for (group = 0; group < MapLineGroup_Count; group++) {
        const struct MapLineRange* range = &joint->ranges[group];
        for (i = range->start; i < range->start + range->count; i++) {
            const MapLine* line = &grCustomMetaRuntimeLines[i];
            CollVtx* vertices = mpGetGroundCollVtx();
            Vec2 a, b;
            u8 kind = grCustomMetaFindKind(kinds, grCustomMetaRuntimeLinePackageIndex[i]);
            if (kind == GRCECK_AUTO || (line->hi_flags & LINE_FLAG_EMPTY)) continue;
            a.x = GR_CUSTOM_COLL_BASE_X(vertices[line->v0_idx]); a.y = GR_CUSTOM_COLL_BASE_Y(vertices[line->v0_idx]);
            b.x = GR_CUSTOM_COLL_BASE_X(vertices[line->v1_idx]); b.y = GR_CUSTOM_COLL_BASE_Y(vertices[line->v1_idx]);
            if (!grCustomMetaKindSpanSafe(kind, a, b, matrix, margin)) return false;
        }
    }
    return true;
}

/* Only an edit/rotation changes orientation. Translation-only gameplay motion
 * never builds this scratch map. The arrays add no retained heap allocations. */
static s16 grCustomMetaKindFirst[GR_CUSTOM_META_MAX_PACKAGE_LINES];
static s16 grCustomMetaKindLast[GR_CUSTOM_META_MAX_PACKAGE_LINES];

static s16 grCustomMetaKindNeighbor(const GrCustomMetaHeader* package,
    s16 source, bool previous)
{
    u16 steps;
    for (steps = 0; source >= 0 && steps < package->line_count; steps++) {
        const GrCustomMetaLine* line = grCustomMetaGetLine(package, source);
        if (line == NULL) return -1;
        if (!grCustomMetaPackageLineEmpty(package, line))
            return previous ? grCustomMetaKindLast[source] : grCustomMetaKindFirst[source];
        source = previous ? line->prev0 : line->next0;
    }
    return -1;
}

static void grCustomMetaSwapLine(MapLine* line)
{
    u16 vertex = line->v0_idx;
    s16 previous = line->prev_id0;
    line->v0_idx = line->v1_idx; line->v1_idx = vertex;
    line->prev_id0 = line->next_id0; line->next_id0 = previous;
}

static bool grCustomMetaOrientJointKinds(s16 joint_id)
{
    const GrCustomMetaHeader* package;
    CollVtx* vertices;
    u16 i, clone = GR_CUSTOM_META_NO_INDEX;
    u16 start = 0, end = grCustomMetaRuntimeCollisionLineCount;
    if (!grCustomMetaCollisionStorageIsLive() || joint_id < 0 ||
        !(grCustomMetaCollisionStorage->kind_orientation_dirty[joint_id] & GR_CUSTOM_META_KIND_ORIENTATION_DIRTY)) return false;
    package = grCustomMetaGetActiveStagePackage(); vertices = mpGetGroundCollVtx();
    if (package == NULL || vertices == NULL) return false;
    for (i = 0; i < grCustomMetaRuntimeCloneCapacity; i++) {
        if (grCustomMetaRuntimeClones[i].active && grCustomMetaRuntimeClones[i].joint_id == joint_id) {
            clone = i; break;
        }
    }
    /* Each active clone has one collision owner. First acquisition retires
     * its original spare lines before publishing a shaped range, so the two
     * clone-filtered passes need only that range. Originals can join other
     * components; retain their full scan and the final cross-owner cleanup. */
    if (clone != GR_CUSTOM_META_NO_INDEX) {
        grCustomMetaShapeSurfaceRange(
            grCustomMetaRuntimeClones[clone].source_component_index,
            clone, &start, &end);
    }
    memset(grCustomMetaKindFirst, -1, sizeof(grCustomMetaKindFirst));
    memset(grCustomMetaKindLast, -1, sizeof(grCustomMetaKindLast));
    for (i = start; i < end; i++) {
        u16 source = grCustomMetaRuntimeLinePackageIndex[i];
        if (grCustomMetaRuntimeLineCloneSlot[i] != clone ||
            !grCustomMetaShapeLineActive(i) || source >= package->line_count ||
            grCustomMetaPackageLineEmpty(package, grCustomMetaGetLine(package, source))) continue;
        if (grCustomMetaKindFirst[source] < 0) grCustomMetaKindFirst[source] = i;
        grCustomMetaKindLast[source] = i;
        if (grCustomMetaRuntimeLineJointIndex[i] == joint_id &&
            (grCustomMetaCollisionStorage->line_source_endpoints[i] & 8)) {
            grCustomMetaSwapLine(&grCustomMetaRuntimeLines[i]);
            grCustomMetaCollisionStorage->line_source_endpoints[i] &= (u8) ~8;
        }
    }
    /* Restore source-directed adjacency before applying this choice. Original
     * neighbors are retained only where their final directed endpoints join. */
    for (i = start; i < end; i++) {
        u16 source_id = grCustomMetaRuntimeLinePackageIndex[i];
        const GrCustomMetaLine* source;
        MapLine* line = &grCustomMetaRuntimeLines[i];
        u8 endpoints;
        u32 kind;
        f32 delta;
        s16 previous, next, owner_joint = grCustomMetaRuntimeLineJointIndex[i];
        bool owned = owner_joint == joint_id;
        if (grCustomMetaRuntimeLineCloneSlot[i] != clone || !grCustomMetaShapeLineActive(i) ||
            source_id >= package->line_count) continue;
        source = grCustomMetaGetLine(package, source_id);
        if (grCustomMetaPackageLineEmpty(package, source)) continue;
        endpoints = grCustomMetaCollisionStorage->line_source_endpoints[i];
        previous = (endpoints & 4) && !(endpoints & 1) ? i - 1
            : grCustomMetaKindNeighbor(package, source->prev0, true);
        next = (endpoints & 4) && !(endpoints & 2) ? i + 1
            : grCustomMetaKindNeighbor(package, source->next0, false);
        if (!owned && !(previous >= 0 && grCustomMetaRuntimeLineJointIndex[previous] == joint_id) &&
            !(next >= 0 && grCustomMetaRuntimeLineJointIndex[next] == joint_id)) continue;
        line->prev_id0 = previous; line->next_id0 = next;
        if (((owner_joint >= 0 && grCustomMetaRuntimeJointMirrored[owner_joint]) != 0) ^
            ((endpoints & 8) != 0)) {
            line->prev_id0 = next; line->next_id0 = previous;
        }
        if (!owned) continue;
        kind = grCustomMetaForcedLineKind(i);
        if (!kind) continue;
        delta = (kind & (GR_CUSTOM_META_LINE_FLOOR | GR_CUSTOM_META_LINE_CEILING))
            ? vertices[line->v1_idx].pos.x - vertices[line->v0_idx].pos.x
            : vertices[line->v1_idx].pos.y - vertices[line->v0_idx].pos.y;
        if (((kind == GR_CUSTOM_META_LINE_FLOOR || kind == GR_CUSTOM_META_LINE_LEFT_WALL) && delta < 0) ||
            ((kind == GR_CUSTOM_META_LINE_CEILING || kind == GR_CUSTOM_META_LINE_RIGHT_WALL) && delta > 0)) {
            grCustomMetaSwapLine(line);
            grCustomMetaCollisionStorage->line_source_endpoints[i] |= 8;
        }
    }
    for (i = 0; i < grCustomMetaRuntimeCollisionLineCount; i++) {
        MapLine* line = &grCustomMetaRuntimeLines[i];
        bool owned = grCustomMetaRuntimeLineJointIndex[i] == joint_id;
        if (!grCustomMetaShapeLineActive(i)) continue;
        if (owned || (line->prev_id0 >= 0 && grCustomMetaRuntimeLineJointIndex[line->prev_id0] == joint_id) ||
            (line->next_id0 >= 0 && grCustomMetaRuntimeLineJointIndex[line->next_id0] == joint_id)) {
            if (line->prev_id0 >= 0 && grCustomMetaRuntimeLines[line->prev_id0].v1_idx != line->v0_idx)
                line->prev_id0 = -1;
            if (line->next_id0 >= 0 && grCustomMetaRuntimeLines[line->next_id0].v0_idx != line->v1_idx)
                line->next_id0 = -1;
        }
        /* Secondary joins are rebuilt by mpLib's ordinary island pass. Never
         * retain one that still describes a pre-reversal endpoint. */
        if (owned || (line->prev_id1 >= 0 && grCustomMetaRuntimeLineJointIndex[line->prev_id1] == joint_id)) line->prev_id1 = -1;
        if (owned || (line->next_id1 >= 0 && grCustomMetaRuntimeLineJointIndex[line->next_id1] == joint_id)) line->next_id1 = -1;
    }
    /* Inactive original lines may still carry an earlier reversal. Retain the
     * used bit so a later shape reset restores those newly active lines too. */
    grCustomMetaCollisionStorage->kind_orientation_dirty[joint_id] &=
        (u8) ~GR_CUSTOM_META_KIND_ORIENTATION_DIRTY;
    return true;
}

static void grCustomMetaDirtyJointKinds(s16 joint_id)
{
    if (grCustomMetaCollisionStorageIsLive() && joint_id >= 0)
        grCustomMetaCollisionStorage->kind_orientation_dirty[joint_id] |= GR_CUSTOM_META_KIND_ORIENTATION_DIRTY;
}
