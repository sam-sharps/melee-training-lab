#include <melee/gr/grcustommusic.h>
#if MELEE_STAGE_BUILDER_MOD
#include <melee/gr/grcustomeditcard.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/lb/lbaudio_ax.h>
#include <sysdolphin/baselib/random.h>
#include <string.h>

typedef struct GrCustomMusicTrack {
    u32 key;
    s16 music_id;
    char source[9];
    char name[48];
    char path[32];
} GrCustomMusicTrack;
#include "grcustommusiccatalog.inc"

/* Patched only for tracks packaged in this build. Nonzero initializer retains
 * a writable DOL section; 0xFF is unavailable, not an enabled default. */
u8 grCustomMusicTrackAvailable[GR_CUSTOM_MUSIC_MAX_TRACKS] = { 0xFF };
volatile u32 grCustomMusicSelectedStageId;
volatile u8 grCustomMusicSelectedMode;
volatile u8 grCustomMusicSelectedCount;
volatile u32 grCustomMusicPreviewTrackKey;
volatile s16 grCustomMusicPreviewMusicId = -1;
volatile u32 grCustomMusicPreviewStarts;
volatile u32 grCustomMusicPreviewStops;
static u32 selected_keys[GR_CUSTOM_EDIT_MAX_MUSIC_TRACKS];
static u32 preview_requested_key;
static u8 preview_cooldown;
static bool preview_owned;

static const GrCustomMusicTrack* track_at(u16 index)
{
    u16 i;
    for (i = 0; i < GR_CUSTOM_MUSIC_CATALOG_COUNT; ++i) {
        if (grCustomMusicTrackAvailable[i] != 1) continue;
        if (index == 0) return &grCustomMusicCatalog[i];
        --index;
    }
    return NULL;
}

static const GrCustomMusicTrack* track_for_key(u32 key)
{
    u16 i;
    for (i = 0; i < GR_CUSTOM_MUSIC_CATALOG_COUNT; ++i) {
        if (grCustomMusicTrackAvailable[i] == 1 &&
            grCustomMusicCatalog[i].key == key) return &grCustomMusicCatalog[i];
    }
    return NULL;
}

u16 grCustomMusicTrackCount(void)
{
    u16 i, count = 0;
    for (i = 0; i < GR_CUSTOM_MUSIC_CATALOG_COUNT; ++i)
        if (grCustomMusicTrackAvailable[i] == 1) ++count;
    return count;
}

u32 grCustomMusicTrackKey(u16 index)
{
    const GrCustomMusicTrack* track = track_at(index);
    return track != NULL ? track->key : 0;
}

const char* grCustomMusicTrackName(u16 index)
{
    const GrCustomMusicTrack* track = track_at(index);
    return track != NULL ? track->name : "";
}

const char* grCustomMusicTrackSource(u16 index)
{
    const GrCustomMusicTrack* track = track_at(index);
    return track != NULL ? track->source : "";
}

bool grCustomMusicPlayRuntimeId(s32 music_id)
{
    u16 i;
    for (i = 0; i < GR_CUSTOM_MUSIC_CATALOG_COUNT; ++i) {
        const GrCustomMusicTrack* track = &grCustomMusicCatalog[i];
        if (grCustomMusicTrackAvailable[i] == 1 && track->music_id == music_id)
            return lbAudioAx_PlayStageMusicPath(track->path);
    }
    return false;
}

void grCustomMusicPumpPreview(void)
{
    const GrCustomMusicTrack* track;
    if (preview_cooldown != 0) { --preview_cooldown; return; }
    if (preview_requested_key == 0 ||
        preview_requested_key == grCustomMusicPreviewTrackKey) return;
    track = track_for_key(preview_requested_key);
    if (track == NULL) { preview_requested_key = 0; return; }
    preview_owned = true;
    /* Direct global disc paths avoid active-stage m-ex BGM ID aliases. */
    if (lbAudioAx_PlayStageMusicPath(track->path)) {
        grCustomMusicPreviewTrackKey = track->key;
        grCustomMusicPreviewMusicId = track->music_id;
        ++grCustomMusicPreviewStarts;
    } else {
        preview_requested_key = 0;
        grCustomMusicPreviewTrackKey = 0;
        grCustomMusicPreviewMusicId = -1;
    }
    preview_cooldown = 15;
}

