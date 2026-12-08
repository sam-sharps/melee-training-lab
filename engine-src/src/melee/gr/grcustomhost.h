#ifndef MELEE_GR_GRCUSTOMHOST_H
#define MELEE_GR_GRCUSTOMHOST_H

#include <melee/gr/types.h>

extern StageData grCustomHost_StageData;
extern s32 grCustomHostPhysicalStageId;

void grCustomHost_ConfigurePhysicalStage(GrKind physical_stage_id,
                                         StageData* physical_stage_data);

#endif
