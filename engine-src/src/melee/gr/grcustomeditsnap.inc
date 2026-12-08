/* Transient editor magnets. Keep raw movement as a residual, so slow stick
 * motion can cross a magnet instead of repeatedly starting from its center.
 * Geometry is borrowed from the collision adapter, never rebuilt here. */
#define SNAP_PIXELS 7.0f
#define SNAP_DEGREES 3.0f
/* Covers the runtime's 3,072 native + 33 * 256 shaped line slots, while
 * still bounding a faulty host/provider that never reports its end. */
#define SNAP_MAX_LINES 12288

typedef struct SnapPosition {
    GrCustomEditModelPoint raw, reference[2], anchor[2];
    float extent[2], correction[2], distance[2];
    int label[2];
} SnapPosition;

static void snap_clear(GrCustomEditModel* m)
{
    m->snap_flags = m->snap_label = m->snap_context = 0;
    m->snap_offset.x = m->snap_offset.y = m->snap_angle_offset = 0.0f;
}

static int snap_allowed(const GrCustomEditModel* m)
{
    return m->snap_enabled && !m->snap_bypass;
}

static void snap_box(const GrCustomEditModelItem* item,
                     GrCustomEditModelFrame* frame)
{
    GrCustomEditModelPoint p[4];
    float l, r, b, t;
    int i;
    item_corners(item, p);
    l = r = p[0].x; b = t = p[0].y;
    for (i = 1; i < 4; ++i) {
        l = minf(l, p[i].x); r = maxf(r, p[i].x);
        b = minf(b, p[i].y); t = maxf(t, p[i].y);
    }
    frame->x = (l + r) * 0.5f; frame->y = (b + t) * 0.5f;
    frame->width = r - l; frame->height = t - b; frame->rotation = 0;
}

static void snap_axis(SnapPosition* q, int axis, float offset,
                      GrCustomEditModelPoint target, int label)
{
    float value = axis ? q->raw.y : q->raw.x;
    float correction = (axis ? target.y : target.x) - value - offset;
    float distance = absf(correction);
    /* Stable iteration order resolves exact ties. Center landmarks precede
     * edges; an equally close edge cannot steal the center cue. */
    if (distance >= q->distance[axis]) return;
    q->distance[axis] = distance; q->correction[axis] = correction;
    q->reference[axis] = target; q->anchor[axis] = q->raw;
    if (axis) q->anchor[axis].y += offset + correction;
    else q->anchor[axis].x += offset + correction;
    q->label[axis] = label;
}

static int snap_owner(const GrCustomEditModel* m, int id, int selected)
{
    int i = index_id(&m->stage, id);
    return i >= 0 && visible(&m->stage.items[i]) &&
        (selected ? i == m->stage.primary :
         m->mode == GRCEM_DRAFT || !m->stage.selected[i]);
}

static void snap_publish(GrCustomEditModel* m, const SnapPosition* q)
{
    m->snap_flags = 0; m->snap_label = 0;
    if (q->label[0]) {
        m->snap_flags |= GRCEM_SNAP_X; m->snap_label = q->label[0];
        m->snap_target_x = q->reference[0]; m->snap_anchor_x = q->anchor[0];
        m->snap_anchor_x.y += q->correction[1];
    }
    if (q->label[1]) {
        m->snap_flags |= GRCEM_SNAP_Y;
        if (!m->snap_label) m->snap_label = q->label[1];
        m->snap_target_y = q->reference[1]; m->snap_anchor_y = q->anchor[1];
        m->snap_anchor_y.x += q->correction[0];
    }
}

