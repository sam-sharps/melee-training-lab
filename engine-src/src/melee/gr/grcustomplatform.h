#ifndef MELEE_GR_GRCUSTOMPLATFORM_H
#define MELEE_GR_GRCUSTOMPLATFORM_H

/* Only storage/SDK ABI differences live here. Editor state transitions,
 * geometry, serialization and menu rules use the same source on both targets.
 * Descriptor slots are distinct from live HSD pointers: resolve only slots. */
#if defined(TARGET_PC)
#include <pc/disc.h>
#define GR_CUSTOM_DISC_STRUCT DISC_STRUCT
#define GR_CUSTOM_DP(type, slot) DP(type, slot)
#define GR_CUSTOM_DP_SET(slot, pointer) DP_SET(slot, pointer)
#define GR_CUSTOM_DISC_U32 DiscU32
#define GR_CUSTOM_U32_AT(values, index) ((values)[index].v)
#define GR_CUSTOM_DISC_VEC2 DiscVec2
#define GR_CUSTOM_PTR_TABLE(type) DiscU32*
#define GR_CUSTOM_PTR_AT(type, values, index) DP(type, (values)[index].v)
#define GR_CUSTOM_MAP_DESC(head, index) MAP_GOBJ_DESC(head, index)
#define GR_CUSTOM_COLL_LINE(line) ((line).inner)
#define GR_CUSTOM_COLL_BASE_X(vertex) ((vertex).base_pos.x)
#define GR_CUSTOM_COLL_BASE_Y(vertex) ((vertex).base_pos.y)
#define GR_CUSTOM_COLL_PREV_X(vertex) ((vertex).prev_pos.x)
#define GR_CUSTOM_COLL_PREV_Y(vertex) ((vertex).prev_pos.y)
#define GR_CUSTOM_TEXT_BUFFER(text, buffer) ((text)->sis_buffer = (SIS*) (buffer))
#define GR_CUSTOM_TEXT_STACK(text, buffer, capacity) do { \
    (text)->string_buffer = (char*) (buffer); \
    (text)->x6E = (capacity); \
} while (0)
#define GR_CUSTOM_TOUCH_LINE_RESULT lbColl_80008D30_arg1
#else
#define GR_CUSTOM_DISC_STRUCT
#define GR_CUSTOM_DP(type, slot) ((type*) (slot))
#define GR_CUSTOM_DP_SET(slot, pointer) ((slot) = (pointer))
#define GR_CUSTOM_DISC_U32 u32
#define GR_CUSTOM_U32_AT(values, index) ((values)[index])
#define GR_CUSTOM_DISC_VEC2 Vec2
#define GR_CUSTOM_PTR_TABLE(type) type**
#define GR_CUSTOM_PTR_AT(type, values, index) ((values)[index])
#define GR_CUSTOM_MAP_DESC(head, index) (&(head)->unk8[index])
#define GR_CUSTOM_COLL_LINE(line) ((line).x0)
#define GR_CUSTOM_COLL_BASE_X(vertex) ((vertex).x0)
#define GR_CUSTOM_COLL_BASE_Y(vertex) ((vertex).x4)
#define GR_CUSTOM_COLL_PREV_X(vertex) ((vertex).x10)
#define GR_CUSTOM_COLL_PREV_Y(vertex) ((vertex).x14)
#define GR_CUSTOM_TEXT_BUFFER(text, buffer) ((text)->sis_buffer = (buffer))
#define GR_CUSTOM_TEXT_STACK(text, buffer, capacity) do { \
    (text)->state_stack = (buffer); \
    (text)->state_stack_capacity = (capacity); \
} while (0)
#define GR_CUSTOM_TOUCH_LINE_RESULT DynamicsDesc
#endif

#endif
