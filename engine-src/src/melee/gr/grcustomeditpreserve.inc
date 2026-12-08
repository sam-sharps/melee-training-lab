/* Bounded edit-time preservation. Included after the model's host/target math
 * adapters. No allocations or renderer changes. Generated supports carry an
 * explicit edit role so they never become authored grips after a reload. */
#define GRCEP_MAX_EDGES (GRCES_MAX_TRIANGLES * 3)
#define GRCEP_LOCAL_STEPS 5

typedef struct GrCustomPreserveEdge {
    unsigned char a, b;
    float weight;
} GrCustomPreserveEdge;

static float grcep_abs(float x)
{
    return x < 0 ? -x : x;
}
static int grcep_finite(float x)
{
    return x == x && x <= 3.402823466e+38F && x >= -3.402823466e+38F;
}
static float grcep_tangent(const GrCustomEditShapePoint* p, int axis)
{
    return axis ? p->source_y : p->source_x;
}
static int grcep_mirror(const GrCustomEditShape* s, unsigned int point)
{
    int exact = grCustomEditShapeFindMirror(s, point), found = -1, i;
    float x = 1 - s->points[point].source_x, y = s->points[point].source_y;
    if (exact >= 0)
        return exact;
    for (i = 0; i < s->point_count; ++i)
        if (grcep_abs(s->points[i].source_x - x) <= .0001f &&
            grcep_abs(s->points[i].source_y - y) <= .0001f) {
            if (found >= 0)
                return -2;
            found = i;
        }
    return found;
}
static int grcep_arguments(const GrCustomEditShape* s, unsigned int point,
                           int mirror, int axis)
{
    return s && s->point_count >= 4 && s->point_count <= GRCES_MAX_POINTS &&
           point < s->point_count && mirror >= -1 && mirror < s->point_count &&
           (axis == 0 || axis == 1);
}
static int grcep_add_source(GrCustomEditShape* s, float tangent, float across,
                            int axis)
{
    return grCustomEditShapeEnsureSource(s, axis ? across : tangent,
                                         axis ? tangent : across, NULL);
}
static int grcep_section(GrCustomEditShape* s, float tangent, int axis)
{
    float crossings[GRCES_MAX_POINTS];
    int count = 2, i, j, k, status;
    crossings[0] = 0;
    crossings[1] = 1;
    /* Collect from the old topology first. Inserting while scanning would
     * revisit split edges and make capacity depend on triangle order. */
    for (i = 0; i < s->triangle_count; ++i) {
        const GrCustomEditShapeTriangle* t = &s->triangles[i];
        unsigned char ids[3];
        ids[0] = t->a;
        ids[1] = t->b;
        ids[2] = t->c;
        for (j = 0; j < 3; ++j) {
            const GrCustomEditShapePoint *a = &s->points[ids[j]],
                                         *b = &s->points[ids[(j + 1) % 3]];
            float at = grcep_tangent(a, axis), bt = grcep_tangent(b, axis);
            float f, across;
            if ((at < tangent && bt < tangent) ||
                (at > tangent && bt > tangent) || at == bt)
                continue;
            f = (tangent - at) / (bt - at);
            across = axis ? a->source_x + f * (b->source_x - a->source_x)
                          : a->source_y + f * (b->source_y - a->source_y);
            if (across < 0)
                across = 0;
            if (across > 1)
                across = 1;
            for (k = 0; k < count; ++k)
                if (grcep_abs(crossings[k] - across) <= GRCES_EPSILON)
                    break;
            if (k == count) {
                if (count == GRCES_MAX_POINTS)
                    return -1;
                crossings[count++] = across;
            }
        }
    }
    for (i = 0; i < count; ++i) {
        status = grcep_add_source(s, tangent, crossings[i], axis);
        if (status != 1)
            return status;
    }
    return 1;
}
static int grcep_prepare_pinned(GrCustomEditShape* s, unsigned int point,
                                int mirror, int axis, int thin,
                                const unsigned char* fixed)
{
    GrCustomEditShape candidate;
    int status, i, count;
    if (!grcep_arguments(s, point, mirror, axis) ||
        !grCustomEditShapeValidate(s))
        return 0;
    candidate = *s;
    /* Fixing another thin handle needs its full source column represented.
     * Otherwise a triangle can bridge that handle and fold as its neighbor
     * moves. Subdivide every existing column without changing the old field.
     */
    if (thin && !axis)
        for (i = 0; i < s->point_count; ++i) {
            status = grcep_section(&candidate, s->points[i].source_x, 0);
            if (status != 1)
                return status;
        }
    status = grcep_section(&candidate, grcep_tangent(&s->points[point], axis),
                           axis);
    if (status != 1)
        return status;
    if (mirror >= 0 && mirror != (int)point) {
        status = grcep_section(&candidate,
                               grcep_tangent(&s->points[mirror], axis), axis);
        if (status != 1)
            return status;
    }
    /* Free mirrored controls need reciprocal supports even when the source
     * diagonal is not symmetric. Fixed unselected controls have zero
     * displacement, so they need no reflected copy or extra cage capacity. */
    if (mirror >= 0) {
        count = candidate.point_count;
        for (i = 0; i < count; ++i) {
            int other = grcep_mirror(&candidate, (unsigned int)i);
            float reflected_x = 1.0f - candidate.points[i].source_x;
            if (other == -2 ||
                (other >= 0 &&
                 grcep_mirror(&candidate, (unsigned int)other) != i))
                return 0;
            if (other >= 0 || (fixed && i < s->point_count && fixed[i] &&
                i != (int)point && i != mirror))
                continue;
            if (!axis) {
                /* Imported reciprocal outline points can differ from exact
                 * reflection by 1e-4. Keep supports on their real section:
                 * a second, almost coincident column creates sliver cells. */
                float a = s->points[point].source_x;
                float b = s->points[mirror].source_x;
                if (grcep_abs(reflected_x - a) <= .0001f)
                    reflected_x = a;
                else if (grcep_abs(reflected_x - b) <= .0001f)
                    reflected_x = b;
            }
            status = grCustomEditShapeEnsureSource(
                &candidate, reflected_x, candidate.points[i].source_y, NULL);
            if (status != 1)
                return status;
        }
    }
    for (i = s->point_count; i < candidate.point_count; ++i)
        grCustomEditShapeSetHelper(&candidate, (unsigned int)i, 1);
    *s = candidate;
    return 1;
}
int grCustomEditPreservePrepare(GrCustomEditShape* s, unsigned int point,
                                int mirror, int axis, int thin)
{
    return grcep_prepare_pinned(s,point,mirror,axis,thin,NULL);
}
/* Thin platforms carry only the selected source column and its reflected
 * partner. Other columns are immutable constraints, including old bends. */
