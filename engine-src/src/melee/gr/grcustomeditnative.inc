/* Native editor-only CARD transport. The original bounded two-bank state
 * machine below is retained; completions occur synchronously at its explicit
 * pump boundary, independent of OS callback scheduling. Never opens Aurora or
 * Dolphin card files. */
#include <pc/paths.h>
#include <pc/net.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>

static u8 grCustomEditNativeImage[GR_CUSTOM_EDIT_NATIVE_IMAGE_SIZE];
static u8 grCustomEditNativeScratch[GR_CUSTOM_EDIT_NATIVE_IMAGE_SIZE];
static GrCustomEditStore grCustomEditNativeValidation;
static u32 grCustomEditNativeSize;
static u32 grCustomEditNativeHash;
static bool grCustomEditNativeInitialized, grCustomEditNativeLoadError;
static bool grCustomEditNativeSession, grCustomEditNativeCreated;

static void grCustomEditNativeRehash(void)
{
    u32 i, hash = 2166136261U;
    /* Presence and size are canonical; path/session mode are local only. */
    for (i = 0; i < 4; ++i) { hash ^= (grCustomEditNativeSize >> (24 - i * 8)) & 255; hash *= 16777619U; }
    for (i = 0; i < grCustomEditNativeSize; ++i) { hash ^= grCustomEditNativeImage[i]; hash *= 16777619U; }
    grCustomEditNativeHash = hash;
}

static bool grCustomEditNativePath(char* out, size_t capacity, bool temporary)
{
    char* pref;
    int count;
    if (pc_net_resim()) return false;
    pref = pc_get_pref_path();
    if (!pref) return false;
    count = SDL_snprintf(out, capacity, "%sstage-builder-%s.bin%s", pref,
        grCustomEditNativeSession ? "session" : "local", temporary ? ".pending" : "");
    SDL_free(pref);
    return count >= 0 && (size_t)count < capacity;
}

static bool grCustomEditNativeExists(bool* exists)
{
    char* pref; char** matches; int count = 0;
    if (pc_net_resim()) return false;
    pref = pc_get_pref_path();
    if (!pref) return false;
    matches = SDL_GlobDirectory(pref, grCustomEditNativeSession ?
        "stage-builder-session.bin" : "stage-builder-local.bin", 0, &count);
    SDL_free(pref);
    if (!matches) return false;
    *exists = count != 0;
    SDL_free(matches);
    return true;
}

static bool grCustomEditNativeValid(const u8* data, u32 size)
{
    u32 generation;
    bool valid;
    if (size == 0) return true;
    if (!data || size != GR_CUSTOM_EDIT_NATIVE_IMAGE_SIZE) return false;
    valid = grCustomEditFormatDecodeBank(data, size / 2,
        &grCustomEditNativeValidation, &generation) == GR_CUSTOM_EDIT_FORMAT_OK;
    valid |= grCustomEditFormatDecodeBank(data + size / 2, size / 2,
        &grCustomEditNativeValidation, &generation) == GR_CUSTOM_EDIT_FORMAT_OK;
    return valid;
}

static bool grCustomEditNativeInitialize(void)
{
    char path[4096];
    SDL_PathInfo info;
    SDL_IOStream* file;
    size_t size;
    bool closed, exists;
    if (grCustomEditNativeInitialized) return !grCustomEditNativeLoadError;
    if (pc_net_resim() || !grCustomEditNativePath(path, sizeof(path), false)) return false;
    grCustomEditNativeInitialized = true;
    grCustomEditNativeSize = 0;
    if (!grCustomEditNativeExists(&exists)) {
        grCustomEditNativeLoadError = true; return false;
    }
    if (!exists) { grCustomEditNativeRehash(); return true; }
    if (!SDL_GetPathInfo(path, &info)) { grCustomEditNativeLoadError = true; return false; }
    if (info.type != SDL_PATHTYPE_FILE || info.size != GR_CUSTOM_EDIT_NATIVE_IMAGE_SIZE) {
        grCustomEditNativeLoadError = true; return false;
    }
    file = SDL_IOFromFile(path, "rb");
    if (!file) { grCustomEditNativeLoadError = true; return false; }
    size = SDL_ReadIO(file, grCustomEditNativeScratch, sizeof(grCustomEditNativeScratch));
    closed = SDL_CloseIO(file);
    if (!closed || size != GR_CUSTOM_EDIT_NATIVE_IMAGE_SIZE ||
        !grCustomEditNativeValid(grCustomEditNativeScratch, (u32)size)) {
        grCustomEditNativeLoadError = true; return false;
    }
    memcpy(grCustomEditNativeImage, grCustomEditNativeScratch, size);
    grCustomEditNativeSize = (u32)size;
    grCustomEditNativeRehash();
    return true;
}

