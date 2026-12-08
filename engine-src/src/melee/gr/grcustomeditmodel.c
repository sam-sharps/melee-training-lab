#include "grcustomeditmodel.h"
#include "grcustomeditpreserve.h"
#include <limits.h>
#include <math.h>
#include <string.h>

#include "grcustomplatformmath.h"

#define PI 3.14159265358979323846
#define EPS 0.00001f
#define DPAD (GRCEM_LEFT | GRCEM_RIGHT | GRCEM_UP | GRCEM_DOWN)

#include "grcustomeditpreserve.inc"

static void shape_cursor(GrCustomEditModel* m);
static GrCustomEditModelPoint shape_world(const GrCustomEditModelItem* item,
                                          float x, float y);
static void snap_clear(GrCustomEditModel* m);

static float absf(float x) { return x < 0.0f ? -x : x; }
static float minf(float a, float b) { return a < b ? a : b; }
static float maxf(float a, float b) { return a > b ? a : b; }
static float clampf(float x, float lo, float hi)
{ return maxf(lo, minf(hi, x)); }
static int finitef(float x) { return x == x && x <= FLT_MAX && x >= -FLT_MAX; }
static int signf(float x) { return x > 0.0f ? 1 : x < 0.0f ? -1 : 0; }
static const GrCustomEditModelBounds* cursor_bounds(const GrCustomEditModel* m)
{ return m->cursor_bounds_enabled ? &m->cursor_bounds : &m->config.world; }
static int cursor_inside(const GrCustomEditModel* m, GrCustomEditModelPoint p)
{
    const GrCustomEditModelBounds* b = cursor_bounds(m);
    return p.x >= b->left && p.x <= b->right &&
        p.y >= b->bottom && p.y <= b->top;
}
static GrCustomEditModelPoint cursor_limit(GrCustomEditModel* m,
    GrCustomEditModelPoint point)
{
    const GrCustomEditModelBounds* b = cursor_bounds(m);
    GrCustomEditModelPoint limited;
    int clipped;
    limited.x = clampf(point.x, b->left, b->right);
    limited.y = clampf(point.y, b->bottom, b->top);
    clipped = limited.x != point.x || limited.y != point.y;
    /* Do not retain outward momentum or snap intent at an edge: reversing the
     * stick must move back immediately, however long it was held outward. */
    if ((limited.x <= b->left && m->velocity.x < 0) ||
        (limited.x >= b->right && m->velocity.x > 0)) m->velocity.x = 0;
    if ((limited.y <= b->bottom && m->velocity.y < 0) ||
        (limited.y >= b->top && m->velocity.y > 0)) m->velocity.y = 0;
    if (clipped || (limited.x <= b->left && m->snap_offset.x < 0) ||
        (limited.x >= b->right && m->snap_offset.x > 0) ||
        (limited.y <= b->bottom && m->snap_offset.y < 0) ||
        (limited.y >= b->top && m->snap_offset.y > 0)) snap_clear(m);
    return limited;
}
GrCustomEditModelError grCustomEditModelSetCursorBounds(GrCustomEditModel* m,
    const GrCustomEditModelBounds* bounds)
{
    if (!m) return GRCEM_BAD_ARGUMENT;
    if (bounds) {
        if (!finitef(bounds->left) || !finitef(bounds->right) ||
            !finitef(bounds->bottom) || !finitef(bounds->top) ||
            bounds->left >= bounds->right || bounds->bottom >= bounds->top)
            return GRCEM_BAD_BOUNDS;
        m->cursor_bounds = *bounds;
    }
    m->cursor_bounds_enabled = bounds != NULL;
    m->cursor = cursor_limit(m, m->cursor);
    return GRCEM_OK;
}
static int alive(const GrCustomEditModelItem* p)
{ return (p->flags & GRCEM_PRESENT) && !(p->flags & GRCEM_DELETED); }
static int visible(const GrCustomEditModelItem* p)
{ return alive(p) && !(p->flags & GRCEM_HIDDEN); }
static int modifier(unsigned int held)
{
    if ((held & (GRCEM_L | GRCEM_R)) == GRCEM_L) return -1;
    if ((held & (GRCEM_L | GRCEM_R)) == GRCEM_R) return 1;
    return 0;
}
/* Repeated bounds/point queries use the same immutable angle. Cache only
 * coefficients, by exact float bytes (including signed zero); transforms
 * retain their original double arithmetic and final float conversion. */
