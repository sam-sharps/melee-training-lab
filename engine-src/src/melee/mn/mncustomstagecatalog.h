#ifndef MELEE_MN_MNCUSTOMSTAGECATALOG_H
#define MELEE_MN_MNCUSTOMSTAGECATALOG_H

#include <Runtime/platform.h>

#if MELEE_STAGE_BUILDER_MOD
#include <melee/gr/grcustomeditformat.h>

#define MN_CUSTOM_CATALOG_ASSETS 87U
#define MN_CUSTOM_CATALOG_CAPACITY 128U
#define MN_CUSTOM_CATALOG_NAME_LENGTH 40U
#define MN_CUSTOM_CATALOG_NO_ASSET 0xFFFFU

/* Shared with the build/browser catalog. These IDs describe provenance, not
 * editable templates or mutable memory-card ordering. */
enum {
    MN_CUSTOM_FOLDER_ORIGINALS,
    MN_CUSTOM_FOLDER_CUSTOM,
    MN_CUSTOM_FOLDER_AKANEIA,
    MN_CUSTOM_FOLDER_BEYOND_MELEE,
    MN_CUSTOM_FOLDER_ACE_BUILD,
    MN_CUSTOM_FOLDER_PROJECT_RS,
    MN_CUSTOM_FOLDER_TERMINAL,
    MN_CUSTOM_FOLDER_COUNT,
};

typedef struct MnCustomStageCatalogAsset {
    GrCustomEditBaseIdentity identity;
    u32 skin_random_key;
    u16 meta_index;
    u8 visible;
    u8 editable;
    u8 protected_template;
    u8 folder;
    u16 duplicate_asset;
    char name[24];
} MnCustomStageCatalogAsset;

typedef struct MnCustomStageCatalogEntry {
    u32 id;
    u16 asset;
    u8 editable;
    u8 deletable;
    u8 protected_template;
    u8 folder;
    u8 duplicatable;
    u8 random_enabled;
    u16 duplicate_asset;
    char name[MN_CUSTOM_CATALOG_NAME_LENGTH];
} MnCustomStageCatalogEntry;

enum {
    MN_CUSTOM_CATALOG_IDLE,
    MN_CUSTOM_CATALOG_LOADING,
    MN_CUSTOM_CATALOG_READY,
    MN_CUSTOM_CATALOG_SAVING,
    MN_CUSTOM_CATALOG_ERROR,
};

void mnCustomStageCatalogReset(void);
void mnCustomStageCatalogSetAsset(u16 index,
    const MnCustomStageCatalogAsset* asset);
bool mnCustomStageCatalogBegin(void);
void mnCustomStageCatalogPump(void);
bool mnCustomStageCatalogShutdown(void);
bool mnCustomStageCatalogRetry(void);
bool mnCustomStageCatalogDuplicate(u16 index);
/* A hidden presentation variant can supply its own qualified editor source.
 * The visible entry still owns saved music preferences and insertion order. */
bool mnCustomStageCatalogCanDuplicateAsset(u16 asset);
bool mnCustomStageCatalogDuplicateAsset(u16 index, u16 asset);
bool mnCustomStageCatalogDelete(u16 index);
/* Empty restores the default label; only editable entries may be renamed. */
bool mnCustomStageCatalogRename(u16 index, const char* name);
bool mnCustomStageCatalogMove(u16 index, s32 direction);
/* Preview is a stable insertion into the final index, with no card writes. */
bool mnCustomStageCatalogBeginReorder(u16 index);
bool mnCustomStageCatalogPreviewReorder(u16 target_index);
bool mnCustomStageCatalogCommitReorder(void);
void mnCustomStageCatalogCancelReorder(void);
bool mnCustomStageCatalogReorderActive(void);
s32 mnCustomStageCatalogReorderIndex(void);
bool mnCustomStageCatalogRandomEnabled(u16 index);
/* Toggle only changes the in-memory draft. A boundary flush is one transaction. */
bool mnCustomStageCatalogToggleRandom(u16 index);
/* Appearance keys share the atomic preference transaction, not stage identity. */
bool mnCustomStageCatalogSkinRandomEnabled(u16 asset);
bool mnCustomStageCatalogSetSkinRandom(u16 asset, bool enabled);
bool mnCustomStageCatalogSetAllRandom(bool enabled);
bool mnCustomStageCatalogToggleAllRandom(void);
bool mnCustomStageCatalogRandomDirty(void);
/* Order commits remain interactive and coalesce into background writes. */
bool mnCustomStageCatalogOrderPending(void);
bool mnCustomStageCatalogOrderSaving(void);
bool mnCustomStageCatalogOrderSaveError(void);
u32 mnCustomStageCatalogOrderSaveCount(void);
bool mnCustomStageCatalogDirty(void);
/* Flush the newest order draft, then random preferences, before leaving or
 * entering a different card writer. Poll Dirty until both are acknowledged. */
bool mnCustomStageCatalogFlushRandom(void);
/* Return from a failed flush to the draft; the next save reloads the card first. */
bool mnCustomStageCatalogCancelRandomFlush(void);
u16 mnCustomStageCatalogRandomCount(void);
/* Returns a logical catalog index, or -1 for empty/unavailable selection. */
s32 mnCustomStageCatalogRandomIndex(u32 roll);
/* Folder pages are a view over stable logical identities. Empty Custom is
 * retained; empty source folders are omitted. Overflow never mixes folders. */
u16 mnCustomStageCatalogFolderCount(u8 folder);
const char* mnCustomStageCatalogFolderName(u8 folder);
u16 mnCustomStageCatalogPageCount(u16 slots);
s32 mnCustomStageCatalogPageFolder(u16 page, u16 slots);
s32 mnCustomStageCatalogIndexAt(u16 page, u16 slot, u16 slots);
s32 mnCustomStageCatalogPageForIndex(u16 index, u16 slots);
s32 mnCustomStageCatalogSlotForIndex(u16 index, u16 slots);
s32 mnCustomStageCatalogFolderStep(u16 index, s32 direction);
void mnCustomStageCatalogPageLabel(u16 page, u16 slots, char* label);
u16 mnCustomStageCatalogCount(void);
const MnCustomStageCatalogEntry* mnCustomStageCatalogGet(u16 index);
s32 mnCustomStageCatalogFind(u32 id);
u8 mnCustomStageCatalogStatus(void);
u32 mnCustomStageCatalogRevision(void);
u32 mnCustomStageCatalogFocusId(void);
/* Apply an explicit mutation target once; later preference revisions retain
 * the user's current hover instead of returning to that earlier target. */
u32 mnCustomStageCatalogTakeFocusId(void);
s32 mnCustomStageCatalogError(void);
bool mnCustomStageCatalogBusy(void);

#endif
#endif
