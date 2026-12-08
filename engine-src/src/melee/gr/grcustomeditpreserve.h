#ifndef MELEE_GR_GRCUSTOMEDITPRESERVE_H
#define MELEE_GR_GRCUSTOMEDITPRESERVE_H

#include "grcustomeditshape.h"

/* Edit-time helpers only. The resulting ordinary shape uses the existing
 * codec, collision splitter and renderer. axis 0 follows a vertical source
 * cross-section, axis 1 a horizontal one. mirror is -1 or a stable point ID.
 * Prepare preserves the complete old field, adding only section/edge
 * intersections. Thin preparation subdivides every existing source column
 * so other authored bends can remain fixed. 1 success, 0 invalid, -1 capacity;
 * failure is atomic. */
int grCustomEditPreservePrepare(GrCustomEditShape* shape,
    unsigned int point, int mirror, int axis, int thin);

/* Solve against the prepared GESTURE-START targets, not last frame's result.
 * Metrics are the physical lengths of the normalized local axes. General
 * pieces use bounded ARAP on hidden supports; fixed[] is an immutable anchor
 * mask (selected point/pair overrides it). Thin pieces move only the selected
 * source column and its paired column: this exactly preserves their transverse displacement,
 * including outside the cage, rather than promising normal-offset thickness
 * at a sharp corner. Outputs are untouched on invalid/folded results. */
int grCustomEditPreserveSolve(const GrCustomEditShape* rest,
    unsigned int point, int mirror, float x, float y,
    float metric_x, float metric_y, int axis, int thin,
    const unsigned char* fixed, GrCustomEditShape* out);

/* Native gesture variant: a rejected general-piece solve may repair artificial
 * diagonals and re-solve, preserving the rest field but latching its equivalent
 * topology. This prevents threshold oscillation rebuilding render topology.
 * The same hard mask applies; missing masks and failures leave outputs intact. */
int grCustomEditPreserveSolvePrepared(GrCustomEditShape* rest,
    unsigned int point, int mirror, float x, float y,
    float metric_x, float metric_y, int axis, int thin,
    const unsigned char* fixed, GrCustomEditShape* out);

#endif
