#ifndef PC_CATALOG_TRACE_H
#define PC_CATALOG_TRACE_H
#include <stdbool.h>
#include <stdint.h>
/* Opt-in, host-side observations. No simulation state or controller writes. */
bool pc_catalog_trace_enabled(void);
void pc_catalog_trace_log(const char* format, ...);
bool pc_catalog_trace_page_due(int page, unsigned revision);
void pc_catalog_trace_commit(int page, int slot, unsigned logical_id,
    int parent_asset, int resolved_asset, int load_id, bool random_stage,
    bool random_skin);
void pc_catalog_trace_draw(int scene, uint32_t updates, uint32_t draws);
#endif
