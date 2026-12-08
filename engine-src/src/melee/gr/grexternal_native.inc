/* MxDt contains BE32 descriptors, not host StageData or executable pointers.
 * Keep disc words separate and resolve only known retail callback identities
 * through the corresponding compiled native tables. Included by grexternal.c.
 * All mutable adapter state belongs to melee_game and its rollback regions. */
typedef struct GrExternalNativeFamily {
    StageData* native;
    u8 family;
    u8 rows;
    u32 table_address;
    u32 lifecycle[7];
    u32 maps[10][5];
} GrExternalNativeFamily;

#include "grexternal_native_bindings.inc"

static GrExternalPlaylistEntry grExternalNativePlaylistEntries[GR_EXTERNAL_MEX_PLAYLIST_ENTRY_MAX];
static GrExternalPlaylist grExternalNativePlaylist;
static char* grExternalNativeMusicFilenames[4096];

static void grExternalNativeResetSupport(void)
{
    memset(grExternalNativePlaylistEntries, 0, sizeof(grExternalNativePlaylistEntries));
    memset(&grExternalNativePlaylist, 0, sizeof(grExternalNativePlaylist));
    memset(grExternalNativeMusicFilenames, 0, sizeof(grExternalNativeMusicFilenames));
}

static u32 grExternalNativeWord(const void* ptr, u32 offset)
{
    const u8* p = (const u8*) ptr + offset;
    return ((u32) p[0] << 24) | ((u32) p[1] << 16) |
           ((u32) p[2] << 8) | p[3];
}

static u16 grExternalNativeHalf(const void* ptr, u32 offset)
{
    const u8* p = (const u8*) ptr + offset;
    return (u16) (((u16) p[0] << 8) | p[1]);
}

static void* grExternalNativePointer(HSD_Archive* archive, u32 word, u32 size)
{
    void* p = word == 0 ? NULL : DP(void, word);
    return grExternalStageArchiveRangeValid(archive, p, size) ? p : NULL;
}

static const char* grExternalNativeString(HSD_Archive* archive, u32 word)
{
    const char* p = grExternalNativePointer(archive, word, 1);
    return grExternalStageArchiveStringValid(archive, p) ? p : NULL;
}

static const GrExternalNativeFamily* grExternalNativeFamilyForInit(u32 init)
{
    u32 i;
    for (i = 0; i < ARRAY_SIZE(grExternalNativeFamilies); i++) {
        if (grExternalNativeFamilies[i].lifecycle[0] == init)
            return &grExternalNativeFamilies[i];
    }
    return NULL;
}

/* Separate typed lookups prevent a valid address with the wrong signature
 * from being installed into another callback field. No integer is called. */
static bool grExternalNativeMapEvent(u32 address, HSD_GObjEvent* out)
{
    u32 f, r;
    *out = NULL;
    if (address == 0) return true;
    for (f = 0; f < ARRAY_SIZE(grExternalNativeFamilies); f++) {
        const GrExternalNativeFamily* family = &grExternalNativeFamilies[f];
        for (r = 0; r < family->rows; r++) {
            StageCallbacks* cb = &family->native->callbacks[r];
            if (family->maps[r][0] == address) { *out = cb->on_init; return true; }
            if (family->maps[r][2] == address) { *out = cb->gobj_proc; return true; }
            if (family->maps[r][3] == address) { *out = cb->callback3; return true; }
        }
    }
    return false;
}

static bool grExternalNativeMapPredicate(u32 address, HSD_GObjPredicate* out)
{
    u32 f, r;
    *out = NULL;
    if (address == 0) return true;
    for (f = 0; f < ARRAY_SIZE(grExternalNativeFamilies); f++) {
        const GrExternalNativeFamily* family = &grExternalNativeFamilies[f];
        for (r = 0; r < family->rows; r++) {
            if (family->maps[r][1] == address) {
                *out = family->native->callbacks[r].callback1;
                return true;
            }
        }
    }
    return false;
}

static bool grExternalNativeLifeEvent(u32 address, Event* out)
{
    u32 f;
    *out = NULL;
    if (address == 0) return true;
    for (f = 0; f < ARRAY_SIZE(grExternalNativeFamilies); f++) {
        const GrExternalNativeFamily* family = &grExternalNativeFamilies[f];
        if (family->lifecycle[0] == address) { *out = family->native->on_init; return true; }
        if (family->lifecycle[2] == address) { *out = family->native->on_load; return true; }
        if (family->lifecycle[3] == address) { *out = family->native->on_start; return true; }
    }
    return false;
}

