#ifndef MELEE_MN_STAGESW_H
#define MELEE_MN_STAGESW_H

#include <placeholder.h>
#include <Runtime/platform.h>

#include <sysdolphin/baselib/forward.h>

#define MN_STAGE_SWITCH_ENTRY_COUNT 29
#define MN_STAGE_SWITCH_LEFT_COLUMN_COUNT 15

/// Runtime record owned by the Random Stage menu GObj. The original
/// constructor allocates exactly 0xB4 bytes and passes this record directly to
/// the label, cursor, and row-layout helpers (not an HSD_GObj as older
/// decompilation signatures suggested).
typedef struct MnStageSwitchMenuData {
    /* 0x00 */ u8 displayed_menu_kind;
    /* 0x01 */ u8 selected_entry;
    /* 0x02 */ u8 enabled_by_entry[MN_STAGE_SWITCH_ENTRY_COUNT];
    /* 0x1F */ u8 transition_state;
    /* 0x20 */ HSD_JObj* frame_reference;
    /* 0x24 */ HSD_JObj* transition_panel;
    /* 0x28 */ HSD_JObj* selection_cursor;
    /* 0x2C */ HSD_JObj* left_column_origin;
    /* 0x30 */ HSD_JObj* left_column_next_row;
    /* 0x34 */ HSD_JObj* right_column_origin;
    /* 0x38 */ u8 x38[8];
    /* 0x40 */ HSD_Text* labels[MN_STAGE_SWITCH_ENTRY_COUNT];
} MnStageSwitchMenuData;

STATIC_ASSERT(sizeof(MnStageSwitchMenuData) == 0xB4);

/// Native Random Stage menu entry -> random-stage bit mapping. This ordering
/// differs from both the stage-select slot order and the internal stage-ID
/// order, so custom-package code must use this table rather than assuming the
/// menu entry is itself a stage bit.
extern u8 mnStageSw_803ED4C4[MN_STAGE_SWITCH_ENTRY_COUNT];

/* 2359C8 */ void mnStageSw_802359C8(MnStageSwitchMenuData* menu_data);
/* 236178 */ void mnStageSw_80236178(MnStageSwitchMenuData* menu_data,
                                     u8 entry_index);
/* 2364A0 */ HSD_JObj* mnStageSw_802364A0(
    MnStageSwitchMenuData* menu_data, u8 entry_index);
/* 237410 */ void mnStageSw_80237410(void);

#if MELEE_STAGE_BUILDER_MOD
void mnStageSw_CustomPackageCreateLabels(MnStageSwitchMenuData* menu_data);
void mnStageSw_CustomPackageFinalizeLayout(MnStageSwitchMenuData* menu_data,
                                           u8 selected_entry);
#endif

#endif
