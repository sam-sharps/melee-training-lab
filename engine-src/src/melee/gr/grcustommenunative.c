#include "grcustommenunative.h"
#include "grcustomplatform.h"

#include <string.h>
#include <sysdolphin/baselib/sislib.h>
#include <sysdolphin/baselib/sislib_font.h>

enum {
    NATIVE_MENU_BUFFER_SIZE = 8192,
    NATIVE_MENU_LABEL_GLYPHS = 192,
    /* A label saves only RGB (4 bytes) and scale (5 bytes). The native width
     * scanner temporarily saves scale as well, without nesting labels. */
    NATIVE_MENU_STATE_SIZE = 64,
    NATIVE_MENU_ENTRY_BYTES = 16
};

typedef struct NativeMenuLabel {
    u16 glyphs[NATIVE_MENU_LABEL_GLYPHS];
    u16 count;
    bool truncated;
    f32 width;
} NativeMenuLabel;

static u8 nativeMenuBuffer[NATIVE_MENU_BUFFER_SIZE];
static u8 nativeMenuState[NATIVE_MENU_STATE_SIZE];
static u32 nativeMenuUsed;
static bool nativeMenuActive;

static u16 nativeMenuScale(f32 height)
{
    if (!(height >= 1.0F && height <= 64.0F)) {
        return 0;
    }
    return (u16) (height * 8.0F + 0.5F);
}

static u16 nativeMenuGlyph(u8 ascii)
{
    SisGlyphCode* code;
    /* The native Shift-JIS table omits ASCII's grave accent between '_' and
     * 'a'. Use its apostrophe for that unsupported accent and skip the hole
     * when indexing lowercase letters and the remaining punctuation. */
    if (ascii == '`') {
        ascii = '\'';
    }
    code = &HSD_SisLib_8040C680[ascii - (ascii >= 'a' ? 33 : 32)];
    return (u16) ((code->hi << 8) | code->lo);
}

static f32 nativeMenuAdvance(u16 glyph, f32 scale)
{
    TextGlyphMetrics* metrics = &HSD_SisLib_8040CB00[glyph - 0x2000];
    return (34 - metrics->left - metrics->right) * scale;
}

static void nativeMenuReadLabel(NativeMenuLabel* label, const char* value,
                                f32 scale)
{
    const u8* cursor = (const u8*) value;
    label->count = 0;
    label->width = 0;
    while (*cursor && label->count < NATIVE_MENU_LABEL_GLYPHS) {
        u8 ascii = *cursor++;
        u16 glyph;
        if (ascii >= 128) {
            int remaining = ascii >= 0xF0 && ascii <= 0xF4 ? 3 :
                            ascii >= 0xE0 && ascii <= 0xEF ? 2 :
                            ascii >= 0xC2 && ascii <= 0xDF ? 1 : 0;
            while (remaining && (*cursor & 0xC0) == 0x80) {
                cursor++;
                remaining--;
            }
            ascii = '?';
        } else if (ascii < 32 || ascii == 127) {
            ascii = ' ';
        }
        glyph = nativeMenuGlyph(ascii);
        label->glyphs[label->count++] = glyph;
        label->width += nativeMenuAdvance(glyph, scale);
    }
    label->truncated = *cursor != 0;
}

static void nativeMenuFitLabel(NativeMenuLabel* label, f32 scale, f32 width)
{
    u16 period = nativeMenuGlyph('.');
    f32 dot_width = nativeMenuAdvance(period, scale);
    f32 ellipsis = dot_width * 3;
    int dots = 3;
    if (!label->truncated && label->width <= width) {
        return;
    }
    /* A very narrow cell still shows only as many periods as actually fit. */
    while (dots && ellipsis > width) {
        dots--;
        ellipsis -= dot_width;
    }
    while (label->count &&
           (label->width + ellipsis > width ||
            label->count + dots > NATIVE_MENU_LABEL_GLYPHS))
    {
        label->count--;
        label->width -= nativeMenuAdvance(label->glyphs[label->count], scale);
    }
    while (dots--) {
        label->glyphs[label->count++] = period;
        label->width += dot_width;
    }
}

