#include "stage.h"

#include <melee/gm/gm_unsplit.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gr/ground.h>
#if MELEE_STAGE_BUILDER_MOD
#include <melee/gm/gmcustomsettings.h>
#include <melee/gr/grcustomhost.h>
#include <melee/gr/grcustommeta.h>
#include <melee/gr/grcustommusic.h>
#include <melee/gr/grexternal.h>
#include <melee/gr/grdatfiles.h>
#include <melee/gr/grinishie1.h>
#include <melee/gr/groldyoshi.h>
#include <melee/mn/mncustomstagecatalog.h>
#include <melee/mn/mnstagesel.h>
#endif
#include <melee/gr/grizumi.h>
#include <melee/gr/inlines.h>
#include <melee/gr/grpstadium.h>
#include <melee/gr/types.h>
#include <melee/lb/lbaudio_ax.h>
#include <melee/lb/lbvector.h>
#include <melee/mp/mplib.h>

#include <sysdolphin/baselib/debug.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/random.h>
#include <sysdolphin/baselib/rumble.h>

extern struct StageInfo stage_info;
#if MELEE_STAGE_BUILDER_MOD
extern StageData grSt_StageData, grIz_StageData, grGr_StageData, grOp_StageData,
    grNBa_StageData, grNLa_StageData, grTCa_StageData, grTDk_StageData,
    grTPk_StageData, grTSk_StageData;
extern u16 grCustomStageMetaStageIndexBySssSlot
    [GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT];
extern u8 grCustomStageExternalKindBySssSlot
    [GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT];

// Stage init needs both ids at once:
// - physical host stage for the DAT path/archive load
// - runtime stage for stage kind callbacks/params seeded during init
GrKind grCustomStageRuntimeInitStageId = -1;

// Indexed by the stage-select/load ID written from mnStageSel_803F06D0[].xB,
// not by the visual SSS tile position.
u8 grCustomStageBaseOverrideBySlot[GR_CUSTOM_STAGE_OVERRIDE_COUNT] = { 0 };
u8 grCustomStagePhysicalOverrideByLoadId[GR_CUSTOM_STAGE_OVERRIDE_COUNT] = { 0 };
char grCustomStageDatPathByLoadId[GR_CUSTOM_STAGE_OVERRIDE_COUNT]
                                 [GR_CUSTOM_STAGE_PATH_LENGTH] = { { 1 } };
u8 grCustomStageBaseOverrideBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT] = {
    0,
};
u8 grCustomStagePhysicalOverrideBySssSlot
    [GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT] = { 0 };
char grCustomStageDatPathBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                  [GR_CUSTOM_STAGE_PATH_LENGTH] = { { 1 } };
u8 grCustomStageMexSourceKindBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT] = {
    0,
};
u16 grCustomStageMexInternalIdBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT] = {
    0,
};
char grCustomStageMexCompanionPathBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                           [GR_CUSTOM_STAGE_PATH_LENGTH] = {
                                               { 1 },
                                           };
char grCustomStageMexSourceStageFilenameBySssSlot
    [GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT][GR_CUSTOM_STAGE_PATH_LENGTH] = {
        { 1 },
    };
u8 grCustomStagePreviewFlags[4] = { 0 };
u8 grCustomStageApplyUcf = 1;
u8 grCustomStageUnlockAllCharacters = 1;
u8 grCustomStageUnlockAllTrophies = 1;
u8 grCustomStageBootToVsCss = 0xFF;
u8 grCustomStageDisableItems = 0xFF;
u8 grCustomStageDisableRumble = 0xFF;
u8 grCustomStageTournamentStockCount = 4;
u8 grCustomStageTournamentTimerMinutes = 8;
u8 grCustomStageMusicCountBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT] = {
    0,
};
s16 grCustomStageMusicIdBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                    [GR_CUSTOM_STAGE_MAX_MUSIC_TRACKS] = {
                                        { -1 },
                                    };
u16 grCustomStageMusicWeightBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                        [GR_CUSTOM_STAGE_MAX_MUSIC_TRACKS] = {
                                            { 0 },
                                        };
u8 grCustomStageRandomMusicCount = 0xFF;
s16 grCustomStageRandomMusicIds[GR_CUSTOM_STAGE_MAX_RANDOM_MUSIC_TRACKS] = {
    -1,
};
s8 grCustomStageMusicLastSssSlot = -1;
s16 grCustomStageMusicLastId = -1;
s8 grCustomStageMusicLastPlaylistIndex = -1;
u8 grCustomStageMotionCountBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT] = {
    0,
};
u8 grCustomStageMotionChildBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                    [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS] = {
                                        { 0 },
                                    };
u8 grCustomStageMotionJointBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                    [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS] = {
                                        { 0 },
                                    };
u16 grCustomStageMotionPeriodBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                      [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS] = {
                                          { 0 },
                                      };
u16 grCustomStageMotionPhaseBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                     [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS] = {
                                         { 0 },
                                     };
f32 grCustomStageMotionStartXBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                      [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS] = {
                                          { 0.0F },
                                      };
f32 grCustomStageMotionStartYBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                      [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS] = {
                                          { 0.0F },
                                      };
f32 grCustomStageMotionEndXBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                    [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS] = {
                                        { 0.0F },
                                    };
f32 grCustomStageMotionEndYBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                    [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS] = {
                                        { 0.0F },
                                    };
u8 grCustomStageMotionPointCountBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                        [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS] = {
                                            { 0 },
                                        };
f32 grCustomStageMotionPointXBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                     [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS]
                                     [GR_CUSTOM_STAGE_MAX_MOTION_POINTS] = {
                                         { { 0.0F } },
                                     };
f32 grCustomStageMotionPointYBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                     [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS]
                                     [GR_CUSTOM_STAGE_MAX_MOTION_POINTS] = {
                                         { { 0.0F } },
                                     };
static bool grCustomStageCurrentLoadUsesCustomDat;
static s8 grCustomStageActiveSssSlot = -1;

extern s8 grCustomStageSelectedSssSlot;

void Stage_SetActiveCustomSssSlot(s32 slot)
{
    if (slot < 0 || slot >= GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT) {
        grCustomStageActiveSssSlot = -1;
        return;
    }
    grCustomStageActiveSssSlot = slot;
}

bool Stage_HasConfiguredCustomMusic(void)
{
    s32 slot = Stage_GetSelectedCustomSssSlot();

    if (grCustomMusicHasStagePreference()) return true;
    if (gmCustomSettings_IsRandomizedStageMusicEnabled() &&
        grCustomStageRandomMusicCount > 0 &&
        grCustomStageRandomMusicCount <=
            GR_CUSTOM_STAGE_MAX_RANDOM_MUSIC_TRACKS)
    {
        return true;
    }
    if (slot < 0) {
        slot = grCustomStageActiveSssSlot;
    }
    return slot >= 0 &&
           grCustomStageMusicCountBySssSlot[slot] > 0 &&
           grCustomStageMusicCountBySssSlot[slot] <=
               GR_CUSTOM_STAGE_MAX_MUSIC_TRACKS;
}

static bool Stage_PlayCustomMusicId(s32 music_id)
{
    if (grCustomMusicPlayRuntimeId(music_id)) {
        return true;
    }
    if (music_id >= 0 && music_id < 0x62) {
        lbAudioAx_80023F28(music_id);
        return true;
    }
    return false;
}

bool Stage_PlayConfiguredCustomMusic(void)
{
    s32 slot = Stage_GetSelectedCustomSssSlot();
    s32 count;
    s32 total_weight = 0;
    s32 roll;
    s32 index;
    s32 music_id;
    s32 weight;

    if (slot < 0) {
        slot = grCustomStageActiveSssSlot;
    }
    grCustomStageMusicLastSssSlot = slot;
    grCustomStageMusicLastId = -1;
    grCustomStageMusicLastPlaylistIndex = -1;
    if (grCustomMusicPlaySelectedStage(&music_id, &index)) {
        grCustomStageMusicLastId = music_id;
        grCustomStageMusicLastPlaylistIndex = index;
        return true;
    }
    if (gmCustomSettings_IsRandomizedStageMusicEnabled()) {
        count = grCustomStageRandomMusicCount;
        if (count <= 0 || count > GR_CUSTOM_STAGE_MAX_RANDOM_MUSIC_TRACKS) {
            return false;
        }
        index = HSD_Randi(count);
        music_id = grCustomStageRandomMusicIds[index];
        grCustomStageMusicLastId = music_id;
        grCustomStageMusicLastPlaylistIndex = index;
        return Stage_PlayCustomMusicId(music_id);
    }
    if (slot < 0) {
        return false;
    }

    count = grCustomStageMusicCountBySssSlot[slot];
    if (count <= 0 || count > GR_CUSTOM_STAGE_MAX_MUSIC_TRACKS) {
        return false;
    }
    for (index = 0; index < count; index++) {
        total_weight += grCustomStageMusicWeightBySssSlot[slot][index];
    }
    if (total_weight <= 0) {
        return false;
    }

    roll = HSD_Randi(total_weight);
    for (index = 0; index < count; index++) {
        weight = grCustomStageMusicWeightBySssSlot[slot][index];
        if (roll < weight) {
            break;
        }
        roll -= weight;
    }
    if (index >= count) {
        index = count - 1;
    }
    music_id = grCustomStageMusicIdBySssSlot[slot][index];
    grCustomStageMusicLastId = music_id;
    grCustomStageMusicLastPlaylistIndex = index;
    return Stage_PlayCustomMusicId(music_id);
}

