#include <m2c_macros.h>
#include <string.h>

#include "cobj.h"
#include "gobj.h"
#include "gobjobject.h"
#include "sislib.h"
#include "sislib.static.h"
#include "sislib_font.h"
#include "state.h"
#include "tev.h"
#include "wobj.h"
#include <dolphin/gx.h>
#include <dolphin/mtx.h>
#include <dolphin/types.h>
#include <melee/lb/lbarchive.h> ///< @todo Circular include
#include "pc/disc.h"

/* The SIS bytecode (from disc) and the text state stack (byte-serialized
 * big-endian by HSD_SisLib_803A7684) are both big-endian byte streams. */
static inline u16 sis_rd_u16(const void* p)
{
    const u8* b = p;
    return (u16) ((b[0] << 8) | b[1]);
}
static inline s16 sis_rd_s16(const void* p) { return (s16) sis_rd_u16(p); }
static inline u32 sis_rd_u32(const void* p)
{
    const u8* b = p;
    return ((u32) b[0] << 24) | ((u32) b[1] << 16) | ((u32) b[2] << 8) | b[3];
}
static inline s32 sis_rd_s32(const void* p) { return (s32) sis_rd_u32(p); }


static inline f32 HSD_SisLib_GlyphWidth(HSD_Text* text, f32 scale_x)
{
    return 32.0F * text->x80.x * scale_x;
}

void HSD_SisLib_803A7684(HSD_Text* text, const u8* cursor, u8 flags)
{
    switch (flags & 0x7F) {
    case 1: {
        u8* old_buf;
        u32 count;
        int idx;
        int new_x6E;
        int old_x6E;

        old_x6E = text->x6E;
        if (old_x6E < (s32) (text->x6C + 5)) {
            new_x6E = old_x6E + 0x10;
            old_buf = (u8*) text->string_buffer;
            text->string_buffer = HSD_SisLib_Alloc(new_x6E);
            text->x6E = (u16) new_x6E;
            count = old_x6E;
            for (idx = 0; (u32) idx < count; idx++) {
                text->string_buffer[idx] = old_buf[idx];
            }
            while (idx < (s32) text->x6E) {
                text->string_buffer[idx] = 0;
                idx += 1;
            }
            HSD_SisLib_Free(old_buf);
        }
        text->string_buffer[text->x6C++] =
            (u8) ((s32) (256.0F * text->x78.x) >> 8);
        text->string_buffer[text->x6C++] = (u8) (s32) (256.0F * text->x78.x);
        text->string_buffer[text->x6C++] =
            (u8) ((s32) (256.0F * text->x78.y) >> 8);
        text->string_buffer[text->x6C++] = (u8) (s32) (256.0F * text->x78.y);
        text->string_buffer[text->x6C++] = flags;
        return;
    }
    case 2: {
        int old_x6E;
        u32 count;
        int idx;
        u8* old_buf;
        int new_x6E;

        old_x6E = text->x6E;
        if (old_x6E < (s32) (text->x6C + 4)) {
            new_x6E = old_x6E + 0x10;
            old_buf = (u8*) text->string_buffer;
            text->string_buffer = HSD_SisLib_Alloc(new_x6E);
            text->x6E = (u16) new_x6E;
            count = old_x6E;
            for (idx = 0; (u32) idx < count; idx++) {
                text->string_buffer[idx] = old_buf[idx];
            }
            while (idx < (s32) text->x6E) {
                text->string_buffer[idx] = 0;
                idx += 1;
            }
            HSD_SisLib_Free(old_buf);
        }
        text->string_buffer[text->x6C++] = text->active_color.r;
        text->string_buffer[text->x6C++] = text->active_color.g;
        text->string_buffer[text->x6C++] = text->active_color.b;
        text->string_buffer[text->x6C++] = flags;
        return;
    }
    case 3: {
        int old_x6E;
        u32 count;
        int idx;
        u8* old_buf;
        int new_x6E;

        old_x6E = text->x6E;
        if (old_x6E < (s32) (text->x6C + 5)) {
            new_x6E = old_x6E + 0x10;
            old_buf = (u8*) text->string_buffer;
            text->string_buffer = HSD_SisLib_Alloc(new_x6E);
            text->x6E = (u16) new_x6E;
            count = old_x6E;
            for (idx = 0; (u32) idx < count; idx++) {
                text->string_buffer[idx] = old_buf[idx];
            }
            while (idx < (s32) text->x6E) {
                text->string_buffer[idx] = 0;
                idx += 1;
            }
            HSD_SisLib_Free(old_buf);
        }
        text->string_buffer[text->x6C++] =
            (u8) ((s32) (256.0F * text->x80.x) >> 8);
        text->string_buffer[text->x6C++] = (u8) (s32) (256.0F * text->x80.x);
        text->string_buffer[text->x6C++] =
            (u8) ((s32) (256.0F * text->x80.y) >> 8);
        text->string_buffer[text->x6C++] = (u8) (s32) (256.0F * text->x80.y);
        text->string_buffer[text->x6C++] = flags;
        return;
    }
    case 4: {
        int old_x6E;
        u32 count;
        int idx;
        u8* old_buf;
        int new_x6E;

        old_x6E = text->x6E;
        if (old_x6E < (s32) (text->x6C + 2)) {
            new_x6E = old_x6E + 0x10;
            old_buf = (u8*) text->string_buffer;
            text->string_buffer = HSD_SisLib_Alloc(new_x6E);
            text->x6E = (u16) new_x6E;
            count = old_x6E;
            for (idx = 0; (u32) idx < count; idx++) {
                text->string_buffer[idx] = old_buf[idx];
            }
            while (idx < (s32) text->x6E) {
                text->string_buffer[idx] = 0;
                idx += 1;
            }
            HSD_SisLib_Free(old_buf);
        }
        text->string_buffer[text->x6C++] = text->alignment;
        text->string_buffer[text->x6C++] = flags;
        return;
    }
    case 5: {
        int new_x6E;
        u32 count;
        int idx;
        u8* old_buf;
        int old_x6E;

        old_x6E = text->x6E;
        if (old_x6E < (s32) (text->x6C + sizeof(void*) + 1)) {
            new_x6E = old_x6E + 0x10;
            old_buf = (u8*) text->string_buffer;
            text->string_buffer = HSD_SisLib_Alloc(new_x6E);
            text->x6E = (u16) new_x6E;
            count = old_x6E;
            for (idx = 0; (u32) idx < count; idx++) {
                text->string_buffer[idx] = old_buf[idx];
            }
            while (idx < (s32) text->x6E) {
                text->string_buffer[idx] = 0;
                idx += 1;
            }
            HSD_SisLib_Free(old_buf);
        }
        memcpy(&text->string_buffer[text->x6C], &cursor, sizeof(void*));
        text->x6C += sizeof(void*);
        text->string_buffer[text->x6C++] = flags;
    }
    }
}

