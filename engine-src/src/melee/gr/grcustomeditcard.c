#include <melee/gr/grcustomeditcard.h>
#include "grcustomplatform.h"

#if MELEE_STAGE_BUILDER_MOD

#include <melee/gr/grcustomshaperender.h>

#include <dolphin/card.h>
#if !defined(TARGET_PC)
#include <dolphin/card/CARDStat.h>
#endif
#include <dolphin/os/OSAlloc.h>
#include <string.h>
#include <sysdolphin/baselib/initialize.h>

#if defined(TARGET_PC)
#include "grcustomeditnative.inc"
#endif

#define GR_CUSTOM_EDIT_CARD_NO_BANK 0xFFU

typedef enum GrCustomEditCardState {
    GR_CUSTOM_EDIT_CARD_STATE_IDLE = 0,
    GR_CUSTOM_EDIT_CARD_STATE_PROBE = 1,
    GR_CUSTOM_EDIT_CARD_STATE_MOUNT_START = 2,
    GR_CUSTOM_EDIT_CARD_STATE_MOUNT_WAIT = 3,
    GR_CUSTOM_EDIT_CARD_STATE_OPEN = 4,
    GR_CUSTOM_EDIT_CARD_STATE_CREATE_START = 5,
    GR_CUSTOM_EDIT_CARD_STATE_CREATE_WAIT = 6,
    GR_CUSTOM_EDIT_CARD_STATE_READ_START = 7,
    GR_CUSTOM_EDIT_CARD_STATE_READ_WAIT = 8,
    GR_CUSTOM_EDIT_CARD_STATE_DECIDE = 9,
    GR_CUSTOM_EDIT_CARD_STATE_WRITE_START = 10,
    GR_CUSTOM_EDIT_CARD_STATE_WRITE_WAIT = 11,
    GR_CUSTOM_EDIT_CARD_STATE_DELETE_FILE_START = 12,
    GR_CUSTOM_EDIT_CARD_STATE_DELETE_FILE_WAIT = 13,
    GR_CUSTOM_EDIT_CARD_STATE_CANCEL_IO_WAIT = 14,
    GR_CUSTOM_EDIT_CARD_STATE_CLEANUP = 15,
    GR_CUSTOM_EDIT_CARD_STATE_DONE = 16,
    GR_CUSTOM_EDIT_CARD_STATE_ERROR = 17,
} GrCustomEditCardState;

typedef struct GrCustomEditCardContext {
    GrCustomEditCardState state;
    GrCustomEditCardOperation operation;
    GrCustomEditCardResult result;
    GrCustomEditFormatResult format_result;
    s32 raw_card_result;
    s32 channel;
    s32 memory_size;
    s32 sector_size;
    u32 bank_size;
    u32 file_size;
    u32 watchdog_pump_count;
    GrCustomEditCardState watchdog_state;
    u32 active_generation;
    u32 candidate_generation;
    u32 write_generation;
    u8 active_bank;
    u8 candidate_bank;
    u8 write_bank;
    u8 scan_bank;
    bool has_loaded;
    bool file_open;
    bool mount_active;
    bool created_file;
    bool candidate_valid;
    bool candidate_matches_loaded;
    bool legacy_format_seen;
    volatile bool async_done;
    volatile s32 async_result;
    CARDFileInfo file_info;
} GrCustomEditCardContext;

typedef struct GrCustomEditCardWorkspace {
    GrCustomEditStore store;
    GrCustomEditStore pending_store;
    GrCustomEditStore scan_store;
} GrCustomEditCardWorkspace;

static GrCustomEditCardContext grCustomEditCardContext = { 0 };
static GrCustomEditCardWorkspace* grCustomEditCardWorkspace;
static OSHeapHandle grCustomEditCardHeap = -1;
static u8* grCustomEditCardWorkArea;
static u8* grCustomEditCardIoBuffer;
static bool grCustomEditCardShutdownRequested;
static bool grCustomEditCardContextInitialized;

volatile u8 grCustomEditCardTelemetryState = 0;
volatile u8 grCustomEditCardTelemetryOperation = 0;
volatile u8 grCustomEditCardTelemetryAsyncDone = 0;
volatile u8 grCustomEditCardTelemetryMountActive = 0;
volatile u8 grCustomEditCardTelemetryShutdownRequested = 0;
volatile s32 grCustomEditCardTelemetryAsyncResult = CARD_RESULT_READY;
volatile s32 grCustomEditCardTelemetryRawResult = CARD_RESULT_READY;
volatile u32 grCustomEditCardTelemetryWatchdogPumpCount = 0;

static void grCustomEditCardResetContext(void)
{
    memset(&grCustomEditCardContext, 0, sizeof(grCustomEditCardContext));
    grCustomEditCardContext.state = GR_CUSTOM_EDIT_CARD_STATE_IDLE;
    grCustomEditCardContext.result = GR_CUSTOM_EDIT_CARD_OK;
    grCustomEditCardContext.active_bank = GR_CUSTOM_EDIT_CARD_NO_BANK;
    grCustomEditCardContext.candidate_bank = GR_CUSTOM_EDIT_CARD_NO_BANK;
    grCustomEditCardContext.write_bank = GR_CUSTOM_EDIT_CARD_NO_BANK;
    grCustomEditCardContext.raw_card_result = CARD_RESULT_READY;
    grCustomEditCardContext.channel = -1;
    grCustomEditCardContextInitialized = true;
}

static void grCustomEditCardEnsureContextInitialized(void)
{
    if (!grCustomEditCardContextInitialized) {
        grCustomEditCardResetContext();
    }
}

static void grCustomEditCardPublishTelemetry(void)
{
    grCustomEditCardTelemetryState = grCustomEditCardContext.state;
    grCustomEditCardTelemetryOperation = grCustomEditCardContext.operation;
    grCustomEditCardTelemetryAsyncDone =
        grCustomEditCardContext.async_done ? 1 : 0;
    grCustomEditCardTelemetryMountActive =
        grCustomEditCardContext.mount_active ? 1 : 0;
    grCustomEditCardTelemetryShutdownRequested =
        grCustomEditCardShutdownRequested ? 1 : 0;
    grCustomEditCardTelemetryAsyncResult =
        grCustomEditCardContext.async_result;
    grCustomEditCardTelemetryRawResult =
        grCustomEditCardContext.raw_card_result;
    grCustomEditCardTelemetryWatchdogPumpCount =
        grCustomEditCardContext.watchdog_pump_count;
}

static void* grCustomEditCardAlloc(u32 size)
{
    void* ptr = OSAllocFromHeap(grCustomEditCardHeap, size);

    if (ptr == NULL) {
        /* BeginOperation and Pump allocate only during update, never from a
         * CARD callback or draw. Fence and yield optional render caches before
         * retrying essential card storage; live edits/card buffers stay owned. */
        grCustomShapeRenderInvalidate();
        ptr = OSAllocFromHeap(grCustomEditCardHeap, size);
    }
    return ptr;
}

static void grCustomEditCardFree(void** ptr)
{
    if (*ptr != NULL) {
        OSFreeToHeap(grCustomEditCardHeap, *ptr);
        *ptr = NULL;
    }
}

