#include <melee/gr/grexternal.h>
#include "grcustomplatform.h"

#if MELEE_STAGE_BUILDER_MOD

#include <melee/ft/ftdevice.h>
#include <melee/gr/groldpupupu.h>
#ifdef TARGET_PC
#include <melee/gr/graknative.h>
#endif
#include <melee/gr/ground.h>
#include <melee/gr/stage.h>
#include <melee/gr/types.h>
#include <melee/it/forward.h>
#include <melee/it/it_3F2F.h>
#include <melee/it/types.h>
#include <melee/it/kinds/types.h>
#include <melee/lb/lbaudio_ax.h>
#include <melee/lb/lbdvd.h>
#include <melee/lb/lbfile.h>
#include <melee/lb/lbheap.h>

#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/memory.h>
#include <sysdolphin/baselib/random.h>
#include <dolphin/dvd.h>
#include <dolphin/os.h>
#include <string.h>

#define GR_EXTERNAL_MEX_CALLOC_ADDRESS 0x803D706C
#define GR_EXTERNAL_MEX_PLAY_STAGE_SFX_ADDRESS 0x803D7078
#define GR_EXTERNAL_MEX_GET_PLAYLIST_ADDRESS 0x803D707C
#define GR_EXTERNAL_MEX_GET_ITEM_ID_ADDRESS 0x803D708C
#define GR_EXTERNAL_MEX_GET_DATA_ADDRESS 0x803D7094
#define GR_EXTERNAL_AX_PLAY_SOUND_ADDRESS 0x8038CFF4
#define GR_EXTERNAL_REGISTER_DAMAGE_HAZARD_ADDRESS 0x800C07F8
#define GR_EXTERNAL_FINISH_STAGE_LOAD_ADDRESS 0x801C5878
#define GR_EXTERNAL_DEFAULT_STAGE_PARAM_COUNT 35
#define GR_EXTERNAL_STAGE_ITEM_KIND It_Kind_Heiho
#define GR_EXTERNAL_STAGE_ITEM_INDEX                                     \
    (GR_EXTERNAL_STAGE_ITEM_KIND - It_Kind_Old_Kuri)
#define GR_EXTERNAL_MAX_STAGE_ID 72
#define GR_EXTERNAL_VILLAGE_BGM_DAWN 106
#define GR_EXTERNAL_VILLAGE_BGM_DAY 107
#define GR_EXTERNAL_VILLAGE_BGM_EVENING 108
#define GR_EXTERNAL_VILLAGE_BGM_NIGHT 109
#define GR_EXTERNAL_VILLAGE_BGM_LIVE 110
#define GR_EXTERNAL_VILLAGE_BGM_LABEL_COUNT 111
#define GR_EXTERNAL_AKANEIA_BGM_FIRST 98
#define GR_EXTERNAL_AKANEIA_BGM_LAST 138
#define GR_EXTERNAL_PEACHS_CASTLE_BUMPER_SFX 0x2C
#define GR_EXTERNAL_MEX_COMPANION_MAX_SIZE (4 * 1024 * 1024)
#define GR_EXTERNAL_MEX_PLAYLIST_ENTRY_MAX 256
#define GR_EXTERNAL_MEX_MOVING_COLLISION_MAX 64
#define GR_EXTERNAL_MEX_BGM_PATH_MAX 64
#define GR_EXTERNAL_FUNCTION_RELOCATION_MAX 100000
#define GR_EXTERNAL_FUNCTION_ENTRY_MAX 256
#define GR_EXTERNAL_STAGE_MAP_CALLBACK_GUARD_MAX 64
#define GR_EXTERNAL_STAGE_JOBJ_GUARD_MAX 512
#define GR_EXTERNAL_STAGE_GOBJ_BINDING_MAX 128
#define GR_EXTERNAL_STAGE_QUARANTINE_MAP_MASK_WORD_BITS 32
#define GR_EXTERNAL_STAGE_QUARANTINE_MAP_MASK_BITS 64
#define GR_EXTERNAL_MEM1_START 0x80000000
#define GR_EXTERNAL_MEM1_END 0x81800000
#define GR_EXTERNAL_MEX_BEYOND_PATH "/MxDtBM.dat"
#define GR_EXTERNAL_TSEAK_ON_INIT_ADDRESS 0x80223868
#define GR_EXTERNAL_TCAPTAIN_ON_INIT_ADDRESS 0x8021FC64
#define GR_EXTERNAL_TPIKACHU_ON_INIT_ADDRESS 0x80222E80
#define GR_EXTERNAL_GREENS_ON_INIT_ADDRESS 0x80213464
#define GR_EXTERNAL_TDONKEY_ON_INIT_ADDRESS 0x8022022C
#define GR_EXTERNAL_STORY_ON_INIT_ADDRESS 0x801E3030
#define GR_EXTERNAL_LAST_ON_INIT_ADDRESS 0x8021A740
#define GR_EXTERNAL_BATTLE_ON_INIT_ADDRESS 0x80219CA4
#define GR_EXTERNAL_OLDPUPUPU_ON_INIT_ADDRESS 0x802107E0
#define GR_EXTERNAL_OLDYOSHI_ON_INIT_ADDRESS 0x8020E79C
#define GR_EXTERNAL_INISHIE1_ON_INIT_ADDRESS 0x801FA90C

extern StageInfo stage_info;
extern u8 __ExternalInitStart[];
extern u8 __ExternalInitEnd[];
extern u8 __ExternalTextStart[];
extern u8 __ExternalTextEnd[];

u16 grExternalStageAddressRemapCount = 0xFFFF;
u8 grExternalStageAddressDeltaCount = 0xFF;
u32 grExternalStageVanillaAddressByIndex
    [GR_EXTERNAL_STAGE_ADDRESS_REMAP_MAX] = { 0xFFFFFFFF };
u8 grExternalStageAddressDeltaIndexByIndex
    [GR_EXTERNAL_STAGE_ADDRESS_REMAP_MAX] = { 0xFF };
s32 grExternalStageAddressDeltaByIndex[GR_EXTERNAL_STAGE_ADDRESS_DELTA_MAX] = {
    -1
};
u8 grExternalStageRuntimeKind;
u8 grExternalStageRuntimeLoadStatus;
u8 grExternalStageRuntimeFailureReason;
u32 grExternalStageRuntimeArchive;
u32 grExternalStageRuntimeHostData;
s16 grExternalStageRuntimeHostStageId;
s16 grExternalStageRuntimeConfiguredMapCount = -1;
s16 grExternalStageRuntimeGroundMapCount = -1;
s16 grExternalStageRuntimeGroundCreateCount;
s16 grExternalStageRuntimeLastMapId = -1;
u32 grExternalStageRuntimeMapHead;
u32 grExternalStageRuntimeLastGroundGObj;
u16 grExternalStageRuntimeFactoryRemapCount;
u32 grExternalStageRuntimeFactoryAddress;
u32 grExternalStageRuntimeFactoryPatchAddress;
u32 grExternalStageRuntimeFactoryInstruction;
u16 grExternalStageRuntimeObjectAttachCount;
u8 grExternalStageRuntimeObjectExistingKind;
u8 grExternalStageRuntimeObjectRequestedKind;
u32 grExternalStageRuntimeObjectGObj;
u32 grExternalStageRuntimeObjectAddress;
u8 grExternalStageRuntimeLifecycleStatus;
u32 grExternalStageRuntimeLifecycleCallback;
u16 grExternalStageRuntimeDamageHazardRegisterCount;
u32 grExternalStageRuntimeDamageHazardGround;
u32 grExternalStageRuntimeDamageHazardCallback;
u32 grExternalStageRuntimeDamageHazardCallCount;
u32 grExternalStageRuntimeDamageHazardActiveCount;
u32 grExternalStageRuntimeStageSfxCallCount;
s32 grExternalStageRuntimeLastStageSfxId;
u32 grExternalStageRuntimeBridgedStageSfxCount;
u32 grExternalStageRuntimeActorProcCallCount;
u32 grExternalStageRuntimeActorSanitizeCount;
u32 grExternalStageRuntimeActorQuarantineCount;
u32 grExternalStageRuntimeActorBindingCount;
u32 grExternalStageRuntimeActorBindingMissCount;
u32 grExternalStageRuntimeActorBindingReleaseCount;
s16 grExternalStageRuntimeLastSanitizedMapId = -1;
s16 grExternalStageRuntimeLastQuarantinedMapId = -1;
u32 grExternalStageRuntimeQuarantinedMapMask;
u32 grExternalStageRuntimeQuarantinedMapMaskHigh;
u8 grExternalStageRuntimeMexSourceKind;
u16 grExternalStageRuntimeMexInternalId;
u8 grExternalStageRuntimeMexCallbackFamily;
u32 grExternalStageRuntimeMexCompanionPath;
u32 grExternalStageRuntimeMexSourceStageFilename;
u32 grExternalStageRuntimeMexCompanionArchive;
u32 grExternalStageRuntimeMexData;
u32 grExternalStageRuntimeMexDescriptor;
u8 grExternalStageRuntimeMexMapCallbackMode;
u32 grExternalStageRuntimeMexMapCallbacks;
u32 grExternalStageRuntimeMexResolvedMapCallbacks;
s16 grExternalStageRuntimeMexMapCallbackCount;
u32 grExternalStageRuntimeMexMovingCollision;
s16 grExternalStageRuntimeMexMovingCollisionCount;
u16 grExternalStageRuntimeMexDirectCallbackCount;
u16 grExternalStageRuntimeMexRemappedCallbackCount;
u32 grExternalStageRuntimeMexUnmappedCallback;

typedef struct GrExternalInstructionRelocation {
    u32 command_and_offset;
    u32 target;
} GrExternalInstructionRelocation;

typedef struct GrExternalFunctionEntry {
    u32 index;
    u32 code_offset;
} GrExternalFunctionEntry;

typedef struct GrExternalGuardedGObj {
    Ground_GObj* gobj;
    HSD_JObj* jobj;
    void (*init)(Ground_GObj*);
    void (*proc)(Ground_GObj*);
    void (*destroy)(Ground_GObj*);
    u32 generation;
    s16 map_id;
    u8 stage_kind;
    bool quarantined;
} GrExternalGuardedGObj;

typedef struct GrExternalFunction {
    u8* code;
    GrExternalInstructionRelocation* instruction_relocations;
    s32 instruction_relocation_count;
    GrExternalFunctionEntry* function_entries;
    s32 function_entry_count;
    s32 code_size;
    s32 debug_symbol_count;
    void* debug_symbols;
} GrExternalFunction;

typedef struct GrExternalItemFunctions {
    s32 count;
    GrExternalFunction* functions[1];
} GrExternalItemFunctions;

typedef struct GrExternalPlaylistEntry {
    u16 bgm;
    u16 chance;
} GrExternalPlaylistEntry;

typedef struct GrExternalPlaylist {
    s32 count;
    GrExternalPlaylistEntry* entries;
} GrExternalPlaylist;

typedef struct GrExternalMexMusicTable {
    char** filenames;
    GrExternalPlaylistEntry* menu_playlist;
    s32 menu_playlist_count;
    char** labels;
} GrExternalMexMusicTable;

typedef struct GrExternalMexMetadata {
    u8 version_major;
    u8 version_minor;
    u16 flags;
    s32 internal_fighter_count;
    s32 external_fighter_count;
    s32 css_icon_count;
    s32 internal_stage_count;
    s32 external_stage_count;
    s32 sss_icon_count;
    s32 ssm_count;
    s32 bgm_count;
    s32 effect_count;
} GrExternalMexMetadata;

typedef struct GrExternalStageSound {
    u8 ssm_id;
    u8 reverb;
    u8 x2;
} GrExternalStageSound;

typedef struct GrExternalMexStageTable {
    void* stage_ids;
    GrExternalStageSound* sounds;
    void* collision;
    void* items;
    void* names;
    GrExternalPlaylist* playlists;
} GrExternalMexStageTable;

typedef struct GrExternalMexData {
    GrExternalMexMetadata* metadata;
    void* menu;
    void* fighter;
    void* fighter_functions;
    void* ssm;
    void* music;
    void* effects;
    void* items;
    void* kirby_data;
    void* kirby_functions;
    GrExternalMexStageTable* stage;
    StageData** stage_desc;
} GrExternalMexData;

STATIC_ASSERT(offsetof(GrExternalMexData, stage_desc) == 0x2C);
STATIC_ASSERT(sizeof(StageData) == 0x34);
STATIC_ASSERT(sizeof(StageCallbacks) == 0x14);

static u8 grExternalStagePendingKind;
static u8 grExternalStageActiveKind;
static GrKind grExternalStageExpectedHostStageId = -1;
static ftDevice_Callback0 grExternalStageDamageHazardCallback;
static u8 grExternalStageMexSourceKind;
static u16 grExternalStageMexInternalStageId;
static const char* grExternalStageMexCompanionPath;
static const char* grExternalStageMexSourceStageFilename;
static HSD_Archive* grExternalStageLoadedMexCompanion;
static void* grExternalStageLoadedMexCompanionImage;
static u32 grExternalStageLoadedMexCompanionHeapGeneration;
static char grExternalStageMexResolvedBgmPath[GR_EXTERNAL_MEX_BGM_PATH_MAX];

