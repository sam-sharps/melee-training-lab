/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "custom_stage_format.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

uint16_t pc_stage_u16(const uint8_t* p) { return (uint16_t)((p[0] << 8) | p[1]); }
uint32_t pc_stage_u32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
float pc_stage_f32(const uint8_t* p) {
    uint32_t bits = pc_stage_u32(p); float value; memcpy(&value, &bits, 4); return value;
}
static bool fail(char* error, size_t size, const char* message) {
    if (error && size) snprintf(error, size, "%s", message);
    return false;
}
static bool finite_position(const uint8_t* p) {
    float value = pc_stage_f32(p);
    return isfinite(value) && value >= -10000.f && value <= 10000.f;
}
static const char* string_at(const PcCustomStage* s, uint32_t offset) {
    size_t bytes = s->offset[11] - s->offset[10];
    if (offset >= bytes) return NULL;
    const char* text = (const char*)s->package + s->offset[10] + offset;
    return memchr(text, 0, bytes - offset) ? text : NULL;
}
bool pc_custom_stage_parse(const uint8_t* data, size_t size, PcCustomStage* out,
                           char* error, size_t error_size) {
    PcCustomStage s = {0};
#define REQUIRE(test, message) do { if (!(test)) return fail(error, error_size, message); } while (0)
    REQUIRE(data && out && size >= 16, "truncated NMST header");
    REQUIRE(!memcmp(data, "NMST", 4) && pc_stage_u32(data + 4) == 1, "unsupported NMST version");
    s.package_size = pc_stage_u32(data + 8); s.dat_size = pc_stage_u32(data + 12);
    REQUIRE(s.package_size >= 84 && s.package_size <= 1024 * 1024 && s.dat_size >= 32 && s.dat_size <= 32 * 1024 * 1024, "invalid stage asset sizes");
    REQUIRE(s.package_size <= size - 16 && s.dat_size == size - 16 - s.package_size, "NMST length mismatch");
    s.package = data + 16; s.dat = s.package + s.package_size;
    const uint8_t* p = s.package;
    REQUIRE(!memcmp(p, "GRCS", 4) && pc_stage_u16(p + 4) == 5 && pc_stage_u16(p + 6) == 84 && pc_stage_u32(p + 8) == s.package_size, "expected a complete GRCS v5 package");
    for (int i = 0; i < 9; ++i) s.count[i] = pc_stage_u16(p + 12 + i * 2);
    REQUIRE(!pc_stage_u16(p + 30) && !pc_stage_u32(p + 32), "unsupported GRCS flags");
    REQUIRE(s.count[0] > 0 && s.count[0] <= 128 && s.count[2] > 0 && s.count[2] <= 2048 && s.count[3] > 0 && s.count[3] <= 1536, "collision capacity exceeded");
    REQUIRE(!s.count[4] && !s.count[5] && s.count[6] <= 4 && s.count[7] <= 4, "frozen runtime does not support motion or more than four spawn points");
    for (int i = 0; i < 12; ++i) {
        s.offset[i] = pc_stage_u32(p + 36 + i * 4);
        REQUIRE(s.offset[i] <= s.package_size && !(s.offset[i] & 3) && (!i || s.offset[i] >= s.offset[i - 1]), "invalid GRCS table offsets");
    }
    REQUIRE(s.offset[0] == 84 && s.offset[11] == s.package_size, "invalid GRCS extent");
    const unsigned stride[10] = {52,64,32,8,16,28,8,8,8,8};
    const unsigned counts[10] = {1,s.count[0],s.count[1],s.count[2],s.count[3],s.count[4],s.count[5],s.count[6],s.count[7],s.count[8]};
    for (int i = 0; i < 10; ++i)
        REQUIRE(s.offset[i + 1] - s.offset[i] == counts[i] * stride[i], "GRCS table size mismatch");
    const uint8_t* meta = p + s.offset[0];
    const char* base = string_at(&s, pc_stage_u32(meta + 8));
    const char* name = string_at(&s, pc_stage_u32(meta + 4));
    REQUIRE(base && !strcmp(base, "battlefield") && name && *name && strlen(name) < sizeof s.name, "expected a named Battlefield package");
    snprintf(s.name, sizeof s.name, "%s", name);
    for (int i = 0; i < 8; ++i) REQUIRE(finite_position(meta + 16 + i * 4), "invalid camera or blast bounds");
    for (int i = 0; i < 2; ++i) {
        const uint8_t* b = meta + 16 + i * 16;
        REQUIRE(pc_stage_f32(b) < pc_stage_f32(b + 4) && pc_stage_f32(b + 12) < pc_stage_f32(b + 8), "empty camera or blast bounds");
    }
    for (unsigned i = 0; i < s.count[0]; ++i) {
        const uint8_t* c = p + s.offset[1] + i * 64;
        REQUIRE(pc_stage_u16(c + 12) != 4 && !(pc_stage_u16(c + 14) & (0x40 | 0x80 | 0x400)) && pc_stage_u16(c + 22) == 0xffff, "editor, actor and moving components are not supported yet");
        REQUIRE(pc_stage_u16(c + 18) <= s.count[3] && pc_stage_u16(c + 20) <= s.count[3] - pc_stage_u16(c + 18), "invalid component collision range");
    }
    for (unsigned i = 0; i < s.count[2]; ++i)
        REQUIRE(finite_position(p + s.offset[3] + i * 8) && finite_position(p + s.offset[3] + i * 8 + 4), "invalid collision vertex");
    for (unsigned i = 0; i < s.count[3]; ++i) {
        const uint8_t* l = p + s.offset[4] + i * 16;
        unsigned kind = pc_stage_u16(l + 4) & 15;
        REQUIRE(pc_stage_u16(l) < s.count[2] && pc_stage_u16(l + 2) < s.count[2] && pc_stage_u16(l) != pc_stage_u16(l + 2), "invalid line vertices");
        REQUIRE(kind == 1 || kind == 2 || kind == 4 || kind == 8, "unsupported collision line kind");
        REQUIRE((pc_stage_u16(l + 6) & 255) < 20, "unsupported collision material");
        for (int j = 0; j < 2; ++j) { int neighbor = (int16_t)pc_stage_u16(l + 8 + j * 2); REQUIRE(neighbor == -1 || (neighbor >= 0 && neighbor < s.count[3]), "invalid collision adjacency"); }
        REQUIRE(pc_stage_u16(l + 12) == 0xffff || pc_stage_u16(l + 12) < s.count[0], "invalid collision owner");
    }
    for (unsigned kind = 0; kind < 2; ++kind)
        for (unsigned i = 0; i < s.count[6 + kind]; ++i)
            REQUIRE(finite_position(p + s.offset[7 + kind] + i * 8) && finite_position(p + s.offset[7 + kind] + i * 8 + 4), "invalid spawn point");
    REQUIRE(pc_stage_u32(s.dat) == s.dat_size && pc_stage_u32(s.dat + 4) <= s.dat_size - 32, "invalid visual DAT header");
    *out = s;
    if (error && error_size) error[0] = 0;
    return true;
#undef REQUIRE
}
