#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct PcBuilderBinding {
    const char* name;
    volatile void* data;
    size_t size;
    unsigned width;
} PcBuilderBinding;

void pc_builder_config_digest(uint8_t out[20]);
uint64_t pc_builder_expected_iso(uint8_t sha1_out[20]);
bool pc_builder_apply_sss_ids(const unsigned char* ids, size_t size);

const PcBuilderBinding* pc_builder_bindings_stage(size_t* count);
const PcBuilderBinding* pc_builder_bindings_mnstagesel(size_t* count);
const PcBuilderBinding* pc_builder_bindings_grcustommeta(size_t* count);
const PcBuilderBinding* pc_builder_bindings_grcustommusic(size_t* count);
#ifdef __cplusplus
}
#endif