static bool grCustomEditCardEnsureWorkspace(void)
{
    if (grCustomEditCardWorkspace != NULL) {
        return true;
    }
    grCustomEditCardHeap = HSD_GetHeap();
    grCustomEditCardWorkspace =
        grCustomEditCardAlloc(sizeof(*grCustomEditCardWorkspace));
    if (grCustomEditCardWorkspace == NULL) {
        grCustomEditCardContext.result = GR_CUSTOM_EDIT_CARD_NO_MEMORY;
        return false;
    }
    memset(grCustomEditCardWorkspace, 0,
           sizeof(*grCustomEditCardWorkspace));
    return true;
}

static void grCustomEditCardFreeTransientBuffers(void)
{
    grCustomEditCardFree((void**) &grCustomEditCardIoBuffer);
    grCustomEditCardFree((void**) &grCustomEditCardWorkArea);
}

static void grCustomEditCardAsyncCallback(s32 channel, s32 result)
{
    if (channel == grCustomEditCardContext.channel) {
        grCustomEditCardContext.async_result = result;
        grCustomEditCardContext.async_done = true;
        grCustomEditCardPublishTelemetry();
    }
}

static void grCustomEditCardWriteCallback(s32 channel, s32 result)
{
    grCustomEditCardAsyncCallback((s32) channel, (s32) result);
}

static bool grCustomEditCardStateIsBusy(GrCustomEditCardState state)
{
    return state != GR_CUSTOM_EDIT_CARD_STATE_IDLE &&
           state != GR_CUSTOM_EDIT_CARD_STATE_DONE &&
           state != GR_CUSTOM_EDIT_CARD_STATE_ERROR;
}

static bool grCustomEditCardAsyncOwnsState(void)
{
    switch (grCustomEditCardContext.state) {
    case GR_CUSTOM_EDIT_CARD_STATE_MOUNT_WAIT:
    case GR_CUSTOM_EDIT_CARD_STATE_CREATE_WAIT:
    case GR_CUSTOM_EDIT_CARD_STATE_READ_WAIT:
    case GR_CUSTOM_EDIT_CARD_STATE_WRITE_WAIT:
    case GR_CUSTOM_EDIT_CARD_STATE_DELETE_FILE_WAIT:
    case GR_CUSTOM_EDIT_CARD_STATE_CANCEL_IO_WAIT:
        return !grCustomEditCardContext.async_done;
    default:
        return false;
    }
}

static bool grCustomEditCardOwnsChannelActivity(void)
{
    return grCustomEditCardContext.mount_active ||
           grCustomEditCardContext.file_open ||
           grCustomEditCardAsyncOwnsState();
}

static void grCustomEditCardBeginAsync(void)
{
    grCustomEditCardContext.async_done = false;
    grCustomEditCardContext.async_result = CARD_RESULT_BUSY;
}

static void grCustomEditCardFinish(GrCustomEditCardResult result)
{
    grCustomEditCardContext.result = result;
    grCustomEditCardContext.state = GR_CUSTOM_EDIT_CARD_STATE_CLEANUP;
}

static bool grCustomEditCardWatchdogExpired(void)
{
    GrCustomEditCardState timed_out_state;

    if (grCustomEditCardContext.watchdog_state !=
        grCustomEditCardContext.state)
    {
        grCustomEditCardContext.watchdog_state = grCustomEditCardContext.state;
        grCustomEditCardContext.watchdog_pump_count = 0;
    }
    if (!grCustomEditCardStateIsBusy(grCustomEditCardContext.state) ||
        grCustomEditCardContext.state == GR_CUSTOM_EDIT_CARD_STATE_CLEANUP)
    {
        return false;
    }
    grCustomEditCardContext.watchdog_pump_count++;
    if (grCustomEditCardContext.watchdog_pump_count <
        GR_CUSTOM_EDIT_CARD_WATCHDOG_PUMP_LIMIT)
    {
        return false;
    }
    timed_out_state = grCustomEditCardContext.state;
    grCustomEditCardContext.raw_card_result = CARD_RESULT_BUSY;
    if (timed_out_state == GR_CUSTOM_EDIT_CARD_STATE_CANCEL_IO_WAIT) {
        grCustomEditCardContext.raw_card_result =
            CARDGetResultCode(grCustomEditCardContext.channel);
        if (grCustomEditCardContext.raw_card_result != CARD_RESULT_BUSY) {
            grCustomEditCardContext.async_result =
                grCustomEditCardContext.raw_card_result;
            grCustomEditCardContext.async_done = true;
            grCustomEditCardFinish(GR_CUSTOM_EDIT_CARD_TIMEOUT);
        } else {
            CARDCancel(&grCustomEditCardContext.file_info);
            grCustomEditCardContext.watchdog_pump_count = 0;
        }
        grCustomEditCardPublishTelemetry();
        return true;
    }
    if (timed_out_state == GR_CUSTOM_EDIT_CARD_STATE_READ_WAIT ||
        timed_out_state == GR_CUSTOM_EDIT_CARD_STATE_WRITE_WAIT)
    {
        grCustomEditCardContext.raw_card_result =
            CARDCancel(&grCustomEditCardContext.file_info);
    }
    if (grCustomEditCardAsyncOwnsState()) {
        grCustomEditCardContext.result = GR_CUSTOM_EDIT_CARD_TIMEOUT;
        grCustomEditCardContext.state =
            GR_CUSTOM_EDIT_CARD_STATE_CANCEL_IO_WAIT;
        grCustomEditCardPublishTelemetry();
        return true;
    }
    grCustomEditCardFinish(GR_CUSTOM_EDIT_CARD_TIMEOUT);
    grCustomEditCardPublishTelemetry();
    return true;
}

static bool grCustomEditCardAllocateTransientBuffers(void)
{
    grCustomEditCardFreeTransientBuffers();
    grCustomEditCardWorkArea = grCustomEditCardAlloc(CARD_WORKAREA_SIZE);
    grCustomEditCardIoBuffer =
        grCustomEditCardAlloc(grCustomEditCardContext.bank_size);
    if (grCustomEditCardWorkArea == NULL ||
        grCustomEditCardIoBuffer == NULL)
    {
        grCustomEditCardFreeTransientBuffers();
        grCustomEditCardFinish(GR_CUSTOM_EDIT_CARD_NO_MEMORY);
        return false;
    }
    return true;
}

static void grCustomEditCardFailIo(s32 result)
{
    grCustomEditCardContext.raw_card_result = result;
    grCustomEditCardFinish(GR_CUSTOM_EDIT_CARD_IO_ERROR);
}

static void grCustomEditCardResetScan(void)
{
    grCustomEditCardContext.scan_bank = 0;
    grCustomEditCardContext.candidate_bank = GR_CUSTOM_EDIT_CARD_NO_BANK;
    grCustomEditCardContext.candidate_generation = 0;
    grCustomEditCardContext.candidate_valid = false;
    grCustomEditCardContext.candidate_matches_loaded = false;
    grCustomEditCardContext.format_result = GR_CUSTOM_EDIT_FORMAT_OK;
    if (grCustomEditCardWorkspace != NULL) {
        memset(&grCustomEditCardWorkspace->scan_store, 0,
               sizeof(grCustomEditCardWorkspace->scan_store));
    }
}

