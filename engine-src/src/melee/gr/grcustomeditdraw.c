#include <melee/gr/grcustomeditdraw.h>
#include <melee/gr/grcustommenudraw.h>

#if MELEE_STAGE_BUILDER_MOD

#include <melee/gr/grcustomtest.h>
#include <melee/gr/grcustommenunative.h>
#include <math.h>
#include <stdio.h>
#include <dolphin/gx.h>
#include <dolphin/mtx.h>
#include <dolphin/os.h>
#include <sysdolphin/baselib/cobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/gobjplink.h>
#include <sysdolphin/baselib/state.h>
#include <sysdolphin/baselib/video.h>

typedef GrCustomEditDrawPoint Point;
typedef GrCustomEditDrawRect Rect;

static HSD_GObj* draw_gobj;
static const GrCustomEditDrawView* draw_view;
volatile u32 grCustomEditUIShapeDrawTicks = 0;
volatile u32 grCustomEditUIShapeDrawCalls = 0;
static const GXColor ink = { 7, 12, 16, 255 };
static const GXColor panel = { 10, 16, 20, 248 };
static const GXColor white = { 242, 247, 244, 255 };
static const GXColor muted = { 165, 185, 188, 255 };
static const GXColor amber = { 255, 212, 71, 255 };
static const GXColor cyan = { 126, 239, 234, 255 };
static const GXColor green = { 102, 214, 139, 255 };
static const GXColor red = { 236, 100, 101, 255 };
static const GXColor gray = { 200, 209, 211, 255 };
static const GXColor purple = { 152, 120, 203, 255 };
/* Editor chrome only; world outlines and the public menu palette stay intact. */
static const GXColor editor_navy = { 13, 16, 35, 255 };
static const GXColor editor_panel = { 24, 25, 48, 255 };

/* Compatibility font for the public menu helpers. Editor labels use SIS. */
static const u8 letters[26][7] = {
    { 14, 17, 17, 31, 17, 17, 17 }, { 30, 17, 17, 30, 17, 17, 30 },
    { 14, 17, 16, 16, 16, 17, 14 }, { 30, 17, 17, 17, 17, 17, 30 },
    { 31, 16, 16, 30, 16, 16, 31 }, { 31, 16, 16, 30, 16, 16, 16 },
    { 14, 17, 16, 23, 17, 17, 15 }, { 17, 17, 17, 31, 17, 17, 17 },
    { 31, 4, 4, 4, 4, 4, 31 },      { 7, 2, 2, 2, 18, 18, 12 },
    { 17, 18, 20, 24, 20, 18, 17 }, { 16, 16, 16, 16, 16, 16, 31 },
    { 17, 27, 21, 21, 17, 17, 17 }, { 17, 25, 21, 19, 17, 17, 17 },
    { 14, 17, 17, 17, 17, 17, 14 }, { 30, 17, 17, 30, 16, 16, 16 },
    { 14, 17, 17, 17, 21, 18, 13 }, { 30, 17, 17, 30, 20, 18, 17 },
    { 15, 16, 16, 14, 1, 1, 30 },   { 31, 4, 4, 4, 4, 4, 4 },
    { 17, 17, 17, 17, 17, 17, 14 }, { 17, 17, 17, 17, 17, 10, 4 },
    { 17, 17, 17, 21, 21, 21, 10 }, { 17, 17, 10, 4, 10, 17, 17 },
    { 17, 17, 10, 4, 4, 4, 4 },     { 31, 1, 2, 4, 8, 16, 31 }
};
static const u8 digits[10][7] = {
    { 14, 17, 19, 21, 25, 17, 14 }, { 4, 12, 4, 4, 4, 4, 14 },
    { 14, 17, 1, 2, 4, 8, 31 },     { 30, 1, 1, 14, 1, 1, 30 },
    { 2, 6, 10, 18, 31, 2, 2 },     { 31, 16, 16, 30, 1, 1, 30 },
    { 14, 16, 16, 30, 17, 17, 14 }, { 31, 1, 2, 4, 8, 8, 8 },
    { 14, 17, 17, 14, 17, 17, 14 }, { 14, 17, 17, 15, 1, 1, 14 }
};
/* Compatibility menu text retains authored case. */
static const u8 menu_lowercase[26][7] = {
    { 0, 0, 14, 1, 15, 17, 15 },   { 16, 16, 30, 17, 17, 17, 30 },
    { 0, 0, 14, 16, 16, 17, 14 },  { 1, 1, 15, 17, 17, 17, 15 },
    { 0, 0, 14, 17, 31, 16, 14 },  { 6, 9, 8, 28, 8, 8, 8 },
    { 0, 15, 17, 17, 15, 1, 14 },  { 16, 16, 30, 17, 17, 17, 17 },
    { 4, 0, 12, 4, 4, 4, 14 },     { 2, 0, 6, 2, 2, 18, 12 },
    { 16, 16, 18, 20, 24, 20, 18 }, { 12, 4, 4, 4, 4, 4, 14 },
    { 0, 0, 26, 21, 21, 17, 17 },  { 0, 0, 30, 17, 17, 17, 17 },
    { 0, 0, 14, 17, 17, 17, 14 },  { 0, 0, 30, 17, 30, 16, 16 },
    { 0, 0, 15, 17, 15, 1, 1 },    { 0, 0, 22, 25, 16, 16, 16 },
    { 0, 0, 15, 16, 14, 1, 30 },   { 8, 8, 28, 8, 8, 9, 6 },
    { 0, 0, 17, 17, 17, 19, 13 },  { 0, 0, 17, 17, 17, 10, 4 },
    { 0, 0, 17, 17, 21, 21, 10 },  { 0, 0, 17, 10, 4, 10, 17 },
    { 0, 0, 17, 17, 15, 1, 14 },   { 0, 0, 31, 2, 4, 8, 31 }
};
/* Unit circle: avoids trigonometry in handles, icons and cursor drawing. */
static const Point circle[17] = { { 1, 0 },
                                  { .92388F, .38268F },
                                  { .70711F, .70711F },
                                  { .38268F, .92388F },
                                  { 0, 1 },
                                  { -.38268F, .92388F },
                                  { -.70711F, .70711F },
                                  { -.92388F, .38268F },
                                  { -1, 0 },
                                  { -.92388F, -.38268F },
                                  { -.70711F, -.70711F },
                                  { -.38268F, -.92388F },
                                  { 0, -1 },
                                  { .38268F, -.92388F },
                                  { .70711F, -.70711F },
                                  { .92388F, -.38268F },
                                  { 1, 0 } };

static f32 clamp(f32 value, f32 low, f32 high)
{
    if (!(value >= low)) {
        return low;
    }
    return value > high ? high : value;
}

static bool valid(Point p)
{
    return p.x >= -8192.0F && p.x <= 8192.0F && p.y >= -8192.0F &&
           p.y <= 8192.0F;
}

static Point point(f32 x, f32 y)
{
    Point p;
    p.x = x;
    p.y = y;
    return p;
}

/* One immutable normal-point state strip. This is static BSS, not a
 * renderer/scene heap allocation. Only the update boundary may rewrite it. */
#define SHAPE_PANEL_BYTES (96U * 1024U)
static u8 shape_panel_bytes[SHAPE_PANEL_BYTES] ATTRIBUTE_ALIGN(32);
static u32 panel_capture_length, panel_capture_limit, panel_capture_remaining;
static u8 panel_capture, panel_capture_failed, panel_submitted;
static u32 panel_list_length;

static void panel_u32(u32 value)
{
    shape_panel_bytes[panel_capture_length++] = (u8)(value >> 24);
    shape_panel_bytes[panel_capture_length++] = (u8)(value >> 16);
    shape_panel_bytes[panel_capture_length++] = (u8)(value >> 8);
    shape_panel_bytes[panel_capture_length++] = (u8)value;
}

static void draw_begin(int primitive, int count)
{
    if (!panel_capture) { GXBegin(primitive, GX_VTXFMT0, count); return; }
    if (panel_capture_failed) return;
    if (panel_capture_remaining || count < 0 || count > 65535 ||
        panel_capture_limit - panel_capture_length < 3) {
        panel_capture_failed = 1; return;
    }
    shape_panel_bytes[panel_capture_length++] = (u8)(primitive | GX_VTXFMT0);
    shape_panel_bytes[panel_capture_length++] = (u8)(count >> 8);
    shape_panel_bytes[panel_capture_length++] = (u8)count;
    panel_capture_remaining = count;
}

static void draw_end(void)
{
    if (!panel_capture) { GXEnd(); return; }
    if (panel_capture_remaining) panel_capture_failed = 1;
}

static void vertex(Point p, GXColor color)
{
    union { f32 f; u32 u; } value;
    if (!panel_capture) {
        GXPosition3f32(p.x, p.y, -1.0F);
        GXColor4u8(color.r, color.g, color.b, color.a);
        return;
    }
    if (panel_capture_failed) return;
    if (!panel_capture_remaining || panel_capture_limit - panel_capture_length < 16) {
        panel_capture_failed = 1; return;
    }
    --panel_capture_remaining;
    value.f = p.x; panel_u32(value.u);
    value.f = p.y; panel_u32(value.u);
    panel_u32(0xBF800000U); /* -1.0F, matching immediate screen-space vertices. */
    shape_panel_bytes[panel_capture_length++] = color.r;
    shape_panel_bytes[panel_capture_length++] = color.g;
    shape_panel_bytes[panel_capture_length++] = color.b;
    shape_panel_bytes[panel_capture_length++] = color.a;
}

/* A text batch is synchronous and contains only ordered screen-space quads. */
static u8 text_batch;
static void quad(Point a, Point b, Point c, Point d, GXColor color)
{
    if (!valid(a) || !valid(b) || !valid(c) || !valid(d)) {
        return;
    }
    if (!text_batch) draw_begin(GX_QUADS, 4);
    vertex(a, color);
    vertex(b, color);
    vertex(c, color);
    vertex(d, color);
    if (!text_batch) draw_end();
}

static void box(f32 x, f32 y, f32 w, f32 h, GXColor color)
{
    if (w <= 0 || h <= 0 || x >= 640 || y >= 480 || x + w <= 0 || y + h <= 0) {
        return;
    }
    quad(point(x, y), point(x + w, y), point(x + w, y + h), point(x, y + h),
         color);
}

static void triangle(Point a, Point b, Point c, GXColor color)
{
    if (!valid(a) || !valid(b) || !valid(c)) {
        return;
    }
    draw_begin(GX_TRIANGLES, 3);
    vertex(a, color);
    vertex(b, color);
    vertex(c, color);
    draw_end();
}

/* Screen-space thick quads remain legible at 480i and do not depend on the
 * hardware's narrow line-width register or the stage camera's zoom. */
