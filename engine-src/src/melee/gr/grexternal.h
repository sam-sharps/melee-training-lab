#ifndef MELEE_GR_GREXTERNAL_H
#define MELEE_GR_GREXTERNAL_H

#include <Runtime/platform.h>

#include <melee/gr/forward.h>
#include <melee/gr/types.h>

#include <sysdolphin/baselib/forward.h>

#if MELEE_STAGE_BUILDER_MOD
enum {
    GR_EXTERNAL_STAGE_NONE = 0,
    GR_EXTERNAL_STAGE_AKANEIA_HYRULE64 = 1,
    GR_EXTERNAL_STAGE_AKANEIA_VILLAGE = 2,
    GR_EXTERNAL_STAGE_AKANEIA_PEACHS_CASTLE64 = 3,
    GR_EXTERNAL_STAGE_AKANEIA_METAL_CAVERN = 4,
    GR_EXTERNAL_STAGE_AKANEIA_DELFINO_PLAZA = 5,
    GR_EXTERNAL_STAGE_AKANEIA_SECTOR_Z = 6,
    GR_EXTERNAL_STAGE_AKANEIA_PLANET_ZEBES64 = 7,
    GR_EXTERNAL_STAGE_AKANEIA_GAMECUBE = 8,
    GR_EXTERNAL_STAGE_AKANEIA_FICHINA = 9,
    GR_EXTERNAL_STAGE_MEX_DESCRIPTOR = 10,
    GR_EXTERNAL_STAGE_ADDRESS_REMAP_MAX = 512,
    GR_EXTERNAL_STAGE_ADDRESS_DELTA_MAX = 128,
    GR_EXTERNAL_STAGE_MEX_MAP_CALLBACK_MAX = 64,
};

enum {
    GR_EXTERNAL_RUNTIME_INACTIVE = 0,
    GR_EXTERNAL_RUNTIME_PREPARED = 1,
    GR_EXTERNAL_RUNTIME_ARCHIVE_VALIDATED = 2,
    GR_EXTERNAL_RUNTIME_FUNCTIONS_RELOCATED = 3,
    GR_EXTERNAL_RUNTIME_CONFIGURED = 4,
    GR_EXTERNAL_RUNTIME_GROUND_REQUESTED = 5,
};

enum {
    GR_EXTERNAL_MEX_SOURCE_NONE = 0,
    GR_EXTERNAL_MEX_SOURCE_BEYOND_MELEE = 1,
    GR_EXTERNAL_MEX_SOURCE_CUSTOM_PATH = 0xFF,
};

enum {
    GR_EXTERNAL_MEX_MAP_CALLBACK_MODE_NONE = 0,
    GR_EXTERNAL_MEX_MAP_CALLBACK_MODE_ARCHIVE = 1,
    GR_EXTERNAL_MEX_MAP_CALLBACK_MODE_DIRECT_REMAP = 2,
};

enum {
    GR_EXTERNAL_MEX_CALLBACK_FAMILY_NONE = 0,
    GR_EXTERNAL_MEX_CALLBACK_FAMILY_TSEAK = 1,
    GR_EXTERNAL_MEX_CALLBACK_FAMILY_TCAPTAIN = 2,
    GR_EXTERNAL_MEX_CALLBACK_FAMILY_TPIKACHU = 3,
    GR_EXTERNAL_MEX_CALLBACK_FAMILY_GREENS = 4,
    GR_EXTERNAL_MEX_CALLBACK_FAMILY_TDONKEY = 5,
    GR_EXTERNAL_MEX_CALLBACK_FAMILY_STORY = 6,
    GR_EXTERNAL_MEX_CALLBACK_FAMILY_LAST = 7,
    GR_EXTERNAL_MEX_CALLBACK_FAMILY_BATTLE = 8,
    GR_EXTERNAL_MEX_CALLBACK_FAMILY_OLDPUPUPU = 9,
    GR_EXTERNAL_MEX_CALLBACK_FAMILY_OLDYOSHI = 10,
    GR_EXTERNAL_MEX_CALLBACK_FAMILY_INISHIE1 = 11,
};