static bool grCustomEditCardBeginOperation(s32 channel,
                                           GrCustomEditCardOperation operation)
{
    grCustomEditCardEnsureContextInitialized();
    if (grCustomEditCardShutdownRequested || channel < 0 || channel > 1 ||
        grCustomEditCardStateIsBusy(grCustomEditCardContext.state))
    {
        grCustomEditCardContext.result =
            !grCustomEditCardShutdownRequested && (channel < 0 || channel > 1)
                ? GR_CUSTOM_EDIT_CARD_INVALID_ARGUMENT
                : GR_CUSTOM_EDIT_CARD_BUSY;
        return false;
    }
    if (!grCustomEditCardEnsureWorkspace()) {
        return false;
    }

    grCustomEditCardContext.operation = operation;
    grCustomEditCardContext.result = GR_CUSTOM_EDIT_CARD_BUSY;
    grCustomEditCardContext.format_result = GR_CUSTOM_EDIT_FORMAT_OK;
    grCustomEditCardContext.raw_card_result = CARD_RESULT_READY;
    grCustomEditCardContext.channel = channel;
    grCustomEditCardContext.memory_size = 0;
    grCustomEditCardContext.sector_size = 0;
    grCustomEditCardContext.bank_size = 0;
    grCustomEditCardContext.file_size = 0;
    grCustomEditCardContext.watchdog_pump_count = 0;
    grCustomEditCardContext.watchdog_state = GR_CUSTOM_EDIT_CARD_STATE_PROBE;
    grCustomEditCardContext.file_open = false;
    grCustomEditCardContext.mount_active = false;
    grCustomEditCardContext.created_file = false;
    grCustomEditCardResetScan();
    grCustomEditCardContext.state = GR_CUSTOM_EDIT_CARD_STATE_PROBE;
    grCustomEditCardPublishTelemetry();
    return true;
}

bool grCustomEditCardShutdown(void)
{
    s32 channel;
    s32 cancel_result;
    s32 result;

    grCustomEditCardEnsureContextInitialized();
    channel = grCustomEditCardContext.channel;
    grCustomEditCardShutdownRequested = true;
    grCustomEditCardPublishTelemetry();
    if ((grCustomEditCardContext.state ==
             GR_CUSTOM_EDIT_CARD_STATE_READ_WAIT ||
         grCustomEditCardContext.state ==
             GR_CUSTOM_EDIT_CARD_STATE_WRITE_WAIT) &&
        !grCustomEditCardContext.async_done)
    {
        cancel_result = CARDCancel(&grCustomEditCardContext.file_info);
        grCustomEditCardContext.raw_card_result = cancel_result;
        if (cancel_result == CARD_RESULT_CANCELED) {
            grCustomEditCardContext.result =
                GR_CUSTOM_EDIT_CARD_TIMEOUT;
            grCustomEditCardContext.state =
                GR_CUSTOM_EDIT_CARD_STATE_CANCEL_IO_WAIT;
        } else if (cancel_result != CARD_RESULT_BUSY) {
            grCustomEditCardContext.async_result = cancel_result;
            grCustomEditCardContext.async_done = true;
        }
    }
    if (grCustomEditCardContext.state ==
            GR_CUSTOM_EDIT_CARD_STATE_CANCEL_IO_WAIT &&
        !grCustomEditCardContext.async_done)
    {
        /* Cancellation may release the channel without calling back. Keep
         * ownership until CARD confirms that the transfer has stopped. */
        result = CARDGetResultCode(channel);
        if (result != CARD_RESULT_BUSY) {
            grCustomEditCardContext.async_result = result;
            grCustomEditCardContext.async_done = true;
        }
    }
    if (grCustomEditCardAsyncOwnsState()) {
        return false;
    }
    if (grCustomEditCardContext.state ==
            GR_CUSTOM_EDIT_CARD_STATE_CREATE_WAIT &&
        grCustomEditCardContext.async_result >= 0)
    {
        grCustomEditCardContext.file_open = true;
    }

    if (grCustomEditCardOwnsChannelActivity() && channel >= 0 && channel < 2 &&
        CARDGetResultCode(channel) == CARD_RESULT_BUSY)
    {
        return false;
    }
    if (grCustomEditCardContext.file_open) {
        result = CARDClose(&grCustomEditCardContext.file_info);
        if (result == CARD_RESULT_BUSY) {
            return false;
        }
        grCustomEditCardContext.file_open = false;
    }
    if (grCustomEditCardContext.mount_active) {
        result = CARDUnmount(channel);
        if (result == CARD_RESULT_BUSY) {
            return false;
        }
        grCustomEditCardContext.mount_active = false;
    }
    grCustomEditCardContext.channel = -1;
    grCustomEditCardFreeTransientBuffers();
    grCustomEditCardFree((void**) &grCustomEditCardWorkspace);
    grCustomEditCardHeap = -1;
    grCustomEditCardResetContext();
    grCustomEditCardShutdownRequested = false;
    grCustomEditCardPublishTelemetry();
    return true;
}

void grCustomEditCardServiceShutdown(void)
{
    if (grCustomEditCardShutdownRequested) {
        grCustomEditCardShutdown();
    }
}

bool grCustomEditCardInit(void)
{
    return grCustomEditCardShutdown();
}

bool grCustomEditCardBeginLoad(s32 channel)
{
    if (!grCustomEditCardBeginOperation(
            channel, GR_CUSTOM_EDIT_CARD_OPERATION_LOAD))
    {
        return false;
    }
    memset(grCustomEditCardWorkspace, 0, sizeof(*grCustomEditCardWorkspace));
    grCustomEditCardContext.has_loaded = false;
    return true;
}

static bool grCustomEditCardRejectFormat(GrCustomEditFormatResult result)
{
    grCustomEditCardContext.format_result = result;
    grCustomEditCardContext.result =
        result == GR_CUSTOM_EDIT_FORMAT_TOO_MANY_RECORDS ||
                result == GR_CUSTOM_EDIT_FORMAT_TOO_MANY_STAGES ||
                result == GR_CUSTOM_EDIT_FORMAT_TOO_MANY_STAGE_RECORDS ||
                result == GR_CUSTOM_EDIT_FORMAT_TOO_MANY_FAVORITES ||
                result == GR_CUSTOM_EDIT_FORMAT_TOO_MANY_CATALOG_ENTRIES ||
                result == GR_CUSTOM_EDIT_FORMAT_TOO_MANY_MUSIC_ENTRIES ||
                result == GR_CUSTOM_EDIT_FORMAT_TOO_MANY_RANDOM_ENTRIES ||
                result == GR_CUSTOM_EDIT_FORMAT_TOO_MANY_NAMES ||
                result == GR_CUSTOM_EDIT_FORMAT_BANK_TOO_SMALL
            ? GR_CUSTOM_EDIT_CARD_LIMIT
            : GR_CUSTOM_EDIT_CARD_INVALID_ARGUMENT;
    return false;
}

static bool grCustomEditCardSaveStage(
    s32 channel, u32 stage_id_hash,
    const GrCustomEditOverride* records, u16 record_count,
    const u32* keys, u16 favorite_count, bool replace_favorites)
{
    GrCustomEditFormatResult result;

    if (grCustomEditCardStateIsBusy(grCustomEditCardContext.state)) {
        grCustomEditCardContext.result = GR_CUSTOM_EDIT_CARD_BUSY;
        return false;
    }
    if (!grCustomEditCardContext.has_loaded ||
        grCustomEditCardWorkspace == NULL)
    {
        grCustomEditCardContext.result = GR_CUSTOM_EDIT_CARD_NOT_LOADED;
        return false;
    }
    result = grCustomEditFormatReplaceStage(
        &grCustomEditCardWorkspace->store, stage_id_hash, records, record_count,
        &grCustomEditCardWorkspace->pending_store);
    if (result == GR_CUSTOM_EDIT_FORMAT_OK && replace_favorites) {
        result = grCustomEditFormatReplaceFavorites(
            &grCustomEditCardWorkspace->pending_store, keys, favorite_count,
            &grCustomEditCardWorkspace->pending_store);
    }
    if (result != GR_CUSTOM_EDIT_FORMAT_OK)
        return grCustomEditCardRejectFormat(result);
    return grCustomEditCardBeginOperation(
        channel, GR_CUSTOM_EDIT_CARD_OPERATION_SAVE_STAGE);
}