static void line(Point a, Point b, f32 width, GXColor color)
{
    f32 dx, dy, len, nx, ny;
    if (!valid(a) || !valid(b)) {
        return;
    }
    dx = b.x - a.x;
    dy = b.y - a.y;
    len = sqrtf(dx * dx + dy * dy);
    if (len < .01F) {
        return;
    }
    nx = -dy * width / (2 * len);
    ny = dx * width / (2 * len);
    quad(point(a.x + nx, a.y + ny), point(b.x + nx, b.y + ny),
         point(b.x - nx, b.y - ny), point(a.x - nx, a.y - ny), color);
}

static void dashed(Point a, Point b, f32 width, GXColor color)
{
    f32 dx, dy, len, t, end;
    int i, count;
    if (!valid(a) || !valid(b)) {
        return;
    }
    dx = b.x - a.x;
    dy = b.y - a.y;
    len = sqrtf(dx * dx + dy * dy);
    if (len < .01F) {
        return;
    }
    count = (int) (len / 22) + 1;
    if (count > 96) {
        count = 96;
    }
    for (i = 0; i < count; i++) {
        t = (f32) i / count;
        end = t + .68F / count;
        line(point(a.x + dx * t, a.y + dy * t),
             point(a.x + dx * end, a.y + dy * end), width, color);
    }
}

static void ellipse(Point p, f32 rx, f32 ry, GXColor color)
{
    int i;
    if (!valid(p) || !(rx > 0 && rx < 2048 && ry > 0 && ry < 2048)) {
        return;
    }
    draw_begin(GX_TRIANGLEFAN, 18);
    vertex(p, color);
    for (i = 0; i < 17; i++) {
        vertex(point(p.x + circle[i].x * rx, p.y + circle[i].y * ry), color);
    }
    draw_end();
}

static void ring(Point p, f32 r, f32 width, GXColor color)
{
    int i;
    if (!valid(p) || !(r > width && r < 2048)) {
        return;
    }
    draw_begin(GX_TRIANGLESTRIP, 34);
    for (i = 0; i < 17; i++) {
        vertex(point(p.x + circle[i].x * r, p.y + circle[i].y * r), color);
        vertex(point(p.x + circle[i].x * (r - width),
                     p.y + circle[i].y * (r - width)),
               color);
    }
    draw_end();
}

static void outline(const Point* p, GXColor color, bool broken)
{
    int i;
    for (i = 0; i < 4; i++) {
        line(p[i], p[(i + 1) % 4], 8, ink);
        if (broken) {
            dashed(p[i], p[(i + 1) % 4], 4, color);
        } else {
            line(p[i], p[(i + 1) % 4], 4, color);
        }
    }
}

static void rect_points(Rect r, Point* p)
{
    f32 t;
    if (r.right < r.left) {
        t = r.left;
        r.left = r.right;
        r.right = t;
    }
    if (r.bottom < r.top) {
        t = r.top;
        r.top = r.bottom;
        r.bottom = t;
    }
    p[0] = point(r.left, r.top);
    p[1] = point(r.right, r.top);
    p[2] = point(r.right, r.bottom);
    p[3] = point(r.left, r.bottom);
}

static u8 font_row(char c, int row)
{
    static const u8 question[7] = { 14, 17, 1, 2, 4, 0, 4 };
    if (c >= 'a' && c <= 'z') {
        c -= 'a' - 'A';
    }
    if (c >= 'A' && c <= 'Z') {
        return letters[c - 'A'][row];
    }
    if (c >= '0' && c <= '9') {
        return digits[c - '0'][row];
    }
    if (c == '.') {
        return row == 6 ? 4 : 0;
    }
    if (c == ',') {
        return row == 5 ? 4 : row == 6 ? 8 : 0;
    }
    if (c == '?') {
        return question[row];
    }
    if (c == ':') {
        return row == 2 || row == 5 ? 4 : 0;
    }
    if (c == '-') {
        return row == 3 ? 14 : 0;
    }
    if (c == '+') {
        return row == 3 ? 14 : row > 0 && row < 6 ? 4 : 0;
    }
    if (c == '/') {
        return 1 << (row * 4 / 6);
    }
    if (c == '<') {
        return 1 << (row < 4 ? row : 6 - row);
    }
    if (c == '>') {
        return 16 >> (row < 4 ? row : 6 - row);
    }
    if (c == '\'') {
        return row < 2 ? 4 : 0;
    }
    if (c == ' ' || c == '\0') {
        return 0;
    }
    return row == 0 || row == 6 ? 31 : 17;
}

/* Derived once from font_row, never from a second copy of the font asset.
 * Seven rows have at most three runs each; 64 entries occupy 2,816 bytes. */
typedef struct GlyphRuns {
    u16 runs[21];
    u8 count; /* Count plus one; zero is not prepared. */
} GlyphRuns;

static const GlyphRuns* glyph_runs(char c)
{
    static GlyphRuns cache[64];
    u8 key = (u8)c;
    GlyphRuns* entry;
    if (key >= 'a' && key <= 'z') key -= 'a' - 'A';
    if (key == 0) key = ' ';
    if (key < 32 || key > 95) key = 95; /* The shared unknown-character box. */
    entry = &cache[key - 32];
    if (!entry->count) {
        int row, col, start, count = 0;
        for (row = 0; row < 7; ++row) {
            u8 bits = font_row((char)key, row);
            for (col = 0; col < 5;) {
                if (!(bits & (16 >> col))) { ++col; continue; }
                start = col;
                do { ++col; } while (col < 5 && (bits & (16 >> col)));
                entry->runs[count++] = (row << 6) | (start << 3) | (col - start);
            }
        }
        entry->count = count + 1;
    }
    return entry;
}

static void glyph(char c, f32 x, f32 y, f32 size, GXColor color)
{
    const GlyphRuns* entry = glyph_runs(c);
    int i;
    for (i = 0; i < entry->count - 1; ++i) {
        u16 run = entry->runs[i];
        int row = run >> 6, start = (run >> 3) & 7, length = run & 7;
        box(x + start * size, y + row * size, length * size, size, color);
    }
}

static bool text_finite(f32 value)
{
    union { f32 value; u32 bits; } number;
    number.value = value;
    return (number.bits & 0x7F800000U) != 0x7F800000U;
}

static int text_limit(f32 size, f32 width)
{
    f32 count;
    if (!text_finite(size) || !text_finite(width) || !(size > 0 && width > 0))
        return 0;
    count = (width + size) / (6 * size);
    /* Clamp before conversion, including overflow from tiny positive sizes. */
    if (count >= 64) return 64;
    return count > 0 && count < 64 ? (int)count : 0;
}

/* Cached panel text is copied at update time and submitted every draw. Native
 * SIS commands cannot be baked into the geometry display list. Keep failures
 * atomic: a full/overlong text cache invalidates the list and uses live draw. */
#define EDITOR_PANEL_LABELS 40
#define EDITOR_PANEL_LABEL_BYTES 128
typedef struct EditorPanelLabel {
    char value[EDITOR_PANEL_LABEL_BYTES];
    f32 x, y, height, width;
    GXColor color;
} EditorPanelLabel;
static EditorPanelLabel panel_labels[EDITOR_PANEL_LABELS];
static int panel_label_count;
static bool editor_text_active;
static void setup(void);

static void text(const char* s, f32 x, f32 y, f32 height, f32 width,
                 GXColor color)
{
    EditorPanelLabel* label;
    int i;
    if (!s || !text_finite(x) || !text_finite(y) ||
        !text_finite(height) || !text_finite(width) ||
        height < 1 || height > 64 || width <= 0) return;
    if (!panel_capture) {
        grCustomNativeMenuText(s, x, y, height, width, color);
        return;
    }
    if (panel_capture_failed) return;
    if (panel_label_count >= EDITOR_PANEL_LABELS) {
        panel_capture_failed = 1;
        return;
    }
    label = &panel_labels[panel_label_count];
    for (i = 0; i < EDITOR_PANEL_LABEL_BYTES - 1 && s[i]; ++i)
        label->value[i] = s[i];
    if (s[i]) {
        panel_capture_failed = 1;
        return;
    }
    label->value[i] = 0;
    label->x = x; label->y = y; label->height = height; label->width = width;
    label->color = color;
    ++panel_label_count;
}

/* A later opaque panel must cover earlier glyphs as well as geometry. End
 * restores no GX state, so rebind our untextured setup before drawing it.
 * No layer boundary runs during display-list preparation. */
static void text_layer(void)
{
    if (!editor_text_active || panel_capture) return;
    grCustomNativeMenuEnd();
    setup();
    grCustomNativeMenuBegin();
}

static void text_center(const char* s, f32 x, f32 y, f32 height,
                        f32 width, GXColor color)
{
    f32 measured = grCustomNativeMenuMeasure(s, height);
    if (measured > width) measured = width;
    text(s, x - measured * .5F, y - height * .5F, height, width, color);
}

/* Fit complete words against the actual SIS advances, keeping the chosen
 * height. The final row uses the renderer's bounded ellipsis for long names. */
static void text_wrap(const char* s, f32 x, f32 y, f32 height, f32 width,
                      f32 leading, int rows, GXColor color)
{
    char line[192];
    int offset = 0, row, n, fit, i;
    if (!s || rows <= 0) return;
    if (grCustomNativeMenuMeasure(s, height) <= width) {
        text(s, x, y, height, width, color);
        return;
    }
    for (row = 0; row < rows && s[offset]; ++row) {
        if (row == rows - 1) {
            text(s + offset, x, y + row * leading, height, width, color);
            break;
        }
        n = fit = 0;
        while (n < (int)sizeof(line) - 1 && s[offset + n]) {
            line[n] = s[offset + n]; ++n;
            if (s[offset + n] && s[offset + n] != ' ') continue;
            line[n] = 0;
            if (grCustomNativeMenuMeasure(line, height) > width) break;
            fit = n;
        }
        line[n] = 0;
        /* Keep an over-wide word together and let SIS ellipsize it. Moving
         * only its final letter to the next row makes palette names harder
         * to recognize; the selected name is also shown at full size below. */
        if (!fit) fit = n;
        for (i = 0; i < fit; ++i) line[i] = s[offset + i];
        line[fit] = 0;
        text(line, x, y + row * leading, height, width, color);
        offset += fit;
        while (s[offset] == ' ') ++offset;
    }
}

static u8 menu_font_row(char c, int row)
{
    static const u8 left_paren[7] = { 2, 4, 8, 8, 8, 4, 2 };
    static const u8 right_paren[7] = { 8, 4, 2, 2, 2, 4, 8 };
    static const u8 ampersand[7] = { 12, 18, 20, 8, 21, 18, 13 };
    static const u8 percent[7] = { 25, 26, 2, 4, 8, 11, 19 };
    if (c >= 'a' && c <= 'z') return menu_lowercase[c - 'a'][row];
    if (c == '(') return left_paren[row];
    if (c == ')') return right_paren[row];
    if (c == '&') return ampersand[row];
    if (c == '%') return percent[row];
    if (c == '!') return row < 4 || row == 6 ? 4 : 0;
    if (c == '"') return row < 2 ? 10 : 0;
    if (c == '_') return row == 6 ? 31 : 0;
    return font_row(c, row);
}