static const char* grExternalAkaneiaBgmPaths[] = {
    "/mcavern.hps",      "/old_castle.hps",  "/ExHy.hps",
    "/old_mush.hps",     "/old_saffron.hps", "/old_zebes.hps",
    "/starwolf.hps",     "/sonic.hps",       "/ExAc00.hps",
    "/kk_go.hps",        "/kk_urban.hps",    "/kk_west.hps",
    "/kk_new.hps",       "/kk_rock.hps",     "/kk_euro.hps",
    "/kk_peru.hps",      "/ghz.hps",         "/delfino.hps",
    "/ricco.hps",        "/mansion.hps",     "/1am.hps",
    "/7am.hps",          "/2pm.hps",         "/5pm.hps",
    "/pgym.hps",         "/doltitle.hps",    "/dedede.hps",
    NULL,                  "/kouhi.hps",       "/gcnrealm.hps",
    "/area6.hps",        "/mtdedede.hps",    "/goldenland.hps",
    "/flippant.hps",     "/castleisland.hps", "/fichina.hps",
    "/sonic2.hps",       "/tails.hps",       "/old_sectorz.hps",
    "/violet.hps",       "/ghz2.hps",
};

static const char* grExternalStageGetAnyBgmPath(s32 bgm_id)
{
    if (bgm_id < GR_EXTERNAL_AKANEIA_BGM_FIRST ||
        bgm_id > GR_EXTERNAL_AKANEIA_BGM_LAST)
    {
        return NULL;
    }
    return grExternalAkaneiaBgmPaths[
        bgm_id - GR_EXTERNAL_AKANEIA_BGM_FIRST];
}
#ifdef TARGET_PC
static UnkStageDat* grExternalStageNativeMapHead;
static bool grExternalNativeCallbackKnown(const void* callback);
static void grExternalNativeResetSupport(void);
#endif
static bool grExternalStageRuntimeDataValid;
static StageData grExternalStageRuntimeData;
static StageCallbacks grExternalStageRuntimeMapCallbackData
    [GR_EXTERNAL_STAGE_MAP_CALLBACK_GUARD_MAX];
static StageCallbacks
    grExternalStageRuntimeMexMapCallbackData
        [GR_EXTERNAL_STAGE_MEX_MAP_CALLBACK_MAX];
static StageData grExternalStageOriginalHostData;
static StageData* grExternalStageModifiedHostData;
static ItemLogicTable grExternalStageOriginalItemLogic;
static bool grExternalStageOriginalItemLogicSaved;
static void (*grExternalStageOriginalMapInitCallbacks
                 [GR_EXTERNAL_STAGE_MAP_CALLBACK_GUARD_MAX])(Ground_GObj*);
static void (*grExternalStageOriginalMapProcCallbacks
                 [GR_EXTERNAL_STAGE_MAP_CALLBACK_GUARD_MAX])(Ground_GObj*);
static void (*grExternalStageOriginalMapDestroyCallbacks
                 [GR_EXTERNAL_STAGE_MAP_CALLBACK_GUARD_MAX])(Ground_GObj*);
static GrExternalGuardedGObj grExternalStageGuardedGObjs
    [GR_EXTERNAL_STAGE_GOBJ_BINDING_MAX];
static s32 grExternalStageGuardedMapCallbackCount;
/* The m-ex Dream Land descriptor stores rows 0..5. Its unmodified native
 * factory also creates the three retail actor controllers, including map 8
 * whose root is intentionally empty when only eight visible maps exist.
 * Keep these explicit so a custom-template motion patch to the host table
 * cannot replace an imported original's actor callback. */
static const StageCallbacks grExternalStageOldPupupuActorCallbacks[] = {
    { grOldPupupu_80211C10, grOldPupupu_80211C14,
      grOldPupupu_80211C1C, grOldPupupu_80211C9C, 0 },
    { grOldPupupu_8021119C, grOldPupupu_80211284,
      grOldPupupu_802113E0, grOldPupupu_80211C0C, 0 },
    { grOldPupupu_80210C7C, grOldPupupu_80210D08,
      grOldPupupu_80210D10, grOldPupupu_8021110C, 0 },
};
static u32 grExternalStageGuardGeneration;
static GrExternalPlaylist* grExternalStageMexPlaylist;
static char** grExternalStageMexMusicFilenames;
static s32 grExternalStageMexMusicFilenameCount;
static GrExternalStageSound
    grExternalStageSounds[GR_EXTERNAL_MAX_STAGE_ID];

static bool grExternalStageFunctionCodeRangeValid(
    GrExternalFunction* function, const void* address, u32 size);
static bool grExternalStageMapCallbackTargetsValid(
    GrExternalFunction* function, StageCallbacks* callbacks,
    s32 callback_count);
static bool grExternalStageLifecycleCallbackTargetsValid(
    GrExternalFunction* function, StageData* stage_data);

static GrExternalPlaylistEntry grExternalStageHyrulePlaylistEntries[] = {
    { 100, 100 },
};
static GrExternalPlaylistEntry grExternalStageVillagePlaylistEntries[] = {
    { GR_EXTERNAL_VILLAGE_BGM_DAWN, 50 },
    { GR_EXTERNAL_VILLAGE_BGM_DAY, 50 },
    { GR_EXTERNAL_VILLAGE_BGM_EVENING, 50 },
    { GR_EXTERNAL_VILLAGE_BGM_NIGHT, 50 },
    { GR_EXTERNAL_VILLAGE_BGM_LIVE, 50 },
};
static GrExternalPlaylistEntry grExternalStagePeachsCastlePlaylistEntries[] = {
    { 99, 100 },
};
static GrExternalPlaylistEntry grExternalStageMetalCavernPlaylistEntries[] = {
    { 98, 100 },
};
static GrExternalPlaylistEntry grExternalStageDelfinoPlaylistEntries[] = {
    { 115, 75 },
    { 116, 64 },
};
static GrExternalPlaylistEntry grExternalStageSectorZPlaylistEntries[] = {
    { 136, 50 },
};
static GrExternalPlaylistEntry grExternalStagePlanetZebesPlaylistEntries[] = {
    { 103, 100 },
};
static GrExternalPlaylistEntry grExternalStageGamecubePlaylistEntries[] = {
    { 127, 50 },
};
static GrExternalPlaylistEntry grExternalStageFichinaPlaylistEntries[] = {
    { 133, 89 },
    { 104, 51 },
    { 128, 28 },
};
static GrExternalPlaylist grExternalStageHyrulePlaylist = {
    1,
    grExternalStageHyrulePlaylistEntries,
};
static GrExternalPlaylist grExternalStageVillagePlaylist = {
    sizeof(grExternalStageVillagePlaylistEntries) /
        sizeof(grExternalStageVillagePlaylistEntries[0]),
    grExternalStageVillagePlaylistEntries,
};
#define GR_EXTERNAL_PLAYLIST(entry_array)                                \
    { sizeof(entry_array) / sizeof(entry_array[0]), entry_array }
static GrExternalPlaylist grExternalStagePeachsCastlePlaylist =
    GR_EXTERNAL_PLAYLIST(grExternalStagePeachsCastlePlaylistEntries);
static GrExternalPlaylist grExternalStageMetalCavernPlaylist =
    GR_EXTERNAL_PLAYLIST(grExternalStageMetalCavernPlaylistEntries);
static GrExternalPlaylist grExternalStageDelfinoPlaylist =
    GR_EXTERNAL_PLAYLIST(grExternalStageDelfinoPlaylistEntries);
static GrExternalPlaylist grExternalStageSectorZPlaylist =
    GR_EXTERNAL_PLAYLIST(grExternalStageSectorZPlaylistEntries);
static GrExternalPlaylist grExternalStagePlanetZebesPlaylist =
    GR_EXTERNAL_PLAYLIST(grExternalStagePlanetZebesPlaylistEntries);
static GrExternalPlaylist grExternalStageGamecubePlaylist =
    GR_EXTERNAL_PLAYLIST(grExternalStageGamecubePlaylistEntries);
static GrExternalPlaylist grExternalStageFichinaPlaylist =
    GR_EXTERNAL_PLAYLIST(grExternalStageFichinaPlaylistEntries);
static char grExternalStageVillageDawnLabel[] = "Village (Dawn)";
static char grExternalStageVillageDayLabel[] = "Village (Day)";
static char grExternalStageVillageEveningLabel[] = "Village (Evening)";
static char grExternalStageVillageNightLabel[] = "Village (Night)";
static char grExternalStageVillageLiveLabel[] = "Village (Live)";
static char*
    grExternalStageMusicLabels[GR_EXTERNAL_VILLAGE_BGM_LABEL_COUNT];
static GrExternalMexMusicTable grExternalStageMexMusicTable = {
    NULL,
    NULL,
    0,
    grExternalStageMusicLabels,
};
static GrExternalPlaylist
    grExternalStagePlaylists[GR_EXTERNAL_MAX_STAGE_ID];
static GrExternalMexStageTable grExternalStageMexStageTable = {
    NULL,
    grExternalStageSounds,
    NULL,
    NULL,
    NULL,
    grExternalStagePlaylists,
};
static GrExternalMexData grExternalStageMexData = {
    NULL, NULL, NULL, NULL, NULL, &grExternalStageMexMusicTable,
    NULL, NULL, NULL, NULL,
    &grExternalStageMexStageTable,
    NULL,
};

static void grExternalStageRestoreItemLogic(void)
{
    if (!grExternalStageOriginalItemLogicSaved) {
        grExternalStageOriginalItemLogic =
            it_803F4D20[GR_EXTERNAL_STAGE_ITEM_INDEX];
        grExternalStageOriginalItemLogicSaved = true;
    } else {
        it_803F4D20[GR_EXTERNAL_STAGE_ITEM_INDEX] =
            grExternalStageOriginalItemLogic;
    }
}

static void grExternalStageReleaseMexCompanion(void)
{
    HSD_Archive* archive = grExternalStageLoadedMexCompanion;
    void* image = grExternalStageLoadedMexCompanionImage;
    bool allocation_is_live =
        grExternalStageLoadedMexCompanionHeapGeneration ==
        lbDvdMainHeapGeneration;

    grExternalStageLoadedMexCompanion = NULL;
    grExternalStageLoadedMexCompanionImage = NULL;
    grExternalStageLoadedMexCompanionHeapGeneration = 0;
    if (allocation_is_live && image != NULL) {
        lbHeap_80015CA8(0, image);
    }
    if (allocation_is_live && archive != NULL) {
        lbHeap_80015CA8(0, archive);
    }
}

static const char* grExternalStageResolveMexCompanionPath(
    u8 source_kind, const char* configured_path)
{
    if (configured_path != NULL && configured_path[0] == '/') {
        return configured_path;
    }
    if (source_kind == GR_EXTERNAL_MEX_SOURCE_BEYOND_MELEE) {
        return GR_EXTERNAL_MEX_BEYOND_PATH;
    }
    return NULL;
}

static void grExternalStageBeginPrepare(u8 kind)
{
    grExternalStageGuardGeneration++;
    if (grExternalStageGuardGeneration == 0) {
        grExternalStageGuardGeneration++;
    }
    grExternalStageGuardedMapCallbackCount = 0;
    grExternalStageRestoreItemLogic();
    if (grExternalStageModifiedHostData != NULL) {
        *grExternalStageModifiedHostData = grExternalStageOriginalHostData;
        grExternalStageModifiedHostData = NULL;
    }
    // Results and other post-match scenes can prepare a non-external stage
    // before every object from the previous match has finished tearing down.
    // Keep the parsed MxDt image alive across that transition, then release it
    // when the next external stage is prepared from the stage-select flow.
    if (kind != GR_EXTERNAL_STAGE_NONE) {
        grExternalStageReleaseMexCompanion();
    }
}

static void grExternalStageSetPendingSource(
    u8 kind, u8 mex_source_kind, u16 mex_internal_stage_id,
    const char* mex_companion_path, const char* mex_source_stage_filename)
{
    grExternalStagePendingKind = kind;
    if (kind == GR_EXTERNAL_STAGE_MEX_DESCRIPTOR) {
        grExternalStageMexInternalStageId = mex_internal_stage_id;
        grExternalStageMexCompanionPath =
            grExternalStageResolveMexCompanionPath(mex_source_kind,
                                                   mex_companion_path);
        grExternalStageMexSourceKind = mex_source_kind;
        if (grExternalStageMexSourceKind == GR_EXTERNAL_MEX_SOURCE_NONE &&
            grExternalStageMexCompanionPath != NULL)
        {
            grExternalStageMexSourceKind =
                GR_EXTERNAL_MEX_SOURCE_CUSTOM_PATH;
        }
        grExternalStageMexSourceStageFilename = mex_source_stage_filename;
    } else {
        grExternalStageMexSourceKind = GR_EXTERNAL_MEX_SOURCE_NONE;
        grExternalStageMexInternalStageId = 0;
        grExternalStageMexCompanionPath = NULL;
        grExternalStageMexSourceStageFilename = NULL;
    }
}

