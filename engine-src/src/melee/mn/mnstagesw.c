#include "mnstagesw.h"

#include "inlines.h"
#include "mnmain.h"
#include "mnruleplus.h"
#include <melee/gm/gm_1601.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/lb/lbaudio_ax.h>
#include <melee/lb/lbcardgame.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/sc/types.h>
#include <sysdolphin/baselib/debug.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/gobjobject.h>
#include <sysdolphin/baselib/gobjplink.h>
#include <sysdolphin/baselib/gobjproc.h>
#include <sysdolphin/baselib/gobjuserdata.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/memory.h>
#include <sysdolphin/baselib/sislib.h>

#include "mnstagesel.h"

#if !MELEE_STAGE_BUILDER_MOD
#define mnStageSel_CustomPackageStageIdAvailable gm_80164430
#define mnStageSel_CustomPackageReadRandomMenuInputs(port, data) mn_80229624(port)
#define mnStageSw_CustomPackageCreateLabels mnStageSw_802359C8
#define mnStageSw_CustomPackageFinalizeLayout mnStageSw_80236178
#endif

#define NUM_STAGES 29



AnimLoopSettings mnStageSw_803ED488[5] = {
    { 0.0f, 199.0f, 0.0f }, { 0.0f, 9.0f, -0.1f }, { 0.0f, 0.0f, -0.1f },
    { 0.0f, 0.0f, -0.1f },  { 0.0f, 0.0f, -0.1f },
};

/// Stage switch toggle indices - maps menu position to internal stage ID
u8 mnStageSw_803ED4C4[NUM_STAGES] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09,
    0x0B, 0x0A, 0x18, 0x1A, 0x1C, 0x0C, 0x0D, 0x0E, 0x0F, 0x10,
    0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x19, 0x1B,
};

/// Stage switch icon indices
static u8 mnStageSw_stageIcons[NUM_STAGES] = {
    0x08, 0x09, 0x11, 0x0A, 0x0C, 0x06, 0x0B, 0x07, 0x0E, 0x0D,
    0x1D, 0x17, 0x0F, 0x10, 0x12, 0x13, 0x14, 0x15, 0x1A, 0x1B,
    0x1C, 0x16, 0x18, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24,
};

static f32 mnStageSw_804D4BB8[2] = { 0.0F, 1.0F };
static HSD_GObj* mnStageSw_804D6BF0;
static s8 mnStageSw_804D6BF4;

extern StaticModelDesc MenMainConSs_Top;
extern StaticModelDesc MenMainCursorSs_Top;

/* 23593C */ static void mnStageSw_8023593C(HSD_GObj* gobj);
/* 2359C8 */ void mnStageSw_802359C8(MnStageSwitchMenuData* data);
/* 235C58 */ static s32 mnStageSw_80235C58(u8 arg0);
/* 235DC8 */ static void mnStageSw_80235DC8(const u8* user_data, s32 buttons);
/* 235F80 */ static void fn_80235F80(HSD_GObj* gobj);
/* 236178 */ void mnStageSw_80236178(MnStageSwitchMenuData* data, u8 idx);
/* 2364A0 */ HSD_JObj* mnStageSw_802364A0(MnStageSwitchMenuData* data, u8 idx);
/* 236548 */ static void mnStageSw_80236548(HSD_GObj* gobj, u8 arg1, u8 arg2);
/* 236998 */ static void fn_80236998(HSD_GObj* gobj);
/* 236CBC */ static HSD_GObj* mnStageSw_80236CBC(s8 arg0);