static void menu_glyph(char c, f32 x, f32 y, f32 size, GXColor color)
{
    int row, col, start;
    u8 bits;
    for (row = 0; row < 7; row++) {
        bits = menu_font_row(c, row);
        col = 0;
        while (col < 5) {
            if (!(bits & (16 >> col))) {
                col++;
                continue;
            }
            start = col;
            do { col++; } while (col < 5 && (bits & (16 >> col)));
            box(x + start * size, y + row * size, (col - start) * size,
                size, color);
        }
    }
}

static GXColor menu_color(GrCustomMenuColor color)
{
    switch (color) {
    case GR_MENU_INK: return ink;
    case GR_MENU_PANEL: return panel;
    case GR_MENU_MUTED: return muted;
    case GR_MENU_AMBER: return amber;
    case GR_MENU_CYAN: return cyan;
    case GR_MENU_GREEN: return green;
    case GR_MENU_RED: return red;
    case GR_MENU_GRAY: return gray;
    case GR_MENU_PURPLE: return purple;
    case GR_MENU_WHITE: default: return white;
    }
}

void grCustomMenuRect(f32 x, f32 y, f32 w, f32 h,
                      GrCustomMenuColor color, u8 alpha)
{
    GXColor fill = menu_color(color);
    fill.a = alpha;
    box(x, y, w, h, fill);
}

void grCustomMenuOutline(f32 x, f32 y, f32 w, f32 h,
                         GrCustomMenuColor color)
{
    GXColor stroke = menu_color(color);
    if (!(w >= 2 && h >= 2)) return;
    /* Menu borders are screen-space hairlines. The editor's outlined world
     * geometry has an eight-pixel ink underlay, too heavy for a checkbox. */
    box(x, y, w, 1, stroke);
    box(x, y + h - 1, w, 1, stroke);
    box(x, y + 1, 1, h - 2, stroke);
    box(x + w - 1, y + 1, 1, h - 2, stroke);
}

void grCustomMenuText(const char* value, f32 x, f32 y, f32 scale,
                      f32 max_width, GrCustomMenuColor color)
{
    int i, count, limit;
    GXColor ink_color = menu_color(color);
    bool clipped;
    if (!value || !text_finite(x) || !text_finite(y)) return;
    limit = text_limit(scale, max_width);
    if (limit <= 0) return;
    for (count = 0; count < limit && value[count]; count++) {}
    clipped = count == limit && value[count] != '\0';
    if (clipped && limit > 2) count = limit - 2;
    for (i = 0; i < count; i++) {
        menu_glyph(value[i], x + i * 6 * scale, y, scale, ink_color);
    }
    if (clipped && limit > 2) {
        glyph('.', x + count * 6 * scale, y, scale, ink_color);
        glyph('.', x + (count + 1) * 6 * scale, y, scale, ink_color);
    }
}

static int decimal(u16 n, char* out)
{
    char reverse[5];
    int count = 0, i;
    do {
        reverse[count++] = '0' + n % 10;
        n /= 10;
    } while (n && count < 5);
    for (i = 0; i < count; i++) {
        out[i] = reverse[count - 1 - i];
    }
    out[count] = 0;
    return count;
}

static void traction(u16 n, char* out)
{
    if (n > 999) {
        n = 999;
    }
    out[0] = '0' + n / 100;
    out[1] = '.';
    out[2] = '0' + n / 10 % 10;
    out[3] = '0' + n % 10;
    out[4] = 'X';
    out[5] = 0;
}

enum Button {
    NONE,
    A,
    B,
    X,
    Y,
    Z,
    L,
    R,
    STICK,
    CSTICK,
    DPAD,
    DPAD_DOWN,
    DPAD_LR,
    START,
    LR
};

static void button_draw(int key, f32 x, f32 y, f32 scale, bool native)
{
    f32 rx = 15, ry = 15;
    GXColor color = gray;
    char label = ' ';
    Point p;
    if (key == NONE) {
        return;
    }
    if (key == LR) {
        button_draw(L, x - 12 * scale, y, scale * .72F, native);
        button_draw(R, x + 12 * scale, y, scale * .72F, native);
        return;
    }
    if (key == A) {
        color = green;
        label = 'A';
    }
    if (key == B) {
        color = red;
        rx = ry = 12;
        label = 'B';
    }
    if (key == X) {
        rx = 18;
        ry = 11;
        label = 'X';
    }
    if (key == Y) {
        rx = 11;
        ry = 17;
        label = 'Y';
    }
    if (key == Z) {
        color = purple;
        rx = 21;
        ry = 11;
        label = 'Z';
    }
    if (key == L || key == R) {
        rx = 20;
        ry = 12;
        label = key == L ? 'L' : 'R';
    }
    if (key == CSTICK) {
        color = amber;
        label = 'C';
    }
    if (key == START) {
        rx = ry = 9;
    }
    p = point(x, y);
    if (key == DPAD || key == DPAD_DOWN || key == DPAD_LR) {
        box(x - 7 * scale, y - 17 * scale, 14 * scale, 34 * scale, ink);
        box(x - 17 * scale, y - 7 * scale, 34 * scale, 14 * scale, ink);
        box(x - 4 * scale, y - 14 * scale, 8 * scale, 28 * scale, gray);
        box(x - 14 * scale, y - 4 * scale, 28 * scale, 8 * scale, gray);
        if (key == DPAD_DOWN) {
            triangle(point(x - 4 * scale, y + 5 * scale),
                     point(x + 4 * scale, y + 5 * scale),
                     point(x, y + 12 * scale), ink);
        } else if (key == DPAD_LR) {
            triangle(point(x - 12 * scale, y),
                     point(x - 5 * scale, y - 4 * scale),
                     point(x - 5 * scale, y + 4 * scale), ink);
            triangle(point(x + 12 * scale, y),
                     point(x + 5 * scale, y - 4 * scale),
                     point(x + 5 * scale, y + 4 * scale), ink);
        }
        return;
    }
    ellipse(p, (rx + 2) * scale, (ry + 2) * scale, ink);
    ellipse(p, rx * scale, ry * scale, color);
    if (key == L || key == R || key == Z) {
        /* Flattened lower edge and inset shoulder lip, not a generic badge. */
        box(x - rx * scale, y, 2 * rx * scale, (ry - 3) * scale, color);
        line(point(x - (rx - 5) * scale, y - (ry - 4) * scale),
             point(x + (rx - 5) * scale, y - (ry - 4) * scale), 2 * scale,
             white);
    }
    if (key == STICK) {
        ring(p, 12 * scale, 3 * scale, muted);
        ellipse(p, 5 * scale, 5 * scale, ink);
    } else if (key == START) {
        triangle(point(x - 3 * scale, y - 4 * scale), point(x + 4 * scale, y),
                 point(x - 3 * scale, y + 4 * scale), ink);
    } else {
        if (native) {
            char value[2];
            value[0] = label;
            value[1] = 0;
            text_center(value, x, y, 20 * scale, 24 * scale, ink);
        } else glyph(label, x - 5 * scale, y - 7 * scale, 2 * scale, ink);
    }
}

static void button(int key, f32 x, f32 y, f32 scale)
{
    button_draw(key, x, y, scale, true);
}

static void chord(int first, int second, f32 x, f32 y, f32 scale)
{
    button(first, x, y, scale);
    if (second != NONE) {
        text_center("+", x + 26 * scale, y, 18 * scale, 20 * scale, white);
        button(second, x + 51 * scale, y, scale);
    }
}

void grCustomMenuButtonIcon(GrCustomMenuButton key, f32 x, f32 y, f32 scale)
{
    /* Public menu keys intentionally have the same order as editor Button. */
    if (key < GR_MENU_BUTTON_NONE || key > GR_MENU_BUTTON_LR || !(scale > 0))
        return;
    button_draw((int) key, x, y, scale, false);
}

static void draw_cursor(Point center, GXColor color, bool dragging)
{
    Point anchor;
    int i;
    if (dragging) {
        ring(center, 17, 4, ink);
        ring(center, 14, 4, color);
    } else {
        for (i = 0; i < 4; i++) {
            anchor = point(circle[i * 4].x, circle[i * 4].y);
            line(point(center.x + anchor.x * 9, center.y + anchor.y * 9),
                 point(center.x + anchor.x * 20, center.y + anchor.y * 20),
                 7, ink);
            line(point(center.x + anchor.x * 10, center.y + anchor.y * 10),
                 point(center.x + anchor.x * 18, center.y + anchor.y * 18),
                 3, color);
        }
    }
    ellipse(center, 5, 5, ink);
    ellipse(center, 3, 3, white);
}

void grCustomMenuCursor(f32 x, f32 y, bool has_target, bool dragging)
{
    draw_cursor(point(x, y), has_target || dragging ? amber : cyan, dragging);
}

static void surface_line(const GrCustomEditDrawLine* surface)
{
    Point a = surface->a, b = surface->b, mid;
    f32 dx, dy, len, tx, ty, nx, ny;
    int i;
    u8 flags = surface->flags;
    if (!(flags & GR_CUSTOM_EDIT_DRAW_SURFACE) || !valid(a) || !valid(b)) {
        return;
    }
    dx = b.x - a.x;
    dy = b.y - a.y;
    len = sqrtf(dx * dx + dy * dy);
    if (len < 1) {
        return;
    }
    tx = dx / len;
    ty = dy / len;
    nx = -ty;
    ny = tx;
    mid = point((a.x + b.x) * .5F, (a.y + b.y) * .5F);
    line(a, b, 9, ink);
    if (flags & GR_CUSTOM_EDIT_DRAW_DROP) {
        dashed(a, b, 5, white);
        /* A down-facing arrow marks permeability even without color. */
        line(point(mid.x - nx * 8, mid.y - ny * 8),
             point(mid.x + nx * 10, mid.y + ny * 10), 4, white);
        line(point(mid.x + nx * 10, mid.y + ny * 10),
             point(mid.x + nx * 3 + tx * 7, mid.y + ny * 3 + ty * 7), 4,
             white);
        line(point(mid.x + nx * 10, mid.y + ny * 10),
             point(mid.x + nx * 3 - tx * 7, mid.y + ny * 3 - ty * 7), 4,
             white);
    } else {
        line(a, b, 5, white);
        for (i = -1; i <= 1; i++) {
            line(point(mid.x + tx * i * 12, mid.y + ty * i * 12),
                 point(mid.x + tx * i * 12 + nx * 8,
                       mid.y + ty * i * 12 + ny * 8),
                 4, white);
        }
    }
    if (flags & GR_CUSTOM_EDIT_DRAW_LEDGE_START) {
        ellipse(a, 9, 9, ink);
        ellipse(a, 6, 6, cyan);
    }
    if (flags & GR_CUSTOM_EDIT_DRAW_LEDGE_END) {
        ellipse(b, 9, 9, ink);
        ellipse(b, 6, 6, cyan);
    }
    /* One diamond per component carries techability without repeating a
     * letter on every underside segment of detailed native collision. */
    if (flags & GR_CUSTOM_EDIT_DRAW_BADGE) {
        mid.x -= nx * 15;
        mid.y -= ny * 15;
        quad(point(mid.x, mid.y - 9), point(mid.x + 9, mid.y),
             point(mid.x, mid.y + 9), point(mid.x - 9, mid.y), ink);
        quad(point(mid.x, mid.y - 6), point(mid.x + 6, mid.y),
             point(mid.x, mid.y + 6), point(mid.x - 6, mid.y),
             flags & GR_CUSTOM_EDIT_DRAW_TECH ? amber : red);
        if (!(flags & GR_CUSTOM_EDIT_DRAW_TECH)) {
            line(point(mid.x - 4, mid.y + 4), point(mid.x + 4, mid.y - 4),
                 3, ink);
        }
    }
}

