/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "custom_stage.h"
#include "stage_builder_config.h"

/* The full builder selects its authored packages through the console catalog.
 * Keep the connection content digest API shared with the direct-play launcher. */
const PcCustomStage* pc_custom_stage_get(void) { return NULL; }
const char* pc_custom_stage_name(void) { return "Stage Builder"; }
void pc_custom_stage_digest(uint8_t out[20]) { pc_builder_config_digest(out); }
void pc_custom_stage_prepare_archive(void) {}