/// Sync stage toggle states from user data to unlock system.
/// For each stage, if it's unlocked, set its enable state from user_data[i+2].
/// Stack padding required to match original frame size.
static void mnStageSw_8023593C(HSD_GObj* gobj)
{
    s32 i;
    u8* user_data = gobj->user_data;
    u8* p;
    u8 pad[8];
    (void) pad;

#if MELEE_STAGE_BUILDER_MOD
    if (mnStageSel_CustomPackageEnabled()) {
        mnStageSel_CustomPackageSaveRandomMenuPage(gobj->user_data);
        return;
    }
#endif
    for (i = 0; i < NUM_STAGES; i++) {
        p = mnStageSw_803ED4C4 + (u8) i;
        if (mnStageSel_CustomPackageStageIdAvailable(gm_801641CC(*p)) != 0) {
            gm_801641E4(mnStageSw_803ED4C4[i], user_data[i + 2]);
        }
    }
}

void mnStageSw_802359C8(MnStageSwitchMenuData* data)
{
    f32 start_y;
    HSD_Text* text;
    f32 delta_y;
    f32 step_y;
    s32 i;

    start_y = -1.6f + HSD_JObjGetTranslationY(data->left_column_origin);
    step_y = HSD_JObjGetTranslationY(data->left_column_origin);
    delta_y = HSD_JObjGetTranslationY(data->left_column_next_row);
    (void) delta_y;
    delta_y -= step_y;

    for (i = 0; i < 15; i++) {
        text = HSD_SisLib_803A5ACC(
            0, mn_804D6BB5, 1.0f + HSD_JObjGetTranslationX(data->left_column_origin),
            -((delta_y * (f32) i) + start_y), 17.5f, 160.0f, 300.0f);
        data->labels[i] = text;
        text->font_size.x = 0.0521f;
        text->font_size.y = 0.0521f;
        text->default_alignment = 2;
        text->default_fitting = 1;
        if (mnStageSel_CustomPackageStageIdAvailable(gm_801641CC(mnStageSw_803ED4C4[(u8) i])) != 0) {
            HSD_SisLib_803A6368(text,
                                mnStageSw_stageIcons[mnStageSw_803ED4C4[i]]);
        } else {
            HSD_SisLib_803A6368(text, 0x25);
        }
    }

    for (i = 15; i < NUM_STAGES; i++) {
        text = HSD_SisLib_803A5ACC(
            0, mn_804D6BB5, 1.0f + HSD_JObjGetTranslationX(data->right_column_origin),
            -((delta_y * (f32) (i - 15)) + start_y), 17.5f, 160.0f, 300.0f);
        data->labels[i] = text;
        text->font_size.x = 0.0521f;
        text->font_size.y = 0.0521f;
        text->default_alignment = 2;
        text->default_fitting = 1;
        if (mnStageSel_CustomPackageStageIdAvailable(gm_801641CC(mnStageSw_803ED4C4[(u8) i])) != 0) {
            HSD_SisLib_803A6368(text,
                                mnStageSw_stageIcons[mnStageSw_803ED4C4[i]]);
        } else {
            HSD_SisLib_803A6368(text, 0x25);
        }
    }
}

static inline bool isPageEmpty(u8 arg0)
{
    s32 i;
    u8 start;
    u8 end;

    if (arg0 < 15) {
        start = 0;
        end = 14;
    } else {
        start = 15;
        end = 28;
    }
    for (i = start; i <= end; i++) {
        if (mnStageSel_CustomPackageStageIdAvailable(gm_801641CC(mnStageSw_803ED4C4[(u8) i])) != 0) {
            return false;
        }
    }
    return true;
}

static s32 mnStageSw_80235C58(u8 arg0)
{
    s32 next;
    s32 found;
    s32 curr;
    s32 temp;
    s32 low_bound;
    s32 high_bound;
    s32 idx;
    u8 low;
    u8 high;
    s32 prev;
    s32 i;

    if (arg0 < 15) {
        low = 0;
        high = 14;
    } else {
        low = 15;
        high = 28;
    }
    if (isPageEmpty(arg0)) {
        return -1;
    }

    if (arg0 < NUM_STAGES &&
        mnStageSel_CustomPackageStageIdAvailable(gm_801641CC(mnStageSw_803ED4C4[arg0])) != 0)
    {
        return arg0;
    }

    idx = arg0;
    next = idx + 1;
    curr = idx + (found = 1);
    low_bound = low;
    high_bound = high;
    for (i = 1; found; i++) {
        temp = idx - i;
        prev = temp;
        if (low_bound <= prev &&
            mnStageSel_CustomPackageStageIdAvailable(gm_801641CC(mnStageSw_803ED4C4[(u8) prev])) != 0)
        {
            return prev;
        }
        if (next <= high_bound &&
            mnStageSel_CustomPackageStageIdAvailable(gm_801641CC(mnStageSw_803ED4C4[(u8) curr])) != 0)
        {
            return idx + i;
        }
        next++;
        curr++;
    }
    /* PPC build fell off the end here; the loop above never terminates. */
    return -1;
}

