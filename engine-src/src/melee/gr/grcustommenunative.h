#ifndef MELEE_GR_CUSTOM_MENU_NATIVE_H
#define MELEE_GR_CUSTOM_MENU_NATIVE_H

#include <Runtime/platform.h>
#include <dolphin/gx/GXStruct.h>

/* Pixel-space labels using Melee's built-in proportional SIS font. Begin a
 * batch inside grCustomMenuDraw, interleave Text with custom panels/icons, then
 * call End LAST in that draw callback. End draws the labels over the geometry;
 * grCustomMenuDraw restores GX state afterward. No SIS heap or scene font
 * archive is needed, and no caller strings survive the current frame.
 *
 * Positions are top-left anchors in 640x480 pixels. Height is the native glyph
 * cell height, quantized to 1/8 pixel (1..64). Width is an advance-width limit;
 * long labels get an ellipsis at the same height, never a smaller font. Text is
 * single-line ASCII; controls become spaces, unsupported UTF-8 characters '?',
 * and the grave accent uses the native apostrophe glyph.
 * Labels are bounded to 192 glyphs. Measure uses the same bounded conversion.
 * RGB labels are opaque (alpha 255); alpha 0 skips a label. Other alpha values
 * are unsupported. Text returns false for invalid inputs or a full batch and
 * leaves previously accepted labels intact. An empty label succeeds.
 */
void grCustomNativeMenuBegin(void);
bool grCustomNativeMenuText(const char* value, f32 x, f32 y, f32 pixel_height,
                            f32 max_width, GXColor color);
f32 grCustomNativeMenuMeasure(const char* value, f32 pixel_height);
void grCustomNativeMenuEnd(void);

#endif