static void rotation_coefficients(float degrees, double* c, double* s)
{
    static float previous;
    static double cosine, sine;
    static int valid;
    double angle;
    int cacheable = finitef(degrees);
    if (cacheable && valid && !memcmp(&previous, &degrees, sizeof(degrees))) {
        *c = cosine; *s = sine; return;
    }
    angle = degrees * PI / 180.0;
    *c = cos(angle); *s = sin(angle);
    if (cacheable) {
        previous = degrees; cosine = *c; sine = *s; valid = 1;
    }
}
static GrCustomEditModelPoint rotate(float x, float y, float degrees)
{
    GrCustomEditModelPoint p;
    double c, s;
    rotation_coefficients(degrees, &c, &s);
    p.x = (float) (x * c - y * s);
    p.y = (float) (x * s + y * c);
    return p;
}
static void result_init(GrCustomEditModelResult* r)
{ memset(r, 0, sizeof(*r)); }
static void error(GrCustomEditModelResult* r, GrCustomEditModelError e)
{ if (r->error == GRCEM_OK) r->error = e; }
static int index_id(const GrCustomEditModelStage* s, int id)
{
    int i;
    if (id < 0) return GRCEM_NONE;
    for (i = 0; i < s->count; ++i)
        if (alive(&s->items[i]) && s->items[i].id == id) return i;
    return GRCEM_NONE;
}
static int base_index(const GrCustomEditModelStage* s, int id)
{
    int i = index_id(s, id);
    return i >= 0 && (s->items[i].flags & GRCEM_IS_BASE) ? i : GRCEM_NONE;
}
static int selection_count(const GrCustomEditModelStage* s)
{
    int i, count = 0;
    for (i = 0; i < s->count; ++i)
        if (s->selected[i] && alive(&s->items[i])) ++count;
    return count;
}
static int item_equal(const GrCustomEditModelItem* a,
                      const GrCustomEditModelItem* b)
{
    return a->id == b->id && a->source_index == b->source_index &&
        a->owner_base == b->owner_base && a->flags == b->flags &&
        a->x == b->x && a->y == b->y && a->rotation == b->rotation &&
        a->scale_x == b->scale_x && a->scale_y == b->scale_y &&
        a->min_x == b->min_x && a->max_x == b->max_x &&
        a->min_y == b->min_y && a->max_y == b->max_y &&
        a->surface_mask == b->surface_mask &&
        a->surface_values == b->surface_values &&
        a->surface_overrides == b->surface_overrides &&
        a->material == b->material && a->traction == b->traction &&
        a->motion_kind == b->motion_kind &&
        a->shape_ref == b->shape_ref &&
        a->collision_ref == b->collision_ref &&
        a->shape_left == b->shape_left && a->shape_right == b->shape_right &&
        a->shape_bottom == b->shape_bottom && a->shape_top == b->shape_top &&
        memcmp(&a->motion, &b->motion, sizeof(a->motion)) == 0;
}
static int bounds_equal(const GrCustomEditModelBounds* a,
                        const GrCustomEditModelBounds* b)
{
    return a->left == b->left && a->right == b->right &&
        a->bottom == b->bottom && a->top == b->top;
}
static int stage_equal(const GrCustomEditModelStage* a,
                       const GrCustomEditModelStage* b)
{
    int i;
    if (a->count != b->count || !bounds_equal(&a->blast, &b->blast) ||
        a->spawn_count != b->spawn_count ||
        a->respawn_count != b->respawn_count) return 0;
    for (i = 0; i < a->count; ++i)
        if (!item_equal(&a->items[i], &b->items[i])) return 0;
    for (i = 0; i < a->spawn_count; ++i)
        if (a->spawns[i].x != b->spawns[i].x ||
            a->spawns[i].y != b->spawns[i].y) return 0;
    for (i = 0; i < a->respawn_count; ++i)
        if (a->respawns[i].x != b->respawns[i].x ||
            a->respawns[i].y != b->respawns[i].y) return 0;
    return 1;
}
static int spawn_count(const GrCustomEditModel* m)
{
    return m->spawn_kind == GRCEM_SPAWN_RESPAWN ?
        m->stage.respawn_count : m->stage.spawn_count;
}
static GrCustomEditModelPoint* selected_spawn(GrCustomEditModel* m)
{
    int count = spawn_count(m);
    if (count < 0 || count > GRCEM_MAX_PLAYERS ||
        m->spawn_player < 0 || m->spawn_player >= count) return NULL;
    return m->spawn_kind == GRCEM_SPAWN_RESPAWN ?
        &m->stage.respawns[m->spawn_player] : &m->stage.spawns[m->spawn_player];
}
static void sync_spawn_cursor(GrCustomEditModel* m)
{
    GrCustomEditModelPoint* point;
    int count = spawn_count(m);
    if (count <= 0 || count > GRCEM_MAX_PLAYERS) m->spawn_player = GRCEM_NONE;
    else if (m->spawn_player < 0 || m->spawn_player >= count) m->spawn_player = 0;
    point = selected_spawn(m);
    if (point != NULL) m->cursor = *point;
}
static int valid_spawn_points(const GrCustomEditModel* m,
    const GrCustomEditModelPoint* points, int count)
{
    int i;
    if (count < 0 || count > GRCEM_MAX_PLAYERS || (count && points == NULL))
        return 0;
    for (i = 0; i < count; ++i)
        if (!finitef(points[i].x) || !finitef(points[i].y) ||
            points[i].x < m->config.world.left ||
            points[i].x > m->config.world.right ||
            points[i].y < m->config.world.bottom ||
            points[i].y > m->config.world.top) return 0;
    return 1;
}
static int valid_bounds(const GrCustomEditModelBounds* b)
{
    return finitef(b->left) && finitef(b->right) && finitef(b->bottom) &&
        finitef(b->top) && b->left < b->right && b->bottom < b->top;
}
static int valid_motion(const GrCustomEditModelItem* p)
{
    const GrCustomEditMotion* motion = &p->motion;
    int i;
    if (p->motion_kind < 0 || p->motion_kind > 2 || motion->reserved) return 0;
    if (!motion->type) {
        if (motion->count || motion->period || motion->phase) return 0;
        for (i = 0; i < 4; ++i)
            if (motion->points[i].x != 0.0f || motion->points[i].y != 0.0f) return 0;
        return 1;
    }
    if (!p->motion_kind) return 0;
    if (motion->type != p->motion_kind || motion->period < 2 ||
        motion->phase >= motion->period || motion->count < 2 ||
        motion->count > 4 || (motion->type == 1 && motion->count != 2)) return 0;
    for (i = 0; i < 4; ++i) {
        if (!finitef(motion->points[i].x) || !finitef(motion->points[i].y) ||
            absf(motion->points[i].x) > GR_CUSTOM_EDIT_MOTION_LIMIT ||
            absf(motion->points[i].y) > GR_CUSTOM_EDIT_MOTION_LIMIT ||
            (i >= motion->count && (motion->points[i].x || motion->points[i].y))) return 0;
    }
    return 1;
}
static int valid_item(const GrCustomEditModelItem* p,
                      const GrCustomEditModelConfig* c)
{
    return valid_motion(p) && p->shape_ref <= GRCEM_SHAPE_POOL &&
        p->collision_ref <= GRCEM_COLLISION_POOL &&
        (!p->shape_ref || (finitef(p->shape_left) && finitef(p->shape_right) &&
         finitef(p->shape_bottom) && finitef(p->shape_top) &&
         p->shape_left < p->shape_right && p->shape_bottom < p->shape_top)) &&
        p->id >= 0 && p->id < INT_MAX && p->source_index >= 0 &&
        p->owner_base >= GRCEM_NONE &&
        !(p->flags & ~0x7FU) && !(p->surface_mask & ~GRCEM_SURFACE_ALL) &&
        !(p->surface_values & ~0x0FU) &&
        !(p->surface_overrides & ~p->surface_mask) &&
        finitef(p->x) && finitef(p->y) && finitef(p->rotation) &&
        absf(p->rotation) <= 1000000.0f &&
        finitef(p->scale_x) && finitef(p->scale_y) &&
        absf(p->scale_x) >= c->min_scale - EPS &&
        absf(p->scale_y) >= c->min_scale - EPS &&
        absf(p->scale_x) <= c->max_scale + EPS &&
        absf(p->scale_y) <= c->max_scale + EPS &&
        finitef(p->min_x) && finitef(p->max_x) &&
        finitef(p->min_y) && finitef(p->max_y) &&
        p->max_x > p->min_x && p->max_y > p->min_y &&
        absf(p->min_x) <= 100000.0f && absf(p->max_x) <= 100000.0f &&
        absf(p->min_y) <= 100000.0f && absf(p->max_y) <= 100000.0f &&
        p->x >= c->world.left && p->x <= c->world.right &&
        p->y >= c->world.bottom && p->y <= c->world.top &&
        p->material >= 0 && p->material < c->material_count &&
        finitef(p->traction) && p->traction >= 0.0f && p->traction <= 10.0f;
}
const GrCustomEditShape* grCustomEditModelGetShape(const GrCustomEditModel* m, int index)
{
    unsigned int ref;
    if (!m || index < 0 || index >= m->stage.count) return NULL;
    ref = m->stage.items[index].shape_ref;
    return ref && ref <= GRCEM_SHAPE_POOL && m->shape_pool[ref - 1].point_count ?
        &m->shape_pool[ref - 1] : NULL;
}
static void version_mark_stage(const GrCustomEditModelStage* s, unsigned char* used, int collision)
{
    int i;
    for (i = 0; i < s->count && i < GRCEM_MAX_ITEMS; ++i) {
        unsigned int ref = collision ? s->items[i].collision_ref : s->items[i].shape_ref;
        if (ref && ref <= (collision ? GRCEM_COLLISION_POOL : GRCEM_SHAPE_POOL)) used[ref - 1] = 1;
    }
}
static void version_roots(const GrCustomEditModel* m, unsigned char* used, int collision)
{
    int i, capacity = collision ? GRCEM_COLLISION_POOL : GRCEM_SHAPE_POOL;
    unsigned int draft_ref = collision ? m->draft.collision_ref : m->draft.shape_ref;
    memset(used, 0, capacity);
    version_mark_stage(&m->stage, used, collision); version_mark_stage(&m->saved, used, collision);
    version_mark_stage(&m->work, used, collision);
    for (i = 0; i < m->history_count; ++i) version_mark_stage(&m->history[i], used, collision);
    if (m->gesture_active) version_mark_stage(&m->gesture_start, used, collision);
    if (m->hold == GRCEM_HOLD_CORNER || m->hold == GRCEM_HOLD_ORBIT)
        version_mark_stage(&m->corner_start, used, collision);
    if (m->dpad.applications) {
        version_mark_stage(&m->dpad_start, used, collision); version_mark_stage(&m->dpad_end, used, collision);
    }
    if (draft_ref && draft_ref <= (unsigned int)capacity) used[draft_ref - 1] = 1;
    if (m->transaction) for (i = 0; i < capacity; ++i)
        used[i] |= collision ? m->transaction->collision_roots[i] : m->transaction->shape_roots[i];
}
static GrCustomEditModelError shape_store(GrCustomEditModel* m, int index,
                                         const GrCustomEditShape* shape)
{
    unsigned char used[GRCEM_SHAPE_POOL];
    GrCustomEditModelItem item = m->stage.items[index];
    float left, right, bottom, top;
    int i, slot = -1, count = 0;
    if (!shape || (!shape->point_count && !shape->triangle_count)) {
        item.shape_ref = 0;
        item.shape_left = item.shape_right = item.shape_bottom = item.shape_top = 0;
        m->stage.items[index] = item; return GRCEM_OK;
    }
    if (!grCustomEditShapeValidate(shape) ||
        !grCustomEditShapeBounds(shape, &left, &right, &bottom, &top)) return GRCEM_BAD_ITEM;
    for (i = 0; i < m->stage.count; ++i)
        if (alive(&m->stage.items[i]) && m->stage.items[i].shape_ref) ++count;
    if (!item.shape_ref && count >= GRCEM_MAX_VISIBLE) return GRCEM_CAPACITY;
    /* Every target stays inside the editor world after the ordinary affine. */
    for (i = 0; i < shape->point_count; ++i) {
        GrCustomEditModelPoint p = rotate(
            (item.min_x + shape->points[i].target_x * (item.max_x - item.min_x)) * item.scale_x,
            (item.min_y + shape->points[i].target_y * (item.max_y - item.min_y)) * item.scale_y, item.rotation);
        p.x += item.x; p.y += item.y;
        if (!finitef(p.x) || !finitef(p.y) || p.x < m->config.world.left ||
            p.x > m->config.world.right || p.y < m->config.world.bottom ||
            p.y > m->config.world.top) return GRCEM_OUT_OF_RANGE;
    }
    version_roots(m, used, 0);
    for (i = 0; i < GRCEM_SHAPE_POOL; ++i) {
        if (!used[i]) m->shape_pool[i].point_count = 0;
        else if (grCustomEditShapeEqual(&m->shape_pool[i], shape)) { slot = i; break; }
    }
    if (slot < 0) for (i = 0; i < GRCEM_SHAPE_POOL; ++i)
        if (!used[i]) { slot = i; break; }
    if (slot < 0) return GRCEM_CAPACITY;
    m->shape_pool[slot] = *shape;
    if (m->transaction) m->transaction->shape_roots[slot] = 1;
    item.shape_ref = (unsigned int) slot + 1;
    item.shape_left = left; item.shape_right = right;
    item.shape_bottom = bottom; item.shape_top = top;
    m->stage.items[index] = item; return GRCEM_OK;
}
const GrCustomEditCollisionKinds* grCustomEditModelGetCollisionKinds(const GrCustomEditModel* m, int index)
{
    unsigned int ref;
    if (!m || index < 0 || index >= m->stage.count) return NULL;
    ref = m->stage.items[index].collision_ref;
    return ref && ref <= GRCEM_COLLISION_POOL ? &m->collision_pool[ref - 1] : NULL;
}
unsigned int grCustomEditModelGetCollisionKind(const GrCustomEditModel* m, int index, unsigned short line_id)
{
    const GrCustomEditCollisionKinds* kinds = grCustomEditModelGetCollisionKinds(m, index);
    unsigned int i;
    if (kinds) for (i = 0; i < kinds->count; ++i)
        if (kinds->entries[i].line_id == line_id) return kinds->entries[i].kind;
    return GRCECK_AUTO;
}
static GrCustomEditModelError collision_store(GrCustomEditModel* m, int index,
    const GrCustomEditCollisionKinds* kinds)
{
    unsigned char used[GRCEM_COLLISION_POOL];
    unsigned int i;
    int slot = -1;
    if (!kinds) { m->stage.items[index].collision_ref = 0; return GRCEM_OK; }
    if (kinds->count > GRCECK_MAX_ENTRIES || kinds->reserved) return GRCEM_BAD_ITEM;
    for (i = 0; i < kinds->count; ++i) {
        const GrCustomEditCollisionKindEntry* e = &kinds->entries[i];
        if (e->reserved || e->kind < GRCECK_FLOOR || e->kind > GRCECK_RIGHT_WALL ||
            e->line_id == GRCEM_OUTLINE_NONE || (i && e->line_id <= kinds->entries[i-1].line_id))
            return GRCEM_BAD_ITEM;
    }
    if (!kinds->count) { m->stage.items[index].collision_ref = 0; return GRCEM_OK; }
    version_roots(m, used, 1);
    for (i = 0; i < GRCEM_COLLISION_POOL; ++i)
        if (used[i] && m->collision_pool[i].count == kinds->count &&
            !memcmp(m->collision_pool[i].entries, kinds->entries,
                    kinds->count * sizeof(kinds->entries[0]))) { slot = (int)i; break; }
    if (slot < 0) for (i = 0; i < GRCEM_COLLISION_POOL; ++i)
        if (!used[i]) { slot = (int)i; break; }
    if (slot < 0) return GRCEM_CAPACITY;
    if (!used[slot]) {
        GrCustomEditCollisionKinds copy = *kinds;
        memset(&m->collision_pool[slot], 0, sizeof(m->collision_pool[slot]));
        m->collision_pool[slot].count = copy.count;
        memcpy(m->collision_pool[slot].entries, copy.entries, copy.count * sizeof(copy.entries[0]));
    }
    if (m->transaction) m->transaction->collision_roots[slot] = 1;
    m->stage.items[index].collision_ref = (unsigned int)slot + 1;
    return GRCEM_OK;
}
static void item_bounds(const GrCustomEditModelItem* p, float* l, float* r, float* b, float* t)
{
    *l = p->min_x; *r = p->max_x; *b = p->min_y; *t = p->max_y;
    if (p->shape_ref) {
        float width = p->max_x - p->min_x, height = p->max_y - p->min_y;
        *l = p->min_x + p->shape_left * width; *r = p->min_x + p->shape_right * width;
        *b = p->min_y + p->shape_bottom * height; *t = p->min_y + p->shape_top * height;
    }
}
static void begin(GrCustomEditModel* m)
{
    if (!m->gesture_active) {
        m->gesture_start = m->stage;
        m->gesture_active = 1;
    }
}
static void commit(GrCustomEditModel* m, GrCustomEditModelResult* r)
{
    GrCustomEditModelTransaction* tx = m->transaction;
    int at;
    if (!m->gesture_active) return;
    if (!stage_equal(&m->gesture_start, &m->stage)) {
        if (tx != NULL) {
            if (tx->overflow || tx->count == GRCEM_TRANSACTION_COMMITS) {
                tx->overflow = 1;
                error(r, GRCEM_CAPACITY);
                return;
            }
            at = tx->count++;
            tx->commits[at].position = m->history_pos;
            tx->commits[at].shifted = m->history_pos == GRCEM_HISTORY;
            tx->commits[at].current = m->history[m->history_pos];
            tx->commits[at].displaced = m->history[
                m->history_pos == GRCEM_HISTORY ? 0 : m->history_pos + 1];
        }
        m->history[m->history_pos] = m->gesture_start;
        if (m->history_pos == GRCEM_HISTORY) {
            memmove(m->history, m->history + 1,
                    GRCEM_HISTORY * sizeof(m->history[0]));
            --m->history_pos;
        }
        ++m->history_pos;
        m->history[m->history_pos] = m->stage;
        m->history_count = m->history_pos + 1;
        r->events |= GRCEM_EVENT_COMMIT;
    }
    m->gesture_active = 0;
    m->preserve_active = 0;
    m->dirty = !stage_equal(&m->stage, &m->saved);
}
static void reset_transient(GrCustomEditModel* m)
{
    snap_clear(m);
    m->hold = GRCEM_HOLD_NONE;
    m->shape_mirror_point = GRCEM_NONE;
    m->preserve_active = 0;
    m->c_active = 0;
    m->chord_pending = m->chord_modifiers = 0;
    m->velocity.x = m->velocity.y = 0.0f;
    memset(&m->dpad, 0, sizeof(m->dpad));
    memset(&m->navigation, 0, sizeof(m->navigation));
    memset(&m->surface_repeat, 0, sizeof(m->surface_repeat));
}
void grCustomEditModelDefaultConfig(GrCustomEditModelConfig* c)
{
    if (!c) return;
    memset(c, 0, sizeof(*c));
    c->component_limit = GRCEM_MAX_COMPONENTS;
    c->clone_limit = GRCEM_MAX_CLONES;
    c->visible_limit = GRCEM_MAX_ITEMS;
    c->min_scale = 0.2f;
    c->max_scale = 4.0f;
    c->world.left = c->world.bottom = -4096.0f;
    c->world.right = c->world.top = 4096.0f;
    c->min_blast_width = c->min_blast_height = 25.0f;
    c->material_count = 8;
}
GrCustomEditModelError grCustomEditModelInit(
    GrCustomEditModel* m, const GrCustomEditModelConfig* config,
    const GrCustomEditModelItem* items, int count,
    const GrCustomEditModelBounds* blast)
{
    GrCustomEditModelConfig c;
    int i, j, components = 0, clones = 0, highest = -1;
    if (!m || !blast || count < 0 || count > GRCEM_MAX_ITEMS ||
        (count && !items)) return GRCEM_BAD_ARGUMENT;
    grCustomEditModelDefaultConfig(&c);
    if (config) c = *config;
    if (c.component_limit < 0 || c.component_limit > GRCEM_MAX_COMPONENTS ||
        c.clone_limit < 0 || c.clone_limit > GRCEM_MAX_CLONES ||
        c.visible_limit < 0 || c.visible_limit > GRCEM_MAX_ITEMS ||
        !finitef(c.min_scale) || !finitef(c.max_scale) || c.min_scale <= 0 ||
        c.max_scale < c.min_scale || c.max_scale > 100.0f ||
        !valid_bounds(&c.world) || absf(c.world.left) > 1000000.0f ||
        absf(c.world.right) > 1000000.0f || absf(c.world.bottom) > 1000000.0f ||
        absf(c.world.top) > 1000000.0f ||
        !finitef(c.min_blast_width) || !finitef(c.min_blast_height) ||
        c.min_blast_width <= 0 || c.min_blast_height <= 0 ||
        c.material_count < 1 || c.material_count > 256) return GRCEM_BAD_ARGUMENT;
    if (!valid_bounds(blast) || blast->left < c.world.left ||
        blast->right > c.world.right || blast->bottom < c.world.bottom ||
        blast->top > c.world.top ||
        blast->right - blast->left < c.min_blast_width ||
        blast->top - blast->bottom < c.min_blast_height) return GRCEM_BAD_BOUNDS;
    for (i = 0; i < count; ++i) {
        if (!valid_item(&items[i], &c) || items[i].shape_ref || items[i].collision_ref) return GRCEM_BAD_ITEM;
        if (items[i].flags & GRCEM_CLONE) ++clones; else ++components;
        if (items[i].id > highest) highest = items[i].id;
        for (j = 0; j < i; ++j)
            if (items[j].id == items[i].id) return GRCEM_BAD_ITEM;
        if (items[i].owner_base >= 0) {
            for (j = 0; j < count; ++j)
                if (items[j].id == items[i].owner_base &&
                    (items[j].flags & GRCEM_IS_BASE)) break;
            if (j == count) return GRCEM_NO_OWNER;
        }
        if ((items[i].flags & GRCEM_IS_BASE) &&
            items[i].owner_base != items[i].id) return GRCEM_BAD_ITEM;
    }
    if (components > c.component_limit || clones > c.clone_limit)
        return GRCEM_CAPACITY;
    memset(m, 0, sizeof(*m));
    m->snap_enabled = 1;
    m->config = c;
    m->stage.count = count;
    for (i = 0; i < count; ++i) m->stage.items[i] = items[i];
    m->stage.primary = GRCEM_NONE;
    m->stage.active_base = GRCEM_NONE;
    m->stage.blast = *blast;
    m->default_blast = *blast;
    m->saved = m->stage;
    m->history[0] = m->stage;
    m->history_count = 1;
    m->next_id = highest + 1;
    m->hovered = GRCEM_NONE;
    m->draft_definition = GRCEM_NONE;
    m->spawn_player = GRCEM_NONE;
    m->shape_mirror_point = GRCEM_NONE;
    m->shape_segment = GRCEM_NONE;
    m->cursor.x = clampf(0.0f, c.world.left, c.world.right);
    m->cursor.y = clampf(0.0f, c.world.bottom, c.world.top);
    return GRCEM_OK;
}
GrCustomEditModelError grCustomEditModelLoadInitialShape(GrCustomEditModel* m,
    int index, const GrCustomEditShape* shape)
{
    GrCustomEditModelError e;
    if (!m || index < 0 || index >= m->stage.count || m->transaction ||
        m->gesture_active || m->history_count != 1 || m->history_pos || m->dirty)
        return GRCEM_BAD_ARGUMENT;
    e = shape_store(m, index, shape);
    if (e == GRCEM_OK) m->saved = m->history[0] = m->stage;
    return e;
}
GrCustomEditModelError grCustomEditModelLoadInitialCollisionKinds(GrCustomEditModel* m,
    int index, const GrCustomEditCollisionKinds* kinds)
{
    GrCustomEditModelError e;
    if (!m || index < 0 || index >= m->stage.count || m->transaction ||
        m->gesture_active || m->history_count != 1 || m->history_pos || m->dirty)
        return GRCEM_BAD_ARGUMENT;
    e = collision_store(m, index, kinds);
    if (e == GRCEM_OK) m->saved = m->history[0] = m->stage;
    return e;
}
GrCustomEditModelError grCustomEditModelSetSpawnPoints(
    GrCustomEditModel* m, const GrCustomEditModelPoint* spawns, int initial_count,
    const GrCustomEditModelPoint* respawns, int respawn_count)
{
    int i;
    GrCustomEditModelPoint initial[GRCEM_MAX_PLAYERS], returning[GRCEM_MAX_PLAYERS];
    if (m == NULL || m->transaction != NULL || m->gesture_active ||
        m->history_count != 1 || m->history_pos != 0 || m->dirty ||
        !valid_spawn_points(m, spawns, initial_count) ||
        !valid_spawn_points(m, respawns, respawn_count)) return GRCEM_BAD_ARGUMENT;
    for (i = 0; i < initial_count; ++i) initial[i] = spawns[i];
    for (i = 0; i < respawn_count; ++i) returning[i] = respawns[i];
    memset(m->stage.spawns, 0, sizeof(m->stage.spawns));
    memset(m->stage.respawns, 0, sizeof(m->stage.respawns));
    m->stage.spawn_count = initial_count;
    m->stage.respawn_count = respawn_count;
    for (i = 0; i < initial_count; ++i) m->stage.spawns[i] = initial[i];
    for (i = 0; i < respawn_count; ++i) m->stage.respawns[i] = returning[i];
    memcpy(m->default_spawns, m->stage.spawns, sizeof(m->default_spawns));
    memcpy(m->default_respawns, m->stage.respawns, sizeof(m->default_respawns));
    m->saved = m->history[0] = m->stage;
    m->spawn_kind = GRCEM_SPAWN_INITIAL;
    m->spawn_player = initial_count ? 0 : GRCEM_NONE;
    return GRCEM_OK;
}
GrCustomEditModelError grCustomEditModelSetSpawnDefaults(
    GrCustomEditModel* m, const GrCustomEditModelPoint* spawns,
    const GrCustomEditModelPoint* respawns)
{
    int i;
    if (m == NULL || m->transaction != NULL || m->gesture_active ||
        m->history_count != 1 || m->history_pos != 0 || m->dirty ||
        !valid_spawn_points(m, spawns, m->stage.spawn_count) ||
        !valid_spawn_points(m, respawns, m->stage.respawn_count))
        return GRCEM_BAD_ARGUMENT;
    for (i = 0; i < m->stage.spawn_count; ++i) m->default_spawns[i] = spawns[i];
    for (i = 0; i < m->stage.respawn_count; ++i) m->default_respawns[i] = respawns[i];
    return GRCEM_OK;
}
void grCustomEditModelCheckpoint(const GrCustomEditModel* m,
                                 GrCustomEditModel* checkpoint)
{ if (m && checkpoint && m != checkpoint) *checkpoint = *m; }
void grCustomEditModelRestore(GrCustomEditModel* m,
    const GrCustomEditModel* checkpoint, GrCustomEditModelResult* r)
{
    if (!r) return;
    result_init(r);
    if (!m || !checkpoint) { r->error = GRCEM_BAD_ARGUMENT; return; }
    if (m != checkpoint) *m = *checkpoint;
    r->events = GRCEM_EVENT_CHANGED | GRCEM_EVENT_ROLLBACK |
        GRCEM_EVENT_SELECTION | GRCEM_EVENT_VIEW;
}
void grCustomEditModelBeginTransaction(GrCustomEditModel* m,
    GrCustomEditModelTransaction* tx)
{
    size_t before = offsetof(GrCustomEditModel, stage);
    size_t after = offsetof(GrCustomEditModel, gesture_start);
    if (m == NULL || tx == NULL || m->transaction != NULL) return;
    version_roots(m, tx->shape_roots, 0);
    version_roots(m, tx->collision_roots, 1);
    tx->stage = m->stage;
    /* The target SDK memcpy is bytewise; memmove uses aligned word copies
     * for these large snapshots while preserving every byte for rollback. */
    memmove(tx->state, m, before);
    memmove(tx->state + before, (unsigned char*) m + after,
           offsetof(GrCustomEditModel, saved) - after);
    tx->count = tx->overflow = 0;
    m->transaction = tx;
}
void grCustomEditModelAcceptTransaction(GrCustomEditModel* m)
{ if (m != NULL) m->transaction = NULL; }
void grCustomEditModelRollbackTransaction(GrCustomEditModel* m,
    GrCustomEditModelResult* r)
{
    GrCustomEditModelTransaction* tx;
    int i, position;
    size_t before = offsetof(GrCustomEditModel, stage);
    size_t after = offsetof(GrCustomEditModel, gesture_start);
    if (r == NULL) return;
    result_init(r);
    if (m == NULL || m->transaction == NULL) {
        r->error = GRCEM_BAD_ARGUMENT; return;
    }
    tx = m->transaction;
    for (i = tx->count - 1; i >= 0; --i) {
        position = tx->commits[i].position;
        if (tx->commits[i].shifted) {
            memmove(m->history + 1, m->history,
                    GRCEM_HISTORY * sizeof(m->history[0]));
            m->history[0] = tx->commits[i].displaced;
        } else {
            m->history[position + 1] = tx->commits[i].displaced;
        }
        m->history[position] = tx->commits[i].current;
    }
    m->stage = tx->stage;
    memmove(m, tx->state, before);
    memmove((unsigned char*) m + after, tx->state + before,
           offsetof(GrCustomEditModel, saved) - after);
    m->work = m->stage;
    r->events = GRCEM_EVENT_CHANGED | GRCEM_EVENT_ROLLBACK |
        GRCEM_EVENT_SELECTION | GRCEM_EVENT_VIEW;
}
static int transaction_overflow(GrCustomEditModel* m,
    GrCustomEditModelResult* r)
{
    if (m->transaction != NULL && m->transaction->overflow) {
        grCustomEditModelRollbackTransaction(m, r);
        r->error = GRCEM_CAPACITY;
        return 1;
    }
    return 0;
}
void grCustomEditModelMarkSaved(GrCustomEditModel* m)
{ if (m) { m->saved = m->stage; m->dirty = 0; } }
void grCustomEditModelFinish(GrCustomEditModel* m, GrCustomEditModelResult* r)
{
    if (!r) return;
    result_init(r);
    if (!m) { r->error = GRCEM_BAD_ARGUMENT; return; }
    commit(m, r);
    reset_transient(m);
    grCustomHelpUpdate(&m->help, m->help.held || (m->previous_held & GRCEM_Z), 0, 1);
    m->previous_held = 0;
    m->help_open = m->help_from_editor = 0;
    m->level_latch = m->b_pending = m->b_consumed = 0;
    r->events |= GRCEM_EVENT_VIEW;
    transaction_overflow(m, r);
}
void grCustomEditModelCancel(GrCustomEditModel* m, GrCustomEditModelResult* r)
{
    if (!r) return;
    result_init(r);
    if (!m) { r->error = GRCEM_BAD_ARGUMENT; return; }
    if (m->gesture_active) {
        m->stage = m->gesture_start;
        m->gesture_active = 0;
        r->events |= GRCEM_EVENT_CHANGED | GRCEM_EVENT_ROLLBACK;
    }
    reset_transient(m);
    m->dirty = !stage_equal(&m->stage, &m->saved);
    if (m->mode == GRCEM_SPAWNS) sync_spawn_cursor(m);
    if (m->mode == GRCEM_SHAPE && !m->shape_surface_mode) shape_cursor(m);
    grCustomHelpUpdate(&m->help, m->help.held || (m->previous_held & GRCEM_Z), 0, 1);
    m->previous_held = 0;
    m->help_open = m->help_from_editor = 0;
    m->b_pending = m->b_consumed = m->level_latch = 0;
    r->events |= GRCEM_EVENT_VIEW | GRCEM_EVENT_SELECTION;
}
static void history_action(GrCustomEditModel* m, int redo,
                           GrCustomEditModelResult* r)
{
    commit(m, r);
    if (m->hold == GRCEM_HOLD_SHAPE) reset_transient(m);
    m->shape_mirror_point = GRCEM_NONE;
    if ((!redo && m->history_pos == 0) ||
        (redo && m->history_pos + 1 >= m->history_count)) {
        error(r, GRCEM_EMPTY_HISTORY);
        return;
    }
    m->history_pos += redo ? 1 : -1;
    m->stage = m->history[m->history_pos];
    reset_transient(m);
    if (m->mode != GRCEM_BOUNDS && m->mode != GRCEM_SPAWNS &&
        m->mode != GRCEM_ROUTE && m->mode != GRCEM_SHAPE) m->mode = GRCEM_CANVAS;
    if (m->mode == GRCEM_SPAWNS) sync_spawn_cursor(m);
    if (m->mode == GRCEM_SHAPE && !m->shape_surface_mode) shape_cursor(m);
    m->dirty = !stage_equal(&m->stage, &m->saved);
    r->events |= GRCEM_EVENT_CHANGED | GRCEM_EVENT_HISTORY |
        GRCEM_EVENT_SELECTION | GRCEM_EVENT_VIEW;
}
void grCustomEditModelUndo(GrCustomEditModel* m, int redo,
                          GrCustomEditModelResult* r)
{
    if (!r) return;
    result_init(r);
    if (!m) { r->error = GRCEM_BAD_ARGUMENT; return; }
    history_action(m, redo, r);
    transaction_overflow(m, r);
}
static void item_corners(const GrCustomEditModelItem* p,
                         GrCustomEditModelPoint* corners)
{
    int i;
    float x, y, left, right, bottom, top;
    item_bounds(p, &left, &right, &bottom, &top);
    for (i = 0; i < 4; ++i) {
        x = (i == 0 || i == 3 ? left : right) * p->scale_x;
        y = (i < 2 ? top : bottom) * p->scale_y;
        corners[i] = rotate(x, y, p->rotation);
        corners[i].x += p->x;
        corners[i].y += p->y;
    }
}
static int selection_frame(const GrCustomEditModelStage* s, float angle,
                            GrCustomEditModelFrame* f)
{
    int i, j, count = 0;
    GrCustomEditModelPoint corners[4], p;
    float left = FLT_MAX, right = -FLT_MAX;
    float bottom = FLT_MAX, top = -FLT_MAX;
    for (i = 0; i < s->count; ++i) {
        if (!s->selected[i] || !alive(&s->items[i])) continue;
        ++count;
        item_corners(&s->items[i], corners);
        for (j = 0; j < 4; ++j) {
            p = rotate(corners[j].x, corners[j].y, -angle);
            left = minf(left, p.x); right = maxf(right, p.x);
            bottom = minf(bottom, p.y); top = maxf(top, p.y);
        }
    }
    if (!count) return 0;
    p = rotate((left + right) * 0.5f, (bottom + top) * 0.5f, angle);
    f->x = p.x; f->y = p.y;
    f->width = right - left; f->height = top - bottom; f->rotation = angle;
    return count;
}
int grCustomEditModelSelectionFrame(const GrCustomEditModel* m,
                                   GrCustomEditModelFrame* f)
{
    if (!m || !f || m->stage.primary < 0) return 0;
    return selection_frame(&m->stage,
        m->stage.items[m->stage.primary].rotation, f);
}
#include "grcustomeditsnap.inc"
void grCustomEditModelFrameCorner(const GrCustomEditModelFrame* f,
                                  int corner, GrCustomEditModelPoint* p)
{
    float x, y;
    if (!f || !p || corner < 0 || corner > 3) return;
    x = (corner == 0 || corner == 3 ? -0.5f : 0.5f) * f->width;
    y = (corner < 2 ? 0.5f : -0.5f) * f->height;
    *p = rotate(x, y, f->rotation);
    p->x += f->x; p->y += f->y;
}
int grCustomEditModelHitTest(const GrCustomEditModel* m, float x, float y)
{
    GrCustomEditModelPoint p;
    const GrCustomEditModelItem* item;
    int i;
    if (!m || !finitef(x) || !finitef(y)) return GRCEM_NONE;
    for (i = m->stage.count - 1; i >= 0; --i) {
        item = &m->stage.items[i];
        if (!visible(item)) continue;
        p = rotate(x - item->x, y - item->y, -item->rotation);
        p.x /= item->scale_x; p.y /= item->scale_y;
        if (item->shape_ref) {
            float sx, sy;
            if (grCustomEditShapeUnmap(grCustomEditModelGetShape(m, i),
                    (p.x - item->min_x) / (item->max_x - item->min_x),
                    (p.y - item->min_y) / (item->max_y - item->min_y), &sx, &sy)) return i;
        } else if (p.x >= item->min_x && p.x <= item->max_x &&
            p.y >= item->min_y && p.y <= item->max_y) return i;
    }
    return GRCEM_NONE;
}
static int cursor_hit_test(const GrCustomEditModel* m, float units)
{
    const GrCustomEditModelItem* item;
    GrCustomEditModelPoint p;
    float x1, x2, y1, y2, dx, dy, distance;
    float closest = FLT_MAX, next = FLT_MAX;
    int i, hit = grCustomEditModelHitTest(m, m->cursor.x, m->cursor.y);
    if (hit >= 0) return hit;
    /* Measure in world space after undoing rotation, so mirrored/nonuniform
     * scales keep an eleven-screen-pixel radius around the actual rectangle. */
    for (i = m->stage.count - 1; i >= 0; --i) {
        item = &m->stage.items[i];
        if (!visible(item)) continue;
        p = rotate(m->cursor.x - item->x, m->cursor.y - item->y,
                   -item->rotation);
        item_bounds(item, &x1, &x2, &y1, &y2);
        x1 *= item->scale_x; x2 *= item->scale_x;
        y1 *= item->scale_y; y2 *= item->scale_y;
        dx = maxf(maxf(minf(x1, x2) - p.x, p.x - maxf(x1, x2)), 0.0f);
        dy = maxf(maxf(minf(y1, y2) - p.y, p.y - maxf(y1, y2)), 0.0f);
        distance = (float) sqrt(dx * dx + dy * dy);
        if (distance < closest) {
            next = closest; closest = distance; hit = i;
        } else if (distance < next) next = distance;
    }
    /* Compare the runner-up even outside the radius: a crowded gap remains
     * empty unless the intended piece is at least four screen pixels closer. */
    if (closest > 11.0f * units || next - closest < 4.0f * units)
        return GRCEM_NONE;
    return hit;
}
static int reference_base(const GrCustomEditModelStage* s,
                          const GrCustomEditModelItem* p)
{
    int i, found = GRCEM_NONE;
    if (p) {
        if (p->flags & GRCEM_IS_BASE) return base_index(s, p->id);
        if (p->owner_base >= 0) return base_index(s, p->owner_base);
    }
    i = base_index(s, s->active_base);
    if (i >= 0) return i;
    for (i = 0; i < s->count; ++i) {
        if (!alive(&s->items[i]) || !(s->items[i].flags & GRCEM_IS_BASE)) continue;
        if (found >= 0) return GRCEM_NONE;
        found = i;
    }
    return found;
}
static int selection_base(const GrCustomEditModel* m,
                          GrCustomEditModelResult* r)
{
    int i, owner = GRCEM_NONE, ownerless = 0, count = 0, b;
    const GrCustomEditModelItem* p;
    for (i = 0; i < m->stage.count; ++i) {
        if (!m->stage.selected[i]) continue;
        p = &m->stage.items[i];
        ++count;
        b = base_index(&m->stage, (p->flags & GRCEM_IS_BASE) ? p->id : p->owner_base);
        if (b < 0) {
            if (p->owner_base >= 0) { error(r, GRCEM_NO_OWNER); return -1; }
            ownerless = 1;
        } else if (owner >= 0 && owner != b) {
            error(r, GRCEM_MIXED_OWNERS); return -1;
        } else owner = b;
    }
    if (!count) { error(r, GRCEM_NO_SELECTION); return -1; }
    if (owner >= 0 && ownerless) { error(r, GRCEM_MIXED_OWNERS); return -1; }
    if (owner < 0) owner = reference_base(&m->stage, NULL);
    if (owner < 0) error(r, GRCEM_NO_OWNER);
    return owner;
}
static void select_primary(GrCustomEditModel* m, int primary)
{
    int base;
    if (m->stage.primary != primary) {
        m->shape_surface_mode = 0; m->shape_segment = GRCEM_NONE;
        m->shape_point = m->shape_mirror_point = GRCEM_NONE;
    }
    m->stage.primary = primary;
    if (primary < 0) return;
    base = reference_base(&m->stage, &m->stage.items[primary]);
    if (base >= 0) m->stage.active_base = m->stage.items[base].id;
}
GrCustomEditModelError grCustomEditModelSelect(GrCustomEditModel* m,
    const int* indices, int count, int primary)
{
    int i, found = 0;
    GrCustomEditModelResult r;
    if (!m || count < 0 || count > GRCEM_MAX_ITEMS || (count && !indices))
        return GRCEM_BAD_ARGUMENT;
    for (i = 0; i < count; ++i) {
        if (indices[i] < 0 || indices[i] >= m->stage.count ||
            !visible(&m->stage.items[indices[i]])) return GRCEM_BAD_ITEM;
        if (indices[i] == primary) found = 1;
    }
    if (count && !found) return GRCEM_BAD_ARGUMENT;
    result_init(&r);
    commit(m, &r);
    reset_transient(m);
    memset(m->stage.selected, 0, sizeof(m->stage.selected));
    for (i = 0; i < count; ++i) m->stage.selected[indices[i]] = 1;
    select_primary(m, count ? primary : GRCEM_NONE);
    return GRCEM_OK;
}
static GrCustomEditModelPoint anchor(const GrCustomEditModel* m)
{
    GrCustomEditModelPoint p;
    GrCustomEditModelFrame f;
    const GrCustomEditModelItem* primary = &m->stage.items[m->stage.primary];
    p.x = primary->x; p.y = primary->y;
    if (m->hold != GRCEM_HOLD_BODY && selection_count(&m->stage) > 1 &&
        !(primary->flags & GRCEM_IS_BASE)) {
        selection_frame(&m->stage, 0.0f, &f);
        p.x = f.x; p.y = f.y;
    }
    return p;
}
static int translate(GrCustomEditModel* m, float dx, float dy, int exact,
                     int cursor, GrCustomEditModelResult* r)
{
    int i;
    float lx = -FLT_MAX, rx = FLT_MAX, by = -FLT_MAX, ty = FLT_MAX;
    float x, y;
    const GrCustomEditModelBounds* w = &m->config.world;
    if (cursor && m->cursor_bounds_enabled) {
        GrCustomEditModelPoint target;
        target.x = m->cursor.x + dx; target.y = m->cursor.y + dy;
        target = cursor_limit(m, target);
        dx = target.x - m->cursor.x; dy = target.y - m->cursor.y;
    }
    for (i = 0; i < m->stage.count; ++i) if (m->stage.selected[i]) {
        x = m->stage.items[i].x; y = m->stage.items[i].y;
        lx = maxf(lx, w->left - x); rx = minf(rx, w->right - x);
        by = maxf(by, w->bottom - y); ty = minf(ty, w->top - y);
    }
    if (cursor) {
        const GrCustomEditModelBounds* b = cursor_bounds(m);
        lx = maxf(lx, b->left - m->cursor.x);
        rx = minf(rx, b->right - m->cursor.x);
        by = maxf(by, b->bottom - m->cursor.y);
        ty = minf(ty, b->top - m->cursor.y);
    }
    x = clampf(dx, lx, rx); y = clampf(dy, by, ty);
    if (exact && (absf(x - dx) > EPS || absf(y - dy) > EPS)) {
        error(r, GRCEM_OUT_OF_RANGE); return 0;
    }
    if (x == 0.0f && y == 0.0f) return 0;
    begin(m);
    for (i = 0; i < m->stage.count; ++i) if (m->stage.selected[i]) {
        m->stage.items[i].x += x; m->stage.items[i].y += y;
    }
    if (cursor) { m->cursor.x += x; m->cursor.y += y; }
    return 1;
}
static int rotate_selection(GrCustomEditModel* m, float degrees,
    GrCustomEditModelPoint pivot, int track, GrCustomEditModelResult* r)
{
    int i;
    GrCustomEditModelPoint v;
    GrCustomEditModelItem p;
    if (absf(degrees) < EPS) return 0;
    for (i = 0; i < m->stage.count; ++i) if (m->stage.selected[i]) {
        p = m->stage.items[i];
        v = rotate(p.x - pivot.x, p.y - pivot.y, degrees);
        p.x = pivot.x + v.x; p.y = pivot.y + v.y; p.rotation += degrees;
        if (!valid_item(&p, &m->config)) { error(r, GRCEM_OUT_OF_RANGE); return 0; }
    }
    begin(m);
    for (i = 0; i < m->stage.count; ++i) if (m->stage.selected[i]) {
        p = m->stage.items[i];
        v = rotate(p.x - pivot.x, p.y - pivot.y, degrees);
        if (track) {
            m->c_delta[i].x += pivot.x + v.x - p.x;
            m->c_delta[i].y += pivot.y + v.y - p.y;
        }
        m->stage.items[i].x = pivot.x + v.x;
        m->stage.items[i].y = pivot.y + v.y;
        m->stage.items[i].rotation += degrees;
    }
    return 1;
}
static void corner_rebase(GrCustomEditModel* m)
{
    grCustomEditModelSelectionFrame(m, &m->frame);
    m->corner_frame = m->frame;
    m->corner_start = m->stage;
    grCustomEditModelFrameCorner(&m->frame, m->corner, &m->cursor);
    memset(&m->dpad, 0, sizeof(m->dpad));
    m->velocity.x = m->velocity.y = 0.0f;
    m->c_active = 0;
}
static void resize_factors(const GrCustomEditModelItem* p, float rotation,
                           float fx, float fy, float* sx, float* sy)
{
    double angle = (p->rotation - rotation) * PI / 180.0;
    double c = cos(angle), s = sin(angle);
    *sx = (float) sqrt(fx * fx * c * c + fy * fy * s * s);
    *sy = (float) sqrt(fx * fx * s * s + fy * fy * c * c);
}
static int resize_allowed(const GrCustomEditModel* m, float fx, float fy)
{
    int i;
    float sx, sy;
    const GrCustomEditModelItem* p;
    for (i = 0; i < m->corner_start.count; ++i) {
        if (!m->corner_start.selected[i]) continue;
        p = &m->corner_start.items[i];
        resize_factors(p, m->corner_frame.rotation, fx, fy, &sx, &sy);
        sx *= absf(p->scale_x); sy *= absf(p->scale_y);
        if (sx < m->config.min_scale - EPS || sx > m->config.max_scale + EPS ||
            sy < m->config.min_scale - EPS || sy > m->config.max_scale + EPS)
            return 0;
    }
    return 1;
}
static void resize_corner(GrCustomEditModel* m, float x, float y,
                           GrCustomEditModelResult* r)
{
    int i, iteration;
    float fx, fy, sx, sy, low, high, mid, tx, ty;
    GrCustomEditModelPoint v, actual_pin;
    GrCustomEditModelFrame fitted;
    GrCustomEditModelItem p;
    if (m->cursor_bounds_enabled) {
        v.x = x; v.y = y; v = cursor_limit(m, v);
        x = v.x; y = v.y;
    }
    v = rotate(x - m->pin.x, y - m->pin.y, -m->corner_frame.rotation);
    fx = maxf(0.001f, v.x * (m->corner == 0 || m->corner == 3 ? -1 : 1)
              / m->corner_frame.width);
    fy = maxf(0.001f, v.y * (m->corner < 2 ? 1 : -1)
              / m->corner_frame.height);
    if (selection_count(&m->stage) == 1) {
        p = m->corner_start.items[m->stage.primary];
        fx = clampf(fx, m->config.min_scale / absf(p.scale_x),
                     m->config.max_scale / absf(p.scale_x));
        fy = clampf(fy, m->config.min_scale / absf(p.scale_y),
                     m->config.max_scale / absf(p.scale_y));
    } else if (!resize_allowed(m, fx, fy)) {
        low = 0; high = 1;
        for (iteration = 0; iteration < 30; ++iteration) {
            mid = (low + high) * 0.5f;
            if (resize_allowed(m, 1 + (fx - 1) * mid, 1 + (fy - 1) * mid))
                low = mid;
            else high = mid;
        }
        fx = 1 + (fx - 1) * low; fy = 1 + (fy - 1) * low;
    }
    begin(m);
    for (i = 0; i < m->stage.count; ++i) if (m->stage.selected[i]) {
        p = m->corner_start.items[i];
        v = rotate(p.x - m->pin.x, p.y - m->pin.y, -m->corner_frame.rotation);
        v = rotate(v.x * fx, v.y * fy, m->corner_frame.rotation);
        resize_factors(&p, m->corner_frame.rotation, fx, fy, &sx, &sy);
        m->stage.items[i].x = m->pin.x + v.x;
        m->stage.items[i].y = m->pin.y + v.y;
        m->stage.items[i].scale_x = p.scale_x * sx;
        m->stage.items[i].scale_y = p.scale_y * sy;
    }
    /* Anisotropic stretching of differently angled rectangles cannot represent
     * shear. Project each local axis, then fit and pin the actual rectangles. */
    selection_frame(&m->stage, m->corner_frame.rotation, &fitted);
    grCustomEditModelFrameCorner(&fitted, (m->corner + 2) % 4, &actual_pin);
    tx = m->pin.x - actual_pin.x; ty = m->pin.y - actual_pin.y;
    for (i = 0; i < m->stage.count; ++i) if (m->stage.selected[i]) {
        m->stage.items[i].x += tx; m->stage.items[i].y += ty;
        if (!valid_item(&m->stage.items[i], &m->config)) {
            m->stage = m->work;
            error(r, GRCEM_OUT_OF_RANGE);
            grCustomEditModelSelectionFrame(m, &m->frame);
            grCustomEditModelFrameCorner(&m->frame, m->corner, &m->cursor);
            return;
        }
    }
    fitted.x += tx; fitted.y += ty;
    m->frame = fitted;
    grCustomEditModelFrameCorner(&m->frame, m->corner, &m->cursor);
}
static void orbit(GrCustomEditModel* m, float degrees,
                   GrCustomEditModelResult* r)
{
    if (rotate_selection(m, degrees, m->pin, 0, r)) {
        grCustomEditModelSelectionFrame(m, &m->frame);
        m->corner_frame = m->frame;
        m->corner_start = m->stage;
        grCustomEditModelFrameCorner(&m->frame, m->corner, &m->cursor);
    }
}
static void move_cursor(GrCustomEditModel* m, float dx, float dy,
                         GrCustomEditModelResult* r)
{
    float x, y, radius, tangent, angle, raw, snapped;
    GrCustomEditModelPoint v;
    if (dx == 0.0f && dy == 0.0f) return;
    v.x = m->cursor.x + dx; v.y = m->cursor.y + dy;
    v = cursor_limit(m, v);
    dx = v.x - m->cursor.x; dy = v.y - m->cursor.y;
    if (dx == 0.0f && dy == 0.0f) return;
    if (m->hold == GRCEM_HOLD_BODY) {
        translate(m, dx, dy, 0, 1, r);
    } else if (m->hold == GRCEM_HOLD_ORBIT) {
        v.x = m->cursor.x - m->pin.x; v.y = m->cursor.y - m->pin.y;
        radius = (float) sqrt(v.x * v.x + v.y * v.y);
        if (radius < EPS) return;
        tangent = (-v.y * dx + v.x * dy) / radius;
        angle = (float) (atan2(tangent, radius) * 180.0 / PI);
        if (snap_allowed(m)) {
            raw = m->stage.items[m->stage.primary].rotation +
                m->snap_angle_offset + angle;
            snapped = snap_rotation(m, raw);
            m->snap_angle_offset = raw - snapped;
            angle = snapped - m->stage.items[m->stage.primary].rotation;
        }
        orbit(m, angle, r);
    } else if (m->mode == GRCEM_ROUTE && m->stage.primary >= 0 &&
               m->stage.primary < m->stage.count) {
        const GrCustomEditModelItem* item = &m->stage.items[m->stage.primary];
        m->cursor.x = clampf(m->cursor.x + dx, item->x - GR_CUSTOM_EDIT_MOTION_LIMIT,
            item->x + GR_CUSTOM_EDIT_MOTION_LIMIT);
        m->cursor.y = clampf(m->cursor.y + dy, item->y - GR_CUSTOM_EDIT_MOTION_LIMIT,
            item->y + GR_CUSTOM_EDIT_MOTION_LIMIT);
    } else {
        x = m->cursor.x + dx;
        y = m->cursor.y + dy;
        if (m->hold == GRCEM_HOLD_CORNER) resize_corner(m, x, y, r);
        else { m->cursor.x = x; m->cursor.y = y; }
    }
}
static void begin_selection(GrCustomEditModel* m, float units,
                             GrCustomEditModelResult* r)
{
    GrCustomEditModelPoint p;
    GrCustomEditModelFrame f;
    int corner = -1, i, hit;
    float distance, closest = 13.0f * units;
    commit(m, r);
    reset_transient(m);
    if (grCustomEditModelSelectionFrame(m, &f)) {
        for (i = 0; i < 4; ++i) {
            grCustomEditModelFrameCorner(&f, i, &p);
            distance = (float) sqrt((p.x - m->cursor.x) * (p.x - m->cursor.x) +
                                    (p.y - m->cursor.y) * (p.y - m->cursor.y));
            if (distance <= closest) { closest = distance; corner = i; }
        }
    }
    if (corner >= 0) {
        m->hold = GRCEM_HOLD_CORNER;
        m->corner = corner;
        m->frame = f;
        grCustomEditModelFrameCorner(&f, (corner + 2) % 4, &m->pin);
        corner_rebase(m);
    } else {
        hit = cursor_hit_test(m, units);
        if (hit < 0) {
            m->hold = GRCEM_HOLD_MARQUEE;
            m->marquee_start = m->cursor;
        } else {
            if (!m->stage.selected[hit])
                memset(m->stage.selected, 0, sizeof(m->stage.selected));
            m->stage.selected[hit] = 1;
            select_primary(m, hit);
            m->hold = GRCEM_HOLD_BODY;
        }
    }
}
static void marquee(GrCustomEditModel* m, float units)
{
    float left, right, top, bottom, l, r, b, t;
    GrCustomEditModelPoint corners[4];
    int i, j, first = -1;
    left = minf(m->marquee_start.x, m->cursor.x);
    right = maxf(m->marquee_start.x, m->cursor.x);
    bottom = minf(m->marquee_start.y, m->cursor.y);
    top = maxf(m->marquee_start.y, m->cursor.y);
    memset(m->stage.selected, 0, sizeof(m->stage.selected));
    if ((right - left) * (right - left) + (top - bottom) * (top - bottom)
        >= 16.0f * units * units) {
        for (i = 0; i < m->stage.count; ++i) {
            if (!visible(&m->stage.items[i])) continue;
            item_corners(&m->stage.items[i], corners);
            l = r = corners[0].x; b = t = corners[0].y;
            for (j = 1; j < 4; ++j) {
                l = minf(l, corners[j].x); r = maxf(r, corners[j].x);
                b = minf(b, corners[j].y); t = maxf(t, corners[j].y);
            }
            if (r >= left && l <= right && t >= bottom && b <= top) {
                m->stage.selected[i] = 1;
                if (first < 0) first = i;
            }
        }
    }
    select_primary(m, first);
}