static GrCustomEditModelPoint snap_body(GrCustomEditModel* m,
    GrCustomEditModelPoint delta)
{
    SnapPosition q;
    GrCustomEditModelFrame f, other;
    GrCustomEditModelPoint p;
    GrCustomEditSnapLine line;
    int i, j, axis, cursor = 0, count = 0;
    float half, edge;
    memset(&q, 0, sizeof(q));
    if (m->mode == GRCEM_DRAFT) snap_box(&m->draft, &f);
    else if (!selection_frame(&m->stage, 0, &f)) return delta;
    q.raw.x = f.x + delta.x; q.raw.y = f.y + delta.y;
    q.extent[0] = f.width * 0.5f; q.extent[1] = f.height * 0.5f;
    q.distance[0] = q.distance[1] = SNAP_PIXELS * m->snap_units;
    p.x = 0; p.y = q.raw.y;
    snap_axis(&q, 0, 0, p, GRCEM_SNAP_CENTER);
    for (i = 0; i < m->stage.count; ++i) {
        if (!visible(&m->stage.items[i]) ||
            (m->mode != GRCEM_DRAFT && m->stage.selected[i])) continue;
        snap_box(&m->stage.items[i], &other);
        p.x = other.x; p.y = other.y;
        snap_axis(&q, 0, 0, p, GRCEM_SNAP_CENTER);
        snap_axis(&q, 1, 0, p, GRCEM_SNAP_CENTER);
        for (axis = 0; axis < 2; ++axis) {
            half = (axis ? other.height : other.width) * 0.5f;
            for (j = 0; j < 2; ++j) {
                edge = (j ? half : -half);
                p.x = other.x; p.y = other.y;
                if (axis) p.y += edge; else p.x += edge;
                snap_axis(&q, axis, -q.extent[axis], p, GRCEM_SNAP_EDGE);
                snap_axis(&q, axis, q.extent[axis], p, GRCEM_SNAP_EDGE);
            }
        }
    }
    while (m->snap_next && count++ < SNAP_MAX_LINES &&
           m->snap_next(m->snap_geometry, &cursor, &line)) {
        if (line.source_kind != GRCECK_FLOOR ||
            !snap_owner(m, line.owner, 0)) continue;
        /* Source-floor landmarks stay useful after deformation. Underside
         * wall fractions would otherwise steal alignment above a floor.
         * Midpoint first, then quarter points of each true straight run. */
        for (j = 0; j < 3; ++j) {
            half = j == 0 ? 0.5f : j == 1 ? 0.25f : 0.75f;
            p.x = line.a.x + (line.b.x - line.a.x) * half;
            p.y = line.a.y + (line.b.y - line.a.y) * half;
            snap_axis(&q, 0, 0, p, j ? GRCEM_SNAP_QUARTER : GRCEM_SNAP_MIDPOINT);
            snap_axis(&q, 1, 0, p, j ? GRCEM_SNAP_QUARTER : GRCEM_SNAP_MIDPOINT);
        }
    }
    snap_publish(m, &q);
    delta.x += q.correction[0]; delta.y += q.correction[1];
    return delta;
}

static float snap_distance(GrCustomEditModelPoint a, GrCustomEditModelPoint b)
{
    float x = a.x - b.x, y = a.y - b.y;
    return x * x + y * y;
}

/* Spawn markers have no selected mesh. Align their position to the same
 * floor landmarks as pieces, plus the other players in the active group.
 * Never use underside walls or the moving marker itself as magnets. */
static GrCustomEditModelPoint snap_spawn(GrCustomEditModel* m,
    GrCustomEditModelPoint raw)
{
    SnapPosition q;
    GrCustomEditModelPoint p;
    const GrCustomEditModelPoint* points;
    GrCustomEditModelFrame frame;
    GrCustomEditSnapLine line;
    int i, j, owner, cursor = 0, count = 0, players = spawn_count(m);
    float fraction;
    memset(&q, 0, sizeof(q)); q.raw = raw;
    q.distance[0] = q.distance[1] = SNAP_PIXELS * m->snap_units;
    p.x = 0; p.y = raw.y;
    snap_axis(&q, 0, 0, p, GRCEM_SNAP_CENTER);
    for (i = 0; i < m->stage.count; ++i) {
        const GrCustomEditModelItem* item = &m->stage.items[i];
        if (!visible(item) || !(item->flags & GRCEM_SURFACE) ||
            (item->flags & GRCEM_DECORATIVE)) continue;
        snap_box(item, &frame);
        p.x = frame.x; p.y = raw.y;
        snap_axis(&q, 0, 0, p, GRCEM_SNAP_CENTER);
    }
    points = m->spawn_kind == GRCEM_SPAWN_RESPAWN ?
        m->stage.respawns : m->stage.spawns;
    for (i = 0; i < players && i < GRCEM_MAX_PLAYERS; ++i) {
        if (i == m->spawn_player) continue;
        snap_axis(&q, 0, 0, points[i], GRCEM_SNAP_HANDLE);
        snap_axis(&q, 1, 0, points[i], GRCEM_SNAP_HANDLE);
    }
    while (m->snap_next && count++ < SNAP_MAX_LINES &&
           m->snap_next(m->snap_geometry, &cursor, &line)) {
        owner = index_id(&m->stage, line.owner);
        if (owner < 0 || !visible(&m->stage.items[owner]) ||
            !(m->stage.items[owner].flags & GRCEM_SURFACE) ||
            (m->stage.items[owner].flags & GRCEM_DECORATIVE) ||
            line.source_kind != GRCECK_FLOOR) continue;
        for (j = 0; j < 5; ++j) {
            fraction = j == 0 ? 0.5f : j == 1 ? 0.25f :
                j == 2 ? 0.75f : j == 3 ? 0 : 1;
            p.x = line.a.x + (line.b.x - line.a.x) * fraction;
            p.y = line.a.y + (line.b.y - line.a.y) * fraction;
            snap_axis(&q, 0, 0, p, j == 0 ? GRCEM_SNAP_MIDPOINT :
                j < 3 ? GRCEM_SNAP_QUARTER : GRCEM_SNAP_EDGE);
            snap_axis(&q, 1, 0, p, j == 0 ? GRCEM_SNAP_MIDPOINT :
                j < 3 ? GRCEM_SNAP_QUARTER : GRCEM_SNAP_EDGE);
        }
    }
    snap_publish(m, &q);
    p.x = raw.x + q.correction[0]; p.y = raw.y + q.correction[1];
    return p;
}

