#ifndef MELEE_GM_GMCUSTOMSETTINGS_H
#define MELEE_GM_GMCUSTOMSETTINGS_H

#include <Runtime/platform.h>

extern volatile u8 gmCustomSettingsRetroMeleeEnabled;
extern volatile u8 gmCustomSettingsRandomizedStageMusicEnabled;
extern volatile u8 gmCustomSettingsAnimeleeEnabled;

bool gmCustomSettings_IsRetroMeleeEnabled(void);
void gmCustomSettings_SetRetroMeleeEnabled(bool enabled);
void gmCustomSettings_ToggleRetroMelee(void);
bool gmCustomSettings_IsRandomizedStageMusicEnabled(void);
void gmCustomSettings_SetRandomizedStageMusicEnabled(bool enabled);
void gmCustomSettings_ToggleRandomizedStageMusic(void);
bool gmCustomSettings_IsAnimeleeEnabled(void);
u32 gmCustomSettings_GetAnimeleeRevision(void);
void gmCustomSettings_SetAnimeleeEnabled(bool enabled);
void gmCustomSettings_ToggleAnimelee(void);

#endif