static void mnStageSw_80235DC8(const u8* user_data, s32 buttons)
{
    s32 selection;
    u8 idx;

    idx = mn_804A04F0.hovered_selection;
    if (buttons & 1) {
        do {
            switch (idx) {
            case 0:
                mn_804A04F0.hovered_selection = 14;
                break;
            case 15:
                mn_804A04F0.hovered_selection = 28;
                break;
            default:
                mn_804A04F0.hovered_selection = idx - 1;
                break;
            }
            idx = mn_804A04F0.hovered_selection;
        } while (mnStageSel_CustomPackageStageIdAvailable(gm_801641CC(mnStageSw_803ED4C4[idx])) == 0);
        mn_804A04F0.confirmed_selection = user_data[idx + 2];
        return;
    }

    if (buttons & 2) {
        do {
            switch (idx) {
            case 14:
                mn_804A04F0.hovered_selection = 0;
                break;
            case 28:
                mn_804A04F0.hovered_selection = 15;
                break;
            default:
                mn_804A04F0.hovered_selection = idx + 1;
                break;
            }
            idx = mn_804A04F0.hovered_selection;
        } while (mnStageSel_CustomPackageStageIdAvailable(gm_801641CC(mnStageSw_803ED4C4[idx])) == 0);
        mn_804A04F0.confirmed_selection = user_data[idx + 2];
        return;
    }

    if (buttons & 4) {
        if (idx >= 15 && idx < NUM_STAGES) {
            selection = mnStageSw_80235C58(idx - 15);
            if (selection != -1) {
                mn_804A04F0.hovered_selection = (u8) selection;
                mn_804A04F0.confirmed_selection =
                    user_data[(u8) selection + 2];
            }
        }
    } else if ((buttons & 8) && idx < 15) {
        selection = mnStageSw_80235C58(idx + 15);
        if (selection != -1) {
            mn_804A04F0.hovered_selection = (u8) selection;
            mn_804A04F0.confirmed_selection = user_data[(u8) selection + 2];
        }
    }
}

static inline s32 mnStageSw_CountEnabled(const u8* user_data)
{
    s32 i;
    s32 count = 0;

#if MELEE_STAGE_BUILDER_MOD
    if (mnStageSel_CustomPackageEnabled()) {
        return mnStageSel_CustomPackageRandomEnabledCount();
    }
#endif
    for (i = 0; i < NUM_STAGES; i++) {
        if (user_data[i + 2] != 0) {
            count += 1;
        }
    }
    return count;
}

static inline void saveSettings(void)
{
    mnStageSw_8023593C(mnStageSw_804D6BF0);
    lbCardGame_SaveChanges();
}

