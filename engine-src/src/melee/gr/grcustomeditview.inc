#if defined(TARGET_PC)
#include <dolphin/vi.h>
#else
#include <dolphin/vi/vifuncs.h>
#endif
#include <stdio.h>
#include <melee/mp/mplib.h>
#include <melee/mp/types.h>

static const GrCustomEditShape* grCustomEditUICachedShapeWarm(
    GrCustomEditUIShapeWarmPreview* cache, const GrCustomEditModel* model)
{
    const GrCustomEditModelItem* item;
    const GrCustomEditShape* shape;
    const GrCustomEditOutline* outline = &model->outline;
    f32 transform[9];
    int i, selected = 0;
    /* No cache comparison, copy or preparation on the active drag path. */
    if (model->gesture_active || model->mode != GRCEM_SHAPE ||
        model->shape_surface_mode || model->stage.primary < 0 ||
        model->stage.primary >= model->stage.count) {
        cache->valid = 0;
        return NULL;
    }
    item = &model->stage.items[model->stage.primary];
    for (i=0;i<model->stage.count;++i) selected += model->stage.selected[i] != 0;
    if (selected != 1 || !model->stage.selected[model->stage.primary] ||
        !(item->flags & GRCEM_PRESENT) || !(item->flags & GRCEM_SURFACE) ||
        (item->flags & (GRCEM_DELETED | GRCEM_HIDDEN))) {
        cache->valid = 0;
        return NULL;
    }
    shape = grCustomEditModelGetShape(model, model->stage.primary);
    transform[0]=item->x; transform[1]=item->y; transform[2]=item->rotation;
    transform[3]=item->scale_x; transform[4]=item->scale_y;
    transform[5]=item->min_x; transform[6]=item->max_x;
    transform[7]=item->min_y; transform[8]=item->max_y;
    if (cache->valid && cache->item_id == item->id &&
        cache->source_index == item->source_index &&
        cache->point == model->shape_point && cache->mirror == model->shape_mirror_point &&
        cache->stretch == model->shape_stretch &&
        !memcmp(cache->transform, transform, sizeof(transform)) &&
        cache->outline.source_index == outline->source_index &&
        cache->outline.points == outline->points && cache->outline.segments == outline->segments &&
        cache->outline.point_count == outline->point_count &&
        cache->outline.segment_count == outline->segment_count &&
        cache->has_shape == (shape != NULL) &&
        (shape == NULL || grCustomEditShapeEqual(&cache->source, shape)))
        return cache->prepared ? &cache->shape : NULL;
    cache->valid = 0;
    cache->prepared = 0;
    cache->item_id = item->id; cache->source_index = item->source_index;
    cache->point = model->shape_point; cache->mirror = model->shape_mirror_point;
    cache->stretch = model->shape_stretch;
    memcpy(cache->transform, transform, sizeof(transform));
    cache->outline = *outline; cache->has_shape = shape != NULL;
    if (shape != NULL) cache->source = *shape;
    cache->valid = 1;
    /* A nonidentity field is already drawn by the authoritative path. Only
     * unchanged artwork may be warmed from an unpublished future scaffold. */
    if (shape != NULL) for (i=0;i<shape->point_count;++i)
        if (shape->points[i].source_x != shape->points[i].target_x ||
            shape->points[i].source_y != shape->points[i].target_y) return NULL;
    cache->prepared = grCustomEditModelPrepareShapeMove(model, &cache->shape);
    return cache->prepared ? &cache->shape : NULL;
}

static GrCustomEditModelError grCustomEditUICachedShapeInsertion(
    GrCustomEditUIInsertionPreview* cache, const GrCustomEditModel* model,
    f32 x, f32 y, int mirrored, GrCustomEditModelShapeHandle* point,
    GrCustomEditModelShapeHandle* mirror)
{
    const GrCustomEditModelItem* item;
    const GrCustomEditShape* shape;
    const GrCustomEditOutline* outline;
    f32 metric_x, metric_y;
    if (model->stage.primary < 0 || model->stage.primary >= model->stage.count)
        return GRCEM_BAD_ARGUMENT;
    item = &model->stage.items[model->stage.primary];
    shape = grCustomEditModelGetShape(model, model->stage.primary);
    outline = &model->outline;
    metric_x = (item->max_x - item->min_x) * item->scale_x;
    metric_y = (item->max_y - item->min_y) * item->scale_y;
    mirrored = !!mirrored;
    if (!cache->valid || cache->x != x || cache->y != y ||
        cache->metric_x != metric_x || cache->metric_y != metric_y ||
        cache->mirrored != mirrored || cache->source_index != item->source_index ||
        cache->outline.source_index != outline->source_index ||
        cache->outline.points != outline->points || cache->outline.segments != outline->segments ||
        cache->outline.point_count != outline->point_count ||
        cache->outline.segment_count != outline->segment_count ||
        cache->has_shape != (shape != NULL) ||
        (shape != NULL && memcmp(&cache->shape, shape, sizeof(*shape)) != 0))
    {
        cache->x = x; cache->y = y;
        cache->metric_x = metric_x; cache->metric_y = metric_y;
        cache->mirrored = mirrored; cache->source_index = item->source_index;
        cache->outline = *outline; cache->has_shape = shape != NULL;
        if (shape != NULL) cache->shape = *shape;
        cache->result = grCustomEditModelProjectShapeInsertion(model, x, y,
            &cache->point, mirrored ? &cache->mirror : NULL);
        cache->valid = 1;
    }
    if (cache->result == GRCEM_OK) {
        *point = cache->point;
        if (mirrored) *mirror = cache->mirror;
    }
    return cache->result;
}

static const char* grCustomEditUIGestureReadout(
    f32 width, f32 height, f32 rotation, bool turn)
{
    static char readout[48];
    s32 w = grCustomEditUIAbs(width) * 10.0F + 0.5F;
    s32 h = grCustomEditUIAbs(height) * 10.0F + 0.5F;
    s32 angle = grCustomEditUIAbs(rotation) * 10.0F + 0.5F;
    if (turn) {
        sprintf(readout, "TURN %s%d.%d DEG", rotation < 0.0F ? "-" : "",
                angle / 10, angle % 10);
    } else {
        sprintf(readout, "W %d.%d H %d.%d", w / 10, w % 10, h / 10, h % 10);
    }
    return readout;
}

