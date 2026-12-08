#include "mncustommusic.h"

#if MELEE_STAGE_BUILDER_MOD
#include <melee/gr/grcustomeditcard.h>
#include <melee/gr/grcustommusic.h>
#include <string.h>

static GrCustomEditMusicPreferences draft;
static u8 state;
static s32 error;

void mnCustomMusicReset(void)
{
    memset(&draft, 0, sizeof(draft));
    state = MN_CUSTOM_MUSIC_CLOSED;
    error = GR_CUSTOM_EDIT_CARD_OK;
}

bool mnCustomMusicOpen(u32 stage_id)
{
    if (stage_id == 0 || state != MN_CUSTOM_MUSIC_CLOSED ||
        grCustomEditCardIsBusy() || !grCustomEditCardHasLoaded()) return false;
    memset(&draft, 0, sizeof(draft));
    grCustomEditCardGetMusicPreferences(stage_id, &draft);
    draft.stage_id_hash = stage_id;
    state = MN_CUSTOM_MUSIC_EDITING;
    error = GR_CUSTOM_EDIT_CARD_OK;
    return true;
}

bool mnCustomMusicClose(void)
{
    if (state == MN_CUSTOM_MUSIC_SAVING || state == MN_CUSTOM_MUSIC_RELOADING ||
        grCustomEditCardIsBusy()) return false;
    mnCustomMusicReset();
    return true;
}

bool mnCustomMusicContains(u32 key)
{
    u16 i;
    if (draft.mode != GR_CUSTOM_EDIT_MUSIC_PLAYLIST) return false;
    for (i = 0; i < draft.count; ++i)
        if (draft.track_keys[i] == key) return true;
    return false;
}

bool mnCustomMusicSetMode(u8 mode)
{
    if (state != MN_CUSTOM_MUSIC_EDITING ||
        (mode != GR_CUSTOM_EDIT_MUSIC_DEFAULT &&
         mode != GR_CUSTOM_EDIT_MUSIC_RANDOM)) return false;
    draft.mode = mode;
    draft.count = 0;
    memset(draft.track_keys, 0, sizeof(draft.track_keys));
    error = GR_CUSTOM_EDIT_CARD_OK;
    return true;
}

bool mnCustomMusicToggle(u32 key)
{
    u16 i, found;
    if (state != MN_CUSTOM_MUSIC_EDITING || key == 0) return false;
    if (mnCustomMusicContains(key)) {
        for (i = 0; i < draft.count; ++i)
            if (draft.track_keys[i] == key) break;
        for (; i + 1 < draft.count; ++i)
            draft.track_keys[i] = draft.track_keys[i + 1];
        draft.track_keys[--draft.count] = 0;
        error = GR_CUSTOM_EDIT_CARD_OK;
        return true;
    }
    /* Missing saved tracks stay in the draft and can be removed. New tracks
     * must belong to this ISO's available catalog. */
    found = 0;
    for (i = 0; i < grCustomMusicTrackCount(); ++i)
        if (grCustomMusicTrackKey(i) == key) { found = 1; break; }
    if (!found) return false;
    if (draft.count >= GR_CUSTOM_EDIT_MAX_MUSIC_TRACKS) {
        error = GR_CUSTOM_EDIT_CARD_LIMIT;
        return false;
    }
    draft.mode = GR_CUSTOM_EDIT_MUSIC_PLAYLIST;
    draft.track_keys[draft.count++] = key;
    error = GR_CUSTOM_EDIT_CARD_OK;
    return true;
}

static bool submit(void)
{
    if (!grCustomEditCardBeginSaveMusicPreferences(0, draft.stage_id_hash,
            draft.mode, draft.count, draft.track_keys)) {
        error = grCustomEditCardGetResult();
        state = MN_CUSTOM_MUSIC_ERROR;
        return false;
    }
    state = MN_CUSTOM_MUSIC_SAVING;
    error = GR_CUSTOM_EDIT_CARD_OK;
    return true;
}

bool mnCustomMusicSave(void)
{
    if (state != MN_CUSTOM_MUSIC_EDITING) return false;
    if (draft.mode == GR_CUSTOM_EDIT_MUSIC_PLAYLIST && draft.count == 0) {
        error = GR_CUSTOM_EDIT_CARD_INVALID_ARGUMENT;
        return false;
    }
    return submit();
}

bool mnCustomMusicRetry(void)
{
    if (state != MN_CUSTOM_MUSIC_ERROR) return false;
    /* Reload first: a failed callback can follow a committed bank. Saving
     * again from a stale generation could overwrite newer card contents. */
    if (!grCustomEditCardInit() || !grCustomEditCardBeginLoad(0)) {
        error = grCustomEditCardGetResult();
        return false;
    }
    state = MN_CUSTOM_MUSIC_RELOADING;
    return true;
}

static bool saved_matches_draft(void)
{
    GrCustomEditMusicPreferences saved;
    u16 i, j;
    memset(&saved, 0, sizeof(saved));
    grCustomEditCardGetMusicPreferences(draft.stage_id_hash, &saved);
    if (saved.mode != draft.mode || saved.count != draft.count) return false;
    /* A playlist is an equal-probability set. Card canonicalization may
     * change its order without changing the user's selection. */
    for (i = 0; i < draft.count; ++i) {
        for (j = 0; j < saved.count; ++j)
            if (draft.track_keys[i] == saved.track_keys[j]) break;
        if (j == saved.count) return false;
    }
    return true;
}

void mnCustomMusicPump(void)
{
    u8 completed = state;
    if (state != MN_CUSTOM_MUSIC_SAVING && state != MN_CUSTOM_MUSIC_RELOADING)
        return;
    grCustomEditCardPump();
    if (grCustomEditCardIsBusy()) return;
    error = grCustomEditCardGetResult();
    if (error != GR_CUSTOM_EDIT_CARD_OK) {
        state = MN_CUSTOM_MUSIC_ERROR;
    } else if (completed == MN_CUSTOM_MUSIC_RELOADING && !saved_matches_draft()) {
        submit();
    } else {
        state = MN_CUSTOM_MUSIC_SAVED;
    }
}

u8 mnCustomMusicState(void) { return state; }
s32 mnCustomMusicError(void) { return error; }
const GrCustomEditMusicPreferences* mnCustomMusicDraft(void) { return &draft; }
#endif
