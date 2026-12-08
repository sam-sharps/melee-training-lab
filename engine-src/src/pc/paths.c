/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "paths.h"
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

bool pc_is_portable(void) {
#if defined(__ANDROID__) || defined(__APPLE__) && TARGET_OS_IPHONE
    return false;
#else
    const char* base = SDL_GetBasePath();
    if (!base)
        return false;
    char* marker = NULL;
    SDL_asprintf(&marker, "%sportable.txt", base);
    SDL_PathInfo info;
    bool portable = marker && SDL_GetPathInfo(marker, &info) && info.type == SDL_PATHTYPE_FILE;
    SDL_free(marker);
    return portable;
#endif
}

char* pc_get_pref_path(void) {
    /* Private sessions and test peers must not share mutable settings/saves.
     * The launcher supplies an absolute path; keep the same SDL ownership and
     * trailing-separator contract as SDL_GetPrefPath on every desktop OS. */
    const char* override = SDL_getenv("MELEE_USER_DIR");
    if (override && *override) {
        char* path = NULL;
        const size_t len = SDL_strlen(override);
        SDL_asprintf(&path, "%s%s", override,
                     (override[len - 1] == '/' || override[len - 1] == '\\') ? "" : "/");
        if (path && !SDL_CreateDirectory(path)) {
            SDL_free(path);
            return NULL;
        }
        return path;
    }
    if (!pc_is_portable())
        return SDL_GetPrefPath(NULL, "native-melee-stage-builder");
    char* path = NULL;
    SDL_asprintf(&path, "%suser/", SDL_GetBasePath());
    if (path && !SDL_CreateDirectory(path)) {
        SDL_free(path);
        return NULL;
    }
    return path;
}