bool grCustomMusicPreview(u32 key)
{
    if (track_for_key(key) == NULL) return false;
    if (preview_requested_key == key) { grCustomMusicStopPreview(); return true; }
    preview_requested_key = key;
    grCustomMusicPumpPreview();
    return true;
}

u32 grCustomMusicPreviewKey(void) { return grCustomMusicPreviewTrackKey; }

void grCustomMusicStopPreview(void)
{
    preview_requested_key = 0;
    if (grCustomMusicPreviewTrackKey != 0) {
        lbAudioAx_800236DC();
        ++grCustomMusicPreviewStops;
    }
    grCustomMusicPreviewTrackKey = 0;
    grCustomMusicPreviewMusicId = -1;
}

void grCustomMusicRestoreMenuMusic(void)
{
    grCustomMusicStopPreview();
    if (preview_owned) lbAudioAx_80023F28(gmMainLib_8015ECB0());
    preview_owned = false;
    preview_cooldown = 0;
}

void grCustomMusicSelectStage(u32 stage_id)
{
    GrCustomEditMusicPreferences prefs;
    u16 i;
    grCustomMusicSelectedStageId = stage_id;
    grCustomMusicSelectedMode = GR_CUSTOM_EDIT_MUSIC_DEFAULT;
    grCustomMusicSelectedCount = 0;
    memset(selected_keys, 0, sizeof(selected_keys));
    if (stage_id == 0 || !grCustomEditCardGetMusicPreferences(stage_id, &prefs)) return;
    if (prefs.mode == GR_CUSTOM_EDIT_MUSIC_RANDOM) {
        grCustomMusicSelectedMode = GR_CUSTOM_EDIT_MUSIC_RANDOM;
    } else if (prefs.mode == GR_CUSTOM_EDIT_MUSIC_PLAYLIST &&
               prefs.count <= GR_CUSTOM_EDIT_MAX_MUSIC_TRACKS) {
        for (i = 0; i < prefs.count; ++i) {
            if (track_for_key(prefs.track_keys[i]) != NULL)
                selected_keys[grCustomMusicSelectedCount++] = prefs.track_keys[i];
        }
        if (grCustomMusicSelectedCount != 0)
            grCustomMusicSelectedMode = GR_CUSTOM_EDIT_MUSIC_PLAYLIST;
    }
}

bool grCustomMusicHasStagePreference(void)
{
    return (grCustomMusicSelectedMode == GR_CUSTOM_EDIT_MUSIC_RANDOM &&
            grCustomMusicTrackCount() != 0) ||
           (grCustomMusicSelectedMode == GR_CUSTOM_EDIT_MUSIC_PLAYLIST &&
            grCustomMusicSelectedCount != 0);
}

bool grCustomMusicPlaySelectedStage(s32* music_id, s32* playlist_index)
{
    const GrCustomMusicTrack* track;
    s32 index;
    if (music_id == NULL || playlist_index == NULL ||
        !grCustomMusicHasStagePreference()) return false;
    if (grCustomMusicSelectedMode == GR_CUSTOM_EDIT_MUSIC_RANDOM) {
        index = HSD_Randi(grCustomMusicTrackCount());
        track = track_at(index);
    } else {
        index = HSD_Randi(grCustomMusicSelectedCount);
        track = track_for_key(selected_keys[index]);
    }
    if (track == NULL || !lbAudioAx_PlayStageMusicPath(track->path)) return false;
    *music_id = track->music_id;
    *playlist_index = index;
    return true;
}
#endif

#if defined(TARGET_PC)
#include "pc/stage_builder_bindings_grcustommusic.inc"
#endif