static int room_for(const GrCustomEditModel* m, int count,
                     GrCustomEditModelResult* r)
{
    int i, clones = 0, authored = 0;
    for (i = 0; i < m->stage.count; ++i) {
        if (!alive(&m->stage.items[i])) continue;
        ++authored;
        if (m->stage.items[i].flags & GRCEM_CLONE) ++clones;
    }
    if (count < 1 || clones + count > m->config.clone_limit ||
        authored + count > m->config.visible_limit ||
        m->stage.count + count > GRCEM_MAX_ITEMS ||
        m->next_id > INT_MAX - count) {
        error(r, GRCEM_CAPACITY); return 0;
    }
    return 1;
}
static void duplicate(GrCustomEditModel* m, int mirror,
                       GrCustomEditModelResult* r)
{
    int indices[GRCEM_MAX_CLONES], i, j, n = 0, start, primary, owner = -1;
    float dx = 5.0f, dy = 5.0f;
    unsigned int left, right;
    GrCustomEditModelItem p;
    n = selection_count(&m->stage);
    if (!n) { error(r, GRCEM_NO_SELECTION); return; }
    if (!room_for(m, n, r)) return;
    if (mirror) {
        for (i = 0; i < m->stage.count; ++i)
            if (m->stage.selected[i] && (m->stage.items[i].flags & GRCEM_IS_BASE)) {
                error(r, GRCEM_MIRROR_BASE); return;
            }
        owner = selection_base(m, r);
        if (owner < 0) return;
    }
    n = 0;
    for (i = 0; i < m->stage.count; ++i) if (m->stage.selected[i]) {
        indices[n++] = i;
        p = m->stage.items[i];
        dx = minf(dx, m->config.world.right - p.x);
        dy = minf(dy, m->config.world.top - p.y);
        if (mirror) {
            p.x = 2.0f * m->stage.items[owner].x - p.x;
            if (p.x < m->config.world.left || p.x > m->config.world.right) {
                error(r, GRCEM_OUT_OF_RANGE); return;
            }
            if (absf(p.x - m->stage.items[i].x) < EPS) {
                error(r, GRCEM_MIRROR_AXIS); return;
            }
        }
    }
    commit(m, r);
    reset_transient(m);
    begin(m);
    primary = m->stage.primary;
    start = m->stage.count;
    memset(m->stage.selected, 0, sizeof(m->stage.selected));
    for (i = 0; i < n; ++i) {
        p = m->stage.items[indices[i]];
        p.id = m->next_id++;
        p.flags = (p.flags | GRCEM_CLONE | GRCEM_PRESENT) & ~(GRCEM_DELETED | GRCEM_HIDDEN);
        if (mirror) {
            p.x = 2.0f * m->stage.items[owner].x - p.x;
            p.rotation = -p.rotation;
            p.scale_x = -p.scale_x;
            p.owner_base = m->stage.items[owner].id;
            left = p.surface_values & GRCEM_LEFT_LEDGE;
            right = p.surface_values & GRCEM_RIGHT_LEDGE;
            p.surface_values &= ~(GRCEM_LEFT_LEDGE | GRCEM_RIGHT_LEDGE);
            if (left) p.surface_values |= GRCEM_RIGHT_LEDGE;
            if (right) p.surface_values |= GRCEM_LEFT_LEDGE;
            left = p.surface_overrides & GRCEM_LEFT_LEDGE;
            right = p.surface_overrides & GRCEM_RIGHT_LEDGE;
            p.surface_overrides &= ~(GRCEM_LEFT_LEDGE | GRCEM_RIGHT_LEDGE);
            if (left) p.surface_overrides |= GRCEM_RIGHT_LEDGE;
            if (right) p.surface_overrides |= GRCEM_LEFT_LEDGE;
        } else {
            p.x += dx; p.y += dy;
            if (p.flags & GRCEM_IS_BASE) p.owner_base = p.id;
            else for (j = 0; j < n; ++j)
                if (m->stage.items[indices[j]].id == p.owner_base) {
                    p.owner_base = m->next_id - i - 1 + j;
                    break;
                }
        }
        m->stage.items[start + i] = p;
        m->stage.selected[start + i] = 1;
        if (indices[i] == primary) m->stage.primary = start + i;
        r->created[i] = start + i;
    }
    m->stage.count += n;
    r->created_count = n;
    select_primary(m, m->stage.primary);
    m->cursor.x = m->stage.items[m->stage.primary].x;
    m->cursor.y = m->stage.items[m->stage.primary].y;
    commit(m, r);
    r->events |= GRCEM_EVENT_DUPLICATE;
}
static void delete_selection(GrCustomEditModel* m, GrCustomEditModelResult* r)
{
    int i, b, remaining = 0;
    if (!selection_count(&m->stage)) { error(r, GRCEM_NO_SELECTION); return; }
    for (i = 0; i < m->stage.count; ++i)
        if (alive(&m->stage.items[i]) && !m->stage.selected[i]) ++remaining;
    if (!remaining) { error(r, GRCEM_LAST_ITEM); return; }
    commit(m, r);
    reset_transient(m);
    begin(m);
    for (i = 0; i < m->stage.count; ++i)
        if (m->stage.selected[i]) m->stage.items[i].flags |= GRCEM_DELETED;
    /* Do not silently assign an unrelated owner when deleting a base. */
    for (i = 0; i < m->stage.count; ++i) {
        if (!alive(&m->stage.items[i]) || (m->stage.items[i].flags & GRCEM_IS_BASE)) continue;
        b = base_index(&m->stage, m->stage.items[i].owner_base);
        if (b < 0) m->stage.items[i].owner_base = GRCEM_NONE;
    }
    if (base_index(&m->stage, m->stage.active_base) < 0)
        m->stage.active_base = GRCEM_NONE;
    /* A removed clone lives in history snapshots, not in the active stage.
     * Keeping tombstones here would eventually exhaust the item array even
     * though the engine has released every deleted visual/collision slot. */
    for (i = m->stage.count - 1; i >= 0; --i) {
        if ((m->stage.items[i].flags & (GRCEM_CLONE | GRCEM_DELETED)) !=
            (GRCEM_CLONE | GRCEM_DELETED)) continue;
        memmove(&m->stage.items[i], &m->stage.items[i + 1],
            (m->stage.count - i - 1) * sizeof(m->stage.items[0]));
        --m->stage.count;
        memset(&m->stage.items[m->stage.count], 0, sizeof(m->stage.items[0]));
    }
    memset(m->stage.selected, 0, sizeof(m->stage.selected));
    m->stage.primary = GRCEM_NONE;
    commit(m, r);
    r->events |= GRCEM_EVENT_DELETE;
}
GrCustomEditModelError grCustomEditModelSetCatalog(GrCustomEditModel* m,
    const GrCustomEditModelCatalogEntry* entries, int count)
{
    int i;
    if (!m || count < 0 || count > GRCEM_MAX_CATALOG || (count && !entries))
        return GRCEM_BAD_ARGUMENT;
    for (i = 0; i < count; ++i)
        if (!valid_item(&entries[i].item, &m->config) || entries[i].item.shape_ref || entries[i].item.collision_ref ||
            entries[i].category < 3 || entries[i].category > 6)
            return GRCEM_BAD_ITEM;
    m->catalog = entries;
    m->catalog_count = count;
    m->catalog_category = 4;
    m->catalog_all = m->catalog_index = m->recent_count = 0;
    m->draft_definition = GRCEM_NONE;
    memset(m->favorites, 0, sizeof(m->favorites));
    if (m->mode == GRCEM_DRAFT) m->mode = GRCEM_CATALOG;
    return grCustomEditModelLoadFavorites(m, m->favorite_keys, m->favorite_count);
}
GrCustomEditModelError grCustomEditModelLoadFavorites(GrCustomEditModel* m,
    const unsigned int* keys, int count)
{
    unsigned int unique[GRCEM_MAX_CATALOG];
    int i, j, n = 0;
    if (!m || count < 0 || count > GRCEM_MAX_CATALOG || (count && !keys))
        return GRCEM_BAD_ARGUMENT;
    for (i = 0; i < count; i++) {
        if (!keys[i]) return GRCEM_BAD_ARGUMENT;
        for (j = 0; j < n && unique[j] != keys[i]; j++) {}
        if (j == n) unique[n++] = keys[i];
    }
    memset(m->favorite_keys, 0, sizeof(m->favorite_keys));
    if (n) memcpy(m->favorite_keys, unique, n * sizeof(unique[0]));
    m->favorite_count = n;
    memset(m->favorites, 0, sizeof(m->favorites));
    for (i = 0; i < m->catalog_count; i++)
        for (j = 0; j < n; j++)
            if (m->catalog[i].favorite_key == unique[j]) m->favorites[i] = 1;
    return GRCEM_OK;
}
int grCustomEditModelFavoriteKeys(const GrCustomEditModel* m,
    unsigned int* keys, int capacity)
{
    int i;
    if (!m || capacity < 0 || (capacity && !keys)) return 0;
    for (i = 0; i < m->favorite_count && i < capacity; i++)
        keys[i] = m->favorite_keys[i];
    return m->favorite_count;
}
static int catalog_category_matches(const GrCustomEditModel* m, int i)
{
    return m->catalog_category == 0 ||
        (m->catalog_category == 2 && m->favorites[i]) ||
        (m->catalog_category == 3 && m->catalog[i].category == 3) ||
        (m->catalog_category >= 4 && m->catalog_category == m->catalog[i].category);
}
int grCustomEditModelCatalogIndices(const GrCustomEditModel* m,
                                    int* indices, int capacity)
{
    int i, j, n = 0, include;
    if (!m || capacity < 0 || (capacity && !indices)) return 0;
    if (m->catalog_category == 1) {
        for (i = 0; i < m->recent_count; ++i) {
            if (n < capacity) indices[n] = m->recent[i];
            ++n;
        }
        return n;
    }
    for (i = 0; i < m->catalog_count; ++i) {
        include = catalog_category_matches(m, i);
        if (include && !m->catalog_all && m->catalog_category != 2) {
            include = m->catalog[i].common || m->favorites[i];
            if (include && !m->favorites[i] && m->catalog[i].family_key) {
                for (j = 0; j < i; j++)
                    if (catalog_category_matches(m, j) && m->catalog[j].common &&
                        m->catalog[j].family_key == m->catalog[i].family_key) {
                        include = 0; break;
                    }
            }
        }
        if (include) {
            if (n < capacity) indices[n] = i;
            ++n;
        }
    }
    return n;
}
static int catalog_current(GrCustomEditModel* m)
{
    int indices[GRCEM_MAX_CATALOG], n;
    n = grCustomEditModelCatalogIndices(m, indices, GRCEM_MAX_CATALOG);
    if (!n) { m->catalog_index = 0; return -1; }
    if (m->catalog_index >= n) m->catalog_index = n - 1;
    if (m->catalog_index < 0) m->catalog_index = 0;
    return indices[m->catalog_index];
}
static void catalog_favorite(GrCustomEditModel* m, int index,
    GrCustomEditModelResult* r)
{
    unsigned int key = m->catalog[index].favorite_key;
    int i, found = -1;
    if (!key) {
        m->favorites[index] = !m->favorites[index];
    } else {
        for (i = 0; i < m->favorite_count; i++)
            if (m->favorite_keys[i] == key) found = i;
        if (found >= 0) {
            for (i = found; i + 1 < m->favorite_count; i++)
                m->favorite_keys[i] = m->favorite_keys[i + 1];
            m->favorite_keys[--m->favorite_count] = 0;
        } else {
            if (m->favorite_count == GRCEM_MAX_CATALOG) {
                error(r, GRCEM_CAPACITY); return;
            }
            m->favorite_keys[m->favorite_count++] = key;
        }
        for (i = 0; i < m->catalog_count; i++)
            if (m->catalog[i].favorite_key == key) m->favorites[i] = found < 0;
    }
    r->events |= GRCEM_EVENT_FAVORITES | GRCEM_EVENT_VIEW;
}
static void change_mode(GrCustomEditModel* m, GrCustomEditModelMode mode,
                         GrCustomEditModelResult* r)
{
    commit(m, r);
    reset_transient(m);
    m->mode = mode;
    if (mode != GRCEM_SHAPE) { m->shape_surface_mode = 0; m->shape_segment = GRCEM_NONE; }
    r->events |= GRCEM_EVENT_VIEW;
}
static void draft_begin(GrCustomEditModel* m, GrCustomEditModelResult* r)
{
    int i = catalog_current(m), b;
    if (i < 0 || !m->catalog[i].available) { error(r, GRCEM_UNSUPPORTED); return; }
    if (!room_for(m, 1, r)) return;
    m->draft = m->catalog[i].item;
    m->draft.x = m->cursor.x; m->draft.y = m->cursor.y;
    m->draft.rotation = 0.0f;
    m->draft.flags = (m->draft.flags | GRCEM_PRESENT | GRCEM_CLONE)
        & ~(GRCEM_DELETED | GRCEM_HIDDEN);
    b = reference_base(&m->stage,
        m->stage.primary >= 0 ? &m->stage.items[m->stage.primary] : NULL);
    m->draft.owner_base = b >= 0 ? m->stage.items[b].id : GRCEM_NONE;
    m->draft_definition = i;
    change_mode(m, GRCEM_DRAFT, r);
}
static void draft_place(GrCustomEditModel* m, GrCustomEditModelResult* r)
{
    int i, j, at;
    if (!room_for(m, 1, r)) return;
    if (!valid_item(&m->draft, &m->config)) { error(r, GRCEM_BAD_ITEM); return; }
    commit(m, r);
    begin(m);
    at = m->stage.count++;
    m->stage.items[at] = m->draft;
    m->stage.items[at].id = m->next_id++;
    if (m->draft.flags & GRCEM_IS_BASE)
        m->stage.items[at].owner_base = m->stage.items[at].id;
    memset(m->stage.selected, 0, sizeof(m->stage.selected));
    m->stage.selected[at] = 1;
    select_primary(m, at);
    m->cursor.x = m->draft.x; m->cursor.y = m->draft.y;
    j = 0;
    for (i = 0; i < m->recent_count; ++i)
        if (m->recent[i] != m->draft_definition) m->recent[j++] = m->recent[i];
    if (j == GRCEM_RECENT) --j;
    for (i = j; i > 0; --i) m->recent[i] = m->recent[i - 1];
    m->recent[0] = m->draft_definition;
    m->recent_count = j + 1;
    r->created[0] = at; r->created_count = 1;
    r->events |= GRCEM_EVENT_ADD;
    change_mode(m, GRCEM_CANVAS, r);
}
static float next_boundary(float value, int direction, float step)
{
    double units;
    long integral;
    if (!direction) return value;
    units = value / step + (direction > 0 ? 0.000001 : -0.000001);
    integral = (long) units;
    if (direction > 0 && integral > units) --integral;
    if (direction < 0 && integral < units) ++integral;
    return (float) ((integral + direction) * step);
}
static float c_axis(float value)
{
    if (absf(value) <= 0.22f) return 0.0f;
    return signf(value) * (absf(value) - 0.22f) / 0.78f;
}
static int repeat(GrCustomEditModelRepeat* rep, int x, int y, int mode,
                   float dt)
{
    int pulses = 0;
    if (!x && !y) { memset(rep, 0, sizeof(*rep)); return 0; }
    if (!rep->applications || rep->x != x || rep->y != y || rep->mode != mode) {
        rep->x = x; rep->y = y; rep->mode = mode;
        rep->elapsed = 0.0f; rep->next = 0.15f;
        ++rep->applications;
        return 1;
    }
    rep->elapsed += dt;
    while (rep->elapsed + EPS >= rep->next && pulses < 32) {
        ++pulses; ++rep->applications; rep->next += 0.055f;
    }
    return pulses;
}
static void c_begin(GrCustomEditModel* m)
{
    int i;
    GrCustomEditModelFrame f;
    m->c_active = 1; m->c_fixed_seen = 0; m->c_mode = 0;
    m->snap_angle_offset = 0;
    snap_begin_rotation(m);
    m->c_elapsed = m->c_next = 0.0f; m->c_direction = 0;
    memset(m->c_delta, 0, sizeof(m->c_delta));
    for (i = 0; i < m->stage.count; ++i)
        m->c_start_rotation[i] = m->stage.items[i].rotation;
    m->draft_c_start = m->draft.rotation;
    if (m->mode != GRCEM_DRAFT && m->stage.primary >= 0) {
        selection_frame(&m->stage, 0.0f, &f);
        m->pivot.x = f.x; m->pivot.y = f.y;
        if (selection_count(&m->stage) == 1) {
            m->pivot.x = m->stage.items[m->stage.primary].x;
            m->pivot.y = m->stage.items[m->stage.primary].y;
        }
    }
}
static void c_restore(GrCustomEditModel* m)
{
    int i;
    for (i = 0; i < m->stage.count; ++i) if (m->stage.selected[i]) {
        m->stage.items[i].x -= m->c_delta[i].x;
        m->stage.items[i].y -= m->c_delta[i].y;
        m->stage.items[i].rotation = m->c_start_rotation[i];
    }
    memset(m->c_delta, 0, sizeof(m->c_delta));
    m->draft.rotation = m->draft_c_start;
}
static void c_rotate(GrCustomEditModel* m, float horizontal, int mod,
                      float dt, GrCustomEditModelResult* r)
{
    int pulses = 1, direction, i;
    float current, angle, step, raw, snapped;
    if (!horizontal || (m->mode != GRCEM_DRAFT && m->stage.primary < 0)) return;
    if (!m->c_active) c_begin(m);
    direction = signf(horizontal);
    if (mod) {
        m->snap_angle_offset = 0; m->snap_flags = m->snap_label = 0;
        if (!m->c_fixed_seen) {
            c_restore(m);
            m->c_fixed_seen = 1;
        }
        if (m->c_mode != mod || m->c_direction != direction) {
            m->c_mode = mod; m->c_direction = direction;
            m->c_elapsed = 0.0f; m->c_next = 0.15f;
        } else {
            pulses = 0;
            m->c_elapsed += dt;
            while (m->c_elapsed + EPS >= m->c_next && pulses < 32) {
                ++pulses; m->c_next += 0.055f;
            }
        }
    } else if (m->c_fixed_seen) return;
    for (i = 0; i < pulses; ++i) {
        current = m->mode == GRCEM_DRAFT ? m->draft.rotation :
            m->stage.items[m->stage.primary].rotation;
        step = mod < 0 ? 1.0f : 15.0f;
        angle = mod ? next_boundary(current, direction, step) - current :
            horizontal * (5.0f / 0.055f) * minf(dt, 0.032f);
        if (!mod && snap_allowed(m)) {
            raw = current + m->snap_angle_offset + angle;
            snapped = snap_rotation(m, raw);
            m->snap_angle_offset = raw - snapped;
            angle = snapped - current;
        }
        if (m->mode == GRCEM_DRAFT) m->draft.rotation += angle;
        else rotate_selection(m, angle, m->pivot, 1, r);
    }
}
static void level(GrCustomEditModel* m, GrCustomEditModelResult* r)
{
    GrCustomEditModelFrame f;
    GrCustomEditModelPoint p;
    float angle;
    int corner = m->hold == GRCEM_HOLD_CORNER || m->hold == GRCEM_HOLD_ORBIT;
    if (m->mode == GRCEM_DRAFT) { m->draft.rotation = 0.0f; m->c_active = 0; return; }
    if (m->stage.primary < 0) { error(r, GRCEM_NO_SELECTION); return; }
    angle = -m->stage.items[m->stage.primary].rotation;
    selection_frame(&m->stage, 0.0f, &f);
    p.x = f.x; p.y = f.y;
    if (corner) p = m->pin;
    if (!corner) commit(m, r);
    rotate_selection(m, angle, p, 0, r);
    m->c_active = 0;
    if (corner) corner_rebase(m); else commit(m, r);
}
static void align(GrCustomEditModel* m, int kind, GrCustomEditModelResult* r)
{
    int b;
    float target = 0.0f;
    GrCustomEditModelPoint p;
    int held = m->hold == GRCEM_HOLD_BODY;
    if (kind == 1) target = (m->stage.blast.left + m->stage.blast.right) * 0.5f;
    if (kind == 2) {
        b = m->mode == GRCEM_DRAFT ? reference_base(&m->stage, &m->draft) :
            selection_base(m, r);
        if (b < 0) { error(r, GRCEM_NO_OWNER); return; }
        target = m->stage.items[b].x;
    }
    if (m->mode == GRCEM_DRAFT) {
        if (target < m->config.world.left || target > m->config.world.right)
            error(r, GRCEM_OUT_OF_RANGE);
        else m->draft.x = target;
        return;
    }
    if (m->stage.primary < 0) { error(r, GRCEM_NO_SELECTION); return; }
    p = anchor(m);
    if (m->hold == GRCEM_HOLD_NONE) commit(m, r);
    b = translate(m, target - p.x, 0.0f, 1, held, r);
    if (b && (m->hold == GRCEM_HOLD_CORNER || m->hold == GRCEM_HOLD_ORBIT)) {
        m->pin.x += target - p.x;
        corner_rebase(m);
    }
    if (m->hold == GRCEM_HOLD_NONE) commit(m, r);
}
const GrCustomEditModelItem* grCustomEditModelPropertiesItem(
    const GrCustomEditModel* m)
{
    if (!m || m->mode != GRCEM_PROPERTIES) return NULL;
    if (m->property_return_mode == GRCEM_DRAFT) return &m->draft;
    if (m->stage.primary < 0 || m->stage.primary >= m->stage.count ||
        !visible(&m->stage.items[m->stage.primary])) return NULL;
    return &m->stage.items[m->stage.primary];
}
unsigned int grCustomEditModelPropertyAt(const GrCustomEditModel* m, int row)
{
    static const unsigned int order[6] = {
        GRCEM_MATERIAL, GRCEM_TRACTION, GRCEM_DROP_THROUGH,
        GRCEM_TECHABLE, GRCEM_LEFT_LEDGE, GRCEM_RIGHT_LEDGE
    };
    const GrCustomEditModelItem* p = grCustomEditModelPropertiesItem(m);
    int i;
    if (!p || row < 0 || !(p->flags & GRCEM_SURFACE) ||
        (p->flags & GRCEM_DECORATIVE)) return 0;
    for (i = 0; i < 6; ++i) {
        if (!(p->surface_mask & order[i]) ||
            (order[i] == GRCEM_MATERIAL && m->config.material_count <= 1))
            continue;
        if (!row--) return order[i];
    }
    return 0;
}
int grCustomEditModelPropertyCount(const GrCustomEditModel* m)
{
    int count = 0;
    while (grCustomEditModelPropertyAt(m, count)) ++count;
    return count;
}
static void properties_begin(GrCustomEditModel* m, GrCustomEditModelResult* r)
{
    GrCustomEditModelMode origin = m->mode;
    if (origin != GRCEM_DRAFT &&
        (m->stage.primary < 0 || m->stage.primary >= m->stage.count ||
         !visible(&m->stage.items[m->stage.primary]))) {
        error(r, GRCEM_NO_SELECTION); return;
    }
    change_mode(m, GRCEM_PROPERTIES, r);
    m->property_return_mode = origin;
    m->property_index = 0;
    m->b_pending = m->b_consumed = 0;
    m->help_open = grCustomHelpUpdate(&m->help, 1, 0, 1);
}
static void properties_change(GrCustomEditModel* m, unsigned int property,
    int direction, int steps, GrCustomEditModelResult* r)
{
    static const float traction[12] = {
        0.05f, 0.10f, 0.20f, 0.35f, 0.50f, 0.70f,
        0.90f, 1.00f, 1.15f, 1.30f, 1.50f, 1.75f
    };
    const GrCustomEditModelItem* current = grCustomEditModelPropertiesItem(m);
    GrCustomEditModelItem next, *target;
    int i, nearest = 0, draft = m->property_return_mode == GRCEM_DRAFT;
    float distance = FLT_MAX;
    if (!current || !property || steps <= 0) return;
    next = *current;
    if (property == GRCEM_MATERIAL) {
        next.material = (next.material + (direction < 0 ? -steps : steps) +
            steps * m->config.material_count) % m->config.material_count;
    } else if (property == GRCEM_TRACTION) {
        for (i = 0; i < 12; ++i)
            if (absf(next.traction - traction[i]) < distance) {
                nearest = i; distance = absf(next.traction - traction[i]);
            }
        nearest += direction < 0 ? -steps : steps;
        if (nearest < 0) nearest = 0;
        if (nearest > 11) nearest = 11;
        next.traction = traction[nearest];
    } else if (!direction) next.surface_values ^= property;
    else if (direction < 0) next.surface_values &= ~property;
    else next.surface_values |= property;
    /* Re-selecting the current value or reaching a traction boundary is a
     * no-op, including keeping a native/default property native. */
    if (item_equal(&next, current)) return;
    next.surface_overrides |= property;
    if (property == GRCEM_MATERIAL && next.material == 0)
        next.surface_overrides &= ~GRCEM_MATERIAL;
    if (!draft) begin(m);
    target = draft ? &m->draft : &m->stage.items[m->stage.primary];
    *target = next;
    if (!draft) commit(m, r);
    r->events |= GRCEM_EVENT_VIEW;
}
static void properties_input(GrCustomEditModel* m,
    const GrCustomEditModelInput* in, unsigned int pressed,
    GrCustomEditModelResult* r)
{
    unsigned int held = in->held, property;
    int x, y, pulses, count, help_before = m->help_open;
    m->help_open = grCustomHelpUpdate(&m->help, held & GRCEM_Z, in->dt, 0);
    m->velocity.x = m->velocity.y = 0;
    if (help_before && !m->help_open) return;
    if (m->help_open) {
        if (pressed & GRCEM_START) {
            m->help_open = grCustomHelpUpdate(&m->help, held & GRCEM_Z, 0, 1);
            change_mode(m, GRCEM_CANVAS, r);
        } else if (pressed & GRCEM_B) {
            m->help_open = grCustomHelpUpdate(&m->help, held & GRCEM_Z, 0, 1);
            m->b_pending = 0; m->b_consumed = 1;
        }
        return;
    }
    if (pressed & (GRCEM_B | GRCEM_START)) {
        m->help_open = grCustomHelpUpdate(&m->help, held & GRCEM_Z, 0, 1);
        change_mode(m, pressed & GRCEM_START ? GRCEM_CANVAS :
                    m->property_return_mode, r);
        m->b_pending = 0;
        m->b_consumed = !!(held & GRCEM_B);
        return;
    }
    /* The opening chord must release before its A can change a value. */
    if (held & GRCEM_Z) return;
    count = grCustomEditModelPropertyCount(m);
    if (!count) return;
    if (m->property_index < 0 || m->property_index >= count) m->property_index = 0;
    x = !!(held & GRCEM_RIGHT) - !!(held & GRCEM_LEFT);
    y = !!(held & GRCEM_UP) - !!(held & GRCEM_DOWN);
    if (!(held & DPAD)) {
        x = absf(in->stick_x) >= (m->navigation.x ? 0.34f : 0.52f) ? signf(in->stick_x) : 0;
        y = absf(in->stick_y) >= (m->navigation.y ? 0.34f : 0.52f) ? signf(in->stick_y) : 0;
    }
    if (y) x = 0; /* A diagonal selects a row without also editing it. */
    pulses = repeat(&m->navigation, x, y, 0, in->dt);
    if (y && pulses) {
        m->property_index = (m->property_index - y * pulses + count * pulses) % count;
        r->events |= GRCEM_EVENT_VIEW;
        return;
    }
    property = grCustomEditModelPropertyAt(m, m->property_index);
    if (pressed & GRCEM_A) properties_change(m, property, 0, 1, r);
    else if (x && pulses) properties_change(m, property, x, pulses, r);
}

