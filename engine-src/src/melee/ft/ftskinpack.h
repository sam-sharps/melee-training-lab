#ifndef MELEE_FT_SKIN_PACK_H
#define MELEE_FT_SKIN_PACK_H

#include <melee/ft/forward.h>

/* Extra costumes have their own archive/cache slot. Their retail base color
 * remains explicit: gameplay/model tables and shared menu atlases are not
 * extended merely because a cosmetic archive is installed. */
typedef struct FtSkinPack {
    int character;
    int fighter;
    int first_costume;
    int color_count;
    int base_color;
    const char* name;
    const char* portrait_symbol;
    int animelee;
} FtSkinPack;

static const FtSkinPack ftSkinPacks[] = {
    { CKind_Captain, Ft_Kind_Captain, 6, 6, 0, "Goku",
      "dbz_ca_goku_%d_portrait", 0 },
    { CKind_Falco, Ft_Kind_Falco, 4, 1, 0, "Pink Jacket",
      "falco_pink_jacket_portrait", 0 },
    { CKind_Mars, Ft_Kind_Mars, 5, 1, 0, "Rengoku",
      "marth_rengoku_portrait", 0 },
    { CKind_Mars, Ft_Kind_Mars, 6, 1, 0, "Levi", "marth_levi_portrait", 0 },
    { CKind_Mario, Ft_Kind_Mario, 5, 5, 0, "Animelee", "animelee_mr_%d_portrait", 1 },
    { CKind_Fox, Ft_Kind_Fox, 4, 4, 0, "Animelee", "animelee_fx_%d_portrait", 1 },
    { CKind_Captain, Ft_Kind_Captain, 12, 6, 0, "Animelee", "animelee_ca_%d_portrait", 1 },
    { CKind_Donkey, Ft_Kind_Donkey, 5, 5, 0, "Animelee", "animelee_dk_%d_portrait", 1 },
    { CKind_Kirby, Ft_Kind_Kirby, 6, 6, 0, "Animelee", "animelee_kb_%d_portrait", 1 },
    { CKind_Koopa, Ft_Kind_Koopa, 4, 4, 0, "Animelee", "animelee_kp_%d_portrait", 1 },
    { CKind_Link, Ft_Kind_Link, 5, 5, 0, "Animelee", "animelee_lk_%d_portrait", 1 },
    { CKind_Seak, Ft_Kind_Seak, 5, 5, 0, "Animelee", "animelee_sk_%d_portrait", 1 },
    { CKind_Ness, Ft_Kind_Ness, 4, 4, 0, "Animelee", "animelee_ns_%d_portrait", 1 },
    { CKind_Peach, Ft_Kind_Peach, 5, 5, 0, "Animelee", "animelee_pe_%d_portrait", 1 },
    { CKind_PopoNana, Ft_Kind_Popo, 4, 4, 0, "Animelee", "animelee_pp_%d_portrait", 1 },
    { -1, Ft_Kind_Nana, 4, 4, 0, "Animelee", "animelee_nn_%d_portrait", 1 },
    { CKind_Pikachu, Ft_Kind_Pikachu, 4, 4, 0, "Animelee", "animelee_pk_%d_portrait", 1 },
    { CKind_Samus, Ft_Kind_Samus, 5, 5, 0, "Animelee", "animelee_ss_%d_portrait", 1 },
    { CKind_Yoshi, Ft_Kind_Yoshi, 6, 6, 0, "Animelee", "animelee_ys_%d_portrait", 1 },
    { CKind_Purin, Ft_Kind_Purin, 5, 5, 0, "Animelee", "animelee_pr_%d_portrait", 1 },
    { CKind_Mewtwo, Ft_Kind_Mewtwo, 4, 4, 0, "Animelee", "animelee_mt_%d_portrait", 1 },
    { CKind_Luigi, Ft_Kind_Luigi, 4, 4, 0, "Animelee", "animelee_lg_%d_portrait", 1 },
    { CKind_Mars, Ft_Kind_Mars, 7, 5, 0, "Animelee", "animelee_ms_%d_portrait", 1 },
    { CKind_Zelda, Ft_Kind_Zelda, 5, 5, 0, "Animelee", "animelee_zd_%d_portrait", 1 },
    { CKind_CLink, Ft_Kind_CLink, 5, 5, 0, "Animelee", "animelee_cl_%d_portrait", 1 },
    { CKind_DrMario, Ft_Kind_DrMario, 5, 5, 0, "Animelee", "animelee_dr_%d_portrait", 1 },
    { CKind_Falco, Ft_Kind_Falco, 5, 4, 0, "Animelee", "animelee_fc_%d_portrait", 1 },
    { CKind_Pichu, Ft_Kind_Pichu, 4, 4, 0, "Animelee", "animelee_pc_%d_portrait", 1 },
    { CKind_Ganon, Ft_Kind_Ganon, 5, 5, 0, "Animelee", "animelee_gn_%d_portrait", 1 },
    { CKind_Emblem, Ft_Kind_Emblem, 5, 5, 0, "Animelee", "animelee_fe_%d_portrait", 1 },
    /* DBZ appearances are independent packs, available with either theme. */
    { CKind_Fox, Ft_Kind_Fox, 8, 4, 0, "Goku",
      "dbz_fx_goku_%d_portrait", 0 },
    { CKind_Fox, Ft_Kind_Fox, 12, 4, 0, "Goku Halo",
      "dbz_fx_goku_halo_%d_portrait", 0 },
    { CKind_Fox, Ft_Kind_Fox, 16, 4, 0, "Vegito",
      "dbz_fx_vegito_%d_portrait", 0 },
    { CKind_Fox, Ft_Kind_Fox, 20, 4, 0, "Vegito Halo",
      "dbz_fx_vegito_halo_%d_portrait", 0 },
    { CKind_Fox, Ft_Kind_Fox, 24, 4, 0, "Goku Black",
      "dbz_fx_black_%d_portrait", 0 },
    { CKind_Fox, Ft_Kind_Fox, 28, 4, 0, "Goku Black Halo",
      "dbz_fx_black_halo_%d_portrait", 0 },
    { CKind_Falco, Ft_Kind_Falco, 9, 4, 0, "Vegeta",
      "dbz_fc_vegeta_%d_portrait", 0 },
    { CKind_Falco, Ft_Kind_Falco, 13, 4, 0, "Vegeta Scouter",
      "dbz_fc_scouter_%d_portrait", 0 },
    { CKind_Mars, Ft_Kind_Mars, 12, 5, 0, "Future Trunks",
      "dbz_ms_trunks_%d_portrait", 0 },
    { CKind_Seak, Ft_Kind_Seak, 10, 5, 0, "Android 18",
      "dbz_sk_android18_%d_portrait", 0 },
    { CKind_Zelda, Ft_Kind_Seak, 10, 5, 0, "Android 18",
      "dbz_sk_android18_%d_portrait", 0 },
    { CKind_Captain, Ft_Kind_Captain, 18, 6, 0, "Drip Goku",
      "dbz_ca_drip_%d_portrait", 0 },
    { CKind_Captain, Ft_Kind_Captain, 24, 6, 0, "Goku Halo",
      "dbz_ca_goku_halo_%d_portrait", 0 },
    { CKind_Ganon, Ft_Kind_Ganon, 10, 4, 0, "Piccolo",
      "dbz_gn_piccolo_%d_portrait", 0 },
    { CKind_Ganon, Ft_Kind_Ganon, 14, 1, 4, "Postboy Piccolo",
      "dbz_gn_postboy_%d_portrait", 0 },
    { CKind_Purin, Ft_Kind_Purin, 10, 5, 0, "Buu",
      "dbz_pr_buu_%d_portrait", 0 },
    { CKind_Ness, Ft_Kind_Ness, 8, 4, 0, "Kid Goku",
      "dbz_ns_kidgoku_%d_portrait", 0 },
    /* Zelda is the unskinned transformation partner for Android 18. */
    { -2, Ft_Kind_Zelda, 10, 5, 0, "Android 18", 0, 0 },

};