static bool snap_visible(const GrCustomEditDrawView* v)
{
    return v->snap_visible && !v->camera_active &&
        (v->mode == GR_CUSTOM_EDIT_DRAW_CANVAS ||
         v->mode == GR_CUSTOM_EDIT_DRAW_PLACEMENT ||
         v->mode == GR_CUSTOM_EDIT_DRAW_SPAWNS ||
         (v->mode == GR_CUSTOM_EDIT_DRAW_SHAPE && !v->shape_surface_mode)) &&
        !v->surface_visible;
}

static void snap_reference(Point anchor, Point target)
{
    if (!valid(anchor) || !valid(target)) return;
    dashed(anchor, target, 1.5F, cyan);
    /* A hollow reference leaves the selected amber handle authoritative. */
    ring(target, 11, 1.5F, cyan);
}

static void snap_guides(const GrCustomEditDrawView* v)
{
    if (!snap_visible(v) || !v->snap_enabled || v->snap_bypassed ||
        v->help || (v->status && v->status[0])) return;
    if (v->snap_flags & (GR_CUSTOM_EDIT_DRAW_SNAP_X | GR_CUSTOM_EDIT_DRAW_SNAP_POINT))
        snap_reference(v->snap_anchor_x, v->snap_target_x);
    if (v->snap_flags & GR_CUSTOM_EDIT_DRAW_SNAP_Y)
        snap_reference(v->snap_anchor_y, v->snap_target_y);
    if (v->snap_flags & GR_CUSTOM_EDIT_DRAW_SNAP_ANGLE)
        snap_reference(v->snap_angle_a, v->snap_angle_b);
}

static void snap_status(const GrCustomEditDrawView* v)
{
    static const char* labels[] = {
        "", "Center", "Midpoint", "Quarter", "Edge", "Parallel", "Axis", "Point"
    };
    const char* detail = NULL;
    GXColor accent;
    if (!snap_visible(v) || v->help) return;
    accent = v->snap_enabled && !v->snap_bypassed ? cyan : muted;
    if (v->snap_enabled && v->snap_bypassed) detail = "Free/Fine";
    else if (v->snap_enabled && v->snap_flags &&
             !(v->status && v->status[0]) && v->snap_label > 0 &&
             v->snap_label < sizeof(labels) / sizeof(labels[0]))
        detail = labels[v->snap_label];
    box(440, GR_MENU_SAFE_TOP, 136, detail ? 50 : 30, editor_navy);
    box(440, GR_MENU_SAFE_TOP, 2, detail ? 50 : 30, accent);
    text(v->snap_enabled ? "Snap On" : "Snap Off", 450, 56, 18, 116, accent);
    if (detail) text(detail, 450, 76, 18, 116, white);
}

static void canvas(const GrCustomEditDrawView* v)
{
    Point p[4], center, anchor;
    GXColor color, fill;
    int i, count, pin = -1;
    f32 radius;
    const GrCustomEditDrawObject* object;
    if (v->blast_visible || v->mode == GR_CUSTOM_EDIT_DRAW_BOUNDS) {
        rect_points(v->blast, p);
        for (i = 0; i < 4; i++) {
            dashed(p[i], p[(i + 1) % 4], 4, red);
        }
        if (v->mode == GR_CUSTOM_EDIT_DRAW_BOUNDS) {
            for (i = 0; i < 4; i++) {
                ellipse(p[i], 9, 9, ink);
                ellipse(p[i], 6, 6, red);
            }
        }
    }
    if (v->alignment_visible) {
        dashed(point(v->alignment_x, 0), point(v->alignment_x, 480), 3, cyan);
    }
    count = v->line_count;
    if (count > GR_CUSTOM_EDIT_DRAW_MAX_LINES) {
        count = GR_CUSTOM_EDIT_DRAW_MAX_LINES;
    }
    if (v->lines) {
        for (i = 0; i < count; i++) {
            surface_line(&v->lines[i]);
        }
    }
    count = v->object_count;
    if (count > GR_CUSTOM_EDIT_DRAW_MAX_OBJECTS) {
        count = GR_CUSTOM_EDIT_DRAW_MAX_OBJECTS;
    }
    if (v->objects) {
        for (i = 0; i < count; i++) {
            object = &v->objects[i];
            if (!object->selection && !object->hovered && !object->draft) {
                continue;
            }
            color = object->selection == GR_CUSTOM_EDIT_DRAW_SECONDARY ? cyan
                                                                       : amber;
            if (!object->selection && !object->draft) {
                color = muted;
            }
            if (object->draft) {
                fill = amber;
                fill.a = 40;
                quad(object->corners[0], object->corners[1],
                     object->corners[2], object->corners[3], fill);
            }
            outline(object->corners, color,
                    v->gesture == GR_CUSTOM_EDIT_DRAW_FREE);
        }
    }
    if (v->base_visible) {
        center = v->base;
        quad(point(center.x, center.y - 10), point(center.x + 10, center.y),
             point(center.x, center.y + 10), point(center.x - 10, center.y),
             ink);
        quad(point(center.x, center.y - 6), point(center.x + 6, center.y),
             point(center.x, center.y + 6), point(center.x - 6, center.y),
             amber);
    }
    if (v->marquee_visible) {
        rect_points(v->marquee, p);
        fill = cyan;
        fill.a = 35;
        quad(p[0], p[1], p[2], p[3], fill);
        outline(p, cyan, true);
    }
    if (v->handles_visible && v->mode != GR_CUSTOM_EDIT_DRAW_PROPERTIES) {
        if (v->active_handle >= 0 && v->active_handle < 4) {
            pin = (v->active_handle + 2) % 4;
        }
        if (v->gesture == GR_CUSTOM_EDIT_DRAW_ORBIT && pin >= 0) {
            anchor = v->handles[pin];
            center = v->handles[v->active_handle];
            radius = sqrtf((center.x - anchor.x) * (center.x - anchor.x) +
                           (center.y - anchor.y) * (center.y - anchor.y));
            if (radius > 1 && radius < 2048) {
                ring(anchor, radius, 3, amber);
                dashed(anchor, center, 3, amber);
            }
        }
        for (i = 0; i < 4; i++) {
            center = v->handles[i];
            if (i == pin) {
                ring(center, 13, 4, amber);
                continue;
            }
            color = amber;
            if (i == v->active_handle &&
                v->gesture == GR_CUSTOM_EDIT_DRAW_ORBIT)
            {
                color = cyan;
            }
            ellipse(center, 12, 12,
                    i == v->active_handle || i == v->hot_handle ? white : ink);
            ellipse(center, 8, 8, color);
        }
    }
    if (v->cursor_visible && v->mode != GR_CUSTOM_EDIT_DRAW_PROPERTIES) {
        center = v->cursor;
        color = v->cursor_has_target || v->gesture != GR_CUSTOM_EDIT_DRAW_FREE
                    ? amber
                    : cyan;
        draw_cursor(center, color,
            v->gesture == GR_CUSTOM_EDIT_DRAW_BODY ||
            v->gesture == GR_CUSTOM_EDIT_DRAW_CORNER ||
            v->gesture == GR_CUSTOM_EDIT_DRAW_ORBIT);
    }
    if (v->gesture_readout && (v->gesture == GR_CUSTOM_EDIT_DRAW_CORNER ||
                               v->gesture == GR_CUSTOM_EDIT_DRAW_ORBIT ||
                               v->gesture == GR_CUSTOM_EDIT_DRAW_DRAFT_SIZE))
    {
        box(180, 404, 280, 28, editor_panel);
        text(v->gesture_readout, 192, 408, 22, 256, white);
    }
}

static void surface_cell(const char* label, bool on, f32 x, f32 y)
{
    char value[32];
    sprintf(value, "%s %s", label, on ? "On" : "Off");
    text(value, x, y, 16, 150, on ? green : muted);
}

static void surface_dock(const GrCustomEditDrawView* v)
{
    f32 top = v->surface_target_y >= 240 ? GR_MENU_SAFE_TOP : 368;
    u8 flags = v->surface.flags;
    char value[6], traction_label[24];
    box(GR_MENU_SAFE_LEFT, top, GR_MENU_SAFE_WIDTH, 64, editor_panel);
    box(GR_MENU_SAFE_LEFT, top, 4, 64, purple);
    if (flags & GR_CUSTOM_EDIT_DRAW_SURFACE) {
        surface_cell("Drop", flags & GR_CUSTOM_EDIT_DRAW_DROP, 80, top + 10);
        surface_cell("Tech", flags & GR_CUSTOM_EDIT_DRAW_TECH, 244, top + 10);
        surface_cell("L Ledge", flags & GR_CUSTOM_EDIT_DRAW_LEDGE_START, 80, top + 36);
        surface_cell("R Ledge", flags & GR_CUSTOM_EDIT_DRAW_LEDGE_END, 244, top + 36);
        text(v->surface.material, 408, top + 10, 16, 152, white);
        traction(v->surface.traction_hundredths, value);
        sprintf(traction_label, "Traction %s", value);
        text(traction_label, 408, top + 36, 16, 152, white);
    } else {
        text("No Surface", 80, top + 21, 18, 480, muted);
    }
}

static f32 property_overlap(Rect target, f32 top, f32 height)
{
    f32 left = target.left > 112 ? target.left : 112;
    f32 right = target.right < 528 ? target.right : 528;
    f32 first = target.top > top ? target.top : top;
    f32 last = target.bottom < top + height ? target.bottom : top + height;
    if (left >= right || first >= last) return 0;
    return (right - left) * (last - first);
}

static f32 properties_top(const GrCustomEditDrawView* v, f32 height)
{
    f32 top = GR_MENU_SAFE_TOP + 8;
    f32 bottom = (v->status && v->status[0] ? 394 : GR_MENU_SAFE_BOTTOM - 8) - height;
    f32 above = property_overlap(v->property_target_bounds, top, height);
    f32 below = property_overlap(v->property_target_bounds, bottom, height);
    /* Prefer the opposite dock for a selected upper platform. When a zoomed
     * base spans both choices, minimize occlusion without moving the camera. */
    if (below < above || (below == above &&
        v->property_target_bounds.top + v->property_target_bounds.bottom < 480))
        return bottom;
    return top;
}