bool grCustomEditCardBeginSaveStage(
    s32 channel, u32 stage_id_hash,
    const GrCustomEditOverride* records, u16 record_count)
{
    return grCustomEditCardSaveStage(channel, stage_id_hash, records,
                                     record_count, NULL, 0, false);
}

bool grCustomEditCardBeginSaveStageAndFavorites(
    s32 channel, u32 stage_id_hash,
    const GrCustomEditOverride* records, u16 record_count,
    const u32* keys, u16 favorite_count)
{
    return grCustomEditCardSaveStage(channel, stage_id_hash, records,
                                     record_count, keys, favorite_count, true);
}

bool grCustomEditCardBeginSaveFavorites(s32 channel, const u32* keys, u16 count)
{
    GrCustomEditFormatResult result;
    if (grCustomEditCardStateIsBusy(grCustomEditCardContext.state)) {
        grCustomEditCardContext.result = GR_CUSTOM_EDIT_CARD_BUSY;
        return false;
    }
    if (!grCustomEditCardContext.has_loaded || grCustomEditCardWorkspace == NULL) {
        grCustomEditCardContext.result = GR_CUSTOM_EDIT_CARD_NOT_LOADED;
        return false;
    }
    result = grCustomEditFormatReplaceFavorites(
        &grCustomEditCardWorkspace->store, keys, count,
        &grCustomEditCardWorkspace->pending_store);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK)
        return grCustomEditCardRejectFormat(result);
    return grCustomEditCardBeginOperation(
        channel, GR_CUSTOM_EDIT_CARD_OPERATION_SAVE_FAVORITES);
}

bool grCustomEditCardBeginDeleteStage(s32 channel, u32 stage_id_hash)
{
    GrCustomEditFormatResult result;

    if (grCustomEditCardStateIsBusy(grCustomEditCardContext.state)) {
        grCustomEditCardContext.result = GR_CUSTOM_EDIT_CARD_BUSY;
        return false;
    }
    if (!grCustomEditCardContext.has_loaded ||
        grCustomEditCardWorkspace == NULL)
    {
        grCustomEditCardContext.result = GR_CUSTOM_EDIT_CARD_NOT_LOADED;
        return false;
    }
    result = grCustomEditFormatDeleteStage(
        &grCustomEditCardWorkspace->store, stage_id_hash,
        &grCustomEditCardWorkspace->pending_store);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) {
        grCustomEditCardContext.format_result = result;
        grCustomEditCardContext.result = GR_CUSTOM_EDIT_CARD_INVALID_ARGUMENT;
        return false;
    }
    return grCustomEditCardBeginOperation(
        channel, GR_CUSTOM_EDIT_CARD_OPERATION_DELETE_STAGE);
}

static bool grCustomEditCardCatalogReady(void)
{
    if (grCustomEditCardStateIsBusy(grCustomEditCardContext.state)) {
        grCustomEditCardContext.result = GR_CUSTOM_EDIT_CARD_BUSY;
        return false;
    }
    if (!grCustomEditCardContext.has_loaded || grCustomEditCardWorkspace == NULL) {
        grCustomEditCardContext.result = GR_CUSTOM_EDIT_CARD_NOT_LOADED;
        return false;
    }
    return true;
}

static bool grCustomEditCardDuplicateStage(s32 channel, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, u32* out_new_id, bool copy_geometry)
{
    GrCustomEditFormatResult result;
    u32 id;
    if (!grCustomEditCardCatalogReady()) return false;
    if (out_new_id == NULL) return grCustomEditCardRejectFormat(GR_CUSTOM_EDIT_FORMAT_NULL);
    if (copy_geometry) {
        result = grCustomEditFormatDuplicateStage(&grCustomEditCardWorkspace->store,
            source_stage_id_hash, package, current_order, order_count,
            &grCustomEditCardWorkspace->pending_store, &id);
    } else {
        result = grCustomEditFormatDuplicateTemplate(&grCustomEditCardWorkspace->store,
            source_stage_id_hash, package, current_order, order_count,
            &grCustomEditCardWorkspace->pending_store, &id);
    }
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) return grCustomEditCardRejectFormat(result);
    if (!grCustomEditCardBeginOperation(channel, GR_CUSTOM_EDIT_CARD_OPERATION_DUPLICATE_STAGE))
        return false;
    *out_new_id = id;
    return true;
}

bool grCustomEditCardBeginDuplicateStage(s32 channel, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, u32* out_new_id)
{
    return grCustomEditCardDuplicateStage(channel, source_stage_id_hash, package,
        current_order, order_count, out_new_id, true);
}

bool grCustomEditCardBeginDuplicateTemplate(s32 channel, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, u32* out_new_id)
{
    return grCustomEditCardDuplicateStage(channel, source_stage_id_hash, package,
        current_order, order_count, out_new_id, false);
}

bool grCustomEditCardBeginDuplicateWithRandom(s32 channel, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, u32* out_new_id, bool copy_geometry, bool random_enabled)
{
    GrCustomEditFormatResult result;
    u32 id;
    if (!grCustomEditCardCatalogReady()) return false;
    if (out_new_id == NULL) return grCustomEditCardRejectFormat(GR_CUSTOM_EDIT_FORMAT_NULL);
    result = grCustomEditFormatDuplicateWithRandom(&grCustomEditCardWorkspace->store,
        source_stage_id_hash, package, current_order, order_count,
        &grCustomEditCardWorkspace->pending_store, &id, copy_geometry, random_enabled);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) return grCustomEditCardRejectFormat(result);
    if (!grCustomEditCardBeginOperation(channel, GR_CUSTOM_EDIT_CARD_OPERATION_DUPLICATE_STAGE))
        return false;
    *out_new_id = id;
    return true;
}

bool grCustomEditCardBeginDuplicateAt(s32 channel, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, u32* out_new_id, bool copy_geometry, bool random_enabled,
    u16 insertion_index)
{
    GrCustomEditFormatResult result;
    u32 id;
    if (!grCustomEditCardCatalogReady()) return false;
    if (out_new_id == NULL) return grCustomEditCardRejectFormat(GR_CUSTOM_EDIT_FORMAT_NULL);
    result = grCustomEditFormatDuplicateAt(&grCustomEditCardWorkspace->store,
        source_stage_id_hash, package, current_order, order_count,
        &grCustomEditCardWorkspace->pending_store, &id, copy_geometry, random_enabled,
        insertion_index);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) return grCustomEditCardRejectFormat(result);
    if (!grCustomEditCardBeginOperation(channel, GR_CUSTOM_EDIT_CARD_OPERATION_DUPLICATE_STAGE))
        return false;
    *out_new_id = id;
    return true;
}