static GrCustomEditModelPoint snap_point(GrCustomEditModel* m,
    GrCustomEditModelPoint raw)
{
    GrCustomEditModelItem* item = &m->stage.items[m->stage.primary];
    GrCustomEditModelPoint point, best_point = raw, center, direction;
    GrCustomEditModelPoint moving, mirror;
    GrCustomEditModelShapeHandle handle;
    GrCustomEditSnapLine line;
    SnapPosition axes;
    float distance, limit = SNAP_PIXELS * m->snap_units, best, t;
    int i, j, cursor = 0, count = 0, label = 0, have_moving = 0, have_mirror = 0;
    memset(&axes, 0, sizeof(axes)); axes.raw = raw;
    axes.distance[0] = axes.distance[1] = limit;
    best = limit * limit;
    if (m->hold == GRCEM_HOLD_SHAPE) {
        if (grCustomEditModelGetShapeHandle(m, m->shape_point, &handle)) {
            moving = shape_world(item, handle.target_x, handle.target_y); have_moving = 1;
        }
        if (m->shape_mirror_point >= 0 &&
            grCustomEditModelGetShapeHandle(m, m->shape_mirror_point, &handle)) {
            mirror = shape_world(item, handle.target_x, handle.target_y); have_mirror = 1;
        }
    }
    while (m->snap_next && count++ < SNAP_MAX_LINES &&
           m->snap_next(m->snap_geometry, &cursor, &line)) {
        if (!snap_owner(m, line.owner, 1)) continue;
        for (j = 0; j < 5; ++j) {
            t = j == 0 ? 0.5f : j == 1 ? 0.25f : j == 2 ? 0.75f : j == 3 ? 0 : 1;
            point.x = line.a.x + (line.b.x - line.a.x) * t;
            point.y = line.a.y + (line.b.y - line.a.y) * t;
            if ((have_moving && snap_distance(point, moving) < EPS) ||
                (have_mirror && snap_distance(point, mirror) < EPS)) continue;
            distance = snap_distance(raw, point);
            if (distance < best) {
                best = distance; best_point = point;
                label = j == 0 ? GRCEM_SNAP_MIDPOINT : j < 3 ? GRCEM_SNAP_QUARTER : GRCEM_SNAP_HANDLE;
            }
        }
    }
    /* Existing controls remain useful after deforming a source edge. Ignore
     * the moving pair; otherwise its old location would be a moving magnet. */
    if (m->hold == GRCEM_HOLD_SHAPE) {
        for (i = 0; i < GRCEM_SHAPE_HANDLES; ++i) {
            if (i == m->shape_point || i == m->shape_mirror_point ||
                !grCustomEditModelGetShapeHandle(m, i, &handle)) continue;
            point = shape_world(item, handle.target_x, handle.target_y);
            snap_axis(&axes, 0, 0, point, GRCEM_SNAP_HANDLE);
            snap_axis(&axes, 1, 0, point, GRCEM_SNAP_HANDLE);
        }
    }
    if (label) {
        m->snap_flags = GRCEM_SNAP_POINT; m->snap_label = label;
        m->snap_target_x = m->snap_anchor_x = best_point;
        return best_point;
    }
    snap_publish(m, &axes);
    point.x = raw.x + axes.correction[0]; point.y = raw.y + axes.correction[1];
    /* Piece-local vertical centerline works on rotated and reflected pieces,
     * preserving motion along it instead of pinning to a single point. */
    center = shape_world(item, 0.5f, 0.5f);
    direction = rotate(0, 1, item->rotation);
    t = (raw.x - center.x) * direction.x + (raw.y - center.y) * direction.y;
    best_point.x = center.x + t * direction.x;
    best_point.y = center.y + t * direction.y;
    if (snap_distance(raw, best_point) < limit * limit) {
        if (absf(direction.x) < EPS) {
            point.x = best_point.x;
            m->snap_flags |= GRCEM_SNAP_X;
            m->snap_target_x = center; m->snap_anchor_x = point;
        } else {
            point = best_point; m->snap_flags = GRCEM_SNAP_POINT;
            m->snap_target_x = center; m->snap_anchor_x = point;
        }
        m->snap_label = GRCEM_SNAP_CENTER;
    }
    return point;
}

