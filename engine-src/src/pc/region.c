/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "pc/region.h"

#include <aurora/dvd.h>
#include <dolphin/os.h>
#include <stdio.h>
#include <string.h>

bool pc_region_pal;

void pc_region_set(const char* game_id) {
    pc_region_pal = memcmp(game_id, "GALP01", 6) == 0;
    aurora_dvd_set_locale_extension(pc_region_pal ? "ukd" : NULL);
}

/* All big-endian, read in place by the game. */
static const unsigned char k_trophy_row_end[0x24] = {
    0xFF, 0xFF, 0xFF, 0xFF};                            /* TrophyData.id == -1 */
static const unsigned char k_s16_end[2] = {0xFF, 0xFF}; /* DiscS16 -1 */
/* tyModelFileUsTbl: the game probes five 0x54-byte rows by their leading s32
 * id with no terminator, so give it six rows whose id is -1. */
static const unsigned char k_model_rows_none[0x54 * 6] = {
    [0 * 0x54] = 0xFF,
    0xFF,
    0xFF,
    0xFF,
    [1 * 0x54] = 0xFF,
    0xFF,
    0xFF,
    0xFF,
    [2 * 0x54] = 0xFF,
    0xFF,
    0xFF,
    0xFF,
    [3 * 0x54] = 0xFF,
    0xFF,
    0xFF,
    0xFF,
    [4 * 0x54] = 0xFF,
    0xFF,
    0xFF,
    0xFF,
    [5 * 0x54] = 0xFF,
    0xFF,
    0xFF,
    0xFF,
};

static const struct {
    const char* name;
    const void* data;
} k_pal_stand_ins[] = {
    /* TyDatai.usd only; PAL's TyDatai.ukd has the plain three tables. */
    {"tyInitModelDTbl", k_trophy_row_end},
    {"tyExpDifferentTbl", k_s16_end},
    {"tyNoGetUsTbl", k_s16_end},
    {"tyDisplayModelUsTbl", k_trophy_row_end}, /* loaded, never read */
    /* TyDataf.dat on the USA disc only. */
    {"tyModelFileUsTbl", k_model_rows_none},
};

const void* pc_region_missing_symbol(const char* symbol_name) {
    if (!pc_region_pal) {
        return NULL;
    }
    for (size_t i = 0; i < sizeof k_pal_stand_ins / sizeof k_pal_stand_ins[0]; i++) {
        if (strcmp(k_pal_stand_ins[i].name, symbol_name) == 0) {
            OSReport("PAL: substituting empty %s\n", symbol_name);
            return k_pal_stand_ins[i].data;
        }
    }
    return NULL;
}

/* PAL string tables are the USA ones with entries removed or inserted in
 * front of the ranges the code indexes, so each is a piecewise shift.
 * Ranges were read off the PAL archives (tools/audit: SdMenu footers,
 * SdSlChr rule descriptions, SdToy names/counters, SdToyExp blocks, SdClr). */
struct sis_shift {
    const char* symbol;
    int lo, hi; /* USA index range [lo, hi) */
    int delta;
};
// clang-format off
static const struct sis_shift k_pal_sis_shifts[] = {
    {"SIS_MenuData", 2, 0x7FFF, -2},
    {"SIS_ClearData", 2, 0x7FFF, -2},
    /* Rule and name-entry text; the header above 74 is composed in code. */
    {"SIS_SelCharData", 28, 74, -2},
    {"SIS_ToyData", 3, 298, -2},          /* trophy names, id + 3 */
    {"SIS_ToyData", 302, 0x7FFF, -9},     /* list counters, digits, messages */
    {"SIS_ToyDataExp", 3, 297, -2},       /* descriptions, id + 3 */
    {"SIS_ToyDataExp", 297, 591, -3},     /* game of origin, id + 297 */
    {"SIS_ToyDataExp", 591, 0x7FFF, -4},  /* platform / Smash move, id + 591 */
};
// clang-format on

int pc_region_sis_index(const char* symbol, int idx) {
    if (!pc_region_pal || symbol == NULL) {
        return idx;
    }
    for (size_t i = 0; i < sizeof k_pal_sis_shifts / sizeof k_pal_sis_shifts[0]; i++) {
        const struct sis_shift* s = &k_pal_sis_shifts[i];
        if (strcmp(s->symbol, symbol) == 0 && idx >= s->lo && idx < s->hi) {
            return idx + s->delta;
        }
    }
    return idx;
}