static const char* grCustomEditUITransientStatus(void)
{
    static u16 error = GRCEM_OK;
    static u32 last_error_frame;
    u32 frame = VIGetRetraceCount();
    if (grCustomEditUIModelError != GRCEM_OK) {
        error = grCustomEditUIModelError;
        last_error_frame = frame;
    }
    if (error == GRCEM_OK || (u32) (frame - last_error_frame) >= 90U) {
        error = GRCEM_OK;
        return NULL;
    }
    return grCustomEditModelErrorString(error);
}

static GrCustomEditDrawPoint grCustomEditUIProject(f32 x, f32 y)
{
    GrCustomEditDrawPoint result = { 0.0F, 0.0F };
    f32 scale = grCustomEditUIStageScale();
    /* Model positions use package coordinates, before the engine's uniform
     * stage transform. The render camera consumes world coordinates. */
    grCustomEditUIProjectWorld(x * scale, y * scale, &result.x, &result.y);
    return result;
}

static bool grCustomEditUIProjectSnapPoint(GrCustomEditModelPoint point,
    GrCustomEditDrawPoint* out)
{
    f32 scale = grCustomEditUIStageScale();
    /* Offscreen projections still write useful endpoints. A failure before
     * writing must not become a false guide to the canvas origin. */
    out->x = out->y = 1.0e30F;
    grCustomEditUIProjectWorld(point.x * scale, point.y * scale, &out->x, &out->y);
    return out->x > -32768.0F && out->x < 32768.0F &&
           out->y > -32768.0F && out->y < 32768.0F;
}

static void grCustomEditUIProjectSnapping(const GrCustomEditModel* model,
    GrCustomEditDrawView* view)
{
    view->snap_enabled = model->snap_enabled != 0;
    view->shape_stretch = model->shape_stretch != 0;
    view->shape_base_protected = model->shape_mixed_outline &&
        model->stage.primary >= 0 && model->stage.primary < model->stage.count &&
        (model->stage.items[model->stage.primary].flags & GRCEM_IS_BASE);
    view->snap_bypassed = (model->previous_held & GRCEM_L) != 0;
    view->snap_visible = !view->camera_active &&
        (model->mode == GRCEM_CANVAS || model->mode == GRCEM_DRAFT ||
         model->mode == GRCEM_SPAWNS ||
         (model->mode == GRCEM_SHAPE && !model->shape_surface_mode)) &&
        (model->help_open || !(model->previous_held & GRCEM_Z));
    if (!view->snap_visible || !view->snap_enabled || view->snap_bypassed ||
        model->help_open || grCustomEditUIModelError != GRCEM_OK) return;
    if ((model->snap_flags & (GRCEM_SNAP_X | GRCEM_SNAP_POINT)) &&
        grCustomEditUIProjectSnapPoint(model->snap_anchor_x, &view->snap_anchor_x) &&
        grCustomEditUIProjectSnapPoint(model->snap_target_x, &view->snap_target_x))
        view->snap_flags |= model->snap_flags & (GRCEM_SNAP_X | GRCEM_SNAP_POINT);
    if ((model->snap_flags & GRCEM_SNAP_Y) &&
        grCustomEditUIProjectSnapPoint(model->snap_anchor_y, &view->snap_anchor_y) &&
        grCustomEditUIProjectSnapPoint(model->snap_target_y, &view->snap_target_y))
        view->snap_flags |= GR_CUSTOM_EDIT_DRAW_SNAP_Y;
    if ((model->snap_flags & GRCEM_SNAP_ANGLE) &&
        grCustomEditUIProjectSnapPoint(model->snap_angle_a, &view->snap_angle_a) &&
        grCustomEditUIProjectSnapPoint(model->snap_angle_b, &view->snap_angle_b))
        view->snap_flags |= GR_CUSTOM_EDIT_DRAW_SNAP_ANGLE;
    if (view->snap_flags) view->snap_label = model->snap_label;
}

/* The view deliberately retains its float degree conversion, distinct
 * from the portable model's double conversion. No item pointer or revision
 * participates in this pure value cache, so replacement/undo need no reset. */
static void grCustomEditUIRotation(f32 degrees, f32* c, f32* s)
{
    static f32 previous, cosine, sine;
    static bool valid;
    bool cacheable = degrees >= -3.402823466e38F && degrees <= 3.402823466e38F;
    if (cacheable && valid && !memcmp(&previous, &degrees, sizeof(degrees))) {
        *c = cosine; *s = sine; return;
    }
    *c = cosf(degrees * 0.01745329252F);
    *s = sinf(degrees * 0.01745329252F);
    if (cacheable) {
        previous = degrees; cosine = *c; sine = *s; valid = true;
    }
}

static GrCustomEditModelPoint grCustomEditUILocalToWorld(
    const GrCustomEditModelItem* item, f32 x, f32 y)
{
    f32 c, s;
    GrCustomEditModelPoint point;
    grCustomEditUIRotation(item->rotation, &c, &s);
    x *= item->scale_x;
    y *= item->scale_y;
    point.x = item->x + c * x - s * y;
    point.y = item->y + s * x + c * y;
    return point;
}

static GrCustomEditModelPoint grCustomEditUILocalVertex(
    const GrCustomMetaComponent* component, const GrCustomMetaVertex* vertex)
{
    f32 c, s;
    f32 dx = vertex->x;
    f32 dy = vertex->y;
    GrCustomEditModelPoint point;
    grCustomEditUIRotation(component->rotation, &c, &s);
    /* Motion collision is already relative to its animated joint. */
    if (component->motion_index == GR_CUSTOM_META_NO_INDEX) {
        dx -= component->x;
        dy -= component->y;
    }
    point.x = (c * dx + s * dy) / component->scale_x;
    point.y = (-s * dx + c * dy) / component->scale_y;
    return point;
}

static GrCustomEditDrawPoint grCustomEditUIShapePoint(
    const GrCustomEditModelItem* item, f32 x, f32 y)
{
    GrCustomEditModelPoint point = grCustomEditUILocalToWorld(item,
        item->min_x + x * (item->max_x - item->min_x),
        item->min_y + y * (item->max_y - item->min_y));
    return grCustomEditUIProject(point.x, point.y);
}

/* Collision already contains the exact warped fragments. Reuse it instead of
 * repartitioning and validating the shape for every outline edge each frame. */
