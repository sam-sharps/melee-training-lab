/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_CUSTOM_STAGE_H
#define PC_CUSTOM_STAGE_H
#include "custom_stage_format.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Main-thread initialization, then immutable for the process lifetime. An
 * invalid explicitly selected pack fails closed; NULL/empty means disabled. */
const PcCustomStage* pc_custom_stage_get(void);
const char* pc_custom_stage_name(void);
void pc_custom_stage_digest(uint8_t out[20]);
void pc_custom_stage_prepare_archive(void);
#ifdef __cplusplus
}
#endif
#endif