static void fn_80235F80(HSD_GObj* gobj)
{
    s32 enabled;
    s32 result;
    u32 buttons;
    s32 count;
    u8* user_data;
    u8* confirmed;

    user_data = mnStageSw_804D6BF0->user_data;
    buttons = mn_804A04F0.buttons = mnStageSel_CustomPackageReadRandomMenuInputs(
        4U, mnStageSw_804D6BF0->user_data);
    PAD_STACK(0x18);
    if (buttons & 0x20) {
        sfxBack();
        mn_804A04F0.entering_menu = 0;
        saveSettings();
        mn_804D6BC8.cooldown = 5;
        mn_802339FC();
        HSD_GObjFree(gobj);
        return;
    }
    if ((u8) mnStageSw_804D6BF4 == 0) {
        if (buttons & 0x200) {
            if (mn_804A04F0.hovered_selection < NUM_STAGES) {
                if (*(confirmed = &mn_804A04F0.confirmed_selection) != 0) {
                    user_data = mnStageSw_804D6BF0->user_data;
                    count = mnStageSw_CountEnabled(user_data);
                    if (count > 1) {
                        enabled = 0;
                    } else {
                        enabled = 1;
                    }
                    if (enabled != 0) {
                        lbAudioAx_80024030(3);
                    } else {
                        sfxMove();
                        *confirmed = 0;
                    }
                } else {
                    sfxMove();
                    *confirmed = 1;
                }
                mnStageSw_8023593C(mnStageSw_804D6BF0);
                return;
            }
        } else if (buttons & 0x100) {
            sfxForward();
            result = gm_GetCurrentGameMode();
            switch (result) {
            case GM_MENU:
                saveSettings();
                mn_80229860(GM_VS);
                return;
            default:
                saveSettings();
                mn_8022F4CC();
                return;
            }
        }
        if (buttons & 0xF) {
            sfxMove();
            mnStageSw_80235DC8(user_data, buttons);
        }
    }
}

/// Position stage icon JObj based on index
/// Uses stored reference JObjs to calculate X/Y position
void mnStageSw_80236178(MnStageSwitchMenuData* data, u8 idx)
{
    HSD_JObj* jobj;
    HSD_JObj* ref_jobj;
    f32 delta;

    jobj = data->selection_cursor;
    HSD_JObjClearFlagsAll(jobj, JOBJ_HIDDEN);

    delta = HSD_JObjGetTranslationY(data->left_column_next_row) -
            HSD_JObjGetTranslationY(data->left_column_origin);

    if (idx < 15) {
        ref_jobj = data->left_column_origin;
        HSD_JObjSetTranslateX(jobj, HSD_JObjGetTranslationX(ref_jobj));
        HSD_JObjSetTranslateY(jobj, delta * (f32) idx +
                                        HSD_JObjGetTranslationY(data->left_column_origin));
    } else {
        ref_jobj = data->right_column_origin;
        HSD_JObjSetTranslateX(jobj, HSD_JObjGetTranslationX(ref_jobj));
        HSD_JObjSetTranslateY(jobj, delta * (f32) (idx - 15) +
                                        HSD_JObjGetTranslationY(data->left_column_origin));
    }
}
static HSD_JObj* mnStageSw_802364A0_noinline(MnStageSwitchMenuData* data, u8 idx);
static HSD_JObj* mnStageSw_802364A0_noinline(MnStageSwitchMenuData* data, u8 idx)
{
    return mnStageSw_802364A0(data, idx);
}

/// Get JObj for stage icon at given index
/// Navigates JObj tree stored in data->left_column_origin (idx < 15) or data->right_column_origin
/// (idx >= 15)
HSD_JObj* mnStageSw_802364A0(MnStageSwitchMenuData* data, u8 idx)
{
    HSD_JObj* jobj;
    u8 i;

    if (idx >= 15) {
        jobj = HSD_JObjGetChild(data->right_column_origin);
        for (i = 15; i < idx; i++) {
            jobj = HSD_JObjGetNext(jobj);
        }
        return jobj;
    }
    jobj = HSD_JObjGetChild(data->left_column_origin);
    for (i = 0; i < idx; i++) {
        jobj = HSD_JObjGetNext(jobj);
    }
    return jobj;
}