static void grCustomEditUIShapeOutline(const GrCustomEditModelItem* item)
{
    GrCustomEditUIWorkspace* ws = grCustomEditUIWorkspace;
    GrCustomEditModel* model = &ws->model;
    GrCustomEditDrawView* view = &ws->view;
    GrCustomEditUIItem* runtime = grCustomEditUIFindModelItem(item->id);
    CollLine* lines = mpGetGroundCollLine();
    CollVtx* vertices = mpGetGroundCollVtx();
    u16 clone, selected = GR_CUSTOM_META_NO_INDEX;
    u16 start = 0, end = grCustomMetaRuntimeCollisionLineCount;
    s32 i;
    if (!runtime || !lines || !vertices || !model->outline.segment_count) return;
    clone = runtime->is_clone ? runtime->clone_slot : GR_CUSTOM_META_NO_INDEX;
    grCustomMetaGetShapeCollisionRange(item->source_index, clone, &start, &end);
    view->shape_has_outline = 1;
    view->shape_surface_mode = model->shape_surface_mode;
    view->shape_segment_count = model->outline.segment_count;
    view->shape_segment_selected = model->shape_segment;
    if (model->shape_segment >= 0 && model->shape_segment < model->outline.segment_count) {
        selected = model->outline.segments[model->shape_segment].line_id;
        view->shape_surface_kind = grCustomEditModelGetCollisionKind(model,
            model->stage.primary, selected);
        view->shape_effective_kind = grCustomMetaGetEffectiveLineKind(
            item->source_index, clone, selected);
    }
    view->shape_outline = ws->draw_outline;
    for (i = start; i < end &&
                view->shape_outline_count < GR_CUSTOM_EDIT_DRAW_MAX_LINES; ++i) {
        MapLine* line;
        GrCustomEditDrawOutlineLine* out;
        if (grCustomMetaRuntimeLineComponentIndex[i] != item->source_index ||
            grCustomMetaRuntimeLineCloneSlot[i] != clone ||
            !(lines[i].flags & LINE_FLAG_ENABLED) ||
            (lines[i].flags & (LINE_FLAG_EMPTY | LINE_FLAG_HIDDEN))) continue;
        line = GR_CUSTOM_COLL_LINE(lines[i]);
        if (!line) continue;
        out = &ws->draw_outline[view->shape_outline_count++];
        out->selected = grCustomMetaRuntimeLinePackageIndex[i] == selected;
        out->kind = (lines[i].flags & CollLine_Floor) ? GRCECK_FLOOR :
            (lines[i].flags & CollLine_Ceiling) ? GRCECK_CEILING :
            (lines[i].flags & CollLine_LeftWall) ? GRCECK_LEFT_WALL : GRCECK_RIGHT_WALL;
        grCustomEditUIProjectWorld(vertices[line->v0_idx].pos.x,
            vertices[line->v0_idx].pos.y, &out->a.x, &out->a.y);
        grCustomEditUIProjectWorld(vertices[line->v1_idx].pos.x,
            vertices[line->v1_idx].pos.y, &out->b.x, &out->b.y);
    }
}

static u8 grCustomEditUIDrawSurfaceFlags(const GrCustomEditModelItem* item)
{
    u8 flags = 0;
    if (item->flags & GRCEM_SURFACE) flags |= GR_CUSTOM_EDIT_DRAW_SURFACE;
    if (item->surface_values & GRCEM_DROP_THROUGH) flags |= GR_CUSTOM_EDIT_DRAW_DROP;
    if (item->surface_values & GRCEM_TECHABLE) flags |= GR_CUSTOM_EDIT_DRAW_TECH;
    if (item->surface_values & GRCEM_LEFT_LEDGE) flags |= GR_CUSTOM_EDIT_DRAW_LEDGE_START;
    if (item->surface_values & GRCEM_RIGHT_LEDGE) flags |= GR_CUSTOM_EDIT_DRAW_LEDGE_END;
    return flags;
}

static u8 grCustomEditUIDrawLineSurfaceFlags(
    const GrCustomEditModelItem* item, const GrCustomMetaLine* line)
{
    u8 flags = grCustomEditUIDrawSurfaceFlags(item) &
        ~(GR_CUSTOM_EDIT_DRAW_LEDGE_START | GR_CUSTOM_EDIT_DRAW_LEDGE_END);
    if (!(item->surface_overrides & GRCEM_DROP_THROUGH)) {
        flags &= ~GR_CUSTOM_EDIT_DRAW_DROP;
        if (line->lo_flags & LINE_FLAG_PLATFORM) flags |= GR_CUSTOM_EDIT_DRAW_DROP;
    }
    /* Native bases can have several independent floors and interior ledges.
     * An aggregate property describes the inspector, not every native line. */
    if (line->lo_flags & LINE_FLAG_LEDGE) {
        flags |= GR_CUSTOM_EDIT_DRAW_LEDGE_START | GR_CUSTOM_EDIT_DRAW_LEDGE_END;
    }
    return flags;
}

static void grCustomEditUIDrawSurface(const GrCustomEditModelItem* item,
                                    GrCustomEditDrawSurface* surface)
{
    surface->flags = grCustomEditUIDrawSurfaceFlags(item);
    surface->traction_hundredths = item->traction * 100.0F + 0.5F;
    surface->material = grCustomEditUIMaterialNames[
        item->material >= 0 && item->material < 8 ? item->material : 0];
}

