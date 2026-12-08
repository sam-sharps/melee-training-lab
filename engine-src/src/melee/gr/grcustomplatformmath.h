#ifndef MELEE_GR_GRCUSTOMPLATFORMMATH_H
#define MELEE_GR_GRCUSTOMPLATFORMMATH_H

/* Deterministic target math for the shared editor model. Host-only model
 * fixtures retain ordinary libm; the two shipped targets keep their existing
 * float/trigonometry implementations and rounding behavior. */
#if defined(TARGET_PC)
#include <float.h>
/* The native game already vendors these functions for deterministic netplay.
 * Match the console editor's float trigonometry; never use host double libm. */
extern double pc_rank_exp(double);
extern double pc_rank_sqrt(double);
#define sqrt(x) pc_rank_sqrt((double) (x))
#define cos(x) ((double) cosf((float) (x)))
#define sin(x) ((double) sinf((float) (x)))
#define atan2(y, x) ((double) atan2f((float) (y), (float) (x)))
#define exp(x) pc_rank_exp((double) (x))
#elif defined(__MWERKS__) || defined(LINT)
#include <math_ppc.h>
/* The target MSL has no float.h or double-precision transcendental API. */
#define FLT_MAX 3.402823466e+38F
extern float expf(float);
#define sqrt(x) sqrtf((float) (x))
#define cos(x) cosf((float) (x))
#define sin(x) sinf((float) (x))
#define atan2(y, x) atan2f((float) (y), (float) (x))
#define exp(x) expf((float) (x))
#else
#include <float.h>
#endif

#endif
