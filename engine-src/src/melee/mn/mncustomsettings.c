#include "mncustomsettings.h"
#include "../gr/grcustomplatform.h"

#if MELEE_STAGE_BUILDER_MOD

#include "inlines.h"

#include <melee/gm/gmcustomsettings.h>
#include <melee/lb/lb_00B0.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/sc/types.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/gobjobject.h>
#include <sysdolphin/baselib/gobjplink.h>
#include <sysdolphin/baselib/gobjproc.h>

/* These are the exact row and ON/OFF assets used by retail Custom Rules.
 * MnMaAll already belongs to this scene; no private archive or GX overlay. */
extern StaticModelDesc MenMainConRl_Top;
extern StaticModelDesc MenMainCursorRl_Top;
extern StaticModelDesc MenMainCursorTr03_Top;

enum {
    CUSTOM_SETTING_RETRO_MELEE,
    CUSTOM_SETTING_RANDOMIZED_STAGE_MUSIC,
    CUSTOM_SETTING_ANIMELEE,
    CUSTOM_SETTING_COUNT,
    CUSTOM_SETTING_TEXT_BYTES = 256,
};

static const char* const mnCustomSettingsLabels[CUSTOM_SETTING_COUNT] = {
    "Retro Melee", "Random Music", "Animelee",
};
static const char* const mnCustomSettingsDescriptions[CUSTOM_SETTING_COUNT] = {
    "Disable shield drops and crouch dashbacks.",
    "Randomize stage music.",
    "Use Animelee characters and stages.",
};

volatile u8 mnCustomSettingsMenuOpen = 0;
static s32 mnCustomSettingsSelectedSetting;
static HSD_GObj* mnCustomSettingsObject;
static bool mnCustomSettingsPanelTitleHidden;
static u32 mnCustomSettingsPanelTitleFlags[5];
static HSD_JObj* mnCustomSettingsRows[CUSTOM_SETTING_COUNT][17];
static HSD_JObj* mnCustomSettingsValues[CUSTOM_SETTING_COUNT];
static HSD_Text* mnCustomSettingsTexts[CUSTOM_SETTING_COUNT + 2];
static u8 mnCustomSettingsLabelBuffers[CUSTOM_SETTING_COUNT][CUSTOM_SETTING_TEXT_BYTES];
static u8 mnCustomSettingsDescriptionBuffers[CUSTOM_SETTING_COUNT][CUSTOM_SETTING_TEXT_BYTES];
static u8 mnCustomSettingsTitleBuffer[CUSTOM_SETTING_TEXT_BYTES];
static u8 mnCustomSettingsHintBuffer[CUSTOM_SETTING_TEXT_BYTES];
static AnimLoopSettings mnCustomSettingsRowAnim[2] = {
    { 100.0F, 124.0F, -0.1F }, { 125.0F, 149.0F, -0.1F },
};
static AnimLoopSettings mnCustomSettingsCursorAnim = { 0.0F, 99.0F, 0.0F };
static AnimLoopSettings mnCustomSettingsArrowAnim = { 200.0F, 399.0F, 200.0F };

/* Static SIS strings avoid the growable-entry baseline and allocation churn.
 * The native encoder's spacing commands are for positioned entries; remove
 * those commands here, as the retail static labels use glyph kerning. */
static void mnCustomSettings_Encode(u8* out, const char* label)
{
    u8 encoded[CUSTOM_SETTING_TEXT_BYTES];
    s32 i, length = HSD_SisLib_803A67EC(encoded, (u8*) label);
    *out++ = 0x16;
    for (i = 0; i < length;) {
        if (encoded[i] == 10) {
            i += 5;
        } else if (encoded[i] == 11) {
            i++;
        } else {
            *out++ = encoded[i++];
            *out++ = encoded[i++];
        }
    }
    *out = 0;
}

/* Measure through SIS itself, including its native glyph kerning. Preserve
 * readable letter height, fitting only the width like the retail row art.
 * A glyph's transparent bearing can extend beyond the measured advance. */