void grCustomStageApplyItemsDisabled(void)
{
    struct GamePrefs* options;

    if (grCustomStageDisableItems != 1) {
        return;
    }

    options = gmMainLib_GetGamePrefs();
    options->item_freq = 0xFF;
    options->item_mask = 0;
}

void grCustomStageApplyRumbleDisabled(void)
{
    s32 port;
    struct GamePrefs* options;

    if (grCustomStageDisableRumble != 1) {
        return;
    }

    options = gmMainLib_GetGamePrefs();
    HSD_PadRumbleRemoveAll();
    for (port = 0; port < 4; port++) {
        options->rumble_enabled[port] = 0;
        HSD_PadRumbleOffN(port);
    }
}
#endif

/// One #stage_id_map entry: the #GrKind for a #StKind.
struct StageIdMapEntry {
    GrKind grkind;
    s32 unk1;
    s32 unk2;
};
struct StageSelection {
    StKind stkind;
    struct StageIdMapEntry* entry;
};

extern struct StageIdMapEntry stage_id_map[];
struct StageSelection selected_stage = { St_Kind_Izumi, NULL };
StageIdPair default_stage_pair = { Gr_Kind_Izumi, St_Kind_Izumi };

#if MELEE_STAGE_BUILDER_MOD
static StageData* Stage_GetStageData(GrKind stage_id)
{
    switch (stage_id) {
#if MELEE_STAGE_BUILDER_MOD
    case Gr_Kind_Custom:
        return &grCustomHost_StageData;
#endif
    case Gr_Kind_Story:
        return &grSt_StageData;
    case Gr_Kind_Izumi:
        return &grIz_StageData;
    case Gr_Kind_PStadium:
        return &grPs_StageData;
    case Gr_Kind_Greens:
        return &grGr_StageData;
    case Gr_Kind_OldPupupu:
        return &grOp_StageData;
    case Gr_Kind_OldYoshi:
        return &grOy_StageData;
    case Gr_Kind_Inishie1:
        return &grI1_StageData;
    case Gr_Kind_TCaptain:
        return &grTCa_StageData;
    case Gr_Kind_TDonkey:
        return &grTDk_StageData;
    case Gr_Kind_TPikachu:
        return &grTPk_StageData;
    case Gr_Kind_TSeak:
        return &grTSk_StageData;
    case Gr_Kind_Battle:
        return &grNBa_StageData;
    case Gr_Kind_Last:
        return &grNLa_StageData;
    default:
        return NULL;
    }
}

s32 Stage_GetSelectedCustomSssSlot(void);
static s32 Stage_GetSelectedCustomSssSlotForStageLoad(void);

static bool Stage_GetPhysicalOverrideStageId(StKind idx,
                                             GrKind* stage_id)
{
    s32 slot = Stage_GetSelectedCustomSssSlotForStageLoad();
    u8 override;

    if (slot >= 0) {
        override = grCustomStagePhysicalOverrideBySssSlot[slot];
        if (override > 0 && Stage_GetStageData(override) != NULL) {
            *stage_id = override;
            return true;
        }
    }

    if (idx >= 0 && idx < GR_CUSTOM_STAGE_OVERRIDE_COUNT) {
        override = grCustomStagePhysicalOverrideByLoadId[idx];
        if (override > 0 && Stage_GetStageData(override) != NULL) {
            *stage_id = override;
            return true;
        }
    }

    return false;
}

s32 Stage_GetSelectedCustomSssSlot(void)
{
    s32 slot = grCustomStageSelectedSssSlot;

    if (slot < 0 || slot >= GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT) {
        return -1;
    }
    if (grCustomStageDatPathBySssSlot[slot][0] != '/' &&
        grCustomStagePhysicalOverrideBySssSlot[slot] == 0 &&
        grCustomStageBaseOverrideBySssSlot[slot] == 0)
    {
        return -1;
    }
    return slot;
}

static s32 Stage_GetSelectedCustomSssSlotForStageLoad(void)
{
    // gm_GetCurrentSceneIndex returns the active entry index in the current major-scene
    // table. VS entry 4 is Results (its handler class is GS_RESULTS). Results
    // performs native stage setup of its own and must not inherit the stage
    // selected for the match that just ended.
    if (gm_GetCurrentGameMode() == GM_VS && gm_GetCurrentSceneIndex() == 4) {
        return -1;
    }
    return Stage_GetSelectedCustomSssSlot();
}

static bool Stage_SelectedSlotHasMetaStage(s32 slot)
{
    if (slot < 0 || slot >= GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT) {
        return false;
    }
    grCustomMetaAdoptEmbeddedBundle();
    if (grCustomMetaBundleReady == 0) {
        return false;
    }
    return grCustomStageMetaStageIndexBySssSlot[slot] != GR_CUSTOM_META_NO_INDEX;
}

static bool Stage_SelectedSlotOwnsActiveMetaStage(void)
{
    s32 slot = Stage_GetSelectedCustomSssSlotForStageLoad();

    return Stage_SelectedSlotHasMetaStage(slot) &&
           grCustomStageMetaStageIndexBySssSlot[slot] ==
               grCustomMetaSelectedBundleStageIndex;
}

static u8 Stage_GetSelectedExternalStageKind(void)
{
    s32 slot = Stage_GetSelectedCustomSssSlotForStageLoad();

    if (slot < 0) {
        return GR_EXTERNAL_STAGE_NONE;
    }
    return grCustomStageExternalKindBySssSlot[slot];
}

static void Stage_PrepareSelectedExternalStage(
    GrKind expected_host_stage_id)
{
    s32 slot = Stage_GetSelectedCustomSssSlotForStageLoad();
    u8 external_kind = GR_EXTERNAL_STAGE_NONE;
    u8 mex_source_kind = GR_EXTERNAL_MEX_SOURCE_NONE;
    u16 mex_internal_stage_id = 0;
    const char* mex_companion_path = NULL;
    const char* mex_source_stage_filename = NULL;

    external_kind = Stage_GetSelectedExternalStageKind();
    if (slot >= 0) {
        mex_source_kind = grCustomStageMexSourceKindBySssSlot[slot];
        mex_internal_stage_id = grCustomStageMexInternalIdBySssSlot[slot];
        mex_companion_path = grCustomStageMexCompanionPathBySssSlot[slot];
        mex_source_stage_filename =
            grCustomStageMexSourceStageFilenameBySssSlot[slot];
    }
    grExternalStagePrepare(external_kind, expected_host_stage_id,
                           mex_source_kind, mex_internal_stage_id,
                           mex_companion_path, mex_source_stage_filename);
}

static GrKind Stage_GetPhysicalStageId(StKind idx)
{
    GrKind override_stage_id;

    if (Stage_GetPhysicalOverrideStageId(idx, &override_stage_id)) {
        return override_stage_id;
    }

    return stage_id_map[idx].grkind;
}

static StKind Stage_GetPhysicalLoadId(StKind idx)
{
    GrKind override_stage_id;
    s32 i;

    if (!Stage_GetPhysicalOverrideStageId(idx, &override_stage_id)) {
        return idx;
    }

    for (i = 0; i < GR_CUSTOM_STAGE_OVERRIDE_COUNT; i++) {
        if (stage_id_map[i].grkind == override_stage_id) {
            return i;
        }
    }

    return idx;
}

static GrKind Stage_GetRuntimeStageId(StKind idx)
{
    GrKind stage_id = Stage_GetPhysicalStageId(idx);
    s32 slot = Stage_GetSelectedCustomSssSlotForStageLoad();
    u8 override;

    if (slot >= 0) {
        if (Stage_SelectedSlotHasMetaStage(slot)) {
            return Gr_Kind_Custom;
        }
        override = grCustomStageBaseOverrideBySssSlot[slot];
        if (override > 0 && Stage_GetStageData(override) != NULL) {
            return override;
        }
        return stage_id;
    }

    if (idx < 0 || idx >= GR_CUSTOM_STAGE_OVERRIDE_COUNT) {
        return stage_id;
    }

    override = grCustomStageBaseOverrideBySlot[idx];
    if (override <= 0 || Stage_GetStageData(override) == NULL) {
        return stage_id;
    }

    return override;
}