static void grExternalStageResetRuntimeTelemetry(u8 kind)
{
    grExternalStageActiveKind = GR_EXTERNAL_STAGE_NONE;
    grExternalStageRuntimeDataValid = false;
    grExternalStageRuntimeKind = kind;
    grExternalStageRuntimeLoadStatus =
        kind == GR_EXTERNAL_STAGE_NONE ? GR_EXTERNAL_RUNTIME_INACTIVE
                                       : GR_EXTERNAL_RUNTIME_PREPARED;
    grExternalStageRuntimeFailureReason = GR_EXTERNAL_FAILURE_NONE;
    grExternalStageRuntimeArchive = 0;
    grExternalStageRuntimeHostData = 0;
    grExternalStageRuntimeHostStageId = -1;
    grExternalStageRuntimeConfiguredMapCount = -1;
    grExternalStageRuntimeGroundMapCount = -1;
    grExternalStageRuntimeGroundCreateCount = 0;
    grExternalStageRuntimeLastMapId = -1;
    grExternalStageRuntimeMapHead = 0;
#ifdef TARGET_PC
    grExternalStageNativeMapHead = NULL;
#endif
    grExternalStageRuntimeLastGroundGObj = 0;
    grExternalStageRuntimeFactoryRemapCount = 0;
    grExternalStageRuntimeFactoryAddress = 0;
    grExternalStageRuntimeFactoryPatchAddress = 0;
    grExternalStageRuntimeFactoryInstruction = 0;
    grExternalStageRuntimeObjectAttachCount = 0;
    grExternalStageRuntimeObjectExistingKind = 0xFF;
    grExternalStageRuntimeObjectRequestedKind = 0xFF;
    grExternalStageRuntimeObjectGObj = 0;
    grExternalStageRuntimeObjectAddress = 0;
    grExternalStageRuntimeLifecycleStatus = GR_EXTERNAL_LIFECYCLE_INACTIVE;
    grExternalStageRuntimeLifecycleCallback = 0;
    grExternalStageRuntimeDamageHazardRegisterCount = 0;
    grExternalStageRuntimeDamageHazardGround = 0;
    grExternalStageRuntimeDamageHazardCallback = 0;
    grExternalStageRuntimeDamageHazardCallCount = 0;
    grExternalStageRuntimeDamageHazardActiveCount = 0;
    grExternalStageRuntimeStageSfxCallCount = 0;
    grExternalStageRuntimeLastStageSfxId = -1;
    grExternalStageRuntimeBridgedStageSfxCount = 0;
    grExternalStageRuntimeActorProcCallCount = 0;
    grExternalStageRuntimeActorSanitizeCount = 0;
    grExternalStageRuntimeActorQuarantineCount = 0;
    grExternalStageRuntimeActorBindingCount = 0;
    grExternalStageRuntimeActorBindingMissCount = 0;
    grExternalStageRuntimeActorBindingReleaseCount = 0;
    grExternalStageRuntimeLastSanitizedMapId = -1;
    grExternalStageRuntimeLastQuarantinedMapId = -1;
    grExternalStageRuntimeQuarantinedMapMask = 0;
    grExternalStageRuntimeQuarantinedMapMaskHigh = 0;
    memset(grExternalStageOriginalMapInitCallbacks, 0,
           sizeof(grExternalStageOriginalMapInitCallbacks));
    memset(grExternalStageOriginalMapProcCallbacks, 0,
           sizeof(grExternalStageOriginalMapProcCallbacks));
    memset(grExternalStageOriginalMapDestroyCallbacks, 0,
           sizeof(grExternalStageOriginalMapDestroyCallbacks));
    grExternalStageRuntimeMexSourceKind = grExternalStageMexSourceKind;
    grExternalStageRuntimeMexInternalId = grExternalStageMexInternalStageId;
    grExternalStageRuntimeMexCallbackFamily =
        GR_EXTERNAL_MEX_CALLBACK_FAMILY_NONE;
    grExternalStageRuntimeMexCompanionPath =
        (u32) grExternalStageMexCompanionPath;
    grExternalStageRuntimeMexSourceStageFilename =
        (u32) grExternalStageMexSourceStageFilename;
    grExternalStageRuntimeMexCompanionArchive = 0;
    grExternalStageRuntimeMexData = 0;
    grExternalStageRuntimeMexDescriptor = 0;
    grExternalStageRuntimeMexMapCallbackMode =
        GR_EXTERNAL_MEX_MAP_CALLBACK_MODE_NONE;
    grExternalStageRuntimeMexMapCallbacks = 0;
    grExternalStageRuntimeMexResolvedMapCallbacks = 0;
    grExternalStageRuntimeMexMapCallbackCount = -1;
    grExternalStageRuntimeMexMovingCollision = 0;
    grExternalStageRuntimeMexMovingCollisionCount = -1;
    grExternalStageRuntimeMexDirectCallbackCount = 0;
    grExternalStageRuntimeMexRemappedCallbackCount = 0;
    grExternalStageRuntimeMexUnmappedCallback = 0;
}

static void grExternalStageResetSupportTables(void)
{
#ifdef TARGET_PC
    grExternalNativeResetSupport();
#endif
    grExternalStageDamageHazardCallback = NULL;
    grExternalStageMexPlaylist = NULL;
    grExternalStageMexMusicFilenames = NULL;
    grExternalStageMexMusicFilenameCount = 0;
    memset(grExternalStageRuntimeMexMapCallbackData, 0,
           sizeof(grExternalStageRuntimeMexMapCallbackData));
    memset(grExternalStageRuntimeMapCallbackData, 0,
           sizeof(grExternalStageRuntimeMapCallbackData));
    memset(grExternalStageSounds, 0, sizeof(grExternalStageSounds));
    memset(grExternalStagePlaylists, 0, sizeof(grExternalStagePlaylists));
    memset(grExternalStageMusicLabels, 0,
           sizeof(grExternalStageMusicLabels));
    grExternalStageMusicLabels[GR_EXTERNAL_VILLAGE_BGM_DAWN] =
        grExternalStageVillageDawnLabel;
    grExternalStageMusicLabels[GR_EXTERNAL_VILLAGE_BGM_DAY] =
        grExternalStageVillageDayLabel;
    grExternalStageMusicLabels[GR_EXTERNAL_VILLAGE_BGM_EVENING] =
        grExternalStageVillageEveningLabel;
    grExternalStageMusicLabels[GR_EXTERNAL_VILLAGE_BGM_NIGHT] =
        grExternalStageVillageNightLabel;
    grExternalStageMusicLabels[GR_EXTERNAL_VILLAGE_BGM_LIVE] =
        grExternalStageVillageLiveLabel;
}

void grExternalStagePrepare(u8 kind, GrKind expected_host_stage_id,
                            u8 mex_source_kind, u16 mex_internal_stage_id,
                            const char* mex_companion_path,
                            const char* mex_source_stage_filename)
{
    grExternalStageBeginPrepare(kind);
    grExternalStageExpectedHostStageId = expected_host_stage_id;
    grExternalStageSetPendingSource(
        kind, mex_source_kind, mex_internal_stage_id, mex_companion_path,
        mex_source_stage_filename);
    grExternalStageResetRuntimeTelemetry(kind);
    grExternalStageResetSupportTables();
}

bool grExternalStageNativeKindSupported(u8 kind)
{
#ifdef TARGET_PC
    return kind == GR_EXTERNAL_STAGE_NONE || kind == GR_EXTERNAL_STAGE_MEX_DESCRIPTOR ||
           grAkNativeKindSupported(kind);
#else
    return true;
#endif
}

u8 grExternalStageGetPendingKind(void)
{
    return grExternalStagePendingKind;
}

bool grExternalStageUsesMexDescriptor(void)
{
    return grExternalStagePendingKind == GR_EXTERNAL_STAGE_MEX_DESCRIPTOR;
}

s32 grExternalStageGetMapGObjCount(void)
{
    if (!grExternalStageRuntimeDataValid ||
        !grExternalStageUsesMexDescriptor() ||
        grExternalStageRuntimeConfiguredMapCount <= 0 ||
        grExternalStageRuntimeConfiguredMapCount >
            GR_EXTERNAL_STAGE_MAP_CALLBACK_GUARD_MAX)
    {
        return 0;
    }
    return grExternalStageRuntimeConfiguredMapCount;
}

StageCallbacks* grExternalStageGetMapCallbacks(
    s32 map_id, StageCallbacks* fallback_callbacks, s32 fallback_count)
{
    if (map_id < 0) {
        return NULL;
    }
    if (grExternalStageRuntimeDataValid &&
        grExternalStageRuntimeData.callbacks != NULL &&
        grExternalStageRuntimeConfiguredMapCount > 0 &&
        (map_id < grExternalStageRuntimeConfiguredMapCount ||
         map_id < grExternalStageGuardedMapCallbackCount))
    {
        // M-ex map archives can declare more visual GObjs than callback rows.
        // The copied callback table is zero-filled after its source rows, so
        // those additional static visual roots still receive an empty entry.
        grExternalStageObserveGroundCreate(
            map_id,
#ifdef TARGET_PC
            grExternalStageNativeMapHead,
#else
            (UnkStageDat*) grExternalStageRuntimeMapHead,
#endif
            NULL);
        return &grExternalStageRuntimeData.callbacks[map_id];
    }
    if (fallback_callbacks == NULL || map_id >= fallback_count) {
        return NULL;
    }
    return &fallback_callbacks[map_id];
}

static void* grExternalStageCalloc(u32 size)
{
    void* allocation = HSD_MemAlloc(size);

    if (allocation != NULL) {
        memset(allocation, 0, size);
    }
    return allocation;
}

static GrExternalPlaylist* grExternalStageGetPlaylist(void)
{
    switch (grExternalStagePendingKind) {
    case GR_EXTERNAL_STAGE_AKANEIA_HYRULE64:
        return &grExternalStageHyrulePlaylist;
    case GR_EXTERNAL_STAGE_AKANEIA_VILLAGE:
        return &grExternalStageVillagePlaylist;
    case GR_EXTERNAL_STAGE_AKANEIA_PEACHS_CASTLE64:
        return &grExternalStagePeachsCastlePlaylist;
    case GR_EXTERNAL_STAGE_AKANEIA_METAL_CAVERN:
        return &grExternalStageMetalCavernPlaylist;
    case GR_EXTERNAL_STAGE_AKANEIA_DELFINO_PLAZA:
        return &grExternalStageDelfinoPlaylist;
    case GR_EXTERNAL_STAGE_AKANEIA_SECTOR_Z:
        return &grExternalStageSectorZPlaylist;
    case GR_EXTERNAL_STAGE_AKANEIA_PLANET_ZEBES64:
        return &grExternalStagePlanetZebesPlaylist;
    case GR_EXTERNAL_STAGE_AKANEIA_GAMECUBE:
        return &grExternalStageGamecubePlaylist;
    case GR_EXTERNAL_STAGE_AKANEIA_FICHINA:
        return &grExternalStageFichinaPlaylist;
    case GR_EXTERNAL_STAGE_MEX_DESCRIPTOR:
        return grExternalStageMexPlaylist;
    }
    return NULL;
}

#if defined(TARGET_PC)
/* The native Village port retains the console playlist-selection algorithm. */
void grExternalStageNativeVillagePlaylist(s32 time_of_day, s32 event, u32 held)
{
    static const char* themes[] = { "Day", "Evening", "Night", "Dawn" };
    GrExternalPlaylist* playlist = &grExternalStageVillagePlaylist;
    s32 i, theme;
    if (grExternalStagePendingKind != GR_EXTERNAL_STAGE_AKANEIA_VILLAGE) return;
    for (i = 0; i < playlist->count; i++) {
        GrExternalPlaylistEntry* entry = &playlist->entries[i];
        const char* label = entry->bgm < GR_EXTERNAL_VILLAGE_BGM_LABEL_COUNT ?
            grExternalStageMusicLabels[entry->bgm] : NULL;
        entry->chance = 0;
        if (label == NULL) continue;
        if (event == 2) {
            if (strstr(label, "Live") != NULL) entry->chance = 100;
            continue;
        }
        if (strstr(label, "Live") != NULL) continue;
        for (theme = 0; theme < 4; theme++)
            if (strstr(label, themes[theme]) != NULL) break;
        if (theme < 4) {
            if ((held & 0x60) && time_of_day == theme) entry->chance = 100;
        } else if (!(held & 0x60)) entry->chance = 100;
    }
}

#endif

static bool grExternalStageUsesCustomItem(void)
{
    switch (grExternalStagePendingKind) {
    case GR_EXTERNAL_STAGE_AKANEIA_HYRULE64:
    case GR_EXTERNAL_STAGE_AKANEIA_PEACHS_CASTLE64:
    case GR_EXTERNAL_STAGE_AKANEIA_SECTOR_Z:
        return true;
    }
    return false;
}

static s32 grExternalStageGetItemId(s32 item_id)
{
    if (grExternalStageUsesCustomItem() && item_id == 0)
    {
        return GR_EXTERNAL_STAGE_ITEM_KIND;
    }
    return item_id;
}

static void* grExternalStageGetMexData(s32 index)
{
    if (index == 16) {
        return &grExternalStageMexData;
    }
    return NULL;
}

static s32 grExternalStageIgnoreSound(s32 sound_id, u8 volume, u8 pan,
                                      s32 track, s32 channel)
{
    return -1;
}

static void grExternalStagePlayStageSfx(s32 sound_id)
{
    grExternalStageRuntimeStageSfxCallCount++;
    grExternalStageRuntimeLastStageSfxId = sound_id;
    if (grExternalStagePendingKind ==
            GR_EXTERNAL_STAGE_AKANEIA_PEACHS_CASTLE64 &&
        sound_id == 0)
    {
        grExternalStageRuntimeBridgedStageSfxCount++;
        lbAudioAx_800237A8(GR_EXTERNAL_PEACHS_CASTLE_BUMPER_SFX, 0x7F,
                           0x40);
    }
}

static bool grExternalStageCheckDamageHazard(Ground_GObj* ground,
                                             Fighter_GObj* fighter,
                                             Vec3* dynamics)
{
    bool active = false;

    grExternalStageRuntimeDamageHazardCallCount++;
    if (grExternalStageDamageHazardCallback != NULL) {
        active = grExternalStageDamageHazardCallback(ground, fighter,
                                                     dynamics);
    }
    if (active) {
        grExternalStageRuntimeDamageHazardActiveCount++;
    }
    return active;
}

