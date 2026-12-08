#ifndef MELEE_MN_MNCUSTOMSETTINGS_H
#define MELEE_MN_MNCUSTOMSETTINGS_H

#include <Runtime/platform.h>
#include <sysdolphin/baselib/forward.h>

struct _MainMenuData;
void mnCustomSettings_UpdateVsLabel(struct _MainMenuData* data);
void mnCustomSettings_UpdatePanelTitle(HSD_JObj* root);
void mnCustomSettings_FitText(HSD_Text* text, f32 max_width);
u8* mnCustomSettings_Description(void);

extern volatile u8 mnCustomSettingsMenuOpen;

void mnCustomSettings_Reset(void);
bool mnCustomSettings_IsOpen(void);
void mnCustomSettings_Open(void);
void mnCustomSettings_HandleInput(u32 buttons);

#endif