static void grcep_transport(const GrCustomEditShape* rest, unsigned int point,
                            int mirror, float dx, float dy,
                            GrCustomEditShape* result)
{
    float a = rest->points[point].source_x;
    float b = mirror >= 0 ? rest->points[mirror].source_x : a;
    int i;
    for (i = 0; i < rest->point_count; ++i) {
        float t = rest->points[i].source_x;
        float sign = grcep_abs(t - a) <= GRCES_EPSILON                  ? 1
                     : mirror >= 0 && grcep_abs(t - b) <= GRCES_EPSILON ? -1
                                                                        : 0;
        if (!sign)
            continue;
        result->points[i].target_x = rest->points[i].target_x + dx * sign;
        result->points[i].target_y = rest->points[i].target_y + dy;
    }
}
static int grcep_edges(const GrCustomEditShape* s, const float p[][2],
                       GrCustomPreserveEdge* edges, float* diagonal)
{
    unsigned int seen[GRCES_MAX_POINTS][(GRCES_MAX_POINTS + 31) / 32];
    int count = 0, i, j;
    memset(seen, 0, sizeof(seen));
    for (i = 0; i < s->point_count; ++i)
        diagonal[i] = 0;
    for (i = 0; i < s->triangle_count; ++i) {
        unsigned char ids[3];
        ids[0] = s->triangles[i].a;
        ids[1] = s->triangles[i].b;
        ids[2] = s->triangles[i].c;
        for (j = 0; j < 3; ++j) {
            unsigned char a = ids[j], b = ids[(j + 1) % 3];
            float dx, dy, length2, weight;
            if (a > b) {
                unsigned char swap = a;
                a = b;
                b = swap;
            }
            /* Keep the first-seen order and arithmetic, without rescanning
             * every preceding edge for each triangle in a dense cage. */
            if (seen[a][b / 32] & (1U << (b % 32)))
                continue;
            seen[a][b / 32] |= 1U << (b % 32);
            if (count == GRCEP_MAX_EDGES)
                return 0;
            dx = p[a][0] - p[b][0];
            dy = p[a][1] - p[b][1];
            length2 = dx * dx + dy * dy;
            if (!grcep_finite(length2) || length2 <= 0.0000000001f)
                return 0;
            weight = 1.0f / length2;
            edges[count].a = a;
            edges[count].b = b;
            edges[count++].weight = weight;
            diagonal[a] += weight;
            diagonal[b] += weight;
        }
    }
    return count;
}
static void grcep_constraints(float q[][2], const float p[][2],
                              unsigned int point, int mirror, float dx,
                              float dy, const unsigned char* fixed, int count)
{
    int i;
    for (i = 0; i < count; ++i)
        if (fixed[i]) {
            q[i][0] = p[i][0];
            q[i][1] = p[i][1];
        }
    q[point][0] = p[point][0] + (mirror == (int)point ? 0 : dx);
    q[point][1] = p[point][1] + dy;
    if (mirror >= 0 && mirror != (int)point) {
        q[mirror][0] = p[mirror][0] - dx;
        q[mirror][1] = p[mirror][1] + dy;
    }
}
static void grcep_symmetry(float q[][2], const float p[][2], const int* pairs,
                           const unsigned char* fixed, int count)
{
    int i;
    for (i = 0; i < count; ++i) {
        int j = pairs[i];
        if (fixed[i] || (j >= 0 && fixed[j]))
            continue;
        if (j == i)
            q[i][0] = p[i][0];
        else if (j > i) {
            float dx = ((q[i][0] - p[i][0]) - (q[j][0] - p[j][0])) * .5f;
            float dy = ((q[i][1] - p[i][1]) + (q[j][1] - p[j][1])) * .5f;
            q[i][0] = p[i][0] + dx;
            q[j][0] = p[j][0] - dx;
            q[i][1] = p[i][1] + dy;
            q[j][1] = p[j][1] + dy;
        }
    }
}
/* One owned preparation for a gesture's immutable rest field. The local ARAP
 * rotations remain live; only the graph and constrained global system are
 * retained. Mirrored displacement variables minimize the same quadratic with
 * hard symmetry, including asymmetric rest fields and one-fixed partners. */