char* Stage_GetCustomDatPath(StKind idx)
{
    s32 slot = Stage_GetSelectedCustomSssSlotForStageLoad();

    if (slot >= 0 && grCustomStageDatPathBySssSlot[slot][0] == '/') {
        return grCustomStageDatPathBySssSlot[slot];
    }

    if (idx < 0 || idx >= GR_CUSTOM_STAGE_OVERRIDE_COUNT) {
        return NULL;
    }
    if (grCustomStageDatPathByLoadId[idx][0] != '/') {
        return NULL;
    }
    return grCustomStageDatPathByLoadId[idx];
}

bool Stage_IsCustomStageActive(void)
{
    return grCustomStageCurrentLoadUsesCustomDat;
}

bool Stage_UsesCustomStageGeometry(void)
{
    s32 slot;
    u16 parent;

    if (!Stage_IsCustomStageActive()) {
        return false;
    }
    slot = Stage_GetSelectedCustomSssSlotForStageLoad();
    if (slot < 0 || slot >= GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT ||
        Stage_SelectedSlotHasMetaStage(slot))
    {
        return true;
    }
    /* Cosmetic archives use the original geometry and native actors. Edited
     * copies own a separate meta package and must still suppress those actors.
     * An invalid or nested skin mapping never opts out of the custom guard. */
    parent = grCustomStageSkinParentByPackageEntry[slot];
    return parent >= GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT || parent == slot ||
           grCustomStageSkinParentByPackageEntry[parent] !=
               MN_CUSTOM_CATALOG_NO_ASSET ||
           Stage_SelectedSlotHasMetaStage(parent);
}

static s32 Stage_GetCustomMotionSlot(void)
{
    if (!Stage_IsCustomStageActive()) {
        return -1;
    }
    return Stage_GetSelectedCustomSssSlot();
}

static HSD_JObj* Stage_GetCustomMotionJObj(HSD_JObj* jobj, s32 child_index)
{
    s32 i;
    HSD_JObj* cur;

    for (cur = HSD_JObjGetChild(jobj), i = 0; cur != NULL && i != child_index;
         i++)
    {
        if (!(cur->flags & JOBJ_INSTANCE) && HSD_JObjGetChild(cur) != NULL) {
            cur = HSD_JObjGetChild(cur);
            continue;
        }

        if (HSD_JObjGetNext(cur) != NULL) {
            cur = HSD_JObjGetNext(cur);
            continue;
        }

        while (true) {
            if (HSD_JObjGetParent(cur) == NULL) {
                cur = NULL;
            } else if (HSD_JObjGetNext(HSD_JObjGetParent(cur)) != NULL) {
                cur = HSD_JObjGetNext(HSD_JObjGetParent(cur));
            } else {
                cur = HSD_JObjGetParent(cur);
                continue;
            }
            break;
        }
    }
    return cur;
}

static f32 Stage_CustomMotionLerp(s32 frame, u16 period, u16 phase)
{
    s32 wrapped;
    f32 half;

    if (period < 2) {
        return 0.0F;
    }
    wrapped = (frame + phase) % period;
    half = (f32) period * 0.5F;
    if ((f32) wrapped <= half) {
        return (f32) wrapped / half;
    }
    return (f32) (period - wrapped) / half;
}

static void Stage_GetCustomMotionPosition(s32 slot, s32 index, s32 frame,
                                          f32* out_x, f32* out_y)
{
    u16 period = grCustomStageMotionPeriodBySssSlot[slot][index];
    u16 phase = grCustomStageMotionPhaseBySssSlot[slot][index];
    u8 point_count = grCustomStageMotionPointCountBySssSlot[slot][index];

    if (point_count >= 2) {
        s32 segment;
        s32 next_segment;
        s32 wrapped;
        f32 scaled;
        f32 alpha;
        f32 x0;
        f32 y0;
        f32 x1;
        f32 y1;

        if (point_count > GR_CUSTOM_STAGE_MAX_MOTION_POINTS) {
            point_count = GR_CUSTOM_STAGE_MAX_MOTION_POINTS;
        }
        if (period < 2) {
            *out_x = grCustomStageMotionPointXBySssSlot[slot][index][0];
            *out_y = grCustomStageMotionPointYBySssSlot[slot][index][0];
            return;
        }

        wrapped = (frame + phase) % period;
        scaled = ((f32) wrapped * (f32) point_count) / (f32) period;
        segment = (s32) scaled;
        if (segment >= point_count) {
            segment = point_count - 1;
        }
        next_segment = segment + 1;
        if (next_segment >= point_count) {
            next_segment = 0;
        }
        alpha = scaled - (f32) segment;
        x0 = grCustomStageMotionPointXBySssSlot[slot][index][segment];
        y0 = grCustomStageMotionPointYBySssSlot[slot][index][segment];
        x1 = grCustomStageMotionPointXBySssSlot[slot][index][next_segment];
        y1 = grCustomStageMotionPointYBySssSlot[slot][index][next_segment];
        *out_x = x0 + (x1 - x0) * alpha;
        *out_y = y0 + (y1 - y0) * alpha;
        return;
    }

    {
        f32 alpha = Stage_CustomMotionLerp(frame, period, phase);
        f32 start_x = grCustomStageMotionStartXBySssSlot[slot][index];
        f32 start_y = grCustomStageMotionStartYBySssSlot[slot][index];
        f32 end_x = grCustomStageMotionEndXBySssSlot[slot][index];
        f32 end_y = grCustomStageMotionEndYBySssSlot[slot][index];
        *out_x = start_x + (end_x - start_x) * alpha;
        *out_y = start_y + (end_y - start_y) * alpha;
    }
}

static void Stage_ResetCustomMotionRoot(HSD_JObj* jobj)
{
    HSD_JObjSetRotationX(jobj, 0.0F);
    HSD_JObjSetRotationY(jobj, 0.0F);
    HSD_JObjSetRotationZ(jobj, 0.0F);
    HSD_JObjSetScaleX(jobj, 1.0F);
    HSD_JObjSetScaleY(jobj, 1.0F);
    HSD_JObjSetScaleZ(jobj, 1.0F);
    HSD_JObjSetTranslateX(jobj, 0.0F);
    HSD_JObjSetTranslateY(jobj, 0.0F);
    HSD_JObjSetTranslateZ(jobj, 0.0F);
}

void Stage_CustomMotionReset(StageCustomMotionState* state)
{
    state->frame = 0;
}

bool Stage_CustomMotionApply(StageCustomMotionState* state, HSD_JObj* jobj,
                             bool reset_root)
{
    s32 slot = Stage_GetCustomMotionSlot();
    s32 count;
    s32 i;

    if (slot < 0) {
        return false;
    }

    count = grCustomStageMotionCountBySssSlot[slot];
    if (count > GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS) {
        count = GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS;
    }
    // GRCS v5 resolves and drives each moving component's explicit wrapper.
    // Legacy per-stage callbacks must not reset or move that same JObj.
    if (grCustomMetaRuntimeOwnsMotionCollision()) {
        return true;
    }
    if (count > 0 && reset_root) {
        Stage_ResetCustomMotionRoot(jobj);
    }

    for (i = 0; i < count; i++) {
        f32 x;
        f32 y;
        HSD_JObj* child = Stage_GetCustomMotionJObj(
            jobj, grCustomStageMotionChildBySssSlot[slot][i]);
        if (child != NULL) {
            Stage_GetCustomMotionPosition(slot, i, state->frame, &x, &y);
            HSD_JObjSetRotationX(child, 0.0F);
            HSD_JObjSetRotationY(child, 0.0F);
            HSD_JObjSetRotationZ(child, 0.0F);
            HSD_JObjSetScaleX(child, 1.0F);
            HSD_JObjSetScaleY(child, 1.0F);
            HSD_JObjSetScaleZ(child, 1.0F);
            HSD_JObjSetTranslateX(child, x);
            HSD_JObjSetTranslateY(child, y);
        }
    }

    return count > 0;
}

