#ifndef MELEE_MN_MNSTAGEPREVIEW_H
#define MELEE_MN_MNSTAGEPREVIEW_H
#include <Runtime/platform.h>
#if MELEE_STAGE_BUILDER_MOD
#define MN_STAGE_PREVIEW_WIDTH 64
#define MN_STAGE_PREVIEW_HEIGHT 56
/* Read-only package/card thumbnail cache. Never selects or activates a stage. */
const u16* mnStagePreviewTexture(u16 package_index, u32 logical_id);
void mnStagePreviewReset(void);
#endif
#endif