#define GRCEP_FACTOR_SIZE (GRCES_MAX_POINTS * (GRCES_MAX_POINTS + 1) / 2)
typedef struct GrcepDirectSystem {
    GrCustomEditShape rest;
    unsigned char fixed[GRCES_MAX_POINTS];
    unsigned int point;
    int mirror, axis, ready, usable, dimensions;
    float mx, my;
    float p[GRCES_MAX_POINTS][2], tether[GRCES_MAX_POINTS];
    GrCustomPreserveEdge edges[GRCEP_MAX_EDGES];
    int pairs[GRCES_MAX_POINTS], edge_count;
    signed char group[2][GRCES_MAX_POINTS], sign[2][GRCES_MAX_POINTS];
    int count[2];
    unsigned char vertices[GRCES_MAX_POINTS];
    float factor[2][GRCEP_FACTOR_SIZE], inverse[2][GRCES_MAX_POINTS],
        scale[2][GRCES_MAX_POINTS];
    double constant[2][GRCES_MAX_POINTS], selected[2][2][GRCES_MAX_POINTS];
} GrcepDirectSystem;
static GrcepDirectSystem grcep_direct_cache;
#define grcep_index(i, j) ((i) * ((i) + 1) / 2 + (j))
static int grcep_direct_factor(const GrCustomEditShape* rest,
                               unsigned int point, int mirror, int axis,
                               float mx, float my, const unsigned char* fixed,
                               const int* pairs,
                               const GrCustomPreserveEdge* edges,
                               int edge_count, const float* denominator,
                               const float p[][2])
{
    GrcepDirectSystem* cache = &grcep_direct_cache;
    int i, j, k, e, dim, usable = 1, count = rest->point_count;
    cache->ready = 0;
    cache->usable = 0;
    cache->dimensions = mirror >= 0 ? 2 : 1;
    for (dim = 0; dim < 2; ++dim) {
        float* matrix = cache->factor[dim];
        signed char* group = cache->group[dim];
        signed char* sign = cache->sign[dim];
        int n = 0;
        for (i = 0; i < count; ++i) {
            group[i] = -1;
            sign[i] = 0;
        }
        for (i = 0; i < count; ++i) {
            int pair = mirror >= 0 ? pairs[i] : -1;
            if (fixed[i] || i == (int)point || i == mirror || group[i] >= 0)
                continue;
            if (dim == 0 && pair == i)
                continue;
            group[i] = (signed char)n;
            sign[i] = 1;
            if (!dim)
                cache->vertices[n] = (unsigned char)i;
            if (pair > i && !fixed[pair] && pair != (int)point &&
                pair != mirror) {
                group[pair] = (signed char)n;
                sign[pair] = (signed char)(dim == 0 ? -1 : 1);
            }
            ++n;
        }
        cache->count[dim] = n;
        for (i = 0; i < n; ++i)
            cache->constant[dim][i] = cache->selected[dim][0][i] =
                cache->selected[dim][1][i] = 0;
        for (i = 0; i < count; ++i)
            if (group[i] >= 0 && mirror >= 0)
                cache->constant[dim][group[i]] -=
                    (double)sign[i] * denominator[i] * p[i][dim];
        /* Fill base contribution below using the current physical rest. */
        for (i = 0; i < n * (n + 1) / 2; ++i)
            matrix[i] = 0;
        for (i = 0; i < count; ++i)
            if (group[i] >= 0)
                matrix[grcep_index(group[i], group[i])] += denominator[i];
        for (e = 0; e < edge_count; ++e) {
            int endpoint;
            for (endpoint = 0; endpoint < 2; ++endpoint) {
                int vertex = endpoint ? edges[e].b : edges[e].a;
                int other = endpoint ? edges[e].a : edges[e].b,
                    g = group[vertex];
                if (g < 0)
                    continue;
                if (mirror >= 0 || group[other] < 0)
                    cache->constant[dim][g] +=
                        (double)sign[vertex] * edges[e].weight * p[other][dim];
                if (other == (int)point || other == mirror) {
                    int selected_index = other == (int)point ? 0 : 1;
                    cache->selected[dim][selected_index][g] +=
                        (double)sign[vertex] * edges[e].weight;
                }
            }
        }
        if (dim == 1 && mirror < 0)
            continue;
        for (e = 0; e < edge_count; ++e) {
            int a = edges[e].a, b = edges[e].b, u = group[a], v = group[b];
            float coefficient = edges[e].weight * sign[a] * sign[b];
            if (u < 0 || v < 0)
                continue;
            if (u == v)
                matrix[grcep_index(u, u)] -= 2 * coefficient;
            else
                matrix[grcep_index(u > v ? u : v, u > v ? v : u)] -=
                    coefficient;
        }
        /* Symmetric diagonal scaling bounds the tethered system's condition
         * without an absolute pivot threshold tied to stage units. */
        for (i = 0; i < n; ++i) {
            float diagonal = matrix[grcep_index(i, i)];
            if (!grcep_finite(diagonal) || diagonal <= 0)
                return 0;
            cache->scale[dim][i] = 1.0f / (float)sqrt(diagonal);
            if (!grcep_finite(cache->scale[dim][i]))
                return 0;
        }
        for (i = 0; i < n; ++i)
            for (j = 0; j <= i; ++j)
                matrix[grcep_index(i, j)] =
                    (matrix[grcep_index(i, j)] * cache->scale[dim][i]) *
                    cache->scale[dim][j];
        /* Packed LDL^T. Float storage is bounded; double accumulation limits
         * factor and substitution error without changing visible anchors. */
        for (i = 0; i < n && usable; ++i) {
            double pivot = matrix[grcep_index(i, i)];
            for (j = 0; j < i; ++j) {
                double value = matrix[grcep_index(i, j)];
                for (k = 0; k < j; ++k)
                    value -= (double)matrix[grcep_index(i, k)] *
                             matrix[grcep_index(k, k)] *
                             matrix[grcep_index(j, k)];
                matrix[grcep_index(i, j)] =
                    (float)(value * cache->inverse[dim][j]);
                pivot -= (double)matrix[grcep_index(i, j)] *
                         matrix[grcep_index(i, j)] * matrix[grcep_index(j, j)];
            }
            matrix[grcep_index(i, i)] = (float)pivot;
            cache->inverse[dim][i] = 1.0f / (float)pivot;
            if (!grcep_finite((float)pivot) || pivot <= 0 ||
                !grcep_finite(cache->inverse[dim][i]) ||
                cache->inverse[dim][i] <= 0)
                usable = 0;
        }
    }
    cache->rest = *rest;
    memcpy(cache->fixed, fixed, count);
    cache->point = point;
    cache->mirror = mirror;
    cache->axis = axis;
    cache->mx = mx;
    cache->my = my;
    cache->usable = usable;
    cache->ready = 1;
    return usable;
}