bool Stage_CustomMotionBindCollision(HSD_JObj* jobj, bool sync_previous)
{
    s32 slot = Stage_GetCustomMotionSlot();
    s32 count;
    s32 i;

    if (slot < 0) {
        return false;
    }

    count = grCustomStageMotionCountBySssSlot[slot];
    if (count > GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS) {
        count = GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS;
    }
    // GRCS owns the per-component collision joints and wrapper bindings.
    if (grCustomMetaRuntimeOwnsMotionCollision()) {
        return true;
    }

    for (i = 0; i < count; i++) {
        s32 joint = grCustomStageMotionJointBySssSlot[slot][i];
        mpLib_800552B0(joint, jobj, grCustomStageMotionChildBySssSlot[slot][i]);
        mpLib_80055E9C(joint);
        if (sync_previous) {
            mpLib_80057424(joint);
        }
    }

    return count > 0;
}

void Stage_CustomMotionAdvance(StageCustomMotionState* state)
{
    state->frame++;
}

extern void grOldPupupu_80210C7C(Ground_GObj* gobj);
extern void grOldPupupu_80210D10(Ground_GObj* gobj);

static StageCustomMotionState Stage_OldPupupuCustomMotion;

void Stage_OldPupupuCustomMotionInit(Ground_GObj* gobj)
{
    HSD_JObj* jobj;

    if (gobj == NULL) {
        return;
    }
    grOldPupupu_80210C7C(gobj);
    jobj = GET_JOBJ(gobj);
    if (jobj == NULL) {
        return;
    }

    Stage_CustomMotionReset(&Stage_OldPupupuCustomMotion);
    {
        Ground* gp = GET_GROUND(gobj);
        if (gp != NULL) {
            Ground_InitMapColl(jobj, gp->map_id);
        }
    }
    if (Stage_CustomMotionApply(&Stage_OldPupupuCustomMotion, jobj, true)) {
        Stage_CustomMotionBindCollision(jobj, true);
    }
}

void Stage_OldPupupuCustomMotionProc(Ground_GObj* gobj)
{
    HSD_JObj* jobj;

    if (gobj == NULL) {
        return;
    }
    grOldPupupu_80210D10(gobj);
    jobj = GET_JOBJ(gobj);
    if (jobj == NULL) {
        return;
    }

    Ground_UpdateMapColl(gobj);
    if (Stage_CustomMotionApply(&Stage_OldPupupuCustomMotion, jobj, true)) {
        Stage_CustomMotionBindCollision(jobj, false);
        Stage_CustomMotionAdvance(&Stage_OldPupupuCustomMotion);
    }
}

#pragma push
#pragma force_active on
static void (*Stage_OldPupupuCustomMotionCallbackKeepalive[])(Ground_GObj*) = {
    Stage_OldPupupuCustomMotionInit,
    Stage_OldPupupuCustomMotionProc,
};
#pragma pop

static char* Stage_ApplyCustomDatPath(GrKind physical_stage_id,
                                      StKind idx)
{
    StageData* stage_data = Stage_GetStageData(physical_stage_id);
    char* custom_path = Stage_GetCustomDatPath(idx);
    char* original_path = NULL;

    if (stage_data == NULL || custom_path == NULL) {
        return NULL;
    }

    original_path = stage_data->data1;
    stage_data->data1 = custom_path;
    return original_path;
}

static void Stage_RestoreCustomDatPath(GrKind physical_stage_id,
                                       char* original_path)
{
    StageData* stage_data = Stage_GetStageData(physical_stage_id);

    if (stage_data != NULL && original_path != NULL) {
        stage_data->data1 = original_path;
    }
}

static StageData* Stage_GetRuntimeStageData(StKind idx)
{
    GrKind stage_id = Stage_GetRuntimeStageId(idx);
    StageData* external_stage_data =
        grExternalStageGetRuntimeData(stage_id);

    return external_stage_data != NULL ? external_stage_data
                                       : Stage_GetStageData(stage_id);
}

static void Stage_ApplyRuntimeStage(GrKind runtime_stage_id)
{
    StageData* stage_data = grExternalStageGetRuntimeData(runtime_stage_id);

    if (stage_data == NULL) {
        stage_data = Stage_GetStageData(runtime_stage_id);
    }

    if (stage_data == NULL) {
        return;
    }

    stage_info.grkind = stage_data->grkind;
    stage_info.on_touch_line = stage_data->on_touch_line;
    stage_info.on_check_shadow_render = stage_data->on_check_shadow_render;
}

static StageData* Stage_ResolveLifecycleStageData(
    StageIdPair* local_data)
{
    StageData* stage_data;

    local_data->grkind = stage_info.grkind;
    stage_data = Stage_GetStageData(local_data->grkind);
    if (stage_data == NULL && selected_stage.entry != NULL) {
        local_data->grkind = selected_stage.entry->grkind;
        stage_data = Stage_GetStageData(local_data->grkind);
    }
    return stage_data;
}

bool Stage_ApplyActiveMetaStageRuntime(void)
{
    const GrCustomMetaHeader* package;
    const GrCustomMetaMetadata* metadata;
    MapCollData* meta_coll_data;
    f32 cam_x_offset;
    f32 cam_y_offset;

    if (!Stage_SelectedSlotOwnsActiveMetaStage() ||
        (stage_info.grkind != Gr_Kind_Custom &&
         grCustomStageRuntimeInitStageId != Gr_Kind_Custom))
    {
        return false;
    }

    if (!grCustomMetaBeginActiveStageRuntime()) {
        return false;
    }

    package = grCustomMetaGetActiveStagePackage();
    metadata = grCustomMetaGetMetadata(package);
    if (metadata == NULL) {
        grCustomMetaClearRuntimeState(GR_CUSTOM_META_CLEAR_INVALID_METADATA);
        return false;
    }

    // Authored bounds are effective world-space coordinates. Melee stores
    // both rectangles relative to the stage camera origin, then adds that
    // origin in the public Stage_Get*Offset accessors.
    cam_x_offset = stage_info.cam_info.cam_x_offset;
    cam_y_offset = stage_info.cam_info.cam_y_offset;
    stage_info.cam_info.cam_bounds.left =
        metadata->camera_left - cam_x_offset;
    stage_info.cam_info.cam_bounds.right =
        metadata->camera_right - cam_x_offset;
    stage_info.cam_info.cam_bounds.top = metadata->camera_top - cam_y_offset;
    stage_info.cam_info.cam_bounds.bottom =
        metadata->camera_bottom - cam_y_offset;
    // Countdown completion and unpause re-enter this helper after the editor
    // or memory card has changed the match. Reapply its effective bounds.
    if (!grCustomMetaApplyBlastBounds()) {
        return false;
    }

    meta_coll_data = grCustomMetaPrepareActiveStageCollision();
    if (meta_coll_data == NULL) {
        return false;
    }

    stage_info.coll_data = meta_coll_data;
    // Ground_801C0800 owns the collision install and its per-frame bounds
    // process. This helper runs at several lifecycle checkpoints; installing
    // here would create duplicate processes that can outlive match teardown.
    return true;
}

static void Stage_EnsureActiveMetaStageRuntime(void)
{
    static u8 applying;

    grCustomMetaAdoptEmbeddedBundle();
    // SSS hover updates the selected bundle entry for UI metadata. Do not let
    // that install match collision into the menu scene.
    if (applying || grCustomMetaBundleReady == 0 ||
        grCustomMetaRuntimeStageActive != 0 ||
        grCustomStageRuntimeInitStageId != Gr_Kind_Custom)
    {
        return;
    }

    applying = 1;
    Stage_ApplyActiveMetaStageRuntime();
    applying = 0;
}
#endif

f32 Stage_GetCamBoundsLeftOffset(void)
{
#if MELEE_STAGE_BUILDER_MOD
    Stage_EnsureActiveMetaStageRuntime();
#endif
    return stage_info.cam_info.cam_bounds.left +
           stage_info.cam_info.cam_x_offset;
}

f32 Stage_GetCamBoundsRightOffset(void)
{
#if MELEE_STAGE_BUILDER_MOD
    Stage_EnsureActiveMetaStageRuntime();
#endif
    return stage_info.cam_info.cam_bounds.right +
           stage_info.cam_info.cam_x_offset;
}

f32 Stage_GetCamBoundsTopOffset(void)
{
#if MELEE_STAGE_BUILDER_MOD
    Stage_EnsureActiveMetaStageRuntime();
#endif
    return stage_info.cam_info.cam_bounds.top +
           stage_info.cam_info.cam_y_offset;
}

f32 Stage_GetCamBoundsBottomOffset(void)
{
#if MELEE_STAGE_BUILDER_MOD
    Stage_EnsureActiveMetaStageRuntime();
#endif
    return stage_info.cam_info.cam_bounds.bottom +
           stage_info.cam_info.cam_y_offset;
}

f32 Stage_GetCamPanAngleRadians(void)
{
    return 0.0174532923847F * stage_info.cam_info.cam_pan_degrees;
}