static void properties(const GrCustomEditDrawView* v)
{
    int i, count = v->property_count;
    f32 top, height, y;
    if (count > GR_CUSTOM_EDIT_DRAW_MAX_PROPERTIES)
        count = GR_CUSTOM_EDIT_DRAW_MAX_PROPERTIES;
    height = 72 + (count ? count * 20 : 28);
    top = properties_top(v, height);
    box(112, top, 416, height, editor_navy);
    box(112, top, 3, height, purple);
    text("Properties", 128, top + 8, 22, 244, amber);
    if (v->property_multiple || v->property_draft)
        text(v->property_draft ? "Preview" : "Primary only",
             394, top + 12, 16, 118, cyan);
    text(v->property_target_name, 128, top + 34, 16, 384, white);
    box(128, top + 55, 384, 1, purple);
    if (!count) {
        text("No editable properties", 128, top + 74, 16, 384, muted);
        return;
    }
    for (i = 0; i < count; i++) {
        const GrCustomEditDrawProperty* row = &v->properties[i];
        bool selected = i == v->property_selected;
        y = top + 63 + i * 20;
        if (selected) {
            box(120, y - 2, 400, 20, editor_panel);
            box(120, y - 2, 3, 20, amber);
        }
        text(row->label, 128, y, 16, 156, selected ? amber : white);
        text(row->value, 302, y, 16, 210, selected ? white : cyan);
    }
}

static Point tile_point(Point p, Rect bounds, f32 scale, f32 cx, f32 cy)
{
    return point(cx + (p.x - (bounds.left + bounds.right) * .5F) * scale,
                 cy + (p.y - (bounds.top + bounds.bottom) * .5F) * scale);
}

static void tile_label(const char* name, f32 x, f32 y, GXColor color)
{
    char label[97];
    int length = 0, i;
    if (!name) return;
    while (name[length] && length < 96) length++;
    /* Common already carries a family label; omit a repeated role suffix.
     * Two word-wrapped lines retain distinct variants promoted by starring. */
    if (length >= 9 && name[length - 9] == ' ' &&
        name[length - 8] == 'P' && name[length - 7] == 'l' &&
        name[length - 6] == 'a' && name[length - 5] == 't' &&
        name[length - 4] == 'f' && name[length - 3] == 'o' &&
        name[length - 2] == 'r' && name[length - 1] == 'm') length -= 9;
    else if (length >= 5 && name[length - 5] == ' ' &&
        name[length - 4] == 'B' && name[length - 3] == 'a' &&
        name[length - 2] == 's' && name[length - 1] == 'e') length -= 5;
    for (i = 0; i < length; ++i) label[i] = name[i];
    label[length] = 0;
    text_wrap(label, x + 3, y + 20, 12, 72, 13, 2, color);
}

static void tile(const GrCustomEditDrawCatalogEntry* entry, f32 x, f32 y,
                 bool selected, bool labeled)
{
    f32 w, h, scale;
    int i, count;
    Point p[4];
    Rect r;
    GXColor color = entry->unavailable ? muted : cyan;
    box(x, y, 78, 46, editor_panel);
    if (selected) {
        r.left = x;
        r.top = y;
        r.right = x + 78;
        r.bottom = y + 46;
        rect_points(r, p);
        outline(p, amber, false);
        color = white;
    }
    w = entry->bounds.right - entry->bounds.left;
    h = entry->bounds.bottom - entry->bounds.top;
    if (w >= 0 && h >= 0 && (w > 0 || h > 0) && w < 16384 && h < 16384 &&
        ((entry->triangles && entry->triangle_count) ||
         (entry->lines && entry->line_count)))
    {
        scale = 66 / (w > 1 ? w : 1);
        if (scale * (h > 1 ? h : 1) > (labeled ? 12 : 30)) {
            scale = (labeled ? 12 : 30) / (h > 1 ? h : 1);
        }
        count = entry->triangle_count;
        if (count > GR_CUSTOM_EDIT_DRAW_MAX_TRIANGLES) {
            count = GR_CUSTOM_EDIT_DRAW_MAX_TRIANGLES;
        }
        if (entry->triangles) {
            for (i = 0; i < count; i++) {
                triangle(tile_point(entry->triangles[i].p[0], entry->bounds,
                                    scale, x + 39, y + (labeled ? 11 : 23)),
                         tile_point(entry->triangles[i].p[1], entry->bounds,
                                    scale, x + 39, y + (labeled ? 11 : 23)),
                         tile_point(entry->triangles[i].p[2], entry->bounds,
                                    scale, x + 39, y + (labeled ? 11 : 23)),
                         color);
            }
        }
        count = entry->line_count;
        if (count > GR_CUSTOM_EDIT_DRAW_MAX_LINES) {
            count = GR_CUSTOM_EDIT_DRAW_MAX_LINES;
        }
        if (entry->lines) {
            for (i = 0; i < count; i++) {
                line(tile_point(entry->lines[i].a, entry->bounds, scale,
                                x + 39, y + (labeled ? 11 : 23)),
                     tile_point(entry->lines[i].b, entry->bounds, scale,
                                x + 39, y + (labeled ? 11 : 23)),
                     4, color);
            }
        }
    } else {
        line(point(x + 30, y + (labeled ? 17 : 32)),
             point(x + 48, y + (labeled ? 4 : 14)), 5, muted);
    }
    if (entry->favorite) {
        quad(point(x + 67, y + 5), point(x + 73, y + 11),
             point(x + 67, y + 17), point(x + 61, y + 11), amber);
    }
    if (entry->unavailable) {
        line(point(x + 59, y + (labeled ? 17 : 39)),
             point(x + 70, y + (labeled ? 7 : 28)), 4, red);
    }
    if (labeled) tile_label(entry->name, x, y, selected ? white : muted);
}

static void catalog(const GrCustomEditDrawView* v)
{
    int i, count = v->catalog_count, n;
    char number[14], value[6], ledges[] = "0 Ledges";
    static const char* categories[] = { "All Types", "Recent", "Favorites", "Bases", "Platforms", "Walls", "Characters" };
    const GrCustomEditDrawCatalogEntry* selected = NULL;
    box(0, 0, 640, 480, editor_navy);
    text(v->catalog_all ? "All Variants" : "Common Pieces", 80, 60, 22, 280, white);
    text("Category", 80, 96, 18, 142, muted);
    text(categories[v->catalog_category_index < 7 ? v->catalog_category_index : 0],
         250, 94, 22, 270, cyan);
    n = decimal(v->catalog_page ? v->catalog_page : 1, number);
    number[n++] = ' ';
    number[n++] = '/';
    number[n++] = ' ';
    decimal(v->catalog_page_count ? v->catalog_page_count : 1, number + n);
    text(number, 500, 63, 18, 60, amber);
    if (count > GR_CUSTOM_EDIT_DRAW_CATALOG_SIZE) {
        count = GR_CUSTOM_EDIT_DRAW_CATALOG_SIZE;
    }
    if (v->catalog) {
        for (i = 0; i < count; i++) {
            tile(&v->catalog[i], 76 + (i % 6) * 82, 130 + (i / 6) * 53,
                 i == v->catalog_selected, !v->catalog_all);
        }
        if (v->catalog_selected < count) {
            selected = &v->catalog[v->catalog_selected];
        }
    }
    if (!count) {
        text(v->catalog_category_index == 2 ? "No Favorites Yet" : "No Pieces In This View",
             100, 206, 22, 440, white);
    }
    box(80, 349, 480, 2, amber);
    if (selected) {
        text(selected->name, 80, 360, 22, 480, white);
        text(selected->surface.flags & GR_CUSTOM_EDIT_DRAW_CHARACTER
                 ? "Character"
             : !(selected->surface.flags & GR_CUSTOM_EDIT_DRAW_SURFACE)
                 ? "Decorative"
             : selected->surface.flags & GR_CUSTOM_EDIT_DRAW_DROP ? "Drop"
                                                                  : "Solid",
             80, 385, 18, 130, cyan);
        ledges[0] =
            '0' +
            !!(selected->surface.flags & GR_CUSTOM_EDIT_DRAW_LEDGE_START) +
            !!(selected->surface.flags & GR_CUSTOM_EDIT_DRAW_LEDGE_END);
        text(ledges, 214, 385, 18, 100, white);
        text(selected->surface.material, 329, 385, 18, 155, white);
        traction(selected->surface.traction_hundredths, value);
        text(value, 510, 385, 18, 50, white);
    }
}

typedef struct Command {
    u8 first, second;
    const char* label;
} Command;

static const Command build_help[] = { { STICK, NONE, "Cursor" },
                                      { A, NONE, "Select / Hold" },
                                      { R, A, "Add Piece" },
                                      { CSTICK, NONE, "Rotate" },
                                      { L, Z, "Level" },
                                      { LR, CSTICK, "Step 1 / 15" },
                                      { L, DPAD, "Micro .25" },
                                      { B, NONE, "Deselect" },
                                      { L, B, "Undo" },
                                      { R, B, "Redo" },
                                      { X, NONE, "Duplicate" },
                                      { R, X, "Mirror Copy" },
                                      { Y, NONE, "Delete" },
                                      { DPAD, NONE, "Step 1" },
                                      { R, DPAD, "Fast 5" },
                                      { L, A, "Bounds" },
                                      { DPAD, Z, "Align" },
                                      { R, Y, "Reshape Piece" },
                                      { A, Z, "Properties" },
                                      { R, Z, "Movement Route" },
                                      { L, Y, "Player Spawns" } };
static const Command placement_help[] = { { STICK, NONE, "Move" },
                                          { DPAD, NONE, "Nudge 1" },
                                          { L, DPAD, "Micro .25" },
                                          { R, DPAD, "Fast 5" },
                                          { CSTICK, NONE, "Rotate" },
                                          { X, STICK, "Resize" },
                                          { L, Z, "Level" },
                                          { LR, CSTICK, "Step 1 / 15" },
                                          { DPAD, Z, "Align" },
                                          { A, NONE, "Place" },
                                          { B, NONE, "Back" },
                                          { A, Z, "Properties" },
                                          { L, R, "Pan / Zoom" } };
static const Command catalog_help[] = {
    { STICK, DPAD, "Browse" }, { LR, NONE, "Category" },
    { Y, NONE, "Common / All" }, { X, NONE, "Favorite" },
    { A, NONE, "Preview" }, { B, NONE, "Close" }
};
static const Command bounds_help[] = { { STICK, NONE, "Move" },
                                       { CSTICK, NONE, "Width / Height" },
                                       { LR, NONE, "Fine / Fast" },
                                       { X, NONE, "Reset" },
                                       { B, NONE, "Back" },
                                       { L, B, "Undo" },
                                       { R, B, "Redo" },
                                       { A, NONE, "Done" } };
static const Command spawn_help[] = { { STICK, NONE, "Move Point" },
                                      { DPAD, NONE, "Choose Player" },
                                      { Y, NONE, "Initial/Respawn" },
                                      { LR, NONE, "Fine / Fast" },
                                      { X, NONE, "Reset Point" },
                                      { B, NONE, "Back To Build" },
                                      { L, B, "Undo" },
                                      { R, B, "Redo" } };