static void dpad_rollback(GrCustomEditModel* m)
{
    if (!m->dpad.applications) return;
    if (m->mode == GRCEM_CATALOG) {
        m->catalog_index = m->dpad_catalog_index;
    } else if (m->dpad.applications == 1) {
        if (m->mode == GRCEM_DRAFT && item_equal(&m->draft, &m->dpad_end.items[0])) {
            m->draft = m->dpad_draft;
        } else if (m->mode == GRCEM_CANVAS && stage_equal(&m->stage, &m->dpad_end)) {
            m->stage = m->dpad_start;
            m->cursor = m->dpad_cursor;
            m->frame = m->dpad_frame;
            if (m->hold == GRCEM_HOLD_CORNER || m->hold == GRCEM_HOLD_ORBIT) {
                m->corner_start = m->stage;
                m->corner_frame = m->frame;
            }
        }
    }
}
static void dpad_capture(GrCustomEditModel* m)
{
    m->dpad_start = m->stage;
    m->dpad_cursor = m->cursor;
    m->dpad_draft = m->draft;
    m->dpad_frame = m->frame;
    m->dpad_catalog_index = m->catalog_index;
}
static void dpad_input(GrCustomEditModel* m, int x, int y, int mod,
                        float dt, GrCustomEditModelResult* r)
{
    int i, pulses, mode, old_applications;
    GrCustomEditModelPoint p;
    float dx, dy, step;
    snap_clear(m); /* Explicit steps are exact, even next to a magnet. */
    mode = mod;
    if (m->hold == GRCEM_HOLD_ORBIT) mode += 4;
    if (!m->dpad.applications || m->dpad.x != x || m->dpad.y != y) {
        memset(&m->dpad, 0, sizeof(m->dpad));
        dpad_capture(m);
    } else if (m->dpad.mode != mode && mod) {
        old_applications = m->dpad.applications;
        dpad_rollback(m);
        if (old_applications == 1) memset(&m->dpad, 0, sizeof(m->dpad));
        dpad_capture(m);
    }
    pulses = repeat(&m->dpad, x, y, mode, dt);
    for (i = 0; i < pulses; ++i) {
        if (m->mode == GRCEM_CATALOG) {
            m->catalog_index += x - y * 6;
            catalog_current(m);
            continue;
        }
        if (m->hold == GRCEM_HOLD_ORBIT) {
            step = mod < 0 ? 1.0f : mod > 0 ? 15.0f : 5.0f;
            if (x) orbit(m, x * step, r);
            continue;
        }
        if (m->mode == GRCEM_DRAFT) { p.x = m->draft.x; p.y = m->draft.y; }
        else if (m->hold == GRCEM_HOLD_CORNER) p = m->cursor;
        else if (m->hold == GRCEM_HOLD_BODY) p = anchor(m);
        else continue;
        step = mod < 0 ? 0.25f : 1.0f;
        dx = mod > 0 ? next_boundary(p.x, x, 5.0f) - p.x : x * step;
        dy = mod > 0 ? next_boundary(p.y, y, 5.0f) - p.y : y * step;
        if (m->mode == GRCEM_DRAFT) {
            if (p.x + dx < m->config.world.left || p.x + dx > m->config.world.right ||
                p.y + dy < m->config.world.bottom || p.y + dy > m->config.world.top) {
                error(r, GRCEM_OUT_OF_RANGE); continue;
            }
            m->draft.x += dx; m->draft.y += dy;
        } else if (m->hold == GRCEM_HOLD_BODY) {
            translate(m, dx, dy, 1, 1, r);
        } else if (m->hold == GRCEM_HOLD_CORNER) {
            resize_corner(m, p.x + dx, p.y + dy, r);
        }
    }
    m->dpad_end = m->stage;
    if (m->mode == GRCEM_DRAFT) m->dpad_end.items[0] = m->draft;
}
static float cursor_speed_curve(float x)
{
    float scale = 1.0f, term = 1.0f, sum = 1.0f, offset;
    int i;
    if (x <= 0.0f) return 0.0f;
    if (x >= 1.0f) return 1.0f;
    /* x^1.6, without Melee's powf/expf convergence loops. A valid stick
     * just outside the deadzone can make those loops overflow and hang.
     * Normalize into [0.5, 1], then use the convergent binomial series.
     * 149 shifts cover every positive IEEE single, including subnormals. */
    for (i = 0; i < 149 && x < 0.5f; ++i) {
        x *= 2.0f;
        scale *= 0.32987697769322355f; /* 2^-1.6 */
    }
    offset = x - 1.0f;
    for (i = 1; i <= 16; ++i) {
        term *= ((1.6f - (float) (i - 1)) / (float) i) * offset;
        sum += term;
    }
    return scale * sum;
}
static void smooth_cursor(GrCustomEditModel* m, const GrCustomEditModelInput* in,
                           int mod, GrCustomEditModelResult* r)
{
    float magnitude, speed, response, factor, dt, tx, ty, dx, dy, sx, sy;
    GrCustomEditModelPoint raw, snapped, target;
    const GrCustomEditModelBounds* bounds = cursor_bounds(m);
    int context;
    int manipulates = m->hold == GRCEM_HOLD_BODY || m->hold == GRCEM_HOLD_CORNER ||
        m->hold == GRCEM_HOLD_ORBIT || m->hold == GRCEM_HOLD_ROUTE ||
        m->hold == GRCEM_HOLD_SHAPE || m->mode == GRCEM_DRAFT;
    dt = minf(in->dt, 0.032f);
    magnitude = (float) sqrt(in->stick_x * in->stick_x + in->stick_y * in->stick_y);
    tx = ty = 0.0f;
    speed = mod < 0 ? 210.0f : !manipulates || !mod ? 840.0f : 1320.0f;
    if (magnitude > 0.18f) {
        factor = cursor_speed_curve(clampf((magnitude - 0.18f) / 0.82f, 0, 1));
        tx = in->stick_x / magnitude * factor * speed * in->units_per_pixel;
        ty = in->stick_y / magnitude * factor * speed * in->units_per_pixel;
    }
    response = !tx && !ty ? 0.010f :
        tx * m->velocity.x + ty * m->velocity.y < 0.0f ? 0.030f : 0.045f;
    factor = (float) (1.0 - exp(-dt / response));
    m->velocity.x += (tx - m->velocity.x) * factor;
    m->velocity.y += (ty - m->velocity.y) * factor;
    if (!tx && !ty && absf(m->velocity.x) + absf(m->velocity.y) < 0.01f)
        m->velocity.x = m->velocity.y = 0.0f;
    dx = m->velocity.x * dt; dy = m->velocity.y * dt;
    context = m->mode * 16 + m->hold + 1;
    if (context != m->snap_context) {
        snap_clear(m); m->snap_context = context;
        if (m->hold == GRCEM_HOLD_ORBIT) snap_begin_rotation(m);
    }
    if ((dx || dy) && snap_allowed(m) && !(in->held & DPAD) &&
        ((m->mode == GRCEM_DRAFT && !(in->held & GRCEM_X)) ||
         m->hold == GRCEM_HOLD_BODY)) {
        raw.x = dx + m->snap_offset.x; raw.y = dy + m->snap_offset.y;
        snapped = snap_body(m, raw);
        target.x = m->cursor.x + snapped.x; target.y = m->cursor.y + snapped.y;
        if (m->mode != GRCEM_DRAFT && !cursor_inside(m, target)) {
            snap_clear(m); snapped = raw;
        }
        m->snap_offset.x = raw.x - snapped.x; m->snap_offset.y = raw.y - snapped.y;
        dx = snapped.x; dy = snapped.y;
    } else if ((dx || dy) && snap_allowed(m) && !(in->held & DPAD) &&
               m->mode == GRCEM_SHAPE && !m->shape_surface_mode) {
        raw.x = clampf(m->cursor.x + m->snap_offset.x + dx, bounds->left, bounds->right);
        raw.y = clampf(m->cursor.y + m->snap_offset.y + dy, bounds->bottom, bounds->top);
        snapped = snap_point(m, raw);
        if (!cursor_inside(m, snapped)) { snap_clear(m); snapped = raw; }
        m->snap_offset.x = raw.x - snapped.x; m->snap_offset.y = raw.y - snapped.y;
        dx = snapped.x - m->cursor.x; dy = snapped.y - m->cursor.y;
    }
    if (m->mode == GRCEM_DRAFT) {
        if (in->held & GRCEM_X) {
            sx = absf(m->draft.scale_x) + dx / (m->draft.max_x - m->draft.min_x);
            sy = absf(m->draft.scale_y) + dy / (m->draft.max_y - m->draft.min_y);
            m->draft.scale_x = signf(m->draft.scale_x) *
                clampf(sx, m->config.min_scale, m->config.max_scale);
            m->draft.scale_y = signf(m->draft.scale_y) *
                clampf(sy, m->config.min_scale, m->config.max_scale);
        } else {
            m->draft.x = clampf(m->draft.x + dx, m->config.world.left, m->config.world.right);
            m->draft.y = clampf(m->draft.y + dy, m->config.world.bottom, m->config.world.top);
        }
    } else move_cursor(m, dx, dy, r);
    if (r->error != GRCEM_OK) snap_clear(m);
}
static void bounds_input(GrCustomEditModel* m, const GrCustomEditModelInput* in,
                          int mod, GrCustomEditModelResult* r)
{
    GrCustomEditModelBounds b = m->stage.blast;
    const GrCustomEditModelBounds* w = &m->config.world;
    float dt = minf(in->dt, 0.032f), speed, resize, dx, dy, width, height, x, y;
    float cx = c_axis(in->cstick_x), cy = c_axis(in->cstick_y);
    speed = (mod < 0 ? 1.0f : mod > 0 ? 13.0f : 5.0f) / 0.055f;
    resize = (mod < 0 ? 0.015f : mod > 0 ? 0.14f : 0.05f) * 40.0f / 0.055f;
    dx = c_axis(in->stick_x) * speed * dt;
    dy = c_axis(in->stick_y) * speed * dt;
    /* Lock the dominant resize axis for one C-stick gesture, like the browser. */
    if (cx || cy) {
        if (!m->c_active) {
            m->c_active = 1;
            m->c_direction = absf(cx) >= absf(cy) ? 1 : 2;
        }
        if (m->c_direction == 1) cy = 0; else cx = 0;
    } else m->c_active = 0;
    if (!dx && !dy && !cx && !cy) { commit(m, r); return; }
    width = clampf(b.right - b.left + cx * resize * dt * 2,
        m->config.min_blast_width, w->right - w->left);
    height = clampf(b.top - b.bottom + cy * resize * dt * 2,
        m->config.min_blast_height, w->top - w->bottom);
    x = clampf((b.left + b.right) * 0.5f + dx, w->left + width * 0.5f, w->right - width * 0.5f);
    y = clampf((b.bottom + b.top) * 0.5f + dy, w->bottom + height * 0.5f, w->top - height * 0.5f);
    b.left = x - width * 0.5f; b.right = x + width * 0.5f;
    b.bottom = y - height * 0.5f; b.top = y + height * 0.5f;
    if (!bounds_equal(&b, &m->stage.blast)) { begin(m); m->stage.blast = b; }
}
static void spawns_input(GrCustomEditModel* m, const GrCustomEditModelInput* in,
    unsigned int pressed, int mod, GrCustomEditModelResult* r)
{
    GrCustomEditModelPoint* point;
    GrCustomEditModelPoint target, raw;
    int count, pulses, x = !!(in->held & GRCEM_RIGHT) - !!(in->held & GRCEM_LEFT);
    float magnitude, speed, distance;
    if (pressed & GRCEM_Y) {
        commit(m, r);
        snap_clear(m);
        m->spawn_kind = m->spawn_kind == GRCEM_SPAWN_INITIAL ?
            GRCEM_SPAWN_RESPAWN : GRCEM_SPAWN_INITIAL;
        memset(&m->navigation, 0, sizeof(m->navigation));
        sync_spawn_cursor(m);
        return;
    }
    sync_spawn_cursor(m);
    count = spawn_count(m);
    point = selected_spawn(m);
    if (point == NULL) { commit(m, r); return; }
    pulses = repeat(&m->navigation, x, 0, 0, in->dt);
    if (pulses) {
        commit(m, r);
        snap_clear(m);
        m->spawn_player = (m->spawn_player + pulses * x) % count;
        if (m->spawn_player < 0) m->spawn_player += count;
        sync_spawn_cursor(m);
        return;
    }
    if (pressed & GRCEM_X) {
        commit(m, r);
        snap_clear(m);
        target = m->spawn_kind == GRCEM_SPAWN_RESPAWN ?
            m->default_respawns[m->spawn_player] : m->default_spawns[m->spawn_player];
        if (target.x != point->x || target.y != point->y) {
            begin(m); *point = target; commit(m, r);
        }
        sync_spawn_cursor(m);
        return;
    }
    magnitude = (float) sqrt(in->stick_x * in->stick_x + in->stick_y * in->stick_y);
    if (magnitude <= 0.18f) {
        commit(m, r);
        /* A new stick gesture starts at the visible marker, not at a hidden
         * residual from its previous snapped movement. Keep the guide visible. */
        m->snap_offset.x = m->snap_offset.y = 0;
        return;
    }
    speed = mod < 0 ? 210.0f : mod > 0 ? 1320.0f : 840.0f;
    distance = cursor_speed_curve(clampf((magnitude - 0.18f) / 0.82f, 0, 1)) *
        speed * in->units_per_pixel * minf(in->dt, 0.032f);
    raw.x = clampf(point->x + m->snap_offset.x + in->stick_x / magnitude * distance,
        m->config.world.left, m->config.world.right);
    raw.y = clampf(point->y + m->snap_offset.y + in->stick_y / magnitude * distance,
        m->config.world.bottom, m->config.world.top);
    target = snap_allowed(m) ? snap_spawn(m, raw) : raw;
    if (target.x < m->config.world.left || target.x > m->config.world.right ||
        target.y < m->config.world.bottom || target.y > m->config.world.top) {
        snap_clear(m); target = raw;
    }
    m->snap_offset.x = raw.x - target.x;
    m->snap_offset.y = raw.y - target.y;
    if (target.x != point->x || target.y != point->y) { begin(m); *point = target; }
    sync_spawn_cursor(m);
}
static void bare_b(GrCustomEditModel* m, GrCustomEditModelResult* r)
{
    if (m->mode == GRCEM_DRAFT) change_mode(m, GRCEM_CATALOG, r);
    else if (m->mode != GRCEM_CANVAS) change_mode(m, GRCEM_CANVAS, r);
    else {
        commit(m, r);
        reset_transient(m);
        memset(m->stage.selected, 0, sizeof(m->stage.selected));
        m->stage.primary = GRCEM_NONE;
    }
}
static GrCustomEditModelItem* route_item(GrCustomEditModel* m)
{
    int i = m->stage.primary;
    if (i < 0 || i >= m->stage.count || selection_count(&m->stage) != 1 ||
        !visible(&m->stage.items[i]) || !m->stage.items[i].motion_kind) return NULL;
    return &m->stage.items[i];
}
static void route_cursor(GrCustomEditModel* m, GrCustomEditModelItem* p)
{
    if (m->motion_point < 0 || m->motion_point >= p->motion.count) m->motion_point = 0;
    m->cursor.x = p->x + p->motion.points[m->motion_point].x;
    m->cursor.y = p->y + p->motion.points[m->motion_point].y;
}
static void route_enable(GrCustomEditModel* m, GrCustomEditModelItem* item)
{
    int i;
    memset(&item->motion, 0, sizeof(item->motion));
    item->motion.type = (unsigned char) item->motion_kind;
    item->motion.count = 2;
    item->motion.period = item->motion_kind == 2 ? 600 : 240;
    item->motion.points[1].x = 40.0f;
    /* The two supported kinds identify Randall and Smashville. The catalog
     * source may be a canonical palette copy with a different source index. */
    for (i = 0; i < m->catalog_count; ++i) {
        if (m->catalog[i].item.motion_kind == item->motion_kind &&
            m->catalog[i].item.motion.type == item->motion_kind) {
            item->motion = m->catalog[i].item.motion;
            break;
        }
    }
}
static void defer_chord_action(GrCustomEditModel* m, unsigned int held,
    unsigned int pressed, unsigned int mask)
{
    m->chord_pending |= pressed & mask;
    if (m->chord_pending) m->chord_modifiers |= held & (GRCEM_L | GRCEM_R);
}
static void route_input(GrCustomEditModel* m, const GrCustomEditModelInput* in,
    unsigned int pressed, unsigned int released, unsigned int actions,
    int mod, GrCustomEditModelResult* r)
{
    GrCustomEditModelItem* p = route_item(m);
    GrCustomEditMotionPoint* point;
    int i, next, pulses, duration, hit = -1;
    float dx, dy, distance, best = 144.0f * in->units_per_pixel * in->units_per_pixel;
    if (!p) { change_mode(m, GRCEM_CANVAS, r); return; }
    if ((in->held & GRCEM_B) && !m->b_consumed) {
        m->b_pending = 1;
        if (mod) {
            history_action(m, mod > 0, r);
            m->b_pending = 0; m->b_consumed = 1;
            p = route_item(m);
            if (p) route_cursor(m, p);
        }
        return;
    }
    if (released & GRCEM_B) {
        if (m->b_pending) {
            if (m->gesture_active) { grCustomEditModelCancel(m, r); p = route_item(m); if (p) route_cursor(m, p); }
            else change_mode(m, GRCEM_CANVAS, r);
        }
        m->b_pending = m->b_consumed = 0;
        return;
    }
    if ((in->held & (GRCEM_Z | GRCEM_X)) == (GRCEM_Z | GRCEM_X) &&
        (pressed & (GRCEM_Z | GRCEM_X))) {
        commit(m, r); reset_transient(m); begin(m);
        if (p->motion.type) memset(&p->motion, 0, sizeof(p->motion));
        else route_enable(m, p);
        m->motion_point = 0; route_cursor(m, p);
        r->events |= GRCEM_EVENT_CHANGED; commit(m, r);
        return;
    }
    if (!p->motion.type) return;
    if (in->held & GRCEM_Z) {
        next = !!(in->held & GRCEM_RIGHT) - !!(in->held & GRCEM_LEFT);
        pulses = repeat(&m->navigation, next, 0, mod, in->dt);
        if (pulses) {
            begin(m);
            duration = (p->motion.phase + pulses * next *
                (mod < 0 ? 1 : mod > 0 ? 60 : 10)) % p->motion.period;
            if (duration < 0) duration += p->motion.period;
            p->motion.phase = (unsigned short) duration;
            r->events |= GRCEM_EVENT_CHANGED; commit(m, r);
        }
        return;
    }
    if (m->motion_point >= p->motion.count) m->motion_point = 0;
    if (m->hold != GRCEM_HOLD_ROUTE) {
        defer_chord_action(m, in->held, pressed,
                           GRCEM_X | GRCEM_LEFT | GRCEM_RIGHT);
        if (actions & (GRCEM_LEFT | GRCEM_RIGHT)) {
            m->motion_point = (m->motion_point + p->motion.count +
                ((actions & GRCEM_RIGHT) ? 1 : -1)) % p->motion.count;
            route_cursor(m, p);
        }
        pulses = repeat(&m->navigation, 0,
            !!(in->held & GRCEM_UP) - !!(in->held & GRCEM_DOWN), mod, in->dt);
        if (pulses) {
            begin(m);
            duration = p->motion.period + pulses *
                (!!(in->held & GRCEM_UP) - !!(in->held & GRCEM_DOWN)) *
                (mod < 0 ? 1 : mod > 0 ? 60 : 10);
            if (duration < 2) duration = 2;
            if (duration > 65535) duration = 65535;
            p->motion.period = (unsigned short) duration;
            p->motion.phase = (unsigned short) (p->motion.phase % duration);
            r->events |= GRCEM_EVENT_CHANGED;
            commit(m, r);
        }
        if ((actions & GRCEM_X) && p->motion_kind == 2 && p->motion.count < 4) {
            begin(m);
            next = (m->motion_point + 1) % p->motion.count;
            dx = (p->motion.points[m->motion_point].x + p->motion.points[next].x) * 0.5f;
            dy = (p->motion.points[m->motion_point].y + p->motion.points[next].y) * 0.5f;
            ++m->motion_point;
            for (i = p->motion.count; i > m->motion_point; --i) p->motion.points[i] = p->motion.points[i - 1];
            p->motion.points[m->motion_point].x = dx;
            p->motion.points[m->motion_point].y = dy;
            ++p->motion.count;
            route_cursor(m, p);
            r->events |= GRCEM_EVENT_CHANGED; commit(m, r);
        } else if ((pressed & GRCEM_Y) && p->motion_kind == 2 && p->motion.count > 2) {
            begin(m);
            for (i = m->motion_point; i + 1 < p->motion.count; ++i) p->motion.points[i] = p->motion.points[i + 1];
            --p->motion.count;
            memset(&p->motion.points[p->motion.count], 0, sizeof(p->motion.points[0]));
            route_cursor(m, p);
            r->events |= GRCEM_EVENT_CHANGED; commit(m, r);
        }
        if (pressed & GRCEM_A) {
            for (i = 0; i < p->motion.count; ++i) {
                dx = m->cursor.x - p->x - p->motion.points[i].x;
                dy = m->cursor.y - p->y - p->motion.points[i].y;
                distance = dx * dx + dy * dy;
                if (distance <= best) { hit = i; best = distance; }
            }
            if (hit >= 0) { m->motion_point = hit; route_cursor(m, p); begin(m); m->hold = GRCEM_HOLD_ROUTE; }
        }
    }
    smooth_cursor(m, in, mod, r);
    if (m->hold == GRCEM_HOLD_ROUTE) {
        point = &p->motion.points[m->motion_point];
        dx = clampf(m->cursor.x - p->x, -GR_CUSTOM_EDIT_MOTION_LIMIT, GR_CUSTOM_EDIT_MOTION_LIMIT);
        dy = clampf(m->cursor.y - p->y, -GR_CUSTOM_EDIT_MOTION_LIMIT, GR_CUSTOM_EDIT_MOTION_LIMIT);
        if (point->x != dx || point->y != dy) {
            point->x = dx; point->y = dy; r->events |= GRCEM_EVENT_CHANGED;
        }
    }
    r->events |= GRCEM_EVENT_VIEW;
}
static int outline_active(const GrCustomEditModel* m)
{
    int primary = m->stage.primary;
    return primary >= 0 && primary < m->stage.count && m->outline.point_count > 0 &&
        m->stage.items[primary].source_index == m->outline.source_index;
}
static int shape_source_index(const GrCustomEditShape* shape, float x, float y)
{
    int i;
    if (shape) for (i = 0; i < shape->point_count; ++i)
        if (absf(shape->points[i].source_x - x) <= GRCES_EPSILON &&
            absf(shape->points[i].source_y - y) <= GRCES_EPSILON) return i;
    return GRCEM_NONE;
}
static int outline_source_index(const GrCustomEditModel* m, float x, float y)
{
    int i;
    if (outline_active(m)) for (i = 0; i < m->outline.point_count; ++i)
        if (absf(m->outline.points[i].x - x) <= GRCES_EPSILON &&
            absf(m->outline.points[i].y - y) <= GRCES_EPSILON) return i;
    return GRCEM_NONE;
}
static int outline_contains_source(const GrCustomEditModel* m, float x, float y)
{
    int i;
    for (i = 0; i < m->outline.segment_count; ++i) {
        const GrCustomEditOutlineSegment* edge = &m->outline.segments[i];
        const GrCustomEditOutlinePoint *a = &m->outline.points[edge->a], *b = &m->outline.points[edge->b];
        float dx = b->x-a->x, dy = b->y-a->y, length = dx*dx+dy*dy;
        float t;
        if (length <= 0) continue;
        t = clampf(((x-a->x)*dx+(y-a->y)*dy)/length, 0, 1);
        if (absf(x-a->x-t*dx) <= GRCES_EPSILON && absf(y-a->y-t*dy) <= GRCES_EPSILON) return 1;
    }
    return 0;
}
#include "grcustomeditbase.inc"