#define GR_NATIVE_TYPED_LIFE(name, type, index, member)                     \
static bool name(u32 address, type* out)                                  \
{                                                                        \
    u32 f;                                                               \
    *out = NULL;                                                         \
    if (address == 0) return true;                                        \
    for (f = 0; f < ARRAY_SIZE(grExternalNativeFamilies); f++) {           \
        const GrExternalNativeFamily* family = &grExternalNativeFamilies[f]; \
        if (family->lifecycle[index] == address) {                        \
            *out = family->native->member; return true;                   \
        }                                                                \
    }                                                                    \
    return false;                                                        \
}
typedef void (*GrExternalNativeDemoCallback)(s32);
GR_NATIVE_TYPED_LIFE(grExternalNativeLifeDemo, GrExternalNativeDemoCallback, 1, on_demo_init)
GR_NATIVE_TYPED_LIFE(grExternalNativeLifePredicate, Predicate, 4, callback4)
GR_NATIVE_TYPED_LIFE(grExternalNativeLifeTouch, GrTouchLineCallback, 5, on_touch_line)
GR_NATIVE_TYPED_LIFE(grExternalNativeLifeShadow, GrCheckShadowRenderCallback, 6, on_check_shadow_render)
#undef GR_NATIVE_TYPED_LIFE

static bool grExternalNativeCallbackKnown(const void* callback)
{
    u32 f, r;
    if (callback == NULL) return true;
    for (f = 0; f < ARRAY_SIZE(grExternalNativeFamilies); f++) {
        const GrExternalNativeFamily* family = &grExternalNativeFamilies[f];
        const StageData* data = family->native;
        if (callback == (void*) data->on_init || callback == (void*) data->on_demo_init ||
            callback == (void*) data->on_load || callback == (void*) data->on_start ||
            callback == (void*) data->callback4 || callback == (void*) data->on_touch_line ||
            callback == (void*) data->on_check_shadow_render) return true;
        for (r = 0; r < family->rows; r++) {
            const StageCallbacks* cb = &data->callbacks[r];
            if (callback == (void*) cb->on_init || callback == (void*) cb->callback1 ||
                callback == (void*) cb->gobj_proc || callback == (void*) cb->callback3) return true;
        }
    }
    return false;
}

static bool grExternalNativeDecodeMap(const u32 words[5], StageCallbacks* out)
{
    if (!grExternalNativeMapEvent(words[0], &out->on_init) ||
        !grExternalNativeMapPredicate(words[1], &out->callback1) ||
        !grExternalNativeMapEvent(words[2], &out->gobj_proc) ||
        !grExternalNativeMapEvent(words[3], &out->callback3)) return false;
    out->x10.flags = words[4];
    return true;
}

static bool grExternalNativeDecodeLife(const u8* descriptor, StageData* out)
{
    return grExternalNativeLifeEvent(grExternalNativeWord(descriptor, 0x0C), &out->on_init) &&
        grExternalNativeLifeDemo(grExternalNativeWord(descriptor, 0x10), &out->on_demo_init) &&
        grExternalNativeLifeEvent(grExternalNativeWord(descriptor, 0x14), &out->on_load) &&
        grExternalNativeLifeEvent(grExternalNativeWord(descriptor, 0x18), &out->on_start) &&
        grExternalNativeLifePredicate(grExternalNativeWord(descriptor, 0x1C), &out->callback4) &&
        grExternalNativeLifeTouch(grExternalNativeWord(descriptor, 0x20), &out->on_touch_line) &&
        grExternalNativeLifeShadow(grExternalNativeWord(descriptor, 0x24), &out->on_check_shadow_render);
}

