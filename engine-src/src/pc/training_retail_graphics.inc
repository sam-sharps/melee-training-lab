/* These images and display lists live in main.dol in retail Melee 1.02.
 * Offsets refer to that executable inside the already verified disc. */
extern u16 grPu_803E6E20[1024];
extern u8 HSD_DebugLineGlyphs[616];
extern u8 lbColl_SpherePositions[416];
extern u8 lbColl_SphereNormals[416];
extern u8 lbColl_SphereDisplayList[288];
extern u8 lbColl_CylinderPositions[128];
extern u8 lbColl_UnknownData[160];
extern u8 lbColl_CylinderNormals[96];
extern u8 lbColl_CylinderDisplayList[160];

static bool load_retail_graphics(const u8* dol, size_t length) {
    static const struct { size_t offset, bytes; unsigned width; void* dest; } fields[] = {
        {0x3E3E20, sizeof(grPu_803E6E20), 2, grPu_803E6E20},
        {0x405630, sizeof(HSD_DebugLineGlyphs), 1, HSD_DebugLineGlyphs},
        {0x3B6940, sizeof(lbColl_SpherePositions), 1, lbColl_SpherePositions},
        {0x3B6AE0, sizeof(lbColl_SphereNormals), 1, lbColl_SphereNormals},
        {0x3B6C80, sizeof(lbColl_SphereDisplayList), 1, lbColl_SphereDisplayList},
        {0x3B6DA0, sizeof(lbColl_CylinderPositions), 1, lbColl_CylinderPositions},
        {0x3B6E20, sizeof(lbColl_UnknownData), 1, lbColl_UnknownData},
        {0x3B6EC0, sizeof(lbColl_CylinderNormals), 1, lbColl_CylinderNormals},
        {0x3B6F20, sizeof(lbColl_CylinderDisplayList), 1, lbColl_CylinderDisplayList},
        {0x409680, 576, 1, HSD_SisLib_8040C680},
        {0x4098C0, 576, 1, lbl_8040C8C0},
        {0x409B00, 576, 1, HSD_SisLib_8040CB00},
        {0x4058B8, 7168, 1, HSD_DebugFontAtlas},
        {0x409D40, 146944, 1, HSD_SisLib_FontAtlas},
    };
    for (size_t n = 0; n < sizeof(fields) / sizeof(fields[0]); ++n) {
        const size_t offset = fields[n].offset, bytes = fields[n].bytes;
        if (offset > length || bytes > length - offset) return false;
        const u8* src = dol + offset;
        if (fields[n].width == 1) {
            memcpy(fields[n].dest, src, bytes);
        } else {
            u16* values = fields[n].dest;
            for (size_t j = 0; j < bytes / 2; ++j) {
                values[j] = ((u16)src[j * 2] << 8) | src[j * 2 + 1];
            }
        }
    }
    return true;
}