f32 Stage_GetCamMaxDepth(void)
{
    return stage_info.cam_info.cam_max_depth;
}

f32 Stage_GetCamZoomRate(void)
{
    return stage_info.cam_info.cam_zoom_rate;
}

f32 Stage_GetCamInfoX20(void)
{
    return stage_info.cam_info.x20;
}

f32 Stage_GetCamInfoX24(void)
{
    return stage_info.cam_info.x24;
}

f32 Stage_GetCamFixedZoom(void)
{
    return stage_info.cam_info.cam_fixed_zoom;
}

f32 Stage_GetCamTrackRatio(void)
{
    return stage_info.cam_info.cam_track_ratio;
}

f32 Stage_GetCamTrackSmooth(void)
{
    return stage_info.cam_info.cam_track_smooth;
}

f32 Stage_GetBlastZoneRightOffset(void)
{
#if MELEE_STAGE_BUILDER_MOD
    Stage_EnsureActiveMetaStageRuntime();
#endif
    return stage_info.blast_zone.right + stage_info.cam_info.cam_x_offset;
}

f32 Stage_GetBlastZoneLeftOffset(void)
{
#if MELEE_STAGE_BUILDER_MOD
    Stage_EnsureActiveMetaStageRuntime();
#endif
    return stage_info.blast_zone.left + stage_info.cam_info.cam_x_offset;
}

/// named stGetPlyDeadUp according to an assert in ftcamera.c
f32 Stage_GetBlastZoneTopOffset(void)
{
#if MELEE_STAGE_BUILDER_MOD
    Stage_EnsureActiveMetaStageRuntime();
#endif
    return stage_info.blast_zone.top + stage_info.cam_info.cam_y_offset;
}

f32 Stage_GetBlastZoneBottomOffset(void)
{
#if MELEE_STAGE_BUILDER_MOD
    Stage_EnsureActiveMetaStageRuntime();
#endif
    return stage_info.blast_zone.bottom + stage_info.cam_info.cam_y_offset;
}

f32 Stage_CalcUnkCamY(void)
{
    f32 cam_y_offset = stage_info.cam_info.cam_y_offset;
    f32 y_pos = stage_info.cam_info.cam_bounds.bottom + cam_y_offset +
                (stage_info.blast_zone.bottom + cam_y_offset);
    return 0.5F * y_pos;
}

f32 Stage_CalcUnkCamYBounds(void)
{
    f32 cam_offset = (stage_info.cam_info.cam_bounds.bottom +
                      stage_info.cam_info.cam_y_offset);
    f32 y_pos_product =
        0.5F *
        ((stage_info.cam_info.cam_bounds.bottom +
          stage_info.cam_info.cam_y_offset) +
         (stage_info.blast_zone.bottom + stage_info.cam_info.cam_y_offset));

    return 0.5F * (cam_offset + y_pos_product);
}

void Stage_UnkSetVec3TCam_Offset(Vec3* vec3)
{
    vec3->x = stage_info.cam_info.cam_x_offset;
    vec3->y = stage_info.cam_info.cam_y_offset;
    vec3->z = 0.0F;
}

f32 Stage_GetPauseCamZPosMin(void)
{
    return stage_info.cam_info.pausecam_zpos_min;
}

f32 Stage_GetPauseCamZPosInit(void)
{
    return stage_info.cam_info.pausecam_zpos_init;
}

f32 Stage_GetPauseCamZPosMax(void)
{
    return stage_info.cam_info.pausecam_zpos_max;
}

f32 Stage_GetCamAngleRadiansUp(void)
{
    return 0.0174532923847F * stage_info.cam_info.cam_angle_up;
}

f32 Stage_GetCamAngleRadiansDown(void)
{
    return 0.0174532923847F * stage_info.cam_info.cam_angle_down;
}

f32 Stage_GetCamAngleRadiansLeft(void)
{
    return 0.0174532923847F * stage_info.cam_info.cam_angle_left;
}

f32 Stage_GetCamAngleRadiansRight(void)
{
    return 0.0174532923847F * stage_info.cam_info.cam_angle_right;
}

void Stage_80224CAC(Vec3* arg0)
{
    Vec3 another_vec = { 0, 0, -100.0F };
    Vec3 rot_vec;

    *arg0 = stage_info.cam_info.fixed_cam_pos;

    rot_vec.x = 0.0174532923847F * stage_info.cam_info.fixed_cam_vert_angle;
    rot_vec.y = 0.0174532923847F * stage_info.cam_info.fixed_cam_horz_angle;
    rot_vec.z = 0.0F;

    lbVector_ApplyEulerRotation(&another_vec, &rot_vec);

    {
        Vec3 last_vec;
        f32 temp_f4 = (arg0->z / -another_vec.z);

        last_vec.x = (another_vec.x * temp_f4) + arg0->x;
        last_vec.y = (another_vec.y * temp_f4) + arg0->y;
        last_vec.z = 0.0F;
        *arg0 = last_vec;
    }
}

void Stage_SetVecToFixedCamPos(Vec3* arg0)
{
    *arg0 = stage_info.cam_info.fixed_cam_pos;
}

f32 Stage_GetCamFixedFov(void)
{
    return stage_info.cam_info.fixed_cam_fov;
}

bool Stage_80224DC8(s32 arg)
{
    return (arg == 0x3b || arg == 0x3f || arg == 0x42 || arg == 0x49 ||
            arg == 0x4c) != 0;
}

void Stage_80224E38(Vec3* arg0, s32 arg1)
{
    Ground_801C2D24(arg1 + 4, arg0);
}

void Stage_80224E64(enum_t arg0, Vec3* arg_vec)
{
    bool bool1;

    f32 counter_f;
    Vec3 internal_vec;

    if (arg0 == -1) {
        /// @todo Needs to be #HSD_ASSERT. Also remove fake zero-byte padding.
        __assert("stage.c", 360, "no!=St_Player_InitPos_None\0\0\0\0");
    }

    if (arg0 == 4) {
        bool1 = 0;
        for (counter_f = -10.0F; counter_f < 100.0f; counter_f += 10.0f) {
            s32 temp_ret =
                mpCheckMultiple(0.0F, 10.0F + counter_f, 0.0F, counter_f,
                                &internal_vec, 0, 0, 0, 1, -1, -1);
            if (temp_ret != 0) {
                bool1 = 1;
                break;
            }
        }

        if (bool1 == 0) {
            for (counter_f = -10.0F; counter_f > -100.0f; counter_f -= 10.0f) {
                s32 temp_ret =
                    mpCheckMultiple(0.0F, counter_f, 0.0F, counter_f - 10.0F,
                                    &internal_vec, 0, 0, 0, 1, -1, -1);

                if (temp_ret != 0) {
                    bool1 = 1;
                    break;
                }
            }
        }

        if (bool1) {
            *arg_vec = internal_vec;
            return;
        }
        arg_vec->z = 0.0F;
        arg_vec->y = 0.0F;
        arg_vec->x = 0.0F;
        return;
    }
    Ground_801C2D24(arg0, arg_vec);
}

bool Stage_80224FDC(Vec3* arg0)
{
    s32 rand_output;
    s32 counter = 0x15;
    s32 counter2;

    while (counter != 0) {
        if (Ground_801C2D24(HSD_Randi(counter) + 0x7F, arg0)) {
            return true;
        }
        counter += -1;
    }

    counter2 = 4;
    while (counter2 != 0) {
        rand_output = HSD_Randi(counter2);
        counter2 = Ground_801C2D24(rand_output, arg0);

        if (counter2 != 0) {
            return true;
        }
        counter2 = rand_output;
    }

    return false;
}

s32 Stage_80225074(s32 arg0)
{
    s32 r31;
    s32 spC;
    bool tmp;
#if MELEE_STAGE_BUILDER_MOD
    bool music_started = false;
#endif

    if (gm_8016B238() != 0) {
        if (stage_info.unk8C.b0 || arg0 == 2) {
            r31 = 0x12;
        } else {
            r31 = 0x11;
        }
    } else if (gm_8016B3A0() != 0) {
        if (arg0 == 2) {
            r31 = 0x22;
        } else if (arg0 == 1) {
            r31 = 0x64;
        } else {
            r31 = 0x24;
        }
    } else if (arg0 == 0) {
        r31 = 4;
    } else if (arg0 == 3) {
        r31 = 1;
    } else if (arg0 == 2) {
        r31 = 2;
    } else if (arg0 == 1) {
        r31 = 0x44;
    } else {
        HSD_ASSERT(526, 0);
    }

#if MELEE_STAGE_BUILDER_MOD
    if (Stage_HasConfiguredCustomMusic() && Stage_PlayConfiguredCustomMusic()) {
        spC = grCustomStageMusicLastId;
        tmp = false;
        music_started = true;
    } else if (grExternalStageChooseBgm(&spC) &&
               grExternalStagePlayBgm(spC))
    {
        tmp = false;
        music_started = true;
    }
    if (!music_started)
#endif
    {
        tmp = Ground_801C28AC(selected_stage.stkind, r31, &spC);
        lbAudioAx_80023F28(spC);
    }
    Ground_801C5A84(spC);
    Ground_801C5AA4(tmp);
    return arg0;
}