enum {
    GR_EXTERNAL_FAILURE_NONE = 0,
    GR_EXTERNAL_FAILURE_STAGE_ARCHIVE_MISSING = 1,
    GR_EXTERNAL_FAILURE_HOST_DATA_MISSING = 2,
    GR_EXTERNAL_FAILURE_HOST_STAGE_MISMATCH = 3,
    GR_EXTERNAL_FAILURE_MAP_HEAD_INVALID = 4,
    GR_EXTERNAL_FAILURE_GR_FUNCTION_MISSING = 5,
    GR_EXTERNAL_FAILURE_GR_FUNCTION_INVALID = 6,
    GR_EXTERNAL_FAILURE_ITEM_FUNCTION_INVALID = 7,
    GR_EXTERNAL_FAILURE_STAGE_PARAM_MISSING = 8,
    GR_EXTERNAL_FAILURE_PLAYLIST_MISSING = 9,
    GR_EXTERNAL_FAILURE_MEX_SOURCE_MISSING = 10,
    GR_EXTERNAL_FAILURE_MEX_PATH_INVALID = 11,
    GR_EXTERNAL_FAILURE_MEX_FILE_MISSING = 12,
    GR_EXTERNAL_FAILURE_MEX_FILE_INVALID = 13,
    GR_EXTERNAL_FAILURE_MEX_DATA_MISSING = 14,
    GR_EXTERNAL_FAILURE_MEX_METADATA_INVALID = 15,
    GR_EXTERNAL_FAILURE_MEX_STAGE_ID_INVALID = 16,
    GR_EXTERNAL_FAILURE_MEX_DESCRIPTOR_MISSING = 17,
    GR_EXTERNAL_FAILURE_MEX_DESCRIPTOR_INVALID = 18,
    GR_EXTERNAL_FAILURE_MEX_CALLBACK_FAMILY_UNSUPPORTED = 19,
    GR_EXTERNAL_FAILURE_MEX_CALLBACK_UNMAPPED = 20,
    GR_EXTERNAL_FAILURE_MEX_MAP_CALLBACKS_INVALID = 21,
    GR_EXTERNAL_FAILURE_MEX_MOVING_COLLISION_INVALID = 22,
    GR_EXTERNAL_FAILURE_MEX_STAGE_FILENAME_MISSING = 23,
    GR_EXTERNAL_FAILURE_MEX_STAGE_FILENAME_MISMATCH = 24,
    GR_EXTERNAL_FAILURE_MEX_MAP_CALLBACK_TABLE_UNMAPPED = 25,
};

enum {
    GR_EXTERNAL_LIFECYCLE_INACTIVE = 0,
    GR_EXTERNAL_LIFECYCLE_ON_INIT_ENTERED = 1,
    GR_EXTERNAL_LIFECYCLE_ON_INIT_RETURNED = 2,
    GR_EXTERNAL_LIFECYCLE_ON_LOAD_ENTERED = 3,
    GR_EXTERNAL_LIFECYCLE_ON_LOAD_RETURNED = 4,
    GR_EXTERNAL_LIFECYCLE_ON_START_ENTERED = 5,
    GR_EXTERNAL_LIFECYCLE_ON_START_RETURNED = 6,
    GR_EXTERNAL_LIFECYCLE_CAMERA_READY = 10,
    GR_EXTERNAL_LIFECYCLE_MATCH_SYSTEMS_READY = 11,
    GR_EXTERNAL_LIFECYCLE_INTERFACE_READY = 12,
    GR_EXTERNAL_LIFECYCLE_BACKGROUND_FLASH_READY = 13,
    GR_EXTERNAL_LIFECYCLE_RULE_CALLBACK_READY = 14,
    GR_EXTERNAL_LIFECYCLE_MATCH_CONTROLLER_READY = 15,
    GR_EXTERNAL_LIFECYCLE_MUSIC_ENTERED = 16,
    GR_EXTERNAL_LIFECYCLE_MUSIC_RETURNED = 17,
    GR_EXTERNAL_LIFECYCLE_MATCH_INIT_RETURNED = 18,
};

extern u16 grExternalStageAddressRemapCount;
extern u8 grExternalStageAddressDeltaCount;
extern u32 grExternalStageVanillaAddressByIndex
    [GR_EXTERNAL_STAGE_ADDRESS_REMAP_MAX];
extern u8 grExternalStageAddressDeltaIndexByIndex
    [GR_EXTERNAL_STAGE_ADDRESS_REMAP_MAX];
extern s32
    grExternalStageAddressDeltaByIndex[GR_EXTERNAL_STAGE_ADDRESS_DELTA_MAX];