static void grCustomEditUIDrawShapedLines(const GrCustomEditModelItem* item,
                                        s32 selection)
{
    GrCustomEditUIWorkspace* ws = grCustomEditUIWorkspace;
    GrCustomEditUIItem* runtime = grCustomEditUIFindModelItem(item->id);
    CollLine* lines = mpGetGroundCollLine();
    CollVtx* vertices = mpGetGroundCollVtx();
    s32 i, badge = -1, outline_index = 0;
    bool reuse_outline = grCustomEditUIProjectionReusable() &&
        ws->model.mode == GRCEM_SHAPE && ws->model.stage.primary >= 0 &&
        ws->model.stage.primary < ws->model.stage.count &&
        item == &ws->model.stage.items[ws->model.stage.primary] &&
        selection == GR_CUSTOM_EDIT_DRAW_PRIMARY && ws->view.shape_has_outline;
    f32 longest = 0;
    u16 clone, start = 0, end = grCustomMetaRuntimeCollisionLineCount;
    if (!runtime || !lines || !vertices) return;
    clone = runtime->is_clone ? runtime->clone_slot : GR_CUSTOM_META_NO_INDEX;
    grCustomMetaGetShapeCollisionRange(item->source_index, clone, &start, &end);
    for (i = start; i < end &&
                ws->view.line_count < GR_CUSTOM_EDIT_DRAW_MAX_LINES; ++i) {
        MapLine* line;
        GrCustomEditDrawLine* output;
        bool floor;
        f32 dx, dy;
        if (grCustomMetaRuntimeLineComponentIndex[i] != item->source_index ||
            grCustomMetaRuntimeLineCloneSlot[i] != clone ||
            !(lines[i].flags & LINE_FLAG_ENABLED) ||
            (lines[i].flags & (LINE_FLAG_EMPTY | LINE_FLAG_HIDDEN))) continue;
        line = GR_CUSTOM_COLL_LINE(lines[i]);
        if (!line) continue;
        floor = (lines[i].flags & CollLine_Floor) != 0;
        if (!floor && selection == GR_CUSTOM_EDIT_DRAW_UNSELECTED) continue;
        output = &ws->draw_lines[ws->view.line_count++];
        output->flags = GR_CUSTOM_EDIT_DRAW_SURFACE;
        if (grCustomMetaLineIsTechable(i)) output->flags |= GR_CUSTOM_EDIT_DRAW_TECH;
        if (floor) {
            if (line->lo_flags & LINE_FLAG_PLATFORM) output->flags |= GR_CUSTOM_EDIT_DRAW_DROP;
            if (grCustomMetaLineHasLedge(i, true)) output->flags |= GR_CUSTOM_EDIT_DRAW_LEDGE_START;
            if (grCustomMetaLineHasLedge(i, false)) output->flags |= GR_CUSTOM_EDIT_DRAW_LEDGE_END;
        }
        /* The selected outline was projected earlier in this same view.
         * Both loops enumerate the same live owner and enabled fragments.
         * A prepared camera guarantees written results; failed setup keeps
         * the original per-destination projection behavior. */
        if (reuse_outline && outline_index < ws->view.shape_outline_count) {
            output->a = ws->draw_outline[outline_index].a;
            output->b = ws->draw_outline[outline_index].b;
        } else {
            grCustomEditUIProjectWorld(vertices[line->v0_idx].pos.x,
                vertices[line->v0_idx].pos.y, &output->a.x, &output->a.y);
            grCustomEditUIProjectWorld(vertices[line->v1_idx].pos.x,
                vertices[line->v1_idx].pos.y, &output->b.x, &output->b.y);
        }
        ++outline_index;
        dx = output->b.x - output->a.x; dy = output->b.y - output->a.y;
        if (floor && dx * dx + dy * dy > longest) {
            longest = dx * dx + dy * dy;
            badge = ws->view.line_count - 1;
        }
    }
    if (badge >= 0) ws->draw_lines[badge].flags |= GR_CUSTOM_EDIT_DRAW_BADGE;
}

static void grCustomEditUIDrawItem(const GrCustomEditModelItem* item,
                                 s32 selection, bool hovered, bool draft)
{
    GrCustomEditUIWorkspace* ws = grCustomEditUIWorkspace;
    GrCustomEditDrawView* view = &ws->view;
    GrCustomEditDrawObject* object;
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, item->source_index);
    s32 left = -1, right = -1, fallback_left = -1, fallback_right = -1;
    s32 badge = -1;
    f32 badge_length = 0.0F;
    f32 left_x = 0.0F, right_x = 0.0F, min_x = 0.0F, max_x = 0.0F;
    bool mirrored = item->scale_x * item->scale_y < 0.0F;
    s32 i;
    if (view->object_count >= GR_CUSTOM_EDIT_DRAW_MAX_OBJECTS || component == NULL) return;
    object = &ws->draw_objects[view->object_count++];
    memset(object, 0, sizeof(*object));
    for (i = 0; i < 4; i++) {
        f32 left = item->min_x, right = item->max_x;
        f32 bottom = item->min_y, top = item->max_y;
        if (item->shape_ref) {
            left = item->min_x + item->shape_left * (item->max_x - item->min_x);
            right = item->min_x + item->shape_right * (item->max_x - item->min_x);
            bottom = item->min_y + item->shape_bottom * (item->max_y - item->min_y);
            top = item->min_y + item->shape_top * (item->max_y - item->min_y);
        }
        {
        GrCustomEditModelPoint point = grCustomEditUILocalToWorld(item,
            (i == 1 || i == 2) ? right : left,
            (i >= 2) ? bottom : top);
        object->corners[i] = grCustomEditUIProject(point.x, point.y);
        }
    }
    object->selection = selection;
    object->hovered = hovered;
    object->draft = draft;
    if ((item->shape_ref || item->collision_ref) && !draft) {
        grCustomEditUIDrawShapedLines(item, selection);
        return;
    }
    for (i = 0; i < package->line_count && view->line_count < GR_CUSTOM_EDIT_DRAW_MAX_LINES; i++) {
        const GrCustomMetaLine* line = grCustomMetaGetLine(package, i);
        const GrCustomMetaVertex* a;
        const GrCustomMetaVertex* b;
        GrCustomEditModelPoint pa, pb;
        GrCustomEditDrawLine* output;
        f32 dx, dy;
        s32 output_index;
        bool floor;
        if (line == NULL || line->component_index != item->source_index ||
            (line->hi_flags & 15) == 0) continue;
        /* Match the runtime's reflected winding, including its open ends. */
        a = grCustomMetaGetVertex(package, mirrored ? line->v1 : line->v0);
        b = grCustomMetaGetVertex(package, mirrored ? line->v0 : line->v1);
        if (a == NULL || b == NULL) continue;
        pa = grCustomEditUILocalVertex(component, a);
        pb = grCustomEditUILocalVertex(component, b);
        pa = grCustomEditUILocalToWorld(item, pa.x, pa.y);
        pb = grCustomEditUILocalToWorld(item, pb.x, pb.y);
        dx = pb.x - pa.x;
        dy = pb.y - pa.y;
        if (dx == 0.0F && dy == 0.0F) continue;
        /* mpJointUpdateDynamics: directed slopes up to 60 degrees are floors. */
        floor = dx > 0.0F && dy / dx <= 1.7320508368950045 &&
                dy / dx >= -1.7320508368950045;
        output_index = view->line_count++;
        output = &ws->draw_lines[output_index];
        output->flags = grCustomEditUIDrawLineSurfaceFlags(item, line);
        if (!floor) {
            output->flags &= ~(GR_CUSTOM_EDIT_DRAW_DROP |
                GR_CUSTOM_EDIT_DRAW_LEDGE_START | GR_CUSTOM_EDIT_DRAW_LEDGE_END);
            /* Closed bases contain many underside/wall collision segments.
             * Draw those details only when the user explicitly selects that
             * piece; idle surface grammar describes its landable floor. */
            if (selection == GR_CUSTOM_EDIT_DRAW_UNSELECTED &&
                !(component->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WALL))
                output->flags = 0;
        } else {
            if (fallback_left < 0 || pa.x < min_x) {
                fallback_left = output_index;
                min_x = pa.x;
            }
            if (fallback_right < 0 || pb.x > max_x) {
                fallback_right = output_index;
                max_x = pb.x;
            }
            if ((mirrored ? line->next0 : line->prev0) < 0 &&
                (left < 0 || pa.x < left_x)) {
                left = output_index;
                left_x = pa.x;
            }
            if ((mirrored ? line->prev0 : line->next0) < 0 &&
                (right < 0 || pb.x > right_x)) {
                right = output_index;
                right_x = pb.x;
            }
        }
        output->a = grCustomEditUIProject(pa.x, pa.y);
        output->b = grCustomEditUIProject(pb.x, pb.y);
        if ((floor || (component->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WALL)) &&
            dx * dx + dy * dy > badge_length) {
            badge = output_index;
            badge_length = dx * dx + dy * dy;
        }
    }
    if (badge >= 0) ws->draw_lines[badge].flags |= GR_CUSTOM_EDIT_DRAW_BADGE;
    if (left < 0 || right < 0) {
        left = fallback_left;
        right = fallback_right;
    }
    if (left >= 0 && (item->surface_overrides & GRCEM_LEFT_LEDGE)) {
        ws->draw_lines[left].flags &= ~GR_CUSTOM_EDIT_DRAW_LEDGE_START;
        if (item->surface_values & GRCEM_LEFT_LEDGE)
            ws->draw_lines[left].flags |= GR_CUSTOM_EDIT_DRAW_LEDGE_START;
    }
    if (right >= 0 && (item->surface_overrides & GRCEM_RIGHT_LEDGE)) {
        ws->draw_lines[right].flags &= ~GR_CUSTOM_EDIT_DRAW_LEDGE_END;
        if (item->surface_values & GRCEM_RIGHT_LEDGE)
            ws->draw_lines[right].flags |= GR_CUSTOM_EDIT_DRAW_LEDGE_END;
    }
}