static inline const FtSkinPack* ftSkinPack_Find(int character, int costume)
{
    unsigned int i;
    for (i = 0; i < sizeof(ftSkinPacks) / sizeof(ftSkinPacks[0]); i++) {
        const FtSkinPack* pack = &ftSkinPacks[i];
        if (pack->character == character && costume >= pack->first_costume &&
            costume < pack->first_costume + pack->color_count)
        {
            return pack;
        }
    }
    return 0;
}

/* Zelda shares a CSS tile with Sheik. A pack for Sheik explicitly selects
 * that fighter at match entry, while the saved CSS character stays Zelda. */
static inline int ftSkinPack_StartCharacter(int character, int costume)
{
    const FtSkinPack* pack = ftSkinPack_Find(character, costume);
    return character == CKind_Zelda && pack != 0 &&
                   pack->fighter == Ft_Kind_Seak ? CKind_Seak : character;
}

static inline int ftSkinPack_BaseColor(int character, int costume)
{
    const FtSkinPack* pack = ftSkinPack_Find(character, costume);
    return pack ? pack->base_color + costume - pack->first_costume : costume;
}

static inline int ftSkinPack_ModelColor(int fighter, int costume)
{
    unsigned int i;
    for (i = 0; i < sizeof(ftSkinPacks) / sizeof(ftSkinPacks[0]); i++) {
        const FtSkinPack* pack = &ftSkinPacks[i];
        if (pack->fighter == fighter && costume >= pack->first_costume &&
            costume < pack->first_costume + pack->color_count)
        {
            return pack->base_color + costume - pack->first_costume;
        }
    }
    return costume;
}