static bool grExternalNativeSupportTables(HSD_Archive* archive, const u8* mex,
                                         s32 stages, s32 music_count, s32 host)
{
    const u8* table;
    const u8* values;
    s32 i, count;
    u32 word = grExternalNativeWord(mex, 0x28);
    if (word != 0) {
        table = grExternalNativePointer(archive, word, 0x18);
        if (table == NULL) return false;
        word = grExternalNativeWord(table, 4);
        if (word != 0) {
            values = grExternalNativePointer(archive, word, (u32) stages * 3);
            if (values == NULL) return false;
            memcpy(&grExternalStageSounds[host], values + grExternalStageMexInternalStageId * 3, 3);
        }
        word = grExternalNativeWord(table, 0x14);
        if (word != 0) {
            values = grExternalNativePointer(archive, word, (u32) stages * 8);
            if (values == NULL) return false;
            values += grExternalStageMexInternalStageId * 8;
            count = (s32) grExternalNativeWord(values, 0);
            if (count < 0 || count > GR_EXTERNAL_MEX_PLAYLIST_ENTRY_MAX) return false;
            if (count > 0) {
                values = grExternalNativePointer(archive, grExternalNativeWord(values, 4), (u32) count * 4);
                if (values == NULL) return false;
                for (i = 0; i < count; i++) {
                    grExternalNativePlaylistEntries[i].bgm = grExternalNativeHalf(values, i * 4);
                    grExternalNativePlaylistEntries[i].chance = grExternalNativeHalf(values, i * 4 + 2);
                }
                grExternalNativePlaylist.count = count;
                grExternalNativePlaylist.entries = grExternalNativePlaylistEntries;
                grExternalStageMexPlaylist = &grExternalNativePlaylist;
                grExternalStagePlaylists[host] = grExternalNativePlaylist;
            }
        }
    }
    word = grExternalNativeWord(mex, 0x14);
    if (word != 0 && music_count > 0) {
        table = grExternalNativePointer(archive, word, 0x10);
        if (table == NULL) return false;
        values = grExternalNativePointer(archive, grExternalNativeWord(table, 0), (u32) music_count * 4);
        if (values == NULL) return false;
        for (i = 0; i < music_count; i++) {
            word = grExternalNativeWord(values, i * 4);
            grExternalNativeMusicFilenames[i] = (char*) grExternalNativeString(archive, word);
            if (word != 0 && grExternalNativeMusicFilenames[i] == NULL) return false;
        }
        grExternalStageMexMusicFilenames = grExternalNativeMusicFilenames;
        grExternalStageMexMusicFilenameCount = music_count;
    }
    return true;
}

