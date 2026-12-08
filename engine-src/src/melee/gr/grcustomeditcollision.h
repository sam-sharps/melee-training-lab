#ifndef MELEE_GR_GRCUSTOMEDITCOLLISION_H
#define MELEE_GR_GRCUSTOMEDITCOLLISION_H

/* Stable original package line IDs, never generated collision fragments.
 * Auto is represented by absence from the sorted sparse entries. */
#define GRCECK_AUTO 0U
#define GRCECK_FLOOR 1U
#define GRCECK_CEILING 2U
#define GRCECK_LEFT_WALL 3U
#define GRCECK_RIGHT_WALL 4U
#define GRCECK_MAX_ENTRIES 64U

typedef struct GrCustomEditCollisionKindEntry {
    unsigned short line_id;
    unsigned char kind;
    unsigned char reserved;
} GrCustomEditCollisionKindEntry;

typedef struct GrCustomEditCollisionKinds {
    unsigned short count;
    unsigned short reserved;
    GrCustomEditCollisionKindEntry entries[GRCECK_MAX_ENTRIES];
} GrCustomEditCollisionKinds;

#endif