static int shape_near_mirror(const GrCustomEditShape* shape, int point)
{
    int i, match = GRCEM_NONE;
    const GrCustomEditShapePoint* p = &shape->points[point];
    for (i = 0; i < shape->point_count; ++i)
        if (absf(p->source_x + shape->points[i].source_x - 1) <= GRCEM_OUTLINE_MIRROR_EPS &&
            absf(p->source_y - shape->points[i].source_y) <= GRCEM_OUTLINE_MIRROR_EPS) {
            if (match >= 0) return GRCEM_NONE;
            match = i;
        }
    return match;
}
GrCustomEditModelError grCustomEditModelSetOutline(GrCustomEditModel* m,
    const GrCustomEditOutline* outline)
{
    int i, j;
    if (!m) return GRCEM_BAD_ARGUMENT;
    if (!outline) {
        if (m->outline.points || m->outline.segments) {
            if (m->gesture_active) return GRCEM_BAD_ARGUMENT;
            memset(&m->outline, 0, sizeof(m->outline));
            base_outline_cache(m);
            m->shape_mirror_point = GRCEM_NONE; m->shape_segment = GRCEM_NONE;
            m->shape_surface_mode = 0;
        }
        return GRCEM_OK;
    }
    if (outline->point_count < 0 || outline->point_count > GRCEM_OUTLINE_POINTS ||
        outline->segment_count < 0 || outline->segment_count > GRCEM_OUTLINE_SEGMENTS ||
        outline->source_index < 0 || (outline->point_count && !outline->points) ||
        (outline->segment_count && !outline->segments)) return GRCEM_BAD_ARGUMENT;
    if (m->outline.points == outline->points && m->outline.segments == outline->segments &&
        m->outline.source_index == outline->source_index && m->outline.point_count == outline->point_count &&
        m->outline.segment_count == outline->segment_count) return GRCEM_OK;
    if (m->gesture_active) return GRCEM_BAD_ARGUMENT;
    for (i = 0; i < outline->point_count; ++i) {
        const GrCustomEditOutlinePoint* p = &outline->points[i];
        if (!finitef(p->x) || !finitef(p->y) || p->x < 0 || p->x > 1 || p->y < 0 || p->y > 1)
            return GRCEM_BAD_ARGUMENT;
        if (p->mirror != GRCEM_OUTLINE_NONE) {
            const GrCustomEditOutlinePoint* q;
            if (p->mirror >= outline->point_count) return GRCEM_BAD_ARGUMENT;
            q = &outline->points[p->mirror];
            if (q->mirror != i || absf(p->x + q->x - 1) > GRCEM_OUTLINE_MIRROR_EPS ||
                absf(p->y - q->y) > GRCEM_OUTLINE_MIRROR_EPS) return GRCEM_BAD_ARGUMENT;
        }
        for (j = 0; j < i; ++j)
            if (p->vertex_id == outline->points[j].vertex_id ||
                (absf(p->x - outline->points[j].x) <= GRCES_EPSILON &&
                 absf(p->y - outline->points[j].y) <= GRCES_EPSILON)) return GRCEM_BAD_ARGUMENT;
    }
    for (i = 0; i < outline->segment_count; ++i) {
        const GrCustomEditOutlineSegment* s = &outline->segments[i];
        if (s->a >= outline->point_count || s->b >= outline->point_count || s->a == s->b ||
            s->line_id == GRCEM_OUTLINE_NONE || s->kind < GRCECK_FLOOR || s->kind > GRCECK_RIGHT_WALL)
            return GRCEM_BAD_ARGUMENT;
        for (j = 0; j < i; ++j) if (s->line_id == outline->segments[j].line_id) return GRCEM_BAD_ARGUMENT;
    }
    m->outline = *outline;
    base_outline_cache(m);
    m->shape_mirror_point = GRCEM_NONE; m->shape_segment = GRCEM_NONE;
    m->shape_surface_mode = 0;
    return GRCEM_OK;
}
int grCustomEditModelGetShapeHandle(const GrCustomEditModel* m, int id,
    GrCustomEditModelShapeHandle* out)
{
    const GrCustomEditShape* shape;
    GrCustomEditModelShapeHandle h;
    int source = -1, mirror = -1;
    if (!m || !out || m->stage.primary < 0 || m->stage.primary >= m->stage.count ||
        id < 0 || id >= GRCEM_SHAPE_HANDLES) return 0;
    shape = grCustomEditModelGetShape(m, m->stage.primary);
    if (id < GRCES_MAX_POINTS) {
        if (shape) {
            if (id >= shape->point_count) return 0;
            h.source_x = shape->points[id].source_x; h.source_y = shape->points[id].source_y;
            h.target_x = shape->points[id].target_x; h.target_y = shape->points[id].target_y;
        } else {
            if (id >= 4 || outline_active(m)) return 0;
            h.source_x = h.target_x = (float)(id == 1 || id == 2);
            h.source_y = h.target_y = (float)(id >= 2);
        }
        source = outline_source_index(m, h.source_x, h.source_y);
        if (shape && grCustomEditShapeIsHelper(shape, (unsigned int)id) &&
            source < 0 && (!outline_active(m) ||
                !outline_contains_source(m, h.source_x, h.source_y))) return 0;
        /* Keep old edited cage corners accessible, but do not advertise
         * untouched scaffold corners as imported collision vertices. */
        if (id < 4 && outline_active(m) && source < 0 &&
            h.source_x == h.target_x && h.source_y == h.target_y) return 0;
        /* Preserve edits the real outline. Stretch also exposes unmarked
         * legacy interior controls; explicit helper roles stay hidden. */
        if (!m->shape_stretch && outline_active(m) && source < 0 &&
            !outline_contains_source(m, h.source_x, h.source_y)) return 0;
        h.point = id;
    } else {
        source = id - GRCES_MAX_POINTS;
        if (!outline_active(m) || source >= m->outline.point_count) return 0;
        h.source_x = m->outline.points[source].x; h.source_y = m->outline.points[source].y;
        if (shape_source_index(shape, h.source_x, h.source_y) >= 0) return 0;
        if (!grCustomEditShapeMap(shape, h.source_x, h.source_y, &h.target_x, &h.target_y)) return 0;
        h.point = GRCEM_NONE;
    }
    if (!base_source_editable(m, h.source_x, h.source_y)) return 0;
    if (source >= 0 && m->outline.points[source].mirror != GRCEM_OUTLINE_NONE) {
        const GrCustomEditOutlinePoint* p = &m->outline.points[m->outline.points[source].mirror];
        mirror = shape_source_index(shape, p->x, p->y);
        if (mirror < 0) mirror = GRCES_MAX_POINTS + m->outline.points[source].mirror;
    } else if (source < 0 && h.point >= 0) {
        mirror = grCustomEditShapeFindMirror(shape, (unsigned int)h.point);
        /* Paired insertion can project an almost symmetric imported edge
         * within the outline tolerance. Recover that same association from
         * immutable saved sources; reject ambiguous or nonreciprocal pairs. */
        if (mirror < 0 && shape && outline_active(m)) {
            mirror = shape_near_mirror(shape, h.point);
            if (mirror >= 0 && shape_near_mirror(shape, mirror) != h.point) mirror = GRCEM_NONE;
        }
    }
    h.handle = id; h.mirror = mirror; *out = h; return 1;
}
int grCustomEditModelNextShapeHandle(const GrCustomEditModel* m, int id, int direction)
{
    GrCustomEditModelShapeHandle h;
    int i;
    if (id < -1 || id >= GRCEM_SHAPE_HANDLES) id = -1;
    for (i = 0; i < GRCEM_SHAPE_HANDLES; ++i) {
        id = (id + GRCEM_SHAPE_HANDLES + (direction < 0 ? -1 : 1)) % GRCEM_SHAPE_HANDLES;
        if (grCustomEditModelGetShapeHandle(m, id, &h)) return id;
    }
    return GRCEM_NONE;
}
static int collision_kind_allowed(const GrCustomEditModel* m, int segment, unsigned int kind)
{
    const GrCustomEditModelItem* item = &m->stage.items[m->stage.primary];
    const GrCustomEditOutlineSegment* edge = &m->outline.segments[segment];
    const GrCustomEditOutlinePoint *a = &m->outline.points[edge->a], *b = &m->outline.points[edge->b];
    GrCustomEditModelPoint x, y;
    int mask;
    if (!kind) return 1;
    x = rotate((item->max_x-item->min_x)*item->scale_x, 0, item->rotation);
    y = rotate(0, (item->max_y-item->min_y)*item->scale_y, item->rotation);
    mask = grCustomEditShapeLineAxisMask(grCustomEditModelGetShape(m, m->stage.primary),
        a->x, a->y, b->x, b->y, x.x, y.x, x.y, y.y);
    return !!(mask & (kind <= GRCECK_CEILING ? 1 : 2));
}
void grCustomEditModelSetCollisionKind(GrCustomEditModel* m, unsigned short line_id,
    unsigned int kind, GrCustomEditModelResult* r)
{
    GrCustomEditCollisionKinds candidate;
    const GrCustomEditCollisionKinds* old;
    GrCustomEditModelError e;
    unsigned int at;
    int i;
    if (!r) return;
    result_init(r);
    if (!m || !outline_active(m) || selection_count(&m->stage) != 1 || kind > GRCECK_RIGHT_WALL) {
        error(r, GRCEM_BAD_ARGUMENT); return;
    }
    for (i = 0; i < m->outline.segment_count; ++i)
        if (m->outline.segments[i].line_id == line_id) break;
    if (i == m->outline.segment_count) { error(r, GRCEM_BAD_ARGUMENT); return; }
    if (base_protected(m) && kind && kind != m->outline.segments[i].kind) {
        error(r, GRCEM_PROTECTED_BASE); return;
    }
    if (!collision_kind_allowed(m, i, kind)) { error(r, GRCEM_BAD_SHAPE); return; }
    if (grCustomEditModelGetCollisionKind(m, m->stage.primary, line_id) == kind) return;
    old = grCustomEditModelGetCollisionKinds(m, m->stage.primary);
    if (old) candidate = *old; else memset(&candidate, 0, sizeof(candidate));
    for (at = 0; at < candidate.count && candidate.entries[at].line_id < line_id; ++at) {}
    if (at < candidate.count && candidate.entries[at].line_id == line_id) {
        if (kind) candidate.entries[at].kind = (unsigned char)kind;
        else {
            --candidate.count;
            memmove(&candidate.entries[at], &candidate.entries[at+1],
                    (candidate.count-at)*sizeof(candidate.entries[0]));
            memset(&candidate.entries[candidate.count], 0, sizeof(candidate.entries[0]));
        }
    } else {
        if (candidate.count == GRCECK_MAX_ENTRIES) { error(r, GRCEM_CAPACITY); return; }
        memmove(&candidate.entries[at+1], &candidate.entries[at],
                (candidate.count-at)*sizeof(candidate.entries[0]));
        ++candidate.count;
        candidate.entries[at].line_id = line_id; candidate.entries[at].kind = (unsigned char)kind;
        candidate.entries[at].reserved = 0;
    }
    commit(m, r); begin(m);
    e = collision_store(m, m->stage.primary, &candidate);
    if (e != GRCEM_OK) { m->gesture_active = 0; error(r, e); return; }
    commit(m, r); r->events |= GRCEM_EVENT_CHANGED | GRCEM_EVENT_VIEW;
}
static GrCustomEditModelItem* shape_item(GrCustomEditModel* m)
{
    int i = m->stage.primary;
    if (i < 0 || i >= m->stage.count || selection_count(&m->stage) != 1 ||
        !visible(&m->stage.items[i]) || !(m->stage.items[i].flags & GRCEM_SURFACE)) return NULL;
    return &m->stage.items[i];
}
static GrCustomEditModelPoint shape_world(const GrCustomEditModelItem* item, float x, float y)
{
    GrCustomEditModelPoint p = rotate(
        (item->min_x + x * (item->max_x - item->min_x)) * item->scale_x,
        (item->min_y + y * (item->max_y - item->min_y)) * item->scale_y, item->rotation);
    p.x += item->x; p.y += item->y; return p;
}
static GrCustomEditModelPoint shape_local(const GrCustomEditModelItem* item, GrCustomEditModelPoint p)
{
    p = rotate(p.x - item->x, p.y - item->y, -item->rotation);
    p.x = (p.x / item->scale_x - item->min_x) / (item->max_x - item->min_x);
    p.y = (p.y / item->scale_y - item->min_y) / (item->max_y - item->min_y);
    return p;
}
static void shape_cursor(GrCustomEditModel* m)
{
    GrCustomEditModelItem* item = shape_item(m);
    GrCustomEditModelShapeHandle h;
    snap_clear(m);
    if (!item) return;
    if (!grCustomEditModelGetShapeHandle(m, m->shape_point, &h)) {
        m->shape_point = grCustomEditModelNextShapeHandle(m, -1, 1);
        m->shape_mirror_point = GRCEM_NONE;
        if (!grCustomEditModelGetShapeHandle(m, m->shape_point, &h)) return;
    }
    m->cursor = shape_world(item, h.target_x, h.target_y);
}
void grCustomEditModelEnterShape(GrCustomEditModel* m, GrCustomEditModelResult* r)
{
    if (!r) return;
    result_init(r);
    if (!m) { error(r, GRCEM_BAD_ARGUMENT); return; }
    if (!shape_item(m)) { error(r, GRCEM_NO_SELECTION); return; }
    change_mode(m, GRCEM_SHAPE, r);
    m->shape_surface_mode = 0; m->shape_segment = GRCEM_NONE;
    m->shape_point = grCustomEditModelNextShapeHandle(m, -1, 1); shape_cursor(m);
}
void grCustomEditModelSetShapeStretch(GrCustomEditModel* m, int stretch,
    GrCustomEditModelResult* r)
{
    if (!r) return;
    result_init(r);
    if (!m) { error(r, GRCEM_BAD_ARGUMENT); return; }
    if (m->gesture_active) { error(r, GRCEM_UNSUPPORTED); return; }
    stretch = !!stretch;
    if (m->shape_stretch == stretch) return;
    m->shape_stretch = stretch;
    m->preserve_active = 0;
    if (m->mode == GRCEM_SHAPE && !m->shape_surface_mode) shape_cursor(m);
    r->events |= GRCEM_EVENT_VIEW;
}
/* A thin strip is a single monotone floor chain, not an asset-name exception.
 * Collision semantics exclude enclosed bases even when resized very flat. */
