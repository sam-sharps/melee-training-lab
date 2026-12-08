#ifndef GALE01_224A54
#define GALE01_224A54

#include <Runtime/platform.h>

#include <melee/gr/forward.h>
#include <sysdolphin/baselib/forward.h>

#include <dolphin/mtx.h>

#if MELEE_STAGE_BUILDER_MOD
#define GR_CUSTOM_STAGE_OVERRIDE_COUNT 60
#define GR_CUSTOM_STAGE_SSS_SLOT_COUNT 30
#define GR_CUSTOM_STAGE_SSS_STAGE_SLOT_COUNT 29
#define GR_CUSTOM_STAGE_SSS_PAGE_COUNT 3
#define GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT                                  \
    (GR_CUSTOM_STAGE_SSS_STAGE_SLOT_COUNT * GR_CUSTOM_STAGE_SSS_PAGE_COUNT)
#define GR_CUSTOM_STAGE_PATH_LENGTH 32
#define GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS 4
#define GR_CUSTOM_STAGE_MAX_MOTION_POINTS 4
#define GR_CUSTOM_STAGE_MAX_MUSIC_TRACKS 16
#define GR_CUSTOM_STAGE_MAX_RANDOM_MUSIC_TRACKS 96

extern GrKind grCustomStageRuntimeInitStageId;
extern u8 grCustomStageBaseOverrideBySlot[GR_CUSTOM_STAGE_OVERRIDE_COUNT];
extern u8 grCustomStagePhysicalOverrideByLoadId[GR_CUSTOM_STAGE_OVERRIDE_COUNT];
extern char grCustomStageDatPathByLoadId[GR_CUSTOM_STAGE_OVERRIDE_COUNT]
                                         [GR_CUSTOM_STAGE_PATH_LENGTH];
extern u8 grCustomStageBaseOverrideBySssSlot
    [GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT];
extern u8 grCustomStagePhysicalOverrideBySssSlot
    [GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT];
extern char grCustomStageDatPathBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                         [GR_CUSTOM_STAGE_PATH_LENGTH];
extern u8
    grCustomStageExternalKindBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT];
extern u8
    grCustomStageMexSourceKindBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT];
extern u16
    grCustomStageMexInternalIdBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT];
extern char
    grCustomStageMexCompanionPathBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                          [GR_CUSTOM_STAGE_PATH_LENGTH];
extern char
    grCustomStageMexSourceStageFilenameBySssSlot
        [GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT][GR_CUSTOM_STAGE_PATH_LENGTH];
extern u8 grCustomStageApplyUcf;
extern u8 grCustomStageUnlockAllCharacters;
extern u8 grCustomStageUnlockAllTrophies;
extern u8 grCustomStageBootToVsCss;
extern u8 grCustomStageDisableItems;
extern u8 grCustomStageDisableRumble;
extern u8 grCustomStageTournamentStockCount;
extern u8 grCustomStageTournamentTimerMinutes;
extern u8
    grCustomStageMusicCountBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT];
extern s16
    grCustomStageMusicIdBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                    [GR_CUSTOM_STAGE_MAX_MUSIC_TRACKS];
extern u16
    grCustomStageMusicWeightBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                        [GR_CUSTOM_STAGE_MAX_MUSIC_TRACKS];
extern u8 grCustomStageRandomMusicCount;
extern s16 grCustomStageRandomMusicIds
    [GR_CUSTOM_STAGE_MAX_RANDOM_MUSIC_TRACKS];
extern s8 grCustomStageMusicLastSssSlot;
extern s16 grCustomStageMusicLastId;
extern s8 grCustomStageMusicLastPlaylistIndex;
extern u8
    grCustomStageMotionCountBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT];
extern u8
    grCustomStageMotionChildBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                    [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS];
extern u8
    grCustomStageMotionJointBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                    [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS];
extern u16
    grCustomStageMotionPeriodBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                     [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS];
extern u16
    grCustomStageMotionPhaseBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                    [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS];
extern f32
    grCustomStageMotionStartXBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                     [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS];
extern f32
    grCustomStageMotionStartYBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                     [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS];
extern f32
    grCustomStageMotionEndXBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                   [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS];
extern f32
    grCustomStageMotionEndYBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                   [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS];
extern u8
    grCustomStageMotionPointCountBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                         [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS];
extern f32
    grCustomStageMotionPointXBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                      [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS]
                                      [GR_CUSTOM_STAGE_MAX_MOTION_POINTS];
extern f32
    grCustomStageMotionPointYBySssSlot[GR_CUSTOM_STAGE_PACKAGE_ENTRY_COUNT]
                                      [GR_CUSTOM_STAGE_MAX_MOTION_PLATFORMS]
                                      [GR_CUSTOM_STAGE_MAX_MOTION_POINTS];

typedef struct StageCustomMotionState {
    s32 frame;
} StageCustomMotionState;
#endif