static float snap_angle_difference(float target, float angle)
{
    float d = target - angle;
    /* Bounded normalization even after many turns. */
    d -= (float) ((int) (d / 180.0f)) * 180.0f;
    if (d > 90) d -= 180;
    if (d < -90) d += 180;
    return d;
}

/* Select once per rotation gesture. A fixed source-floor identity avoids
 * changing the reference when a rotated floor is reclassified as a wall. */
static void snap_begin_rotation(GrCustomEditModel* m)
{
    GrCustomEditSnapLine line;
    float dx, dy, length, longest = 0;
    int cursor = 0, count = 0;
    m->snap_rotation_basis = 0;
    if (m->mode == GRCEM_DRAFT || m->stage.primary < 0) return;
    while (m->snap_next && count++ < SNAP_MAX_LINES &&
           m->snap_next(m->snap_geometry, &cursor, &line)) {
        if (line.owner != m->stage.items[m->stage.primary].id ||
            line.source_kind != GRCECK_FLOOR) continue;
        dx = line.b.x - line.a.x; dy = line.b.y - line.a.y;
        length = dx * dx + dy * dy;
        if (length > longest) {
            longest = length;
            m->snap_rotation_basis = snap_angle_difference(
                (float) (atan2(dy, dx) * 180.0 / PI),
                m->stage.items[m->stage.primary].rotation);
        }
    }
}

static float snap_rotation(GrCustomEditModel* m, float angle)
{
    GrCustomEditSnapLine line, best_line;
    float dx, dy, d, best = SNAP_DEGREES, correction = 0, distance, best_distance = FLT_MAX;
    GrCustomEditModelPoint origin;
    int i, cursor = 0, count = 0, label = 0;
    origin.x = m->mode == GRCEM_DRAFT ? m->draft.x : m->stage.items[m->stage.primary].x;
    origin.y = m->mode == GRCEM_DRAFT ? m->draft.y : m->stage.items[m->stage.primary].y;
    for (i = 0; i < 2; ++i) {
        d = snap_angle_difference(i * 90.0f, angle + m->snap_rotation_basis);
        if (absf(d) < best) {
            best = absf(d); correction = d; label = GRCEM_SNAP_AXIS;
            best_line.a = origin; best_line.b = origin;
            if (i) { best_line.a.y -= 30; best_line.b.y += 30; }
            else { best_line.a.x -= 30; best_line.b.x += 30; }
        }
    }
    while (m->snap_next && count++ < SNAP_MAX_LINES &&
           m->snap_next(m->snap_geometry, &cursor, &line)) {
        if (!snap_owner(m, line.owner, 0)) continue;
        dx = line.b.x - line.a.x; dy = line.b.y - line.a.y;
        if (dx * dx + dy * dy < EPS) continue;
        d = snap_angle_difference((float) (atan2(dy, dx) * 180.0 / PI),
                                  angle + m->snap_rotation_basis);
        distance = snap_distance(origin, line.a) + snap_distance(origin, line.b);
        if (absf(d) < best || (absf(absf(d) - best) < EPS && distance < best_distance && label == GRCEM_SNAP_PARALLEL)) {
            best = absf(d); correction = d; best_line = line;
            best_distance = distance; label = GRCEM_SNAP_PARALLEL;
        }
    }
    m->snap_flags = label ? GRCEM_SNAP_ANGLE : 0; m->snap_label = label;
    if (label) { m->snap_angle_a = best_line.a; m->snap_angle_b = best_line.b; }
    return angle + correction;
}
