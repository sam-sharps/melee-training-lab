#include "gmcustomsettings.h"

#if MELEE_STAGE_BUILDER_MOD

volatile u8 gmCustomSettingsRetroMeleeEnabled = 0;
volatile u8 gmCustomSettingsRandomizedStageMusicEnabled = 0;
volatile u8 gmCustomSettingsAnimeleeEnabled = 0;
static u32 gmCustomSettingsAnimeleeRevision = 0;

bool gmCustomSettings_IsRetroMeleeEnabled(void)
{
    return gmCustomSettingsRetroMeleeEnabled != 0;
}

void gmCustomSettings_SetRetroMeleeEnabled(bool enabled)
{
    gmCustomSettingsRetroMeleeEnabled = enabled ? 1 : 0;
}

void gmCustomSettings_ToggleRetroMelee(void)
{
    gmCustomSettings_SetRetroMeleeEnabled(
        !gmCustomSettings_IsRetroMeleeEnabled());
}

bool gmCustomSettings_IsRandomizedStageMusicEnabled(void)
{
    return gmCustomSettingsRandomizedStageMusicEnabled != 0;
}

void gmCustomSettings_SetRandomizedStageMusicEnabled(bool enabled)
{
    gmCustomSettingsRandomizedStageMusicEnabled = enabled ? 1 : 0;
}

void gmCustomSettings_ToggleRandomizedStageMusic(void)
{
    gmCustomSettings_SetRandomizedStageMusicEnabled(
        !gmCustomSettings_IsRandomizedStageMusicEnabled());
}

bool gmCustomSettings_IsAnimeleeEnabled(void)
{
    return gmCustomSettingsAnimeleeEnabled != 0;
}

u32 gmCustomSettings_GetAnimeleeRevision(void)
{
    return gmCustomSettingsAnimeleeRevision;
}

void gmCustomSettings_SetAnimeleeEnabled(bool enabled)
{
    u8 next = enabled ? 1 : 0;

    if (gmCustomSettingsAnimeleeEnabled != next) {
        gmCustomSettingsAnimeleeEnabled = next;
        gmCustomSettingsAnimeleeRevision++;
    }
}

void gmCustomSettings_ToggleAnimelee(void)
{
    gmCustomSettings_SetAnimeleeEnabled(!gmCustomSettings_IsAnimeleeEnabled());
}

#endif
