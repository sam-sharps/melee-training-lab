#include "grcustomshapecollision.h"
#include <string.h>

#define SHAPE_FLOAT_MAX 3.402823466e+38F
/* Most original outline lines cross only a few cage cells. Longer chains keep
 * the complete splitter below; this is a bounded reuse limit, not geometry. */
#define SOURCE_PLAN_LINES 32
#define SOURCE_PLAN_SEGMENTS 16
typedef struct SourceLinePlan {
    float endpoints[4], cuts[SOURCE_PLAN_SEGMENTS + 1];
    unsigned char cells[SOURCE_PLAN_SEGMENTS], count;
} SourceLinePlan;
typedef struct SourcePlanCache {
    unsigned short point_count, triangle_count;
    float source[GRCES_MAX_POINTS][2];
    GrCustomEditShapeTriangle triangles[GRCES_MAX_TRIANGLES];
    SourceLinePlan lines[SOURCE_PLAN_LINES];
    unsigned int next;
} SourcePlanCache;
static SourcePlanCache source_plans;
/* Prepare proves the owned source key once. An older interleaved context still
 * works through the uncached path; no cached pointer is ever dereferenced. */
static const GrCustomShapeCollisionContext* source_plan_context;

static void prepare_source_plans(const GrCustomShapeCollisionContext* context)
{
    const GrCustomEditShape* shape = &context->shape;
    unsigned int i;
    int equal = source_plans.point_count == shape->point_count &&
        source_plans.triangle_count == shape->triangle_count;
    for (i = 0; equal && i < shape->point_count; ++i)
        if (memcmp(source_plans.source[i], &shape->points[i].source_x,
            sizeof(source_plans.source[i])) != 0) equal = 0;
    if (equal && memcmp(source_plans.triangles, shape->triangles,
        shape->triangle_count * sizeof(shape->triangles[0])) != 0) equal = 0;
    if (!equal) {
        source_plans.point_count = shape->point_count;
        source_plans.triangle_count = shape->triangle_count;
        for (i = 0; i < shape->point_count; ++i)
            memcpy(source_plans.source[i], &shape->points[i].source_x,
                sizeof(source_plans.source[i]));
        memcpy(source_plans.triangles, shape->triangles,
            shape->triangle_count * sizeof(shape->triangles[0]));
        for (i = 0; i < SOURCE_PLAN_LINES; ++i) source_plans.lines[i].count = 0;
        source_plans.next = 0;
    }
    source_plan_context = context;
}

