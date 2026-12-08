#ifndef MELEE_GR_GRCUSTOMEDITCARD_H
#define MELEE_GR_GRCUSTOMEDITCARD_H

#include <Runtime/platform.h>

#if MELEE_STAGE_BUILDER_MOD

#include <melee/gr/grcustomeditformat.h>

#if defined(TARGET_PC)
#define GR_CUSTOM_EDIT_NATIVE_IMAGE_SIZE 65536U
bool grCustomEditNativeExport(u8* out, u32 capacity, u32* out_size);
bool grCustomEditNativeImport(const u8* data, u32 size, bool session);
bool grCustomEditNativeUseLocal(void);
u32 grCustomEditNativeStateHash(void);
u32 grCustomEditCardStateHash(void);
#endif

#define GR_CUSTOM_EDIT_CARD_FILENAME "MeleeStageBuilder"
#define GR_CUSTOM_EDIT_CARD_BANK_COUNT 2U
#define GR_CUSTOM_EDIT_CARD_BANK_SECTORS 4U
#define GR_CUSTOM_EDIT_CARD_MAX_SECTOR_SIZE 0x4000U
#define GR_CUSTOM_EDIT_CARD_WATCHDOG_PUMP_LIMIT 600U

typedef enum GrCustomEditCardOperation {
    GR_CUSTOM_EDIT_CARD_OPERATION_NONE = 0,
    GR_CUSTOM_EDIT_CARD_OPERATION_LOAD = 1,
    GR_CUSTOM_EDIT_CARD_OPERATION_SAVE_STAGE = 2,
    GR_CUSTOM_EDIT_CARD_OPERATION_DELETE_STAGE = 3,
    GR_CUSTOM_EDIT_CARD_OPERATION_ERASE_ALL = 4,
    GR_CUSTOM_EDIT_CARD_OPERATION_SAVE_FAVORITES = 5,
    GR_CUSTOM_EDIT_CARD_OPERATION_DUPLICATE_STAGE = 6,
    GR_CUSTOM_EDIT_CARD_OPERATION_DELETE_CATALOG_STAGE = 7,
    GR_CUSTOM_EDIT_CARD_OPERATION_REORDER_CATALOG = 8,
    GR_CUSTOM_EDIT_CARD_OPERATION_SAVE_MUSIC = 9,
    GR_CUSTOM_EDIT_CARD_OPERATION_SET_RANDOM = 10,
    GR_CUSTOM_EDIT_CARD_OPERATION_SAVE_NAME = 11,
} GrCustomEditCardOperation;

typedef enum GrCustomEditCardResult {
    GR_CUSTOM_EDIT_CARD_OK = 0,
    GR_CUSTOM_EDIT_CARD_BUSY = 1,
    GR_CUSTOM_EDIT_CARD_NOT_LOADED = 2,
    GR_CUSTOM_EDIT_CARD_INVALID_ARGUMENT = 3,
    GR_CUSTOM_EDIT_CARD_LIMIT = 4,
    GR_CUSTOM_EDIT_CARD_UNSUPPORTED_SECTOR = 5,
    GR_CUSTOM_EDIT_CARD_BAD_FILE_SIZE = 6,
    GR_CUSTOM_EDIT_CARD_CORRUPT = 7,
    GR_CUSTOM_EDIT_CARD_STALE = 8,
    GR_CUSTOM_EDIT_CARD_FORMAT_ERROR = 9,
    GR_CUSTOM_EDIT_CARD_IO_ERROR = 10,
    GR_CUSTOM_EDIT_CARD_NO_MEMORY = 11,
    GR_CUSTOM_EDIT_CARD_TIMEOUT = 12,
    GR_CUSTOM_EDIT_CARD_LEGACY_FORMAT = 13,
} GrCustomEditCardResult;

extern volatile u8 grCustomEditCardTelemetryState;
extern volatile u8 grCustomEditCardTelemetryOperation;
extern volatile u8 grCustomEditCardTelemetryAsyncDone;
extern volatile u8 grCustomEditCardTelemetryMountActive;
extern volatile u8 grCustomEditCardTelemetryShutdownRequested;
extern volatile s32 grCustomEditCardTelemetryAsyncResult;
extern volatile s32 grCustomEditCardTelemetryRawResult;
extern volatile u32 grCustomEditCardTelemetryWatchdogPumpCount;

