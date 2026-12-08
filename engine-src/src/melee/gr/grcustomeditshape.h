#ifndef MELEE_GR_GRCUSTOMEDITSHAPE_H
#define MELEE_GR_GRCUSTOMEDITSHAPE_H

/* Portable C89 cage deformation. Both coordinate pairs are normalized to the
 * immutable component collision bounds, before the piece's affine transform.
 * Controls 0..3 have source positions BL, BR, TR, TL of the unit square.
 * Extra controls append indices; deletion compacts surviving controls.
 * Source topology is explicitly stored.
 */
#define GRCES_MAX_POINTS 64
#define GRCES_MAX_TRIANGLES 122
#define GRCES_EPSILON 0.000001f
#define GRCES_MIN_AREA 0.000001f /* Signed doubled triangle area. */
#define GRCES_HELPER_BYTES 8
#define GRCES_HELPER_FLAG 0x8000U
#define GRCES_ENCODED_MAX_SIZE (4 + GRCES_MAX_POINTS * 16 + GRCES_MAX_TRIANGLES * 4 + GRCES_HELPER_BYTES)

typedef struct GrCustomEditShapePoint {
    float source_x, source_y, target_x, target_y;
} GrCustomEditShapePoint;
typedef struct GrCustomEditShapeTriangle {
    unsigned char a, b, c;
} GrCustomEditShapeTriangle;
typedef struct GrCustomEditShape {
    unsigned short point_count, triangle_count;
    GrCustomEditShapePoint points[GRCES_MAX_POINTS];
    GrCustomEditShapeTriangle triangles[GRCES_MAX_TRIANGLES];
    /* Solver-owned controls, bit i%8 in byte i/8. Unmarked legacy controls
     * remain authored. Geometry consumers do not interpret these edit roles. */
    unsigned char helpers[GRCES_HELPER_BYTES];
} GrCustomEditShape;

void grCustomEditShapeInit(GrCustomEditShape* shape);
int grCustomEditShapeIsHelper(const GrCustomEditShape* shape, unsigned int point);
int grCustomEditShapeSetHelper(GrCustomEditShape* shape, unsigned int point, int helper);
int grCustomEditShapeValidate(const GrCustomEditShape* shape);
int grCustomEditShapeEqual(const GrCustomEditShape* a,
                           const GrCustomEditShape* b);
/* Returns the first containing source/target cell, or -1 outside the cage. */
int grCustomEditShapeFindCell(const GrCustomEditShape* shape,
                              float x, float y, int target);
/* x'=out[0]*x+out[1]*y+out[2]; y'=out[3]*x+out[4]*y+out[5]. */
int grCustomEditShapeCellAffine(const GrCustomEditShape* shape,
                                unsigned int triangle, float out[6]);
/* Outside: A(p)+F(clamp(p))-A(clamp(p)); A uses original controls 0,1,2.
 * NULL means inherited identity. Failure leaves output coordinates unchanged. */
int grCustomEditShapeMap(const GrCustomEditShape* shape, float x, float y,
                         float* out_x, float* out_y);
/* Inverse inside the deformed cage only, for insertion and controller picking. */
int grCustomEditShapeUnmap(const GrCustomEditShape* shape, float x, float y,
                           float* out_x, float* out_y);
/* Insert in target space without changing the mapping. Reject existing points,
 * outside picks, capacity, invalid cells. Atomic failure; optional new index. */
int grCustomEditShapeInsert(GrCustomEditShape* shape, float x, float y,
                            int* out_index);
/* Source-space insertion/reuse for an immutable imported collision vertex.
 * Returns 1 success, 0 invalid, -1 capacity; atomic including output index. */
int grCustomEditShapeEnsureSource(GrCustomEditShape* shape, float x, float y,
                                  int* out_index);
/* Improve source-cell angles in physical space before a gesture. Bounded edge
 * flips only cross cells with the same old affine map, retaining saved bends
 * and every control verbatim. No new controls; atomic invalid-input failure. */
int grCustomEditShapeImproveTopology(GrCustomEditShape* shape,
                                     float metric_x, float metric_y);
/* Constraint-aware conditioning retains caller-owned source edge chains. */
typedef int (*GrCustomEditShapeEdgeConstraint)(const void* context,
    const GrCustomEditShapePoint* a,const GrCustomEditShapePoint* b);
int grCustomEditShapeImproveTopologyConstrained(GrCustomEditShape* shape,
    float metric_x,float metric_y,GrCustomEditShapeEdgeConstraint locked,
    const void* context);
/* Recover a target fold caused by an artificial diagonal, without moving any
 * controls. Both shapes initially share source topology; only rest-affine edges
 * may flip. The rest field and old bends remain intact. On success, latch the
 * new rest topology for subsequent solves. Both outputs are atomic on failure. */
int grCustomEditShapeRepairTopology(GrCustomEditShape* rest,
                                    GrCustomEditShape* target);
/* Sorted source parameters where a segment crosses affine cells, including
 * 0 and 1. The caller supplies GRCES_LINE_CUTS floats. No mutation. */