static void grExternalStageRegisterDamageHazard(Ground_GObj* ground, u32 type,
                                                void* callback)
{
    grExternalStageRuntimeDamageHazardRegisterCount++;
    grExternalStageRuntimeDamageHazardGround = (u32) ground;
    grExternalStageRuntimeDamageHazardCallback = (u32) callback;
    grExternalStageDamageHazardCallback = callback;
    ftCo_800C07F8(ground, type, grExternalStageCheckDamageHazard);
}

void grExternalStageNativePlaySfx(s32 sound_id)
{
    grExternalStagePlayStageSfx(sound_id);
}

void grExternalStageNativeRegisterDamageHazard(Ground_GObj* ground, u32 type,
                                               void* callback)
{
    grExternalStageRegisterDamageHazard(ground, type, callback);
}

static bool grExternalStageLookupConfiguredAddress(u32 address, u32* remapped)
{
    s32 i;
    u8 delta_index;

    if (grExternalStageAddressRemapCount >
            GR_EXTERNAL_STAGE_ADDRESS_REMAP_MAX ||
        grExternalStageAddressDeltaCount > GR_EXTERNAL_STAGE_ADDRESS_DELTA_MAX)
    {
        return false;
    }
    for (i = 0; i < grExternalStageAddressRemapCount; i++) {
        if (grExternalStageVanillaAddressByIndex[i] == address) {
            delta_index = grExternalStageAddressDeltaIndexByIndex[i];
            if (delta_index >= grExternalStageAddressDeltaCount) {
                return false;
            }
            if (remapped != NULL) {
                *remapped =
                    address +
                    (u32) grExternalStageAddressDeltaByIndex[delta_index];
            }
            return true;
        }
    }
    return false;
}

static bool grExternalStageLookupRemappedAddress(u32 address, u32* remapped)
{
    u32 result;

    switch (address) {
    case GR_EXTERNAL_MEX_CALLOC_ADDRESS:
        result = (u32) grExternalStageCalloc;
        break;
    case GR_EXTERNAL_MEX_PLAY_STAGE_SFX_ADDRESS:
        result = (u32) grExternalStagePlayStageSfx;
        break;
    case GR_EXTERNAL_MEX_GET_PLAYLIST_ADDRESS:
        result = (u32) grExternalStageGetPlaylist;
        break;
    case GR_EXTERNAL_MEX_GET_ITEM_ID_ADDRESS:
        result = (u32) grExternalStageGetItemId;
        break;
    case GR_EXTERNAL_MEX_GET_DATA_ADDRESS:
        result = (u32) grExternalStageGetMexData;
        break;
    case GR_EXTERNAL_AX_PLAY_SOUND_ADDRESS:
        result = (u32) grExternalStageIgnoreSound;
        break;
    case GR_EXTERNAL_REGISTER_DAMAGE_HAZARD_ADDRESS:
        result = (u32) grExternalStageRegisterDamageHazard;
        break;
    default:
        return grExternalStageLookupConfiguredAddress(address, remapped);
    }
    if (remapped != NULL) {
        *remapped = result;
    }
    return true;
}

static u32 grExternalStageRemapAddress(u32 address)
{
    u32 remapped;

    return grExternalStageLookupRemappedAddress(address, &remapped) ? remapped
                                                                   : address;
}

static void grExternalStageRemapSplitAddress(u32* upper, u32* lower)
{
    u32 upper_instruction = *upper;
    u32 lower_instruction = *lower;
    u32 upper_opcode = upper_instruction >> 26;
    u32 upper_register = (upper_instruction >> 21) & 0x1F;
    u32 upper_base_register = (upper_instruction >> 16) & 0x1F;
    u32 lower_opcode = lower_instruction >> 26;
    u32 lower_source_register = (lower_instruction >> 21) & 0x1F;
    u32 lower_target_register = (lower_instruction >> 16) & 0x1F;
    u32 low = lower_instruction & 0xFFFF;
    u32 address;
    u32 remapped;

    if (upper_opcode != 15 || upper_base_register != 0 ||
        lower_source_register != upper_register ||
        lower_target_register != upper_register)
    {
        return;
    }
    if (lower_opcode == 24) {
        address = ((upper_instruction & 0xFFFF) << 16) | low;
    } else if (lower_opcode == 14) {
        address = ((upper_instruction & 0xFFFF) << 16) + (s16) low;
    } else {
        return;
    }

    remapped = grExternalStageRemapAddress(address);
    if (remapped == address) {
        return;
    }
    if (lower_opcode == 24) {
        *upper = (upper_instruction & 0xFFFF0000) | (remapped >> 16);
    } else {
        *upper = (upper_instruction & 0xFFFF0000) |
                 ((remapped + 0x8000) >> 16);
    }
    *lower = (lower_instruction & 0xFFFF0000) | (remapped & 0xFFFF);
}

static bool grExternalStageFloatIsFinite(f32 value)
{
    union {
        f32 value;
        u32 bits;
    } bits;

    bits.value = value;
    return (bits.bits & 0x7F800000U) != 0x7F800000U;
}

static bool grExternalStageJObjSrtIsFinite(HSD_JObj* jobj)
{
    if (jobj == NULL) {
        return true;
    }
    if (!grExternalStageFloatIsFinite(jobj->translate.x) ||
        !grExternalStageFloatIsFinite(jobj->translate.y) ||
        !grExternalStageFloatIsFinite(jobj->translate.z) ||
        !grExternalStageFloatIsFinite(jobj->scale.x) ||
        !grExternalStageFloatIsFinite(jobj->scale.y) ||
        !grExternalStageFloatIsFinite(jobj->scale.z) ||
        !grExternalStageFloatIsFinite(jobj->rotate.x) ||
        !grExternalStageFloatIsFinite(jobj->rotate.y) ||
        !grExternalStageFloatIsFinite(jobj->rotate.z))
    {
        return false;
    }
    if ((jobj->flags & JOBJ_USE_QUATERNION) &&
        !grExternalStageFloatIsFinite(jobj->rotate.w))
    {
        return false;
    }
    return true;
}

static bool grExternalStageJObjTreeSrtIsFinite(HSD_JObj* jobj, s32* budget)
{
    if (jobj == NULL) {
        return true;
    }
    if (*budget <= 0) {
        return true;
    }
    (*budget)--;
    if (!grExternalStageJObjSrtIsFinite(jobj)) {
        return false;
    }
    return grExternalStageJObjTreeSrtIsFinite(jobj->child, budget) &&
           grExternalStageJObjTreeSrtIsFinite(jobj->next, budget);
}

static bool grExternalStageSanitizeFloat(f32* value, f32 fallback)
{
    if (grExternalStageFloatIsFinite(*value)) {
        return false;
    }
    *value = fallback;
    return true;
}

static bool grExternalStageSanitizeJObjSrt(HSD_JObj* jobj)
{
    bool changed = false;

    if (jobj == NULL) {
        return false;
    }
    if (grExternalStageSanitizeFloat(&jobj->translate.x, 0.0F)) {
        changed = true;
    }
    if (grExternalStageSanitizeFloat(&jobj->translate.y, 0.0F)) {
        changed = true;
    }
    if (grExternalStageSanitizeFloat(&jobj->translate.z, 0.0F)) {
        changed = true;
    }
    if (grExternalStageSanitizeFloat(&jobj->scale.x, 1.0F)) {
        changed = true;
    }
    if (grExternalStageSanitizeFloat(&jobj->scale.y, 1.0F)) {
        changed = true;
    }
    if (grExternalStageSanitizeFloat(&jobj->scale.z, 1.0F)) {
        changed = true;
    }
    if (grExternalStageSanitizeFloat(&jobj->rotate.x, 0.0F)) {
        changed = true;
    }
    if (grExternalStageSanitizeFloat(&jobj->rotate.y, 0.0F)) {
        changed = true;
    }
    if (grExternalStageSanitizeFloat(&jobj->rotate.z, 0.0F)) {
        changed = true;
    }
    if ((jobj->flags & JOBJ_USE_QUATERNION) &&
        grExternalStageSanitizeFloat(&jobj->rotate.w, 1.0F))
    {
        changed = true;
    }
    if (changed) {
        HSD_JObjSetMtxDirtySub(jobj);
    }
    return changed;
}

static bool grExternalStageSanitizeJObjTree(HSD_JObj* jobj, s32* budget)
{
    bool changed;

    if (jobj == NULL || *budget <= 0) {
        return false;
    }
    (*budget)--;
    changed = grExternalStageSanitizeJObjSrt(jobj);
    if (grExternalStageSanitizeJObjTree(jobj->child, budget)) {
        changed = true;
    }
    if (grExternalStageSanitizeJObjTree(jobj->next, budget)) {
        changed = true;
    }
    return changed;
}

static bool grExternalStageJObjTreeWorldIsFinite(HSD_JObj* jobj,
                                                 s32* budget)
{
    s32 row;
    s32 column;

    if (jobj == NULL || *budget <= 0) {
        return true;
    }
    (*budget)--;
    for (row = 0; row < 3; row++) {
        for (column = 0; column < 4; column++) {
            if (!grExternalStageFloatIsFinite(jobj->mtx[row][column])) {
                return false;
            }
        }
    }
    if (!grExternalStageJObjTreeWorldIsFinite(jobj->child, budget)) {
        return false;
    }
    return grExternalStageJObjTreeWorldIsFinite(jobj->next, budget);
}

static void grExternalStageSetupJObjTreeMatrices(HSD_JObj* jobj,
                                                 s32* budget)
{
    if (jobj == NULL || *budget <= 0) {
        return;
    }
    (*budget)--;
    HSD_JObjSetupMatrix(jobj);
    grExternalStageSetupJObjTreeMatrices(jobj->child, budget);
    grExternalStageSetupJObjTreeMatrices(jobj->next, budget);
}

static bool grExternalStageGuardNativeMapJObj(Ground_GObj* gobj)
{
    HSD_JObj* jobj;
    s32 budget;

    if (gobj == NULL) {
        return false;
    }
    jobj = gobj->hsd_obj;
    budget = GR_EXTERNAL_STAGE_JOBJ_GUARD_MAX;
    if (grExternalStageJObjTreeSrtIsFinite(jobj, &budget)) {
        budget = GR_EXTERNAL_STAGE_JOBJ_GUARD_MAX;
        grExternalStageSetupJObjTreeMatrices(jobj, &budget);
        budget = GR_EXTERNAL_STAGE_JOBJ_GUARD_MAX;
        if (grExternalStageJObjTreeWorldIsFinite(jobj, &budget)) {
            return false;
        }
        HSD_JObjSetMtxDirtySub(jobj);
        return true;
    }
    budget = GR_EXTERNAL_STAGE_JOBJ_GUARD_MAX;
    return grExternalStageSanitizeJObjTree(jobj, &budget);
}

static bool grExternalStageProactivelyQuarantinesMap(u8 stage_kind,
                                                     s32 map_id)
{
    // Akaneia Village map 11 is the balloon actor. Its imported renderer can
    // corrupt the entire frame after the actor window opens, even though its
    // JObj transforms remain finite.
    if (stage_kind == GR_EXTERNAL_STAGE_AKANEIA_VILLAGE && map_id == 11)
    {
        return true;
    }
    // Sector Z map 3 is the R-wing actor. Its appearance timing is random,
    // but its imported callback is known to produce an invalid transform.
    return stage_kind == GR_EXTERNAL_STAGE_AKANEIA_SECTOR_Z && map_id == 3;
}

static bool grExternalStageQuarantinesSanitizedMap(u8 stage_kind, s32 map_id)
{
    if (stage_kind == GR_EXTERNAL_STAGE_AKANEIA_VILLAGE && map_id == 12)
    {
        return true;
    }
    // Retain the reactive guard as a fallback if a map-3 object bypasses its
    // normal initialization wrapper.
    return stage_kind == GR_EXTERNAL_STAGE_AKANEIA_SECTOR_Z && map_id == 3;
}

static GrExternalGuardedGObj* grExternalStageFindGuardedGObj(
    Ground_GObj* gobj)
{
    s32 i;

    if (gobj == NULL) {
        return NULL;
    }
    for (i = 0; i < GR_EXTERNAL_STAGE_GOBJ_BINDING_MAX; i++) {
        if (grExternalStageGuardedGObjs[i].gobj == gobj) {
            return &grExternalStageGuardedGObjs[i];
        }
    }
    return NULL;
}

static GrExternalGuardedGObj* grExternalStageBindGuardedGObj(
    Ground_GObj* gobj, s32 map_id)
{
    GrExternalGuardedGObj* entry;
    s32 i;

    if (gobj == NULL || map_id < 0 ||
        map_id >= grExternalStageGuardedMapCallbackCount)
    {
        grExternalStageRuntimeActorBindingMissCount++;
        return NULL;
    }
    entry = grExternalStageFindGuardedGObj(gobj);
    if (entry != NULL) {
        if (entry->generation == grExternalStageGuardGeneration &&
            entry->map_id == map_id)
        {
            return entry;
        }
        // A GObj address can be recycled after teardown. The init wrapper is
        // the authoritative start of the new lifetime.
        memset(entry, 0, sizeof(*entry));
    }
    for (i = 0; i < GR_EXTERNAL_STAGE_GOBJ_BINDING_MAX; i++) {
        entry = &grExternalStageGuardedGObjs[i];
        if (entry->gobj == NULL) {
            entry->gobj = gobj;
            entry->jobj = gobj->hsd_obj;
            entry->init = grExternalStageOriginalMapInitCallbacks[map_id];
            entry->proc = grExternalStageOriginalMapProcCallbacks[map_id];
            entry->destroy =
                grExternalStageOriginalMapDestroyCallbacks[map_id];
            entry->generation = grExternalStageGuardGeneration;
            entry->map_id = map_id;
            entry->stage_kind = grExternalStageRuntimeKind;
            entry->quarantined = false;
            grExternalStageRuntimeActorBindingCount++;
            return entry;
        }
    }
    grExternalStageRuntimeActorBindingMissCount++;
    return NULL;
}