uintptr_t HSD_SisLib_803A7F0C(HSD_Text* text, s32 flags)
{
    s8 entry;
    s32 flag_hi;
    s32 entry_flags;
    s32 target_type;
    uintptr_t result;
    s32 remove_size;
    s32 pos;

    flag_hi = flags & 0x80;
    target_type = flags & 0x7F;
    pos = text->x6C;
    result = 0;
    remove_size = 0;
    while (pos >= 0) {
        entry = text->string_buffer[pos];
        entry_flags = entry & 0x80;
        switch ((u8) entry & 0x7F) { /* irregular */
        case 1:
            pos -= 4;
            if (target_type == 1) {
                text->x78.x =
                    (f32) sis_rd_s16((text->string_buffer + pos)) / 256.0F;
                text->x78.y =
                    (f32) sis_rd_s16((text->string_buffer + pos + 2)) / 256.0F;
                if (flag_hi == entry_flags) {
                    remove_size = 5;
                }
                goto done;
            }
            break;
        case 2:
            pos -= 3;
            if (target_type == 2) {
                text->active_color.r = text->string_buffer[pos];
                text->active_color.g = text->string_buffer[pos + 1];
                text->active_color.b = text->string_buffer[pos + 2];
                if (flag_hi == entry_flags) {
                    remove_size = 4;
                }
                goto done;
            }
            break;
        case 3:
            pos -= 4;
            if (target_type == 3) {
                text->x80.x =
                    (f32) sis_rd_u16((text->string_buffer + pos)) / 256.0F;
                text->x80.y =
                    (f32) sis_rd_u16((text->string_buffer + pos + 2)) / 256.0F;
                if (flag_hi == entry_flags) {
                    remove_size = 5;
                }
                goto done;
            }
            break;
        case 4:
            pos -= 1;
            if (target_type == 4) {
                text->alignment = text->string_buffer[pos];
                if (flag_hi == entry_flags) {
                    remove_size = 2;
                }
                goto done;
            }
            break;
        case 5:
            pos -= sizeof(void*);
            if (target_type == 5) {
                void* ptr_val;
                memcpy(&ptr_val, text->string_buffer + pos, sizeof(void*));
                result = (uintptr_t) ptr_val;
                if (flag_hi == entry_flags) {
                    remove_size = sizeof(void*) + 1;
                }
                goto done;
            }
            break;
        }
        pos -= 1;
    }
done:
    if (remove_size != 0) {
        while ((pos + remove_size) < (s32) text->x6C) {
            text->string_buffer[pos] = text->string_buffer[pos + remove_size];
            pos += 1;
        }
        while (pos < (s32) text->x6C) {
            text->string_buffer[pos] = 0;
            pos += 1;
        }
        text->x6C -= remove_size;
    }
    return result;
}