extern u8 grExternalStageRuntimeKind;
extern u8 grExternalStageRuntimeLoadStatus;
extern u8 grExternalStageRuntimeFailureReason;
extern u32 grExternalStageRuntimeArchive;
extern u32 grExternalStageRuntimeHostData;
extern s16 grExternalStageRuntimeHostStageId;
extern s16 grExternalStageRuntimeConfiguredMapCount;
extern s16 grExternalStageRuntimeGroundMapCount;
extern s16 grExternalStageRuntimeGroundCreateCount;
extern s16 grExternalStageRuntimeLastMapId;
extern u32 grExternalStageRuntimeMapHead;
extern u32 grExternalStageRuntimeLastGroundGObj;
extern u16 grExternalStageRuntimeFactoryRemapCount;
extern u32 grExternalStageRuntimeFactoryAddress;
extern u32 grExternalStageRuntimeFactoryPatchAddress;
extern u32 grExternalStageRuntimeFactoryInstruction;
extern u16 grExternalStageRuntimeObjectAttachCount;
extern u8 grExternalStageRuntimeObjectExistingKind;
extern u8 grExternalStageRuntimeObjectRequestedKind;
extern u32 grExternalStageRuntimeObjectGObj;
extern u32 grExternalStageRuntimeObjectAddress;
extern u8 grExternalStageRuntimeLifecycleStatus;
extern u32 grExternalStageRuntimeLifecycleCallback;
extern u16 grExternalStageRuntimeDamageHazardRegisterCount;
extern u32 grExternalStageRuntimeDamageHazardGround;
extern u32 grExternalStageRuntimeDamageHazardCallback;
extern u32 grExternalStageRuntimeDamageHazardCallCount;
extern u32 grExternalStageRuntimeDamageHazardActiveCount;
extern u32 grExternalStageRuntimeStageSfxCallCount;
extern s32 grExternalStageRuntimeLastStageSfxId;
extern u32 grExternalStageRuntimeBridgedStageSfxCount;
extern u32 grExternalStageRuntimeActorProcCallCount;
extern u32 grExternalStageRuntimeActorSanitizeCount;
extern u32 grExternalStageRuntimeActorQuarantineCount;
extern u32 grExternalStageRuntimeActorBindingCount;
extern u32 grExternalStageRuntimeActorBindingMissCount;
extern u32 grExternalStageRuntimeActorBindingReleaseCount;
extern s16 grExternalStageRuntimeLastSanitizedMapId;
extern s16 grExternalStageRuntimeLastQuarantinedMapId;
extern u32 grExternalStageRuntimeQuarantinedMapMask;
extern u32 grExternalStageRuntimeQuarantinedMapMaskHigh;
extern u8 grExternalStageRuntimeMexSourceKind;
extern u16 grExternalStageRuntimeMexInternalId;
extern u8 grExternalStageRuntimeMexCallbackFamily;
extern u32 grExternalStageRuntimeMexCompanionPath;
extern u32 grExternalStageRuntimeMexSourceStageFilename;
extern u32 grExternalStageRuntimeMexCompanionArchive;
extern u32 grExternalStageRuntimeMexData;
extern u32 grExternalStageRuntimeMexDescriptor;
extern u8 grExternalStageRuntimeMexMapCallbackMode;
extern u32 grExternalStageRuntimeMexMapCallbacks;
extern u32 grExternalStageRuntimeMexResolvedMapCallbacks;
extern s16 grExternalStageRuntimeMexMapCallbackCount;
extern u32 grExternalStageRuntimeMexMovingCollision;
extern s16 grExternalStageRuntimeMexMovingCollisionCount;
extern u16 grExternalStageRuntimeMexDirectCallbackCount;
extern u16 grExternalStageRuntimeMexRemappedCallbackCount;
extern u32 grExternalStageRuntimeMexUnmappedCallback;

void grExternalStagePrepare(u8 kind, GrKind expected_host_stage_id,
                            u8 mex_source_kind, u16 mex_internal_stage_id,
                            const char* mex_companion_path,
                            const char* mex_source_stage_filename);
bool grExternalStageNativeKindSupported(u8 kind);
void grExternalStageNativeVillagePlaylist(s32 time_of_day, s32 event, u32 held);
void grExternalStageNativePlaySfx(s32 sound_id);
void grExternalStageNativeRegisterDamageHazard(Ground_GObj* ground, u32 type,
                                               void* callback);
u8 grExternalStageGetPendingKind(void);
bool grExternalStageUsesMexDescriptor(void);
s32 grExternalStageGetMapGObjCount(void);
StageCallbacks* grExternalStageGetMapCallbacks(
    s32 map_id, StageCallbacks* fallback_callbacks, s32 fallback_count);
StageData* grExternalStageConfigureArchive(HSD_Archive* archive,
                                           StageData* host_stage_data,
                                           char* original_data_path);
StageData* grExternalStageGetRuntimeData(GrKind stage_id);
StageData* grExternalStageGetActiveRuntimeData(void);
void grExternalStageInitDefaultStageParams(void* params);
void grExternalStageFinishLoad(void);
bool grExternalStageChooseBgm(s32* bgm_id);
const char* grExternalStageGetBgmPath(s32 bgm_id);
bool grExternalStagePlayBgm(s32 bgm_id);
bool grExternalStagePlayAnyBgm(s32 bgm_id);
void grExternalStageObserveGroundCreate(s32 map_id, UnkStageDat* map_head,
                                        HSD_GObj* gobj);
void grExternalStageObserveGroundResult(HSD_GObj* gobj);
void grExternalStageObserveObjectAttach(HSD_GObj* gobj, u8 requested_kind,
                                        void* object);
void grExternalStageObserveLifecycle(u8 status, void* callback);
#endif

#endif
