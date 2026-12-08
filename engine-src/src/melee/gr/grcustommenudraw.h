#ifndef MELEE_GR_CUSTOM_MENU_DRAW_H
#define MELEE_GR_CUSTOM_MENU_DRAW_H

#include <Runtime/platform.h>

/* Shared 640x480 screen-space presentation. Call the primitives only inside
 * grCustomMenuDraw; the caller owns its render GObj, data and input lifecycle. */
/* CRT title-safe area: essential labels/actions belong within this rectangle.
 * Background art and the gameplay/editor world may still fill the viewport. */
#define GR_MENU_SAFE_LEFT 64.0F
#define GR_MENU_SAFE_TOP 48.0F
#define GR_MENU_SAFE_RIGHT 576.0F
#define GR_MENU_SAFE_BOTTOM 432.0F
#define GR_MENU_SAFE_WIDTH (GR_MENU_SAFE_RIGHT - GR_MENU_SAFE_LEFT)
#define GR_MENU_SAFE_HEIGHT (GR_MENU_SAFE_BOTTOM - GR_MENU_SAFE_TOP)

typedef enum GrCustomMenuColor {
    GR_MENU_INK,
    GR_MENU_PANEL,
    GR_MENU_WHITE,
    GR_MENU_MUTED,
    GR_MENU_AMBER,
    GR_MENU_CYAN,
    GR_MENU_GREEN,
    GR_MENU_RED,
    GR_MENU_GRAY,
    GR_MENU_PURPLE
} GrCustomMenuColor;

typedef enum GrCustomMenuButton {
    GR_MENU_BUTTON_NONE,
    GR_MENU_BUTTON_A,
    GR_MENU_BUTTON_B,
    GR_MENU_BUTTON_X,
    GR_MENU_BUTTON_Y,
    GR_MENU_BUTTON_Z,
    GR_MENU_BUTTON_L,
    GR_MENU_BUTTON_R,
    GR_MENU_BUTTON_STICK,
    GR_MENU_BUTTON_CSTICK,
    GR_MENU_BUTTON_DPAD,
    GR_MENU_BUTTON_DPAD_DOWN,
    GR_MENU_BUTTON_DPAD_LR,
    GR_MENU_BUTTON_START,
    GR_MENU_BUTTON_LR
} GrCustomMenuButton;

#if MELEE_STAGE_BUILDER_MOD
void grCustomMenuDraw(void (*draw)(void));
void grCustomMenuRect(f32 x, f32 y, f32 w, f32 h,
                      GrCustomMenuColor color, u8 alpha);
void grCustomMenuOutline(f32 x, f32 y, f32 w, f32 h,
                         GrCustomMenuColor color);
/* Unlike editor labels, menu text preserves lowercase in authored names.
 * Width clipping uses '..'; no allocations or SIS objects are created. */
void grCustomMenuText(const char* value, f32 x, f32 y, f32 scale,
                      f32 max_width, GrCustomMenuColor color);
void grCustomMenuCursor(f32 x, f32 y, bool has_target, bool dragging);
void grCustomMenuButtonIcon(GrCustomMenuButton key, f32 x, f32 y, f32 scale);
#endif

#endif