StKind Stage_80225194(void)
{
    return selected_stage.stkind;
}

/// Indexed by #StKind.
struct StageIdMapEntry stage_id_map[] = {
    { Gr_Kind_Unk00, 0, 0 },        { Gr_Kind_Test, 0, 0 },
    { Gr_Kind_Izumi, 0, 0 },        { Gr_Kind_PStadium, 0, 0 },
    { Gr_Kind_Castle, 0, 0 },       { Gr_Kind_Kongo, 0, 0 },
    { Gr_Kind_Zebes, 0, 0 },        { Gr_Kind_Corneria, 0, 0 },
    { Gr_Kind_Story, 0, 0 },        { Gr_Kind_Onett, 0, 0 },
    { Gr_Kind_MuteCity, 0, 0 },     { Gr_Kind_RCruise, 0, 0 },
    { Gr_Kind_Garden, 0, 0 },       { Gr_Kind_GreatBay, 0, 0 },
    { Gr_Kind_Shrine, 0, 0 },       { Gr_Kind_Kraid, 0, 0 },
    { Gr_Kind_Yorster, 0, 0 },      { Gr_Kind_Greens, 0, 0 },
    { Gr_Kind_Fourside, 0, 0 },     { Gr_Kind_Inishie1, 0, 0 },
    { Gr_Kind_Inishie2, 0, 0 },     { Gr_Kind_Unk26, 0, 0 },
    { Gr_Kind_Venom, 0, 0 },        { Gr_Kind_Pura, 0, 0 },
    { Gr_Kind_BigBlue, 0, 0 },      { Gr_Kind_Icemt, 0, 0 },
    { Gr_Kind_Icemt, 0, 0 },        { Gr_Kind_Flatzone, 0, 0 },
    { Gr_Kind_OldPupupu, 0, 0 },    { Gr_Kind_OldYoshi, 0, 0 },
    { Gr_Kind_OldKongo, 0, 0 },     { Gr_Kind_Battle, 0, 0 },
    { Gr_Kind_Last, 0, 0 },         { Gr_Kind_TMario, 0, 0 },
    { Gr_Kind_TCaptain, 0, 0 },     { Gr_Kind_TClink, 0, 0 },
    { Gr_Kind_TDonkey, 0, 0 },      { Gr_Kind_TDrmario, 0, 0 },
    { Gr_Kind_TFalco, 0, 0 },       { Gr_Kind_TFox, 0, 0 },
    { Gr_Kind_TIceclimber, 0, 0 },  { Gr_Kind_TKirby, 0, 0 },
    { Gr_Kind_TKoopa, 0, 0 },       { Gr_Kind_TLink, 0, 0 },
    { Gr_Kind_TLuigi, 0, 0 },       { Gr_Kind_TMars, 0, 0 },
    { Gr_Kind_TMewtwo, 0, 0 },      { Gr_Kind_TNess, 0, 0 },
    { Gr_Kind_TPeach, 0, 0 },       { Gr_Kind_TPichu, 0, 0 },
    { Gr_Kind_TPikachu, 0, 0 },     { Gr_Kind_TPurin, 0, 0 },
    { Gr_Kind_TSamus, 0, 0 },       { Gr_Kind_TSeak, 0, 0 },
    { Gr_Kind_TYoshi, 0, 0 },       { Gr_Kind_TZelda, 0, 0 },
    { Gr_Kind_TGamewatch, 0, 0 },   { Gr_Kind_TEmblem, 0, 0 },
    { Gr_Kind_TGanon, 0, 0 },       { Gr_Kind_KinokoRoute, 0, 0 },
    { Gr_Kind_Castle, 0, 0 },       { Gr_Kind_Kongo, 0, 0 },
    { Gr_Kind_Garden, 0, 0 },       { Gr_Kind_ShrineRoute, 0, 0 },
    { Gr_Kind_Shrine, 0, 0 },       { Gr_Kind_Zebes, 0, 0 },
    { Gr_Kind_ZebesRoute, 0, 0 },   { Gr_Kind_Greens, 0, 0 },
    { Gr_Kind_Greens, 0, 0 },       { Gr_Kind_Greens, 0, 0 },
    { Gr_Kind_Corneria, 0, 0 },     { Gr_Kind_Corneria, 0, 0 },
    { Gr_Kind_PStadium, 0, 0 },     { Gr_Kind_BigBlueRoute, 0, 0 },
    { Gr_Kind_MuteCity, 0, 0 },     { Gr_Kind_Onett, 0, 0 },
    { Gr_Kind_Icemt, 0, 0 },        { Gr_Kind_Icemt, 0, 0 },
    { Gr_Kind_Battle, 0, 0 },       { Gr_Kind_Battle, 0, 0 },
    { Gr_Kind_Last, 0, 0 },         { Gr_Kind_Last, 0, 0 },
    { Gr_Kind_Pushon, 0, 0 },       { Gr_Kind_FigureGet, 0, 0 },
    { Gr_Kind_Homerun, 0, 0 },      { Gr_Kind_Heal, 0, 0 },
    { Gr_Kind_Castle, 0, 0 },       { Gr_Kind_RCruise, 0, 0 },
    { Gr_Kind_Kongo, 0, 0 },        { Gr_Kind_Garden, 0, 0 },
    { Gr_Kind_GreatBay, 0, 0 },     { Gr_Kind_Shrine, 0, 0 },
    { Gr_Kind_Zebes, 0, 0 },        { Gr_Kind_Kraid, 0, 0 },
    { Gr_Kind_Story, 0, 0 },        { Gr_Kind_Yorster, 0, 0 },
    { Gr_Kind_Izumi, 0, 0 },        { Gr_Kind_Greens, 0, 0 },
    { Gr_Kind_Corneria, 0, 0 },     { Gr_Kind_Venom, 0, 0 },
    { Gr_Kind_PStadium, 0, 0 },     { Gr_Kind_Inishie1, 0, 0 },
    { Gr_Kind_Inishie2, 0, 0 },     { Gr_Kind_MuteCity, 0, 0 },
    { Gr_Kind_BigBlue, 0, 0 },      { Gr_Kind_Onett, 0, 0 },
    { Gr_Kind_Fourside, 0, 0 },     { Gr_Kind_PStadium, 0, 0 },
    { Gr_Kind_Castle, 0, 0 },       { Gr_Kind_Battle, 0, 0 },
    { Gr_Kind_Castle, 0, 0 },       { Gr_Kind_Inishie2, 0, 0 },
    { Gr_Kind_Shrine, 0, 0 },       { Gr_Kind_GreatBay, 0, 0 },
    { Gr_Kind_Last, 0, 0 },         { Gr_Kind_PStadium, 0, 0 },
    { Gr_Kind_Icemt, 0, 0 },        { Gr_Kind_Icemt, 0, 0 },
    { Gr_Kind_Inishie1, 0, 0 },     { Gr_Kind_GreatBay, 0, 0 },
    { Gr_Kind_Shrine, 0, 0 },       { Gr_Kind_Corneria, 0, 0 },
    { Gr_Kind_Venom, 0, 0 },        { Gr_Kind_GreatBay, 0, 0 },
    { Gr_Kind_PStadium, 0, 0 },     { Gr_Kind_Battle, 0, 0 },
    { Gr_Kind_Inishie2, 0, 0 },     { Gr_Kind_Kongo, 0, 0 },
    { Gr_Kind_Shrine, 0, 0 },       { Gr_Kind_GreatBay, 0, 0 },
    { Gr_Kind_Inishie1, 0, 0 },     { Gr_Kind_GreatBay, 0, 0 },
    { Gr_Kind_BigBlue, 0, 0 },      { Gr_Kind_Zebes, 0, 0 },
    { Gr_Kind_Story, 0, 0 },        { Gr_Kind_Yorster, 0, 0 },
    { Gr_Kind_Greens, 0, 0 },       { Gr_Kind_Izumi, 0, 0 },
    { Gr_Kind_Greens, 0, 0 },       { Gr_Kind_Icemt, 0, 0 },
    { Gr_Kind_Corneria, 0, 0 },     { Gr_Kind_MuteCity, 0, 0 },
    { Gr_Kind_PStadium, 0, 0 },     { Gr_Kind_PStadium, 0, 0 },
    { Gr_Kind_Inishie1, 0, 0 },     { Gr_Kind_Onett, 0, 0 },
    { Gr_Kind_Fourside, 0, 0 },     { Gr_Kind_BigBlue, 0, 0 },
    { Gr_Kind_Battle, 0, 0 },       { Gr_Kind_Battle, 0, 0 },
    { Gr_Kind_Battle, 0, 0 },       { Gr_Kind_Shrine, 0, 0 },
    { Gr_Kind_GreatBay, 0, 0 },     { Gr_Kind_Shrine, 0, 0 },
    { Gr_Kind_GreatBay, 0, 0 },     { Gr_Kind_Castle, 0, 0 },
    { Gr_Kind_Kongo, 0, 0 },        { Gr_Kind_GreatBay, 0, 0 },
    { Gr_Kind_Story, 0, 0 },        { Gr_Kind_Inishie2, 0, 0 },
    { Gr_Kind_MuteCity, 0, 0 },     { Gr_Kind_PStadium, 0, 0 },
    { Gr_Kind_Izumi, 0, 0 },        { Gr_Kind_Inishie1, 0, 0 },
    { Gr_Kind_Shrine, 0, 0 },       { Gr_Kind_RCruise, 0, 0 },
    { Gr_Kind_Garden, 0, 0 },       { Gr_Kind_Izumi, 0, 0 },
    { Gr_Kind_Inishie2, 0, 0 },     { Gr_Kind_Onett, 0, 0 },
    { Gr_Kind_PStadium, 0, 0 },     { Gr_Kind_Icemt, 0, 0 },
    { Gr_Kind_PStadium, 0, 0 },     { Gr_Kind_Flatzone, 0, 0 },
    { Gr_Kind_MuteCity, 0, 0 },     { Gr_Kind_Battle, 0, 0 },
    { Gr_Kind_Last, 0, 0 },         { Gr_Kind_RCruise, 0, 0 },
    { Gr_Kind_Kongo, 0, 0 },        { Gr_Kind_GreatBay, 0, 0 },
    { Gr_Kind_Zebes, 0, 0 },        { Gr_Kind_Story, 0, 0 },
    { Gr_Kind_Greens, 0, 0 },       { Gr_Kind_Corneria, 0, 0 },
    { Gr_Kind_PStadium, 0, 0 },     { Gr_Kind_Inishie1, 0, 0 },
    { Gr_Kind_MuteCity, 0, 0 },     { Gr_Kind_Onett, 0, 0 },
    { Gr_Kind_Pura, 0, 0 },         { Gr_Kind_Icemt, 0, 0 },
    { Gr_Kind_Castle, 0, 0 },       { Gr_Kind_Shrine, 0, 0 },
    { Gr_Kind_Izumi, 0, 0 },        { Gr_Kind_Battle, 0, 0 },
    { Gr_Kind_Yorster, 0, 0 },      { Gr_Kind_Inishie2, 0, 0 },
    { Gr_Kind_Garden, 0, 0 },       { Gr_Kind_Venom, 0, 0 },
    { Gr_Kind_Fourside, 0, 0 },     { Gr_Kind_Last, 0, 0 },
    { Gr_Kind_Flatzone, 0, 0 },     { Gr_Kind_Kraid, 0, 0 },
    { Gr_Kind_Battle, 0, 0 },       { Gr_Kind_Shrine, 0, 0 },
    { Gr_Kind_Castle, 0, 0 },       { Gr_Kind_Story, 0, 0 },
    { Gr_Kind_Onett, 0, 0 },        { Gr_Kind_Izumi, 0, 0 },
    { Gr_Kind_PStadium, 0, 0 },     { Gr_Kind_Zebes, 0, 0 },
    { Gr_Kind_GreatBay, 0, 0 },     { Gr_Kind_Yorster, 0, 0 },
    { Gr_Kind_Icemt, 0, 0 },        { Gr_Kind_MuteCity, 0, 0 },
    { Gr_Kind_RCruise, 0, 0 },      { Gr_Kind_Figure1, 0, 0 },
    { Gr_Kind_Battle, 0, 0 },       { Gr_Kind_Corneria, 0, 0 },
    { Gr_Kind_Garden, 0, 0 },       { Gr_Kind_Kongo, 0, 0 },
    { Gr_Kind_Last, 0, 0 },         { Gr_Kind_Zebes, 0, 0 },
    { Gr_Kind_Castle, 0, 0 },       { Gr_Kind_Inishie2, 0, 0 },
    { Gr_Kind_Kraid, 0, 0 },        { Gr_Kind_Yorster, 0, 0 },
    { Gr_Kind_Fourside, 0, 0 },     { Gr_Kind_Figure2, 0, 0 },
    { Gr_Kind_Venom, 0, 0 },        { Gr_Kind_Greens, 0, 0 },
    { Gr_Kind_Shrine, 0, 0 },       { Gr_Kind_Izumi, 0, 0 },
    { Gr_Kind_Inishie1, 0, 0 },     { Gr_Kind_Corneria, 0, 0 },
    { Gr_Kind_BigBlueRoute, 0, 0 }, { Gr_Kind_GreatBay, 0, 0 },
    { Gr_Kind_OldPupupu, 0, 0 },    { Gr_Kind_Fourside, 0, 0 },
    { Gr_Kind_Izumi, 0, 0 },        { Gr_Kind_Inishie2, 0, 0 },
    { Gr_Kind_PStadium, 0, 0 },     { Gr_Kind_Shrine, 0, 0 },
    { Gr_Kind_Shrine, 0, 0 },       { Gr_Kind_Pura, 0, 0 },
    { Gr_Kind_BigBlue, 0, 0 },      { Gr_Kind_Battle, 0, 0 },
    { Gr_Kind_Flatzone, 0, 0 },     { Gr_Kind_Shrine, 0, 0 },
    { Gr_Kind_Figure3, 0, 0 },      { Gr_Kind_Story, 0, 0 },
    { Gr_Kind_Inishie1, 0, 0 },     { Gr_Kind_Last, 0, 0 },
    { Gr_Kind_Last, 0, 0 },         { Gr_Kind_Garden, 0, 0 },
    { Gr_Kind_Story, 0, 0 },        { Gr_Kind_Castle, 0, 0 },
    { Gr_Kind_RCruise, 0, 0 },      { Gr_Kind_GreatBay, 0, 0 },
    { Gr_Kind_Shrine, 0, 0 },       { Gr_Kind_MuteCity, 0, 0 },
    { Gr_Kind_Corneria, 0, 0 },     { Gr_Kind_PStadium, 0, 0 },
    { Gr_Kind_Onett, 0, 0 },        { Gr_Kind_Icemt, 0, 0 },
    { Gr_Kind_Inishie2, 0, 0 },     { Gr_Kind_Pura, 0, 0 },
    { Gr_Kind_Last, 0, 0 },         { Gr_Kind_Flatzone, 0, 0 },
    { Gr_Kind_Venom, 0, 0 },        { Gr_Kind_PStadium, 0, 0 },
    { Gr_Kind_GreatBay, 0, 0 },     { Gr_Kind_Shrine, 0, 0 },
    { Gr_Kind_Last, 0, 0 },         { Gr_Kind_Battle, 0, 0 },
    { Gr_Kind_PStadium, 0, 0 },     { Gr_Kind_Last, 0, 0 },
    { Gr_Kind_Inishie2, 0, 0 },     { Gr_Kind_Izumi, 0, 0 },
    { Gr_Kind_Flatzone, 0, 0 },     { Gr_Kind_Castle, 0, 0 },
    { Gr_Kind_Last, 0, 0 },         { Gr_Kind_GreatBay, 0, 0 },
    { Gr_Kind_Battle, 0, 0 },       { Gr_Kind_PStadium, 0, 0 },
    { Gr_Kind_Shrine, 0, 0 },       { Gr_Kind_Battle, 0, 0 },
};