static int finite_value(float x)
{ return x == x && x <= SHAPE_FLOAT_MAX && x >= -SHAPE_FLOAT_MAX; }
static double magnitude(double x) { return x < 0 ? -x : x; }
static double cross(double ax, double ay, double bx, double by)
{ return ax * by - ay * bx; }
static int add_cut(float* cuts, int* count, double value)
{
    int at, i;
    float t;
    if (value <= 0 || value >= 1) return 1;
    t = (float) value;
    for (at = 0; at < *count; ++at) {
        if (magnitude((double) cuts[at] - t) <= GRCES_EPSILON) return 1;
        if (cuts[at] > t) break;
    }
    if (*count == GR_CUSTOM_SHAPE_COLLISION_MAX_SEGMENTS + 1) return 0;
    for (i = *count; i > at; --i) cuts[i] = cuts[i - 1];
    cuts[at] = t; ++*count; return 1;
}
static int edge_cuts(float* cuts, int* count,
    double x0, double y0, double dx, double dy,
    const GrCustomEditShapePoint* a, const GrCustomEditShapePoint* b)
{
    double ex = (double) b->source_x - a->source_x;
    double ey = (double) b->source_y - a->source_y;
    double qx = (double) a->source_x - x0, qy = (double) a->source_y - y0;
    double determinant = cross(dx, dy, ex, ey), t, u;
    if (determinant != 0) {
        t = cross(qx, qy, ex, ey) / determinant;
        u = cross(qx, qy, dx, dy) / determinant;
        if (u < -GRCES_EPSILON || u > 1 + GRCES_EPSILON) return 1;
        return add_cut(cuts, count, t);
    }
    /* A collinear source edge can contain a control at which the neighboring
     * affine changes. Include both endpoint parameters, once each. */
    if (cross(qx, qy, dx, dy) != 0) return 1;
    if (magnitude(dx) >= magnitude(dy)) {
        t = qx / dx; u = ((double) b->source_x - x0) / dx;
    } else {
        t = qy / dy; u = ((double) b->source_y - y0) / dy;
    }
    return add_cut(cuts, count, t) && add_cut(cuts, count, u);
}
static int make_segment(const GrCustomEditShape* shape,
    const GrCustomShapeCollisionContext* context, unsigned int cell,
    float x0, float y0, float x1, float y1, float t0, float t1,
    GrCustomShapeCollisionSegment* segment)
{
    float temporary[6], sx, sy;
    const float* affine;
    int i;
    if (context) {
        if (!context->affine_valid[cell]) return 0;
        affine = context->affine[cell];
    } else {
        if (!grCustomEditShapeCellAffine(shape, cell, temporary)) return 0;
        affine = temporary;
    }
    segment->t0 = t0; segment->t1 = t1;
    sx = x0 + (x1 - x0) * t0; sy = y0 + (y1 - y0) * t0;
    segment->x0 = affine[0] * sx + affine[1] * sy + affine[2];
    segment->y0 = affine[3] * sx + affine[4] * sy + affine[5];
    sx = x0 + (x1 - x0) * t1; sy = y0 + (y1 - y0) * t1;
    segment->x1 = affine[0] * sx + affine[1] * sy + affine[2];
    segment->y1 = affine[3] * sx + affine[4] * sy + affine[5];
    segment->jacobian[0] = affine[0]; segment->jacobian[1] = affine[1];
    segment->jacobian[2] = affine[3]; segment->jacobian[3] = affine[4];
    if (!finite_value(segment->x0) || !finite_value(segment->y0) ||
        !finite_value(segment->x1) || !finite_value(segment->y1)) return 0;
    for (i = 0; i < 4; ++i) if (!finite_value(segment->jacobian[i])) return 0;
    return 1;
}
static int split_lines(const GrCustomEditShape* shape,
    const GrCustomShapeCollisionContext* context,
    float x0, float y0, float x1, float y1,
    GrCustomShapeCollisionSegment* out, unsigned int capacity)
{
    float cuts[GR_CUSTOM_SHAPE_COLLISION_MAX_SEGMENTS + 1];
    float endpoints[4];
    unsigned char cells[GR_CUSTOM_SHAPE_COLLISION_MAX_SEGMENTS];
    GrCustomShapeCollisionSegment segment;
    const SourceLinePlan* plan = 0;
    double dx = (double) x1 - x0, dy = (double) y1 - y0;
    int count = 2, i, j;
    if (!finite_value(x0) || !finite_value(y0) ||
        !finite_value(x1) || !finite_value(y1)) return -1;
    if (shape && (x0 < 0 || x0 > 1 || y0 < 0 || y0 > 1 ||
        x1 < 0 || x1 > 1 || y1 < 0 || y1 > 1)) return -1;
    if (x0 == x1 && y0 == y1) return 0;
    if (!out || !capacity) return -1;
    if (!shape) {
        segment.t0 = 0; segment.t1 = 1;
        segment.x0 = x0; segment.y0 = y0; segment.x1 = x1; segment.y1 = y1;
        segment.jacobian[0] = segment.jacobian[3] = 1;
        segment.jacobian[1] = segment.jacobian[2] = 0;
        *out = segment; return 1;
    }
    endpoints[0] = x0; endpoints[1] = y0;
    endpoints[2] = x1; endpoints[3] = y1;
    if (context && context == source_plan_context) {
        for (i = 0; i < SOURCE_PLAN_LINES; ++i) {
            const SourceLinePlan* candidate = &source_plans.lines[i];
            if (candidate->count && !memcmp(candidate->endpoints, endpoints,
                sizeof(endpoints))) { plan = candidate; break; }
        }
    }
    if (plan) {
        count = plan->count + 1;
        memcpy(cuts, plan->cuts, count * sizeof(cuts[0]));
        memcpy(cells, plan->cells, plan->count);
    } else {
        cuts[0] = 0; cuts[1] = 1;
        /* Preserve every directed occurrence and its order. Reversing a nearly
         * parallel edge can round across add_cut's epsilon boundary, so an
         * undirected-edge deduplication changes segment/capacity behavior. */
        for (i = 0; i < shape->triangle_count; ++i) {
            const GrCustomEditShapeTriangle* triangle = &shape->triangles[i];
            unsigned char ids[3];
            ids[0] = triangle->a; ids[1] = triangle->b; ids[2] = triangle->c;
            for (j = 0; j < 3; ++j) {
                if (!edge_cuts(cuts, &count, x0, y0, dx, dy,
                    &shape->points[ids[j]], &shape->points[ids[(j + 1) % 3]])) return -1;
            }
        }
    }
    if ((unsigned int) (count - 1) > capacity) return -1;
    /* Preflight before writing: malformed/overflowing transforms cannot leave
     * a partially emitted collision chain in the caller's arena. */
    for (i = 0; i < count - 1; ++i) {
        int cell;
        if (plan) cell = cells[i];
        else {
            float mid = (cuts[i] + cuts[i + 1]) * 0.5f;
            float sx = x0 + (x1 - x0) * mid, sy = y0 + (y1 - y0) * mid;
            cell = grCustomEditShapeFindCell(shape, sx, sy, 0);
        }
        if (cell < 0 || !make_segment(shape, context, (unsigned int) cell,
            x0, y0, x1, y1, cuts[i], cuts[i + 1], &segment)) return -1;
        cells[i] = (unsigned char) cell;
    }
    if (!plan && context && context == source_plan_context &&
        count - 1 <= SOURCE_PLAN_SEGMENTS) {
        SourceLinePlan* saved = &source_plans.lines[source_plans.next];
        source_plans.next = (source_plans.next + 1) % SOURCE_PLAN_LINES;
        memcpy(saved->endpoints, endpoints, sizeof(endpoints));
        memcpy(saved->cuts, cuts, count * sizeof(cuts[0]));
        memcpy(saved->cells, cells, count - 1);
        saved->count = (unsigned char) (count - 1);
    }
    for (i = 0; i < count - 1; ++i) {
        make_segment(shape, context, cells[i], x0, y0, x1, y1,
            cuts[i], cuts[i + 1], &segment);
        out[i] = segment;
    }
    return count - 1;
}