void mnCustomSettings_FitText(HSD_Text* text, f32 max_width)
{
    f32 width, height;
    HSD_SisLib_803A8134(text->sis_buffer, text, &width, &height);
    width += 32.0F;
    if (width * text->font_size.x > max_width) {
        text->font_size.x = max_width / width;
    }
}

static HSD_Text* mnCustomSettings_Text(u8* buffer, f32 scale, f32 max_width)
{
    HSD_Text* text = HSD_SisLib_803A5ACC(0, mn_804D6BB5,
                                        0, 0, 18.8F, 640, 64);
    if (text != NULL) {
        /* The raw constructor does not initialize renderer state or allocate
         * the stack used even by a plain static string's width scan. */
        HSD_SisLib_803A6368(text, 0);
        GR_CUSTOM_TEXT_BUFFER(text, buffer);
        text->font_size.x = text->font_size.y = scale;
        mnCustomSettings_FitText(text, max_width);
    }
    return text;
}

static void mnCustomSettings_PlaceText(HSD_Text* text, HSD_JObj* joint,
                                       f32 x, f32 y)
{
    Vec3 local, world;
    if (text == NULL || joint == NULL) return;
    local.x = x;
    local.y = y;
    local.z = 0.1F;
    lb_8000B1CC(joint, &local, &world);
    text->pos_x = world.x;
    text->pos_y = -world.y;
    text->pos_z = world.z;
}

/* Main-menu label follows the existing animated button in world space. Only
 * its baked Tournament Melee lettering is hidden, never the native button. */
void mnCustomSettings_UpdateVsLabel(MainMenuData* data)
{
    HSD_JObj* joint;
    if (data->menu_kind != MENU_KIND_VS) return;
    if (data->custom_settings_label == NULL) {
        mnCustomSettings_Encode(mnCustomSettingsTitleBuffer, "Custom Settings");
        data->custom_settings_label =
            mnCustomSettings_Text(mnCustomSettingsTitleBuffer, 0.038F, 10.0F);
    }
    lb_80011E24(data->tree[5]->child, &joint, 3, -1);
    if (data->custom_settings_label == NULL || joint == NULL) return;
    HSD_JObjSetFlags(joint, JOBJ_HIDDEN);
    mnCustomSettings_PlaceText(data->custom_settings_label, joint, -4.8F, 0.55F);
    data->custom_settings_label->hidden = mnCustomSettings_IsOpen();
    if (data->hovered_selection == SEL_VS_TOURNAMENT) {
        data->custom_settings_label->text_color.r = 0;
        data->custom_settings_label->text_color.g = 0;
        data->custom_settings_label->text_color.b = 0;
    } else {
        data->custom_settings_label->text_color.r = 232;
        data->custom_settings_label->text_color.g = 186;
        data->custom_settings_label->text_color.b = 60;
    }
    data->custom_settings_label->active_color =
        data->custom_settings_label->text_color;
}

/* The panel's five baked title pieces share this native title band. Preserve
 * their flags while substituting the custom title, then let retail animate the
 * original title again on return to VS or entry into ordinary Custom Rules. */
void mnCustomSettings_UpdatePanelTitle(HSD_JObj* root)
{
    s32 i;
    HSD_JObj* joint;
    bool open = mnCustomSettings_IsOpen();
    if (!open && !mnCustomSettingsPanelTitleHidden) return;
    for (i = 0; i < 5; i++) {
        lb_80011E24(root, &joint, 82 + i, -1);
        if (open) {
            if (!mnCustomSettingsPanelTitleHidden) {
                mnCustomSettingsPanelTitleFlags[i] = joint->flags & JOBJ_HIDDEN;
            }
            HSD_JObjSetFlags(joint, JOBJ_HIDDEN);
        } else {
            HSD_JObjClearFlags(joint, JOBJ_HIDDEN);
            HSD_JObjSetFlags(joint, mnCustomSettingsPanelTitleFlags[i]);
        }
    }
    mnCustomSettingsPanelTitleHidden = open;
}

u8* mnCustomSettings_Description(void)
{
    mnCustomSettings_Encode(mnCustomSettingsHintBuffer,
                            "Configure gameplay and appearances.");
    return mnCustomSettingsHintBuffer;
}