bool grCustomEditCardBeginSaveStageName(s32 channel, u32 stage_id_hash,
    const char* name)
{
    GrCustomEditFormatResult result;
    if (!grCustomEditCardCatalogReady()) return false;
    result = grCustomEditFormatReplaceStageName(&grCustomEditCardWorkspace->store,
        stage_id_hash, name, &grCustomEditCardWorkspace->pending_store);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) return grCustomEditCardRejectFormat(result);
    return grCustomEditCardBeginOperation(channel, GR_CUSTOM_EDIT_CARD_OPERATION_SAVE_NAME);
}

bool grCustomEditCardBeginDeleteCatalogStage(s32 channel, u32 stage_id_hash,
    const u32* current_order, u16 order_count)
{
    GrCustomEditFormatResult result;
    if (!grCustomEditCardCatalogReady()) return false;
    result = grCustomEditFormatDeleteCatalogStage(&grCustomEditCardWorkspace->store,
        stage_id_hash, current_order, order_count, &grCustomEditCardWorkspace->pending_store);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) return grCustomEditCardRejectFormat(result);
    return grCustomEditCardBeginOperation(channel, GR_CUSTOM_EDIT_CARD_OPERATION_DELETE_CATALOG_STAGE);
}

bool grCustomEditCardBeginReorderCatalog(s32 channel, const u32* ordered_ids, u16 count)
{
    GrCustomEditFormatResult result;
    if (!grCustomEditCardCatalogReady()) return false;
    result = grCustomEditFormatReorderCatalog(&grCustomEditCardWorkspace->store,
        ordered_ids, count, &grCustomEditCardWorkspace->pending_store);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) return grCustomEditCardRejectFormat(result);
    return grCustomEditCardBeginOperation(channel, GR_CUSTOM_EDIT_CARD_OPERATION_REORDER_CATALOG);
}

bool grCustomEditCardBeginSaveMusicPreferences(s32 channel, u32 stage_id_hash,
    u8 mode, u8 count, const u32* keys)
{
    GrCustomEditFormatResult result;
    if (!grCustomEditCardCatalogReady()) return false;
    result = grCustomEditFormatReplaceMusicPreferences(
        &grCustomEditCardWorkspace->store, stage_id_hash, mode, count, keys,
        &grCustomEditCardWorkspace->pending_store);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK)
        return grCustomEditCardRejectFormat(result);
    return grCustomEditCardBeginOperation(channel, GR_CUSTOM_EDIT_CARD_OPERATION_SAVE_MUSIC);
}

bool grCustomEditCardBeginSetRandomEnabled(s32 channel, u32 stage_id_hash,
    bool enabled)
{
    GrCustomEditFormatResult result;
    if (!grCustomEditCardCatalogReady()) return false;
    result = grCustomEditFormatSetRandomEnabled(
        &grCustomEditCardWorkspace->store, stage_id_hash, enabled,
        &grCustomEditCardWorkspace->pending_store);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK)
        return grCustomEditCardRejectFormat(result);
    return grCustomEditCardBeginOperation(channel, GR_CUSTOM_EDIT_CARD_OPERATION_SET_RANDOM);
}

bool grCustomEditCardBeginSetRandomBatch(s32 channel, const u32* stage_ids,
    const u8* enabled, u16 count)
{
    GrCustomEditFormatResult result;
    u16 i, j, pass;
    if (!grCustomEditCardCatalogReady()) return false;
    if (!count || count > GR_CUSTOM_EDIT_MAX_RANDOM_DISABLED ||
        stage_ids == NULL || enabled == NULL)
        return grCustomEditCardRejectFormat(GR_CUSTOM_EDIT_FORMAT_BAD_RANDOM);
    for (i = 0; i < count; i++) {
        if (!stage_ids[i] || enabled[i] > 1)
            return grCustomEditCardRejectFormat(GR_CUSTOM_EDIT_FORMAT_BAD_RANDOM);
        for (j = 0; j < i; j++)
            if (stage_ids[j] == stage_ids[i])
                return grCustomEditCardRejectFormat(GR_CUSTOM_EDIT_FORMAT_BAD_RANDOM);
    }
    grCustomEditCardWorkspace->pending_store = grCustomEditCardWorkspace->store;
    /* Remove exclusions before adding any, so a full set can be exchanged
     * without a false intermediate capacity failure. Nothing is published
     * until every change and the ordinary bank validation have succeeded. */
    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < count; i++) {
            if (enabled[i] != (pass == 0)) continue;
            result = grCustomEditFormatSetRandomEnabled(
                &grCustomEditCardWorkspace->pending_store, stage_ids[i], enabled[i],
                &grCustomEditCardWorkspace->pending_store);
            if (result != GR_CUSTOM_EDIT_FORMAT_OK)
                return grCustomEditCardRejectFormat(result);
        }
    }
    return grCustomEditCardBeginOperation(channel, GR_CUSTOM_EDIT_CARD_OPERATION_SET_RANDOM);
}

bool grCustomEditCardBeginEraseAll(s32 channel)
{
    return grCustomEditCardBeginOperation(
        channel, GR_CUSTOM_EDIT_CARD_OPERATION_ERASE_ALL);
}

static void grCustomEditCardAcceptScannedBank(void)
{
    GrCustomEditFormatResult result;
    u32 generation = 0;

    if (grCustomEditCardWorkspace == NULL) {
        grCustomEditCardFinish(GR_CUSTOM_EDIT_CARD_NO_MEMORY);
        return;
    }
    result = grCustomEditFormatDecodeBank(
        grCustomEditCardIoBuffer, grCustomEditCardContext.bank_size,
        &grCustomEditCardWorkspace->scan_store, &generation);
    if (result == GR_CUSTOM_EDIT_FORMAT_OK) {
        if (!grCustomEditCardContext.candidate_valid ||
            grCustomEditFormatGenerationIsNewer(
                generation, grCustomEditCardContext.candidate_generation))
        {
            if (grCustomEditCardContext.operation ==
                GR_CUSTOM_EDIT_CARD_OPERATION_LOAD)
            {
                grCustomEditCardWorkspace->store =
                    grCustomEditCardWorkspace->scan_store;
            } else {
                grCustomEditCardContext.candidate_matches_loaded =
                    grCustomEditFormatStoresEqual(
                        &grCustomEditCardWorkspace->scan_store,
                        &grCustomEditCardWorkspace->store);
            }
            grCustomEditCardContext.candidate_generation = generation;
            grCustomEditCardContext.candidate_bank =
                grCustomEditCardContext.scan_bank;
            grCustomEditCardContext.candidate_valid = true;
        }
    } else {
        if (result == GR_CUSTOM_EDIT_FORMAT_LEGACY_VERSION) {
            grCustomEditCardContext.legacy_format_seen = true;
        }
        grCustomEditCardContext.format_result = result;
    }
    grCustomEditCardContext.scan_bank++;
}

static bool grCustomEditCardCurrentFileMatchesLoaded(void)
{
    if (!grCustomEditCardContext.candidate_valid) {
        return grCustomEditCardContext.created_file &&
               grCustomEditCardContext.active_generation == 0;
    }
    return grCustomEditCardContext.candidate_generation ==
               grCustomEditCardContext.active_generation &&
           grCustomEditCardContext.candidate_bank ==
               grCustomEditCardContext.active_bank &&
           grCustomEditCardContext.candidate_matches_loaded;
}