#define GRCES_LINE_CUTS (GRCES_MAX_TRIANGLES * 3 + 2)
int grCustomEditShapeLineCuts(const GrCustomEditShape* shape,
    float x0, float y0, float x1, float y1, float cuts[GRCES_LINE_CUTS]);
/* Closest point on a source segment AFTER deformation; split at all cell
 * edges, rather than approximating a curved edge by its endpoint chord. */
int grCustomEditShapeProjectLine(const GrCustomEditShape* shape,
    float x0, float y0, float x1, float y1, float x, float y,
    float metric_x, float metric_y, float* out_x, float* out_y, float* out_t);
/* Bits 1/2 indicate a usable transformed X/Y span in EVERY split fragment.
 * Runtime still validates final world float precision before publishing. */
int grCustomEditShapeLineAxisMask(const GrCustomEditShape* shape,
    float x0, float y0, float x1, float y1,
    float xx, float xy, float yx, float yy);
/* Closest outside cage edge in target space. Axis metrics are the component's
 * scaled width/height, so nonuniform pieces use world distance, not normalized
 * distance. NULL shape means identity. The input shape must be valid. Existing
 * endpoints return their index; otherwise -1. Outputs are unchanged on error. */
int grCustomEditShapeProjectBoundary(const GrCustomEditShape* shape,
    float x, float y, float metric_x, float metric_y,
    float* out_x, float* out_y, int* out_index);
/* Reflect the projected immutable source X, then map it through the current
 * deformation. Preview only: no mutation or full topology validation. Existing
 * controls retain their exact targets; indices are -1 for new controls. */
int grCustomEditShapeProjectBoundaryPair(const GrCustomEditShape* shape,
    float x, float y, float metric_x, float metric_y,
    float* out_x, float* out_y, float* mirror_x, float* mirror_y,
    int* out_index, int* out_mirror_index);
/* Counterpart by immutable source (1-x,y), including self on the center line.
 * NULL means identity; missing/invalid controls return -1. */
int grCustomEditShapeFindMirror(const GrCustomEditShape* shape,
                              unsigned int point);
/* User insertion: snap anywhere to the closest outside edge, preserve the
 * mapping and select an existing endpoint instead of adding a duplicate.
 * Old interior controls remain valid but are never insertion targets. */
int grCustomEditShapeInsertBoundary(GrCustomEditShape* shape,
    float x, float y, float metric_x, float metric_y, int* out_index);
/* Atomic paired insertion, preserving both current target positions. Returns
 * 1 on success, 0 for invalid geometry/input, -1 for insufficient capacity.
 * Failure preserves the shape and both optional output indices. */
int grCustomEditShapeInsertBoundaryMirrored(GrCustomEditShape* shape,
    float x, float y, float metric_x, float metric_y,
    int* out_index, int* out_mirror_index);
/* Remove selected added controls, closing their cavities with triangles valid
 * in source and target space. Surviving points retain their exact coordinates
 * and order; indices compact after deletion. Controls 0..3 are required.
 * The mask has GRCES_MAX_POINTS entries. A failed/empty deletion is atomic. */
int grCustomEditShapeDeletePoints(GrCustomEditShape* shape,
    const unsigned char remove[GRCES_MAX_POINTS]);
int grCustomEditShapeDelete(GrCustomEditShape* shape, unsigned int point);
int grCustomEditShapeDeletePair(GrCustomEditShape* shape, unsigned int point,
    unsigned int mirror);
/* Move only one target coordinate pair; reject collapsed/inverted/crossed cells.
 * Sources and all other targets remain unchanged, including on failure. */
int grCustomEditShapeMove(GrCustomEditShape* shape, unsigned int point,
                          float x, float y);
/* Apply the primary target delta and its reflected local delta to the existing
 * counterpart, validating only the final pair. Center controls move vertically.
 * No target snapping or permanent links; failure leaves the shape unchanged. */
int grCustomEditShapeMoveMirrored(GrCustomEditShape* shape, unsigned int point,
                                 float x, float y);
/* Explicit immutable outline association, including modest source rounding.
 * Caller resolves the pair; only final geometry is validated. */
int grCustomEditShapeMovePair(GrCustomEditShape* shape, unsigned int point,
    unsigned int mirror, float x, float y);
int grCustomEditShapeBounds(const GrCustomEditShape* shape,
                            float* left, float* right, float* bottom, float* top);
/* Big-endian counts, four f32s per point, then a/b/c/zero per triangle.
 * Nonempty helper roles set GRCES_HELPER_FLAG in the encoded point count and
 * append eight mask bytes. Zero-mask shapes retain the original exact bytes.
 * A zero-count shape encodes an explicit reset in four bytes. Decode is atomic. */
unsigned int grCustomEditShapeEncodedSize(const GrCustomEditShape* shape);
unsigned int grCustomEditShapeEncode(unsigned char* out, unsigned int capacity,
                                     const GrCustomEditShape* shape);
int grCustomEditShapeDecode(const unsigned char* data, unsigned int size,
                            GrCustomEditShape* out, unsigned int* consumed);

#endif