static void grExternalStageHideNativeMapGObj(Ground_GObj* gobj)
{
    HSD_JObj* jobj = gobj == NULL ? NULL : gobj->hsd_obj;

    if (jobj != NULL) {
        HSD_JObjSetFlagsAll(jobj, JOBJ_HIDDEN);
    }
    if (gobj != NULL && gobj->gx_link != HSD_GOBJ_GXLINK_NONE) {
        HSD_GObjGXLink_8039084C(gobj);
        gobj->render_cb = NULL;
    }
}

static void grExternalStageQuarantineNativeMap(GrExternalGuardedGObj* entry)
{
    s32 map_id;

    if (entry == NULL) {
        return;
    }
    map_id = entry->map_id;
    if (!entry->quarantined) {
        entry->quarantined = true;
        if (entry->generation == grExternalStageGuardGeneration) {
            grExternalStageRuntimeActorQuarantineCount++;
            grExternalStageRuntimeLastQuarantinedMapId = map_id;
            if (map_id >= 0 &&
                map_id < GR_EXTERNAL_STAGE_QUARANTINE_MAP_MASK_WORD_BITS)
            {
                grExternalStageRuntimeQuarantinedMapMask |= (1U << map_id);
            } else if (map_id >=
                           GR_EXTERNAL_STAGE_QUARANTINE_MAP_MASK_WORD_BITS &&
                       map_id < GR_EXTERNAL_STAGE_QUARANTINE_MAP_MASK_BITS)
            {
                grExternalStageRuntimeQuarantinedMapMaskHigh |=
                    (1U << (map_id -
                            GR_EXTERNAL_STAGE_QUARANTINE_MAP_MASK_WORD_BITS));
            }
        }
    }
    grExternalStageHideNativeMapGObj(entry->gobj);
}

static void grExternalStageGuardedNativeMapProc(Ground_GObj* gobj)
{
    GrExternalGuardedGObj* entry;
    bool current_generation;
    void (*proc)(Ground_GObj*);

    entry = grExternalStageFindGuardedGObj(gobj);
    if (entry == NULL) {
        grExternalStageRuntimeActorBindingMissCount++;
        return;
    }
    current_generation =
        entry->generation == grExternalStageGuardGeneration;
    proc = entry->proc;
    if (current_generation) {
        grExternalStageRuntimeActorProcCallCount++;
    }
    if (grExternalStageProactivelyQuarantinesMap(entry->stage_kind,
                                                 entry->map_id) ||
        entry->quarantined)
    {
        grExternalStageQuarantineNativeMap(entry);
        return;
    }
    if (proc != NULL) {
        proc(gobj);
    }
    if (grExternalStageGuardNativeMapJObj(gobj)) {
        if (current_generation) {
            grExternalStageRuntimeActorSanitizeCount++;
            grExternalStageRuntimeLastSanitizedMapId = entry->map_id;
        }
        if (grExternalStageQuarantinesSanitizedMap(entry->stage_kind,
                                                  entry->map_id))
        {
            grExternalStageQuarantineNativeMap(entry);
        }
    }
    if (entry->quarantined) {
        grExternalStageQuarantineNativeMap(entry);
    }
}

static void grExternalStageNormalizeProjectRsKalosMap(
    Ground_GObj* gobj, s32 map_id)
{
    HSD_JObj* root;
    HSD_JObj* child;

    if (grExternalStageRuntimeKind != GR_EXTERNAL_STAGE_MEX_DESCRIPTOR ||
        grExternalStageMexInternalStageId != 73 || map_id != 3 ||
        grExternalStageMexCompanionPath == NULL ||
        grExternalStageMexSourceStageFilename == NULL ||
        strcmp(grExternalStageMexCompanionPath, "/MxDtRS.dat") != 0 ||
        strcmp(grExternalStageMexSourceStageFilename, "/GrKal.dat") != 0 ||
        gobj == NULL || gobj->hsd_obj == NULL)
    {
        return;
    }
    root = ((HSD_JObj*) gobj->hsd_obj)->child;
    if (root == NULL || root->u.dobj != NULL || root->aobj != NULL ||
        (root->flags & JOBJ_HIDDEN) || root->scale.x != 1.0F ||
        root->scale.y != 1.0F || root->scale.z != 0.0F ||
        root->rotate.x != 0.0F || root->rotate.y != 0.0F ||
        root->rotate.z != 0.0F || root->translate.x != 0.0F ||
        root->translate.y != 0.0F || root->translate.z != 0.0F)
    {
        return;
    }

    // RS Kalos collapses leftover Final Destination art with zero Z scale.
    // That root owns collision: it must stay visible as well as retain its
    // exact transform and callbacks. Hide only its discarded art children,
    // and exclude the zero component from child scale compensation; otherwise
    // HSD_MtxSRT divides by zero each frame.
    // The pinned source and retained retail display lists are documented in
    // docs/project-rs-native-imports.md in the parent project.
    for (child = root->child; child != NULL; child = child->next) {
        HSD_JObjSetFlagsAll(child, JOBJ_HIDDEN);
    }
    HSD_JObjSetFlags(root, JOBJ_CLASSICAL_SCALE);
}

static void grExternalStageGuardedNativeMapInit(Ground_GObj* gobj)
{
    Ground* ground = gobj == NULL ? NULL : gobj->user_data;
    s32 map_id = ground == NULL ? -1 : ground->map_id;
    GrExternalGuardedGObj* entry;
    void (*init)(Ground_GObj*) = NULL;

    if (map_id >= 0 && map_id < grExternalStageGuardedMapCallbackCount) {
        init = grExternalStageOriginalMapInitCallbacks[map_id];
    }
    entry = grExternalStageBindGuardedGObj(gobj, map_id);
    if (init != NULL) {
        init(gobj);
    }
    grExternalStageNormalizeProjectRsKalosMap(gobj, map_id);
    if (entry != NULL) {
        entry->jobj = gobj->hsd_obj;
    }
    if (grExternalStageProactivelyQuarantinesMap(
            grExternalStageRuntimeKind, map_id))
    {
        if (entry != NULL) {
            grExternalStageQuarantineNativeMap(entry);
        } else {
            grExternalStageHideNativeMapGObj(gobj);
        }
    }
}

static void grExternalStageGuardedNativeMapDestroy(Ground_GObj* gobj)
{
    GrExternalGuardedGObj* entry;
    bool current_generation;
    void (*destroy)(Ground_GObj*);

    entry = grExternalStageFindGuardedGObj(gobj);
    if (entry == NULL) {
        grExternalStageRuntimeActorBindingMissCount++;
        return;
    }
    current_generation =
        entry->generation == grExternalStageGuardGeneration;
    destroy = entry->destroy;
    if (destroy != NULL) {
        destroy(gobj);
    }
    if (current_generation) {
        grExternalStageRuntimeActorBindingReleaseCount++;
    }
    memset(entry, 0, sizeof(*entry));
}

/* Only the validated descriptor path or an exact-module native translation
 * may install these guards. This helper never accepts archive code addresses. */
static bool grExternalStageInstallNativeMapGuards(StageCallbacks* callbacks,
                                                 s32 callback_count)
{
    s32 i;

    if (callbacks == NULL || callback_count < 0 ||
        callback_count > GR_EXTERNAL_STAGE_MAP_CALLBACK_GUARD_MAX)
        return false;
    memset(grExternalStageOriginalMapInitCallbacks, 0,
           sizeof(grExternalStageOriginalMapInitCallbacks));
    memset(grExternalStageOriginalMapProcCallbacks, 0,
           sizeof(grExternalStageOriginalMapProcCallbacks));
    memset(grExternalStageOriginalMapDestroyCallbacks, 0,
           sizeof(grExternalStageOriginalMapDestroyCallbacks));
    grExternalStageGuardedMapCallbackCount = callback_count;
    for (i = 0; i < callback_count; i++) {
        grExternalStageOriginalMapInitCallbacks[i] = callbacks[i].on_init;
        grExternalStageOriginalMapProcCallbacks[i] = callbacks[i].gobj_proc;
        grExternalStageOriginalMapDestroyCallbacks[i] =
            callbacks[i].callback3;
        callbacks[i].on_init = grExternalStageGuardedNativeMapInit;
        if (callbacks[i].gobj_proc != NULL) {
            callbacks[i].gobj_proc = grExternalStageGuardedNativeMapProc;
        }
        callbacks[i].callback3 = grExternalStageGuardedNativeMapDestroy;
    }
    return true;
}

static bool grExternalStageGuardNativeMapProcs(StageCallbacks* callbacks,
                                               s32 callback_count,
                                               GrExternalFunction* function)
{
    return grExternalStageMapCallbackTargetsValid(function, callbacks, callback_count) &&
           grExternalStageInstallNativeMapGuards(callbacks, callback_count);
}

void grExternalStageInitDefaultStageParams(void* params)
{
#ifdef TARGET_PC
    DiscS16* defaults;
#else
    s16* defaults;
#endif
    s32* destination = params;
    s32 i;

    HSD_ASSERT(533, destination != NULL);
    HSD_ASSERT(534, stage_info.param != NULL);
#ifdef TARGET_PC
    defaults = (DiscS16*) ((u8*) stage_info.param + 0x6A);
#else
    defaults = (s16*) ((u8*) stage_info.param + 0x6A);
#endif
    for (i = 0; i < GR_EXTERNAL_DEFAULT_STAGE_PARAM_COUNT; i++) {
#ifdef TARGET_PC
        destination[i] = defaults[i].v;
#else
        destination[i] = defaults[i];
#endif
    }
}

void grExternalStageFinishLoad(void)
{
#ifdef TARGET_PC
    Ground_FinishExternalStageLoad();
#else
    typedef void (*FinishStageLoad)(void);
    FinishStageLoad finish_stage_load = (FinishStageLoad)
        grExternalStageRemapAddress(GR_EXTERNAL_FINISH_STAGE_LOAD_ADDRESS);

    finish_stage_load();
#endif
}

static void grExternalStageSetFailure(u8 reason, const char* detail)
{
    grExternalStageRuntimeFailureReason = reason;
    OSReport("MeleeStageBuilder external stage failure %u: %s\n", reason,
             detail != NULL ? detail : "unk_words");
}

static bool grExternalStageMexPathValid(const char* path)
{
    s32 length;

    if (path == NULL || path[0] != '/') {
        return false;
    }
    for (length = 0; length < GR_CUSTOM_STAGE_PATH_LENGTH; length++) {
        if (path[length] == '\0') {
            break;
        }
    }
    if (length < 6 || length >= GR_CUSTOM_STAGE_PATH_LENGTH) {
        return false;
    }
    return path[length - 4] == '.' && path[length - 3] == 'd' &&
           path[length - 2] == 'a' && path[length - 1] == 't';
}

static bool grExternalStageArchiveImageValid(const u8* data, u32 length)
{
    const HSD_ArchiveHeader* header;
    const HSD_ArchiveRelocationInfo* relocations;
    const HSD_ArchivePublicInfo* public_info;
    const char* symbols;
    u32 offset;
    u32 symbols_size;
    u32 i;

    if (data == NULL || length < sizeof(HSD_ArchiveHeader)) {
        return false;
    }
    header = (const HSD_ArchiveHeader*) data;
    if (header->file_size != length ||
        header->data_size < sizeof(u32) ||
        header->data_size > length - sizeof(HSD_ArchiveHeader) ||
        header->nb_public == 0 || header->nb_extern != 0)
    {
        return false;
    }

    offset = sizeof(HSD_ArchiveHeader) + header->data_size;
    if (header->nb_reloc > (length - offset) /
                                    sizeof(HSD_ArchiveRelocationInfo))
    {
        return false;
    }
    relocations = (const HSD_ArchiveRelocationInfo*) (data + offset);
    offset += header->nb_reloc * sizeof(HSD_ArchiveRelocationInfo);
    if (header->nb_public >
        (length - offset) / sizeof(HSD_ArchivePublicInfo))
    {
        return false;
    }
    public_info = (const HSD_ArchivePublicInfo*) (data + offset);
    offset += header->nb_public * sizeof(HSD_ArchivePublicInfo);
    if (offset >= length) {
        return false;
    }
    symbols = (const char*) data + offset;
    symbols_size = length - offset;

    for (i = 0; i < header->nb_reloc; i++) {
        if (relocations[i].offset > header->data_size - sizeof(u32)) {
            return false;
        }
    }
    for (i = 0; i < header->nb_public; i++) {
        if (public_info[i].offset >= header->data_size ||
            public_info[i].symbol >= symbols_size ||
            memchr(symbols + public_info[i].symbol, '\0',
                   symbols_size - public_info[i].symbol) == NULL)
        {
            return false;
        }
    }
    return true;
}