static void grCustomEditCardPrepareWrite(void)
{
    GrCustomEditFormatResult result;

    if (grCustomEditCardWorkspace == NULL) {
        grCustomEditCardFinish(GR_CUSTOM_EDIT_CARD_NO_MEMORY);
        return;
    }
    grCustomEditCardContext.write_generation =
        grCustomEditCardContext.active_generation + 1;
    if (grCustomEditCardContext.write_generation == 0) {
        grCustomEditCardContext.write_generation = 1;
    }
    grCustomEditCardContext.write_bank =
        grCustomEditCardContext.candidate_valid
            ? (u8) (grCustomEditCardContext.candidate_bank ^ 1U)
            : 0;
    result = grCustomEditFormatEncodeBank(
        grCustomEditCardIoBuffer, grCustomEditCardContext.bank_size,
        grCustomEditCardContext.write_generation,
        &grCustomEditCardWorkspace->pending_store);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) {
        grCustomEditCardContext.format_result = result;
        grCustomEditCardFinish(result == GR_CUSTOM_EDIT_FORMAT_BANK_TOO_SMALL ?
            GR_CUSTOM_EDIT_CARD_LIMIT : GR_CUSTOM_EDIT_CARD_FORMAT_ERROR);
        return;
    }
    grCustomEditCardContext.state = GR_CUSTOM_EDIT_CARD_STATE_WRITE_START;
}

static void grCustomEditCardDecide(void)
{
    if (grCustomEditCardContext.operation ==
        GR_CUSTOM_EDIT_CARD_OPERATION_LOAD)
    {
        if (!grCustomEditCardContext.candidate_valid) {
            grCustomEditCardFinish(
                grCustomEditCardContext.legacy_format_seen
                    ? GR_CUSTOM_EDIT_CARD_LEGACY_FORMAT
                    : GR_CUSTOM_EDIT_CARD_CORRUPT);
            return;
        }
        grCustomEditCardContext.active_generation =
            grCustomEditCardContext.candidate_generation;
        grCustomEditCardContext.active_bank =
            grCustomEditCardContext.candidate_bank;
        grCustomEditCardContext.has_loaded = true;
        grCustomEditCardFinish(GR_CUSTOM_EDIT_CARD_OK);
        return;
    }

    if (!grCustomEditCardCurrentFileMatchesLoaded()) {
        grCustomEditCardFinish(
            grCustomEditCardContext.candidate_valid
                ? GR_CUSTOM_EDIT_CARD_STALE
                : GR_CUSTOM_EDIT_CARD_CORRUPT);
        return;
    }
    grCustomEditCardPrepareWrite();
}

static void grCustomEditCardFinishEmptyLoad(void)
{
    if (grCustomEditCardWorkspace == NULL) {
        grCustomEditCardFinish(GR_CUSTOM_EDIT_CARD_NO_MEMORY);
        return;
    }
    memset(&grCustomEditCardWorkspace->store, 0,
           sizeof(grCustomEditCardWorkspace->store));
    grCustomEditCardContext.active_generation = 0;
    grCustomEditCardContext.active_bank = GR_CUSTOM_EDIT_CARD_NO_BANK;
    grCustomEditCardContext.has_loaded = true;
    grCustomEditCardFinish(GR_CUSTOM_EDIT_CARD_OK);
}

static void grCustomEditCardCleanup(void)
{
    s32 result;

    if (grCustomEditCardContext.channel >= 0 &&
        grCustomEditCardContext.channel < 2 &&
        CARDGetResultCode(grCustomEditCardContext.channel) == CARD_RESULT_BUSY)
    {
        return;
    }
    if (grCustomEditCardContext.file_open) {
        result = CARDClose(&grCustomEditCardContext.file_info);
        if (result == CARD_RESULT_BUSY) {
            return;
        }
        grCustomEditCardContext.file_open = false;
    }
    if (grCustomEditCardContext.mount_active) {
        result = CARDUnmount(grCustomEditCardContext.channel);
        if (result == CARD_RESULT_BUSY) {
            return;
        }
        grCustomEditCardContext.mount_active = false;
    }
    grCustomEditCardFreeTransientBuffers();
    grCustomEditCardContext.state =
        grCustomEditCardContext.result == GR_CUSTOM_EDIT_CARD_OK
            ? GR_CUSTOM_EDIT_CARD_STATE_DONE
            : GR_CUSTOM_EDIT_CARD_STATE_ERROR;
}