/* 224A54 */ float Stage_GetCamBoundsLeftOffset(void);
/* 224A68 */ float Stage_GetCamBoundsRightOffset(void);
/* 224A80 */ float Stage_GetCamBoundsTopOffset(void);
/* 224A98 */ float Stage_GetCamBoundsBottomOffset(void);
/* 224AB0 */ float Stage_GetCamPanAngleRadians(void);
/* 224AC8 */ float Stage_GetCamMaxDepth(void);
/* 224AD8 */ float Stage_GetCamZoomRate(void);
/* 224AE8 */ float Stage_GetCamInfoX20(void);
/* 224AF8 */ float Stage_GetCamInfoX24(void);
/* 224B08 */ float Stage_GetCamFixedZoom(void);
/* 224B18 */ float Stage_GetCamTrackRatio(void);
/* 224B28 */ float Stage_GetCamTrackSmooth(void);
/* 224B38 */ float Stage_GetBlastZoneRightOffset(void);
/* 224B50 */ float Stage_GetBlastZoneLeftOffset(void);
/* 224B68 */ float Stage_GetBlastZoneTopOffset(void);
/* 224B80 */ float Stage_GetBlastZoneBottomOffset(void);

static inline bool Stage_IsOutsideBlastZone(Vec3* pos)
{
    if (pos->x > Stage_GetBlastZoneRightOffset()) {
        return true;
    }
    if (pos->x < Stage_GetBlastZoneLeftOffset()) {
        return true;
    }
    if (pos->y > Stage_GetBlastZoneTopOffset()) {
        return true;
    }
    if (pos->y < Stage_GetBlastZoneBottomOffset()) {
        return true;
    }
    return false;
}

static inline bool Stage_IsOutsideBlastZoneWithMargin(Vec3* pos, f32 margin)
{
    if (pos->x > Stage_GetBlastZoneRightOffset() - margin) {
        return true;
    }
    if (pos->x < Stage_GetBlastZoneLeftOffset() + margin) {
        return true;
    }
    if (pos->y > Stage_GetBlastZoneTopOffset() - margin) {
        return true;
    }
    if (pos->y < Stage_GetBlastZoneBottomOffset() + margin) {
        return true;
    }
    return false;
}

/* 224B98 */ float Stage_CalcUnkCamY(void);
/* 224BC4 */ float Stage_CalcUnkCamYBounds(void);
/* 224BF8 */ void Stage_UnkSetVec3TCam_Offset(Vec3*);
/* 224C1C */ float Stage_GetPauseCamZPosMin(void);
/* 224C2C */ float Stage_GetPauseCamZPosInit(void);
/* 224C3C */ float Stage_GetPauseCamZPosMax(void);
/* 224C4C */ float Stage_GetCamAngleRadiansUp(void);
/* 224C64 */ float Stage_GetCamAngleRadiansDown(void);
/* 224C7C */ float Stage_GetCamAngleRadiansLeft(void);
/* 224C94 */ float Stage_GetCamAngleRadiansRight(void);
/* 224CAC */ void Stage_80224CAC(Vec3*);
/* 224D94 */ void Stage_SetVecToFixedCamPos(Vec3*);
/* 224DB8 */ float Stage_GetCamFixedFov(void);
/* 224DC8 */ bool Stage_80224DC8(s32);
/* 224E38 */ void Stage_80224E38(Vec3*, s32);
/* 224E64 */ void Stage_80224E64(enum_t, Vec3*);
/* 224FDC */ bool Stage_80224FDC(Vec3*);
/* 225074 */ s32 Stage_80225074(s32);
/* 225194 */ StKind Stage_80225194(void);
/* 22519C */ GrKind Stage_8022519C(StKind stkind);
/* 2251B4 */ void Stage_802251B4(StKind stkind);
/* 2251E8 */ void Stage_802251E8(StKind stkind, s32*);
#if MELEE_STAGE_BUILDER_MOD
char* Stage_GetCustomDatPath(StKind idx);
bool Stage_IsCustomStageActive(void);
bool Stage_UsesCustomStageGeometry(void);
s32 Stage_GetSelectedCustomSssSlot(void);
void Stage_SetActiveCustomSssSlot(s32 slot);
bool Stage_HasConfiguredCustomMusic(void);
bool Stage_PlayConfiguredCustomMusic(void);
void Stage_CustomMotionReset(StageCustomMotionState* state);
bool Stage_CustomMotionApply(StageCustomMotionState* state, HSD_JObj* jobj,
                             bool reset_root);
bool Stage_CustomMotionBindCollision(HSD_JObj* jobj, bool sync_previous);
void Stage_CustomMotionAdvance(StageCustomMotionState* state);
void grCustomStageApplyItemsDisabled(void);
void grCustomStageApplyRumbleDisabled(void);
bool Stage_ApplyActiveMetaStageRuntime(void);
#endif
/* 22524C */ void Stage_8022524C(void);
/* 225298 */ void Stage_80225298(void);
/* 2252E4 */ void Stage_802252E4(StKind stkind, HSD_GObj*);
/* 22532C */ void Stage_8022532C(StKind stkind, s32);

#endif