static void nativeMenuPut16(u16 value)
{
    nativeMenuBuffer[nativeMenuUsed++] = value >> 8;
    nativeMenuBuffer[nativeMenuUsed++] = value & 0xFF;
}

void grCustomNativeMenuBegin(void)
{
    nativeMenuUsed = 0;
    nativeMenuBuffer[0] = 0;
    nativeMenuActive = true;
}

f32 grCustomNativeMenuMeasure(const char* value, f32 pixel_height)
{
    NativeMenuLabel label;
    u16 scale = nativeMenuScale(pixel_height);
    if (!value || !scale) {
        return 0;
    }
    nativeMenuReadLabel(&label, value, scale / 256.0F);
    return label.width;
}

bool grCustomNativeMenuText(const char* value, f32 x, f32 y, f32 pixel_height,
                            f32 max_width, GXColor color)
{
    NativeMenuLabel label;
    u16 scale = nativeMenuScale(pixel_height);
    u16 i, left, top;
    if (!nativeMenuActive || !value || !scale ||
        !(x >= 0 && x <= 640 && y >= 0 && y <= 480) ||
        !(max_width > 0) || (color.a != 0 && color.a != 255))
    {
        return false;
    }
    left = (u16) (x + 0.5F);
    top = (u16) (y + 0.5F);
    if (top + scale / 8.0F > 480) {
        return false;
    }
    if (color.a == 0 || !value[0]) {
        return true;
    }
    if (max_width > 640 - left) {
        max_width = 640 - left;
    }
    nativeMenuReadLabel(&label, value, scale / 256.0F);
    nativeMenuFitLabel(&label, scale / 256.0F, max_width);
    if (!label.count) {
        return true;
    }
    if (nativeMenuUsed + NATIVE_MENU_ENTRY_BYTES + label.count * 2 + 1 >
        NATIVE_MENU_BUFFER_SIZE)
    {
        return false;
    }
    /* Set scale before positioning: the native width scanner starts its line
     * height at the current scale. Setting it afterward would lower small text
     * by (32 - height) pixels. Balance each label to bound the SIS state stack. */
    nativeMenuBuffer[nativeMenuUsed++] = 14;
    nativeMenuPut16(scale);
    nativeMenuPut16(scale);
    nativeMenuBuffer[nativeMenuUsed++] = 7;
    nativeMenuPut16(left);
    nativeMenuPut16(top);
    nativeMenuBuffer[nativeMenuUsed++] = 12;
    nativeMenuBuffer[nativeMenuUsed++] = color.r;
    nativeMenuBuffer[nativeMenuUsed++] = color.g;
    nativeMenuBuffer[nativeMenuUsed++] = color.b;
    for (i = 0; i < label.count; i++) {
        nativeMenuPut16(label.glyphs[i]);
    }
    nativeMenuBuffer[nativeMenuUsed++] = 13;
    nativeMenuBuffer[nativeMenuUsed++] = 15;
    nativeMenuBuffer[nativeMenuUsed] = 0;
    return true;
}

void grCustomNativeMenuEnd(void)
{
    HSD_Text text;
    if (!nativeMenuActive) {
        return;
    }
    nativeMenuActive = false;
    if (!nativeMenuUsed) {
        return;
    }
    memset(&text, 0, sizeof(text));
    memset(nativeMenuState, 0, sizeof(nativeMenuState));
    text.box_size_x = 640;
    text.box_size_y = 480;
    text.font_size.x = text.font_size.y = 1;
    text.x34.x = text.x34.y = text.x80.x = text.x80.y = 1;
    text.text_color.r = text.text_color.g = text.text_color.b = 255;
    text.text_color.a = 255;
    text.active_color = text.text_color;
    text.default_kerning = text.kerning = 1;
    GR_CUSTOM_TEXT_BUFFER(&text, nativeMenuBuffer);
    GR_CUSTOM_TEXT_STACK(&text, nativeMenuState, NATIVE_MENU_STATE_SIZE);
    HSD_SisLib_803A84BC(NULL, (intptr_t) &text);
}