static void grCustomEditUIPrototypeCatalog(void)
{
    GrCustomEditUIWorkspace* ws = grCustomEditUIWorkspace;
    GrCustomEditModel* model = &ws->model;
    GrCustomEditDrawView* view = &ws->view;
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    static const char* categories[] = { "ALL TYPES", "RECENT", "FAVORITES", "BASES", "PLATFORMS", "WALLS", "CHARACTERS" };
    s32 count = grCustomEditModelCatalogIndices(model, ws->catalog_indices, GRCEM_MAX_CATALOG);
    s32 selected = model->catalog_index, start, i, lines_used = 0;
    if (selected < 0 || selected >= count) selected = 0;
    start = (selected / 24) * 24;
    view->catalog = ws->draw_catalog;
    view->catalog_selected = selected - start;
    view->catalog_page = start / 24 + 1;
    view->catalog_page_count = count > 0 ? (count + 23) / 24 : 1;
    view->catalog_category = categories[model->catalog_category >= 0 && model->catalog_category < 7 ? model->catalog_category : 0];
    view->catalog_category_index = model->catalog_category >= 0 && model->catalog_category < 7 ? model->catalog_category : 0;
    view->catalog_all = model->catalog_all;
    for (i = start; i < count && i < start + 24; i++) {
        s32 index = ws->catalog_indices[i], j;
        const GrCustomEditModelItem* item = &ws->catalog[index].item;
        const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, item->source_index);
        GrCustomEditDrawCatalogEntry* tile = &ws->draw_catalog[view->catalog_count++];
        memset(tile, 0, sizeof(*tile));
        tile->name = component != NULL ? grCustomMetaGetStringByOffset(package, component->name_string) : "UNAVAILABLE";
        if (!model->catalog_all && ws->catalog[index].display_name != NULL)
            tile->name = ws->catalog[index].display_name;
        tile->bounds.left = item->min_x;
        tile->bounds.right = item->max_x;
        tile->bounds.top = -item->max_y;
        tile->bounds.bottom = -item->min_y;
        tile->favorite = model->favorites[index];
        tile->unavailable = !ws->catalog[index].available;
        grCustomEditUIDrawSurface(item, &tile->surface);
        if (component != NULL &&
            (component->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_HAZARD))
        {
            tile->surface.flags |= GR_CUSTOM_EDIT_DRAW_CHARACTER;
        }
        tile->lines = &ws->catalog_lines[lines_used];
        if (component == NULL) continue;
        for (j = 0; j < package->line_count && lines_used < GR_CUSTOM_EDIT_DRAW_MAX_LINES; j++) {
            const GrCustomMetaLine* line = grCustomMetaGetLine(package, j);
            const GrCustomMetaVertex* a;
            const GrCustomMetaVertex* b;
            GrCustomEditModelPoint pa, pb;
            GrCustomEditDrawLine* output;
            if (line == NULL || line->component_index != item->source_index) continue;
            a = grCustomMetaGetVertex(package, line->v0);
            b = grCustomMetaGetVertex(package, line->v1);
            if (a == NULL || b == NULL) continue;
            pa = grCustomEditUILocalVertex(component, a);
            pb = grCustomEditUILocalVertex(component, b);
            output = &ws->catalog_lines[lines_used++];
            output->a.x = pa.x;
            output->a.y = -pa.y;
            output->b.x = pb.x;
            output->b.y = -pb.y;
            output->flags = (line->hi_flags & 15) == 1 ? grCustomEditUIDrawLineSurfaceFlags(item, line) : 0;
            tile->line_count++;
        }
    }
}