static void mnStageSw_80236548(HSD_GObj* gobj, u8 arg1, u8 arg2)
{
    HSD_JObj* hover_anim_jobj;
    HSD_JObj* cursor_jobj;
    HSD_JObj* jobj;
    MnStageSwitchMenuData* data;
    f32 delta_y;
    f32 frame;
    f32 x;
    u16 hovered;
    u8 sel;

    data = gobj->user_data;
    if (arg1 != 0) {
        jobj = mnStageSw_802364A0_noinline(data, data->selected_entry);
        lb_80011E24(jobj, &hover_anim_jobj, 3, -1);
        HSD_JObjSetFlagsAll(hover_anim_jobj, JOBJ_HIDDEN);
        frame = mn_8022F298(hover_anim_jobj);
        sel = (u8) mn_804A04F0.hovered_selection;
        jobj = mnStageSw_802364A0_noinline(data, sel);
        lb_80011E24(jobj, &hover_anim_jobj, 3, -1);
        HSD_JObjClearFlagsAll(hover_anim_jobj, JOBJ_HIDDEN);
        HSD_JObjReqAnimAll(hover_anim_jobj, frame);
        HSD_JObjAnimAll(hover_anim_jobj);
        cursor_jobj = data->selection_cursor;
        HSD_JObjClearFlagsAll(cursor_jobj, JOBJ_HIDDEN);
        delta_y = HSD_JObjGetTranslationY(data->left_column_next_row) -
                  HSD_JObjGetTranslationY(data->left_column_origin);
        (void) delta_y;
        if (sel < 15) {
            x = HSD_JObjGetTranslationX(data->left_column_origin);
            (void) x;
            HSD_JObjSetTranslateX(cursor_jobj, x);
            HSD_JObjSetTranslateY(cursor_jobj,
                                  delta_y * (f32) sel +
                                      HSD_JObjGetTranslationY(data->left_column_origin));
        } else {
            x = HSD_JObjGetTranslationX(data->right_column_origin);
            (void) x;
            HSD_JObjSetTranslateX(cursor_jobj, x);
            HSD_JObjSetTranslateY(cursor_jobj,
                                  delta_y * (f32) (sel - 15) +
                                      HSD_JObjGetTranslationY(data->left_column_origin));
        }
    }
    if (arg2 != 0) {
        HSD_JObj* sp3C;

        arg2 = mn_804A04F0.confirmed_selection;
        jobj = mnStageSw_802364A0_noinline(data,
                                           (u8) mn_804A04F0.hovered_selection);
        lb_80011E24(jobj, &sp3C, 2, -1);
        HSD_JObjReqAnimAll(sp3C, mnStageSw_804D4BB8[arg2]);
        HSD_JObjAnimAll(sp3C);
    }
    if (arg1 != 0) {
        hovered = mn_804A04F0.hovered_selection;
    } else {
        hovered = data->selected_entry;
    }
    sel = hovered;
    lb_80011E24(mnStageSw_802364A0_noinline(data, sel), &hover_anim_jobj, 3,
                -1);
    mn_8022ED6C(hover_anim_jobj, mnStageSw_803ED488);
}

static inline void mnStageSw_FinishEnter(HSD_GObj* menu_gobj,
                                         MnStageSwitchMenuData* data, HSD_JObj** child)
{
    HSD_JObj* jobj;
    s32 i;

    data->transition_state = i = 0;
    mnStageSw_CustomPackageCreateLabels(data);
    menu_gobj = menu_gobj->user_data;
    HSD_JObjClearFlagsAll(((MnStageSwitchMenuData*) menu_gobj)->left_column_origin, JOBJ_HIDDEN);
    HSD_JObjClearFlagsAll(((MnStageSwitchMenuData*) menu_gobj)->right_column_origin, JOBJ_HIDDEN);
    for (; i < NUM_STAGES; i++) {
        jobj = mnStageSw_802364A0((MnStageSwitchMenuData*) menu_gobj, i);
        if (i != ((MnStageSwitchMenuData*) menu_gobj)->selected_entry) {
            lb_80011E24(jobj, child, 3, -1);
            HSD_JObjSetFlagsAll(*child, JOBJ_HIDDEN);
        }
    }
    mnStageSw_CustomPackageFinalizeLayout((MnStageSwitchMenuData*) menu_gobj,
                       ((MnStageSwitchMenuData*) menu_gobj)->selected_entry);
    mnStageSw_804D6BF4 = 0;
}

