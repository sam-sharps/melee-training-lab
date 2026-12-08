/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_CUSTOM_STAGE_FORMAT_H
#define PC_CUSTOM_STAGE_FORMAT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Immutable decoded view. Disk scalars are explicitly decoded, never cast to
 * host structs; the same parser is used on ARM64 and MinGW x64. */
typedef struct PcCustomStage {
    const uint8_t* package;
    size_t package_size;
    const uint8_t* dat;
    size_t dat_size;
    uint16_t count[9];
    uint32_t offset[12];
    char name[96];
} PcCustomStage;
uint16_t pc_stage_u16(const uint8_t* p);
uint32_t pc_stage_u32(const uint8_t* p);
float pc_stage_f32(const uint8_t* p);
bool pc_custom_stage_parse(const uint8_t* data, size_t size, PcCustomStage* out,
                           char* error, size_t error_size);
#endif
