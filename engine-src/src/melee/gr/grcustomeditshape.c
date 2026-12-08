#include "grcustomeditshape.h"
#include <string.h>

#define GRCES_FLOAT_MAX 3.402823466e+38F
typedef struct ShapeEdge { unsigned char a, b, count; } ShapeEdge;
/* The target SDK memcmp is bytewise. Fixed-size copies preserve exact float
 * bits without aliasing their storage; both shape arrays are word aligned. */
#if defined(__MWERKS__)
void* __memcpy(void* dst, const void* src, size_t bytes);
#define SHAPE_EQUAL_COPY __memcpy
#else
#define SHAPE_EQUAL_COPY memcpy
#endif
static int shape_bytes_equal(const void* left, const void* right, size_t bytes)
{
    const unsigned char* a = left;
    const unsigned char* b = right;
    while (bytes >= sizeof(unsigned int)) {
        unsigned int x, y;
        SHAPE_EQUAL_COPY(&x, a, sizeof(x));
        SHAPE_EQUAL_COPY(&y, b, sizeof(y));
        if (x != y) return 0;
        a += sizeof(x); b += sizeof(y); bytes -= sizeof(x);
    }
    while (bytes != 0) {
        if (*a++ != *b++) return 0;
        --bytes;
    }
    return 1;
}

static int finite_value(float x)
{ return x == x && x <= GRCES_FLOAT_MAX && x >= -GRCES_FLOAT_MAX; }
static float absolute(float x) { return x < 0 ? -x : x; }
static float clamp_unit(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static float px(const GrCustomEditShapePoint* p, int target)
{ return target ? p->target_x : p->source_x; }
static float py(const GrCustomEditShapePoint* p, int target)
{ return target ? p->target_y : p->source_y; }
static float area(float ax, float ay, float bx, float by, float cx, float cy)
{ return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax); }
static int barycentric(const GrCustomEditShape* s,
    const GrCustomEditShapeTriangle* t, float x, float y, int target, float w[3])
{
    const GrCustomEditShapePoint *a = &s->points[t->a],
        *b = &s->points[t->b], *c = &s->points[t->c];
    float ax = px(a, target), ay = py(a, target);
    float bx = px(b, target), by = py(b, target);
    float cx = px(c, target), cy = py(c, target);
    float d = area(ax, ay, bx, by, cx, cy);
    if (!finite_value(d) || d <= GRCES_MIN_AREA) return 0;
    w[0] = area(x, y, bx, by, cx, cy) / d;
    w[1] = area(ax, ay, x, y, cx, cy) / d;
    w[2] = 1.0f - w[0] - w[1];
    return finite_value(w[0]) && finite_value(w[1]) && finite_value(w[2]);
}
static int counts_valid(const GrCustomEditShape* s)
{ return s && s->point_count >= 4 && s->point_count <= GRCES_MAX_POINTS &&
    s->triangle_count >= 2 && s->triangle_count <= GRCES_MAX_TRIANGLES; }
static int triangle_valid(const GrCustomEditShape* s,
                           const GrCustomEditShapeTriangle* t)
{ return t->a < s->point_count && t->b < s->point_count &&
    t->c < s->point_count && t->a != t->b && t->b != t->c && t->c != t->a; }
/* The caller has already checked the epsilon-expanded bounds. Preserve the
 * strict side tests and argument order, avoiding the second line only when
 * the first one already proves separation. */
static int intersects_in_bounds(float ax, float ay, float bx, float by,
                                 float cx, float cy, float dx, float dy)
{
    float a = area(ax, ay, bx, by, cx, cy);
    float b = area(ax, ay, bx, by, dx, dy);
    float c, d;
    if ((a > GRCES_EPSILON && b > GRCES_EPSILON) ||
        (a < -GRCES_EPSILON && b < -GRCES_EPSILON)) return 0;
    c = area(cx, cy, dx, dy, ax, ay);
    d = area(cx, cy, dx, dy, bx, by);
    return !((c > GRCES_EPSILON && d > GRCES_EPSILON) ||
             (c < -GRCES_EPSILON && d < -GRCES_EPSILON));
}
static int intersects(float ax, float ay, float bx, float by,
                       float cx, float cy, float dx, float dy)
{
    float min_ab_x = ax < bx ? ax : bx, max_ab_x = ax > bx ? ax : bx;
    float min_ab_y = ay < by ? ay : by, max_ab_y = ay > by ? ay : by;
    float min_cd_x = cx < dx ? cx : dx, max_cd_x = cx > dx ? cx : dx;
    float min_cd_y = cy < dy ? cy : dy, max_cd_y = cy > dy ? cy : dy;
    if (max_ab_x < min_cd_x - GRCES_EPSILON || max_cd_x < min_ab_x - GRCES_EPSILON ||
        max_ab_y < min_cd_y - GRCES_EPSILON || max_cd_y < min_ab_y - GRCES_EPSILON) return 0;
    return intersects_in_bounds(ax, ay, bx, by, cx, cy, dx, dy);
}