static HSD_Archive* grExternalStageLoadMexCompanion(void)
{
    HSD_Archive* archive;
    void* data;
    u32 file_size;
    size_t loaded_size;
    s32 entry_num;

    if (grExternalStageMexSourceKind == GR_EXTERNAL_MEX_SOURCE_NONE) {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_SOURCE_MISSING,
                                  "MxDt source kind is not configured");
        return NULL;
    }
    if (grExternalStageLoadedMexCompanion != NULL ||
        grExternalStageLoadedMexCompanionImage != NULL)
    {
        grExternalStageSetFailure(
            GR_EXTERNAL_FAILURE_MEX_FILE_INVALID,
            "MxDt companion ownership was not released before loading");
        return NULL;
    }
    if (!grExternalStageMexPathValid(grExternalStageMexCompanionPath)) {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_PATH_INVALID,
                                  "MxDt companion path is invalid");
        return NULL;
    }
    entry_num = DVDConvertPathToEntrynum(grExternalStageMexCompanionPath);
    if (entry_num < 0) {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_FILE_MISSING,
                                  "MxDt companion is absent from the ISO");
        return NULL;
    }
    file_size = lbFile_8001634C(entry_num);
    if (file_size < sizeof(HSD_ArchiveHeader) ||
        file_size > GR_EXTERNAL_MEX_COMPANION_MAX_SIZE)
    {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_FILE_INVALID,
                                  "MxDt companion size is invalid");
        return NULL;
    }

    data = lbHeap_80015BD0(0, (file_size + 31) & ~31);
    archive = lbHeap_80015BD0(0, sizeof(HSD_Archive));
    if (data == NULL || archive == NULL) {
        if (data != NULL) {
            lbHeap_80015CA8(0, data);
        }
        if (archive != NULL) {
            lbHeap_80015CA8(0, archive);
        }
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_FILE_INVALID,
                                  "MxDt companion allocation failed");
        return NULL;
    }

    loaded_size = 0;
    lbFile_8001668C(grExternalStageMexCompanionPath, (u32*) data,
                    &loaded_size);
    if (loaded_size != file_size ||
        !grExternalStageArchiveImageValid(data, loaded_size) ||
        HSD_ArchiveParse(archive, data, loaded_size) != 0)
    {
        lbHeap_80015CA8(0, data);
        lbHeap_80015CA8(0, archive);
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_FILE_INVALID,
                                  "MxDt companion archive is malformed");
        return NULL;
    }
    grExternalStageLoadedMexCompanion = archive;
    grExternalStageLoadedMexCompanionImage = data;
    grExternalStageLoadedMexCompanionHeapGeneration =
        lbDvdMainHeapGeneration;
    grExternalStageRuntimeMexCompanionArchive = (u32) archive;
    return archive;
}

static bool grExternalStageArchiveRangeValid(HSD_Archive* archive,
                                             const void* address, u32 size)
{
    uintptr_t start;
    uintptr_t value;

    if (archive == NULL || archive->data == NULL || address == NULL ||
        size > archive->header.data_size)
    {
        return false;
    }
    start = (uintptr_t) archive->data;
    value = (uintptr_t) address;
    return value >= start &&
           value - start <= archive->header.data_size - size;
}

static bool grExternalStageMemoryRangeValid(const void* address, u32 size)
{
    u32 value;

    if (address == NULL || size > GR_EXTERNAL_MEM1_END - GR_EXTERNAL_MEM1_START)
    {
        return false;
    }
    value = (u32) address;
    return value >= GR_EXTERNAL_MEM1_START &&
           value - GR_EXTERNAL_MEM1_START <=
               (GR_EXTERNAL_MEM1_END - GR_EXTERNAL_MEM1_START) - size;
}

static bool grExternalStageFunctionArchiveValid(
    HSD_Archive* archive, GrExternalFunction* function)
{
    if (!grExternalStageArchiveRangeValid(archive, function,
                                          sizeof(*function)) ||
        function->code_size <= 0 ||
        function->instruction_relocation_count < 0 ||
        function->instruction_relocation_count >
            GR_EXTERNAL_FUNCTION_RELOCATION_MAX ||
        function->function_entry_count < 0 ||
        function->function_entry_count > GR_EXTERNAL_FUNCTION_ENTRY_MAX ||
        !grExternalStageArchiveRangeValid(
            archive, function->code, function->code_size) ||
        !grExternalStageArchiveRangeValid(
            archive, function->instruction_relocations,
            function->instruction_relocation_count *
                sizeof(GrExternalInstructionRelocation)) ||
        !grExternalStageArchiveRangeValid(
            archive, function->function_entries,
            function->function_entry_count *
                sizeof(GrExternalFunctionEntry)))
    {
        return false;
    }
    return true;
}

static bool grExternalStageArchiveStringValid(HSD_Archive* archive,
                                              const char* value)
{
    u32 remaining;

    if (!grExternalStageArchiveRangeValid(archive, value, 1)) {
        return false;
    }
    remaining =
        archive->header.data_size - ((uintptr_t) value - (uintptr_t) archive->data);
    return memchr(value, '\0', remaining) != NULL;
}

static s32 grExternalStageMexCallbackFamily(u32 on_init, u8* family)
{
    switch (on_init) {
    case GR_EXTERNAL_TSEAK_ON_INIT_ADDRESS:
        *family = GR_EXTERNAL_MEX_CALLBACK_FAMILY_TSEAK;
        return 4;
    case GR_EXTERNAL_TCAPTAIN_ON_INIT_ADDRESS:
        *family = GR_EXTERNAL_MEX_CALLBACK_FAMILY_TCAPTAIN;
        return 4;
    case GR_EXTERNAL_TPIKACHU_ON_INIT_ADDRESS:
        *family = GR_EXTERNAL_MEX_CALLBACK_FAMILY_TPIKACHU;
        return 4;
    case GR_EXTERNAL_GREENS_ON_INIT_ADDRESS:
        *family = GR_EXTERNAL_MEX_CALLBACK_FAMILY_GREENS;
        return 7;
    case GR_EXTERNAL_TDONKEY_ON_INIT_ADDRESS:
        *family = GR_EXTERNAL_MEX_CALLBACK_FAMILY_TDONKEY;
        return 4;
    case GR_EXTERNAL_STORY_ON_INIT_ADDRESS:
        *family = GR_EXTERNAL_MEX_CALLBACK_FAMILY_STORY;
        return 4;
    case GR_EXTERNAL_LAST_ON_INIT_ADDRESS:
        *family = GR_EXTERNAL_MEX_CALLBACK_FAMILY_LAST;
        return 10;
    case GR_EXTERNAL_BATTLE_ON_INIT_ADDRESS:
        *family = GR_EXTERNAL_MEX_CALLBACK_FAMILY_BATTLE;
        return 7;
    case GR_EXTERNAL_OLDPUPUPU_ON_INIT_ADDRESS:
        *family = GR_EXTERNAL_MEX_CALLBACK_FAMILY_OLDPUPUPU;
        return 6;
    case GR_EXTERNAL_OLDYOSHI_ON_INIT_ADDRESS:
        *family = GR_EXTERNAL_MEX_CALLBACK_FAMILY_OLDYOSHI;
        return 6;
    case GR_EXTERNAL_INISHIE1_ON_INIT_ADDRESS:
        *family = GR_EXTERNAL_MEX_CALLBACK_FAMILY_INISHIE1;
        return 4;
    }
    *family = GR_EXTERNAL_MEX_CALLBACK_FAMILY_NONE;
    return -1;
}

static bool grExternalStageRemapMexCallback(u32* callback)
{
    u32 source;
    u32 runtime;

    if (*callback == 0) {
        return true;
    }
    source = *callback;
    grExternalStageRuntimeMexDirectCallbackCount++;
    if (!grExternalStageLookupRemappedAddress(source, &runtime)) {
        grExternalStageRuntimeMexUnmappedCallback = source;
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_CALLBACK_UNMAPPED,
                                  "MxDt callback has no DOL remap");
        return false;
    }
    *callback = runtime;
    grExternalStageRuntimeMexRemappedCallbackCount++;
    return true;
}

static bool grExternalStageRemapMexLifecycle(StageData* stage_data)
{
    s32 i;

    for (i = 3; i <= 9; i++) {
        if (!grExternalStageRemapMexCallback(&((u32*) stage_data)[i])) {
            return false;
        }
    }
    return true;
}

static bool grExternalStageRemapMexMapCallbacks(StageCallbacks* callbacks,
                                                s32 callback_count)
{
    s32 i;
    s32 j;

    for (i = 0; i < callback_count; i++) {
        for (j = 0; j < 4; j++) {
            if (!grExternalStageRemapMexCallback(
                    &((u32*) &callbacks[i])[j]))
            {
                return false;
            }
        }
    }
    return true;
}

static bool grExternalStageConfigureMexTables(HSD_Archive* archive,
                                              GrExternalMexData* mex_data,
                                              s32 source_stage_id,
                                              s32 host_stage_id)
{
    GrExternalMexStageTable* stage_table = mex_data->stage;
    GrExternalPlaylist* playlists;
    GrExternalPlaylist* playlist;
    GrExternalStageSound* sounds;
    GrExternalMexMusicTable* music;
    s32 stage_count = mex_data->metadata->internal_stage_count;
    s32 bgm_count = mex_data->metadata->bgm_count;
    s32 i;

    if (host_stage_id < 0 || host_stage_id >= GR_EXTERNAL_MAX_STAGE_ID) {
        return false;
    }
    if (stage_table != NULL) {
        if (!grExternalStageArchiveRangeValid(archive, stage_table,
                                              sizeof(*stage_table)))
        {
            return false;
        }
        sounds = stage_table->sounds;
        if (sounds != NULL) {
            if (!grExternalStageArchiveRangeValid(
                    archive, sounds,
                    stage_count * sizeof(GrExternalStageSound)))
            {
                return false;
            }
            grExternalStageSounds[host_stage_id] = sounds[source_stage_id];
        }
        playlists = stage_table->playlists;
        if (playlists != NULL) {
            if (!grExternalStageArchiveRangeValid(
                    archive, playlists,
                    stage_count * sizeof(GrExternalPlaylist)))
            {
                return false;
            }
            playlist = &playlists[source_stage_id];
            if (playlist->count < 0 ||
                playlist->count > GR_EXTERNAL_MEX_PLAYLIST_ENTRY_MAX ||
                (playlist->count > 0 &&
                 !grExternalStageArchiveRangeValid(
                     archive, playlist->entries,
                     playlist->count * sizeof(GrExternalPlaylistEntry))))
            {
                return false;
            }
            if (playlist->count > 0) {
                grExternalStageMexPlaylist = playlist;
                grExternalStagePlaylists[host_stage_id] = *playlist;
            }
        }
    }

    music = mex_data->music;
    if (music != NULL && bgm_count > 0) {
        if (!grExternalStageArchiveRangeValid(archive, music, sizeof(*music)) ||
            music->filenames == NULL ||
            !grExternalStageArchiveRangeValid(
                archive, music->filenames, bgm_count * sizeof(char*)))
        {
            return false;
        }
        for (i = 0; i < bgm_count; i++) {
            if (music->filenames[i] != NULL &&
                !grExternalStageArchiveStringValid(archive,
                                                   music->filenames[i]))
            {
                return false;
            }
        }
        grExternalStageMexMusicFilenames = music->filenames;
        grExternalStageMexMusicFilenameCount = bgm_count;
    }
    return true;
}

static bool grExternalStageMexStageFilenameMatches(const char* descriptor,
                                                   const char* configured)
{
    if (descriptor == NULL || configured == NULL) {
        return false;
    }
    if (*descriptor == '/') {
        descriptor++;
    }
    if (*configured == '/') {
        configured++;
    }
    if (*descriptor == '\0' || *configured == '\0' ||
        strchr(descriptor, '/') != NULL ||
        strchr(descriptor, '\\') != NULL ||
        strchr(configured, '/') != NULL ||
        strchr(configured, '\\') != NULL)
    {
        return false;
    }
    return strcmp(descriptor, configured) == 0;
}