static void grCustomEditUIPrototypePreview(void)
{
    GrCustomEditModel* model = &grCustomEditUIWorkspace->model;
    static s32 source = -1;
    const GrCustomMetaComponent* component;
    if (model->mode != GRCEM_DRAFT &&
        !(model->mode == GRCEM_PROPERTIES &&
          model->property_return_mode == GRCEM_DRAFT)) {
        grCustomEditUIHidePickerPreview();
        source = -1;
        return;
    }
    component = grCustomMetaGetComponent(grCustomMetaGetActiveStagePackage(), model->draft.source_index);
    if (component == NULL) return;
    if (source != model->draft.source_index) {
        grCustomEditUIHidePickerPreview();
        grCustomEditUIPickerPreviewWrapper = grCustomEditUICreateCloneWrapper(component);
        source = model->draft.source_index;
    }
    if (grCustomEditUIPickerPreviewWrapper != NULL) {
        grCustomMetaSetPreviewTransform(model->draft.source_index,
            grCustomEditUIPickerPreviewWrapper, model->draft.x, model->draft.y,
            model->draft.rotation, model->draft.scale_x, model->draft.scale_y);
    }
}

static void grCustomEditUIPropertiesView(const GrCustomEditModel* model,
                                       GrCustomEditDrawView* view)
{
    const GrCustomEditModelItem* item = grCustomEditModelPropertiesItem(model);
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component;
    int i, j, selected = 0;
    view->property_draft = model->property_return_mode == GRCEM_DRAFT;
    view->property_count = grCustomEditModelPropertyCount(model);
    if (view->property_count > GR_CUSTOM_EDIT_DRAW_MAX_PROPERTIES)
        view->property_count = GR_CUSTOM_EDIT_DRAW_MAX_PROPERTIES;
    view->property_selected = model->property_index;
    view->property_target_name = "Selected piece";
    if (item == NULL) return;
    for (i = 0; i < model->stage.count; i++)
        selected += model->stage.selected[i] != 0;
    view->property_multiple = !view->property_draft && selected > 1;
    component = grCustomMetaGetComponent(package, item->source_index);
    if (component != NULL) {
        const char* name = grCustomMetaGetStringByOffset(package, component->name_string);
        if (name != NULL && name[0]) view->property_target_name = name;
    }
    for (i = 0; i < view->object_count; i++) {
        const GrCustomEditDrawObject* object = &view->objects[i];
        GrCustomEditDrawRect* bounds = &view->property_target_bounds;
        if (object->selection != GR_CUSTOM_EDIT_DRAW_PRIMARY ||
            !!object->draft != !!view->property_draft) continue;
        bounds->left = bounds->right = object->corners[0].x;
        bounds->top = bounds->bottom = object->corners[0].y;
        for (j = 1; j < 4; j++) {
            if (object->corners[j].x < bounds->left) bounds->left = object->corners[j].x;
            if (object->corners[j].x > bounds->right) bounds->right = object->corners[j].x;
            if (object->corners[j].y < bounds->top) bounds->top = object->corners[j].y;
            if (object->corners[j].y > bounds->bottom) bounds->bottom = object->corners[j].y;
        }
        break;
    }
    for (i = 0; i < view->property_count; i++) {
        unsigned int property = grCustomEditModelPropertyAt(model, i);
        GrCustomEditDrawProperty* row = &view->properties[i];
        switch (property) {
        case GRCEM_MATERIAL:
            row->label = "Material";
            sprintf(row->value, "%s", grCustomEditUIMaterialNames[
                item->material >= 0 && item->material < 8 ? item->material : 0]);
            break;
        case GRCEM_TRACTION:
            row->label = "Traction";
            {
                int hundredths = item->traction * 100.0F + 0.5F;
                if (hundredths < 0) hundredths = 0;
                if (hundredths > 999) hundredths = 999;
                sprintf(row->value, "%d.%02dx", hundredths / 100, hundredths % 100);
            }
            break;
        default:
            row->label = property == GRCEM_DROP_THROUGH ? "Drop-through" :
                property == GRCEM_TECHABLE ? "Techable" :
                property == GRCEM_LEFT_LEDGE ? "Left ledge" : "Right ledge";
            sprintf(row->value, "%s", item->surface_values & property ? "On" : "Off");
            break;
        }
    }
}