static bool grCustomEditNativePersist(const u8* data)
{
    char path[4096], temporary[4096];
    SDL_IOStream* file;
    bool good, closed;
    if (pc_net_resim() || !grCustomEditNativePath(path, sizeof(path), false) ||
        !grCustomEditNativePath(temporary, sizeof(temporary), true)) return false;
    file = SDL_IOFromFile(temporary, "wb");
    if (!file) return false;
    good = SDL_WriteIO(file, data, GR_CUSTOM_EDIT_NATIVE_IMAGE_SIZE) == GR_CUSTOM_EDIT_NATIVE_IMAGE_SIZE;
    if (good) good = SDL_FlushIO(file);
    closed = SDL_CloseIO(file);
    /* SDL uses replace-existing MoveFileExW on Windows and rename on POSIX. */
    if (good && closed && SDL_RenamePath(temporary, path)) return true;
    SDL_RemovePath(temporary);
    return false;
}

bool grCustomEditNativeExport(u8* out, u32 capacity, u32* out_size)
{
    if (!out_size || pc_net_resim() || grCustomEditCardIsBusy() || !grCustomEditNativeInitialize()) return false;
    *out_size = grCustomEditNativeSize;
    if (!out) return true;
    if (capacity < grCustomEditNativeSize) return false;
    if (grCustomEditNativeSize) memcpy(out, grCustomEditNativeImage, grCustomEditNativeSize);
    return true;
}

bool grCustomEditNativeImport(const u8* data, u32 size, bool session)
{
    if (pc_net_resim() || grCustomEditCardIsBusy() || !grCustomEditNativeValid(data, size)) return false;
    /* Stage first: the caller may export/import the same live image. */
    if (size) memmove(grCustomEditNativeScratch, data, size);
    /* Invalidate decoded local stores before selecting the shared session.
     * Import is deliberately memory-only; the user's local catalog survives. */
    if (!grCustomEditCardShutdown()) return false;
    memset(grCustomEditNativeImage, 0, sizeof(grCustomEditNativeImage));
    if (size) memcpy(grCustomEditNativeImage, grCustomEditNativeScratch, size);
    grCustomEditNativeSize = size;
    grCustomEditNativeSession = session;
    grCustomEditNativeCreated = grCustomEditNativeLoadError = false;
    grCustomEditNativeInitialized = true;
    grCustomEditNativeRehash();
    return true;
}

bool grCustomEditNativeUseLocal(void)
{
    if (pc_net_resim() || grCustomEditCardIsBusy() || !grCustomEditCardShutdown()) return false;
    grCustomEditNativeSession = grCustomEditNativeInitialized = false;
    grCustomEditNativeCreated = grCustomEditNativeLoadError = false;
    return grCustomEditNativeInitialize();
}

u32 grCustomEditNativeStateHash(void) { return grCustomEditNativeHash; }