int grCustomShapeCollisionPrepare(GrCustomShapeCollisionContext* context,
    const GrCustomEditShape* shape)
{
    unsigned int i;
    source_plan_context = 0;
    if (!context) return 0;
    context->valid = context->has_shape = 0;
    if (shape) {
        if (!grCustomEditShapeValidate(shape)) return 0;
        context->shape = *shape;
        context->has_shape = 1;
        for (i = 0; i < shape->triangle_count; ++i) {
            /* A finite cage can still overflow an affine. Keep that cell's
             * failure local: a line which does not visit it remains valid. */
            context->affine_valid[i] = grCustomEditShapeCellAffine(shape, i,
                context->affine[i]) != 0;
        }
        prepare_source_plans(context);
    }
    context->valid = 1;
    return 1;
}

int grCustomShapeCollisionSplitPrepared(const GrCustomShapeCollisionContext* context,
    float x0, float y0, float x1, float y1,
    GrCustomShapeCollisionSegment* out, unsigned int capacity)
{
    if (!context || !context->valid) return -1;
    return split_lines(context->has_shape ? &context->shape : 0, context,
        x0, y0, x1, y1, out, capacity);
}

int grCustomShapeCollisionSplit(const GrCustomEditShape* shape,
    float x0, float y0, float x1, float y1,
    GrCustomShapeCollisionSegment* out, unsigned int capacity)
{
    if (!finite_value(x0) || !finite_value(y0) ||
        !finite_value(x1) || !finite_value(y1)) return -1;
    if (shape && !grCustomEditShapeValidate(shape)) return -1;
    return split_lines(shape, 0, x0, y0, x1, y1, out, capacity);
}