static bool grExternalStageConfigureMexDescriptor(StageData* host_stage_data)
{
    HSD_Archive* archive;
    GrExternalMexData* mex_data;
    GrExternalMexMetadata* metadata;
    StageData* descriptor;
    StageData** descriptors;
    StageCallbacks* runtime_callbacks;
    u32 remapped_callbacks;
    s32 callback_count;
    s32 runtime_callback_count;
    s32 moving_count;
    s32 i;
    u8 family;

    if (!grExternalStageMexPathValid(
            grExternalStageMexSourceStageFilename))
    {
        grExternalStageSetFailure(
            GR_EXTERNAL_FAILURE_MEX_STAGE_FILENAME_MISSING,
            "MxDt source stage filename is missing or invalid");
        return false;
    }
    archive = grExternalStageLoadMexCompanion();
    if (archive == NULL) {
        return false;
    }
    mex_data = HSD_ArchiveGetPublicAddress(archive, "mexData");
    grExternalStageRuntimeMexData = (u32) mex_data;
    if (!grExternalStageArchiveRangeValid(archive, mex_data,
                                          sizeof(*mex_data)))
    {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_DATA_MISSING,
                                  "MxDt mexData root is missing");
        return false;
    }
    metadata = mex_data->metadata;
    if (!grExternalStageArchiveRangeValid(archive, metadata,
                                          sizeof(*metadata)) ||
        metadata->version_major != 1 ||
        metadata->internal_stage_count <= 0 ||
        metadata->internal_stage_count > 4096 ||
        metadata->bgm_count < 0 || metadata->bgm_count > 4096)
    {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_METADATA_INVALID,
                                  "MxDt metadata is invalid");
        return false;
    }
    if (grExternalStageMexInternalStageId >=
        metadata->internal_stage_count)
    {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_STAGE_ID_INVALID,
                                  "MxDt internal stage ID is out of range");
        return false;
    }
    descriptors = mex_data->stage_desc;
    if (!grExternalStageArchiveRangeValid(
            archive, descriptors,
            metadata->internal_stage_count * sizeof(StageData*)))
    {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_DATA_MISSING,
                                  "MxDt stage descriptor table is missing");
        return false;
    }
    descriptor = descriptors[grExternalStageMexInternalStageId];
    grExternalStageRuntimeMexDescriptor = (u32) descriptor;
    if (descriptor == NULL) {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_DESCRIPTOR_MISSING,
                                  "MxDt stage descriptor is null");
        return false;
    }
    if (!grExternalStageArchiveRangeValid(archive, descriptor,
                                          sizeof(*descriptor)) ||
        descriptor->grkind !=
            grExternalStageMexInternalStageId ||
        !grExternalStageArchiveStringValid(archive, descriptor->data1))
    {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_DESCRIPTOR_INVALID,
                                  "MxDt stage descriptor is invalid");
        return false;
    }
    if (!grExternalStageMexStageFilenameMatches(
            descriptor->data1, grExternalStageMexSourceStageFilename))
    {
        grExternalStageSetFailure(
            GR_EXTERNAL_FAILURE_MEX_STAGE_FILENAME_MISMATCH,
            "MxDt descriptor filename does not match the configured source");
        return false;
    }

    callback_count = grExternalStageMexCallbackFamily(
        (u32) descriptor->on_init, &family);
    grExternalStageRuntimeMexCallbackFamily = family;
    grExternalStageRuntimeMexMapCallbackCount = callback_count;
    grExternalStageRuntimeMexMapCallbacks = (u32) descriptor->callbacks;
    if (callback_count <= 0 ||
        callback_count > GR_EXTERNAL_STAGE_MEX_MAP_CALLBACK_MAX)
    {
        grExternalStageSetFailure(
            GR_EXTERNAL_FAILURE_MEX_CALLBACK_FAMILY_UNSUPPORTED,
            "MxDt stage callback family is unsupported");
        return false;
    }
    if (grExternalStageArchiveRangeValid(
            archive, descriptor->callbacks,
            callback_count * sizeof(StageCallbacks)))
    {
        grExternalStageRuntimeMexMapCallbackMode =
            GR_EXTERNAL_MEX_MAP_CALLBACK_MODE_ARCHIVE;
        memcpy(grExternalStageRuntimeMexMapCallbackData,
               descriptor->callbacks,
               callback_count * sizeof(StageCallbacks));
        runtime_callbacks = grExternalStageRuntimeMexMapCallbackData;
        if (!grExternalStageRemapMexMapCallbacks(runtime_callbacks,
                                                 callback_count))
        {
            return false;
        }
    } else if (grExternalStageArchiveRangeValid(
                   archive, descriptor->callbacks, 1))
    {
        grExternalStageSetFailure(
            GR_EXTERNAL_FAILURE_MEX_MAP_CALLBACKS_INVALID,
            "MxDt archive map callback table is truncated");
        return false;
    } else {
        if (!grExternalStageLookupConfiguredAddress(
                (u32) descriptor->callbacks, &remapped_callbacks) ||
            (remapped_callbacks & 3) != 0 ||
            !grExternalStageMemoryRangeValid(
                (StageCallbacks*) remapped_callbacks,
                callback_count * sizeof(StageCallbacks)))
        {
            grExternalStageSetFailure(
                GR_EXTERNAL_FAILURE_MEX_MAP_CALLBACK_TABLE_UNMAPPED,
                "MxDt direct map callback table has no exact DOL remap");
            return false;
        }
        grExternalStageRuntimeMexMapCallbackMode =
            GR_EXTERNAL_MEX_MAP_CALLBACK_MODE_DIRECT_REMAP;
        memcpy(grExternalStageRuntimeMexMapCallbackData,
               (StageCallbacks*) remapped_callbacks,
               callback_count * sizeof(StageCallbacks));
        runtime_callbacks = grExternalStageRuntimeMexMapCallbackData;
    }
    runtime_callback_count = callback_count;
    if (family == GR_EXTERNAL_MEX_CALLBACK_FAMILY_OLDPUPUPU) {
        memcpy(&runtime_callbacks[callback_count],
               grExternalStageOldPupupuActorCallbacks,
               sizeof(grExternalStageOldPupupuActorCallbacks));
        runtime_callback_count +=
            ARRAY_SIZE(grExternalStageOldPupupuActorCallbacks);
    }
    if (!grExternalStageGuardNativeMapProcs(runtime_callbacks,
                                            runtime_callback_count, NULL))
    {
        grExternalStageSetFailure(
            GR_EXTERNAL_FAILURE_MEX_MAP_CALLBACKS_INVALID,
            "MxDt map callbacks contain invalid targets or exceed capacity");
        return false;
    }
    grExternalStageRuntimeMexResolvedMapCallbacks =
        (u32) runtime_callbacks;

    moving_count = (s32) descriptor->joint_count;
    grExternalStageRuntimeMexMovingCollision = (u32) descriptor->joints;
    grExternalStageRuntimeMexMovingCollisionCount = moving_count;
    if (moving_count < 0 ||
        moving_count > GR_EXTERNAL_MEX_MOVING_COLLISION_MAX ||
        (moving_count > 0 &&
         !grExternalStageArchiveRangeValid(
             archive, descriptor->joints, moving_count * sizeof(S16Vec3))))
    {
        grExternalStageSetFailure(
            GR_EXTERNAL_FAILURE_MEX_MOVING_COLLISION_INVALID,
            "MxDt moving-collision table is invalid");
        return false;
    }
    for (i = 0; i < moving_count; i++) {
        if (descriptor->joints[i].y < 0 ||
            descriptor->joints[i].y >= callback_count)
        {
            grExternalStageSetFailure(
                GR_EXTERNAL_FAILURE_MEX_MOVING_COLLISION_INVALID,
                "MxDt moving-collision map ID is invalid");
            return false;
        }
    }

    grExternalStageRuntimeData = *descriptor;
    grExternalStageRuntimeData.callbacks = runtime_callbacks;
    grExternalStageRuntimeData.grkind =
        host_stage_data->grkind;
    grExternalStageRuntimeData.data1 = host_stage_data->data1;
    if (!grExternalStageRemapMexLifecycle(&grExternalStageRuntimeData)) {
        return false;
    }
    if (!grExternalStageLifecycleCallbackTargetsValid(
            NULL, &grExternalStageRuntimeData))
    {
        grExternalStageSetFailure(
            GR_EXTERNAL_FAILURE_MEX_DESCRIPTOR_INVALID,
            "MxDt lifecycle callbacks contain invalid executable targets");
        return false;
    }
    if (!grExternalStageConfigureMexTables(
            archive, mex_data, grExternalStageMexInternalStageId,
            host_stage_data->grkind))
    {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_DESCRIPTOR_INVALID,
                                  "MxDt stage support tables are invalid");
        return false;
    }
    grExternalStageRuntimeLoadStatus =
        GR_EXTERNAL_RUNTIME_FUNCTIONS_RELOCATED;
    return true;
}

static bool grExternalStageRelocateFunction(GrExternalFunction* function)
{
    s32 i;

    if (function == NULL || function->code == NULL ||
        function->code_size < sizeof(u32) ||
        function->instruction_relocation_count < 0)
    {
        return false;
    }

    for (i = 0; i < function->instruction_relocation_count; i++) {
        GrExternalInstructionRelocation* relocation =
            &function->instruction_relocations[i];
        u32 command = relocation->command_and_offset >> 24;
        u32 code_offset = relocation->command_and_offset & 0x00FFFFFF;
        u8* patch;
        u32 target;

        if (code_offset + 4 > (u32) function->code_size) {
            return false;
        }
        patch = function->code + code_offset;
        target = relocation->target;
        if ((target & 0xF0000000) != 0x80000000) {
            if (target >= (u32) function->code_size) {
                return false;
            }
            target += (u32) function->code;
        } else {
            target = grExternalStageRemapAddress(target);
        }

        switch (command) {
        case 1:
            *(u32*) patch = target;
            break;
        case 4:
            *(u16*) patch = target & 0xFFFF;
            break;
        case 6:
            if ((target & 0x8000) != 0) {
                target += 0x10000;
            }
            *(u16*) patch = target >> 16;
            break;
        case 10: {
            s32 relative = (s32) target - (s32) patch;
            *(u32*) patch =
                (*(u32*) patch & 0xFC000003) | (relative & 0x03FFFFFC);
            if (relocation->target == 0x80223908) {
                grExternalStageRuntimeFactoryRemapCount++;
                grExternalStageRuntimeFactoryAddress = target;
                grExternalStageRuntimeFactoryPatchAddress = (u32) patch;
                grExternalStageRuntimeFactoryInstruction = *(u32*) patch;
            }
            break;
        }
        case 26:
            *(u32*) patch = target - (u32) patch;
            break;
        default:
            return false;
        }
    }

    for (i = 0; i + 4 <= function->code_size; i += 4) {
        u32* value = (u32*) (function->code + i);
        u32 remapped = grExternalStageRemapAddress(*value);

        if (remapped != *value) {
            *value = remapped;
        }
    }
    for (i = 0; i + 8 <= function->code_size; i += 4) {
        grExternalStageRemapSplitAddress((u32*) (function->code + i),
                                         (u32*) (function->code + i + 4));
    }

    DCFlushRange(function->code, function->code_size);
    ICInvalidateRange(function->code, function->code_size);
    return true;
}

static bool grExternalStageApplyFunctionTable(GrExternalFunction* function,
                                              u32* table, s32 table_count)
{
    s32 i;

    if (!grExternalStageRelocateFunction(function) ||
        function->function_entry_count < 0)
    {
        return false;
    }
    for (i = 0; i < function->function_entry_count; i++) {
        GrExternalFunctionEntry* entry = &function->function_entries[i];

        if ((entry->index & 0x80000000) != 0 ||
            entry->index >= (u32) table_count ||
            (entry->code_offset & 3) != 0 ||
            entry->code_offset >
                (u32) function->code_size - sizeof(u32))
        {
            return false;
        }
        table[entry->index] = (u32) (function->code + entry->code_offset);
    }
    return true;
}

static bool grExternalStageFunctionCodeRangeValid(
    GrExternalFunction* function, const void* address, u32 size)
{
    u32 start;
    u32 value;

    if (function == NULL || function->code == NULL ||
        function->code_size < 0 || size > (u32) function->code_size)
    {
        return false;
    }
    start = (u32) function->code;
    value = (u32) address;
    return value >= start &&
           value - start <= (u32) function->code_size - size;
}

static bool grExternalStageCallbackAddressInRange(
    const void* callback, const u8* start, const u8* end)
{
    u32 value = (u32) callback;
    u32 first = (u32) start;
    u32 limit = (u32) end;

    return (value & 3) == 0 && first < limit && value >= first &&
           value <= limit - sizeof(u32);
}

static bool grExternalStageCallbackTargetValid(
    GrExternalFunction* function, const void* callback)
{
#ifdef TARGET_PC
    /* Only pointers obtained from typed compiled-native tables are accepted. */
    return grExternalNativeCallbackKnown(callback);
#else
    if (callback == NULL) {
        return true;
    }
    if (grExternalStageFunctionCodeRangeValid(
            function, callback, sizeof(u32)))
    {
        return true;
    }
    return grExternalStageCallbackAddressInRange(
               callback, __ExternalInitStart, __ExternalInitEnd) ||
           grExternalStageCallbackAddressInRange(
               callback, __ExternalTextStart, __ExternalTextEnd);
#endif
}

static bool grExternalStageMapCallbackTargetsValid(
    GrExternalFunction* function, StageCallbacks* callbacks,
    s32 callback_count)
{
    s32 i;
    s32 j;

    if (callbacks == NULL || callback_count < 0 ||
        callback_count > GR_EXTERNAL_STAGE_MAP_CALLBACK_GUARD_MAX)
    {
        return false;
    }
    for (i = 0; i < callback_count; i++) {
#ifdef TARGET_PC
        const void* targets[] = { (void*) callbacks[i].on_init,
            (void*) callbacks[i].callback1, (void*) callbacks[i].gobj_proc,
            (void*) callbacks[i].callback3 };
        for (j = 0; j < 4; j++) {
            if (!grExternalStageCallbackTargetValid(function, targets[j])) return false;
        }
#else
        for (j = 0; j < 4; j++) {
            if (!grExternalStageCallbackTargetValid(
                    function, (void*) ((u32*) &callbacks[i])[j]))
            {
                return false;
            }
        }
#endif
    }
    return true;
}

static bool grExternalStageLifecycleCallbackTargetsValid(
    GrExternalFunction* function, StageData* stage_data)
{
    s32 i;

    if (stage_data == NULL) {
        return false;
    }
#ifdef TARGET_PC
    {
        const void* targets[] = { (void*) stage_data->on_init,
            (void*) stage_data->on_demo_init, (void*) stage_data->on_load,
            (void*) stage_data->on_start, (void*) stage_data->callback4,
            (void*) stage_data->on_touch_line, (void*) stage_data->on_check_shadow_render };
        for (i = 0; i < 7; i++) {
            if (!grExternalStageCallbackTargetValid(function, targets[i])) return false;
        }
    }
#else
    for (i = 3; i <= 9; i++) {
        if (!grExternalStageCallbackTargetValid(
                function, (void*) ((u32*) stage_data)[i]))
        {
            return false;
        }
    }
#endif
    return true;
}