static float source_cotangent(const GrCustomEditShapePoint* a,
    const GrCustomEditShapePoint* b, const GrCustomEditShapePoint* p,
    float mx, float my)
{
    float ax=(a->source_x-p->source_x)*mx, ay=(a->source_y-p->source_y)*my;
    float bx=(b->source_x-p->source_x)*mx, by=(b->source_y-p->source_y)*my;
    float determinant=absolute(ax*by-ay*bx);
    return determinant > 0 ? (ax*bx+ay*by)/determinant : GRCES_FLOAT_MAX;
}
int grCustomEditShapeImproveTopologyConstrained(GrCustomEditShape* shape, float mx, float my,
    GrCustomEditShapeEdgeConstraint locked,const void* context)
{
    GrCustomEditShape candidate;
    int pass,i,j,k,l,changed;
    float scale;
    if (!grCustomEditShapeValidate(shape) || !finite_value(mx) ||
        !finite_value(my) || mx == 0 || my == 0) return 0;
    mx=absolute(mx);my=absolute(my);scale=mx>my?mx:my;mx/=scale;my/=scale;
    candidate=*shape;
    /* A sparse insertion order can leave a diagonal from a top grip to the
     * opposite scaffold corner. Hard original-outline pins then prevent even
     * a modest drag. Lawson flips make local cells without changing the old
     * field. Non-affine saved edges are immutable barriers. */
    for (pass=0;pass<16;++pass) {
        changed=0;
        for (i=0;i<candidate.triangle_count;++i) {
            GrCustomEditShapeTriangle* t=&candidate.triangles[i];
            unsigned char ids[3];int flipped=0;
            ids[0]=t->a;ids[1]=t->b;ids[2]=t->c;
            for (k=0;k<3 && !flipped;++k) for (j=i+1;j<candidate.triangle_count && !flipped;++j) {
                GrCustomEditShapeTriangle* u=&candidate.triangles[j];
                unsigned char other[3],a=ids[k],b=ids[(k+1)%3],c=ids[(k+2)%3],d;
                const GrCustomEditShapePoint *pa,*pb,*pc,*pd;
                float co,op,tolerance,w[3],x,y;
                other[0]=u->a;other[1]=u->b;other[2]=u->c;
                for (l=0;l<3;++l) if (other[l]==b && other[(l+1)%3]==a) break;
                if (l==3) continue;
                d=other[(l+2)%3];pa=&candidate.points[a];pb=&candidate.points[b];
                pc=&candidate.points[c];pd=&candidate.points[d];
                if (locked && locked(context,pa,pb)) continue;
                if (area(pc->source_x,pc->source_y,pd->source_x,pd->source_y,pb->source_x,pb->source_y)<=GRCES_MIN_AREA ||
                    area(pd->source_x,pd->source_y,pc->source_x,pc->source_y,pa->source_x,pa->source_y)<=GRCES_MIN_AREA) continue;
                co=source_cotangent(pa,pb,pc,mx,my);op=source_cotangent(pa,pb,pd,mx,my);
                tolerance=absolute(co)>absolute(op)?absolute(co):absolute(op);
                if (tolerance<1) tolerance=1;
                if (!finite_value(co+op) || co+op>=-16*GRCES_EPSILON*tolerance) continue;
                if (!barycentric(&candidate,t,pd->source_x,pd->source_y,0,w)) continue;
                x=w[0]*candidate.points[t->a].target_x+w[1]*candidate.points[t->b].target_x+w[2]*candidate.points[t->c].target_x;
                y=w[0]*candidate.points[t->a].target_y+w[1]*candidate.points[t->b].target_y+w[2]*candidate.points[t->c].target_y;
                if (absolute(x-pd->target_x)>GRCES_EPSILON || absolute(y-pd->target_y)>GRCES_EPSILON) continue;
                if (area(pc->target_x,pc->target_y,pd->target_x,pd->target_y,pb->target_x,pb->target_y)<=GRCES_MIN_AREA ||
                    area(pd->target_x,pd->target_y,pc->target_x,pc->target_y,pa->target_x,pa->target_y)<=GRCES_MIN_AREA) continue;
                t->a=c;t->b=d;t->c=b;u->a=d;u->b=c;u->c=a;
                ++changed;flipped=1;
            }
        }
        if (!changed) break;
    }
    if (!grCustomEditShapeValidate(&candidate)) return 0;
    *shape=candidate;return 1;
}
int grCustomEditShapeImproveTopology(GrCustomEditShape* shape,float mx,float my)
{
    return grCustomEditShapeImproveTopologyConstrained(shape,mx,my,NULL,NULL);
}
int grCustomEditShapeRepairTopology(GrCustomEditShape* rest, GrCustomEditShape* shape)
{
    GrCustomEditShape original, candidate;
    int pass,i,j,k,l,changed;
    if(!shape || shape==rest || !grCustomEditShapeValidate(rest) || rest->point_count!=shape->point_count ||
       rest->triangle_count!=shape->triangle_count || !shape_bytes_equal(rest->triangles,
       shape->triangles,rest->triangle_count*sizeof(rest->triangles[0]))) return 0;
    for(i=0;i<rest->point_count;++i) {
        if(!shape_bytes_equal(&rest->points[i].source_x,&shape->points[i].source_x,2*sizeof(float)) ||
           !finite_value(shape->points[i].target_x) || !finite_value(shape->points[i].target_y)) return 0;
    }
    original=*rest;candidate=*shape;
    /* Greedily improve the smallest signed area around each rejected cell.
     * Intermediate flips may still fold, but nothing is published unless the
     * complete original and target cages pass the unchanged strict validator. */
    for(pass=0;pass<16;++pass){
        changed=0;
        for(i=0;i<candidate.triangle_count;++i){
            GrCustomEditShapeTriangle* t=&candidate.triangles[i];
            unsigned char ids[3];int flipped=0;
            ids[0]=t->a;ids[1]=t->b;ids[2]=t->c;
            for(k=0;k<3 && !flipped;++k)for(j=i+1;j<candidate.triangle_count && !flipped;++j){
                GrCustomEditShapeTriangle* u=&candidate.triangles[j];
                unsigned char other[3],a=ids[k],b=ids[(k+1)%3],c=ids[(k+2)%3],d;
                const GrCustomEditShapePoint *pa,*pb,*pc,*pd,*qa,*qb,*qc,*qd;
                float old1,old2,new1,new2,x,y;
                other[0]=u->a;other[1]=u->b;other[2]=u->c;
                for(l=0;l<3;++l)if(other[l]==b && other[(l+1)%3]==a)break;
                if(l==3)continue;
                d=other[(l+2)%3];pa=&original.points[a];pb=&original.points[b];pc=&original.points[c];pd=&original.points[d];
                qa=&candidate.points[a];qb=&candidate.points[b];qc=&candidate.points[c];qd=&candidate.points[d];
                old1=area(qa->target_x,qa->target_y,qb->target_x,qb->target_y,qc->target_x,qc->target_y);
                old2=area(qb->target_x,qb->target_y,qa->target_x,qa->target_y,qd->target_x,qd->target_y);
                if(old1>GRCES_MIN_AREA && old2>GRCES_MIN_AREA)continue;
                if(area(pc->source_x,pc->source_y,pd->source_x,pd->source_y,pb->source_x,pb->source_y)<=GRCES_MIN_AREA ||
                   area(pd->source_x,pd->source_y,pc->source_x,pc->source_y,pa->source_x,pa->source_y)<=GRCES_MIN_AREA)continue;
                /* The two convex-quad triangulations agree on their outside
                 * edges. Their maximum field difference is at the diagonal
                 * intersection. Bounded interpolation here avoids magnifying
                 * one-ULP source-materialization noise by extrapolation across
                 * a skinny cell; a genuine saved bend still blocks the flip. */
                { float abx=pb->source_x-pa->source_x, aby=pb->source_y-pa->source_y;
                  float cdx=pd->source_x-pc->source_x, cdy=pd->source_y-pc->source_y;
                  float acx=pc->source_x-pa->source_x, acy=pc->source_y-pa->source_y;
                  float den=abx*cdy-aby*cdx, f, g, difference_x, difference_y;
                  if(!finite_value(den) || den==0)continue;
                  f=(acx*cdy-acy*cdx)/den;g=(acx*aby-acy*abx)/den;
                  x=pa->target_x+f*(pb->target_x-pa->target_x);y=pa->target_y+f*(pb->target_y-pa->target_y);
                  difference_x=x-(pc->target_x+g*(pd->target_x-pc->target_x));
                  difference_y=y-(pc->target_y+g*(pd->target_y-pc->target_y));
                  if(!finite_value(f) || !finite_value(g) || f<0 || f>1 || g<0 || g>1 ||
                     !finite_value(difference_x) || !finite_value(difference_y) ||
                     absolute(difference_x)>GRCES_EPSILON || absolute(difference_y)>GRCES_EPSILON)continue;
                }
                new1=area(qc->target_x,qc->target_y,qd->target_x,qd->target_y,qb->target_x,qb->target_y);
                new2=area(qd->target_x,qd->target_y,qc->target_x,qc->target_y,qa->target_x,qa->target_y);
                if(!finite_value(new1) || !finite_value(new2))continue;
                if((new1<new2?new1:new2)<=(old1<old2?old1:old2)+GRCES_MIN_AREA)continue;
                t->a=c;t->b=d;t->c=b;u->a=d;u->b=c;u->c=a;
                original.triangles[i]=*t;original.triangles[j]=*u;
                ++changed;flipped=1;
            }
        }
        if(!changed)break;
    }
    if(!grCustomEditShapeValidate(&original) || !grCustomEditShapeValidate(&candidate))return 0;
    *rest=original;*shape=candidate;return 1;
}

int grCustomEditShapeIsHelper(const GrCustomEditShape* s, unsigned int point)
{
    return s && point < s->point_count && point < GRCES_MAX_POINTS &&
        !!(s->helpers[point >> 3] & (1U << (point & 7)));
}
int grCustomEditShapeSetHelper(GrCustomEditShape* s, unsigned int point, int helper)
{
    unsigned char bit;
    if (!s || point >= s->point_count || point >= GRCES_MAX_POINTS) return 0;
    bit = (unsigned char)(1U << (point & 7));
    if (helper) s->helpers[point >> 3] |= bit;
    else s->helpers[point >> 3] &= (unsigned char)~bit;
    return 1;
}
static int shape_has_helpers(const GrCustomEditShape* s)
{
    int i;
    for (i=0;i<GRCES_HELPER_BYTES;++i) if (s->helpers[i]) return 1;
    return 0;
}
static int shape_helpers_valid(const GrCustomEditShape* s)
{
    unsigned int i;
    for (i=s->point_count;i<GRCES_MAX_POINTS;++i)
        if (s->helpers[i >> 3] & (1U << (i & 7))) return 0;
    return 1;
}
void grCustomEditShapeInit(GrCustomEditShape* s)
{
    if (!s) return;
    memset(s, 0, sizeof(*s)); s->point_count = 4; s->triangle_count = 2;
    s->points[1].source_x = s->points[1].target_x = 1;
    s->points[2].source_x = s->points[2].target_x = 1;
    s->points[2].source_y = s->points[2].target_y = 1;
    s->points[3].source_y = s->points[3].target_y = 1;
    s->triangles[0].a = 0; s->triangles[0].b = 1; s->triangles[0].c = 2;
    s->triangles[1].a = 0; s->triangles[1].b = 2; s->triangles[1].c = 3;
}
/* Source coordinates and cell connectivity normally stay fixed during a drag.
 * A repaired diagonal changes the exact key and rebuilds its certificate. Keep
 * two owned certificates (editing cage and artwork profile), including their
 * edge list. Target safety is checked anew; no target intersections are omitted. */
