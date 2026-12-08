#ifndef MELEE_GR_GRCUSTOMMUSIC_H
#define MELEE_GR_GRCUSTOMMUSIC_H
#include <Runtime/platform.h>
#if MELEE_STAGE_BUILDER_MOD
#define GR_CUSTOM_MUSIC_MAX_TRACKS 96U
extern u8 grCustomMusicTrackAvailable[GR_CUSTOM_MUSIC_MAX_TRACKS];
extern volatile u32 grCustomMusicSelectedStageId;
extern volatile u8 grCustomMusicSelectedMode;
extern volatile u8 grCustomMusicSelectedCount;
extern volatile u32 grCustomMusicPreviewTrackKey;
extern volatile s16 grCustomMusicPreviewMusicId;
extern volatile u32 grCustomMusicPreviewStarts;
extern volatile u32 grCustomMusicPreviewStops;
u16 grCustomMusicTrackCount(void);
u32 grCustomMusicTrackKey(u16 index);
const char* grCustomMusicTrackName(u16 index);
const char* grCustomMusicTrackSource(u16 index);
/* Configured playlists use global IDs, never active-stage m-ex aliases. */
bool grCustomMusicPlayRuntimeId(s32 music_id);
bool grCustomMusicPreview(u32 key);
u32 grCustomMusicPreviewKey(void);
void grCustomMusicStopPreview(void);
void grCustomMusicRestoreMenuMusic(void);
void grCustomMusicPumpPreview(void);
/* Copy the preference before SSS/card scene teardown frees its read buffer. */
void grCustomMusicSelectStage(u32 stage_id);
bool grCustomMusicHasStagePreference(void);
bool grCustomMusicPlaySelectedStage(s32* music_id, s32* playlist_index);
#endif
#endif