static int grcep_direct_prepare(const GrCustomEditShape* rest,
                                unsigned int point, int mirror, int axis,
                                float mx, float my, const unsigned char* fixed)
{
    GrcepDirectSystem* cache = &grcep_direct_cache;
    float diagonal[GRCES_MAX_POINTS], denominator[GRCES_MAX_POINTS];
    float a = grcep_tangent(&rest->points[point], axis);
    float b = mirror >= 0 ? grcep_tangent(&rest->points[mirror], axis) : a;
    float farthest = 0;
    int i, count = rest->point_count;
    if (cache->ready && cache->point == point && cache->mirror == mirror &&
        cache->axis == axis && cache->mx == mx && cache->my == my &&
        !memcmp(cache->fixed, fixed, count) &&
        grCustomEditShapeEqual(rest, &cache->rest))
        return cache->usable;
    /* A failed preparation must not leave a valid key over partially rebuilt
     * storage. There are no callbacks/reentrant solves while this is owned. */
    cache->ready = cache->usable = 0;
    for (i = 0; i < count; ++i) {
        float t = grcep_tangent(&rest->points[i], axis);
        float d = grcep_abs(t - a), other = grcep_abs(t - b);
        if (other < d)
            d = other;
        cache->tether[i] = d;
        if (d > farthest)
            farthest = d;
        cache->p[i][0] = rest->points[i].target_x * mx;
        cache->p[i][1] = rest->points[i].target_y * my;
        cache->pairs[i] =
            mirror >= 0 ? grcep_mirror(rest, (unsigned int)i) : -1;
        if (mirror >= 0 &&
            (cache->pairs[i] < 0 ||
             grcep_mirror(rest, (unsigned int)cache->pairs[i]) != i)) {
            /* Protected source-edge cuts need not have reflected partners.
             * Their displacement is exactly zero, so they contribute an
             * ordinary fixed boundary, never an unconstrained symmetry DOF. */
            if (!fixed[i] || i == (int)point || i == mirror) return 0;
            cache->pairs[i] = -1;
        }
    }
    cache->edge_count = grcep_edges(rest, cache->p, cache->edges, diagonal);
    if (!cache->edge_count)
        return 0;
    for (i = 0; i < count; ++i) {
        float d = farthest > GRCES_EPSILON ? cache->tether[i] / farthest : 0;
        d *= d;
        d *= d;
        cache->tether[i] = diagonal[i] * (.0025f + .5f * d);
        denominator[i] = diagonal[i] + cache->tether[i];
    }
    return grcep_direct_factor(rest, point, mirror, axis, mx, my, fixed,
                               cache->pairs, cache->edges, cache->edge_count,
                               denominator, cache->p);
}
static int grcep_direct_solve(float q[][2], const float p[][2],
                              const float rhs[][2], int count)
{
    const GrcepDirectSystem* cache = &grcep_direct_cache;
    double reduced[GRCES_MAX_POINTS];
    float work[GRCES_MAX_POINTS][2], solution[GRCES_MAX_POINTS][2];
    int policy, dimension, i, j, k;
    for (policy = 0; policy < cache->dimensions; ++policy) {
        int dimensions = cache->dimensions == 1 ? 2 : 1,
            n = cache->count[policy];
        const float* matrix = cache->factor[policy];
        const signed char* group = cache->group[policy];
        const signed char* sign = cache->sign[policy];
        for (dimension = 0; dimension < dimensions; ++dimension) {
            int dim = cache->dimensions == 1 ? dimension : policy;
            float delta = q[cache->point][dim] - p[cache->point][dim];
            float other = cache->mirror >= 0
                              ? q[cache->mirror][dim] - p[cache->mirror][dim]
                              : 0;
            for (i = 0; i < n; ++i)
                reduced[i] = cache->constant[dim][i] +
                             cache->selected[dim][0][i] * delta +
                             cache->selected[dim][1][i] * other;
            if (cache->dimensions == 1) {
                for (i = 0; i < n; ++i)
                    work[i][dimension] =
                        (float)((reduced[i] + rhs[cache->vertices[i]][dim]) *
                                cache->scale[policy][i]);
            } else {
                for (i = 0; i < count; ++i)
                    if (group[i] >= 0)
                        reduced[group[i]] += (double)sign[i] * rhs[i][dim];
                for (i = 0; i < n; ++i)
                    work[i][dimension] =
                        (float)(reduced[i] * cache->scale[policy][i]);
            }
        }
        if (dimensions == 1)
            for (i = 0; i < n; ++i)
                work[i][1] = 0;
        for (i = 0; i < n; ++i) {
            double x = work[i][0], y = work[i][1];
            for (j = 0; j < i; ++j) {
                double weight = matrix[grcep_index(i, j)];
                x -= weight * work[j][0];
                y -= weight * work[j][1];
            }
            work[i][0] = (float)x;
            work[i][1] = (float)y;
        }
        for (i = n - 1; i >= 0; --i) {
            double x = (double)work[i][0] * cache->inverse[policy][i];
            double y = (double)work[i][1] * cache->inverse[policy][i];
            for (j = i + 1; j < n; ++j) {
                double weight = matrix[grcep_index(j, i)];
                x -= weight * solution[j][0];
                y -= weight * solution[j][1];
            }
            solution[i][0] = (float)x;
            solution[i][1] = (float)y;
            if (!grcep_finite(solution[i][0]) || !grcep_finite(solution[i][1]))
                return 0;
        }
        if (cache->dimensions == 1) {
            for (i = 0; i < n; ++i)
                for (k = 0; k < 2; ++k)
                    q[cache->vertices[i]][k] =
                        solution[i][k] * cache->scale[policy][i];
        } else {
            for (i = 0; i < count; ++i) {
                if (group[i] >= 0)
                    q[i][policy] =
                        p[i][policy] + sign[i] * solution[group[i]][0] *
                                           cache->scale[policy][group[i]];
                else if (!cache->fixed[i] && i != (int)cache->point &&
                         i != cache->mirror)
                    q[i][policy] = p[i][policy];
            }
        }
    }
    return 1;
}