static bool mnCustomSettings_IsEnabled(s32 setting)
{
    if (setting == CUSTOM_SETTING_RETRO_MELEE) {
        return gmCustomSettings_IsRetroMeleeEnabled();
    }
    if (setting == CUSTOM_SETTING_RANDOMIZED_STAGE_MUSIC) {
        return gmCustomSettings_IsRandomizedStageMusicEnabled();
    }
    return gmCustomSettings_IsAnimeleeEnabled();
}

static void mnCustomSettings_Refresh(void)
{
    s32 setting;
    for (setting = 0; setting < CUSTOM_SETTING_COUNT; setting++) {
        HSD_JObj** row = mnCustomSettingsRows[setting];
        bool selected = setting == mnCustomSettingsSelectedSetting;
        HSD_Text* text = mnCustomSettingsTexts[setting];
        text->text_color.r = text->text_color.g = text->text_color.b =
            selected ? 0 : 128;
        text->active_color = text->text_color;
        HSD_JObjReqAnimAll(row[2], mnCustomSettingsRowAnim[selected].start_frame);
        HSD_JObjAnimAll(row[2]);
        HSD_JObjSetFlagsAll(row[7], JOBJ_HIDDEN);
        HSD_JObjSetFlagsAll(row[8], JOBJ_HIDDEN);
        if (selected) {
            HSD_JObjClearFlagsAll(row[16], JOBJ_HIDDEN);
            HSD_JObjClearFlagsAll(row[13], JOBJ_HIDDEN);
            HSD_JObjReqAnimAll(row[16], mnCustomSettingsCursorAnim.start_frame);
            HSD_JObjReqAnimAll(row[13], mnCustomSettingsArrowAnim.start_frame);
        } else {
            HSD_JObjSetFlagsAll(row[16], JOBJ_HIDDEN);
            HSD_JObjSetFlagsAll(row[13], JOBJ_HIDDEN);
        }
        HSD_JObjReqAnimAll(mnCustomSettingsValues[setting],
                           mnCustomSettings_IsEnabled(setting) ? 3.0F : 23.0F);
        HSD_JObjAnimAll(mnCustomSettingsValues[setting]);
    }
    GR_CUSTOM_TEXT_BUFFER(mnCustomSettingsTexts[CUSTOM_SETTING_COUNT + 1],
        mnCustomSettingsDescriptionBuffers[mnCustomSettingsSelectedSetting]);
    mnCustomSettingsTexts[CUSTOM_SETTING_COUNT + 1]->font_size.x = 0.025F;
    mnCustomSettings_FitText(mnCustomSettingsTexts[CUSTOM_SETTING_COUNT + 1], 18.5F);
}

static void mnCustomSettings_Think(HSD_GObj* gobj)
{
    s32 setting;
    (void) gobj;
    for (setting = 0; setting < CUSTOM_SETTING_COUNT; setting++) {
        HSD_JObj** row = mnCustomSettingsRows[setting];
        bool selected = setting == mnCustomSettingsSelectedSetting;
        mn_8022ED6C(row[2], &mnCustomSettingsRowAnim[selected]);
        if (selected) {
            mn_8022ED6C(row[16], &mnCustomSettingsCursorAnim);
            mn_8022ED6C(row[13], &mnCustomSettingsArrowAnim);
        }
        mnCustomSettings_PlaceText(mnCustomSettingsTexts[setting],
                                   row[0], -9.0F, 0.55F);
    }
}

static void mnCustomSettings_Release(void)
{
    s32 i;
    for (i = 0; i < CUSTOM_SETTING_COUNT + 2; i++) {
        if (mnCustomSettingsTexts[i] != NULL) {
            HSD_SisLib_803A5CC4(mnCustomSettingsTexts[i]);
            mnCustomSettingsTexts[i] = NULL;
        }
    }
    if (mnCustomSettingsObject != NULL) {
        HSD_GObjFree(mnCustomSettingsObject);
        mnCustomSettingsObject = NULL;
    }
}