GrKind Stage_8022519C(StKind stkind)
{
#if MELEE_STAGE_BUILDER_MOD
    return Stage_GetRuntimeStageId(stkind);
#else
    return stage_id_map[stkind].grkind;
#endif
}

void Stage_802251B4(StKind stkind)
{
#if MELEE_STAGE_BUILDER_MOD
    GrKind physical_stage_id = Stage_GetPhysicalStageId(stkind);
    GrKind runtime_stage_id = Stage_GetRuntimeStageId(stkind);
    char* original_path;

    /* Preparing another match restores the prior external host descriptor.
     * Apply this selection's DAT afterward, or that restore can make a repeat
     * skin preload the retail archive instead. Match the actual load order. */
    Stage_PrepareSelectedExternalStage(physical_stage_id);
    original_path = Stage_ApplyCustomDatPath(physical_stage_id, stkind);
    grCustomStageCurrentLoadUsesCustomDat = Stage_GetCustomDatPath(stkind) != NULL;

    Ground_801C06B8(physical_stage_id);
    Stage_RestoreCustomDatPath(physical_stage_id, original_path);
    switch (runtime_stage_id) {
    case Gr_Kind_Izumi:
        grIzumi_801CD2D4();
        break;
    case Gr_Kind_PStadium:
        grStadium_801D511C();
        break;
    }
#else
    Ground_801C06B8(stage_id_map[stkind].grkind);
#endif
}