static bool grExternalNativeConfigureMex(StageData* host)
{
    HSD_Archive* archive;
    const u8 *mex, *metadata, *descriptors, *descriptor, *maps, *joints;
    const char* filename;
    const GrExternalNativeFamily* family;
    s32 stages, music_count, callback_count, runtime_count, moving_count, i, j;
    u8 family_id;
    u32 word;

    if (!grExternalStageMexPathValid(grExternalStageMexSourceStageFilename)) {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_STAGE_FILENAME_MISSING, "MxDt source filename invalid");
        return false;
    }
    archive = grExternalStageLoadMexCompanion();
    if (archive == NULL) return false;
    mex = HSD_ArchiveGetPublicAddress(archive, "mexData");
    if (!grExternalStageArchiveRangeValid(archive, mex, 0x30)) goto invalid;
    metadata = grExternalNativePointer(archive, grExternalNativeWord(mex, 0), 0x28);
    if (metadata == NULL || metadata[0] != 1) goto invalid;
    stages = (s32) grExternalNativeWord(metadata, 0x10);
    music_count = (s32) grExternalNativeWord(metadata, 0x20);
    if (stages <= 0 || stages > 4096 || music_count < 0 || music_count > 4096 ||
        grExternalStageMexInternalStageId >= stages) goto invalid;
    descriptors = grExternalNativePointer(archive, grExternalNativeWord(mex, 0x2C), (u32) stages * 4);
    if (descriptors == NULL) goto invalid;
    descriptor = grExternalNativePointer(archive,
        grExternalNativeWord(descriptors, grExternalStageMexInternalStageId * 4), 0x34);
    if (descriptor == NULL || grExternalNativeWord(descriptor, 0) != grExternalStageMexInternalStageId) goto invalid;
    filename = grExternalNativeString(archive, grExternalNativeWord(descriptor, 8));
    if (filename == NULL || !grExternalStageMexStageFilenameMatches(filename, grExternalStageMexSourceStageFilename)) {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_STAGE_FILENAME_MISMATCH, "MxDt source filename mismatch");
        return false;
    }
    family = grExternalNativeFamilyForInit(grExternalNativeWord(descriptor, 0xC));
    callback_count = grExternalStageMexCallbackFamily(grExternalNativeWord(descriptor, 0xC), &family_id);
    if (family == NULL || callback_count <= 0 || callback_count > family->rows) goto unmapped;
    memset(&grExternalStageRuntimeData, 0, sizeof(grExternalStageRuntimeData));
    memset(grExternalStageRuntimeMexMapCallbackData, 0, sizeof(grExternalStageRuntimeMexMapCallbackData));
    if (!grExternalNativeDecodeLife(descriptor, &grExternalStageRuntimeData)) goto unmapped;
    word = grExternalNativeWord(descriptor, 4);
    maps = grExternalNativePointer(archive, word, (u32) callback_count * 20);
    if (maps == NULL && word != family->table_address) goto unmapped;
    for (i = 0; i < callback_count; i++) {
        u32 words[5];
        for (j = 0; j < 5; j++) words[j] = maps != NULL ? grExternalNativeWord(maps, i * 20 + j * 4) : family->maps[i][j];
        if (!grExternalNativeDecodeMap(words, &grExternalStageRuntimeMexMapCallbackData[i])) goto unmapped;
    }
    runtime_count = callback_count;
    if (family_id == GR_EXTERNAL_MEX_CALLBACK_FAMILY_OLDPUPUPU) {
        memcpy(&grExternalStageRuntimeMexMapCallbackData[runtime_count], grExternalStageOldPupupuActorCallbacks,
               sizeof(grExternalStageOldPupupuActorCallbacks));
        runtime_count += ARRAY_SIZE(grExternalStageOldPupupuActorCallbacks);
    }
    moving_count = (s32) grExternalNativeWord(descriptor, 0x30);
    if (moving_count < 0 || moving_count > GR_EXTERNAL_MEX_MOVING_COLLISION_MAX) goto invalid;
    joints = NULL;
    if (moving_count > 0) {
        joints = grExternalNativePointer(archive, grExternalNativeWord(descriptor, 0x2C), (u32) moving_count * 6);
        if (joints == NULL) goto invalid;
        for (i = 0; i < moving_count; i++) {
            s16 map = (s16) grExternalNativeHalf(joints, i * 6 + 2);
            if (map < 0 || map >= callback_count) goto invalid;
        }
    }
    grExternalStageRuntimeData.grkind = host->grkind;
    grExternalStageRuntimeData.data1 = host->data1;
    grExternalStageRuntimeData.callbacks = grExternalStageRuntimeMexMapCallbackData;
    grExternalStageRuntimeData.flags2 = grExternalNativeWord(descriptor, 0x28);
    grExternalStageRuntimeData.joints = (GrJoint*) joints;
    grExternalStageRuntimeData.joint_count = (size_t) moving_count;
    if (!grExternalStageGuardNativeMapProcs(grExternalStageRuntimeData.callbacks, runtime_count, NULL) ||
        !grExternalStageLifecycleCallbackTargetsValid(NULL, &grExternalStageRuntimeData)) goto unmapped;
    if (!grExternalNativeSupportTables(archive, mex, stages, music_count, host->grkind)) goto invalid;
    grExternalStageRuntimeMexData = (u32) (uintptr_t) mex;
    grExternalStageRuntimeMexDescriptor = (u32) (uintptr_t) descriptor;
    grExternalStageRuntimeMexCallbackFamily = family_id;
    grExternalStageRuntimeMexMapCallbacks = word;
    grExternalStageRuntimeMexMapCallbackCount = callback_count;
    grExternalStageRuntimeMexMapCallbackMode = maps != NULL ? GR_EXTERNAL_MEX_MAP_CALLBACK_MODE_ARCHIVE : GR_EXTERNAL_MEX_MAP_CALLBACK_MODE_DIRECT_REMAP;
    grExternalStageRuntimeMexResolvedMapCallbacks = (u32) (uintptr_t) grExternalStageRuntimeData.callbacks;
    grExternalStageRuntimeMexMovingCollision = (u32) (uintptr_t) joints;
    grExternalStageRuntimeMexMovingCollisionCount = moving_count;
    grExternalStageRuntimeMexRemappedCallbackCount = callback_count * 4 + 7;
    return true;
unmapped:
    grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_CALLBACK_UNMAPPED, "MxDt callback is not a known native function with the required signature");
    return false;
invalid:
    grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MEX_DESCRIPTOR_INVALID, "MxDt BE32 descriptor or support table is malformed");
    return false;
}