static void grCustomEditUIPrototypeOverlay(void)
{
    GrCustomEditUIWorkspace* ws = grCustomEditUIWorkspace;
    GrCustomEditModel* model = &ws->model;
    GrCustomEditDrawView* view = &ws->view;
    GrCustomEditModelFrame frame;
    GrCustomEditUIProjection projection;
    s32 i;
    if (model->mode != GRCEM_SHAPE || model->gesture_active ||
        model->stage.primary < 0 || model->stage.primary >= model->stage.count)
        ws->shape_warm_preview.valid = 0;
    grCustomEditUISetBoundsCamera(
        model->mode == GRCEM_BOUNDS ? &model->stage.blast : NULL);
    grCustomEditUIPrepareProjection(&projection);
    grCustomEditUIProjectionCurrent = &projection;
    grCustomEditUIUpdateCursorBounds(model);
    memset(view, 0, sizeof(*view));
    view->shape_selected = view->shape_mirror_selected = GR_CUSTOM_META_NO_INDEX;
    view->visible = 1;
    view->status = grCustomEditUITransientStatus();
    view->help = model->help_open;
    view->camera_active = grCustomEditUICameraControlActive;
    view->mode = model->mode == GRCEM_CATALOG ? GR_CUSTOM_EDIT_DRAW_CATALOG :
        model->mode == GRCEM_PROPERTIES ? GR_CUSTOM_EDIT_DRAW_PROPERTIES :
        model->mode == GRCEM_DRAFT ? GR_CUSTOM_EDIT_DRAW_PLACEMENT :
        model->mode == GRCEM_SPAWNS ? GR_CUSTOM_EDIT_DRAW_SPAWNS :
        model->mode == GRCEM_ROUTE ? GR_CUSTOM_EDIT_DRAW_ROUTE :
        model->mode == GRCEM_SHAPE ? GR_CUSTOM_EDIT_DRAW_SHAPE :
        model->mode == GRCEM_BOUNDS ? GR_CUSTOM_EDIT_DRAW_BOUNDS : GR_CUSTOM_EDIT_DRAW_CANVAS;
    grCustomEditUIProjectSnapping(model, view);
    if (model->stage.primary >= 0 && model->stage.primary < model->stage.count) {
        const GrCustomEditModelItem* item = &model->stage.items[model->stage.primary];
        view->route_available = item->motion_kind != 0;
        view->shape_available = grCustomEditUISelectionCount == 1 &&
            (item->flags & GRCEM_SURFACE) != 0;
        if (model->mode == GRCEM_SHAPE) {
            GrCustomEditShape identity;
            GrCustomEditUIItem* runtime = grCustomEditUIFindModelItem(item->id);
            const GrCustomEditShape* shape = grCustomEditModelGetShape(model, model->stage.primary);
            if (!shape) { grCustomEditShapeInit(&identity); shape = &identity; }
            grCustomEditUIRefreshOutline();
            /* BeginFrame clears the request before input/apply. The bridge
             * resolves the real source owner separately from this private
             * future rest field; Tag copies it before rendering. */
            if (runtime != NULL)
                grCustomMetaRequestShapeWarm(item->source_index,
                    runtime->is_clone ? runtime->clone_slot : GR_CUSTOM_META_NO_INDEX,
                    grCustomEditUICachedShapeWarm(&ws->shape_warm_preview, model));
            else ws->shape_warm_preview.valid = 0;
            grCustomEditUIShapeOutline(item);
            view->shape_count = shape->point_count;
            view->shape_triangle_count = shape->triangle_count;
            view->shape_selected = model->shape_point;
            view->shape_deletable = grCustomEditModelCanDeleteShapePoint(model, model->shape_point) &&
                (model->shape_mirror_point < 0 ||
                 grCustomEditModelCanDeleteShapePoint(model, model->shape_mirror_point));
            if (model->shape_mirror_point >= 0)
                view->shape_mirror_selected = model->shape_mirror_point;
            for (i = 0; i < shape->point_count; ++i) {
                GrCustomEditModelPoint point = grCustomEditUILocalToWorld(item,
                    item->min_x + shape->points[i].target_x * (item->max_x - item->min_x),
                    item->min_y + shape->points[i].target_y * (item->max_y - item->min_y));
                view->shape_points[i] = grCustomEditUIProject(point.x, point.y);
            }
            /* The public IDs remain sparse: cage controls first, then
             * imported outline vertices at GRCES_MAX_POINTS. */
            for (i = 0; i < GRCES_MAX_POINTS + model->outline.point_count &&
                        i < GR_CUSTOM_EDIT_DRAW_MAX_SHAPE_HANDLES; ++i) {
                GrCustomEditModelShapeHandle handle;
                s32 output;
                if (i == shape->point_count) i = GRCES_MAX_POINTS;
                if (i >= GRCES_MAX_POINTS + model->outline.point_count) break;
                if (!grCustomEditModelGetShapeHandle(model, i, &handle)) continue;
                output = view->shape_handle_count++;
                view->shape_handle_ids[output] = i;
                /* A materialized handle uses the cage point already
                 * projected in this view; virtual originals still map once. */
                view->shape_handles[output] = handle.point >= 0 ?
                    view->shape_points[handle.point] : grCustomEditUIShapePoint(item,
                        handle.target_x, handle.target_y);
            }
            for (i = 0; i < shape->triangle_count; ++i) {
                view->shape_triangles[i][0] = shape->triangles[i].a;
                view->shape_triangles[i][1] = shape->triangles[i].b;
                view->shape_triangles[i][2] = shape->triangles[i].c;
            }
            if (!model->shape_surface_mode && !model->gesture_active &&
                !view->camera_active && shape->point_count < 64) {
                f32 width = item->max_x - item->min_x;
                f32 height = item->max_y - item->min_y;
                f32 c, s;
                f32 dx = model->cursor.x - item->x;
                f32 dy = model->cursor.y - item->y;
                f32 x, y;
                GrCustomEditModelShapeHandle insertion, partner;
                int mirrored = (model->previous_held & GRCEM_R) != 0;
                grCustomEditUIRotation(item->rotation, &c, &s);
                if (width > 0 && height > 0 && item->scale_x != 0 && item->scale_y != 0) {
                    x = ((c * dx + s * dy) / item->scale_x - item->min_x) / width;
                    y = ((-s * dx + c * dy) / item->scale_y - item->min_y) / height;
                    if (grCustomEditUICachedShapeInsertion(&grCustomEditUIWorkspace->insertion_preview,
                            model, x, y, mirrored, &insertion,
                            mirrored ? &partner : NULL) == GRCEM_OK) {
                        view->shape_insert = grCustomEditUIShapePoint(item,
                            insertion.target_x, insertion.target_y);
                        view->shape_insert_visible = insertion.handle < 0;
                        if (mirrored && partner.handle < 0 &&
                            (partner.source_x != insertion.source_x ||
                             partner.source_y != insertion.source_y)) {
                            view->shape_mirror_insert = grCustomEditUIShapePoint(item,
                                partner.target_x, partner.target_y);
                            view->shape_mirror_insert_visible = 1;
                        }
                    }
                }
            }
        }
        if (model->mode == GRCEM_ROUTE && item->motion.count <= 4) {
            view->route_count = item->motion.count;
            view->route_type = item->motion.type;
            view->route_selected = model->motion_point;
            view->route_period = item->motion.period;
            view->route_phase = item->motion.phase;
            for (i = 0; i < item->motion.count; ++i)
                view->route_points[i] = grCustomEditUIProject(
                    item->x + item->motion.points[i].x, item->y + item->motion.points[i].y);
        }
    }
    view->spawn_selected = -1;
    if (model->mode == GRCEM_SPAWNS) {
        const GrCustomEditModelPoint* points;
        s32 count;
        view->spawn_respawn = model->spawn_kind == GRCEM_SPAWN_RESPAWN;
        points = view->spawn_respawn ? model->stage.respawns : model->stage.spawns;
        count = view->spawn_respawn ? model->stage.respawn_count : model->stage.spawn_count;
        if (count < 0) count = 0;
        if (count > GR_CUSTOM_EDIT_DRAW_MAX_SPAWNS) count = GR_CUSTOM_EDIT_DRAW_MAX_SPAWNS;
        view->spawn_count = count;
        if (model->spawn_player >= 0 && model->spawn_player < count)
            view->spawn_selected = model->spawn_player;
        for (i = 0; i < count; i++)
            view->spawn_points[i] = grCustomEditUIProject(points[i].x, points[i].y);
    }
    view->objects = ws->draw_objects;
    view->lines = ws->draw_lines;
    view->cursor = grCustomEditUIProject(model->cursor.x, model->cursor.y);
    view->cursor_visible = (model->mode == GRCEM_CANVAS || model->mode == GRCEM_ROUTE ||
                           model->mode == GRCEM_SHAPE) && !view->camera_active;
    view->cursor_has_target = model->hovered >= 0;
    view->hot_handle = view->active_handle = -1;
    view->blast_visible = 1;
    {
        GrCustomEditDrawPoint a = grCustomEditUIProject(model->stage.blast.left, model->stage.blast.top);
        GrCustomEditDrawPoint b = grCustomEditUIProject(model->stage.blast.right, model->stage.blast.bottom);
        view->blast.left = a.x; view->blast.top = a.y;
        view->blast.right = b.x; view->blast.bottom = b.y;
    }
    for (i = 0; i < model->stage.count; i++) {
        const GrCustomEditModelItem* item = &model->stage.items[i];
        if (!(item->flags & GRCEM_PRESENT) || (item->flags & (GRCEM_DELETED | GRCEM_HIDDEN))) continue;
        grCustomEditUIDrawItem(item, model->mode == GRCEM_SPAWNS ? GR_CUSTOM_EDIT_DRAW_UNSELECTED :
            model->stage.primary == i ? GR_CUSTOM_EDIT_DRAW_PRIMARY :
            model->stage.selected[i] ? GR_CUSTOM_EDIT_DRAW_SECONDARY : GR_CUSTOM_EDIT_DRAW_UNSELECTED,
            model->mode != GRCEM_SPAWNS && model->mode != GRCEM_PROPERTIES &&
            model->hovered == i, false);
        if (item->id == model->stage.active_base && model->mode != GRCEM_SPAWNS) {
            view->base_visible = 1;
            view->base = grCustomEditUIProject(item->x, item->y);
        }
    }
    if (model->mode == GRCEM_DRAFT ||
        (model->mode == GRCEM_PROPERTIES && model->property_return_mode == GRCEM_DRAFT))
        grCustomEditUIDrawItem(&model->draft, GR_CUSTOM_EDIT_DRAW_PRIMARY, false, true);
    if (model->mode == GRCEM_PROPERTIES) grCustomEditUIPropertiesView(model, view);
    if (model->mode == GRCEM_CANVAS && grCustomEditModelSelectionFrame(model, &frame)) {
        f32 closest = 169.0F;
        view->handles_visible = 1;
        for (i = 0; i < 4; i++) {
            GrCustomEditModelPoint point;
            f32 dx, dy;
            grCustomEditModelFrameCorner(&frame, i, &point);
            view->handles[i] = grCustomEditUIProject(point.x, point.y);
            dx = view->handles[i].x - view->cursor.x;
            dy = view->handles[i].y - view->cursor.y;
            if (dx * dx + dy * dy <= closest) {
                closest = dx * dx + dy * dy;
                view->hot_handle = i;
            }
        }
        view->cursor_over_handle = view->hot_handle >= 0;
        if (model->hold == GRCEM_HOLD_CORNER || model->hold == GRCEM_HOLD_ORBIT) {
            view->active_handle = model->corner;
            view->gesture = model->hold == GRCEM_HOLD_ORBIT ? GR_CUSTOM_EDIT_DRAW_ORBIT : GR_CUSTOM_EDIT_DRAW_CORNER;
            view->gesture_readout = grCustomEditUIGestureReadout(
                frame.width, frame.height, frame.rotation,
                model->hold == GRCEM_HOLD_ORBIT);
        }
    }
    if (model->mode == GRCEM_DRAFT && (model->previous_held & GRCEM_X)) {
        view->gesture = GR_CUSTOM_EDIT_DRAW_DRAFT_SIZE;
        view->gesture_readout = grCustomEditUIGestureReadout(
            (model->draft.max_x - model->draft.min_x) * model->draft.scale_x,
            (model->draft.max_y - model->draft.min_y) * model->draft.scale_y,
            model->draft.rotation, false);
    }
    if (model->hold == GRCEM_HOLD_BODY) view->gesture = GR_CUSTOM_EDIT_DRAW_BODY;
    if (model->hold == GRCEM_HOLD_MARQUEE) {
        GrCustomEditDrawPoint a = grCustomEditUIProject(model->marquee_start.x, model->marquee_start.y);
        view->marquee_visible = 1;
        view->marquee.left = a.x < view->cursor.x ? a.x : view->cursor.x;
        view->marquee.right = a.x > view->cursor.x ? a.x : view->cursor.x;
        view->marquee.top = a.y < view->cursor.y ? a.y : view->cursor.y;
        view->marquee.bottom = a.y > view->cursor.y ? a.y : view->cursor.y;
    }
    if (((model->previous_held & GRCEM_Z) || model->help_open) &&
        (model->mode == GRCEM_CANVAS || model->mode == GRCEM_DRAFT)) {
        const GrCustomEditModelItem* item = model->mode == GRCEM_DRAFT ? &model->draft :
            model->stage.primary >= 0 ? &model->stage.items[model->stage.primary] : NULL;
        if (item != NULL && (item->flags & GRCEM_SURFACE)) {
            /* Help may describe the selected surface. Properties owns its
             * own window; merely holding Z no longer opens a property dock. */
            view->surface_visible = 0;
            view->surface_target_y = grCustomEditUIProject(item->x, item->y).y;
            grCustomEditUIDrawSurface(item, &view->surface);
        }
    }
    if (model->mode == GRCEM_CATALOG) grCustomEditUIPrototypeCatalog();
    grCustomEditUIPrototypePreview();
    if (model->mode == GRCEM_DRAFT && grCustomEditUIPickerPreviewWrapper == NULL)
        view->status = "PIECE COULD NOT LOAD - B RETURNS TO CATALOG";
    grCustomEditUIPrototypeTelemetry();
    grCustomEditUISelectionHighlightLive = view->handles_visible;
    if (view->handles_visible) {
        grCustomEditUISelectionHighlightLeft = view->handles[0].x;
        grCustomEditUISelectionHighlightRight = view->handles[2].x;
        grCustomEditUISelectionHighlightTop = view->handles[0].y;
        grCustomEditUISelectionHighlightBottom = view->handles[2].y;
    }
    if (grCustomEditDrawCreate()) {
        grCustomEditDrawSetView(view);
        grCustomEditUIHudLive = 1;
    }
    grCustomEditUIProjectionCurrent = NULL;
}