void grCustomEditCardPump(void)
{
#if defined(TARGET_PC)
    if (pc_net_resim()) return;
#endif
    CARDStat stat;
    s32 result;

    if (grCustomEditCardShutdownRequested) {
        grCustomEditCardShutdown();
        return;
    }
    grCustomEditCardPublishTelemetry();
    if (grCustomEditCardWatchdogExpired()) {
        if (grCustomEditCardContext.state !=
            GR_CUSTOM_EDIT_CARD_STATE_CANCEL_IO_WAIT)
        {
            grCustomEditCardCleanup();
            grCustomEditCardPublishTelemetry();
        }
        return;
    }
    switch (grCustomEditCardContext.state) {
    case GR_CUSTOM_EDIT_CARD_STATE_PROBE:
        result = CARDProbeEx(grCustomEditCardContext.channel,
                             &grCustomEditCardContext.memory_size,
                             &grCustomEditCardContext.sector_size);
        if (result == CARD_RESULT_BUSY) {
            return;
        }
        if (result < 0) {
            grCustomEditCardFailIo(result);
            return;
        }
        if (grCustomEditCardContext.sector_size < CARD_SEG_SIZE ||
            (grCustomEditCardContext.sector_size % CARD_SEG_SIZE) != 0 ||
            (u32) grCustomEditCardContext.sector_size >
                GR_CUSTOM_EDIT_CARD_MAX_SECTOR_SIZE)
        {
            grCustomEditCardFinish(
                GR_CUSTOM_EDIT_CARD_UNSUPPORTED_SECTOR);
            return;
        }
        grCustomEditCardContext.bank_size =
            (u32) grCustomEditCardContext.sector_size *
            GR_CUSTOM_EDIT_CARD_BANK_SECTORS;
        grCustomEditCardContext.file_size =
            grCustomEditCardContext.bank_size *
            GR_CUSTOM_EDIT_CARD_BANK_COUNT;
        if (!grCustomEditCardAllocateTransientBuffers()) {
            return;
        }
        grCustomEditCardContext.state =
            GR_CUSTOM_EDIT_CARD_STATE_MOUNT_START;
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_MOUNT_START:
        grCustomEditCardBeginAsync();
        result = CARDMountAsync(
            grCustomEditCardContext.channel, grCustomEditCardWorkArea, NULL,
            grCustomEditCardAsyncCallback);
        if (result == CARD_RESULT_BUSY) {
            return;
        }
        if (result < 0) {
            if (result == CARD_RESULT_BROKEN ||
                result == CARD_RESULT_ENCODING)
            {
                grCustomEditCardContext.mount_active = true;
            }
            grCustomEditCardFailIo(result);
            return;
        }
        grCustomEditCardContext.mount_active = true;
        grCustomEditCardContext.state =
            GR_CUSTOM_EDIT_CARD_STATE_MOUNT_WAIT;
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_MOUNT_WAIT:
        if (!grCustomEditCardContext.async_done) {
            return;
        }
        if (grCustomEditCardContext.async_result < 0) {
            grCustomEditCardFailIo(grCustomEditCardContext.async_result);
            return;
        }
        grCustomEditCardContext.state = GR_CUSTOM_EDIT_CARD_STATE_OPEN;
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_OPEN:
        result = CARDOpen(grCustomEditCardContext.channel,
                          GR_CUSTOM_EDIT_CARD_FILENAME,
                          &grCustomEditCardContext.file_info);
        if (result == CARD_RESULT_BUSY) {
            return;
        }
        if (result == CARD_RESULT_NOFILE) {
            if (grCustomEditCardContext.operation ==
                GR_CUSTOM_EDIT_CARD_OPERATION_LOAD)
            {
                grCustomEditCardFinishEmptyLoad();
                return;
            }
            if (grCustomEditCardContext.operation ==
                GR_CUSTOM_EDIT_CARD_OPERATION_ERASE_ALL)
            {
                grCustomEditCardFinishEmptyLoad();
                return;
            }
            if (grCustomEditCardContext.active_generation != 0) {
                grCustomEditCardFinish(GR_CUSTOM_EDIT_CARD_STALE);
                return;
            }
            if (grCustomEditCardWorkspace->pending_store.record_count == 0 &&
                grCustomEditCardWorkspace->pending_store.favorite_count == 0 &&
                grCustomEditCardWorkspace->pending_store.catalog_count == 0 &&
                grCustomEditCardWorkspace->pending_store.catalog_order_count == 0 &&
                grCustomEditCardWorkspace->pending_store.music_count == 0 &&
                grCustomEditCardWorkspace->pending_store.random_disabled_count == 0 &&
                grCustomEditCardWorkspace->pending_store.next_catalog_id == 0) {
                grCustomEditCardWorkspace->store =
                    grCustomEditCardWorkspace->pending_store;
                grCustomEditCardContext.active_bank =
                    GR_CUSTOM_EDIT_CARD_NO_BANK;
                grCustomEditCardFinish(GR_CUSTOM_EDIT_CARD_OK);
                return;
            }
            grCustomEditCardContext.created_file = true;
            grCustomEditCardContext.state =
                GR_CUSTOM_EDIT_CARD_STATE_CREATE_START;
            return;
        }
        if (result < 0) {
            grCustomEditCardFailIo(result);
            return;
        }
        grCustomEditCardContext.file_open = true;
        if (grCustomEditCardContext.operation ==
            GR_CUSTOM_EDIT_CARD_OPERATION_ERASE_ALL)
        {
            CARDClose(&grCustomEditCardContext.file_info);
            grCustomEditCardContext.file_open = false;
            grCustomEditCardContext.state =
                GR_CUSTOM_EDIT_CARD_STATE_DELETE_FILE_START;
            return;
        }
        result = CARDGetStatus(
            grCustomEditCardContext.channel,
            grCustomEditCardContext.file_info.fileNo, &stat);
        if (result < 0) {
            grCustomEditCardFailIo(result);
            return;
        }
        if (stat.length != grCustomEditCardContext.file_size) {
            grCustomEditCardFinish(GR_CUSTOM_EDIT_CARD_BAD_FILE_SIZE);
            return;
        }
        grCustomEditCardResetScan();
        grCustomEditCardContext.state =
            GR_CUSTOM_EDIT_CARD_STATE_READ_START;
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_CREATE_START:
        grCustomEditCardBeginAsync();
        result = CARDCreateAsync(
            grCustomEditCardContext.channel, GR_CUSTOM_EDIT_CARD_FILENAME,
            grCustomEditCardContext.file_size,
            &grCustomEditCardContext.file_info,
            grCustomEditCardAsyncCallback);
        if (result == CARD_RESULT_BUSY) {
            return;
        }
        if (result < 0) {
            grCustomEditCardFailIo(result);
            return;
        }
        grCustomEditCardContext.state =
            GR_CUSTOM_EDIT_CARD_STATE_CREATE_WAIT;
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_CREATE_WAIT:
        if (!grCustomEditCardContext.async_done) {
            return;
        }
        if (grCustomEditCardContext.async_result < 0) {
            grCustomEditCardFailIo(grCustomEditCardContext.async_result);
            return;
        }
        grCustomEditCardContext.file_open = true;
        grCustomEditCardContext.state = GR_CUSTOM_EDIT_CARD_STATE_DECIDE;
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_READ_START:
        if (grCustomEditCardContext.scan_bank >=
            GR_CUSTOM_EDIT_CARD_BANK_COUNT)
        {
            grCustomEditCardContext.state = GR_CUSTOM_EDIT_CARD_STATE_DECIDE;
            return;
        }
        grCustomEditCardBeginAsync();
        result = CARDReadAsync(
            &grCustomEditCardContext.file_info,
            grCustomEditCardIoBuffer, grCustomEditCardContext.bank_size,
            (s32) ((u32) grCustomEditCardContext.scan_bank *
                   grCustomEditCardContext.bank_size),
            grCustomEditCardAsyncCallback);
        if (result == CARD_RESULT_BUSY) {
            return;
        }
        if (result < 0) {
            grCustomEditCardFailIo(result);
            return;
        }
        grCustomEditCardContext.state =
            GR_CUSTOM_EDIT_CARD_STATE_READ_WAIT;
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_READ_WAIT:
        if (!grCustomEditCardContext.async_done) {
            return;
        }
        if (grCustomEditCardContext.async_result < 0) {
            grCustomEditCardFailIo(grCustomEditCardContext.async_result);
            return;
        }
        grCustomEditCardAcceptScannedBank();
        grCustomEditCardContext.state =
            GR_CUSTOM_EDIT_CARD_STATE_READ_START;
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_DECIDE:
        grCustomEditCardDecide();
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_WRITE_START:
        grCustomEditCardBeginAsync();
        result = CARDWriteAsync(
            &grCustomEditCardContext.file_info,
            grCustomEditCardIoBuffer, grCustomEditCardContext.bank_size,
            (s32) ((u32) grCustomEditCardContext.write_bank *
                   grCustomEditCardContext.bank_size),
            grCustomEditCardWriteCallback);
        if (result == CARD_RESULT_BUSY) {
            return;
        }
        if (result < 0) {
            grCustomEditCardFailIo(result);
            return;
        }
        grCustomEditCardContext.state =
            GR_CUSTOM_EDIT_CARD_STATE_WRITE_WAIT;
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_WRITE_WAIT:
        if (!grCustomEditCardContext.async_done) {
            return;
        }
        if (grCustomEditCardContext.async_result < 0) {
            grCustomEditCardFailIo(grCustomEditCardContext.async_result);
            return;
        }
        grCustomEditCardWorkspace->store =
            grCustomEditCardWorkspace->pending_store;
        grCustomEditCardContext.active_generation =
            grCustomEditCardContext.write_generation;
        grCustomEditCardContext.active_bank =
            grCustomEditCardContext.write_bank;
        grCustomEditCardContext.has_loaded = true;
        grCustomEditCardFinish(GR_CUSTOM_EDIT_CARD_OK);
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_DELETE_FILE_START:
        grCustomEditCardBeginAsync();
        result = CARDDeleteAsync(
            grCustomEditCardContext.channel, GR_CUSTOM_EDIT_CARD_FILENAME,
            grCustomEditCardAsyncCallback);
        if (result == CARD_RESULT_BUSY) {
            return;
        }
        if (result == CARD_RESULT_NOFILE) {
            grCustomEditCardFinishEmptyLoad();
            return;
        }
        if (result < 0) {
            grCustomEditCardFailIo(result);
            return;
        }
        grCustomEditCardContext.state =
            GR_CUSTOM_EDIT_CARD_STATE_DELETE_FILE_WAIT;
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_DELETE_FILE_WAIT:
        if (!grCustomEditCardContext.async_done) {
            return;
        }
        if (grCustomEditCardContext.async_result < 0) {
            grCustomEditCardFailIo(grCustomEditCardContext.async_result);
            return;
        }
        grCustomEditCardFinishEmptyLoad();
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_CANCEL_IO_WAIT:
        if (!grCustomEditCardContext.async_done) {
            result = CARDGetResultCode(grCustomEditCardContext.channel);
            if (result == CARD_RESULT_BUSY) {
                return;
            }
            grCustomEditCardContext.async_result = result;
            grCustomEditCardContext.async_done = true;
        }
        grCustomEditCardContext.raw_card_result =
            grCustomEditCardContext.async_result;
        grCustomEditCardFinish(GR_CUSTOM_EDIT_CARD_TIMEOUT);
        grCustomEditCardPublishTelemetry();
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_CLEANUP:
        grCustomEditCardCleanup();
        grCustomEditCardPublishTelemetry();
        return;

    case GR_CUSTOM_EDIT_CARD_STATE_IDLE:
    case GR_CUSTOM_EDIT_CARD_STATE_DONE:
    case GR_CUSTOM_EDIT_CARD_STATE_ERROR:
        return;
    }
}