static bool grExternalStageConfigureItem(HSD_Archive* archive)
{
    GrExternalItemFunctions* item_functions =
        HSD_ArchiveGetPublicAddress(archive, "itFunction");
    s32 i;

    if (!grExternalStageArchiveRangeValid(
            archive, item_functions, sizeof(*item_functions)) ||
        item_functions->count != 1 ||
        !grExternalStageFunctionArchiveValid(
            archive, item_functions->functions[0]))
    {
        return false;
    }

    // M-ex allocates a zeroed callback table for every custom item, then
    // applies only the entries present in itFunction. Our borrowed vanilla
    // slot must follow the same contract or omitted callbacks inherit the
    // previous stage item (Heiho), which makes Sector Z's laser behave and
    // render like a Shy Guy.
    memset(&it_803F4D20[GR_EXTERNAL_STAGE_ITEM_INDEX], 0,
            sizeof(ItemLogicTable));
    for (i = 0; i < item_functions->count; i++) {
        if (!grExternalStageApplyFunctionTable(
                item_functions->functions[i],
                (u32*) &it_803F4D20[GR_EXTERNAL_STAGE_ITEM_INDEX],
                sizeof(ItemLogicTable) / sizeof(u32)))
        {
            return false;
        }
    }
    if (stage_info.itemdata != NULL && GR_CUSTOM_PTR_AT(struct GroundItemData, stage_info.itemdata, 0) != NULL) {
        struct GroundItemData* item = GR_CUSTOM_PTR_AT(struct GroundItemData, stage_info.itemdata, 0);
        if (item->unk0 == 5000) item->unk0 = GR_EXTERNAL_STAGE_ITEM_KIND;
    }
    return true;
}

#ifdef TARGET_PC
#include "grexternal_native.inc"
#endif

StageData* grExternalStageConfigureArchive(HSD_Archive* archive,
                                           StageData* host_stage_data,
                                           char* original_data_path)
{
    GrExternalFunction* function;
    GrExternalPlaylist* playlist;
    UnkStageDat* map_head;
    GrKind expected_host;

    if (grExternalStagePendingKind == GR_EXTERNAL_STAGE_NONE) {
        return host_stage_data;
    }
#ifdef TARGET_PC
    return grExternalNativeConfigureArchive(archive, host_stage_data, original_data_path);
#endif
    expected_host = grExternalStageExpectedHostStageId;
    grExternalStageRuntimeArchive = (u32) archive;
    grExternalStageRuntimeHostData = (u32) host_stage_data;
    grExternalStageRuntimeHostStageId =
        host_stage_data == NULL ? -1 : host_stage_data->grkind;
    if (archive == NULL) {
        grExternalStageRuntimeFailureReason =
            GR_EXTERNAL_FAILURE_STAGE_ARCHIVE_MISSING;
        return NULL;
    }
    if (host_stage_data == NULL) {
        grExternalStageRuntimeFailureReason =
            GR_EXTERNAL_FAILURE_HOST_DATA_MISSING;
        return NULL;
    }
    if (host_stage_data->grkind != expected_host) {
        grExternalStageRuntimeFailureReason =
            GR_EXTERNAL_FAILURE_HOST_STAGE_MISMATCH;
        return NULL;
    }

    map_head = HSD_ArchiveGetPublicAddress(archive, "map_head");
    if (map_head == NULL || map_head->unk8 == NULL || map_head->unkC <= 0) {
        grExternalStageRuntimeFailureReason =
            GR_EXTERNAL_FAILURE_MAP_HEAD_INVALID;
        return NULL;
    }
    grExternalStageRuntimeMapHead = (u32) map_head;
    grExternalStageRuntimeConfiguredMapCount = map_head->unkC;
    grExternalStageRuntimeLoadStatus = GR_EXTERNAL_RUNTIME_ARCHIVE_VALIDATED;

    grExternalStageOriginalHostData = *host_stage_data;
    grExternalStageOriginalHostData.data1 = original_data_path;
    if (grExternalStageUsesMexDescriptor()) {
        if (!grExternalStageConfigureMexDescriptor(host_stage_data)) {
            return NULL;
        }
    } else {
        function = HSD_ArchiveGetPublicAddress(archive, "grFunction");
        if (function == NULL) {
            grExternalStageRuntimeFailureReason =
                GR_EXTERNAL_FAILURE_GR_FUNCTION_MISSING;
            return NULL;
        }
        if (!grExternalStageFunctionArchiveValid(archive, function)) {
            grExternalStageRuntimeFailureReason =
                GR_EXTERNAL_FAILURE_GR_FUNCTION_INVALID;
            return NULL;
        }
        grExternalStageRuntimeData = *host_stage_data;
        if (!grExternalStageApplyFunctionTable(
                function, (u32*) &grExternalStageRuntimeData,
                sizeof(StageData) / sizeof(u32)))
        {
            grExternalStageRuntimeFailureReason =
                GR_EXTERNAL_FAILURE_GR_FUNCTION_INVALID;
            return NULL;
        }
        if (!grExternalStageLifecycleCallbackTargetsValid(
                function, &grExternalStageRuntimeData))
        {
            grExternalStageRuntimeFailureReason =
                GR_EXTERNAL_FAILURE_GR_FUNCTION_INVALID;
            return NULL;
        }
        if (grExternalStageRuntimeData.callbacks == NULL ||
            map_head->unkC > GR_EXTERNAL_STAGE_MAP_CALLBACK_GUARD_MAX ||
            !grExternalStageFunctionCodeRangeValid(
                function, grExternalStageRuntimeData.callbacks,
                map_head->unkC * sizeof(StageCallbacks)))
        {
            grExternalStageRuntimeFailureReason =
                GR_EXTERNAL_FAILURE_GR_FUNCTION_INVALID;
            return NULL;
        }
        memcpy(grExternalStageRuntimeMapCallbackData,
               grExternalStageRuntimeData.callbacks,
               map_head->unkC * sizeof(StageCallbacks));
        grExternalStageRuntimeData.callbacks =
            grExternalStageRuntimeMapCallbackData;
        if (!grExternalStageGuardNativeMapProcs(
                grExternalStageRuntimeData.callbacks, map_head->unkC,
                function))
        {
            grExternalStageRuntimeFailureReason =
                GR_EXTERNAL_FAILURE_GR_FUNCTION_INVALID;
            return NULL;
        }
        grExternalStageRuntimeLoadStatus =
            GR_EXTERNAL_RUNTIME_FUNCTIONS_RELOCATED;
    }
    if (grExternalStageUsesCustomItem() &&
        !grExternalStageConfigureItem(archive))
    {
        grExternalStageRuntimeFailureReason =
            GR_EXTERNAL_FAILURE_ITEM_FUNCTION_INVALID;
        return NULL;
    }
    if (stage_info.param == NULL) {
        grExternalStageRuntimeFailureReason =
            GR_EXTERNAL_FAILURE_STAGE_PARAM_MISSING;
        return NULL;
    }

    playlist = grExternalStageGetPlaylist();
    if (playlist == NULL && !grExternalStageUsesMexDescriptor()) {
        grExternalStageRuntimeFailureReason =
            GR_EXTERNAL_FAILURE_PLAYLIST_MISSING;
        return NULL;
    }
    if (playlist != NULL && expected_host >= 0 &&
        expected_host < GR_EXTERNAL_MAX_STAGE_ID)
    {
        if (!grExternalStageUsesMexDescriptor()) {
            grExternalStageSounds[expected_host].ssm_id = 0;
        }
        grExternalStagePlaylists[expected_host] = *playlist;
    }
    grExternalStageActiveKind = grExternalStagePendingKind;
    grExternalStageRuntimeDataValid = true;
    grExternalStageRuntimeLoadStatus = GR_EXTERNAL_RUNTIME_CONFIGURED;
    *host_stage_data = grExternalStageRuntimeData;
    grExternalStageModifiedHostData = host_stage_data;
    return host_stage_data;
}

void grExternalStageObserveGroundCreate(s32 map_id, UnkStageDat* map_head,
                                        HSD_GObj* gobj)
{
    if (grExternalStageRuntimeKind == GR_EXTERNAL_STAGE_NONE) {
        return;
    }
    grExternalStageRuntimeGroundCreateCount++;
    grExternalStageRuntimeLastMapId = map_id;
    grExternalStageRuntimeMapHead = (u32) (uintptr_t) map_head;
#ifdef TARGET_PC
    grExternalStageNativeMapHead = map_head;
#endif
    grExternalStageRuntimeGroundMapCount =
        map_head == NULL ? -1 : map_head->unkC;
    grExternalStageRuntimeLastGroundGObj = (u32) gobj;
    grExternalStageRuntimeLoadStatus = GR_EXTERNAL_RUNTIME_GROUND_REQUESTED;
}

void grExternalStageObserveGroundResult(HSD_GObj* gobj)
{
    if (grExternalStageRuntimeKind != GR_EXTERNAL_STAGE_NONE) {
        grExternalStageRuntimeLastGroundGObj = (u32) gobj;
    }
}

void grExternalStageObserveObjectAttach(HSD_GObj* gobj, u8 requested_kind,
                                        void* object)
{
    if (grExternalStageRuntimeKind == GR_EXTERNAL_STAGE_NONE) {
        return;
    }
    grExternalStageRuntimeObjectAttachCount++;
    grExternalStageRuntimeObjectExistingKind =
        gobj == NULL ? 0xFF : gobj->obj_kind;
    grExternalStageRuntimeObjectRequestedKind = requested_kind;
    grExternalStageRuntimeObjectGObj = (u32) gobj;
    grExternalStageRuntimeObjectAddress = (u32) object;
}

void grExternalStageObserveLifecycle(u8 status, void* callback)
{
    if (grExternalStageRuntimeKind == GR_EXTERNAL_STAGE_NONE) {
        return;
    }
    grExternalStageRuntimeLifecycleStatus = status;
    grExternalStageRuntimeLifecycleCallback = (u32) callback;
}

StageData* grExternalStageGetRuntimeData(GrKind stage_id)
{
    if (!grExternalStageRuntimeDataValid ||
        grExternalStageRuntimeData.grkind != stage_id)
    {
        return NULL;
    }
    return &grExternalStageRuntimeData;
}

StageData* grExternalStageGetActiveRuntimeData(void)
{
    return grExternalStageRuntimeDataValid ? &grExternalStageRuntimeData : NULL;
}

static const char* grExternalStageGetMexBgmPath(s32 bgm_id)
{
    const char* filename;
    s32 length;

    if (grExternalStageActiveKind != GR_EXTERNAL_STAGE_MEX_DESCRIPTOR ||
        bgm_id < 0 || bgm_id >= grExternalStageMexMusicFilenameCount ||
        grExternalStageMexMusicFilenames == NULL)
    {
        return NULL;
    }
    filename = grExternalStageMexMusicFilenames[bgm_id];
    if (filename == NULL) {
        return NULL;
    }
    length = strlen(filename);
    if (length <= 4 || length >= GR_EXTERNAL_MEX_BGM_PATH_MAX - 7 ||
        strchr(filename, '\\') != NULL)
    {
        return NULL;
    }
    if (filename[0] == '/') {
        return DVDConvertPathToEntrynum(filename) >= 0 ? filename : NULL;
    }
    if (strchr(filename, '/') != NULL) {
        return NULL;
    }

    grExternalStageMexResolvedBgmPath[0] = '/';
    strcpy(&grExternalStageMexResolvedBgmPath[1], filename);
    if (DVDConvertPathToEntrynum(grExternalStageMexResolvedBgmPath) >= 0) {
        return grExternalStageMexResolvedBgmPath;
    }

    strcpy(grExternalStageMexResolvedBgmPath, "/audio/");
    strcpy(&grExternalStageMexResolvedBgmPath[7], filename);
    if (DVDConvertPathToEntrynum(grExternalStageMexResolvedBgmPath) >= 0) {
        return grExternalStageMexResolvedBgmPath;
    }
    return NULL;
}

bool grExternalStageChooseBgm(s32* bgm_id)
{
    GrExternalPlaylist* playlist;
    s32 total_chance = 0;
    s32 roll;
    s32 i;

    if (bgm_id == NULL || grExternalStageActiveKind == GR_EXTERNAL_STAGE_NONE) {
        return false;
    }
    playlist = grExternalStageGetPlaylist();
    if (playlist == NULL || playlist->count <= 0) {
        return false;
    }
    for (i = 0; i < playlist->count; i++) {
        total_chance += playlist->entries[i].chance;
    }
    if (total_chance <= 0) {
        return false;
    }
    roll = HSD_Randi(total_chance);
    for (i = 0; i < playlist->count - 1; i++) {
        if (roll < playlist->entries[i].chance) {
            break;
        }
        roll -= playlist->entries[i].chance;
    }
    *bgm_id = playlist->entries[i].bgm;
    return true;
}

const char* grExternalStageGetBgmPath(s32 bgm_id)
{
    GrExternalPlaylist* playlist;
    const char* mex_path;
    s32 i;

    if (grExternalStageActiveKind == GR_EXTERNAL_STAGE_NONE) {
        return NULL;
    }
    mex_path = grExternalStageGetMexBgmPath(bgm_id);
    if (mex_path != NULL) {
        return mex_path;
    }
    playlist = grExternalStageGetPlaylist();
    if (playlist == NULL) {
        return NULL;
    }
    for (i = 0; i < playlist->count; i++) {
        if (playlist->entries[i].bgm == bgm_id) {
            return grExternalStageGetAnyBgmPath(bgm_id);
        }
    }
    return NULL;
}

bool grExternalStagePlayBgm(s32 bgm_id)
{
    const char* path = grExternalStageGetBgmPath(bgm_id);

    if (path == NULL) {
        return false;
    }
    return grExternalStagePlayAnyBgm(bgm_id);
}

bool grExternalStagePlayAnyBgm(s32 bgm_id)
{
    const char* path = grExternalStageGetMexBgmPath(bgm_id);

    if (path == NULL) {
        path = grExternalStageGetAnyBgmPath(bgm_id);
    }

    if (path == NULL) {
        return false;
    }
    return lbAudioAx_PlayStageMusicPath(path);
}

#endif
