#ifndef MELEE_GR_GRCUSTOMSHAPECOLLISION_H
#define MELEE_GR_GRCUSTOMSHAPECOLLISION_H

#if defined(__MWERKS__) || defined(LINT)
#include <melee/gr/grcustomeditshape.h>
#else
#include "grcustomeditshape.h"
#endif

#define GR_CUSTOM_SHAPE_COLLISION_MAX_SEGMENTS 256

typedef struct GrCustomShapeCollisionSegment {
    float t0, t1; /* Parameters along the original directed source line. */
    float x0, y0, x1, y1; /* Warped normalized endpoints, same direction. */
    float jacobian[4]; /* Row-major normalized cell linear transform. */
} GrCustomShapeCollisionSegment;

/* A synchronous batch owns its validated cage snapshot. Treat fields as
 * private after Prepare; changing or freeing the source cannot affect it.
 * Every Prepare validates the cage. Only immutable source split plans may be
 * reused across batches; target coefficients and checks are batch-owned.
 * No heap allocation. */
typedef struct GrCustomShapeCollisionContext {
    GrCustomEditShape shape;
    int valid, has_shape;
    /* Per-cell target coefficients owned by the synchronous batch, so no
     * target/source cache invalidation is needed. */
    float affine[GRCES_MAX_TRIANGLES][6];
    unsigned char affine_valid[GRCES_MAX_TRIANGLES];
} GrCustomShapeCollisionContext;

/* NULL shape prepares identity. Failure invalidates the context, including
 * a previously successful one; SplitPrepared then fails without output. */
int grCustomShapeCollisionPrepare(GrCustomShapeCollisionContext* context,
    const GrCustomEditShape* shape);
int grCustomShapeCollisionSplitPrepared(const GrCustomShapeCollisionContext* context,
    float x0, float y0, float x1, float y1,
    GrCustomShapeCollisionSegment* out, unsigned int capacity);

/* Split a line at all source-cell edges before deforming it. Shape endpoints
 * must be inside the unit cage (boundary included); NULL is identity and has
 * no coordinate bounds. Returns segment count, 0 for identical endpoints,
 * or -1 for invalid input/capacity. Failure never changes output. Caller owns
 * total runtime capacity and source endpoint adjacency/ledge inheritance. */
int grCustomShapeCollisionSplit(const GrCustomEditShape* shape,
    float x0, float y0, float x1, float y1,
    GrCustomShapeCollisionSegment* out, unsigned int capacity);

#endif