static const Command route_help[] = {
    { A, STICK, "Hold / Drag" }, { DPAD, NONE, "Left/Right" },
    { DPAD, NONE, "Up/Down Time" }, { LR, NONE, "Fine / Fast" },
    { X, NONE, "Add Loop Point" }, { Y, NONE, "Remove Point" },
    { L, B, "Undo" }, { R, B, "Redo" }, { B, NONE, "Cancel / Back" },
    { DPAD_LR, Z, "Start Offset" }, { R, Z, "Back To Build" },
    { L, R, "Pan / Zoom" }, { X, Z, "Motion On/Off" }
};
static const Command shape_help[] = {
    { A, STICK, "Hold / Drag" }, { STICK, NONE, "Move Cursor" },
    { DPAD_LR, NONE, "Choose Point" }, { X, NONE, "Add Edge Point" },
    { Y, NONE, "Reset Shape" }, { LR, NONE, "Fine / Fast" },
    { L, B, "Undo" }, { R, B, "Redo" }, { B, NONE, "Cancel / Back" },
    { X, Z, "Edit Surfaces" }, { L, R, "Pan / Zoom" },
    { A, DPAD, "Nudge Point" }, { R, X, "Add Mirror Pair" },
    { R, A, "Grab Mirror Pair" }, { R, DPAD_LR, "Choose Pair" },
    { Y, Z, "Delete Points" }
};
static const Command shape_surface_help[] = {
    { A, NONE, "Select Surface" }, { STICK, NONE, "Move Cursor" },
    { DPAD_LR, NONE, "Choose Surface" }, { DPAD, NONE, "Up/Down Type" },
    { Y, NONE, "Restore Auto" }, { X, Z, "Edit Points" },
    { L, B, "Undo" }, { R, B, "Redo" }, { B, NONE, "Back To Points" },
    { L, R, "Pan / Zoom" }
};
static const Command camera_help[] = {
    { STICK, NONE, "Pan" }, { CSTICK, NONE, "Zoom In / Out" },
    { X, NONE, "Fit Stage" }, { L, R, "Release To Edit" }
};
static const Command properties_help[] = {
    { STICK, DPAD, "Choose Property" }, { DPAD_LR, NONE, "Change Value" },
    { A, NONE, "Change / Toggle" }, { B, NONE, "Back" },
    { START, NONE, "Close Properties" }
};
static void help(const GrCustomEditDrawView* v)
{
    const Command* commands = build_help;
    const char* title = "Build";
    const char* label;
    int count = sizeof(build_help) / sizeof(build_help[0]), i, shown = 0;
    f32 x, y;
    bool compact;
    bool corner = v->gesture == GR_CUSTOM_EDIT_DRAW_CORNER ||
                  v->gesture == GR_CUSTOM_EDIT_DRAW_ORBIT;
    bool orbit = v->gesture == GR_CUSTOM_EDIT_DRAW_ORBIT;
    bool held = corner || v->gesture == GR_CUSTOM_EDIT_DRAW_BODY;
    bool snapping = v->snap_visible && !v->camera_active &&
        (v->mode == GR_CUSTOM_EDIT_DRAW_CANVAS ||
         v->mode == GR_CUSTOM_EDIT_DRAW_PLACEMENT ||
         v->mode == GR_CUSTOM_EDIT_DRAW_SPAWNS ||
         (v->mode == GR_CUSTOM_EDIT_DRAW_SHAPE && !v->shape_surface_mode));
    if (v->mode == GR_CUSTOM_EDIT_DRAW_PLACEMENT) {
        commands = placement_help;
        count = sizeof(placement_help) / sizeof(placement_help[0]);
        title = "Placement";
    }
    if (v->mode == GR_CUSTOM_EDIT_DRAW_CATALOG) {
        commands = catalog_help;
        count = 6;
        title = "Library";
    }
    if (v->mode == GR_CUSTOM_EDIT_DRAW_BOUNDS) {
        commands = bounds_help;
        count = 8;
        title = "Bounds";
    }
    if (v->mode == GR_CUSTOM_EDIT_DRAW_SPAWNS) {
        commands = spawn_help;
        count = 8;
        title = "Player Spawns";
    }
    if (v->mode == GR_CUSTOM_EDIT_DRAW_ROUTE) {
        commands = route_help; count = 13; title = "Movement Route";
    }
    if (v->mode == GR_CUSTOM_EDIT_DRAW_SHAPE) {
        commands = shape_help; count = 16; title = "Reshape Component";
        if (v->shape_surface_mode) {
            commands = shape_surface_help; count = 10; title = "Surface Types";
        }
    }
    if (v->camera_active) {
        commands = camera_help; count = 4; title = "Camera";
    }
    if (v->mode == GR_CUSTOM_EDIT_DRAW_PROPERTIES) {
        commands = properties_help;
        count = sizeof(properties_help) / sizeof(properties_help[0]);
        title = "Properties";
    }
    compact = commands == build_help || commands == placement_help;
    box(0, 0, 640, 480, editor_navy);
    text(title, 80, 61, 22, 342, white);
    text(commands == properties_help ? "Selected Piece Only" :
         commands == camera_help ? "Close Help To Use Camera" :
         "Tap Z For Help Actions", 80, 92, 16, 270, cyan);
    /* Camera help is reference-only. Elsewhere the parent owns START's
     * stage-scoped confirmation and any actual reset/card operation. */
    if (commands != camera_help && commands != properties_help) {
        if (grCustomTestLaunchIsActive()) {
            text("Temporary Edits", 400, 89, 16, 160, amber);
        } else {
            button(START, 400, 95, .65F);
            text("Reset Stage", 420, 89, 18, 140, amber);
        }
    }
    button(B, 490, 68, .75F);
    text("Close", 510, 62, 16, 50, white);
    box(80, 114, 480, 2, purple);
    if (snapping) {
        button(X, 84, 125, .55F);
        text(v->snap_enabled ? "Snap On" : "Snap Off", 106, 120, 16,
             113, v->snap_enabled ? cyan : muted);
        if (commands == shape_help) {
            button(Y, 224, 125, .55F);
            text(v->shape_stretch ? "Stretch" : "Preserve Shape", 244, 120, 16, 180, v->shape_stretch ? amber : cyan);
            button(L, 436, 125, .55F);
            text("Free/Fine", 460, 120, 16, 100, white);
        } else {
            text("Toggle Snapping", 230, 120, 16, 192, white);
            button(L, 436, 125, .55F);
            text("Free/Fine", 460, 120, 16, 100, white);
        }
    }
    for (i = 0; i < count; i++) {
        label = commands[i].label;
        if (commands == build_help) {
            if ((corner && (i == 3 || i == 5)) ||
                (!held && (i == 6 || i == 13 || i == 14)) ||
                (held && (i == 2 || i == 15 || i == 17)))
            {
                continue;
            }
            if (i == 0 && held) {
                label = orbit ? "Orbit" : corner ? "Resize" : "Drag";
            }
            if (i == 1) {
                label = held                    ? "Release To Set"
                        : v->cursor_over_handle ? "Hold Resize"
                        : v->cursor_has_target  ? "Select / Hold"
                                                : "Box / Clear";
            }
            if (i == 10 && corner) {
                label = "Hold X / Orbit";
            }
            if (orbit && i == 6) {
                label = "Turn 1 Deg";
            }
            if (orbit && i == 13) {
                label = "Turn 5 Deg";
            }
            if (orbit && i == 14) {
                label = "Turn 15 Deg";
            }
        }
        x = 80 + (shown % 2) * 248;
        y = 148 + (shown / 2) * (compact ? 22 : 26);
        shown++;
        chord(commands[i].first, commands[i].second, x + 12, y + 6, .55F);
        text(label, x + 54, y + 1, compact ? 16 : 18, 178,
             commands == build_help && i == 17 && !v->shape_available ? muted : white);
    }
    if (compact) {
        text("L+R Camera: Stick Pan / C-Stick Zoom / X Fit", 80, 397, 16, 480, cyan);
        text(grCustomTestLaunchIsActive() ?
             "Outside Help: Start Plays Test" :
             "Outside Help: Start Saves And Plays", 80, 416, 16, 480, white);
    }
    if (commands == camera_help) {
        box(80, 312, 480, 2, purple);
        text("Hold L + R Fully For Camera Control.", 80, 330, 18, 480, cyan);
        text("C-Stick Up Zooms In. Down Zooms Out.", 80, 359, 16, 480, white);
    }
    if (commands == properties_help) {
        box(80, 254, 480, 2, purple);
        text("Changes Apply To This Piece.", 80, 272, 16, 480, cyan);
        text("Close To Keep Editing.", 80, 298, 16, 480, white);
        text("Start Closes This Menu Without Saving Or Playing.", 80, 324, 16, 480, white);
    }
    if (commands == spawn_help) {
        box(80, 312, 480, 2, purple);
        text("Camera: Hold L + R Full Clicks", 80, 330, 18, 480, cyan);
        text("Stick Pan / C-Stick Up In, Down Out / X Fit", 80, 357, 16, 480, white);
        text("X restores this point to its stage default.", 80, 397, 16, 480, muted);
    }
    if (commands == route_help) {
        box(80, 376, 480, 2, purple);
        text("Start Offset: Skip This Much Time Into The Cycle.",
             80, 385, 16, 480, cyan);
        text("4s shuttle: 1s / 3s start midway, opposite ways.",
             80, 403, 16, 480, white);
    }
    if (commands == shape_help) {
        box(80, 376, 480, 2, purple);
        text(v->shape_base_protected ?
             "Base Top Only. Ledges And Underside Are Fixed." :
             "Preserve Bends. Stretch Allows Distortion.",
             80, 380, 16, 480, cyan);
        text("Delete Keeps Original Points. L + B Undoes.",
             80, 398, 16, 480, white);
        text("Preserve: Delete Removes Dependent Supports Too.",
             80, 416, 16, 480, muted);
    }
    if (commands == shape_surface_help) {
        box(80, 346, 480, 2, purple);
        text("Auto Follows The Stage And Your Deformation.",
             80, 360, 16, 480, cyan);
        text("Overrides Apply To The Whole Original Surface.",
             80, 386, 16, 480, white);
        text("Walls Need Height. Floors And Ceilings Need Width.",
             80, 412, 16, 480, muted);
    }
}

static void shape_edges(const GrCustomEditDrawView* v)
{
    /* This pass runs every rendered editor frame, including 64-point cages.
     * Count edge incidence once instead of rescanning every triangle/edge. */
    static u8 incidence[64][64];
    int i, j;
    for (i = 0; i < 64; ++i)
        for (j = 0; j < 64; ++j) incidence[i][j] = 0;
    for (i = 0; i < v->shape_triangle_count && i < 122; ++i) {
        for (j = 0; j < 3; ++j) {
            u8 a = v->shape_triangles[i][j];
            u8 b = v->shape_triangles[i][(j + 1) % 3];
            if (a >= v->shape_count || b >= v->shape_count || a >= 64 || b >= 64)
                continue;
            if (a > b) { u8 swap = a; a = b; b = swap; }
            if (incidence[a][b] < 2) ++incidence[a][b];
        }
    }
    /* The triangulation drives deformation but is not editable geometry.
     * Only the outside contour accepts new points. */
    for (i = 0; i < v->shape_count && i < 64; ++i)
        for (j = i + 1; j < v->shape_count && j < 64; ++j)
            if (incidence[i][j] == 1)
                line(v->shape_points[i], v->shape_points[j], 2, cyan);
}