static inline const FtSkinPack* ftSkinPack_Animelee(int character)
{
    unsigned int i;
    for (i = 0; i < sizeof(ftSkinPacks) / sizeof(ftSkinPacks[0]); i++) {
        if (ftSkinPacks[i].character == character && ftSkinPacks[i].animelee)
            return &ftSkinPacks[i];
    }
    return 0;
}

/* Applying a changed mode never replaces an independent manual pack. */
static inline int ftSkinPack_Reconcile(int character, int costume,
                                       int enabled, int apply_default)
{
    const FtSkinPack* pack = ftSkinPack_Find(character, costume);
    if (pack != 0) {
        return pack->animelee && !enabled ?
            ftSkinPack_BaseColor(character, costume) : costume;
    }
    pack = ftSkinPack_Animelee(character);
    if (enabled && apply_default && pack != 0 && costume >= pack->base_color &&
        costume < pack->base_color + pack->color_count)
        return pack->first_costume + costume - pack->base_color;
    return costume;
}

static inline int ftSkinPack_Index(int character, int costume)
{
    unsigned int i;
    int index = 0;
    const FtSkinPack* selected = ftSkinPack_Find(character, costume);
    for (i = 0; i < sizeof(ftSkinPacks) / sizeof(ftSkinPacks[0]); i++) {
        if (ftSkinPacks[i].character != character) continue;
        ++index;
        if (&ftSkinPacks[i] == selected) return index;
    }
    return 0;
}

static inline int ftSkinPack_TeamCostume(int character, int costume, int color)
{
    const FtSkinPack* pack = ftSkinPack_Find(character, costume);
    if (pack == 0) return color;
    if (pack->color_count == 1) return costume;
    if (color >= pack->base_color && color < pack->base_color + pack->color_count)
        return pack->first_costume + color - pack->base_color;
    return costume;
}

static inline int ftSkinPack_CyclePack(int character, int costume, int direction,
                                      int animelee_enabled)
{
    int i, current = -1, count = 0;
    int indices[sizeof(ftSkinPacks) / sizeof(ftSkinPacks[0])];
    for (i = 0; i < (int) (sizeof(ftSkinPacks) / sizeof(ftSkinPacks[0])); i++) {
        if (ftSkinPacks[i].character == character &&
            (!ftSkinPacks[i].animelee || animelee_enabled)) {
            indices[count] = i;
            if (ftSkinPack_Find(character, costume) == &ftSkinPacks[i]) {
                current = count;
            }
            count++;
        }
    }
    if (!count) return costume;
    current = (current + 1 + (direction > 0 ? 1 : count)) % (count + 1);
    if (current) {
        const FtSkinPack* next = &ftSkinPacks[indices[current - 1]];
        int color = ftSkinPack_BaseColor(character, costume) - next->base_color;
        return next->first_costume +
            (color >= 0 && color < next->color_count ? color : 0);
    }
    return ftSkinPack_BaseColor(character, costume);
}

/* Search once within the active pack. A one-color pack may be shared; when
 * all colors are occupied, retain the requested color instead of hanging. */
static inline int ftSkinPack_CycleColor(int character, int costume,
                                       int original_count, int direction,
                                       unsigned int occupied)
{
    const FtSkinPack* pack = ftSkinPack_Find(character, costume);
    int first = pack ? pack->first_costume : 0;
    int count = pack ? pack->color_count : original_count;
    int candidate, i;
    if (count <= 0 || count > 32) return costume;
    if (costume < first || costume >= first + count) costume = first;
    candidate = costume;
    for (i = 0; i < count; i++) {
        candidate = first + (candidate - first +
                             (direction > 0 ? 1 : count - 1)) % count;
        if (!(occupied & (1U << (candidate - first)))) return candidate;
    }
    return costume;
}

#endif
