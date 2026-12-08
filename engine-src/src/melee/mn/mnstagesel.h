#ifndef GALE01_2599EC
#define GALE01_2599EC

#include <sysdolphin/baselib/forward.h>

#include <placeholder.h>

#include <melee/sc/types.h>

/* 2599EC */ int mnStageSel_802599EC(void);
/* 259C28 */ void mnStageSel_80259C28(void);
/* 259D84 */ void fn_80259D84(HSD_GObj*);
/* 259ED8 */ void mnStageSel_80259ED8(int);
/* 25A090 */ void fn_8025A090(HSD_GObj*);
/* 25A310 */ void fn_8025A310(HSD_GObj*);
/* 25A560 */ void fn_8025A560(HSD_GObj*);
/* 25A91C */ void fn_8025A91C(HSD_GObj*);
/* 25A974 */ void fn_8025A974(HSD_GObj*, intptr_t);
/* 25A998 */ void mnStageSel_Scene_OnEnter(UNK_T);
/* 25B850 */ void mnStageSel_Scene_OnFrame(void);
/* 25BB5C */ void mnStageSel_Scene_OnExit(UNK_T);
/* 25BBD4 */ int mnSelStageRandom(void);
/* 25BC08 */ int mnStageSel_8025BC08(int);

typedef struct DISC_STRUCT MnSelectStageModels {
    /* +00 */ StaticModelDesc icon_large;
    /* +10 */ StaticModelDesc icon_random;
    /* +20 */ StaticModelDesc icon_special;
    /* +30 */ StaticModelDesc stage_name;
    /* +40 */ StaticModelDesc icon_stacked;
    /* +50 */ StaticModelDesc menu_border;
    /* +60 */ StaticModelDesc stage_preview;
    /* +70 */ StaticModelDesc icon_hover;
    /* +80 */ StaticModelDesc cursor;
    /* +90 */ StaticModelDesc layout;
    /* +A0 */ StaticModelDesc background;
    /* +B0 */ StaticModelDesc now_loading;
} MnSelectStageModels;
DISC_ASSERT_SIZE(MnSelectStageModels, 0xC0);

typedef struct DISC_STRUCT MnSelectStageDataTable {
    /* 0x00 */ DISC_PTR(HSD_CObjDesc) cam;
    /* 0x04 */ DISC_PTR(HSD_LightDesc) light0;
    /* 0x08 */ DISC_PTR(HSD_LightDesc) light1;
    /* 0x0C */ DISC_PTR(HSD_FogDesc) fog;
    /* 0x10 */ MnSelectStageModels models;
} MnSelectStageDataTable;
struct MnStageSwitchMenuData;

#if MELEE_STAGE_BUILDER_MOD
bool grCustomStageAutoStartEnabled(void);
extern u8 grCustomStageAutoStartSingleSlot[2];
extern u8 grCustomStageSssVisibleBySlot[90];
bool mnStageSel_CustomPackageEnabled(void);
bool mnStageSel_CustomCatalogPresentationReady(void);
extern volatile u8 grCustomStageSssPresentationReady;
extern volatile u8 grCustomStageSssRenameCursor;
extern volatile u8 grCustomStageSssRenameLength;
extern volatile char grCustomStageSssRenameDraft[32];
void mnStageSel_CustomPackageRequestRandom(void);
bool mnStageSel_CustomSelectionIsProtectedTemplate(void);
extern u8 grCustomStageSssTemplateByPackageEntry[87];
extern u8 grCustomStageSssFolderByPackageEntry[87];
extern volatile u8 grCustomStageSssCatalogFolder[128];
extern volatile u8 grCustomStageSssCatalogPage[128];
extern volatile u8 grCustomStageSssCatalogSlot[128];
extern u16 grCustomStageSssDuplicateAssetByPackageEntry[87];
/* Hidden skin asset -> visible noneditable parent; 0xFFFF means unassociated. */
extern u16 grCustomStageSkinParentByPackageEntry[87];
extern volatile u8 grCustomStageSssSkinIndexByAsset[87];
extern u32 grCustomStageSssStageIdByPackageEntry[87];
extern u16 grCustomStageSssPackageVersionByPackageEntry[87];
extern u8 grCustomStageSssPackageSha1ByPackageEntry[87][20];
extern volatile u32 grCustomStageSelectedLogicalStageId;
extern u8 grCustomStageSssLogicalSlotsPerPage;
extern u8 grCustomStageSssGridColumns;
extern f32 grCustomStageSssGridWorldCenterBySlot[][2];
extern volatile u32 grCustomStageSssGrabbedStageId;
extern volatile u16 grCustomStageSssGrabIndex;
extern volatile u16 grCustomStageSssRandomPoolCount;
extern volatile u8 grCustomStageSssCatalogRandomEnabled[128];
extern volatile u8 grCustomStageSssMusicState;
extern volatile u8 grCustomStageSssMusicMode;
extern volatile u8 grCustomStageSssMusicCount;
extern volatile u16 grCustomStageSssMusicCursor;
extern volatile u32 grCustomStageSssMusicStageId;
extern volatile u32 grCustomStageSssMusicPreviewKey;
extern volatile s32 grCustomStageSssMusicResult;
extern volatile u32 grCustomStageSssMusicKeys[16];
int mnStageSel_CustomPackageSlotForRandomBit(int random_bit);
char* mnStageSel_CustomPackageNameForSlot(int slot);
bool mnStageSel_CustomPackageSlotIsOriginal(int slot);
bool mnStageSel_CustomPackageSlotIsExternal(int slot);
bool mnStageSel_CustomPackageStageIdAvailable(u16 stage_id);
s32 mnStageSel_CustomPackageRandomSwitchEnabled(void);
void mnStageSel_CustomPackageSaveRandomMenuPage(
    struct MnStageSwitchMenuData* menu_data);
bool mnStageSel_CustomPackageSwitchRandomMenuPage(
    struct MnStageSwitchMenuData* menu_data, int direction);
int mnStageSel_CustomPackageBeginRandomMenu(void);
int mnStageSel_CustomPackageRandomEnabledCount(void);
u32 mnStageSel_CustomPackageReadRandomMenuInputs(
    u32 port, struct MnStageSwitchMenuData* menu_data);
#endif

#endif