static void shape_insert_marker(Point p)
{
    ring(p, 9, 5, ink);
    ring(p, 8, 2, green);
    line(point(p.x - 3, p.y), point(p.x + 3, p.y), 2, green);
    line(point(p.x, p.y - 3), point(p.x, p.y + 3), 2, green);
}

static const char* shape_kind_name(u8 kind)
{
    static const char* names[] = { "Auto", "Floor", "Ceiling", "L Wall", "R Wall" };
    return kind < 5 ? names[kind] : "Auto";
}

typedef struct ShapePanelKey {
    int stretch, protected_base;
    int surface, kind, effective_kind;
} ShapePanelKey;
static ShapePanelKey panel_key;
static u8 panel_attempted;

static ShapePanelKey shape_panel_key(const GrCustomEditDrawView* v)
{
    ShapePanelKey key;
    key.stretch = !!v->shape_stretch;
    key.protected_base = !!v->shape_base_protected;
    key.surface = !!v->shape_surface_mode;
    key.kind = v->shape_surface_kind; key.effective_kind = v->shape_effective_kind;
    return key;
}

static bool shape_panel_equal(const ShapePanelKey* a, const ShapePanelKey* b)
{
    return a->stretch == b->stretch &&
        a->protected_base == b->protected_base &&
        a->surface == b->surface && a->kind == b->kind &&
        a->effective_kind == b->effective_kind;
}

static void shape_panel_draw(const ShapePanelKey* key)
{
    char label[64];
    box(GR_MENU_SAFE_LEFT, GR_MENU_SAFE_TOP, 360, 30, editor_navy);
    box(GR_MENU_SAFE_LEFT, GR_MENU_SAFE_TOP, 4, 30, purple);
    if (key->surface) {
        sprintf(label, "%s: %s", key->kind ? "Override" : "Auto",
            key->kind ? shape_kind_name(key->kind) :
            key->effective_kind ? shape_kind_name(key->effective_kind) : "Mixed");
        text(label, 80, 56, 18, 328, key->kind ? amber : cyan);
    } else {
        text(key->stretch ? "Stretch" : "Preserve Shape", 80, 56, 18, 180,
             key->stretch ? amber : cyan);
        if (key->protected_base)
            text("Top Only", 290, 57, 16, 118, muted);
    }
}

/* Called only from SetView, before this frame submits any GX work. HSD owns
 * the asynchronous XFB completion callback; never issue a new GXDrawDone. */
static void shape_panel_prepare(const ShapePanelKey* key, u32 capacity)
{
    u32 padded;
    if (panel_attempted && shape_panel_equal(key, &panel_key)) return;
    if (panel_submitted) {
        HSD_VIWaitForDrawDone();
        panel_submitted = 0;
    }
    panel_key = *key; panel_attempted = 1; panel_list_length = 0;
    panel_capture = 1; panel_capture_failed = 0; panel_label_count = 0;
    panel_capture_length = panel_capture_remaining = 0;
    panel_capture_limit = capacity < SHAPE_PANEL_BYTES ? capacity : SHAPE_PANEL_BYTES;
    panel_capture_limit &= ~31U;
    shape_panel_draw(key);
    panel_capture = 0;
    if (panel_capture_failed || panel_capture_remaining) return;
    padded = (panel_capture_length + 31U) & ~31U;
    if (!padded || padded > panel_capture_limit) return;
    while (panel_capture_length < padded) shape_panel_bytes[panel_capture_length++] = 0;
    DCStoreRange(shape_panel_bytes, padded);
    panel_list_length = padded;
}

static void shape(const GrCustomEditDrawView* v)
{
    int i, count = v->shape_handle_count ? v->shape_handle_count : v->shape_count;
    ShapePanelKey key;
    if (v->shape_has_outline) {
        for (i = 0; i < v->shape_outline_count; ++i) {
            const GrCustomEditDrawOutlineLine* edge = &v->shape_outline[i];
            bool selected = v->shape_surface_mode && edge->selected;
            line(edge->a, edge->b, selected ? 4 : 2,
                 selected ? amber : v->shape_surface_mode ? muted : cyan);
        }
    } else shape_edges(v);
    if (count > GR_CUSTOM_EDIT_DRAW_MAX_SHAPE_HANDLES)
        count = GR_CUSTOM_EDIT_DRAW_MAX_SHAPE_HANDLES;
    for (i = 0; i < count; ++i) {
        int id = v->shape_handle_count ? v->shape_handle_ids[i] : i;
        Point p = v->shape_handle_count ? v->shape_handles[i] : v->shape_points[i];
        bool selected = !v->shape_surface_mode &&
            (id == v->shape_selected || id == v->shape_mirror_selected);
        ellipse(p, selected ? 9 : 6, selected ? 9 : 6, ink);
        ring(p, selected ? 8 : 5, selected ? 3 : 2,
             selected ? amber : v->shape_surface_mode ? muted : cyan);
    }
    if (v->shape_mirror_insert_visible && !v->camera_active && !v->shape_surface_mode) {
        dashed(v->shape_insert, v->shape_mirror_insert, 1, muted);
        shape_insert_marker(v->shape_mirror_insert);
    }
    if (v->shape_insert_visible && !v->camera_active && !v->shape_surface_mode) {
        dashed(v->cursor, v->shape_insert, 1, muted);
        shape_insert_marker(v->shape_insert);
    }
    text_layer();
    key = shape_panel_key(v);
    if (!key.surface && panel_list_length && shape_panel_equal(&key, &panel_key)) {
        GXCallDisplayList(shape_panel_bytes, panel_list_length);
        panel_submitted = 1;
        for (i = 0; i < panel_label_count; ++i) {
            const EditorPanelLabel* label = &panel_labels[i];
            text(label->value, label->x, label->y, label->height,
                 label->width, label->color);
        }
    } else shape_panel_draw(&key);
}

static void route(const GrCustomEditDrawView* v)
{
    int i, count = v->route_count;
    char label[2] = { '1', 0 };
    char duration[48];
    GXColor color;
    if (count > 4) count = 4;
    for (i = 0; i + 1 < count; ++i)
        line(v->route_points[i], v->route_points[i + 1], 2, cyan);
    if (v->route_type == 2 && count > 1)
        line(v->route_points[count - 1], v->route_points[0], 2, cyan);
    for (i = 0; i < count; ++i) {
        /* A later overlapping badge covers the earlier point's glyph too. */
        text_layer();
        color = i == v->route_selected ? amber : cyan;
        ellipse(v->route_points[i], 11, 11, ink);
        ring(v->route_points[i], 10, i == v->route_selected ? 3 : 2, color);
        label[0] = '1' + i;
        text_center(label, v->route_points[i].x, v->route_points[i].y, 16, 18, color);
    }
    text_layer();
    box(GR_MENU_SAFE_LEFT, GR_MENU_SAFE_TOP, 360, v->route_type ? 50 : 30, editor_navy);
    text(!v->route_type ? "Movement Stopped" :
         v->route_type == 2 ? "Loop" : "Back And Forth",
         80, 56, 18, 328, white);
    if (v->route_type) {
        sprintf(duration, "Cycle %u.%02u s / Offset %u.%02u s",
                v->route_period / 60, (v->route_period % 60 * 100 + 30) / 60,
                v->route_phase / 60, (v->route_phase % 60 * 100 + 30) / 60);
        text(duration, 80, 77, 16, 328, cyan);
    }
}

static bool spawn_badge_overlaps(const GrCustomEditDrawView* v, Point badge,
                                int count)
{
    int i;
    for (i = 0; i < count; ++i) {
        Point peer = v->spawn_points[i];
        if (i != v->spawn_selected && valid(peer) &&
            fabsf(badge.x - peer.x) < 36 &&
            fabsf(badge.y - (peer.y - 24)) < 36) return true;
    }
    return false;
}

static Point spawn_selected_badge(const GrCustomEditDrawView* v, int count)
{
    Point p = v->spawn_points[v->spawn_selected];
    Point badge = point(p.x, p.y - 24), candidate;
    int direction, step;
    if (!valid(p) || !spawn_badge_overlaps(v, badge, count)) return badge;
    /* Only a crowded selected label changes lanes. Prefer above its peers;
     * near the top, use a lower lane clear of the group/status headings. */
    candidate.x = clamp(p.x, GR_MENU_SAFE_LEFT + 18, GR_MENU_SAFE_RIGHT - 18);
    for (direction = -1; direction <= 1; direction += 2) {
        for (step = 1; step <= count + 1; ++step) {
            candidate.y = clamp(badge.y + direction * step * 36,
                                96, GR_MENU_SAFE_BOTTOM - 16);
            if (!spawn_badge_overlaps(v, candidate, count)) return candidate;
        }
    }
    return badge;
}

static void spawn_marker(Point p, Point badge, int player, bool selected)
{
    GXColor accent = selected ? amber : cyan;
    char label[3] = { 'P', '1', 0 };
    if (!valid(p)) return;
    /* Selected markers draw last; flush earlier labels before their opaque
     * badge so coincident players never show a combined player number. */
    text_layer();
    label[1] += player;
    /* The point is the feet position, not the center of the label. Keep the
     * world anchor exact; GX clips markers when the user pans offscreen. */
    line(point(p.x - 7, p.y), point(p.x + 7, p.y), 4, ink);
    line(point(p.x, p.y - 7), point(p.x, p.y + 7), 4, ink);
    line(point(p.x - 6, p.y), point(p.x + 6, p.y), 2, accent);
    line(point(p.x, p.y - 6), point(p.x, p.y + 6), 2, accent);
    triangle(point(p.x - 6, p.y - 12), point(p.x + 6, p.y - 12),
             point(p.x, p.y - 3), ink);
    ellipse(badge, 17, 14, ink);
    ring(badge, 15, selected ? 3 : 1.5F, accent);
    text_center(label, badge.x, badge.y, 16, 28, accent);
    if (selected) ring(p, 10, 2, amber);
}