void HSD_SisLib_803A8134(void* cursor, HSD_Text* text, f32* out_width,
                         f32* out_height)
{
    SIS* sis;
    TextGlyphTexture* glyph_tex = NULL;
    TextGlyphMetrics* default_kerning = HSD_SisLib_8040CB00;
    f32 line_height;
    f32 saved_scale_x;
    f32 saved_scale_y;
    f32 saved_spacing;
    u16 scale_val;
    u16 kern_enabled;
    u16 saved_x6C;
    u16 glyph_code;
    s32 kern_width;
    s32 clear_idx;
    uintptr_t pop_result;
    TextKerning* kern_data_2;
    u8 opcode;
    TextGlyphMetrics* kern_data;
    saved_scale_x = text->x80.x;
    saved_scale_y = text->x80.y;
    saved_spacing = text->x78.x;
    kern_enabled = text->kerning;
    sis = HSD_SisLib_804D1124[text->font_idx];
    saved_x6C = text->x6C;
    if (sis != NULL) {
        glyph_tex = DP(TextGlyphTexture, sis->textures);
    }
    *out_width = 0.0F;
    *out_height = 32.0F * text->x80.y;
loop_3:
    opcode = sis_opcode((u8*) cursor);
    switch (opcode) {
    case 0:
        pop_result = HSD_SisLib_803A7F0C(text, 0x85);
        if (pop_result != 0U) {
            cursor = (u8*) (pop_result + 4);
            goto block_33;
        }
        break;
    case 1:
    case 2:
    case 3:
    case 7:
        break;
    case 9:
        HSD_SisLib_803A7684(text, (u8*) cursor, 0x85U);
        /* fallthrough */
    case 8:
        cursor = DP(u8, sis_rd_u32(((u8*) cursor + 1))) - 1;
        goto block_33;
    case 14:
        HSD_SisLib_803A7684(text, (u8*) cursor, 0x83U);
        text->x80.x = (f32) sis_rd_u16(((u8*) cursor + 1)) / 256.0F;
        scale_val = sis_rd_u16(((u8*) cursor + 3));
        cursor = (u8*) cursor + 4;
        text->x80.y = (f32) scale_val / 256.0F;
        goto block_33;
    case 15:
        HSD_SisLib_803A7F0C(text, 0x83);
        goto block_33;
    case 6:
        cursor = (u8*) cursor + 4;
        goto block_33;
    case 10:
        if ((text->alloc_data == NULL) || (kern_enabled == 0)) {
            HSD_SisLib_803A7684(text, (u8*) cursor, 0x81U);
            text->x78.x = (f32) sis_rd_s16(((u8*) cursor + 1)) / 256.0F;
        }
        cursor = (u8*) cursor + 4;
        goto block_33;
    case 11:
        if ((text->alloc_data == NULL) || (kern_enabled == 0)) {
            HSD_SisLib_803A7F0C(text, 0x81);
        }
        goto block_33;
    case 12:
        cursor = (u8*) cursor + 3;
        goto block_33;
    case 5:
        cursor = (u8*) cursor + 2;
        goto block_33;
    case 22:
        kern_enabled = 1;
        goto block_33;
    case 23:
        kern_enabled = 0;
        goto block_33;
    case 26:
        *out_width += text->x80.x * (16.0F + text->x78.x);
        if (*out_height < (32.0F * text->x80.y)) {
            *out_height = 32.0F * text->x80.y;
        }
        goto block_33;
    default:
        if (opcode >= 0x20U) {
            *out_width += text->x80.x * (32.0F + text->x78.x);
            if (kern_enabled != 0) {
                glyph_code = sis_glyph(cursor);
                if (glyph_code < 0x4000U) {
                    kern_data = &default_kerning[glyph_code - 0x2000];
                    kern_width = kern_data->left + kern_data->right - 2;
                    *out_width =
                        -((text->x80.x * (f32) kern_width) - *out_width);
                } else if (glyph_tex != NULL) {
                    kern_data_2 =
                        (TextKerning*) &glyph_tex
                            ->data[((glyph_code - 0x4000) * 2) & 0x1FFFE];
                    kern_width = kern_data_2->left + kern_data_2->right - 2;
                    *out_width =
                        -((text->x80.x * (f32) kern_width) - *out_width);
                }
            }
            if (*out_height < (32.0F * text->x80.y)) {
                *out_height = 32.0F * text->x80.y;
            }
            cursor = (u8*) cursor + (sis_glyph_len() - 1);
        }
        goto block_33;
    }
    goto block_done;
block_33:
    cursor = (u8*) cursor + 1;
    goto loop_3;
block_done:
    *out_width -= text->x78.x;
    text->x80.x = saved_scale_x;
    text->x80.y = saved_scale_y;
    text->x78.x = saved_spacing;
    text->x6C = saved_x6C;
    opcode = 0;
    clear_idx = text->x6C;
    while (clear_idx < (s32) text->x6E) {
        text->string_buffer[clear_idx] = opcode;
        clear_idx += 1;
    }
}