static int grcep_arap(const GrCustomEditShape* rest, unsigned int point,
                      int mirror, float dx, float dy, float mx, float my,
                      int axis, const unsigned char* fixed,
                      GrCustomEditShape* result)
{
    const GrcepDirectSystem* cache = &grcep_direct_cache;
    const GrCustomPreserveEdge* edges = cache->edges;
    const float (*p)[2] = cache->p;
    const float* tether = cache->tether;
    float q[GRCES_MAX_POINTS][2];
    float rotation[GRCES_MAX_POINTS][2], rhs[GRCES_MAX_POINTS][2];
    int i, e, edge_count, iteration, count = rest->point_count;
    if (!grcep_direct_prepare(rest, point, mirror, axis, mx, my, fixed))
        return 0;
    edge_count = cache->edge_count;
    for (i = 0; i < count; ++i) {
        q[i][0] = result->points[i].target_x * mx;
        q[i][1] = result->points[i].target_y * my;
    }
    dx *= mx;
    dy *= my;
    if (mirror >= 0)
        grcep_symmetry(q, p, cache->pairs, fixed, count);
    grcep_constraints(q, p, point, mirror, dx, dy, fixed, count);
    for (iteration = 0; iteration < GRCEP_LOCAL_STEPS; ++iteration) {
        for (i = 0; i < count; ++i)
            rotation[i][0] = rotation[i][1] = 0;
        for (e = 0; e < edge_count; ++e) {
            int u = edges[e].a, v = edges[e].b;
            float px = p[u][0] - p[v][0], py = p[u][1] - p[v][1];
            float qx = q[u][0] - q[v][0], qy = q[u][1] - q[v][1];
            float c = edges[e].weight * (qx * px + qy * py);
            float s = edges[e].weight * (qy * px - qx * py);
            rotation[u][0] += c;
            rotation[v][0] += c;
            rotation[u][1] += s;
            rotation[v][1] += s;
        }
        for (i = 0; i < count; ++i) {
            float c = rotation[i][0], s = rotation[i][1];
            float length = (float)sqrt(c * c + s * s);
            rotation[i][0] = length > .000001f ? c / length : 1;
            rotation[i][1] = length > .000001f ? s / length : 0;
            rhs[i][0] = tether[i] * p[i][0];
            rhs[i][1] = tether[i] * p[i][1];
        }
        for (e = 0; e < edge_count; ++e) {
            int u = edges[e].a, v = edges[e].b;
            float c = (rotation[u][0] + rotation[v][0]) * .5f;
            float s = (rotation[u][1] + rotation[v][1]) * .5f;
            float px = p[u][0] - p[v][0], py = p[u][1] - p[v][1];
            float x = edges[e].weight * (c * px - s * py);
            float y = edges[e].weight * (s * px + c * py);
            rhs[u][0] += x;
            rhs[u][1] += y;
            rhs[v][0] -= x;
            rhs[v][1] -= y;
        }
        if (!grcep_direct_solve(q, p, rhs, count))
            return 0;
    }
    for (i = 0; i < count; ++i) {
        /* Restore anchors verbatim, avoiding physical-metric roundoff. */
        result->points[i].target_x =
            fixed[i] ? rest->points[i].target_x : q[i][0] / mx;
        result->points[i].target_y =
            fixed[i] ? rest->points[i].target_y : q[i][1] / my;
    }
    return 1;
}
static int grcep_solve(const GrCustomEditShape* rest, unsigned int point,
                       int mirror, float x, float y, float metric_x,
                       float metric_y, int axis, int thin,
                       const unsigned char* fixed, GrCustomEditShape* out)
{
    GrCustomEditShape candidate;
    float dx, dy, mx = grcep_abs(metric_x), my = grcep_abs(metric_y);
    if (!out || !fixed || !grcep_arguments(rest, point, mirror, axis) ||
        !grCustomEditShapeValidate(rest) || !grcep_finite(x) ||
        !grcep_finite(y) || !grcep_finite(mx) || !grcep_finite(my) ||
        mx <= 0 || my <= 0)
        return 0;
    dx = mirror == (int)point ? 0 : x - rest->points[point].target_x;
    dy = y - rest->points[point].target_y;
    candidate = *rest;
    if (dx == 0 && dy == 0) {
        *out = candidate;
        return 1;
    }
    if (thin && !axis)
        grcep_transport(rest, point, mirror, dx, dy, &candidate);
    else if (!grcep_arap(rest, point, mirror, dx, dy, mx, my, axis, fixed,
                         &candidate))
        return 0;
    /* Reassign in normalized units: a constrained coordinate is exact, not a
     * multiply/divide round trip. The paired delta keeps prior asymmetry. */
    candidate.points[point].target_x =
        mirror == (int)point ? rest->points[point].target_x : x;
    candidate.points[point].target_y = y;
    if (mirror >= 0 && mirror != (int)point) {
        candidate.points[mirror].target_x = rest->points[mirror].target_x - dx;
        candidate.points[mirror].target_y = rest->points[mirror].target_y + dy;
    }
    *out = candidate;
    return 1;
}
int grCustomEditPreserveSolve(const GrCustomEditShape* rest,
                              unsigned int point, int mirror, float x, float y,
                              float metric_x, float metric_y, int axis,
                              int thin, const unsigned char* fixed,
                              GrCustomEditShape* out)
{
    GrCustomEditShape candidate;
    if (!out ||
        !grcep_solve(rest, point, mirror, x, y, metric_x, metric_y, axis, thin,
                     fixed, &candidate) ||
        !grCustomEditShapeValidate(&candidate))
        return 0;
    *out = candidate;
    return 1;
}
int grCustomEditPreserveSolvePrepared(GrCustomEditShape* rest,
                                      unsigned int point, int mirror, float x,
                                      float y, float metric_x, float metric_y,
                                      int axis, int thin,
                                      const unsigned char* fixed,
                                      GrCustomEditShape* out)
{
    GrCustomEditShape prepared, candidate;
    int attempt;
    if (!rest || !out || rest == out)
        return 0;
    prepared = *rest;
    for (attempt = 0; attempt < 4; ++attempt) {
        if (!grcep_solve(&prepared, point, mirror, x, y, metric_x, metric_y,
                         axis, thin, fixed, &candidate))
            return 0;
        if (grCustomEditShapeValidate(&candidate)) {
            *rest = prepared;
            *out = candidate;
            return 1;
        }
        if (thin || !grCustomEditShapeRepairTopology(&prepared, &candidate))
            return 0;
        /* Solve again against the equivalent rest before publishing. Future
         * targets then use the same weights and topology, including a drag
         * back across the point where the old diagonal would have folded. */
    }
    return 0;
}