static inline void mnStageSw_FreeTexts(MnStageSwitchMenuData* data)
{
    s32 i;

    for (i = 0; i < NUM_STAGES; i++) {
        HSD_SisLib_803A5CC4(data->labels[i]);
    }
}

static void fn_80236998(HSD_GObj* gobj)
{
    HSD_JObj* jobj;
    MnStageSwitchMenuData* current_data = gobj->user_data;
    MnStageSwitchMenuData* data = current_data;
    AnimLoopSettings* anims;
    s32 changed_menu;
    s32 changed_hovered;
    u64 pad3;
    HSD_JObj* child;
    s32 changed_confirmed;
    u8 state;

    changed_menu = 0;
    changed_hovered = 0;
    changed_confirmed = 0;
    state = data->transition_state;
    PAD_STACK(4);
    if ((state == 0 || state == 1 || state == 3) &&
        data->displayed_menu_kind != (u8) mn_804A04F0.cur_menu)
    {
        if (mn_804A04F0.entering_menu != 0) {
            data->transition_state = 4;
        } else {
            data->transition_state = 2;
        }
        switch ((s32) data->transition_state) {
        case 1:
            anims = &mnStageSw_803ED488[1];
            break;
        case 2:
            anims = &mnStageSw_803ED488[3];
            break;
        case 3:
            anims = &mnStageSw_803ED488[2];
            break;
        case 4:
            anims = &mnStageSw_803ED488[4];
            break;
        }
        jobj = data->transition_panel;
        HSD_JObjReqAnim(jobj, anims->start_frame);
        HSD_JObjAnim(jobj);
        state = data->transition_state;
        if (state == 0 || state == 1 || state == 3) {
            changed_menu = 1;
            changed_hovered = 1;
            changed_confirmed = 1;
        }
    }

    state = data->transition_state;
    if (state != 0) {
        jobj = data->transition_panel;
        switch ((s32) state) {
        case 1:
            anims = &mnStageSw_803ED488[1];
            break;
        case 2:
            anims = &mnStageSw_803ED488[3];
            break;
        case 3:
            anims = &mnStageSw_803ED488[2];
            break;
        case 4:
            anims = &mnStageSw_803ED488[4];
            break;
        }
        if (mn_8022F298(jobj) >= anims->end_frame) {
            switch ((s32) data->transition_state) {
            case 1:
            case 3:
                mnStageSw_FinishEnter(gobj, data, &child);
                return;
            case 2:
            case 4:
                mnStageSw_FreeTexts(data);
                HSD_GObjFree(gobj);
                return;
            }
        }
        HSD_JObjAnim(jobj);
    }

    state = data->transition_state;
    if (state == 0 || state == 1 || state == 3) {
        if ((s32) data->selected_entry != (s32) mn_804A04F0.hovered_selection) {
            changed_hovered = 1;
        }
        if (data->enabled_by_entry[mn_804A04F0.hovered_selection] !=
            mn_804A04F0.confirmed_selection)
        {
            changed_confirmed = 1;
        }
    }

    mnStageSw_80236548(gobj, changed_hovered, changed_confirmed);
    if (changed_menu != 0) {
        data->displayed_menu_kind = mn_804A04F0.cur_menu;
    }
    if (changed_hovered != 0) {
        data->selected_entry = mn_804A04F0.hovered_selection;
    }
    if (changed_confirmed != 0) {
        data->enabled_by_entry[mn_804A04F0.hovered_selection] =
            mn_804A04F0.confirmed_selection;
    }
}