bool grCustomEditCardIsBusy(void)
{
    return grCustomEditCardStateIsBusy(grCustomEditCardContext.state);
}

bool grCustomEditCardHasLoaded(void)
{
    return grCustomEditCardContext.has_loaded &&
           grCustomEditCardWorkspace != NULL;
}

GrCustomEditCardOperation grCustomEditCardGetOperation(void)
{
    return grCustomEditCardContext.operation;
}

GrCustomEditCardResult grCustomEditCardGetResult(void)
{
    return grCustomEditCardContext.result;
}

s32 grCustomEditCardGetRawCardResult(void)
{
    return grCustomEditCardContext.raw_card_result;
}

GrCustomEditFormatResult grCustomEditCardGetFormatResult(void)
{
    return grCustomEditCardContext.format_result;
}

u32 grCustomEditCardGetGeneration(void)
{
    return grCustomEditCardContext.active_generation;
}

u32 grCustomEditCardGetSectorSize(void)
{
    return (u32) grCustomEditCardContext.sector_size;
}

u16 grCustomEditCardListStages(u32* out_stage_ids, u16 capacity)
{
    if (!grCustomEditCardContext.has_loaded ||
        grCustomEditCardWorkspace == NULL)
    {
        return 0;
    }
    return grCustomEditFormatListStages(
        &grCustomEditCardWorkspace->store, out_stage_ids, capacity);
}

u16 grCustomEditCardCopyStage(u32 stage_id_hash,
                              GrCustomEditOverride* out_records,
                              u16 capacity)
{
    if (!grCustomEditCardContext.has_loaded ||
        grCustomEditCardWorkspace == NULL)
    {
        return 0;
    }
    return grCustomEditFormatCopyStage(
        &grCustomEditCardWorkspace->store, stage_id_hash, out_records,
        capacity);
}

u16 grCustomEditCardCopyFavorites(u32* out_keys, u16 capacity)
{
    if (!grCustomEditCardContext.has_loaded || grCustomEditCardWorkspace == NULL)
        return 0;
    return grCustomEditFormatCopyFavorites(
        &grCustomEditCardWorkspace->store, out_keys, capacity);
}

u16 grCustomEditCardCopyCatalog(GrCustomEditCatalogEntry* out_entries, u16 capacity)
{
    if (!grCustomEditCardContext.has_loaded || grCustomEditCardWorkspace == NULL) return 0;
    return grCustomEditFormatCopyCatalog(&grCustomEditCardWorkspace->store, out_entries, capacity);
}

u16 grCustomEditCardCopyCatalogOrder(u32* out_ids, u16 capacity)
{
    if (!grCustomEditCardContext.has_loaded || grCustomEditCardWorkspace == NULL) return 0;
    return grCustomEditFormatCopyCatalogOrder(&grCustomEditCardWorkspace->store, out_ids, capacity);
}

u16 grCustomEditCardCopyMusicPreferences(GrCustomEditMusicPreferences* out_entries,
    u16 capacity)
{
    if (!grCustomEditCardHasLoaded() || grCustomEditCardWorkspace == NULL) return 0;
    return grCustomEditFormatCopyMusicPreferences(
        &grCustomEditCardWorkspace->store, out_entries, capacity);
}

bool grCustomEditCardGetMusicPreferences(u32 stage_id_hash,
    GrCustomEditMusicPreferences* out_entry)
{
    if (!grCustomEditCardHasLoaded() || grCustomEditCardWorkspace == NULL) {
        if (out_entry != NULL) memset(out_entry, 0, sizeof(*out_entry));
        return false;
    }
    return grCustomEditFormatGetMusicPreferences(
        &grCustomEditCardWorkspace->store, stage_id_hash, out_entry);
}

u16 grCustomEditCardCopyStageNames(GrCustomEditStageName* out_entries, u16 capacity)
{
    if (!grCustomEditCardHasLoaded() || grCustomEditCardWorkspace == NULL) return 0;
    return grCustomEditFormatCopyStageNames(&grCustomEditCardWorkspace->store,
        out_entries, capacity);
}

bool grCustomEditCardGetStageName(u32 stage_id_hash, char* out_name)
{
    const GrCustomEditStore* store = NULL;
    if (grCustomEditCardHasLoaded() && grCustomEditCardWorkspace != NULL)
        store = &grCustomEditCardWorkspace->store;
    return grCustomEditFormatGetStageName(store, stage_id_hash, out_name);
}

u16 grCustomEditCardCopyRandomDisabled(u32* out_ids, u16 capacity)
{
    if (!grCustomEditCardHasLoaded() || grCustomEditCardWorkspace == NULL) return 0;
    return grCustomEditFormatCopyRandomDisabled(
        &grCustomEditCardWorkspace->store, out_ids, capacity);
}

bool grCustomEditCardRandomEnabled(u32 stage_id_hash)
{
    const GrCustomEditStore* store = NULL;
    if (grCustomEditCardHasLoaded() && grCustomEditCardWorkspace != NULL)
        store = &grCustomEditCardWorkspace->store;
    return grCustomEditFormatRandomEnabled(store, stage_id_hash);
}

#if defined(TARGET_PC)
#include "grcustomeditmodel.h"
#include "grcustomeditvaluehash.inc"
u32 grCustomEditCardStateHash(void)
{
    const GrCustomEditCardContext* c = &grCustomEditCardContext;
    u32 h = grCustomEditNativeStateHash();
#define CW(field) h = grCustomValueWord(h, c->field)
    CW(state); CW(operation); CW(result); CW(format_result); CW(raw_card_result);
    CW(active_generation); CW(candidate_generation); CW(write_generation);
    CW(active_bank); CW(candidate_bank); CW(write_bank); CW(scan_bank);
    CW(has_loaded); CW(candidate_valid); CW(candidate_matches_loaded);
    CW(async_done); CW(async_result);
#undef CW
    if (grCustomEditCardWorkspace) {
        h = grCustomValue_GrCustomEditStore(h, &grCustomEditCardWorkspace->store);
        h = grCustomValue_GrCustomEditStore(h, &grCustomEditCardWorkspace->pending_store);
    }
    return h;
}
#endif

#endif