bool grCustomEditCardInit(void);
/* A false result retains CARD-owned allocations. Scene teardown must retry
 * with interrupts enabled until true before destroying their heap. */
bool grCustomEditCardShutdown(void);
void grCustomEditCardServiceShutdown(void);
bool grCustomEditCardBeginLoad(s32 channel);
bool grCustomEditCardBeginSaveStage(
    s32 channel, u32 stage_id_hash,
    const GrCustomEditOverride* records, u16 record_count);
bool grCustomEditCardBeginSaveFavorites(s32 channel, const u32* keys, u16 count);
bool grCustomEditCardBeginSaveStageAndFavorites(
    s32 channel, u32 stage_id_hash,
    const GrCustomEditOverride* records, u16 record_count,
    const u32* keys, u16 favorite_count);
bool grCustomEditCardBeginDeleteStage(s32 channel, u32 stage_id_hash);
bool grCustomEditCardBeginDuplicateStage(s32 channel, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, u32* out_new_id);
bool grCustomEditCardBeginDuplicateTemplate(s32 channel, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, u32* out_new_id);
bool grCustomEditCardBeginDuplicateWithRandom(s32 channel, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, u32* out_new_id, bool copy_geometry, bool random_enabled);
bool grCustomEditCardBeginDuplicateAt(s32 channel, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, u32* out_new_id, bool copy_geometry, bool random_enabled,
    u16 insertion_index);
bool grCustomEditCardBeginSaveStageName(s32 channel, u32 stage_id_hash,
    const char* name);
u16 grCustomEditCardCopyStageNames(GrCustomEditStageName* out_entries, u16 capacity);
/* False means default/absent; out_name must hold NAME_LENGTH bytes and is cleared. */
bool grCustomEditCardGetStageName(u32 stage_id_hash, char* out_name);
bool grCustomEditCardBeginDeleteCatalogStage(s32 channel, u32 stage_id_hash,
    const u32* current_order, u16 order_count);
bool grCustomEditCardBeginReorderCatalog(s32 channel, const u32* ordered_ids,
    u16 count);
bool grCustomEditCardBeginSaveMusicPreferences(s32 channel, u32 stage_id_hash,
    u8 mode, u8 count, const u32* keys);
bool grCustomEditCardBeginSetRandomEnabled(s32 channel, u32 stage_id_hash,
    bool enabled);
/* Apply only these IDs in one transaction; retain all unmentioned preferences. */
bool grCustomEditCardBeginSetRandomBatch(s32 channel, const u32* stage_ids,
    const u8* enabled, u16 count);
bool grCustomEditCardBeginEraseAll(s32 channel);
void grCustomEditCardPump(void);

bool grCustomEditCardIsBusy(void);
bool grCustomEditCardHasLoaded(void);
GrCustomEditCardOperation grCustomEditCardGetOperation(void);
GrCustomEditCardResult grCustomEditCardGetResult(void);
s32 grCustomEditCardGetRawCardResult(void);
GrCustomEditFormatResult grCustomEditCardGetFormatResult(void);
u32 grCustomEditCardGetGeneration(void);
u32 grCustomEditCardGetSectorSize(void);
u16 grCustomEditCardListStages(u32* out_stage_ids, u16 capacity);
u16 grCustomEditCardCopyStage(u32 stage_id_hash,
                              GrCustomEditOverride* out_records,
                              u16 capacity);
/* Returns the full count even if capacity is smaller; no truncation on save. */
u16 grCustomEditCardCopyFavorites(u32* out_keys, u16 capacity);
u16 grCustomEditCardCopyCatalog(GrCustomEditCatalogEntry* out_entries,
    u16 capacity);
u16 grCustomEditCardCopyCatalogOrder(u32* out_ids, u16 capacity);
u16 grCustomEditCardCopyMusicPreferences(GrCustomEditMusicPreferences* out_entries,
    u16 capacity);
/* False means absent/default (or not loaded); out_entry is cleared. */
bool grCustomEditCardGetMusicPreferences(u32 stage_id_hash,
    GrCustomEditMusicPreferences* out_entry);
u16 grCustomEditCardCopyRandomDisabled(u32* out_ids, u16 capacity);
bool grCustomEditCardRandomEnabled(u32 stage_id_hash);

#endif

#endif
