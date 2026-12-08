/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Populate runtime-only graphics and glyph storage from the validated retail disc. */
#ifndef __EMSCRIPTEN__
#include <nod.h>
#else
#include <dolphin/dvd.h>
#endif
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pc/region.h"
#include <sysdolphin/baselib/hsd_3915.h>
#include <sysdolphin/baselib/sislib_font.h>

#include "pc/discfont.h"
#ifndef __EMSCRIPTEN__
#include "disc_open.h"
#endif

#define DOL_OFFSET_FIELD 0x420
#define FST_OFFSET_FIELD 0x424
#define DOL_MAX_SIZE (8u << 20)

static inline u32 be32(const u8* p) {
    return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3];
}

#include "training_retail_graphics.inc"

/* nod returns short reads on compressed images, so loop until satisfied. */
#ifndef __EMSCRIPTEN__
static bool read_exact(NodHandle* disc, u8* buf, size_t len) {
    for (size_t done = 0; done < len;) {
        int64_t n = nod_read(disc, buf + done, len - done);
        if (n <= 0) {
            return false;
        }
        done += (size_t)n;
    }
    return true;
}

#endif
bool pc_load_disc_fonts(const char* disc_path) {
#ifdef __EMSCRIPTEN__
    s32 size;
    const u8* data = DVDGetDOLLocation(&size);
    return data && load_retail_graphics(data, size);
#else
    NodHandle* disc = NULL;
    if (pc_open_nod_disc(disc_path, &disc) != NOD_RESULT_OK || disc == NULL) {
        fprintf(stderr, "discfont: cannot open %s\n", disc_path);
        return false;
    }

    bool ok = false;
    u8* dol = NULL;
    u8 header[0x440];
    if (nod_seek(disc, 0, SEEK_SET) < 0 || !read_exact(disc, header, sizeof header)) {
        fprintf(stderr, "discfont: cannot read disc header\n");
        goto done;
    }

    u32 dol_off = be32(header + DOL_OFFSET_FIELD);
    u32 fst_off = be32(header + FST_OFFSET_FIELD);
    /* main.dol is not in the FST; it runs from its header offset up to the
     * FST, which on every retail GC disc follows it. */
    if (fst_off <= dol_off || fst_off - dol_off > DOL_MAX_SIZE) {
        fprintf(stderr, "discfont: implausible DOL extent %u..%u\n", dol_off, fst_off);
        goto done;
    }
    size_t dol_size = (size_t)(fst_off - dol_off);

    dol = malloc(dol_size);
    if (dol == NULL) {
        goto done;
    }
    if (nod_seek(disc, dol_off, SEEK_SET) < 0 || !read_exact(disc, dol, dol_size)) {
        fprintf(stderr, "discfont: cannot read main.dol\n");
        goto done;
    }

    pc_region_set((const char*)header);
    ok = load_retail_graphics(dol, dol_size);

done:
    free(dol);
    nod_free(disc);
    return ok;
#endif
}