#if MELEE_STAGE_BUILDER_MOD
static void Stage_LoadExternalArchive(StageIdPair* pair,
                                      StageData* physical_stage_data,
                                      StageData* runtime_stage_data,
                                      char* original_data_path)
{
    s32 load_kind = pair->stkind == 0x55 ? 0 : 1;

    Ground_801BFFB0();
    stage_info.grkind = runtime_stage_data->grkind;
    grDatFiles_801C6038(physical_stage_data->data1, 0, load_kind);
    runtime_stage_data = grExternalStageConfigureArchive(
        grDatFiles_GetArchive()->unk0, runtime_stage_data, original_data_path);
    HSD_ASSERT(1172, runtime_stage_data != NULL);

    stage_info.on_touch_line = runtime_stage_data->on_touch_line;
    stage_info.on_check_shadow_render = runtime_stage_data->on_check_shadow_render;
    grExternalStageInitDefaultStageParams(&stage_info.xA0);
    grExternalStageFinishLoad();
}
#endif

void Stage_802251E8(StKind stkind, s32* _)
{
    StageIdPair local_data;
#if MELEE_STAGE_BUILDER_MOD
    StKind requested_stkind = stkind;
    StKind physical_load_stkind = Stage_GetPhysicalLoadId(stkind);
    GrKind runtime_stage_id;
    char* original_path;
#endif

#if MELEE_STAGE_BUILDER_MOD
    {
        s32 music_slot = Stage_GetSelectedCustomSssSlotForStageLoad();
        if (music_slot >= 0) {
            Stage_SetActiveCustomSssSlot(music_slot);
        }
    }
    selected_stage.stkind = physical_load_stkind;
    selected_stage.entry = &stage_id_map[physical_load_stkind];
#else
    selected_stage.stkind = stkind;
    selected_stage.entry = &stage_id_map[stkind];
#endif

    local_data = default_stage_pair;

#if MELEE_STAGE_BUILDER_MOD
    local_data.grkind = Stage_GetPhysicalStageId(requested_stkind);
#else
    local_data.grkind = selected_stage.entry->grkind;
#endif
    local_data.stkind = selected_stage.stkind;

#if MELEE_STAGE_BUILDER_MOD
    Stage_PrepareSelectedExternalStage(local_data.grkind);
    original_path = Stage_ApplyCustomDatPath(local_data.grkind, requested_stkind);
    grCustomStageCurrentLoadUsesCustomDat =
        Stage_GetCustomDatPath(requested_stkind) != NULL;
    runtime_stage_id = Stage_GetRuntimeStageId(requested_stkind);
    grCustomHost_ConfigurePhysicalStage(
        runtime_stage_id == Gr_Kind_Custom ? local_data.grkind : -1,
        runtime_stage_id == Gr_Kind_Custom
            ? Stage_GetStageData(local_data.grkind)
            : NULL);
    grCustomStageRuntimeInitStageId = runtime_stage_id;
    if (grExternalStageGetPendingKind() != GR_EXTERNAL_STAGE_NONE) {
        Stage_LoadExternalArchive(
            &local_data, Stage_GetStageData(local_data.grkind),
            Stage_GetStageData(runtime_stage_id), original_path);
    } else {
        Ground_801C0754(&local_data);
    }
    grCustomStageRuntimeInitStageId = -1;
    Stage_RestoreCustomDatPath(local_data.grkind, original_path);
    Stage_ApplyRuntimeStage(runtime_stage_id);
    Stage_ApplyActiveMetaStageRuntime();
#else
    Ground_801C0754(&local_data);
#endif
}

void Stage_8022524C(void)
{
    StageIdPair local_data;
#if MELEE_STAGE_BUILDER_MOD
    StageData* stage_data;
#endif

    local_data = default_stage_pair;

#if MELEE_STAGE_BUILDER_MOD
    // Match teardown can clear stage_info before this wrapper runs again.
    // The load record remains latched and is the native fallback in that case.
    stage_data = Stage_ResolveLifecycleStageData(&local_data);
#else
    local_data.grkind = selected_stage.entry->grkind;
#endif
    local_data.stkind = selected_stage.stkind;

#if MELEE_STAGE_BUILDER_MOD
    grCustomStageRuntimeInitStageId = local_data.grkind;
    grExternalStageObserveLifecycle(GR_EXTERNAL_LIFECYCLE_ON_INIT_ENTERED,
                                    stage_data != NULL ? stage_data->on_init
                                                       : NULL);
#endif
    Ground_801C0800(&local_data);
#if MELEE_STAGE_BUILDER_MOD
    grExternalStageObserveLifecycle(GR_EXTERNAL_LIFECYCLE_ON_INIT_RETURNED,
                                    stage_data != NULL ? stage_data->on_init
                                                       : NULL);
    grCustomStageRuntimeInitStageId = -1;
    Stage_ApplyActiveMetaStageRuntime();
    grCustomMetaRegisterVisualWrappers();
#endif
}

void Stage_80225298(void)
{
    StageIdPair local_data;
#if MELEE_STAGE_BUILDER_MOD
    StageData* stage_data;
#endif

    local_data = default_stage_pair;

#if MELEE_STAGE_BUILDER_MOD
    stage_data = Stage_ResolveLifecycleStageData(&local_data);
#else
    local_data.grkind = selected_stage.entry->grkind;
#endif
    local_data.stkind = selected_stage.stkind;

#if MELEE_STAGE_BUILDER_MOD
    grCustomStageRuntimeInitStageId = local_data.grkind;
    grExternalStageObserveLifecycle(GR_EXTERNAL_LIFECYCLE_ON_LOAD_ENTERED,
                                    stage_data != NULL ? stage_data->on_load
                                                       : NULL);
#endif
    Ground_OnLoad(&local_data);
#if MELEE_STAGE_BUILDER_MOD
    grExternalStageObserveLifecycle(GR_EXTERNAL_LIFECYCLE_ON_LOAD_RETURNED,
                                    stage_data != NULL ? stage_data->on_load
                                                       : NULL);
    grCustomStageRuntimeInitStageId = -1;
    Stage_ApplyActiveMetaStageRuntime();
    grCustomMetaRegisterVisualWrappers();
#endif
}

void Stage_802252E4(StKind stkind, HSD_GObj* _)
{
    StageIdPair local_data;
#if MELEE_STAGE_BUILDER_MOD
    StageData* stage_data;
#endif

    local_data = default_stage_pair;

#if MELEE_STAGE_BUILDER_MOD
    stage_data = Stage_ResolveLifecycleStageData(&local_data);
#else
    local_data.grkind = selected_stage.entry->grkind;
#endif
    local_data.stkind = stkind;

#if MELEE_STAGE_BUILDER_MOD
    grCustomStageRuntimeInitStageId = local_data.grkind;
    grExternalStageObserveLifecycle(GR_EXTERNAL_LIFECYCLE_ON_START_ENTERED,
                                    stage_data != NULL ? stage_data->on_start
                                                       : NULL);
#endif
    Ground_801C0FB8(&local_data);
#if MELEE_STAGE_BUILDER_MOD
    grExternalStageObserveLifecycle(GR_EXTERNAL_LIFECYCLE_ON_START_RETURNED,
                                    stage_data != NULL ? stage_data->on_start
                                                       : NULL);
    grCustomStageRuntimeInitStageId = -1;
    Stage_ApplyActiveMetaStageRuntime();
    grCustomMetaRegisterVisualWrappers();
#endif
}

void Stage_8022532C(StKind stkind, s32 arg1)
{
    StageIdPair local_data;

    local_data = default_stage_pair;

#if MELEE_STAGE_BUILDER_MOD
    local_data.grkind = stage_info.grkind;
#else
    local_data.grkind = selected_stage.entry->grkind;
#endif
    local_data.stkind = stkind;

    Ground_DemoInit(&local_data, arg1);
}

#ifdef TARGET_PC
#include "pc/stage_builder_bindings_stage.inc"
#endif