static int preserve_thin(const GrCustomEditModel* m, float width, float height)
{
    int order[GRCEM_OUTLINE_SEGMENTS], i, j, previous = -1;
    const GrCustomEditOutline* outline = &m->outline;
    if (!outline_active(m) || !outline->segment_count || height > width * .20f) return 0;
    for (i = 0; i < outline->segment_count; ++i) {
        const GrCustomEditOutlineSegment* edge = &outline->segments[i];
        const GrCustomEditOutlinePoint *a = &outline->points[edge->a], *b = &outline->points[edge->b];
        float left = minf(a->x, b->x);
        if (edge->kind != GRCECK_FLOOR || absf(a->x-b->x) <= GRCES_EPSILON) return 0;
        j = i;
        while (j > 0) {
            const GrCustomEditOutlineSegment* other = &outline->segments[order[j-1]];
            if (minf(outline->points[other->a].x, outline->points[other->b].x) <= left) break;
            order[j] = order[j-1]; --j;
        }
        order[j] = i;
    }
    for (i = 0; i < outline->segment_count; ++i) {
        const GrCustomEditOutlineSegment* edge = &outline->segments[order[i]];
        int a = edge->a, b = edge->b;
        if (outline->points[a].x > outline->points[b].x) { int swap = a; a = b; b = swap; }
        if (previous >= 0 && (absf(outline->points[previous].x-outline->points[a].x) > GRCES_EPSILON ||
                             absf(outline->points[previous].y-outline->points[a].y) > GRCES_EPSILON)) return 0;
        previous = b;
    }
    return 1;
}
static int preserve_axis(const GrCustomEditModel* m, const GrCustomEditModelShapeHandle* h,
    float width, float height)
{
    float best = FLT_MAX;
    int i, axis = 0, priority = 0;
    if (!outline_active(m)) return 0;
    for (i = 0; i < m->outline.segment_count; ++i) {
        const GrCustomEditOutlineSegment* edge = &m->outline.segments[i];
        const GrCustomEditOutlinePoint *a = &m->outline.points[edge->a], *b = &m->outline.points[edge->b];
        float dx = (b->x-a->x)*width, dy = (b->y-a->y)*height;
        float x = (h->source_x-a->x)*width, y = (h->source_y-a->y)*height;
        float length = dx*dx+dy*dy, fraction, distance;
        int p = edge->kind == GRCECK_FLOOR || edge->kind == GRCECK_CEILING;
        if (length <= 0) continue;
        fraction = clampf((x*dx+y*dy)/length, 0, 1);
        x -= fraction*dx; y -= fraction*dy; distance = x*x+y*y;
        if (distance < best-GRCES_EPSILON ||
            (absf(distance-best) <= GRCES_EPSILON && p > priority)) {
            best = distance; priority = p; axis = absf(dx) >= absf(dy) ? 0 : 1;
        }
    }
    return axis;
}
static void shape_authored_roles(const GrCustomEditModel* m, GrCustomEditShape* shape)
{
    int i;
    if (!outline_active(m)) return;
    for (i=0;i<shape->point_count;++i) {
        const GrCustomEditShapePoint* p=&shape->points[i];
        if (!grCustomEditShapeIsHelper(shape,(unsigned int)i)) continue;
        if (outline_source_index(m,p->source_x,p->source_y)>=0 ||
            outline_contains_source(m,p->source_x,p->source_y))
            grCustomEditShapeSetHelper(shape,(unsigned int)i,0);
    }
}
static void shape_fixed_controls(const GrCustomEditModel* m,
    const GrCustomEditShape* shape, int stretch, unsigned char* fixed)
{
    GrCustomEditModelShapeHandle visible;
    int i;
    for (i=0;i<shape->point_count;++i) {
        const GrCustomEditShapePoint* p=&shape->points[i];
        fixed[i]=!outline_active(m) ||
            (stretch && !grCustomEditShapeIsHelper(shape,(unsigned int)i)) ||
            outline_source_index(m,p->source_x,p->source_y)>=0 ||
            outline_contains_source(m,p->source_x,p->source_y);
    }
    for (;i<GRCES_MAX_POINTS;++i) fixed[i]=0;
    /* A role never overrides an actually exposed pre-gesture handle. */
    for (i=0;i<GRCES_MAX_POINTS;++i) {
        int pin;
        if (!grCustomEditModelGetShapeHandle(m,i,&visible)) continue;
        pin=shape_source_index(shape,visible.source_x,visible.source_y);
        if (pin>=0) fixed[pin]=1;
    }
}
static int shape_preserve_prepare(const GrCustomEditModel* m,
    GrCustomEditShape* shape,unsigned int point,int mirror,int axis,int thin)
{
    unsigned char fixed[GRCES_MAX_POINTS];
    if(!base_protected(m))return grCustomEditPreservePrepare(shape,point,mirror,axis,thin);
    shape_fixed_controls(m,shape,m->shape_stretch,fixed);
    return grcep_prepare_pinned(shape,point,mirror,axis,thin,fixed);
}
/* Point creation already owns a history transaction. Prepare its unchanged
 * field here so drawing can warm the real scaffold before the first drag.
 * Failure keeps the ordinary valid insertion; merely selecting a point never
 * materializes geometry or changes history. */
static int shape_prepare_insert(const GrCustomEditModel* m,
    GrCustomEditShape* shape, int point, int mirror)
{
    const GrCustomEditModelItem* item = &m->stage.items[m->stage.primary];
    GrCustomEditShape rest;
    GrCustomEditModelShapeHandle handle;
    float width, height;
    int i, thin, axis;
    if (!outline_active(m)) return 0;
    rest = *shape;
    for (i = 0; i < m->outline.point_count; ++i) {
        const GrCustomEditOutlinePoint* p = &m->outline.points[i];
        if (shape_source_index(&rest, p->x, p->y) >= 0) continue;
        if (grCustomEditShapeEnsureSource(&rest, p->x, p->y, NULL) != 1) return 0;
    }
    shape_authored_roles(m, &rest);
    width = absf((item->max_x - item->min_x) * item->scale_x);
    height = absf((item->max_y - item->min_y) * item->scale_y);
    if (!shape_improve(m,&rest,width,height)) return 0;
    if (base_protected_geometry(m, &rest, &rest) != 1) return 0;
    if (!m->shape_stretch) {
        handle.source_x = rest.points[point].source_x;
        handle.source_y = rest.points[point].source_y;
        thin = preserve_thin(m, width, height);
        axis = thin ? 0 : preserve_axis(m, &handle, width, height);
        if (shape_preserve_prepare(m,&rest, (unsigned int)point,
                mirror, axis, thin) != 1) return 0;
        shape_authored_roles(m, &rest);
        if (!shape_improve(m,&rest,width,height)) return 0;
    }
    if (base_protected_geometry(m, &rest, &rest) != 1) return 0;
    *shape = rest;
    return 1;
}
int grCustomEditModelPrepareShapeMove(const GrCustomEditModel* m,
    GrCustomEditShape* out)
{
    GrCustomEditShape candidate;
    const GrCustomEditShape* shape;
    GrCustomEditModelShapeHandle point, mirror;
    int index, other = GRCEM_NONE;
    if (!m || !out || m->mode != GRCEM_SHAPE || m->shape_surface_mode ||
        m->gesture_active || m->stage.primary < 0 ||
        m->stage.primary >= m->stage.count || !outline_active(m) ||
        selection_count(&m->stage) != 1 ||
        !visible(&m->stage.items[m->stage.primary]) ||
        !(m->stage.items[m->stage.primary].flags & GRCEM_SURFACE) ||
        !grCustomEditModelGetShapeHandle(m, m->shape_point, &point)) return 0;
    if (m->shape_mirror_point >= 0 &&
        !grCustomEditModelGetShapeHandle(m, m->shape_mirror_point, &mirror)) return 0;
    shape = grCustomEditModelGetShape(m, m->stage.primary);
    if (shape) candidate = *shape; else grCustomEditShapeInit(&candidate);
    /* Match first movement's selected-then-associated insertion order. All
     * work is private: selecting a source vertex never publishes a shape. */
    index = point.point;
    if (index < 0 && grCustomEditShapeEnsureSource(&candidate,
        point.source_x, point.source_y, &index) != 1) return 0;
    if (m->shape_mirror_point >= 0) {
        other = mirror.point;
        if (m->shape_point == m->shape_mirror_point) other = index;
        else if (other < 0 && grCustomEditShapeEnsureSource(&candidate,
            mirror.source_x, mirror.source_y, &other) != 1) return 0;
    }
    if (!shape_prepare_insert(m, &candidate, index, other)) return 0;
    *out = candidate;
    return 1;
}
static void shape_move(GrCustomEditModel* m, int point, float x, float y,
    int mirrored, GrCustomEditModelResult* r)
{
    GrCustomEditShape candidate, rest;
    const GrCustomEditShape* shape;
    GrCustomEditModelItem* item;
    GrCustomEditModelShapeHandle h, pair;
    GrCustomEditModelError e;
    float width, height;
    unsigned char fixed[GRCES_MAX_POINTS];
    int continuing, was_active, status, index, i, axis = 0, thin = 0, prepared = 0, helpers = 0, other = GRCEM_NONE;
    if (!m || !(item = shape_item(m))) { error(r, GRCEM_NO_SELECTION); return; }
    if (!grCustomEditModelGetShapeHandle(m, point, &h)) { error(r, base_protected(m) ? GRCEM_PROTECTED_BASE : GRCEM_BAD_ARGUMENT); return; }
    if (mirrored) {
        /* Pair choice is latched by the grab, never inferred from targets. */
        if (!grCustomEditModelGetShapeHandle(m, m->shape_mirror_point, &pair)) {
            error(r, GRCEM_NO_MIRROR); return;
        }
        if (point == m->shape_mirror_point) x = h.target_x;
    }
    if (absf(h.target_x-x) <= GRCES_EPSILON && absf(h.target_y-y) <= GRCES_EPSILON) return;
    shape = grCustomEditModelGetShape(m, m->stage.primary);
    if (!base_kinds_valid(m) || !base_protected_geometry(m, shape, NULL)) { error(r, GRCEM_RESET_BASE_SHAPE); return; }
    if (shape) candidate = *shape; else grCustomEditShapeInit(&candidate);
    /* Resolved controls already belong to the immutable, validated pool
     * shape. Only virtual handles need source lookup/materialization; retain
     * final paired-move and store validation for every changed candidate. */
    index = h.point; status = 1;
    if (index < 0)
        status = grCustomEditShapeEnsureSource(&candidate, h.source_x, h.source_y, &index);
    if (status == 1 && mirrored) {
        other = pair.point;
        if (point == m->shape_mirror_point) other = index;
        else if (other < 0)
            status = grCustomEditShapeEnsureSource(&candidate, pair.source_x, pair.source_y, &other);
    }
    continuing = m->preserve_active && m->gesture_active && m->preserve_item == item->id &&
        m->preserve_point == index && m->preserve_mirror == other;
    /* A continuing gesture already owns all original constraints and roles.
     * The same guard below reuses its prepared rest field; outline replacement,
     * finish/cancel and selection changes cannot retain this active state. */
    /* Virtual imported vertices are editing constraints too. Materialize
     * them before either policy moves the field, preserving their old targets.
     * Otherwise even a one-point Stretch can move an unselected original. */
    if (!continuing && status == 1 && outline_active(m)) for (i = 0; i < m->outline.point_count; ++i) {
        const GrCustomEditOutlinePoint* p = &m->outline.points[i];
        if (shape_source_index(&candidate, p->x, p->y) >= 0) continue;
        status = grCustomEditShapeEnsureSource(&candidate, p->x, p->y, NULL);
        if (status != 1) break;
    }
    if (status != 1) { error(r, status < 0 ? GRCEM_CAPACITY : GRCEM_BAD_SHAPE); return; }
    if (!continuing) shape_authored_roles(m,&candidate);
    width = absf((item->max_x-item->min_x)*item->scale_x);
    height = absf((item->max_y-item->min_y)*item->scale_y);
    if (continuing) {
        shape = &m->preserve_rest;
        axis = m->preserve_axis; thin = m->preserve_thin; helpers = m->preserve_helpers;
    } else {
        rest = candidate;
        status = base_protected_geometry(m, &rest, &rest);
        if (status != 1) { error(r, status < 0 ? GRCEM_CAPACITY : GRCEM_PROTECTED_BASE); return; }
        if (!m->shape_stretch) {
            /* Imported points can split a long insertion diagonal into many
             * artificial crossings. Condition those affine cells before
             * making support sections, so successive edits do not fill the
             * cage with unnecessary supports. Existing bent edges stay intact. */
            if (!shape_improve(m,&rest,width,height)) {
                error(r, GRCEM_BAD_SHAPE); return;
            }
            thin = preserve_thin(m, width, height);
            axis = thin ? 0 : preserve_axis(m, &h, width, height);
            status = outline_active(m) ?
                shape_preserve_prepare(m,&rest, (unsigned int)index, other, axis, thin) : 1;
            if (status != 1) { error(r, status < 0 ? GRCEM_CAPACITY : GRCEM_BAD_SHAPE); return; }
            shape_authored_roles(m,&rest);
        }
        if (!shape_improve(m,&rest,width,height)) {
            error(r, GRCEM_BAD_SHAPE); return;
        }
        status = base_protected_geometry(m, &rest, &rest);
        if (status != 1) { error(r, status < 0 ? GRCEM_CAPACITY : GRCEM_PROTECTED_BASE); return; }
        shape = &rest; prepared = 1;
    }
    if (m->shape_stretch && !helpers) {
        rest = *shape; candidate = rest;
        status = mirrored ? grCustomEditShapeMovePair(&candidate, (unsigned int)index,
                         (unsigned int)other, x, y) :
                    grCustomEditShapeMove(&candidate, (unsigned int)index, x, y);
        if (!status) {
            /* A source diagonal can fold before the actual outline does.
             * Try equivalent rest triangulation only: every unselected
             * control, including exposed supports, keeps its exact target. */
            if (mirrored && other == index) candidate.points[index].target_y = y;
            else {
                candidate.points[index].target_x = x;
                candidate.points[index].target_y = y;
                if (mirrored) {
                    candidate.points[other].target_x -= x-rest.points[index].target_x;
                    candidate.points[other].target_y += y-rest.points[index].target_y;
                }
            }
            status = grCustomEditShapeRepairTopology(&rest, &candidate);
        }
        if (!status && outline_active(m)) {
            /* A real floor can sit just below the rectangular cage cap.
             * Keep legacy/authored controls exact, adding only explicitly
             * hidden supports when direct Stretch and diagonal repair fail. */
            rest = *shape;
            axis = preserve_axis(m,&h,width,height);
            status = shape_preserve_prepare(m,&rest,(unsigned int)index,other,axis,0);
            if (status != 1) { error(r,status<0?GRCEM_CAPACITY:GRCEM_BAD_SHAPE); return; }
            shape_authored_roles(m,&rest);
            if (!shape_improve(m,&rest,width,height)) {
                error(r,GRCEM_BAD_SHAPE); return;
            }
            status = base_protected_geometry(m, &rest, &rest);
            if (status != 1) { error(r, status < 0 ? GRCEM_CAPACITY : GRCEM_PROTECTED_BASE); return; }
            shape_fixed_controls(m,&rest,1,fixed);
            status = grCustomEditPreserveSolvePrepared(&rest,(unsigned int)index,other,
                x,y,width,height,axis,0,fixed,&candidate);
            if (status == 1) { helpers=1; prepared=1; }
        }
    } else {
        if (prepared) {
            /* The outer box is interpolation scaffolding, not an authored
             * outline. In particular, a floor just below its top needs the
             * hidden cap to follow an upward peak. Pin the controls visible
             * before preparation; newly generated hidden supports stay free.
             * Original virtual handles are covered by the source pins above. */
            shape_fixed_controls(m,shape,m->shape_stretch,fixed);
        } else memcpy(fixed, m->preserve_fixed, sizeof(fixed));
        rest = *shape;
        status = grCustomEditPreserveSolvePrepared(&rest, (unsigned int)index, other,
            x, y, width, height, axis, thin, fixed, &candidate);
    }
    if (status != 1 && !thin && outline_active(m)) {
        /* A sloped outline can choose a vertical support section even when
         * the drag goes sideways. Its hidden rectangular edge then blocks a
         * valid outward edit. Add the other section only after refusal; all
         * existing targets and authored pins remain unchanged. */
        candidate = rest;
        status = shape_preserve_prepare(m,&candidate, (unsigned int)index,
                                             other, !axis, 0);
        if (status == 1) {
            shape_authored_roles(m, &candidate);
            if (shape_improve(m,&candidate,width,height)) {
                rest = candidate;
                status = base_protected_geometry(m, &rest, &rest);
                if (status != 1) { error(r, status < 0 ? GRCEM_CAPACITY : GRCEM_PROTECTED_BASE); return; }
                shape_fixed_controls(m, &rest, m->shape_stretch, fixed);
                status = grCustomEditPreserveSolvePrepared(&rest,
                    (unsigned int)index, other, x, y, width, height, axis, 0,
                    fixed, &candidate);
                if (status == 1) { helpers = 1; prepared = 1; }
            } else status = 0;
        }
    }
    if (status != 1) {
        error(r, status < 0 ? GRCEM_CAPACITY : GRCEM_BAD_SHAPE); return;
    }
    e = base_candidate_error(m, &candidate);
    if (e != GRCEM_OK) { error(r, e); return; }
    was_active = m->gesture_active; begin(m);
    e = shape_store(m, m->stage.primary, &candidate);
    if (e != GRCEM_OK) { if (!was_active) m->gesture_active = 0; error(r, e); return; }
    m->preserve_rest = rest;
    if (prepared) {
        if (!m->shape_stretch || helpers) memcpy(m->preserve_fixed, fixed, sizeof(fixed));
        m->preserve_item = item->id; m->preserve_point = index; m->preserve_mirror = other;
        m->preserve_axis = axis; m->preserve_thin = thin; m->preserve_helpers = helpers; m->preserve_active = 1;
    }
    m->shape_point = index; m->shape_mirror_point = other;
    r->events |= GRCEM_EVENT_CHANGED | GRCEM_EVENT_VIEW;
}
/* Return the nearest point on the piecewise affine image of each immutable
 * source edge. Metrics convert normalized axes to world distance; rotation is
 * length preserving and therefore does not participate in this calculation. */
