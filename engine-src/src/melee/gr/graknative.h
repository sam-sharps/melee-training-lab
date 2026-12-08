#ifndef MELEE_GR_GRAKNATIVE_H
#define MELEE_GR_GRAKNATIVE_H

#include <melee/gr/types.h>
#include <melee/gm/forward.h>
#include <melee/it/kinds/types.h>
#include <sysdolphin/baselib/forward.h>

#if defined(TARGET_PC) && MELEE_STAGE_BUILDER_MOD
/* Native translations of the exact embedded Akaneia stage modules. Archive
 * data remains big-endian; callbacks and runtime objects use the host ABI. */
void grExternalStageNativeDate(datetime* date);
u32 grExternalStageNativeHeldButtons(void);
u32 grExternalStageNativeStateHash(void);
u32 grAkZebesStateHash(u32 h);
u32 grAkDelfinoStateHash(u32 h);
u32 grAkHyruleStateHash(u32 h);
u32 grAkPeachStateHash(u32 h);
u32 grAkVillageStateHash(u32 h);
u32 grAkSectorStateHash(u32 h);
u32 grAkFichinaStateHash(u32 h);
u32 grAkGamecubeStateHash(u32 h);
bool grAkNativeConfigure(u8 kind, HSD_Archive* archive,
                         const StageData* host, StageData* out);
bool grAkNativeKindSupported(u8 kind);
s32 grAkNativeMapCallbackCount(u8 kind);
StageData* grAkMetalConfigure(const StageData* host);
StageData* grAkPeachConfigure(const StageData* host);
const ItemLogicTable* grAkPeachItemLogic(void);
StageData* grAkZebesConfigure(const StageData* host);
StageData* grAkHyruleConfigure(const StageData* host);
const ItemLogicTable* grAkHyruleItemLogic(void);
StageData* grAkDelfinoConfigure(const StageData* host);
StageData* grAkSectorConfigure(const StageData* host);
const ItemLogicTable* grAkSectorItemLogic(void);
StageData* grAkFichinaConfigure(const StageData* host);
StageData* grAkVillageConfigure(const StageData* host);
StageData* grAkGamecubeConfigure(const StageData* host);

#endif
#endif