typedef struct ShapeSourceCertificate {
    unsigned short point_count, triangle_count;
    float source[GRCES_MAX_POINTS][2];
    GrCustomEditShapeTriangle triangles[GRCES_MAX_TRIANGLES];
    ShapeEdge edges[GRCES_MAX_TRIANGLES * 3];
    int edge_count, valid;
    unsigned short target_order[GRCES_MAX_TRIANGLES * 3];
} ShapeSourceCertificate;
static ShapeSourceCertificate shape_source_certificates[2];
static int shape_source_recent;
static int shape_source_equal(const GrCustomEditShape* s,
                              const ShapeSourceCertificate* cached)
{
    int i;
    if (s->point_count != cached->point_count ||
        s->triangle_count != cached->triangle_count) return 0;
    for (i = 0; i < s->point_count; ++i)
        if (!shape_bytes_equal(&s->points[i].source_x, cached->source[i],
                               sizeof(cached->source[i]))) return 0;
    return shape_bytes_equal(s->triangles, cached->triangles,
                              s->triangle_count * sizeof(s->triangles[0]));
}
static int shape_validate_source(const GrCustomEditShape* s,
                                 ShapeSourceCertificate* cached)
{
    unsigned char used[GRCES_MAX_POINTS];
    ShapeEdge* edges = cached->edges;
    int i, j, k, edge_count = 0;
    float total = 0;
    memset(used, 0, sizeof(used));
    for (i = 0; i < s->point_count; ++i) {
        const GrCustomEditShapePoint* p = &s->points[i];
        if (!finite_value(p->source_x) || !finite_value(p->source_y) ||
            p->source_x < 0 || p->source_x > 1 || p->source_y < 0 || p->source_y > 1) return 0;
        for (j = 0; j < i; ++j)
            if (absolute(p->source_x - s->points[j].source_x) <= GRCES_EPSILON &&
                absolute(p->source_y - s->points[j].source_y) <= GRCES_EPSILON) return 0;
    }
    if (s->points[0].source_x != 0 || s->points[0].source_y != 0 ||
        s->points[1].source_x != 1 || s->points[1].source_y != 0 ||
        s->points[2].source_x != 1 || s->points[2].source_y != 1 ||
        s->points[3].source_x != 0 || s->points[3].source_y != 1) return 0;
    for (i = 0; i < s->triangle_count; ++i) {
        const GrCustomEditShapeTriangle* t = &s->triangles[i];
        const GrCustomEditShapePoint *a, *b, *c;
        unsigned char ids[3];
        float d;
        if (!triangle_valid(s, t)) return 0;
        a = &s->points[t->a]; b = &s->points[t->b]; c = &s->points[t->c];
        d = area(a->source_x, a->source_y, b->source_x, b->source_y,
                 c->source_x, c->source_y);
        if (!finite_value(d) || d <= GRCES_MIN_AREA) return 0;
        total += d;
        ids[0] = t->a; ids[1] = t->b; ids[2] = t->c;
        for (j = 0; j < 3; ++j) {
            unsigned char start = ids[j], end = ids[(j + 1) % 3];
            used[start] = 1;
            for (k = 0; k < edge_count; ++k)
                if ((edges[k].a == start && edges[k].b == end) ||
                    (edges[k].a == end && edges[k].b == start)) break;
            if (k < edge_count) {
                if (edges[k].count != 1 || edges[k].a == start) return 0;
                edges[k].count = 2;
            } else {
                edges[k].a = start; edges[k].b = end;
                edges[k].count = 1; ++edge_count;
            }
        }
    }
    if (absolute(total - 2.0f) > 0.00001f) return 0;
    for (i = 0; i < s->point_count; ++i) if (!used[i]) return 0;
    for (i = 0; i < edge_count; ++i) {
        const GrCustomEditShapePoint *a = &s->points[edges[i].a], *b = &s->points[edges[i].b];
        if (edges[i].count == 1 && !(
            (a->source_x == 0 && b->source_x == 0) || (a->source_x == 1 && b->source_x == 1) ||
            (a->source_y == 0 && b->source_y == 0) || (a->source_y == 1 && b->source_y == 1))) return 0;
        for (j = 0; j < i; ++j) {
            const GrCustomEditShapePoint *c = &s->points[edges[j].a], *d = &s->points[edges[j].b];
            if (edges[i].a == edges[j].a || edges[i].a == edges[j].b ||
                edges[i].b == edges[j].a || edges[i].b == edges[j].b) continue;
            if (intersects(a->source_x,a->source_y,b->source_x,b->source_y,
                           c->source_x,c->source_y,d->source_x,d->source_y)) return 0;
        }
    }
    cached->edge_count = edge_count;
    return 1;
}
static ShapeSourceCertificate* shape_source_certificate(const GrCustomEditShape* s)
{
    ShapeSourceCertificate* cached;
    int i, slot = shape_source_recent;
    if (!shape_source_equal(s, &shape_source_certificates[slot])) {
        slot = 1 - slot;
        if (!shape_source_equal(s, &shape_source_certificates[slot])) {
            cached = &shape_source_certificates[slot];
            cached->point_count = s->point_count;
            cached->triangle_count = s->triangle_count;
            for (i = 0; i < s->point_count; ++i)
                memcpy(cached->source[i], &s->points[i].source_x, sizeof(cached->source[i]));
            memcpy(cached->triangles, s->triangles,
                   s->triangle_count * sizeof(s->triangles[0]));
            cached->valid = shape_validate_source(s, cached);
            if (cached->valid)
                for (i = 0; i < cached->edge_count; ++i)
                    cached->target_order[i] = (unsigned short)i;
        }
    }
    shape_source_recent = slot;
    return &shape_source_certificates[slot];
}
typedef struct ShapeEdgeBounds { float min_x, max_x, min_y, max_y; } ShapeEdgeBounds;
static int shape_validate_uncached(const GrCustomEditShape* s)
{
    ShapeEdgeBounds bounds[GRCES_MAX_TRIANGLES * 3];
    ShapeSourceCertificate* source;
    const ShapeEdge* edges;
    unsigned short order[GRCES_MAX_TRIANGLES * 3];
    int i, j, k, l;
    float ax, ay, bx, by, determinant;
    if (!counts_valid(s) || !shape_helpers_valid(s)) return 0;
    source = shape_source_certificate(s);
    if (!source->valid) return 0;
    edges = source->edges;
    for (i = 0; i < s->point_count; ++i)
        if (!finite_value(s->points[i].target_x) ||
            !finite_value(s->points[i].target_y)) return 0;
    /* Exterior quadrants use the original affine A. Boundary strips combine
     * one column of A with the edited boundary tangent. Validate those cells
     * too: a valid interior alone does not prevent attached scenery folding. */
    ax = s->points[1].target_x - s->points[0].target_x;
    ay = s->points[1].target_y - s->points[0].target_y;
    bx = s->points[2].target_x - s->points[1].target_x;
    by = s->points[2].target_y - s->points[1].target_y;
    determinant = ax * by - bx * ay;
    if (!finite_value(determinant) || determinant <= GRCES_MIN_AREA) return 0;
    for (i = 0; i < s->triangle_count; ++i) {
        const GrCustomEditShapeTriangle* t = &s->triangles[i];
        const GrCustomEditShapePoint *a = &s->points[t->a],
            *b = &s->points[t->b], *c = &s->points[t->c];
        float d = area(a->target_x,a->target_y,b->target_x,b->target_y,c->target_x,c->target_y);
        if (!finite_value(d) || d <= GRCES_MIN_AREA) return 0;
    }
    /* Compute the same epsilon-expanded rejection bounds once per edge,
     * rather than repeating min/max arithmetic for every nonincident pair. */
    for (i = 0; i < source->edge_count; ++i) {
        const GrCustomEditShapePoint *a = &s->points[edges[i].a], *b = &s->points[edges[i].b];
        bounds[i].min_x = (a->target_x < b->target_x ? a->target_x : b->target_x) - GRCES_EPSILON;
        bounds[i].max_x = a->target_x > b->target_x ? a->target_x : b->target_x;
        bounds[i].min_y = (a->target_y < b->target_y ? a->target_y : b->target_y) - GRCES_EPSILON;
        bounds[i].max_y = a->target_y > b->target_y ? a->target_y : b->target_y;
    }
    for (i = 0; i < source->edge_count; ++i) {
        const GrCustomEditShapePoint *a = &s->points[edges[i].a], *b = &s->points[edges[i].b];
        if (edges[i].count == 1) {
            float dx = b->target_x - a->target_x, dy = b->target_y - a->target_y;
            if (a->source_x == b->source_x) {
                float span = b->source_y - a->source_y;
                determinant = (ax * dy - ay * dx) / span;
            } else {
                float span = b->source_x - a->source_x;
                determinant = (dx * by - dy * bx) / span;
            }
            if (!finite_value(determinant) || determinant <= GRCES_MIN_AREA) return 0;
        }
    }
    /* Reuse only the previous permutation, never previous target bounds or
     * safety. Nearby targets usually keep the same order; arbitrary targets
     * are fully sorted again before testing every overlapping pair.
     * Once the next minimum exceeds this maximum, every remaining edge is
     * disjoint. Keep original edge/endpoint order for the strict predicate. */
    memcpy(order, source->target_order, source->edge_count * sizeof(order[0]));
    for (i = 0; i < source->edge_count; ++i) {
        unsigned short edge = order[i];
        j = i;
        while (j > 0 && bounds[order[j-1]].min_x > bounds[edge].min_x) {
            order[j] = order[j-1]; --j;
        }
        order[j] = edge;
    }
    memcpy(source->target_order, order, source->edge_count * sizeof(order[0]));
    for (k = 0; k < source->edge_count; ++k) {
        int first = order[k];
        for (l = k + 1; l < source->edge_count; ++l) {
            const GrCustomEditShapePoint *a, *b, *c, *d;
            int second = order[l];
            if (bounds[first].max_x < bounds[second].min_x) break;
            i = first > second ? first : second;
            j = first > second ? second : first;
            if (edges[i].a == edges[j].a || edges[i].a == edges[j].b ||
                edges[i].b == edges[j].a || edges[i].b == edges[j].b) continue;
            if (bounds[i].max_x < bounds[j].min_x || bounds[j].max_x < bounds[i].min_x ||
                bounds[i].max_y < bounds[j].min_y || bounds[j].max_y < bounds[i].min_y) continue;
            a = &s->points[edges[i].a]; b = &s->points[edges[i].b];
            c = &s->points[edges[j].a]; d = &s->points[edges[j].b];
            if (intersects_in_bounds(a->target_x,a->target_y,b->target_x,b->target_y,
                           c->target_x,c->target_y,d->target_x,d->target_y)) return 0;
        }
    }
    return 1;
}
/* Dragging repeatedly checks the same immutable rest and candidate through
 * the solver, version store, runtime commit and renderer. Cache by owned exact
 * values, never caller pointers: stack reuse, undo and loaded shapes remain
 * independently validated. Four entries retain the rest alongside candidates
 * and artwork profiles; the full validator still checks every new value. */