static inline void mnStageSw_SetCursorPosition(MnStageSwitchMenuData* user_data)
{
    u8 hovered;
    f32 y_spacing;
    HSD_JObj* cursor;

    HSD_JObjSetFlagsAll(user_data->right_column_origin, JOBJ_HIDDEN);
    cursor = user_data->selection_cursor;
    hovered = user_data->selected_entry;
    HSD_JObjClearFlagsAll(cursor, JOBJ_HIDDEN);
    y_spacing = HSD_JObjGetTranslationY(user_data->left_column_next_row) -
                HSD_JObjGetTranslationY(user_data->left_column_origin);
    if (hovered < 15) {
        HSD_JObjSetTranslateX(cursor, HSD_JObjGetTranslationX(user_data->left_column_origin));
        HSD_JObjSetTranslateY(cursor,
                              y_spacing * (f32) hovered +
                                  HSD_JObjGetTranslationY(user_data->left_column_origin));
    } else {
        HSD_JObjSetTranslateX(cursor, HSD_JObjGetTranslationX(user_data->right_column_origin));
        HSD_JObjSetTranslateY(cursor,
                              y_spacing * (f32) (hovered - 15) +
                                  HSD_JObjGetTranslationY(user_data->left_column_origin));
    }
    HSD_JObjSetFlagsAll(user_data->selection_cursor, JOBJ_HIDDEN);
}

static inline void mnStageSw_InitUserData(MnStageSwitchMenuData* user_data, s8 state)
{
    s32 i;

    user_data->displayed_menu_kind = mn_804A04F0.cur_menu;
    user_data->selected_entry = (u8) mn_804A04F0.hovered_selection;
    user_data->transition_state = state;
    for (i = 0; (u8) i < NUM_STAGES; i++) {
        if (mnStageSel_CustomPackageStageIdAvailable(gm_801641CC(mnStageSw_803ED4C4[(u8) i])) != 0) {
            user_data->enabled_by_entry[(u8) i] = gm_IsStageUnlocked(mnStageSw_803ED4C4[i]);
        } else {
            user_data->enabled_by_entry[(u8) i] = 0;
        }
    }
}

static inline void mnStageSw_SetCursorAnim(s32 index, MnStageSwitchMenuData* user_data,
                                           HSD_JObj* cursor_jobj,
                                           u32* cursor_index,
                                           HSD_JObj** cursor_anim_jobj)
{
    u8 enabled;

    *cursor_index = (u8) index;
    enabled = user_data->enabled_by_entry[*cursor_index];
    lb_80011E24(cursor_jobj, cursor_anim_jobj, 2, -1);
    HSD_JObjReqAnimAll(*cursor_anim_jobj, mnStageSw_804D4BB8[enabled]);
}

static inline HSD_JObj* mnStageSw_CreateCursor(MnStageSwitchMenuData* user_data,
                                               s32 index,
                                               AnimLoopSettings* anims)
{
    HSD_JObj* cursor_jobj;
    HSD_JObj* cursor_anim_jobj;
    HSD_JObj* hover_anim_jobj;
    u8 hovered;
    u32 idx;

    hovered = mn_804A04F0.hovered_selection;
    cursor_jobj = HSD_JObjLoadJoint(DP(HSD_Joint, MenMainCursorSs_Top.joint));
    HSD_JObjAddAnimAll(cursor_jobj,
                       DP(HSD_AnimJoint, MenMainCursorSs_Top.animjoint),
                       DP(HSD_MatAnimJoint, MenMainCursorSs_Top.matanim_joint),
                       DP(HSD_ShapeAnimJoint,
                          MenMainCursorSs_Top.shapeanim_joint));
    mnStageSw_SetCursorAnim(index, user_data, cursor_jobj, &idx,
                            &cursor_anim_jobj);
    HSD_JObjAnimAll(cursor_anim_jobj);
    lb_80011E24(cursor_jobj, &hover_anim_jobj, 3, -1);
    if (idx == hovered) {
        HSD_JObjReqAnimAll(hover_anim_jobj, anims[0].start_frame);
        HSD_JObjAnimAll(hover_anim_jobj);
    } else {
        HSD_JObjSetFlagsAll(hover_anim_jobj, JOBJ_HIDDEN);
    }
    if (mnStageSel_CustomPackageStageIdAvailable(gm_801641CC(mnStageSw_803ED4C4[idx])) == 0) {
        HSD_JObjSetFlagsAll(cursor_jobj, JOBJ_HIDDEN);
    }
    return cursor_jobj;
}