static void sisFitLineToBox(HSD_Text* text, f32 measured_width)
{
    if ((text->fitting == 1) && (text->box_size_x < measured_width)) {
        text->current_width = 0.0F;
        text->x88 = (text->box_size_x / measured_width);
    } else {
        text->x88 = 1.0F;
        switch ((s32) text->alignment) {
        case 1:
            text->current_width =
                (f32) (0.5F * (text->box_size_x - measured_width));
            break;
        case 2:
            text->current_width = (text->box_size_x - measured_width);
            break;
        default:
            text->current_width = 0.0F;
            break;
        }
    }
}

void HSD_SisLib_803A84BC(HSD_GObj* gobj, uintptr_t pass)
{
    // clang-format off
    HSD_Text *text;
    GXTexObj tex_obj;
    Mtx m;
    f32 line_width_out;
    f32 line_height_out;
    TextKerning *kerning = NULL;
    TextGlyphTexture *textures = NULL;

    f32 min_x;
    f32 min_y;
    f32 max_x;
    f32 max_y;

    u8 saved_color_r;
    u8 saved_color_g;
    u8 saved_color_b;
    u8 saved_fitting;
    u8 saved_alignment;
    f32 saved_font_size_x;
    f32 saved_font_size_y;
    f32 saved_scale_x;
    f32 saved_scale_y;
    u16 line_delay;
    u16 char_delay;
    u32 skip_count;
    u16 saved_x6C;
    u8 saved_kerning;

    u8 *data = M2C_BITWISE(u8*, HSD_SisLib_FontAtlas);
    TextGlyphMetrics* default_kerning = HSD_SisLib_8040CB00;

    if (gobj != NULL) {
        if (pass != 2U) {
            return;
        }
        text = HSD_GObjGetUserData(gobj);
    } else {
        text = (HSD_Text*) pass;
    }
    if (text->hidden == 0 && text->sis_buffer != NULL) {
        u8 *sis_cursor = (u8 *)text->sis_buffer;
        if (gobj != NULL) {
            SIS *sis = HSD_SisLib_804D1124[text->font_idx];
            if (sis != NULL) {
                kerning = DP(TextKerning, sis->kerning);
                textures = DP(TextGlyphTexture, sis->textures);
            }
        }
        if (gobj != NULL) {
            if (text->x4C != 0) {
                HSD_StateSetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
            } else {
                HSD_StateSetZMode(GX_FALSE, GX_NEVER, GX_FALSE);
            }
            HSD_CObjGetViewingMtx(HSD_CObjGetCurrent(), (MtxPtr)&m);
        } else {
            Mtx44 projection_m; /* MTXOrtho writes 4x4, not 3x4 */

            GXSetZMode(0U, 0U, 0U);
            GXSetViewport(0.0F, 0.0F, 640.0F, 480.0F, 0.0F, 1.0F);
            GXSetScissor(0, 0, 0x280, 0x1E0);
            MTXOrtho(projection_m, 0.0F, -480.0F, 0.0F, 640.0F, 0.0F, 2.0F);
#if MELEE_STAGE_BUILDER_MOD
            /* Custom pixel-space labels need the orthographic translation;
             * preserve retail's projection argument in the matching build. */
            GXSetProjection(projection_m, GX_ORTHOGRAPHIC);
#else
            GXSetProjection(projection_m, 0);
#endif
            m[0][0] = 1.0F;
            m[0][1] = 0.0F;
            m[0][2] = 0.0F;
            m[0][3] = 0.0F;
            m[1][0] = 0.0F;
            m[1][1] = 1.0F;
            m[1][2] = 0.0F;
            m[1][3] = 0.0F;
            m[2][0] = 0.0F;
            m[2][1] = 0.0F;
            m[2][2] = 1.0F;
            m[2][3] = -1.0F;
        }
        GXSetCurrentMtx(0);
        GXLoadPosMtxImm((MtxPtr)&m, 0);
        GXSetTexCoordGen2(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY, GX_DISABLE, GX_PTIDENTITY);
        if (gobj != NULL) {
            HSD_StateSetNumChans(0);
        } else {
            GXSetNumChans(0U);
        }
        GXClearVtxDesc();
        GXSetCullMode(GX_CULL_NONE);
        GXSetNumTexGens(1U);
        GXSetNumTevStages(1U);
        GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_RGBA6, 0);
        GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
        GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_POS_XYZ, GX_RGBA6, 0);
        GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
        GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR_NULL);
        GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
        GXSetAlphaCompare(GX_GREATER, 0, GX_AOP_OR, GX_GREATER, GX_NEVER);
        GXSetColorUpdate(GX_ENABLE);
        GXSetAlphaUpdate(GX_DISABLE);
        if (gobj != NULL) {
            if (text->render_callback != NULL) {
                text->render_callback(gobj);
            }
        }
        GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0);
        GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
        GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
        // first quad is the background
        if (text->bg_color.a != 0) {
            min_x = text->pos_x;
            min_y = text->pos_y;
            max_x =
                (text->box_size_x * text->font_size.x) + text->pos_x;
            max_y =
                (text->box_size_y * text->font_size.y) + text->pos_y;
            GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_A0);
            GXSetTevColor(GX_TEVREG0, *(&text->bg_color));
            GXBegin(GX_QUADS, GX_VTXFMT0, 4U);
            // @note: could be inlined
            {
                f32 depth = text->pos_z;
                f32 neg_min_y = -min_y;
                f32 neg_max_y = -max_y;
                GXPosition3f32(min_x, neg_min_y, depth);
                GXTexCoord2f32(0.0F, 0.0F);
                GXPosition3f32(max_x, neg_min_y, depth);
                GXTexCoord2f32(1.0F, 0.0F);
                GXPosition3f32(max_x, neg_max_y, depth);
                GXTexCoord2f32(1.0F, 1.0F);
                GXPosition3f32(min_x, neg_max_y, depth);
                GXTexCoord2f32(0.0F, 1.0F);
            }
            GXEnd();
        }
        GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_A0, GX_CA_ZERO);
        if (text->x4E != 0) {
            min_x = (text->x14.z * text->font_size.x) + text->pos_x;
            max_x = (text->font_size.x * (text->box_size_x - text->x14.w)) + text->pos_x;
            min_y = (text->x14.x * text->font_size.y) + text->pos_y;
            max_y = (text->font_size.y * (text->box_size_y - text->x14.y)) + text->pos_y;
        }
        if (text->alloc_data != NULL) {
            text->x78.x = text->x3C.x;
            text->x78.y = text->x3C.y;
            // interesting pattern... is there a U8Vec3?
            text->alignment = text->default_alignment;
            text->kerning = text->default_kerning;
            text->fitting = text->default_fitting;
        }
        {
            f64 half_glyph = 16.0;

            u32 line_started;

        restart:
            text->current_height = 0.0F;
            line_started = 0U;
            saved_font_size_x = text->x80.x;
            saved_font_size_y = text->x80.y;
            saved_color_r = text->active_color.r;
            saved_color_g = text->active_color.g;
            saved_color_b = text->active_color.b;
            saved_scale_x = text->x78.x;
            saved_scale_y = text->x78.y;
            saved_alignment = text->alignment;
            saved_fitting = text->fitting;
            saved_kerning = text->kerning;
            line_delay = text->x90;
            char_delay = text->x92;
            skip_count = text->x98;
            saved_x6C = text->x6C;
            for (;;) {
                if ((sis_cursor == text->x60) && (text->x4B != 0)) {
                    break;
                }
                if ((sis_cursor == text->x60) && text->x94) {
                    text->x94--;
                    break;
                } else {
                    uintptr_t pop_result;
                    s32 clear_idx;
                    f32 x_origin;
                    s16 y_offset;
                    u8 opcode = sis_opcode(sis_cursor);
                    switch (opcode) {
                        case 0:
                            pop_result = HSD_SisLib_803A7F0C(text, 5);
                            if (pop_result != 0U) {
                                sis_cursor = (u8*) (pop_result + 4);
                                break;
                            }
                            goto render_done;
                        case 1:
                            text->x60 = NULL;
                            clear_idx = 0;
                            text->active_color = text->text_color;
                            text->x80.x = text->x34.x;
                            text->x80.y = text->x34.y;
                            text->x78.x = text->x3C.x;
                            text->x78.y = text->x3C.y;
                            text->x90 = text->x44;
                            text->x92 = text->x46;
                            text->alignment = text->default_alignment;
                            text->kerning = text->default_kerning;
                            text->fitting = text->default_fitting;
                            text->x94 = 0U;
                            text->x4B = 0U;
                            while (clear_idx < (s32) text->x6E) {
                                text->string_buffer[clear_idx] = 0;
                                clear_idx += 1;
                            }
                            text->x6C = 0;
                            /* fallthrough */
                        case 2:
                            text->x98 = 0;
                            sis_cursor += 1;
                            text->sis_buffer = (SIS *)sis_cursor;
                            goto restart;
                        case 3:
                            if (line_started == 0U) {
                                line_height_out = 32.0F * text->x80.y;
                            }
                            line_started = 0U;
                            text->current_height = ((text->font_size.y * ((text->x80.y * text->x78.y) + line_height_out)) + text->current_height);
                            if (skip_count != 0U) {
                                skip_count -= 1;
                            } else {
                                text->x98 = (u32) (text->x98 + 1);
                                text->x94 = (u32) char_delay;
                                text->x60 = (void *) (sis_cursor + 1);
                            }
                            break;
                        case 4:
                            if (skip_count != 0U) {
                                skip_count -= 1;
                            } else {
                                text->x98 = (u32) (text->x98 + 1);
                                text->x4B = 1U;
                                text->x60 = (void *) (sis_cursor + 1);
                            }
                            break;
                        case 5:
                            if (skip_count != 0U) {
                                skip_count -= 1;
                            } else {
                                text->x98 = (u32) (text->x98 + 1);
                                text->x94 = sis_rd_u16((sis_cursor + 1));
                                text->x60 = (void *) (sis_cursor + 3);
                            }
                            sis_cursor += 2;
                            break;
                        case 6:
                            line_delay = sis_rd_u16((sis_cursor + 1));
                            char_delay = sis_rd_u16((sis_cursor + 3));
                            sis_cursor += 4;
                            break;
                        case 7:
                            line_started = 1U;
                            HSD_SisLib_803A8134((void*) (sis_cursor + 5), text, &line_width_out, &line_height_out);
                            x_origin = (f32) sis_rd_s16((sis_cursor + 1));
                            if (( text->fitting == 1) && (text->box_size_x < line_width_out)) {
                                text->x88 = (text->box_size_x / line_width_out);
                            } else {
                                text->x88 = 1.0F;
                            }
                            switch ((s32) text->alignment) {
                            case 1:
                                text->current_width = (f32) -((0.5F * (line_width_out * text->x88)) - x_origin);
                                break;
                            case 2:
                                text->current_width = (-((line_width_out * text->x88) - x_origin));
                                break;
                            default:
                                text->current_width = x_origin;
                                break;
                            }
                            y_offset = sis_rd_s16((sis_cursor + 3));
                            sis_cursor += 4;
                            text->current_height = ((f32) y_offset * text->font_size.y);
                            break;
                        case 9:
                            HSD_SisLib_803A7684(text, sis_cursor, 5U);
                            /* fallthrough */
                        case 8:
                            sis_cursor = DP(u8, sis_rd_u32((sis_cursor + 1))) - 1;
                            break;
                        case 10:
                            if ((text->alloc_data == NULL) || (saved_kerning == 0)) {
                                HSD_SisLib_803A7684(text, sis_cursor, 1U);
                                text->x78.x = (f32) sis_rd_s16((sis_cursor + 1)) / 256.0F;
                                text->x78.y = (f32) sis_rd_s16((sis_cursor + 3)) / 256.0F;
                            }
                            sis_cursor += 4;
                            break;
                        case 11:
                            if ((text->alloc_data == NULL) || (saved_kerning == 0)) {
                                HSD_SisLib_803A7F0C(text, 1);
                            }
                            break;
                        case 12:
                            HSD_SisLib_803A7684(text, sis_cursor, 2U);
                            text->active_color.r = sis_cursor[1];
                            text->active_color.g = sis_cursor[2];
                            text->active_color.b = sis_cursor[3];
                            sis_cursor += 3;
                            break;
                        case 13:
                            HSD_SisLib_803A7F0C(text, 2);
                            break;
                        case 14:
                            HSD_SisLib_803A7684(text, sis_cursor, 3U);
                            text->x80.x = (f32) sis_rd_u16((sis_cursor + 1)) / 256.0F;
                            text->x80.y = (f32) sis_rd_u16((sis_cursor + 3)) / 256.0F;
                            sis_cursor += 4;
                            break;
                        case 15:
                            HSD_SisLib_803A7F0C(text, 3);
                            break;
                        case 16:
                            HSD_SisLib_803A7684(text, sis_cursor, 4U);
                            text->alignment = 1U;
                            break;
                        case 18:
                            HSD_SisLib_803A7684(text, sis_cursor, 4U);
                            text->alignment = 0U;
                            break;
                        case 20:
                            HSD_SisLib_803A7684(text, sis_cursor, 4U);
                            text->alignment = 2U;
                            break;
                        case 17:
                        case 19:
                        case 21:
                            HSD_SisLib_803A7F0C(text, 4);
                            break;
                        case 22:
                            text->kerning = 1U;
                            break;
                        case 23:
                            text->kerning = 0U;
                            break;
                        case 24:
                            text->fitting = 1U;
                            break;
                        case 25:
                            text->fitting = 0U;
                            break;
                        case 26:
                            if (line_started == 0U) {
                                f32 measured_width;

                                line_started += 1;
                                HSD_SisLib_803A8134(sis_cursor, text, &line_width_out, &line_height_out);
                                measured_width = line_width_out;
                                sisFitLineToBox(text, measured_width);
                            }
                            text->current_width = (f32) (((f64) text->x88 * ((f64) text->x80.x *
                                            (half_glyph + (f64) text->x78.x))) + (f64) text->current_width);
                            if (skip_count != 0U) {
                                skip_count -= 1;
                            } else {
                                text->x98 = (u32) (text->x98 + 1);
                                text->x94 = (u32) line_delay;
                                text->x60 = (void *) (sis_cursor + 1);
                            }
                            break;
                        default:
                            if (opcode >= 0x20U) {
                                u16 glyph_idx;
                                s32 tex_offset;
                                f32 glyph_x;
                                f32 scale_x;
                                if (line_started == 0U) {
                                    f32 measured_width;

                                    line_started += 1;
                                    HSD_SisLib_803A8134(sis_cursor, text, &line_width_out, &line_height_out);
                                    measured_width = line_width_out;
                                    sisFitLineToBox(text, measured_width);
                                }
                                glyph_idx = sis_glyph(sis_cursor);
                                if (glyph_idx < 0x4000U) {
                                    tex_offset = glyph_idx - 0x2000;
                                } else {
                                    tex_offset = glyph_idx - 0x4000;
                                }
                                glyph_x = (text->current_width * text->font_size.x) + text->pos_x;
                                scale_x = text->font_size.x;
                                if ( text->kerning != 0) {
                                    if (glyph_idx < 0x4000U) {
                                        glyph_x = -((scale_x * (text->x80.x * (f32) (default_kerning[tex_offset].left - 1))) - glyph_x);
                                    } else {
                                        glyph_x = -((scale_x * (text->x80.x * (f32) (textures->data[(tex_offset * 2) & 0x1FFFE] - 1))) - glyph_x);
                                    }
                                }
                                {
                                    f32 scale_y = text->font_size.y;
                                    f32 glyph_size = 32.0F * text->x80.y;
                                    f32 uv_top = 0.0F;
                                    f32 glyph_w = HSD_SisLib_GlyphWidth(text, scale_x);
                                    f32 quad_right = (text->x88 * glyph_w) + glyph_x;
                                    f32 glyph_y = (scale_y * (line_height_out - glyph_size)) + (text->pos_y + text->current_height);
                                    f32 glyph_h = glyph_size * scale_y;
                                    f32 uv_bottom = 1.0F;
                                    f32 uv_left = 0.0F;
                                    f32 quad_top;
                                    f32 uv_right;
                                    f32 quad_bottom;

                                    quad_top = glyph_y;
                                    uv_right = 1.0F;
                                    quad_bottom = glyph_y + glyph_h;
#ifdef MUST_MATCH
                                    (void) (glyph_y = glyph_y);
#endif
                                    if ( text->x4E != 0) {
                                        if ((min_x > quad_right) || (max_x < glyph_x) || (min_y > quad_bottom) || (max_y < quad_top)) {
                                            goto glyph_draw_done;
                                        }
                                        if (min_x > glyph_x) {
                                            f32 clip_left = min_x - glyph_x;
                                            uv_left = clip_left / glyph_w;
                                            glyph_x += clip_left;
                                        }
                                        if (max_x < quad_right) {
                                            f32 clip_right = quad_right - max_x;
                                            uv_right = 1.0F - (clip_right / glyph_w);
                                            quad_right -= clip_right;
                                        }
                                        if (min_y > quad_top) {
                                            f32 clip_top = min_y - quad_top;
                                            uv_top = clip_top / glyph_h;
                                            quad_top += clip_top;
                                        }
                                        if (max_y < quad_bottom) {
                                            f32 clip_bottom = quad_bottom - max_y;
                                            uv_bottom = 1.0F - (clip_bottom / glyph_h);
                                            quad_bottom -= clip_bottom;
                                        }
                                    }
                                    {
                                        if (glyph_idx < 0x4000U) {
                                            GXInitTexObj(&tex_obj, data + ((tex_offset << 9) & 0x01FFFE00), 0x20U, 0x20U, GX_TF_I4, GX_CLAMP, GX_CLAMP, 0U);
                                        } else {
                                            GXInitTexObj(&tex_obj, HSD_SisLib_BytePtr(kerning) + ((tex_offset << 9) & 0x01FFFE00), 0x20U, 0x20U, GX_TF_I4, GX_CLAMP, GX_CLAMP, 0U);
                                        }
                                        GXLoadTexObj(&tex_obj, GX_TEXMAP0);
                                        GXSetTevColor(GX_TEVREG0, *(&text->active_color));
                                        GXBegin(GX_QUADS, GX_VTXFMT0, 4U);
                                        {
                                            f32 glyph_depth = text->pos_z;
                                            f32 neg_quad_top = -quad_top;
                                            f32 neg_quad_bottom = -quad_bottom;
                                            GXPosition3f32(glyph_x, neg_quad_top, glyph_depth);
                                            GXTexCoord2f32(uv_left, uv_top);
                                            GXPosition3f32(quad_right, neg_quad_top, glyph_depth);
                                            GXTexCoord2f32(uv_right, uv_top);
                                            GXPosition3f32(quad_right, neg_quad_bottom, glyph_depth);
                                            GXTexCoord2f32(uv_right, uv_bottom);
                                            GXPosition3f32(glyph_x, neg_quad_bottom, glyph_depth);
                                            GXTexCoord2f32(uv_left, uv_bottom);
                                        }
                                        GXEnd();
                                    }
                                glyph_draw_done:
                                    text->current_width = (f32) ((text->x88 * (text->x80.x * (32.0F + text->x78.x))) + text->current_width);
                                    if ( text->kerning != 0) {
                                        if (glyph_idx < 0x4000U) {
                                            TextGlyphMetrics* kern_pair =
                                                &default_kerning[tex_offset];
                                            tex_offset = (clear_idx = kern_pair->right - 2);
                                            text->current_width = (-((text->x88 * (text->x80.x * (f32) (kern_pair->left + tex_offset))) - text->current_width));
                                        } else {
                                            u8 *kern_pair = &textures->data[(tex_offset * 2) & 0x1FFFE];
                                            tex_offset = (clear_idx = kern_pair[1] - 2);
                                            text->current_width = (-((text->x88 * (text->x80.x * (f32) (kern_pair[0] + tex_offset))) - text->current_width));
                                        }
                                    }
                                    if (skip_count != 0U) {
                                        skip_count -= 1;
                                    } else {
                                        text->x98 = (u32) (text->x98 + 1);
                                        text->x94 = (u32) line_delay;
                                        text->x60 = (void *) (sis_cursor + sis_glyph_len());
                                    }
                                    sis_cursor += sis_glyph_len() - 1;
                            }
                        }
                    }
                }
                sis_cursor++;
            }
        render_done:
            HSD_StateInvalidate(-1);
            text->active_color.r = saved_color_r;
            text->active_color.g = saved_color_g;
            text->active_color.b = saved_color_b;
            text->x80.x = saved_font_size_x;
            text->x80.y = saved_font_size_y;
            text->x78.x = saved_scale_x;
            text->x78.y = saved_scale_y;
            text->alignment = saved_alignment;
            text->kerning = saved_kerning;
            text->fitting = saved_fitting;
            text->x6C = saved_x6C;
            {
                s32 clear_i = text->x6C;
                while ( clear_i < (s32) text->x6E) {
                    *(text->string_buffer + clear_i) = 0;
                    clear_i += 1;
                }
            }
        }
    }
    // clang-format on
}

HSD_Archive* HSD_SisLib_803A945C(char* path)
{
    return lbArchive_LoadArchive(path);
}

void HSD_SisLib_803A947C(HSD_Archive* archive)
{
    lbArchive_80016EFC(archive);
}

SisGlyphCode HSD_SisLib_8040C680[288];

SjisChar lbl_8040C8C0[288];

TextGlyphMetrics HSD_SisLib_8040CB00[288];