static void mnCustomSettings_Close(void)
{
    mnCustomSettingsMenuOpen = 0;
    mnCustomSettings_Release();
    mn_804A04F0.entering_menu = 0;
    mn_804A04F0.prev_menu = mn_804A04F0.cur_menu;
    mn_804A04F0.cur_menu = MENU_KIND_VS;
    mn_804A04F0.hovered_selection = SEL_VS_TOURNAMENT;
    mn_8022B3A0(MENU_STATE_EXIT_TO);
}

void mnCustomSettings_Reset(void)
{
    s32 i;
    /* Main-menu scene entry follows GObj/SIS teardown; do not free stale data. */
    mnCustomSettingsMenuOpen = 0;
    mnCustomSettingsObject = NULL;
    mnCustomSettingsPanelTitleHidden = false;
    for (i = 0; i < CUSTOM_SETTING_COUNT + 2; i++) {
        mnCustomSettingsTexts[i] = NULL;
    }
    mnCustomSettingsSelectedSetting = CUSTOM_SETTING_RETRO_MELEE;
}

bool mnCustomSettings_IsOpen(void)
{
    return mnCustomSettingsMenuOpen != 0;
}

static HSD_JObj* mnCustomSettings_LoadModel(StaticModelDesc* model)
{
    HSD_JObj* joint = HSD_JObjLoadJoint(GR_CUSTOM_DP(HSD_Joint, model->joint));
    if (joint != NULL) {
        HSD_JObjAddAnimAll(joint, GR_CUSTOM_DP(HSD_AnimJoint, model->animjoint), GR_CUSTOM_DP(HSD_MatAnimJoint, model->matanim_joint),
                           GR_CUSTOM_DP(HSD_ShapeAnimJoint, model->shapeanim_joint));
        HSD_JObjReqAnimAll(joint, 0.0F);
        HSD_JObjAnimAll(joint);
    }
    return joint;
}

