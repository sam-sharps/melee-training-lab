/* Read installed collision once per query; never repartition the shape cage.
 * BuildShape emits each source edge consecutively. SetShapeInternal disables
 * every original line and installs ALL fragments, including the first, in
 * that same order within one reserved shape arena. */
static bool grCustomMetaSnapLine(u16 index, CollLine* lines, CollVtx* vertices)
{
    const MapLine* line = GR_CUSTOM_COLL_LINE(lines[index]);
    const Vec2 *a, *b;
    u32 kind = lines[index].flags & GR_CUSTOM_META_LINE_KIND_MASK;
    if (!line || !grCustomMetaShapeLineActive(index) ||
        !(lines[index].flags & LINE_FLAG_ENABLED) ||
        (lines[index].flags & (LINE_FLAG_EMPTY | LINE_FLAG_HIDDEN)) ||
        (kind != GR_CUSTOM_META_LINE_FLOOR && kind != GR_CUSTOM_META_LINE_CEILING &&
         kind != GR_CUSTOM_META_LINE_LEFT_WALL && kind != GR_CUSTOM_META_LINE_RIGHT_WALL) ||
        grCustomMetaRuntimeLineComponentIndex[index] >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS ||
        grCustomMetaRuntimeLinePackageIndex[index] == GR_CUSTOM_META_NO_INDEX ||
        (grCustomMetaRuntimeLineCloneSlot[index] != GR_CUSTOM_META_NO_INDEX &&
         grCustomMetaRuntimeLineCloneSlot[index] >= GR_CUSTOM_META_MAX_RUNTIME_CLONES) ||
        line->v0_idx >= grCustomMetaRuntimeCollisionVertexCount ||
        line->v1_idx >= grCustomMetaRuntimeCollisionVertexCount) return false;
    a = &vertices[line->v0_idx].pos; b = &vertices[line->v1_idx].pos;
    return grCustomMetaFloatIsFinite(a->x) && grCustomMetaFloatIsFinite(a->y) &&
           grCustomMetaFloatIsFinite(b->x) && grCustomMetaFloatIsFinite(b->y) &&
           (a->x != b->x || a->y != b->y);
}

/* Shared vertex identity avoids joining nearby but disconnected geometry.
 * A tiny relative angular tolerance absorbs float32 transform roundoff, not
 * real cage bends. Opposing/backtracking runs remain separate. */
static bool grCustomMetaSnapExtend(CollVtx* vertices, u16* a, u16* b,
                                  const MapLine* next)
{
    u16 shared, other;
    f32 dx, dy, ex, ey, cross, dot;
    bool at_end;
    if (next->v0_idx == *b || next->v1_idx == *b) {
        shared = *b; at_end = true;
    } else if (next->v0_idx == *a || next->v1_idx == *a) {
        shared = *a; at_end = false;
    } else return false;
    other = next->v0_idx == shared ? next->v1_idx : next->v0_idx;
    dx = vertices[*b].pos.x - vertices[*a].pos.x;
    dy = vertices[*b].pos.y - vertices[*a].pos.y;
    ex = vertices[other].pos.x - vertices[shared].pos.x;
    ey = vertices[other].pos.y - vertices[shared].pos.y;
    if (!at_end) { ex = -ex; ey = -ey; }
    cross = dx * ey - dy * ex; dot = dx * ex + dy * ey;
    if (dot <= 0.0F || cross * cross >
        0.0000000001F * (dx * dx + dy * dy) * (ex * ex + ey * ey)) return false;
    if (at_end) *b = other;
    else *a = other;
    return true;
}

bool grCustomMetaNextRuntimeSurface(u16* cursor, GrCustomMetaRuntimeSurface* out)
{
    CollLine* lines = mpGetGroundCollLine();
    CollVtx* vertices = mpGetGroundCollVtx();
    f32 scale = Ground_801C0498();
    u16 index, next, a, b;
    const GrCustomMetaLine* source;
    if (!cursor || !out || !grCustomMetaCollisionStorageIsLive() ||
        !lines || !vertices || !grCustomMetaFloatIsFinite(scale) || scale <= 0.0F ||
        grCustomMetaRuntimeCollisionLineCount > GR_CUSTOM_META_MAX_COLLISION_LINES) return false;
    index = *cursor;
    while (index < grCustomMetaRuntimeCollisionLineCount &&
           !grCustomMetaSnapLine(index, lines, vertices)) ++index;
    *cursor = index;
    if (index == grCustomMetaRuntimeCollisionLineCount ||
        index > grCustomMetaRuntimeCollisionLineCount) return false;
    a = GR_CUSTOM_COLL_LINE(lines[index])->v0_idx; b = GR_CUSTOM_COLL_LINE(lines[index])->v1_idx;
    next = index + 1;
    while (next < grCustomMetaRuntimeCollisionLineCount &&
           grCustomMetaRuntimeLineComponentIndex[next] == grCustomMetaRuntimeLineComponentIndex[index] &&
           grCustomMetaRuntimeLineCloneSlot[next] == grCustomMetaRuntimeLineCloneSlot[index] &&
           grCustomMetaRuntimeLinePackageIndex[next] == grCustomMetaRuntimeLinePackageIndex[index] &&
           (lines[next].flags & GR_CUSTOM_META_LINE_KIND_MASK) ==
               (lines[index].flags & GR_CUSTOM_META_LINE_KIND_MASK) &&
           grCustomMetaSnapLine(next, lines, vertices) &&
           grCustomMetaSnapExtend(vertices, &a, &b, GR_CUSTOM_COLL_LINE(lines[next]))) ++next;
    *cursor = next;
    out->x0 = vertices[a].pos.x / scale; out->y0 = vertices[a].pos.y / scale;
    out->x1 = vertices[b].pos.x / scale; out->y1 = vertices[b].pos.y / scale;
    out->component = grCustomMetaRuntimeLineComponentIndex[index];
    out->clone = grCustomMetaRuntimeLineCloneSlot[index];
    out->source_line = grCustomMetaRuntimeLinePackageIndex[index];
    source = grCustomMetaGetLine(grCustomMetaGetActiveStagePackage(), out->source_line);
    out->source_kind = source != NULL && source->component_index == out->component ?
        grCustomMetaKindFromBits(source->hi_flags) : GRCECK_AUTO;
    return true;
}
