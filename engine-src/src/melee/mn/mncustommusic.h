#ifndef MELEE_MN_MNCUSTOMMUSIC_H
#define MELEE_MN_MNCUSTOMMUSIC_H

#include <Runtime/platform.h>

#if MELEE_STAGE_BUILDER_MOD
#include <melee/gr/grcustomeditformat.h>

enum {
    MN_CUSTOM_MUSIC_CLOSED,
    MN_CUSTOM_MUSIC_EDITING,
    MN_CUSTOM_MUSIC_SAVING,
    MN_CUSTOM_MUSIC_ERROR,
    MN_CUSTOM_MUSIC_RELOADING,
    MN_CUSTOM_MUSIC_SAVED,
};

void mnCustomMusicReset(void);
bool mnCustomMusicOpen(u32 stage_id);
bool mnCustomMusicClose(void);
bool mnCustomMusicSetMode(u8 mode);
bool mnCustomMusicToggle(u32 key);
bool mnCustomMusicContains(u32 key);
bool mnCustomMusicSave(void);
bool mnCustomMusicRetry(void);
void mnCustomMusicPump(void);
u8 mnCustomMusicState(void);
s32 mnCustomMusicError(void);
const GrCustomEditMusicPreferences* mnCustomMusicDraft(void);

#endif
#endif
