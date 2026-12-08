#ifndef MELEE_GR_GRCUSTOMEDITMOTION_H
#define MELEE_GR_GRCUSTOMEDITMOTION_H

/* Portable C89 value shared by the model, runtime, and card codec. Points are
 * offsets from the component origin; geometry scale/rotation never alter them.
 * Point zero is editable like every other point. */
#define GR_CUSTOM_EDIT_MOTION_POINTS 4
#define GR_CUSTOM_EDIT_MOTION_LIMIT 20000.0F
typedef struct GrCustomEditMotionPoint { float x, y; } GrCustomEditMotionPoint;
typedef struct GrCustomEditMotion {
    unsigned char type, count; /* 0 static, 1 two-point ping-pong, 2 closed loop */
    unsigned short period, phase, reserved;
    GrCustomEditMotionPoint points[GR_CUSTOM_EDIT_MOTION_POINTS];
} GrCustomEditMotion;

#endif