static int outline_project(const GrCustomEditModel* m, const GrCustomEditShape* shape,
    float x, float y, float metric_x, float metric_y,
    GrCustomEditModelShapeHandle* h, float* distance, int insertion)
{
    int i, best = -1;
    float best_distance = 0;
    for (i = 0; i < m->outline.segment_count; ++i) {
        const GrCustomEditOutlineSegment* edge = &m->outline.segments[i];
        const GrCustomEditOutlinePoint *a = &m->outline.points[edge->a],
            *b = &m->outline.points[edge->b];
        float px, py, t, dx, dy, d;
        if (insertion && base_protected(m) && edge->kind != GRCECK_FLOOR) continue;
        if (!grCustomEditShapeProjectLine(shape, a->x, a->y, b->x, b->y,
                x, y, metric_x, metric_y, &px, &py, &t)) continue;
        dx = (px-x)*metric_x; dy = (py-y)*metric_y; d = dx*dx+dy*dy;
        if (best < 0 || d < best_distance) {
            best = i; best_distance = d;
            h->source_x = a->x+t*(b->x-a->x); h->source_y = a->y+t*(b->y-a->y);
            h->target_x = px; h->target_y = py;
        }
    }
    if (best >= 0) {
        int source;
        h->point = shape_source_index(shape, h->source_x, h->source_y);
        source = outline_source_index(m, h->source_x, h->source_y);
        h->handle = h->point >= 0 ? h->point : source >= 0 ? GRCES_MAX_POINTS + source : GRCEM_NONE;
        h->mirror = GRCEM_NONE;
        if (distance) *distance = best_distance;
    }
    return best;
}
GrCustomEditModelError grCustomEditModelProjectShapeInsertion(
    const GrCustomEditModel* m, float x, float y,
    GrCustomEditModelShapeHandle* out, GrCustomEditModelShapeHandle* mirror)
{
    const GrCustomEditModelItem* item;
    const GrCustomEditShape* shape;
    GrCustomEditModelShapeHandle h, pair, existing;
    float metric_x, metric_y, distance;
    int source;
    if (!m || !out || m->stage.primary < 0 || m->stage.primary >= m->stage.count ||
        !finitef(x) || !finitef(y)) return GRCEM_BAD_ARGUMENT;
    item = &m->stage.items[m->stage.primary];
    shape = grCustomEditModelGetShape(m, m->stage.primary);
    metric_x = (item->max_x-item->min_x)*item->scale_x;
    metric_y = (item->max_y-item->min_y)*item->scale_y;
    if (!outline_active(m)) {
        if (!grCustomEditShapeProjectBoundary(shape, x, y, metric_x, metric_y,
                &h.target_x, &h.target_y, &h.point))
            return GRCEM_BAD_SHAPE;
        if (!shape) { h.source_x = h.target_x; h.source_y = h.target_y; }
        else if (!grCustomEditShapeUnmap(shape, h.target_x, h.target_y, &h.source_x, &h.source_y))
            return GRCEM_BAD_SHAPE;
        h.handle = h.point;
    } else if (outline_project(m, shape, x, y, metric_x, metric_y, &h, NULL, 1) < 0)
        return GRCEM_BAD_SHAPE;
    if (!base_kinds_valid(m) || !base_protected_geometry(m, shape, NULL)) return GRCEM_RESET_BASE_SHAPE;
    if (!base_source_editable(m, h.source_x, h.source_y)) return GRCEM_PROTECTED_BASE;
    /* A visible source vertex is a selection even before its cage control
     * exists. Resolve exact saved coordinates for an already-visible handle. */
    if (h.handle >= 0 && grCustomEditModelGetShapeHandle(m, h.handle, &existing)) h = existing;
    h.mirror = GRCEM_NONE;
    if (mirror) {
        if (h.handle >= 0 && grCustomEditModelGetShapeHandle(m, h.handle, &existing) &&
            existing.mirror >= 0 && grCustomEditModelGetShapeHandle(m, existing.mirror, &pair)) {
            h.mirror = pair.handle; pair.mirror = h.handle;
            *out = h; *mirror = pair; return GRCEM_OK;
        }
        pair.source_x = 1.0f-h.source_x; pair.source_y = h.source_y;
        source = outline_source_index(m, h.source_x, h.source_y);
        if (source >= 0) {
            unsigned int other = m->outline.points[source].mirror;
            if (other == GRCEM_OUTLINE_NONE) return GRCEM_NO_MIRROR;
            pair.source_x = m->outline.points[other].x;
            pair.source_y = m->outline.points[other].y;
        } else if (outline_active(m)) {
            /* A new reflected control must belong to real collision too. */
            if (outline_project(m, NULL, pair.source_x, pair.source_y, 1, 1, &pair, &distance, 1) < 0 ||
                distance > GRCEM_OUTLINE_MIRROR_EPS*GRCEM_OUTLINE_MIRROR_EPS)
                return GRCEM_NO_MIRROR;
        }
        if (!base_source_editable(m, pair.source_x, pair.source_y)) return GRCEM_PROTECTED_BASE;
        pair.point = shape_source_index(shape, pair.source_x, pair.source_y);
        if (!shape && !outline_active(m) && h.point >= 0)
            pair.point = grCustomEditShapeFindMirror(NULL, (unsigned int)h.point);
        source = outline_source_index(m, pair.source_x, pair.source_y);
        pair.handle = pair.point >= 0 ? pair.point : source >= 0 ? GRCES_MAX_POINTS + source : GRCEM_NONE;
        pair.mirror = h.handle;
        if (!grCustomEditShapeMap(shape, pair.source_x, pair.source_y, &pair.target_x, &pair.target_y))
            return GRCEM_BAD_SHAPE;
        h.mirror = pair.handle;
        *mirror = pair;
    }
    *out = h; return GRCEM_OK;
}
void grCustomEditModelMoveShapePoint(GrCustomEditModel* m, int point, float x, float y, GrCustomEditModelResult* r)
{ if (r) { result_init(r); if (m) m->shape_mirror_point = GRCEM_NONE; shape_move(m, point, x, y, 0, r); } }
static void shape_insert(GrCustomEditModel* m, float x, float y, int mirrored,
    GrCustomEditModelResult* r)
{
    GrCustomEditShape candidate;
    const GrCustomEditShape* shape;
    const GrCustomEditModelItem* item;
    GrCustomEditModelError e;
    int index, old_count, status, mirror = GRCEM_NONE;
    float metric_x, metric_y;
    if (!m || !shape_item(m)) { error(r, GRCEM_NO_SELECTION); return; }
    item = shape_item(m);
    shape = grCustomEditModelGetShape(m, m->stage.primary);
    if (shape) candidate = *shape; else grCustomEditShapeInit(&candidate);
    old_count = candidate.point_count;
    metric_x = (item->max_x - item->min_x) * item->scale_x;
    metric_y = (item->max_y - item->min_y) * item->scale_y;
    if (outline_active(m)) {
        GrCustomEditModelShapeHandle h, pair;
        e = grCustomEditModelProjectShapeInsertion(m, x, y, &h, mirrored ? &pair : NULL);
        if (e != GRCEM_OK) { error(r, e); return; }
        if (h.handle >= 0 && (!mirrored || pair.handle >= 0) &&
            !grCustomEditShapeIsHelper(&candidate,(unsigned int)h.handle) &&
            (!mirrored || !grCustomEditShapeIsHelper(&candidate,(unsigned int)pair.handle))) {
            commit(m, r); m->shape_point = h.handle;
            m->shape_mirror_point = mirrored ? pair.handle : GRCEM_NONE;
            shape_cursor(m); r->events |= GRCEM_EVENT_VIEW; return;
        }
        status = grCustomEditShapeEnsureSource(&candidate, h.source_x, h.source_y, &index);
        if (status == 1 && mirrored)
            status = grCustomEditShapeEnsureSource(&candidate, pair.source_x, pair.source_y, &mirror);
    } else status = mirrored ? grCustomEditShapeInsertBoundaryMirrored(&candidate,
        x, y, metric_x, metric_y, &index, &mirror) :
        grCustomEditShapeInsertBoundary(&candidate, x, y, metric_x, metric_y, &index);
    if (status != 1) {
        error(r, status < 0 || old_count == GRCES_MAX_POINTS ? GRCEM_CAPACITY : GRCEM_BAD_SHAPE);
        return;
    }
    grCustomEditShapeSetHelper(&candidate,(unsigned int)index,0);
    if (mirror>=0) grCustomEditShapeSetHelper(&candidate,(unsigned int)mirror,0);
    if (candidate.point_count == old_count && (!shape || grCustomEditShapeEqual(shape,&candidate))) {
        commit(m, r); m->shape_point = index; m->shape_mirror_point = mirror; shape_cursor(m);
        r->events |= GRCEM_EVENT_VIEW;
        return;
    }
    shape_prepare_insert(m, &candidate, index, mirror);
    commit(m, r); begin(m);
    e = shape_store(m, m->stage.primary, &candidate);
    if (e != GRCEM_OK) { m->gesture_active = 0; error(r, e); return; }
    m->shape_point = index; m->shape_mirror_point = mirror; shape_cursor(m); commit(m, r);
    r->events |= GRCEM_EVENT_CHANGED | GRCEM_EVENT_VIEW;
}
void grCustomEditModelInsertShapePoint(GrCustomEditModel* m, float x, float y, GrCustomEditModelResult* r)
{ if (r) { result_init(r); shape_insert(m, x, y, 0, r); } }
int grCustomEditModelCanDeleteShapePoint(const GrCustomEditModel* m, int point)
{
    GrCustomEditModelShapeHandle h;
    return grCustomEditModelGetShapeHandle(m, point, &h) && h.point >= 4 &&
        outline_source_index(m, h.source_x, h.source_y) < 0;
}
static float shape_support_distance(const GrCustomEditShapePoint* p,
    const GrCustomEditModelShapeHandle* selected, int axis, float width, float height)
{
    if (axis) {
        if (absf(p->source_y-selected->source_y) <= GRCES_EPSILON)
            return absf(p->source_x-selected->source_x)*width;
    } else if (absf(p->source_x-selected->source_x) <= GRCES_EPSILON)
        return absf(p->source_y-selected->source_y)*height;
    return FLT_MAX;
}
static int shape_delete_hidden_supports(const GrCustomEditModel* m,
    const GrCustomEditShape* shape, GrCustomEditShape* candidate,
    unsigned char* remove, const GrCustomEditModelShapeHandle* selected,
    const GrCustomEditModelShapeHandle* pair, float width, float height)
{
    GrCustomEditModelShapeHandle visible;
    int axis=preserve_axis(m,selected,width,height);
    int pair_axis=preserve_axis(m,pair,width,height),attempt,i,index;
    float best,distance,other;
    /* Preserve hides generated supports. Releasing a top point can leave a
     * nearby support above the replacement edge. Relax only its section, one
     * nearest hidden control at a time; other visible edits stay constrained. */
    for (attempt=4;attempt<shape->point_count;++attempt) {
        best=FLT_MAX;index=GRCEM_NONE;
        for (i=4;i<shape->point_count;++i) {
            const GrCustomEditShapePoint* p=&shape->points[i];
            if (remove[i] || grCustomEditModelGetShapeHandle(m,i,&visible) ||
                (m->shape_stretch && !grCustomEditShapeIsHelper(shape,(unsigned int)i)) ||
                outline_source_index(m,p->source_x,p->source_y)>=0) continue;
            distance=shape_support_distance(p,selected,axis,width,height);
            other=shape_support_distance(p,pair,pair_axis,width,height);
            if (other<distance) distance=other;
            if (distance<best) { best=distance;index=i; }
        }
        if (index<0) return 0;
        remove[index]=1;
        *candidate=*shape;
        if (grCustomEditShapeDeletePoints(candidate,remove)) return 1;
    }
    return 0;
}
void grCustomEditModelDeleteShapePoint(GrCustomEditModel* m, int mirrored,
    GrCustomEditModelResult* r)
{
    const GrCustomEditModelItem* item;
    const GrCustomEditShape* shape;
    GrCustomEditShape candidate;
    GrCustomEditModelShapeHandle h, pair, next;
    GrCustomEditModelPoint cursor, p;
    GrCustomEditModelError e;
    unsigned char remove[GRCES_MAX_POINTS];
    float width, height, best = FLT_MAX, distance;
    int i, thin, index = GRCEM_NONE;
    if (!r) return;
    result_init(r);
    if (!m || !(item = shape_item(m))) { error(r, GRCEM_NO_SELECTION); return; }
    if (m->gesture_active) { error(r, GRCEM_UNSUPPORTED); return; }
    if (!grCustomEditModelCanDeleteShapePoint(m, m->shape_point)) {
        error(r, GRCEM_REQUIRED_POINT); return;
    }
    grCustomEditModelGetShapeHandle(m, m->shape_point, &h);
    pair = h;
    if (mirrored) {
        if (!grCustomEditModelGetShapeHandle(m, m->shape_mirror_point, &pair)) {
            error(r, GRCEM_NO_MIRROR); return;
        }
        if (!grCustomEditModelCanDeleteShapePoint(m, m->shape_mirror_point)) {
            error(r, GRCEM_REQUIRED_POINT); return;
        }
    }
    shape = grCustomEditModelGetShape(m, m->stage.primary);
    candidate = *shape;
    memset(remove, 0, sizeof(remove));
    remove[h.point] = remove[pair.point] = 1;
    width = absf((item->max_x-item->min_x)*item->scale_x);
    height = absf((item->max_y-item->min_y)*item->scale_y);
    thin = preserve_thin(m, width, height);
    if (!m->shape_stretch && thin) {
        /* A thin bend moves a whole source column, including hidden underside
         * supports. Remove that section together so deleting a peak cannot
         * leave its underside above the reconnected floor. */
        for (i = 4; i < candidate.point_count; ++i) {
            const GrCustomEditShapePoint* q = &candidate.points[i];
            if ((absf(q->source_x-h.source_x) <= GRCES_EPSILON ||
                 absf(q->source_x-pair.source_x) <= GRCES_EPSILON) &&
                outline_source_index(m, q->source_x, q->source_y) < 0)
                remove[i] = 1;
        }
    }
    if (!grCustomEditShapeDeletePoints(&candidate, remove) &&
        ((!m->shape_stretch && thin) || !shape_delete_hidden_supports(m,shape,
            &candidate,remove,&h,&pair,width,height))) {
        error(r, GRCEM_BAD_SHAPE); return;
    }
    e = base_candidate_error(m, &candidate);
    if (e != GRCEM_OK) { error(r, e); return; }
    cursor = shape_world(item, h.target_x, h.target_y);
    begin(m);
    e = shape_store(m, m->stage.primary, &candidate);
    if (e != GRCEM_OK) { m->gesture_active = 0; error(r, e); return; }
    reset_transient(m);
    m->shape_mirror_point = GRCEM_NONE;
    /* Resolve selection from the new mesh; compacted indices must never keep
     * a stale mirror partner or accidentally target an unrelated old index. */
    for (i = 0; i < GRCEM_SHAPE_HANDLES; ++i) {
        if (!grCustomEditModelGetShapeHandle(m, i, &next)) continue;
        p = shape_world(item, next.target_x, next.target_y);
        distance = (p.x-cursor.x)*(p.x-cursor.x) + (p.y-cursor.y)*(p.y-cursor.y);
        if (distance < best) { best = distance; index = i; }
    }
    m->shape_point = index; shape_cursor(m); commit(m, r);
    r->events |= GRCEM_EVENT_CHANGED | GRCEM_EVENT_VIEW;
}
static void shape_reset(GrCustomEditModel* m, GrCustomEditModelResult* r)
{
    if (!m || !shape_item(m)) { error(r, GRCEM_NO_SELECTION); return; }
    commit(m, r); begin(m); shape_store(m, m->stage.primary, NULL);
    if (base_protected(m)) collision_store(m, m->stage.primary, NULL);
    m->shape_point = 0; m->shape_mirror_point = GRCEM_NONE; shape_cursor(m); commit(m, r);
    r->events |= GRCEM_EVENT_CHANGED | GRCEM_EVENT_VIEW;
}
void grCustomEditModelResetShape(GrCustomEditModel* m, GrCustomEditModelResult* r)
{ if (r) { result_init(r); shape_reset(m, r); } }
static void surface_cursor(GrCustomEditModel* m)
{
    const GrCustomEditOutlineSegment* edge;
    const GrCustomEditOutlinePoint *a, *b;
    float x,y;
    if (m->shape_segment < 0 || m->shape_segment >= m->outline.segment_count) return;
    edge = &m->outline.segments[m->shape_segment];
    a = &m->outline.points[edge->a]; b = &m->outline.points[edge->b];
    if (grCustomEditShapeMap(grCustomEditModelGetShape(m, m->stage.primary),
            (a->x+b->x)*0.5f, (a->y+b->y)*0.5f, &x, &y))
        m->cursor = shape_world(&m->stage.items[m->stage.primary], x, y);
}
static void surface_input(GrCustomEditModel* m, const GrCustomEditModelInput* in,
    unsigned int pressed, int mod, GrCustomEditModelResult* r)
{
    const GrCustomEditModelItem* item = shape_item(m);
    GrCustomEditModelShapeHandle pick;
    GrCustomEditModelPoint p;
    unsigned int kind;
    int i, count = m->outline.segment_count;
    float distance;
    if (!outline_active(m) || !count) { m->shape_surface_mode = 0; return; }
    if (pressed & (GRCEM_LEFT | GRCEM_RIGHT)) {
        m->shape_segment = m->shape_segment < 0 ? ((pressed & GRCEM_RIGHT) ? 0 : count-1) :
            (m->shape_segment + count + ((pressed & GRCEM_RIGHT) ? 1 : -1)) % count;
        surface_cursor(m);
    }
    if (pressed & GRCEM_A) {
        p = shape_local(item, m->cursor);
        i = outline_project(m, grCustomEditModelGetShape(m, m->stage.primary), p.x, p.y,
            (item->max_x-item->min_x)*item->scale_x, (item->max_y-item->min_y)*item->scale_y,
            &pick, &distance, 0);
        if (i >= 0 && distance <= 144.0f*in->units_per_pixel*in->units_per_pixel) {
            m->shape_segment = i; m->cursor = shape_world(item, pick.target_x, pick.target_y);
        }
    }
    if (m->shape_segment >= 0 && m->shape_segment < count) {
        unsigned short line_id = m->outline.segments[m->shape_segment].line_id;
        if (pressed & GRCEM_Y) grCustomEditModelSetCollisionKind(m, line_id, GRCECK_AUTO, r);
        else if (pressed & (GRCEM_UP | GRCEM_DOWN)) {
            kind = grCustomEditModelGetCollisionKind(m, m->stage.primary, line_id);
            for (i = 0; i < 5; ++i) {
                kind = (kind + ((pressed & GRCEM_UP) ? 1 : 4)) % 5;
                if (collision_kind_allowed(m, m->shape_segment, kind)) break;
            }
            grCustomEditModelSetCollisionKind(m, line_id, kind, r);
        }
    }
    smooth_cursor(m, in, mod, r);
    r->events |= GRCEM_EVENT_VIEW;
}
static void shape_input(GrCustomEditModel* m, const GrCustomEditModelInput* in,
    unsigned int pressed, unsigned int released, unsigned int actions,
    unsigned int action_modifiers, int mod, GrCustomEditModelResult* r)
{
    GrCustomEditModelItem* item = shape_item(m);
    GrCustomEditModelShapeHandle h;
    GrCustomEditModelPoint p;
    float dx, dy, best = 144.0f * in->units_per_pixel * in->units_per_pixel;
    int i, hit = -1, x, y, pulses;
    float step, residual;
    if (!item) { change_mode(m, GRCEM_CANVAS, r); return; }
    if ((in->held & GRCEM_B) && !m->b_consumed) {
        m->b_pending = 1;
        if (mod) {
            history_action(m, mod > 0, r); shape_cursor(m);
            m->b_pending = 0; m->b_consumed = 1;
        }
        return;
    }
    if (released & GRCEM_B) {
        if (m->b_pending) {
            if (m->gesture_active) { grCustomEditModelCancel(m, r); shape_cursor(m); }
            else if (m->shape_surface_mode) {
                m->shape_surface_mode = 0; m->shape_segment = GRCEM_NONE; shape_cursor(m);
                r->events |= GRCEM_EVENT_VIEW;
            } else change_mode(m, GRCEM_CANVAS, r);
        }
        m->b_pending = m->b_consumed = 0; return;
    }
    if (!m->shape_surface_mode &&
        (in->held & (GRCEM_Z | GRCEM_Y)) == (GRCEM_Z | GRCEM_Y) &&
        (pressed & (GRCEM_Z | GRCEM_Y))) {
        grCustomEditModelDeleteShapePoint(m, m->shape_mirror_point >= 0, r); return;
    }
    if ((in->held & (GRCEM_Z | GRCEM_X)) == (GRCEM_Z | GRCEM_X) &&
        (pressed & (GRCEM_Z | GRCEM_X))) {
        if (!outline_active(m) || !m->outline.segment_count) { error(r, GRCEM_UNSUPPORTED); return; }
        commit(m, r); reset_transient(m);
        m->shape_surface_mode = !m->shape_surface_mode;
        m->shape_segment = GRCEM_NONE; r->events |= GRCEM_EVENT_VIEW; return;
    }
    if (in->held & GRCEM_Z) return;
    if (m->shape_surface_mode) { surface_input(m, in, pressed, mod, r); return; }
    if (!grCustomEditModelGetShapeHandle(m, m->shape_point, &h)) {
        m->shape_point = grCustomEditModelNextShapeHandle(m, -1, 1);
        m->shape_mirror_point = GRCEM_NONE;
    }
    if (m->hold != GRCEM_HOLD_SHAPE) {
        defer_chord_action(m, in->held, pressed, GRCEM_X | GRCEM_Y);
        if (pressed & (GRCEM_LEFT | GRCEM_RIGHT)) {
            m->shape_point = grCustomEditModelNextShapeHandle(m, m->shape_point, (pressed & GRCEM_RIGHT) ? 1 : -1);
            m->shape_mirror_point = (in->held & GRCEM_R) &&
                grCustomEditModelGetShapeHandle(m, m->shape_point, &h) ? h.mirror : GRCEM_NONE;
            shape_cursor(m);
            if ((in->held & GRCEM_R) && m->shape_mirror_point < 0)
                error(r, GRCEM_NO_MIRROR);
        }
        if (actions & GRCEM_X) {
            if (snap_allowed(m)) m->cursor = snap_point(m, m->cursor);
            p = shape_local(item, m->cursor);
            shape_insert(m, p.x, p.y, !!(action_modifiers & GRCEM_R), r); return;
        }
        if (actions & GRCEM_Y) { shape_reset(m, r); return; }
        if (pressed & GRCEM_A) {
            for (i = 0; i < GRCEM_SHAPE_HANDLES; ++i) {
                if (!grCustomEditModelGetShapeHandle(m, i, &h)) continue;
                p = shape_world(item, h.target_x, h.target_y);
                dx = m->cursor.x - p.x; dy = m->cursor.y - p.y;
                if (dx * dx + dy * dy <= best) { hit = i; best = dx * dx + dy * dy; }
            }
            m->shape_mirror_point = GRCEM_NONE;
            if (hit >= 0) {
                m->shape_point = hit;
                if (in->held & GRCEM_R) {
                    grCustomEditModelGetShapeHandle(m, hit, &h);
                    m->shape_mirror_point = h.mirror;
                    if (m->shape_mirror_point < 0) {
                        error(r, GRCEM_NO_MIRROR); return;
                    }
                }
                shape_cursor(m); begin(m); m->hold = GRCEM_HOLD_SHAPE;
            }
        }
    }
    smooth_cursor(m, in, mod, r);
    if (m->hold == GRCEM_HOLD_SHAPE) {
        x = !!(in->held & GRCEM_RIGHT) - !!(in->held & GRCEM_LEFT);
        y = !!(in->held & GRCEM_UP) - !!(in->held & GRCEM_DOWN);
        pulses = repeat(&m->navigation, x, y, mod, in->dt);
        if (pulses) snap_clear(m);
        step = mod < 0 ? 0.25f : 1.0f;
        for (i = 0; i < pulses; ++i) {
            m->cursor.x = mod > 0 ? next_boundary(m->cursor.x, x, 5.0f) : m->cursor.x + x * step;
            m->cursor.y = mod > 0 ? next_boundary(m->cursor.y, y, 5.0f) : m->cursor.y + y * step;
        }
        m->cursor = cursor_limit(m, m->cursor);
        p = shape_local(item, m->cursor);
        shape_move(m, m->shape_point, p.x, p.y, m->shape_mirror_point >= 0, r);
        if (r->error != GRCEM_OK) shape_cursor(m);
        else if (m->shape_mirror_point == m->shape_point &&
                 grCustomEditModelGetShapeHandle(m, m->shape_point, &h)) {
            /* A self-mirrored handle is constrained to its local vertical
             * axis. Keep raw motion along that axis so slow input can leave
             * a magnet; discard only the blocked perpendicular residual. */
            p = shape_world(item, h.target_x, h.target_y);
            if (snap_distance(p, m->cursor) > EPS)
                m->snap_flags = m->snap_label = 0;
            m->cursor = p;
            p = rotate(0, 1, item->rotation);
            residual = m->snap_offset.x * p.x + m->snap_offset.y * p.y;
            m->snap_offset.x = residual * p.x;
            m->snap_offset.y = residual * p.y;
        }
    }
    r->events |= GRCEM_EVENT_VIEW;
}
static void process(GrCustomEditModel* m, const GrCustomEditModelInput* in,
                      GrCustomEditModelResult* r)
{
    unsigned int held = in->held, pressed = held & ~m->previous_held;
    unsigned int released = m->previous_held & ~held;
    unsigned int actions = m->chord_pending & released;
    unsigned int action_modifiers = m->chord_modifiers | (held & (GRCEM_L | GRCEM_R));
    int mod = modifier(held), x, y, pulses, index, help_before, help_cancel;
    float cx = c_axis(in->cstick_x), cy = c_axis(in->cstick_y);
    int corner = m->hold == GRCEM_HOLD_CORNER || m->hold == GRCEM_HOLD_ORBIT;
    m->chord_pending &= held;
    if (m->chord_pending) m->chord_modifiers |= held & (GRCEM_L | GRCEM_R);
    else m->chord_modifiers = 0;
    /* A completed Z chord owns both release orders. Neither releasing Z
     * first nor releasing the other button first can fire the bare action. */
    if (held & GRCEM_Z) {
        m->chord_pending = m->chord_modifiers = 0;
        actions = 0;
    }
    x = !!(held & GRCEM_RIGHT) - !!(held & GRCEM_LEFT);
    y = !!(held & GRCEM_UP) - !!(held & GRCEM_DOWN);
    if (m->mode == GRCEM_PROPERTIES) {
        properties_input(m, in, pressed, r); return;
    }
    if (!(held & DPAD)) { memset(&m->dpad, 0, sizeof(m->dpad)); m->layout_latch = 0; }
    if (!(held & GRCEM_Z)) m->layout_latch = 0;
    help_before = m->help_open;
    if (pressed & GRCEM_Z) m->help_from_editor = !help_before;
    /* A Z gesture begun in the editor can become a modifier chord even after
     * its preview appears. A completed tap instead gives latched help ownership
     * of X/Y/Start/B. Canceled chords never latch help on their release. */
    help_cancel = (held & GRCEM_Z) && m->help_from_editor &&
        ((held & (GRCEM_A | GRCEM_B | GRCEM_X | GRCEM_Y |
                  GRCEM_L | GRCEM_R | DPAD)) ||
         ((m->mode == GRCEM_CANVAS || m->mode == GRCEM_DRAFT) && (cx || cy)));
    m->help_open = grCustomHelpUpdate(&m->help, held & GRCEM_Z,
                                    in->dt, help_cancel);
    if (!help_before && m->help_open) {
        dpad_rollback(m);
        commit(m, r);
        reset_transient(m);
        m->b_pending = 0;
        r->events |= GRCEM_EVENT_VIEW;
    }
    if (help_before && !m->help_open && !help_cancel) return;
    if (m->help_open) {
        if ((pressed & GRCEM_Y) && m->mode == GRCEM_SHAPE && !m->shape_surface_mode) {
            grCustomEditModelSetShapeStretch(m, !m->shape_stretch, r);
            return;
        }
        if (pressed & GRCEM_X) {
            m->snap_enabled = !m->snap_enabled;
            snap_clear(m);
            r->events |= GRCEM_EVENT_VIEW;
            return;
        }
        if (pressed & GRCEM_START) {
            commit(m, r);
            reset_transient(m);
            m->help_open = grCustomHelpUpdate(&m->help, held & GRCEM_Z, 0, 1);
            r->events |= GRCEM_EVENT_RESET_STAGE | GRCEM_EVENT_VIEW;
            return;
        }
        if (pressed & GRCEM_B) {
            m->help_open = grCustomHelpUpdate(&m->help, held & GRCEM_Z, 0, 1);
            m->b_pending = 0;
            m->b_consumed = 1;
            r->events |= GRCEM_EVENT_VIEW;
        }
        return;
    }
    if ((held & (GRCEM_Z | GRCEM_A)) == (GRCEM_Z | GRCEM_A) &&
        (pressed & (GRCEM_Z | GRCEM_A)) &&
        !(held & (GRCEM_L | GRCEM_R | GRCEM_X | GRCEM_Y | DPAD)) &&
        !m->gesture_active &&
        (m->mode == GRCEM_CANVAS || m->mode == GRCEM_DRAFT)) {
        properties_begin(m, r); return;
    }
    if ((held & (GRCEM_Z | GRCEM_L)) != (GRCEM_Z | GRCEM_L)) m->level_latch = 0;
    if ((pressed & GRCEM_Z) && m->dpad.applications) {
        dpad_rollback(m);
        memset(&m->dpad, 0, sizeof(m->dpad));
    }
    if ((released & GRCEM_A) && m->hold != GRCEM_HOLD_NONE) {
        if (m->hold == GRCEM_HOLD_MARQUEE) marquee(m, in->units_per_pixel);
        commit(m, r);
        reset_transient(m);
        corner = 0;
    }
    if (!cx && m->c_active && m->mode != GRCEM_BOUNDS) {
        m->c_active = 0;
        m->snap_angle_offset = 0; m->snap_flags = m->snap_label = 0;
        if (m->hold == GRCEM_HOLD_NONE) commit(m, r);
    }
    if (pressed & GRCEM_START) {
        change_mode(m, GRCEM_CANVAS, r);
        r->events |= GRCEM_EVENT_SAVE_PLAY;
        return;
    }
    if ((held & (GRCEM_R | GRCEM_Y)) == (GRCEM_R | GRCEM_Y) &&
        (pressed & (GRCEM_R | GRCEM_Y)) && !(held & (GRCEM_Z | GRCEM_L)) &&
        (m->mode == GRCEM_CANVAS || m->mode == GRCEM_SHAPE)) {
        if (m->mode == GRCEM_SHAPE) change_mode(m, GRCEM_CANVAS, r);
        else grCustomEditModelEnterShape(m, r);
        return;
    }
    if (m->mode == GRCEM_SHAPE) {
        shape_input(m, in, pressed, released, actions, action_modifiers, mod, r); return;
    }
    if ((held & (GRCEM_Z | GRCEM_R)) == (GRCEM_Z | GRCEM_R) &&
        (pressed & (GRCEM_Z | GRCEM_R)) && !(held & DPAD) &&
        (m->mode == GRCEM_CANVAS || m->mode == GRCEM_ROUTE)) {
        if (m->mode == GRCEM_ROUTE) change_mode(m, GRCEM_CANVAS, r);
        else if (route_item(m)) {
            change_mode(m, GRCEM_ROUTE, r);
            m->motion_point = 0; route_cursor(m, route_item(m));
        } else error(r, GRCEM_UNSUPPORTED);
        return;
    }
    if (m->mode == GRCEM_ROUTE) {
        route_input(m, in, pressed, released, actions, mod, r);
        return;
    }
    if (m->mode == GRCEM_CATALOG) {
        if (held & GRCEM_Z) return;
        if (pressed & GRCEM_B) { bare_b(m, r); return; }
        if (pressed & GRCEM_Y) {
            m->catalog_all = !m->catalog_all;
            m->catalog_index = 0;
            memset(&m->dpad, 0, sizeof(m->dpad));
            memset(&m->navigation, 0, sizeof(m->navigation));
            r->events |= GRCEM_EVENT_VIEW;
            return;
        }
        if (pressed & GRCEM_L) {
            m->catalog_category = (m->catalog_category + 6) % 7;
            m->catalog_index = 0;
            memset(&m->dpad, 0, sizeof(m->dpad));
        } else if (pressed & GRCEM_R) {
            m->catalog_category = (m->catalog_category + 1) % 7;
            m->catalog_index = 0;
            memset(&m->dpad, 0, sizeof(m->dpad));
        }
        if (pressed & GRCEM_X) {
            index = catalog_current(m);
            if (index < 0) error(r, GRCEM_UNSUPPORTED);
            else catalog_favorite(m, index, r);
            catalog_current(m);
        }
        if (pressed & GRCEM_A) { draft_begin(m, r); return; }
        if (x || y) dpad_input(m, x, y, 0, in->dt, r);
        else {
            x = absf(in->stick_x) >= (m->navigation.x ? 0.34f : 0.52f) ? signf(in->stick_x) : 0;
            y = absf(in->stick_y) >= (m->navigation.y ? 0.34f : 0.52f) ? signf(in->stick_y) : 0;
            pulses = repeat(&m->navigation, x, y, 0, in->dt);
            m->catalog_index += pulses * (x - y * 6);
            catalog_current(m);
        }
        return;
    }
    /* B is deferred until release so B-first and shoulder-first both resolve
     * as a single history command, without deselecting before undo/redo. */
    if (!(held & GRCEM_Z) && (held & GRCEM_B) && !m->b_consumed) {
        m->b_pending = 1;
        if (mod && m->mode != GRCEM_DRAFT) {
            history_action(m, mod > 0, r);
            m->b_pending = 0; m->b_consumed = 1;
        }
        return;
    }
    if (released & GRCEM_B) {
        if (m->b_pending) bare_b(m, r);
        m->b_pending = m->b_consumed = 0;
        if ((released & GRCEM_Z) && m->hold == GRCEM_HOLD_NONE) commit(m, r);
        return;
    }
    if (m->mode == GRCEM_SPAWNS) {
        if (!(held & GRCEM_Z)) spawns_input(m, in, pressed, mod, r);
        return;
    }
    if ((held & GRCEM_Z) && m->mode != GRCEM_BOUNDS) {
        if ((held & GRCEM_L) && !m->level_latch) {
            level(m, r); m->level_latch = 1;
        }
        if (!m->layout_latch && (x || y > 0)) {
            align(m, x < 0 ? 0 : y > 0 ? 1 : 2, r);
            m->layout_latch = 1;
        }
        /* Removed property chords are inert; a B-first chord must not leak
         * into the deferred deselect/back action on release. */
        if (held & GRCEM_B) { m->b_pending = 0; m->b_consumed = 1; }
        m->velocity.x = m->velocity.y = 0.0f;
        m->c_active = 0;
        return;
    }
    if (released & GRCEM_Z) {
        memset(&m->surface_repeat, 0, sizeof(m->surface_repeat));
        if (m->hold == GRCEM_HOLD_NONE) commit(m, r);
    }
    if (m->mode == GRCEM_BOUNDS) {
        if (pressed & GRCEM_A) { change_mode(m, GRCEM_CANVAS, r); return; }
        if (pressed & GRCEM_X) {
            commit(m, r); begin(m); m->stage.blast = m->default_blast; commit(m, r);
        }
        bounds_input(m, in, mod, r);
        return;
    }
    if (m->mode == GRCEM_DRAFT) {
        defer_chord_action(m, held, pressed, GRCEM_A);
        if (actions & GRCEM_A) { draft_place(m, r); return; }
        if (x || y) dpad_input(m, x, y, mod, in->dt, r);
        if ((pressed | released) & GRCEM_X) m->velocity.x = m->velocity.y = 0.0f;
        smooth_cursor(m, in, mod, r);
        c_rotate(m, cx, mod, in->dt, r);
        return;
    }
    if ((pressed & GRCEM_Y) && mod < 0) {
        change_mode(m, GRCEM_SPAWNS, r);
        sync_spawn_cursor(m);
        return;
    }
    if (pressed & GRCEM_A) {
        if (mod < 0) { change_mode(m, GRCEM_BOUNDS, r); return; }
        if (mod > 0) { change_mode(m, GRCEM_CATALOG, r); return; }
        begin_selection(m, in->units_per_pixel, r);
        corner = m->hold == GRCEM_HOLD_CORNER;
    }
    if (corner) {
        if ((held & GRCEM_X) && m->hold != GRCEM_HOLD_ORBIT) {
            m->hold = GRCEM_HOLD_ORBIT; corner_rebase(m);
        } else if (!(held & GRCEM_X) && m->hold == GRCEM_HOLD_ORBIT) {
            m->hold = GRCEM_HOLD_CORNER; corner_rebase(m);
        }
    } else if ((pressed & GRCEM_X) && !(held & GRCEM_L)) {
        duplicate(m, mod > 0, r); return;
    }
    if ((pressed & GRCEM_Y) && !(held & GRCEM_L)) { delete_selection(m, r); return; }
    if ((x || y) && (m->hold == GRCEM_HOLD_BODY || corner))
        dpad_input(m, x, y, mod, in->dt, r);
    smooth_cursor(m, in, mod, r);
    if (m->hold == GRCEM_HOLD_MARQUEE) marquee(m, in->units_per_pixel);
    if (!corner && m->hold != GRCEM_HOLD_MARQUEE) c_rotate(m, cx, mod, in->dt, r);
}
void grCustomEditModelStep(GrCustomEditModel* m,
    const GrCustomEditModelInput* in, GrCustomEditModelResult* r)
{
    GrCustomEditModelPoint cursor;
    GrCustomEditModelMode mode;
    GrCustomEditModelHold hold;
    int help, i;
    if (!r) return;
    result_init(r);
    if (!m || !in || !finitef(in->dt) || in->dt < 0.0f || in->dt > 1.0f ||
        !finitef(in->units_per_pixel) || in->units_per_pixel <= 0.0f ||
        in->units_per_pixel > 10000.0f ||
        !finitef(in->stick_x) || !finitef(in->stick_y) ||
        !finitef(in->cstick_x) || !finitef(in->cstick_y) ||
        absf(in->stick_x) > 1.0f || absf(in->stick_y) > 1.0f ||
        absf(in->cstick_x) > 1.0f || absf(in->cstick_y) > 1.0f) {
        r->error = GRCEM_BAD_ARGUMENT; return;
    }
    m->work = m->stage;
    m->snap_units = in->units_per_pixel;
    m->snap_bypass = !!(in->held & GRCEM_L);
    if (!snap_allowed(m)) snap_clear(m);
    cursor = m->cursor; mode = m->mode; hold = m->hold; help = m->help_open;
    process(m, in, r);
    m->cursor = cursor_limit(m, m->cursor);
    if (transaction_overflow(m, r)) return;
    m->previous_held = in->held;
    m->hovered = cursor_hit_test(m, in->units_per_pixel);
    m->dirty = !stage_equal(&m->stage, &m->saved);
    if (!stage_equal(&m->work, &m->stage)) r->events |= GRCEM_EVENT_CHANGED;
    if (m->work.primary != m->stage.primary ||
        memcmp(m->work.selected, m->stage.selected, sizeof(m->stage.selected)))
        r->events |= GRCEM_EVENT_SELECTION;
    if (cursor.x != m->cursor.x || cursor.y != m->cursor.y || mode != m->mode ||
        hold != m->hold || help != m->help_open || m->mode != GRCEM_CANVAS ||
        (in->held & GRCEM_Z) || (m->work.primary != m->stage.primary))
        r->events |= GRCEM_EVENT_VIEW;
    /* No runtime writes are implied by VIEW alone. Drafts and navigation do
     * not dirty the stage, allocate clones, or consume history. */
    for (i = 0; i < r->created_count; ++i)
        if (r->created[i] >= m->stage.count) { r->error = GRCEM_BAD_ITEM; break; }
}
const char* grCustomEditModelErrorString(GrCustomEditModelError e)
{
    static const char* const names[] = {
        "OK", "Invalid input or configuration", "Invalid item", "Invalid blast bounds",
        "Runtime component or clone capacity reached", "No selection",
        "No unambiguous owning base", "Selection has mixed owners",
        "Cannot mirror a base", "Already on the mirror axis",
        "Unsupported component or property", "No history", "Stage needs at least one item",
        "Transform exceeds editable bounds", "Shape would fold or collapse",
        "No matching mirror point", "Original outline points cannot be deleted",
        "Base ledges and underside are protected",
        "Reset Shape to restore this base before editing",
        "The base top must remain a playable floor"
    };
    if ((int) e < 0 || (int) e >= (int) (sizeof(names) / sizeof(names[0])))
        return "Unknown model error";
    return names[(int) e];
}