static void spawns(const GrCustomEditDrawView* v)
{
    int i, count = v->spawn_count;
    bool selected;
    Point badge, p;
    if (count > GR_CUSTOM_EDIT_DRAW_MAX_SPAWNS)
        count = GR_CUSTOM_EDIT_DRAW_MAX_SPAWNS;
    selected = v->spawn_selected >= 0 && v->spawn_selected < count;
    if (selected) {
        p = v->spawn_points[v->spawn_selected];
        badge = spawn_selected_badge(v, count);
        if (valid(p) && (badge.x != p.x || badge.y != p.y - 24)) {
            /* Leaders sit behind every badge; peers retain readable labels. */
            text_layer();
            line(p, badge, 4, ink);
            line(p, badge, 2, amber);
        }
    }
    for (i = 0; i < count; i++)
        if (i != v->spawn_selected) {
            p = v->spawn_points[i];
            spawn_marker(p, point(p.x, p.y - 24), i, false);
        }
    /* Draw the selected player last so overlapping points stay editable. */
    if (selected)
        spawn_marker(v->spawn_points[v->spawn_selected], badge,
                     v->spawn_selected, true);
    text_layer();
    box(GR_MENU_SAFE_LEFT, GR_MENU_SAFE_TOP, 228, 30, editor_navy);
    box(GR_MENU_SAFE_LEFT, GR_MENU_SAFE_TOP, 4, 30, purple);
    text(v->spawn_respawn ? "Respawn Points" : "Initial Spawns",
         80, 56, 18, 196, white);
    if (count == 0)
        text("No Points In This Group", 100, 222, 22, 440, white);
}

static void camera_status(void)
{
    box(440, GR_MENU_SAFE_TOP, 136, 30, editor_navy);
    box(440, GR_MENU_SAFE_TOP, 2, 30, cyan);
    text("Camera", 450, 56, 18, 116, cyan);
}

static void dialog(const GrCustomEditDrawView* v)
{
    GXColor shade = { 7, 12, 16, 150 };
    GXColor accent = v->dialog_warning ? amber : purple;
    box(0, 0, 640, 480, shade);
    box(GR_MENU_SAFE_LEFT, 132, GR_MENU_SAFE_WIDTH, 216, editor_navy);
    box(GR_MENU_SAFE_LEFT, 132, GR_MENU_SAFE_WIDTH, 3, accent);
    text("Memory Card / Slot A", 80, 151, 18, 480, accent);
    text(v->dialog_title, 80, 178, 22, 480, white);
    text_wrap(v->dialog_message, 80, 213, 16, 480, 18, 2, white);
    text_wrap(v->dialog_detail, 80, 253, 16, 480, 18, 2, muted);
    if (v->dialog_busy) {
        /* No invented percentage: the card operation owns completion. */
        text("Please Wait", 80, 304, 22, 480, cyan);
    } else {
        if (v->dialog_primary) {
            button(A, 91, 318, .75F);
            text_wrap(v->dialog_primary, 115, 307, 16, 205, 18, 2, white);
        }
        if (v->dialog_secondary) {
            button(B, 345, 318, .75F);
            text_wrap(v->dialog_secondary, 369, 307, 16, 191, 18, 2, white);
        }
    }
}

static void setup(void)
{
    Mtx identity;
    /* GX's compact projection format: orthographic, 640x480, near=0/far=10. */
    /* GX uses clip Z in [-W, 0], hence MTXOrtho's -far/(far-near). */
    f32 projection[7] = { 1, 2.0F / 640, -1, -2.0F / 480, 1, -.1F, -1 };
    GXRenderModeObj* mode = HSD_VIGetRenderMode();
    PSMTXIdentity(identity);
    GXSetProjectionv(projection);
    GXLoadPosMtxImm(identity, GX_PNMTX0);
    GXSetCurrentMtx(GX_PNMTX0);
    GXSetViewport(0, 0, mode->fbWidth, mode->efbHeight, 0, 1);
    GXSetScissor(0, 0, mode->fbWidth, mode->efbHeight);
    GXClearVtxDesc();
    GXSetCullMode(GX_CULL_NONE);
    GXSetNumChans(1);
    GXSetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX,
                  GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
    GXSetNumTexGens(0);
    GXSetNumTevStages(1);
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    GXSetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
    GXSetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
    GXSetTevSwapModeTable(GX_TEV_SWAP0, GX_CH_RED, GX_CH_GREEN, GX_CH_BLUE,
                          GX_CH_ALPHA);
    GXSetNumIndStages(0);
    GXSetTevDirect(GX_TEVSTAGE0);
    GXSetZMode(GX_DISABLE, GX_ALWAYS, GX_DISABLE);
    GXSetZCompLoc(GX_ENABLE);
    GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA,
                   GX_LO_CLEAR);
    GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_OR, GX_ALWAYS, 0);
    GXSetColorUpdate(GX_ENABLE);
    GXSetAlphaUpdate(GX_DISABLE);
    GXSetDstAlpha(GX_DISABLE, 0);
    GXSetFog(GX_FOG_NONE, 0, 1, 0, 1, ink);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GXSetVtxDesc(GX_VA_CLR0, GX_DIRECT);
}

static void render(HSD_GObj* gobj, intptr_t pass)
{
    f32 projection[7], viewport[6];
    u32 scissor[4];
    HSD_CObj* camera;
    const GrCustomEditDrawView* v = draw_view;
    u32 phase_started = 0;
    bool measure_shape;
    (void) gobj;
    (void) pass;
    if (v == NULL || !v->visible) {
        return;
    }
    measure_shape = v->mode == GR_CUSTOM_EDIT_DRAW_SHAPE;
    if (measure_shape) phase_started = OSGetTick();
    GXGetProjectionv(projection);
    GXGetViewportv(viewport);
    GXGetScissor(&scissor[0], &scissor[1], &scissor[2], &scissor[3]);
    setup();
    grCustomNativeMenuBegin();
    editor_text_active = true;
    if (v->mode == GR_CUSTOM_EDIT_DRAW_DIALOG) {
        dialog(v);
    } else if (v->mode == GR_CUSTOM_EDIT_DRAW_PAUSE) {
        box(170, 82, 300, 34, editor_navy);
        chord(Y, B, 198, 99, .7F);
        text("Edit Stage", 266, 92, 22, 190, white);
    } else if (v->help) {
        help(v);
    } else if (v->mode == GR_CUSTOM_EDIT_DRAW_CATALOG) {
        catalog(v);
    } else {
        snap_guides(v);
        canvas(v);
        if (v->mode == GR_CUSTOM_EDIT_DRAW_SPAWNS) spawns(v);
        if (v->mode == GR_CUSTOM_EDIT_DRAW_ROUTE) route(v);
        if (v->mode == GR_CUSTOM_EDIT_DRAW_SHAPE) shape(v);
        if (v->mode == GR_CUSTOM_EDIT_DRAW_PROPERTIES) {
            text_layer();
            properties(v);
        }
        if (v->surface_visible && v->mode != GR_CUSTOM_EDIT_DRAW_BOUNDS &&
            v->mode != GR_CUSTOM_EDIT_DRAW_SPAWNS) {
            text_layer();
            surface_dock(v);
        }
    }
    if (v->camera_active && !v->help &&
        (v->mode == GR_CUSTOM_EDIT_DRAW_CANVAS ||
         v->mode == GR_CUSTOM_EDIT_DRAW_SPAWNS || v->mode == GR_CUSTOM_EDIT_DRAW_ROUTE ||
         v->mode == GR_CUSTOM_EDIT_DRAW_SHAPE) &&
        (!v->status || !v->status[0])) {
        text_layer();
        camera_status();
    }
    text_layer();
    snap_status(v);
    if (v->status && v->status[0] && v->mode != GR_CUSTOM_EDIT_DRAW_DIALOG) {
        text_layer();
        /* A refusal is an explicit transient overlay, never a normal HUD. */
        box(GR_MENU_SAFE_LEFT, 402, GR_MENU_SAFE_WIDTH, 30, editor_navy);
        box(GR_MENU_SAFE_LEFT, 402, 4, 30, red);
        text(v->status, 80, 411, 18, 480, white);
    }
    grCustomNativeMenuEnd();
    editor_text_active = false;
    GXSetProjectionv(projection);
    GXSetViewport(viewport[0], viewport[1], viewport[2], viewport[3],
                  viewport[4], viewport[5]);
    GXSetScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
    camera = HSD_CObjGetCurrent();
    if (camera) {
        GXLoadPosMtxImm(HSD_CObjGetViewingMtxPtrDirect(camera), GX_PNMTX0);
    }
    /* Raw GX changes must invalidate HSD's cached TEV/vertex/render state.
     * The next HSD draw rebinds it; projection/viewport are restored
     * explicitly. */
    HSD_StateInvalidate(HSD_STATE_ALL);
    if (measure_shape) {
        grCustomEditUIShapeDrawTicks += OSGetTick() - phase_started;
        grCustomEditUIShapeDrawCalls++;
    }
}

void grCustomMenuDraw(void (*draw)(void))
{
    f32 projection[7], viewport[6];
    u32 scissor[4];
    HSD_CObj* camera;
    if (!draw) return;
    GXGetProjectionv(projection);
    GXGetViewportv(viewport);
    GXGetScissor(&scissor[0], &scissor[1], &scissor[2], &scissor[3]);
    setup();
    draw();
    GXSetProjectionv(projection);
    GXSetViewport(viewport[0], viewport[1], viewport[2], viewport[3],
                  viewport[4], viewport[5]);
    GXSetScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
    camera = HSD_CObjGetCurrent();
    if (camera) {
        GXLoadPosMtxImm(HSD_CObjGetViewingMtxPtrDirect(camera), GX_PNMTX0);
    }
    HSD_StateInvalidate(HSD_STATE_ALL);
}

void grCustomEditDrawLoading(void)
{
    f32 projection[7], viewport[6];
    u32 scissor[4];
    HSD_CObj* camera;

    GXGetProjectionv(projection);
    GXGetViewportv(viewport);
    GXGetScissor(&scissor[0], &scissor[1], &scissor[2], &scissor[3]);
    setup();
    grCustomNativeMenuBegin();
    box(0, 0, 640, 480, editor_navy);
    text("Loading Stage", 203, 228, 24, 300, white);
    grCustomNativeMenuEnd();
    GXSetProjectionv(projection);
    GXSetViewport(viewport[0], viewport[1], viewport[2], viewport[3],
                  viewport[4], viewport[5]);
    GXSetScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
    camera = HSD_CObjGetCurrent();
    if (camera) {
        GXLoadPosMtxImm(HSD_CObjGetViewingMtxPtrDirect(camera), GX_PNMTX0);
    }
    HSD_StateInvalidate(HSD_STATE_ALL);
}

bool grCustomEditDrawCreate(void)
{
    if (draw_gobj) {
        return true;
    }
    draw_gobj = GObj_Create(0xE, 0xE, 0);
    if (!draw_gobj) {
        return false;
    }
    GObj_SetupGXLinkMax(draw_gobj, render, 0xFE);
    return true;
}

void grCustomEditDrawSetView(const GrCustomEditDrawView* view)
{
    ShapePanelKey key;
    draw_view = view;
    if (!view || !view->visible || view->mode != GR_CUSTOM_EDIT_DRAW_SHAPE ||
        view->help || view->shape_surface_mode) return;
    key = shape_panel_key(view);
    shape_panel_prepare(&key, SHAPE_PANEL_BYTES);
}

void grCustomEditDrawDestroy(void)
{
    draw_view = NULL;
    if (draw_gobj) {
        HSD_GObjFree(draw_gobj);
        draw_gobj = NULL;
    }
}

#endif