static StageData* grExternalNativeConfigureArchive(HSD_Archive* archive,
    StageData* host, char* original_data_path)
{
    UnkStageDat* map_head;
    if (grExternalStagePendingKind != GR_EXTERNAL_STAGE_MEX_DESCRIPTOR &&
        !grAkNativeKindSupported(grExternalStagePendingKind)) {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_GR_FUNCTION_INVALID, "This console stage runtime needs a native adapter");
        return NULL;
    }
    if (archive == NULL || host == NULL || host->grkind != grExternalStageExpectedHostStageId ||
        host->grkind < 0 || host->grkind >= GR_EXTERNAL_MAX_STAGE_ID) {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_HOST_STAGE_MISMATCH, "Native stage host/archive mismatch");
        return NULL;
    }
    map_head = HSD_ArchiveGetPublicAddress(archive, "map_head");
    if (!grExternalStageArchiveRangeValid(archive, map_head, sizeof(*map_head)) ||
        map_head->unkC <= 0 || map_head->unkC > GR_EXTERNAL_STAGE_MAP_CALLBACK_GUARD_MAX ||
        grExternalNativePointer(archive, map_head->unk8, map_head->unkC * sizeof(struct UnkStageDat_x8_t)) == NULL) {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_MAP_HEAD_INVALID, "Native stage map roots malformed");
        return NULL;
    }
    if (stage_info.param == NULL) {
        grExternalStageSetFailure(GR_EXTERNAL_FAILURE_STAGE_PARAM_MISSING, "Native stage params missing");
        return NULL;
    }
    grExternalStageRuntimeArchive = (u32) (uintptr_t) archive;
    grExternalStageRuntimeHostData = (u32) (uintptr_t) host;
    grExternalStageRuntimeHostStageId = host->grkind;
    grExternalStageNativeMapHead = map_head;
    grExternalStageRuntimeMapHead = (u32) (uintptr_t) map_head;
    grExternalStageRuntimeConfiguredMapCount = map_head->unkC;
    grExternalStageRuntimeLoadStatus = GR_EXTERNAL_RUNTIME_ARCHIVE_VALIDATED;
    if (grExternalStagePendingKind == GR_EXTERNAL_STAGE_MEX_DESCRIPTOR) {
        if (!grExternalNativeConfigureMex(host)) return NULL;
    } else {
        /* grAkNativeConfigure verifies the immutable embedded module and
         * returns only statically compiled, typed callbacks. Do not run the
         * descriptor retail-address allowlist against these native functions. */
        if (!grAkNativeConfigure(grExternalStagePendingKind, archive, host,
                                  &grExternalStageRuntimeData) ||
            grExternalStageRuntimeData.callbacks == NULL) {
            grExternalStageSetFailure(GR_EXTERNAL_FAILURE_GR_FUNCTION_INVALID,
                                       "Akaneia native module identity/adapter mismatch");
            return NULL;
        }
        s32 callback_count = grAkNativeMapCallbackCount(grExternalStagePendingKind);
        if (callback_count <= 0 || callback_count > GR_EXTERNAL_STAGE_MAP_CALLBACK_GUARD_MAX) {
            grExternalStageSetFailure(GR_EXTERNAL_FAILURE_GR_FUNCTION_INVALID,
                                       "Akaneia native callback count invalid");
            return NULL;
        }
        memset(grExternalStageRuntimeMapCallbackData, 0, sizeof(grExternalStageRuntimeMapCallbackData));
        memcpy(grExternalStageRuntimeMapCallbackData,
               grExternalStageRuntimeData.callbacks,
               callback_count * sizeof(StageCallbacks));
        grExternalStageRuntimeData.callbacks = grExternalStageRuntimeMapCallbackData;
        if (!grExternalStageInstallNativeMapGuards(
                grExternalStageRuntimeData.callbacks, callback_count)) return NULL;
    }
    grExternalStageOriginalHostData = *host;
    grExternalStageOriginalHostData.data1 = original_data_path;
    *host = grExternalStageRuntimeData;
    grExternalStageModifiedHostData = host;
    grExternalStageActiveKind = grExternalStagePendingKind;
    grExternalStageRuntimeDataValid = true;
    grExternalStageRuntimeLoadStatus = GR_EXTERNAL_RUNTIME_CONFIGURED;
    return host;
}