static s32 grCustomEditNativeProbe(s32 channel, s32* memory, s32* sector)
{
    if (channel < 0 || channel > 1) return CARD_RESULT_NOCARD;
    if (!grCustomEditNativeInitialize()) return CARD_RESULT_IOERROR;
    *memory = 128; *sector = 0x2000; return CARD_RESULT_READY;
}
static s32 grCustomEditNativeResult(s32 channel) { (void)channel; return CARD_RESULT_READY; }
static s32 grCustomEditNativeCancel(CARDFileInfo* file) { (void)file; return CARD_RESULT_READY; }
static s32 grCustomEditNativeClose(CARDFileInfo* file) { (void)file; return CARD_RESULT_READY; }
static s32 grCustomEditNativeMount(s32 channel, void* work, CARDCallback detach, CARDCallback done)
{ (void)work; (void)detach; if (done) done(channel, CARD_RESULT_READY); return CARD_RESULT_READY; }
static s32 grCustomEditNativeOpen(s32 channel, const char* name, CARDFileInfo* file)
{
    if (strcmp(name, GR_CUSTOM_EDIT_CARD_FILENAME)) return CARD_RESULT_NOFILE;
    if (!grCustomEditNativeInitialize()) return CARD_RESULT_IOERROR;
    if (!grCustomEditNativeSize) return CARD_RESULT_NOFILE;
    memset(file, 0, sizeof(*file)); file->chan = channel; file->length = grCustomEditNativeSize;
    return CARD_RESULT_READY;
}
static s32 grCustomEditNativeStatus(s32 channel, s32 file_no, CARDStat* stat)
{ (void)channel; (void)file_no; memset(stat, 0, sizeof(*stat)); stat->length = grCustomEditNativeSize; return CARD_RESULT_READY; }
static s32 grCustomEditNativeCreate(s32 channel, const char* name, u32 size, CARDFileInfo* file, CARDCallback done)
{
    if (pc_net_resim() || strcmp(name, GR_CUSTOM_EDIT_CARD_FILENAME) || size != GR_CUSTOM_EDIT_NATIVE_IMAGE_SIZE) return CARD_RESULT_IOERROR;
    if (grCustomEditNativeSize) return CARD_RESULT_EXIST;
    memset(grCustomEditNativeImage, 0, sizeof(grCustomEditNativeImage));
    grCustomEditNativeSize = size; grCustomEditNativeCreated = true;
    grCustomEditNativeRehash();
    grCustomEditNativeOpen(channel, name, file);
    if (done) done(channel, CARD_RESULT_READY);
    return CARD_RESULT_READY;
}
static s32 grCustomEditNativeRead(CARDFileInfo* file, void* out, s32 size, s32 offset, CARDCallback done)
{
    if (size < 0 || offset < 0 || (u32)offset > grCustomEditNativeSize || (u32)size > grCustomEditNativeSize - offset) return CARD_RESULT_IOERROR;
    memcpy(out, grCustomEditNativeImage + offset, size);
    if (done) done(file->chan, CARD_RESULT_READY);
    return CARD_RESULT_READY;
}
static s32 grCustomEditNativeWrite(CARDFileInfo* file, const void* data, s32 size, s32 offset, CARDCallback done)
{
    s32 result = CARD_RESULT_READY;
    if (pc_net_resim() || size < 0 || offset < 0 || (u32)offset > grCustomEditNativeSize || (u32)size > grCustomEditNativeSize - offset) return CARD_RESULT_IOERROR;
    memcpy(grCustomEditNativeScratch, grCustomEditNativeImage, sizeof(grCustomEditNativeImage));
    memcpy(grCustomEditNativeScratch + offset, data, size);
    if (!grCustomEditNativeValid(grCustomEditNativeScratch, grCustomEditNativeSize) || !grCustomEditNativePersist(grCustomEditNativeScratch)) {
        result = CARD_RESULT_IOERROR;
        if (grCustomEditNativeCreated) { grCustomEditNativeSize = 0; grCustomEditNativeRehash(); }
    } else {
        memcpy(grCustomEditNativeImage, grCustomEditNativeScratch, sizeof(grCustomEditNativeImage));
        grCustomEditNativeCreated = false;
        grCustomEditNativeRehash();
    }
    if (done) done(file->chan, result);
    return CARD_RESULT_READY;
}
static s32 grCustomEditNativeDelete(s32 channel, char* name, CARDCallback done)
{
    char path[4096]; bool exists; s32 result = CARD_RESULT_READY;
    if (pc_net_resim() || strcmp(name, GR_CUSTOM_EDIT_CARD_FILENAME) || !grCustomEditNativePath(path, sizeof(path), false)) return CARD_RESULT_IOERROR;
    if (!grCustomEditNativeExists(&exists) || (exists && !SDL_RemovePath(path))) result = CARD_RESULT_IOERROR;
    if (result == CARD_RESULT_READY) { grCustomEditNativeSize = 0; grCustomEditNativeCreated = false; grCustomEditNativeRehash(); }
    if (done) done(channel, result);
    return CARD_RESULT_READY;
}
#define CARDProbeEx grCustomEditNativeProbe
#define CARDGetResultCode grCustomEditNativeResult
#define CARDCancel grCustomEditNativeCancel
#define CARDClose grCustomEditNativeClose
#define CARDUnmount grCustomEditNativeResult
#define CARDMountAsync grCustomEditNativeMount
#define CARDOpen grCustomEditNativeOpen
#define CARDGetStatus grCustomEditNativeStatus
#define CARDCreateAsync grCustomEditNativeCreate
#define CARDReadAsync grCustomEditNativeRead
#define CARDWriteAsync grCustomEditNativeWrite
#define CARDDeleteAsync grCustomEditNativeDelete