static HSD_GObj* mnStageSw_80236CBC(s8 arg0)
{
    HSD_GObj* gobj;
    HSD_JObj* jobj;
    MnStageSwitchMenuData* user_data;
    AnimLoopSettings* anims = mnStageSw_803ED488;
    struct StaticModelDesc* mdl = &MenMainConSs_Top;
    f32 y_spacing;
    s32 i;

    gobj = GObj_Create(6, 7, 0x80);
    mnStageSw_804D6BF0 = gobj;

    jobj = HSD_JObjLoadJoint(DP(HSD_Joint, mdl->joint));
    HSD_GObjObject_80390A70(gobj, HSD_GObj_JObjKind, jobj);
    GObj_SetupGXLink(gobj, HSD_GObj_JObjCallback, 6, 0x80);
    HSD_GObj_SetupProc(gobj, fn_80236998, 0);

    HSD_JObjAddAnimAll(jobj, DP(HSD_AnimJoint, mdl->animjoint),
                       DP(HSD_MatAnimJoint, mdl->matanim_joint),
                       DP(HSD_ShapeAnimJoint, mdl->shapeanim_joint));
    HSD_JObjReqAnimAll(jobj, 0.0f);
    HSD_JObjAnimAll(jobj);

    user_data = HSD_MemAlloc(sizeof(MnStageSwitchMenuData));
    HSD_ASSERTREPORT(0x397, user_data, "Can't get user_data.\n");
    GObj_InitUserData(gobj, 0, HSD_Free, user_data);

    mnStageSw_InitUserData(user_data, arg0);

    for (i = 0; i < 6; i++) {
        lb_80011E24(jobj, &user_data->frame_reference + i, i, -1);
    }

    mn_804A04F0.confirmed_selection = user_data->enabled_by_entry[user_data->selected_entry];
    y_spacing = HSD_JObjGetTranslationY(user_data->left_column_next_row) -
                HSD_JObjGetTranslationY(user_data->left_column_origin);
    for (i = 0; i < NUM_STAGES; i++) {
        HSD_JObj* cursor_jobj;

        cursor_jobj = mnStageSw_CreateCursor(user_data, i, anims);
        if (i < 15) {
            HSD_JObjAddChild(user_data->left_column_origin, cursor_jobj);
            HSD_JObjAddTranslationY(cursor_jobj, y_spacing * (f32) i);
        } else {
            HSD_JObj* parent = user_data->right_column_origin;

            HSD_JObjAddChild(parent, cursor_jobj);
            HSD_JObjAddTranslationY(cursor_jobj, y_spacing * (f32) (i - 15));
        }
    }

    HSD_JObjSetFlagsAll(user_data->left_column_origin, JOBJ_HIDDEN);

    mnStageSw_SetCursorPosition(user_data);
    return gobj;
}

void mnStageSw_80237410(void)
{
    HSD_GObj* gobj;
    HSD_GObjProc* proc;

    mn_804A04F0.prev_menu = mn_804A04F0.cur_menu;
    mn_804A04F0.cur_menu = 0x11;
#if MELEE_STAGE_BUILDER_MOD
    if (mnStageSel_CustomPackageEnabled()) {
        mn_804A04F0.hovered_selection =
            mnStageSel_CustomPackageBeginRandomMenu();
    } else
#endif
    {
        mn_804A04F0.hovered_selection = mnStageSw_80235C58(0);
    }
    mnStageSw_804D6BF4 = 1;
    gobj = mnStageSw_80236CBC(1);
    HSD_GObj_80390CD4(gobj);
    gobj = GObj_Create(0, 1, 0x80);
    proc = HSD_GObj_SetupProc(gobj, fn_80235F80, 0);
    proc->flags_3 = HSD_GObj_804D783C;
}