#define SHAPE_VALIDATION_CACHE_COUNT 4
typedef struct ShapeValidationCache {
    GrCustomEditShape shape;
    int result;
} ShapeValidationCache;
static ShapeValidationCache shape_validation_cache[SHAPE_VALIDATION_CACHE_COUNT];
static unsigned char shape_validation_order[SHAPE_VALIDATION_CACHE_COUNT] = { 0, 1, 2, 3 };
int grCustomEditShapeValidate(const GrCustomEditShape* s)
{
    ShapeValidationCache* cached;
    unsigned char slot;
    int i, j, result;
    /* Check counts before comparisons/copies, even when caching rejection. */
    if (!counts_valid(s)) return 0;
    for (i = 0; i < SHAPE_VALIDATION_CACHE_COUNT; ++i) {
        cached = &shape_validation_cache[shape_validation_order[i]];
        if (grCustomEditShapeEqual(s, &cached->shape)) break;
    }
    if (i == SHAPE_VALIDATION_CACHE_COUNT) {
        result = shape_validate_uncached(s);
        i = SHAPE_VALIDATION_CACHE_COUNT - 1;
        cached = &shape_validation_cache[shape_validation_order[i]];
        cached->shape.point_count = s->point_count;
        cached->shape.triangle_count = s->triangle_count;
        memcpy(cached->shape.points, s->points, s->point_count * sizeof(s->points[0]));
        memcpy(cached->shape.triangles, s->triangles,
               s->triangle_count * sizeof(s->triangles[0]));
        memcpy(cached->shape.helpers, s->helpers, GRCES_HELPER_BYTES);
        cached->result = result;
    }
    slot = shape_validation_order[i];
    for (j = i; j > 0; --j) shape_validation_order[j] = shape_validation_order[j - 1];
    shape_validation_order[0] = slot;
    return cached->result;
}
int grCustomEditShapeEqual(const GrCustomEditShape* a, const GrCustomEditShape* b)
{
    if (!a || !b) return a == b;
    return a->point_count == b->point_count && a->triangle_count == b->triangle_count &&
        a->point_count <= GRCES_MAX_POINTS && a->triangle_count <= GRCES_MAX_TRIANGLES &&
        shape_bytes_equal(a->points,b->points,a->point_count * sizeof(a->points[0])) &&
        shape_bytes_equal(a->triangles,b->triangles,a->triangle_count * sizeof(a->triangles[0])) &&
        memcmp(a->helpers,b->helpers,GRCES_HELPER_BYTES)==0;
}
int grCustomEditShapeFindCell(const GrCustomEditShape* s, float x, float y, int target)
{
    int i; float w[3];
    if (!counts_valid(s) || !finite_value(x) || !finite_value(y)) return -1;
    for (i = 0; i < s->triangle_count; ++i)
        if (triangle_valid(s,&s->triangles[i]) && barycentric(s,&s->triangles[i],x,y,target,w) &&
            w[0] >= -GRCES_EPSILON && w[1] >= -GRCES_EPSILON && w[2] >= -GRCES_EPSILON) return i;
    return -1;
}
static int affine(const GrCustomEditShape* s, const GrCustomEditShapeTriangle* t, float out[6])
{
    const GrCustomEditShapePoint *a=&s->points[t->a], *b=&s->points[t->b], *c=&s->points[t->c];
    float sx=b->source_x-a->source_x, sy=b->source_y-a->source_y;
    float ux=c->source_x-a->source_x, uy=c->source_y-a->source_y;
    float tx=b->target_x-a->target_x, ty=b->target_y-a->target_y;
    float vx=c->target_x-a->target_x, vy=c->target_y-a->target_y;
    float d=sx*uy-sy*ux; int i;
    if (!finite_value(d) || d <= GRCES_MIN_AREA) return 0;
    out[0]=(tx*uy-vx*sy)/d; out[1]=(vx*sx-tx*ux)/d;
    out[3]=(ty*uy-vy*sy)/d; out[4]=(vy*sx-ty*ux)/d;
    out[2]=a->target_x-out[0]*a->source_x-out[1]*a->source_y;
    out[5]=a->target_y-out[3]*a->source_x-out[4]*a->source_y;
    for(i=0;i<6;++i) if(!finite_value(out[i])) return 0;
    return 1;
}
int grCustomEditShapeCellAffine(const GrCustomEditShape* s, unsigned int triangle, float out[6])
{
    if(!counts_valid(s) || !out || triangle>=s->triangle_count || !triangle_valid(s,&s->triangles[triangle])) return 0;
    return affine(s,&s->triangles[triangle],out);
}
int grCustomEditShapeMap(const GrCustomEditShape* s, float x, float y, float* ox, float* oy)
{
    float cx=clamp_unit(x), cy=clamp_unit(y), f[6], a[6], tx,ty;
    GrCustomEditShapeTriangle original; int cell;
    if(!ox || !oy || !finite_value(x) || !finite_value(y)) return 0;
    if(!s) { *ox=x; *oy=y; return 1; }
    cell=grCustomEditShapeFindCell(s,cx,cy,0);
    if(cell<0 || !grCustomEditShapeCellAffine(s,cell,f)) return 0;
    original.a=0;original.b=1;original.c=2;
    if(!affine(s,&original,a)) return 0;
    tx=f[0]*cx+f[1]*cy+f[2]+a[0]*(x-cx)+a[1]*(y-cy);
    ty=f[3]*cx+f[4]*cy+f[5]+a[3]*(x-cx)+a[4]*(y-cy);
    if(!finite_value(tx) || !finite_value(ty)) return 0;
    *ox=tx;*oy=ty;return 1;
}
int grCustomEditShapeUnmap(const GrCustomEditShape* s, float x, float y, float* ox, float* oy)
{
    float f[6], d, tx,ty; int cell;
    if(!ox || !oy) return 0;
    cell=grCustomEditShapeFindCell(s,x,y,1); if(cell<0) return 0;
    if(!grCustomEditShapeCellAffine(s,cell,f))return 0;
    d=f[0]*f[4]-f[1]*f[3];if(!finite_value(d)||d<=0)return 0;
    tx=((x-f[2])*f[4]-(y-f[5])*f[1])/d;
    ty=((y-f[5])*f[0]-(x-f[2])*f[3])/d;
    if(!finite_value(tx)||!finite_value(ty))return 0;
    *ox=clamp_unit(tx);*oy=clamp_unit(ty);return 1;
}
static GrCustomEditShapeTriangle triangle(int a,int b,int c)
{ GrCustomEditShapeTriangle t;t.a=(unsigned char)a;t.b=(unsigned char)b;t.c=(unsigned char)c;return t; }
int grCustomEditShapeEnsureSource(GrCustomEditShape* s,float x,float y,int* out_index)
{
    GrCustomEditShape candidate; GrCustomEditShapeTriangle original;
    float sx=x,sy=y,tx,ty; int cell,edge=-1,i,j,n,old_count,a=-1,b=-1;
    if(!grCustomEditShapeValidate(s) || !finite_value(x) || !finite_value(y) ||
        x<0 || x>1 || y<0 || y>1) return 0;
    for(i=0;i<s->point_count;++i)
        if(absolute(sx-s->points[i].source_x)<=GRCES_EPSILON &&
           absolute(sy-s->points[i].source_y)<=GRCES_EPSILON) {
            if(out_index)*out_index=i; return 1;
        }
    if(s->point_count==GRCES_MAX_POINTS) return -1;
    cell=grCustomEditShapeFindCell(s,sx,sy,0); if(cell<0) return 0;
    original=s->triangles[cell];
    /* Compare source area, not barycentric weight: a tiny cell magnifies
     * roundoff and otherwise mistakes an existing edge for an interior point. */
    for(i=0;i<3;++i) {
        unsigned char ids[3];
        const GrCustomEditShapePoint *p,*q;
        ids[0]=original.a;ids[1]=original.b;ids[2]=original.c;
        p=&s->points[ids[(i+1)%3]];q=&s->points[ids[(i+2)%3]];
        if(absolute(area(p->source_x,p->source_y,q->source_x,q->source_y,sx,sy))<=GRCES_EPSILON) { edge=i;break; }
    }
    if(edge>=0) {
        unsigned char ids[3]; float f,dx,dy;
        ids[0]=original.a;ids[1]=original.b;ids[2]=original.c;
        a=ids[(edge+1)%3];b=ids[(edge+2)%3];
        dx=s->points[b].source_x-s->points[a].source_x;dy=s->points[b].source_y-s->points[a].source_y;
        f=absolute(dx)>=absolute(dy)?(sx-s->points[a].source_x)/dx:(sy-s->points[a].source_y)/dy;
        f=clamp_unit(f);
        sx=s->points[a].source_x+f*dx;sy=s->points[a].source_y+f*dy;
    }
    /* An identity field stays exact when subdivided. PPC fused arithmetic in
     * the general affine map can introduce small target displacements, making
     * untouched artwork take the deformation path after adding controls. */
    for(i=0;i<s->point_count;++i)
        if(s->points[i].source_x!=s->points[i].target_x ||
           s->points[i].source_y!=s->points[i].target_y) break;
    if(i==s->point_count) { tx=sx;ty=sy; }
    else if(!grCustomEditShapeMap(s,sx,sy,&tx,&ty)) return 0;
    candidate=*s;n=candidate.point_count++;old_count=candidate.triangle_count;
    candidate.points[n].source_x=sx;candidate.points[n].source_y=sy;
    candidate.points[n].target_x=tx;candidate.points[n].target_y=ty;
    if(edge<0) {
        if(candidate.triangle_count+2>GRCES_MAX_TRIANGLES) return -1;
        candidate.triangles[cell]=triangle(original.a,original.b,n);
        candidate.triangles[candidate.triangle_count++]=triangle(original.b,original.c,n);
        candidate.triangles[candidate.triangle_count++]=triangle(original.c,original.a,n);
    } else for(i=0;i<old_count;++i) {
        unsigned char ids[3]; original=s->triangles[i];
        ids[0]=original.a;ids[1]=original.b;ids[2]=original.c;
        for(j=0;j<3;++j) if((ids[j]==a && ids[(j+1)%3]==b)||(ids[j]==b && ids[(j+1)%3]==a)) break;
        if(j==3) continue;
        if(candidate.triangle_count==GRCES_MAX_TRIANGLES) return -1;
        candidate.triangles[i]=triangle(ids[j],n,ids[(j+2)%3]);
        candidate.triangles[candidate.triangle_count++]=triangle(n,ids[(j+1)%3],ids[(j+2)%3]);
    }
    if(!grCustomEditShapeValidate(&candidate)) return 0;
    *s=candidate;if(out_index)*out_index=n;return 1;
}
int grCustomEditShapeInsert(GrCustomEditShape* s,float x,float y,int* out_index)
{
    float sx,sy; int i;
    if(!grCustomEditShapeValidate(s) || !grCustomEditShapeUnmap(s,x,y,&sx,&sy)) return 0;
    for(i=0;i<s->point_count;++i)
        if(absolute(sx-s->points[i].source_x)<=GRCES_EPSILON &&
           absolute(sy-s->points[i].source_y)<=GRCES_EPSILON) return 0;
    return grCustomEditShapeEnsureSource(s,sx,sy,out_index)==1;
}
int grCustomEditShapeLineCuts(const GrCustomEditShape* s,
    float x0,float y0,float x1,float y1,float* cuts)
{
    float dx=x1-x0,dy=y1-y0;
    int count=2,i,j,k;
    if(!finite_value(x0) || !finite_value(y0) || !finite_value(x1) || !finite_value(y1) ||
       (dx==0 && dy==0) || (s && !counts_valid(s))) return 0;
    cuts[0]=0;cuts[1]=1;
    if(s) for(i=0;i<s->triangle_count;++i) {
        unsigned char ids[3];
        if(!triangle_valid(s,&s->triangles[i]))return 0;
        ids[0]=s->triangles[i].a;ids[1]=s->triangles[i].b;ids[2]=s->triangles[i].c;
        for(j=0;j<3;++j) {
            const GrCustomEditShapePoint *a=&s->points[ids[j]],*b=&s->points[ids[(j+1)%3]];
            float ex=b->source_x-a->source_x,ey=b->source_y-a->source_y;
            float qx=a->source_x-x0,qy=a->source_y-y0,den=dx*ey-dy*ex,t,u;
            if(den==0)continue;
            t=(qx*ey-qy*ex)/den;u=(qx*dy-qy*dx)/den;
            if(t<=0 || t>=1 || u < -GRCES_EPSILON || u>1+GRCES_EPSILON)continue;
            for(k=0;k<count;++k)if(absolute(cuts[k]-t)<=GRCES_EPSILON)break;
            if(k==count)cuts[count++]=t;
        }
    }
    for(i=1;i<count;++i) {
        float t=cuts[i];j=i;
        while(j>0 && cuts[j-1]>t){cuts[j]=cuts[j-1];--j;}cuts[j]=t;
    }
    return count;
}
int grCustomEditShapeLineAxisMask(const GrCustomEditShape* s,
    float x0,float y0,float x1,float y1,float xx,float xy,float yx,float yy)
{
    float cuts[GRCES_MAX_TRIANGLES*3+2],ax,ay,bx,by;
    int i,count=grCustomEditShapeLineCuts(s,x0,y0,x1,y1,cuts),mask=3;
    if(!count || !grCustomEditShapeMap(s,x0,y0,&ax,&ay))return 0;
    for(i=1;i<count;++i) {
        float dx,dy,sx,sy;
        if(!grCustomEditShapeMap(s,x0+(x1-x0)*cuts[i],y0+(y1-y0)*cuts[i],&bx,&by))return 0;
        dx=bx-ax;dy=by-ay;sx=dx*xx+dy*xy;sy=dx*yx+dy*yy;
        /* Skip a numerically cancelled required axis. Runtime performs the
         * final world-coordinate/float-ULP safety check before publication. */
        if(absolute(sx)<=GRCES_EPSILON*(absolute(dx*xx)+absolute(dy*xy)))mask&=~1;
        if(absolute(sy)<=GRCES_EPSILON*(absolute(dx*yx)+absolute(dy*yy)))mask&=~2;
        ax=bx;ay=by;
    }
    return mask;
}
int grCustomEditShapeProjectLine(const GrCustomEditShape* s,
    float x0,float y0,float x1,float y1,float x,float y,
    float metric_x,float metric_y,float* out_x,float* out_y,float* out_t)
{
    float cuts[GRCES_MAX_TRIANGLES*3+2],dx=x1-x0,dy=y1-y0;
    float ax,ay,bx,by,best=GRCES_FLOAT_MAX,px=0,py=0,pt=0;
    int count,i,found=0;
    if(!out_x || !out_y || !finite_value(x) || !finite_value(y) ||
       !finite_value(metric_x) || !finite_value(metric_y) || !metric_x || !metric_y) return 0;
    count=grCustomEditShapeLineCuts(s,x0,y0,x1,y1,cuts);
    if(!count)return 0;
    if(!grCustomEditShapeMap(s,x0,y0,&ax,&ay))return 0;
    for(i=1;i<count;++i) {
        float ex,ey,qx,qy,len,t,rx,ry,distance;
        if(!grCustomEditShapeMap(s,x0+dx*cuts[i],y0+dy*cuts[i],&bx,&by))return 0;
        ex=(bx-ax)*metric_x;ey=(by-ay)*metric_y;
        qx=(x-ax)*metric_x;qy=(y-ay)*metric_y;len=ex*ex+ey*ey;
        if(!finite_value(len) || len<=0)return 0;
        t=clamp_unit((qx*ex+qy*ey)/len);rx=qx-t*ex;ry=qy-t*ey;
        distance=rx*rx+ry*ry;
        if(!finite_value(distance))return 0;
        if(!found || distance<best){best=distance;px=ax+t*(bx-ax);py=ay+t*(by-ay);
            pt=cuts[i-1]+t*(cuts[i]-cuts[i-1]);found=1;}
        ax=bx;ay=by;
    }
    if(!found)return 0;
    *out_x=px;*out_y=py;if(out_t)*out_t=pt;return 1;
}
typedef struct ShapeBoundaryPick {
    int a, b, existing;
    float fraction, source_x, source_y, target_x, target_y;
} ShapeBoundaryPick;
static int boundary_pick(const GrCustomEditShape* s, float x, float y,
    float metric_x, float metric_y, ShapeBoundaryPick* pick)
{
    float maximum, best = GRCES_FLOAT_MAX;
    int i, j, found = 0;
    if (!counts_valid(s) || !finite_value(x) || !finite_value(y) ||
        !finite_value(metric_x) || !finite_value(metric_y) ||
        metric_x == 0 || metric_y == 0) return 0;
    metric_x = absolute(metric_x); metric_y = absolute(metric_y);
    maximum = metric_x > metric_y ? metric_x : metric_y;
    metric_x /= maximum; metric_y /= maximum;
    for (i = 0; i < s->triangle_count; ++i) {
        unsigned char ids[3];
        if (!triangle_valid(s, &s->triangles[i])) return 0;
        ids[0] = s->triangles[i].a; ids[1] = s->triangles[i].b;
        ids[2] = s->triangles[i].c;
        for (j = 0; j < 3; ++j) {
            const GrCustomEditShapePoint *a = &s->points[ids[j]],
                *b = &s->points[ids[(j + 1) % 3]];
            float dx, dy, qx, qy, length, fraction, distance;
            /* A valid source triangulation covers exactly the unit square.
             * Its singly incident outside edges are precisely these four
             * sides; internal diagonals and old interior controls cannot win.
             * This avoids scanning every edge pair for each preview frame. */
            if (!((a->source_x == 0 && b->source_x == 0) ||
                  (a->source_x == 1 && b->source_x == 1) ||
                  (a->source_y == 0 && b->source_y == 0) ||
                  (a->source_y == 1 && b->source_y == 1))) continue;
            dx = (b->target_x - a->target_x) * metric_x;
            dy = (b->target_y - a->target_y) * metric_y;
            qx = (x - a->target_x) * metric_x;
            qy = (y - a->target_y) * metric_y;
            length = dx * dx + dy * dy;
            if (!finite_value(length) || length <= 0) return 0;
            fraction = (qx * dx + qy * dy) / length;
            if (!finite_value(fraction)) return 0;
            fraction = clamp_unit(fraction);
            qx -= fraction * dx; qy -= fraction * dy;
            distance = qx * qx + qy * qy;
            if (!finite_value(distance)) return 0;
            /* First edge wins ties, matching stored triangle/edge order. */
            if (found && distance >= best) continue;
            best = distance; found = 1;
            pick->a = ids[j]; pick->b = ids[(j + 1) % 3];
            pick->fraction = fraction; pick->existing = -1;
            pick->source_x = a->source_x + fraction * (b->source_x - a->source_x);
            pick->source_y = a->source_y + fraction * (b->source_y - a->source_y);
            pick->target_x = a->target_x + fraction * (b->target_x - a->target_x);
            pick->target_y = a->target_y + fraction * (b->target_y - a->target_y);
            if (absolute(pick->source_x - a->source_x) <= GRCES_EPSILON &&
                absolute(pick->source_y - a->source_y) <= GRCES_EPSILON)
                pick->existing = pick->a;
            else if (absolute(pick->source_x - b->source_x) <= GRCES_EPSILON &&
                     absolute(pick->source_y - b->source_y) <= GRCES_EPSILON)
                pick->existing = pick->b;
            if (pick->existing >= 0) {
                pick->target_x = s->points[pick->existing].target_x;
                pick->target_y = s->points[pick->existing].target_y;
            }
        }
    }
    return found;
}
int grCustomEditShapeProjectBoundary(const GrCustomEditShape* s,
    float x, float y, float metric_x, float metric_y,
    float* out_x, float* out_y, int* out_index)
{
    GrCustomEditShape identity;
    ShapeBoundaryPick pick;
    if (!out_x || !out_y) return 0;
    if (!s) { grCustomEditShapeInit(&identity); s = &identity; }
    if (!boundary_pick(s, x, y, metric_x, metric_y, &pick)) return 0;
    *out_x = pick.target_x; *out_y = pick.target_y;
    if (out_index) *out_index = pick.existing;
    return 1;
}
static int source_point(const GrCustomEditShape* s, float x, float y)
{
    int i;
    for (i = 0; i < s->point_count; ++i)
        if (absolute(s->points[i].source_x - x) <= GRCES_EPSILON &&
            absolute(s->points[i].source_y - y) <= GRCES_EPSILON) return i;
    return -1;
}
int grCustomEditShapeFindMirror(const GrCustomEditShape* s, unsigned int point)
{
    if (!s) return point < 4 ? (int)(point ^ 1) : -1;
    if (!counts_valid(s) || point >= s->point_count) return -1;
    return source_point(s, 1.0f - s->points[point].source_x,
                        s->points[point].source_y);
}
int grCustomEditShapeProjectBoundaryPair(const GrCustomEditShape* s,
    float x, float y, float metric_x, float metric_y,
    float* out_x, float* out_y, float* mirror_x, float* mirror_y,
    int* out_index, int* out_mirror_index)
{
    GrCustomEditShape identity;
    ShapeBoundaryPick pick;
    float mx, my, sx, sy;
    int mirror;
    if (!out_x || !out_y || !mirror_x || !mirror_y) return 0;
    if (!s) { grCustomEditShapeInit(&identity); s = &identity; }
    if (!boundary_pick(s, x, y, metric_x, metric_y, &pick)) return 0;
    sx = pick.existing >= 0 ? s->points[pick.existing].source_x : pick.source_x;
    sy = pick.existing >= 0 ? s->points[pick.existing].source_y : pick.source_y;
    mirror = source_point(s, 1.0f - sx, sy);
    if (mirror >= 0) {
        mx = s->points[mirror].target_x; my = s->points[mirror].target_y;
    } else if (absolute(1.0f - 2.0f * sx) <= GRCES_EPSILON) {
        mx = pick.target_x; my = pick.target_y;
    } else if (!grCustomEditShapeMap(s, 1.0f - sx, sy, &mx, &my)) return 0;
    *out_x = pick.target_x; *out_y = pick.target_y;
    *mirror_x = mx; *mirror_y = my;
    if (out_index) *out_index = pick.existing;
    if (out_mirror_index) *out_mirror_index = mirror;
    return 1;
}
static int insert_boundary(GrCustomEditShape* s,
    float x, float y, float metric_x, float metric_y, int* out_index)
{
    GrCustomEditShape candidate;
    ShapeBoundaryPick pick;
    int i, j, n, split = 0;
    if (!grCustomEditShapeValidate(s) ||
        !boundary_pick(s, x, y, metric_x, metric_y, &pick)) return 0;
    if (pick.existing >= 0) {
        if (out_index) *out_index = pick.existing;
        return 1;
    }
    if (s->point_count == GRCES_MAX_POINTS ||
        s->triangle_count == GRCES_MAX_TRIANGLES) return -1;
    candidate = *s; n = candidate.point_count++;
    candidate.points[n].source_x = pick.source_x;
    candidate.points[n].source_y = pick.source_y;
    candidate.points[n].target_x = pick.target_x;
    candidate.points[n].target_y = pick.target_y;
    for (i = 0; i < s->triangle_count; ++i) {
        unsigned char ids[3];
        ids[0] = s->triangles[i].a; ids[1] = s->triangles[i].b;
        ids[2] = s->triangles[i].c;
        for (j = 0; j < 3; ++j)
            if ((ids[j] == pick.a && ids[(j + 1) % 3] == pick.b) ||
                (ids[j] == pick.b && ids[(j + 1) % 3] == pick.a)) break;
        if (j == 3) continue;
        if (split) return 0;
        candidate.triangles[i] = triangle(ids[j], n, ids[(j + 2) % 3]);
        candidate.triangles[candidate.triangle_count++] =
            triangle(n, ids[(j + 1) % 3], ids[(j + 2) % 3]);
        split = 1;
    }
    if (!split || !grCustomEditShapeValidate(&candidate)) return 0;
    *s = candidate; if (out_index) *out_index = n;
    return 1;
}
int grCustomEditShapeInsertBoundary(GrCustomEditShape* s,
    float x, float y, float metric_x, float metric_y, int* out_index)
{
    return insert_boundary(s, x, y, metric_x, metric_y, out_index) == 1;
}
int grCustomEditShapeInsertBoundaryMirrored(GrCustomEditShape* s,
    float x, float y, float metric_x, float metric_y,
    int* out_index, int* out_mirror_index)
{
    GrCustomEditShape candidate;
    float mx, my;
    int index, mirror, status;
    if (!s) return 0;
    candidate = *s;
    status = insert_boundary(&candidate, x, y, metric_x, metric_y, &index);
    if (status != 1) return status;
    mirror = grCustomEditShapeFindMirror(&candidate, (unsigned int)index);
    if (mirror < 0) {
        if (!grCustomEditShapeMap(&candidate,
                1.0f - candidate.points[index].source_x,
                candidate.points[index].source_y, &mx, &my)) return 0;
        status = insert_boundary(&candidate, mx, my, metric_x, metric_y, &mirror);
        if (status != 1) return status;
        if (grCustomEditShapeFindMirror(&candidate, (unsigned int)index) != mirror)
            return 0;
    }
    *s = candidate;
    if (out_index) *out_index = index;
    if (out_mirror_index) *out_mirror_index = mirror;
    return 1;
}
static int deletion_neighbors(const GrCustomEditShapeTriangle* a,
    const GrCustomEditShapeTriangle* b, const unsigned char* remove)
{
    unsigned char x[3], y[3]; int i,j;
    x[0]=a->a;x[1]=a->b;x[2]=a->c;
    y[0]=b->a;y[1]=b->b;y[2]=b->c;
    for(i=0;i<3;++i) if(remove[x[i]] || remove[x[(i+1)%3]])
        for(j=0;j<3;++j)
            if(x[i]==y[(j+1)%3] && x[(i+1)%3]==y[j]) return 1;
    return 0;
}
static int deletion_diagonal(const GrCustomEditShape* s,
    const unsigned char* polygon, int count, int a, int b)
{
    int i,j,target,inside;
    if(b==a+1 || (a==0 && b==count-1)) return 1;
    for(target=0;target<2;++target) {
        const GrCustomEditShapePoint *p=&s->points[polygon[a]],
            *q=&s->points[polygon[b]];
        float ax=px(p,target),ay=py(p,target),bx=px(q,target),by=py(q,target);
        float mx=ax+(bx-ax)*0.5f,my=ay+(by-ay)*0.5f;
        if(!finite_value(mx) || !finite_value(my)) return 0;
        inside=0;
        for(i=0;i<count;++i) {
            const GrCustomEditShapePoint *u=&s->points[polygon[i]],*v;
            float ux,uy,vx,vy;
            j=(i+1)%count;v=&s->points[polygon[j]];
            ux=px(u,target);uy=py(u,target);vx=px(v,target);vy=py(v,target);
            if(i!=a && i!=b && j!=a && j!=b &&
                intersects(ax,ay,bx,by,ux,uy,vx,vy)) return 0;
            /* A diagonal may not skip a collinear boundary control. */
            if(intersects(mx,my,mx,my,ux,uy,vx,vy)) return 0;
            if((uy>my)!=(vy>my) && mx<ux+(my-uy)*(vx-ux)/(vy-uy))
                inside=!inside;
        }
        if(!inside) return 0;
    }
    return 1;
}
static int deletion_triangle(const GrCustomEditShape* s,int a,int b,int c)
{
    int target;
    for(target=0;target<2;++target) {
        float d=area(px(&s->points[a],target),py(&s->points[a],target),
            px(&s->points[b],target),py(&s->points[b],target),
            px(&s->points[c],target),py(&s->points[c],target));
        if(!finite_value(d) || d<=GRCES_MIN_AREA) return 0;
    }
    return 1;
}
static int deletion_triangulate(const GrCustomEditShape* source,
    GrCustomEditShape* candidate,const unsigned char* polygon,int count)
{
    /* Lower half: usable diagonals. Upper half: selected split, 255 if no
     * common triangulation exists. DP avoids greedy ears painting themselves
     * into a corner when the deformed polygon has different concavities. */
    unsigned char table[GRCES_MAX_POINTS][GRCES_MAX_POINTS];
    unsigned char left[GRCES_MAX_POINTS],right[GRCES_MAX_POINTS];
    int i,j,k,span,top;
    if(count<3 || count>GRCES_MAX_POINTS) return 0;
    memset(table,255,sizeof(table));
    for(i=0;i<count;++i) for(j=i+1;j<count;++j)
        table[j][i]=(unsigned char)deletion_diagonal(source,polygon,count,i,j);
    for(span=2;span<count;++span) for(i=0;i+span<count;++i) {
        j=i+span;if(!table[j][i]) continue;
        for(k=i+1;k<j;++k) {
            if((k>i+1 && table[i][k]==255) ||
               (j>k+1 && table[k][j]==255)) continue;
            if(deletion_triangle(source,polygon[i],polygon[k],polygon[j])) {
                table[i][j]=(unsigned char)k;break;
            }
        }
    }
    if(table[0][count-1]==255) return 0;
    top=1;left[0]=0;right[0]=(unsigned char)(count-1);
    while(top) {
        --top;i=left[top];j=right[top];k=table[i][j];
        if(k==255 || candidate->triangle_count==GRCES_MAX_TRIANGLES) return 0;
        candidate->triangles[candidate->triangle_count++]=
            triangle(polygon[i],polygon[k],polygon[j]);
        if(j>k+1) {left[top]=(unsigned char)k;right[top++]=(unsigned char)j;}
        if(k>i+1) {left[top]=(unsigned char)i;right[top++]=(unsigned char)k;}
    }
    return 1;
}
static int deletion_cavity(const GrCustomEditShape* source,
    GrCustomEditShape* candidate,const unsigned char* remove,
    const unsigned char* component,int count)
{
    ShapeEdge edges[GRCES_MAX_TRIANGLES*3];
    int next[GRCES_MAX_POINTS],previous[GRCES_MAX_POINTS];
    unsigned char polygon[GRCES_MAX_POINTS],ordered[GRCES_MAX_POINTS];
    int i,j,k,edge_count=0,boundary_count=0,start=GRCES_MAX_POINTS;
    int current,visited=0,point_count=0,first=0;
    for(i=0;i<GRCES_MAX_POINTS;++i) next[i]=previous[i]=-1;
    for(i=0;i<count;++i) {
        const GrCustomEditShapeTriangle* t=&source->triangles[component[i]];
        unsigned char ids[3];ids[0]=t->a;ids[1]=t->b;ids[2]=t->c;
        for(j=0;j<3;++j) {
            int a=ids[j],b=ids[(j+1)%3];
            for(k=0;k<edge_count;++k)
                if(edges[k].a==b && edges[k].b==a) break;
            if(k<edge_count) edges[k].count=2;
            else {
                edges[edge_count].a=(unsigned char)a;
                edges[edge_count].b=(unsigned char)b;
                edges[edge_count++].count=1;
            }
        }
    }
    for(i=0;i<edge_count;++i) if(edges[i].count==1) {
        int a=edges[i].a,b=edges[i].b;
        if(next[a]>=0 || previous[b]>=0) return 0;
        next[a]=b;previous[b]=a;++boundary_count;
        if(a<start) start=a;
    }
    if(start==GRCES_MAX_POINTS) return 0;
    current=start;
    do {
        if(current<0 || ++visited>GRCES_MAX_POINTS) return 0;
        if(!remove[current]) polygon[point_count++]=(unsigned char)current;
        current=next[current];
    } while(current!=start);
    /* Holes/pinched cavities need additional constraints. Refuse them rather
     * than removing an enclosed surviving control or changing unrelated cells. */
    if(visited!=boundary_count || point_count<3) return 0;
    for(i=1;i<point_count;++i) if(polygon[i]<polygon[first]) first=i;
    for(i=0;i<point_count;++i) ordered[i]=polygon[(first+i)%point_count];
    return deletion_triangulate(source,candidate,ordered,point_count);
}
int grCustomEditShapeDeletePoints(GrCustomEditShape* s,
    const unsigned char remove[GRCES_MAX_POINTS])
{
    GrCustomEditShape candidate;
    unsigned char pending[GRCES_MAX_TRIANGLES],component[GRCES_MAX_TRIANGLES];
    unsigned char indices[GRCES_MAX_POINTS];
    int i,j,head,count,removed=0;
    if(!remove || !grCustomEditShapeValidate(s)) return 0;
    for(i=0;i<GRCES_MAX_POINTS;++i) if(remove[i]) {
        if(i<4 || i>=s->point_count) return 0;
        ++removed;
    }
    if(!removed) return 0;
    memset(&candidate,0,sizeof(candidate));
    for(i=0;i<s->triangle_count;++i) {
        GrCustomEditShapeTriangle t=s->triangles[i];
        pending[i]=(unsigned char)(remove[t.a] || remove[t.b] || remove[t.c]);
        if(!pending[i]) candidate.triangles[candidate.triangle_count++]=t;
    }
    for(i=0;i<s->triangle_count;++i) if(pending[i]) {
        component[0]=(unsigned char)i;pending[i]=0;count=1;
        for(head=0;head<count;++head)
            for(j=0;j<s->triangle_count;++j) if(pending[j] &&
                deletion_neighbors(&s->triangles[component[head]],
                    &s->triangles[j],remove)) {
                component[count++]=(unsigned char)j;pending[j]=0;
            }
        if(!deletion_cavity(s,&candidate,remove,component,count)) return 0;
    }
    for(i=0;i<s->point_count;++i) if(!remove[i]) {
        indices[i]=(unsigned char)candidate.point_count;
        candidate.points[candidate.point_count++]=s->points[i];
        grCustomEditShapeSetHelper(&candidate,indices[i],grCustomEditShapeIsHelper(s,(unsigned int)i));
    }
    for(i=0;i<candidate.triangle_count;++i) {
        GrCustomEditShapeTriangle* t=&candidate.triangles[i];
        t->a=indices[t->a];t->b=indices[t->b];t->c=indices[t->c];
    }
    if(!grCustomEditShapeValidate(&candidate)) return 0;
    *s=candidate;return 1;
}
int grCustomEditShapeDelete(GrCustomEditShape* s,unsigned int point)
{
    unsigned char remove[GRCES_MAX_POINTS];
    if(point>=GRCES_MAX_POINTS) return 0;
    memset(remove,0,sizeof(remove));remove[point]=1;
    return grCustomEditShapeDeletePoints(s,remove);
}
int grCustomEditShapeDeletePair(GrCustomEditShape* s,unsigned int point,
    unsigned int mirror)
{
    unsigned char remove[GRCES_MAX_POINTS];
    if(point>=GRCES_MAX_POINTS || mirror>=GRCES_MAX_POINTS) return 0;
    memset(remove,0,sizeof(remove));remove[point]=remove[mirror]=1;
    return grCustomEditShapeDeletePoints(s,remove);
}
int grCustomEditShapeMove(GrCustomEditShape* s,unsigned int point,float x,float y)
{
    GrCustomEditShape candidate;
    if(!counts_valid(s)||point>=s->point_count||!finite_value(x)||!finite_value(y))return 0;
    candidate=*s;candidate.points[point].target_x=x;candidate.points[point].target_y=y;
    if(!grCustomEditShapeValidate(&candidate))return 0;
    *s=candidate;return 1;
}
int grCustomEditShapeMoveMirrored(GrCustomEditShape* s, unsigned int point,
                                 float x, float y)
{
    int mirror;
    if (!s) return 0;
    mirror = grCustomEditShapeFindMirror(s, point);
    return mirror >= 0 && grCustomEditShapeMovePair(s, point, (unsigned int)mirror, x, y);
}
int grCustomEditShapeMovePair(GrCustomEditShape* s, unsigned int point,
    unsigned int mirror, float x, float y)
{
    GrCustomEditShape candidate;
    float dx, dy;
    if (!counts_valid(s) || point >= s->point_count || mirror >= s->point_count ||
        !finite_value(x) || !finite_value(y)) return 0;
    candidate = *s;
    dx = x - s->points[point].target_x; dy = y - s->points[point].target_y;
    if (mirror == point) {
        candidate.points[point].target_y = y;
    } else {
        candidate.points[point].target_x = x;
        candidate.points[point].target_y = y;
        candidate.points[mirror].target_x -= dx;
        candidate.points[mirror].target_y += dy;
    }
    if (!grCustomEditShapeValidate(&candidate)) return 0;
    *s = candidate;
    return 1;
}
int grCustomEditShapeBounds(const GrCustomEditShape* s,float* left,float* right,float* bottom,float* top)
{
    int i;float l=0,r=1,b=0,t=1;
    if(!left||!right||!bottom||!top)return 0;
    if(s) {
        if(!counts_valid(s))return 0;
        l=r=s->points[0].target_x;b=t=s->points[0].target_y;
        for(i=0;i<s->point_count;++i) {
            float x=s->points[i].target_x,y=s->points[i].target_y;
            if(!finite_value(x)||!finite_value(y))return 0;
            if(x<l)l=x;if(x>r)r=x;if(y<b)b=y;if(y>t)t=y;
        }
    }
    *left=l;*right=r;*bottom=b;*top=t;return 1;
}
typedef union ShapeFloatBits { float f; unsigned int u; } ShapeFloatBits;
static unsigned int read_u16(const unsigned char* p)
{ return ((unsigned int)p[0]<<8)|p[1]; }
static void write_u16(unsigned char* p,unsigned int n)
{ p[0]=(unsigned char)(n>>8);p[1]=(unsigned char)n; }
static float read_float(const unsigned char* p)
{
    ShapeFloatBits v;v.u=((unsigned int)p[0]<<24)|((unsigned int)p[1]<<16)|
        ((unsigned int)p[2]<<8)|p[3];return v.f;
}
static void write_float(unsigned char* p,float f)
{
    ShapeFloatBits v;v.f=f;p[0]=(unsigned char)(v.u>>24);p[1]=(unsigned char)(v.u>>16);
    p[2]=(unsigned char)(v.u>>8);p[3]=(unsigned char)v.u;
}
unsigned int grCustomEditShapeEncodedSize(const GrCustomEditShape* s)
{
    if(!s)return 0;
    if(!s->point_count&&!s->triangle_count)return shape_has_helpers(s) ? 0 : 4;
    if(!grCustomEditShapeValidate(s))return 0;
    return 4U+16U*s->point_count+4U*s->triangle_count+
        (shape_has_helpers(s) ? GRCES_HELPER_BYTES : 0);
}
unsigned int grCustomEditShapeEncode(unsigned char* out,unsigned int capacity,const GrCustomEditShape* s)
{
    unsigned int size=grCustomEditShapeEncodedSize(s),i,at=4;
    if(!out||!size||capacity<size)return 0;
    write_u16(out,s->point_count|(shape_has_helpers(s)?GRCES_HELPER_FLAG:0));write_u16(out+2,s->triangle_count);
    for(i=0;i<s->point_count;++i,at+=16) {
        write_float(out+at,s->points[i].source_x);write_float(out+at+4,s->points[i].source_y);
        write_float(out+at+8,s->points[i].target_x);write_float(out+at+12,s->points[i].target_y);
    }
    for(i=0;i<s->triangle_count;++i,at+=4) {
        out[at]=s->triangles[i].a;out[at+1]=s->triangles[i].b;out[at+2]=s->triangles[i].c;out[at+3]=0;
    }
    if(shape_has_helpers(s))memcpy(out+at,s->helpers,GRCES_HELPER_BYTES);
    return size;
}
int grCustomEditShapeDecode(const unsigned char* data,unsigned int size,GrCustomEditShape* out,unsigned int* consumed)
{
    GrCustomEditShape s;unsigned int required,i,at=4,encoded_points,helpers;
    if(!data||!out||size<4)return 0;
    encoded_points=read_u16(data);helpers=encoded_points&GRCES_HELPER_FLAG;
    memset(&s,0,sizeof(s));s.point_count=(unsigned short)(encoded_points&~GRCES_HELPER_FLAG);s.triangle_count=(unsigned short)read_u16(data+2);
    if(s.point_count>GRCES_MAX_POINTS||s.triangle_count>GRCES_MAX_TRIANGLES)return 0;
    required=4U+16U*s.point_count+4U*s.triangle_count+(helpers?GRCES_HELPER_BYTES:0);if(required>size)return 0;
    if(helpers && (!s.point_count || !s.triangle_count))return 0;
    for(i=0;i<s.point_count;++i,at+=16) {
        s.points[i].source_x=read_float(data+at);s.points[i].source_y=read_float(data+at+4);
        s.points[i].target_x=read_float(data+at+8);s.points[i].target_y=read_float(data+at+12);
    }
    for(i=0;i<s.triangle_count;++i,at+=4) {
        s.triangles[i]=triangle(data[at],data[at+1],data[at+2]);if(data[at+3])return 0;
    }
    if(helpers) {
        memcpy(s.helpers,data+at,GRCES_HELPER_BYTES);
        if(!shape_has_helpers(&s))return 0;
    }
    if((s.point_count||s.triangle_count)&&!grCustomEditShapeValidate(&s))return 0;
    *out=s;if(consumed)*consumed=required;return 1;
}