void mnCustomSettings_Open(void)
{
    HSD_JObj* root;
    HSD_JObj* anchors[10];
    HSD_JObj* row;
    HSD_JObj* value;
    s32 i, j;
    if (mnCustomSettingsMenuOpen) return;
    mn_804A04F0.entering_menu = 0;
    mnCustomSettingsObject = GObj_Create(6, 7, 0x80);
    if (mnCustomSettingsObject == NULL) return;
    root = mnCustomSettings_LoadModel(&MenMainConRl_Top);
    if (root == NULL) {
        mnCustomSettings_Release();
        return;
    }
    HSD_GObjObject_80390A70(mnCustomSettingsObject, HSD_GObj_JObjKind, root);
    GObj_SetupGXLink(mnCustomSettingsObject, HSD_GObj_JObjCallback, 4, 0x80);
    for (i = 0; i < 10; i++) lb_80011E24(root, &anchors[i], i, -1);
    /* The settled frame of the native Custom Rules entry animation. */
    HSD_JObjReqAnim(anchors[2], 49.0F);
    HSD_JObjAnim(anchors[2]);
    for (i = 0; i < CUSTOM_SETTING_COUNT; i++) {
        HSD_JObjReqAnim(anchors[3 + i], CUSTOM_SETTING_COUNT);
        HSD_JObjAnim(anchors[3 + i]);
        row = mnCustomSettings_LoadModel(&MenMainCursorRl_Top);
        if (row == NULL) {
            mnCustomSettings_Release();
            return;
        }
        for (j = 0; j < 17; j++) {
            lb_80011E24(row, &mnCustomSettingsRows[i][j], j, -1);
        }
        HSD_JObjAddChild(anchors[3 + i], row);
        value = mnCustomSettings_LoadModel(&MenMainCursorTr03_Top);
        if (value == NULL) {
            mnCustomSettings_Release();
            return;
        }
        mnCustomSettingsValues[i] = value;
        HSD_JObjAddChild(anchors[3 + i], value);
        mnCustomSettings_Encode(mnCustomSettingsLabelBuffers[i],
                                mnCustomSettingsLabels[i]);
        mnCustomSettings_Encode(mnCustomSettingsDescriptionBuffers[i],
                                mnCustomSettingsDescriptions[i]);
        mnCustomSettingsTexts[i] =
            mnCustomSettings_Text(mnCustomSettingsLabelBuffers[i], 0.032F, 8.5F);
        if (mnCustomSettingsTexts[i] == NULL) {
            mnCustomSettings_Release();
            return;
        }
    }
    mnCustomSettings_Encode(mnCustomSettingsTitleBuffer, "Custom Settings");
    mnCustomSettingsTexts[CUSTOM_SETTING_COUNT] =
        mnCustomSettings_Text(mnCustomSettingsTitleBuffer, 0.045F, 24.0F);
    mnCustomSettingsTexts[CUSTOM_SETTING_COUNT + 1] =
        mnCustomSettings_Text(mnCustomSettingsDescriptionBuffers[0], 0.025F, 18.5F);
    if (mnCustomSettingsTexts[CUSTOM_SETTING_COUNT] == NULL ||
        mnCustomSettingsTexts[CUSTOM_SETTING_COUNT + 1] == NULL) {
        mnCustomSettings_Release();
        return;
    }
    mnCustomSettingsTexts[CUSTOM_SETTING_COUNT]->pos_x = -13.0F;
    mnCustomSettingsTexts[CUSTOM_SETTING_COUNT]->pos_y = -10.1F;
    mnCustomSettingsTexts[CUSTOM_SETTING_COUNT]->pos_z = 17.3F;
    mnCustomSettingsTexts[CUSTOM_SETTING_COUNT + 1]->pos_x = -9.5F;
    mnCustomSettingsTexts[CUSTOM_SETTING_COUNT + 1]->pos_y = 8.0F;
    mnCustomSettingsTexts[CUSTOM_SETTING_COUNT + 1]->pos_z = 17.0F;
    mnCustomSettingsSelectedSetting = CUSTOM_SETTING_RETRO_MELEE;
    mnCustomSettings_Refresh();
    mnCustomSettings_Think(mnCustomSettingsObject);
    HSD_GObj_SetupProc(mnCustomSettingsObject, mnCustomSettings_Think, 0);
    mnCustomSettingsMenuOpen = 1;
    mn_804A04F0.prev_menu = mn_804A04F0.cur_menu;
    mn_804A04F0.cur_menu = MENU_KIND_RULES_EXTRA;
    mn_804A04F0.entering_menu = 1;
}

void mnCustomSettings_HandleInput(u32 buttons)
{
    if (!mnCustomSettingsMenuOpen) return;
    /* Start also carries Confirm; exit before processing setting changes. */
    if (buttons & (MenuInput_Back | MenuInput_StartButton)) {
        lbAudioAx_80024030(0);
        mn_804D6BC8.cooldown = 5;
        mnCustomSettings_Close();
        return;
    } else if (buttons & MenuInput_Up) {
        lbAudioAx_80024030(2);
        mnCustomSettingsSelectedSetting--;
        if (mnCustomSettingsSelectedSetting < 0) {
            mnCustomSettingsSelectedSetting = CUSTOM_SETTING_COUNT - 1;
        }
    } else if (buttons & MenuInput_Down) {
        lbAudioAx_80024030(2);
        mnCustomSettingsSelectedSetting++;
        if (mnCustomSettingsSelectedSetting >= CUSTOM_SETTING_COUNT) {
            mnCustomSettingsSelectedSetting = 0;
        }
    } else if (buttons & (MenuInput_Confirm | MenuInput_Left | MenuInput_Right)) {
        lbAudioAx_80024030(1);
        if (mnCustomSettingsSelectedSetting == CUSTOM_SETTING_RETRO_MELEE) {
            gmCustomSettings_ToggleRetroMelee();
        } else if (mnCustomSettingsSelectedSetting ==
                   CUSTOM_SETTING_RANDOMIZED_STAGE_MUSIC) {
            gmCustomSettings_ToggleRandomizedStageMusic();
        } else {
            gmCustomSettings_ToggleAnimelee();
        }
    } else {
        return;
    }
    mn_804D6BC8.cooldown = 5;
    mnCustomSettings_Refresh();
}

#endif
