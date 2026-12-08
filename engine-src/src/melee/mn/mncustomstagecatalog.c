#include "mncustomstagecatalog.h"

#if MELEE_STAGE_BUILDER_MOD
#include <melee/gr/grcustomeditcard.h>
#include <melee/gr/grcustomtest.h>
#include <stdio.h>
#include <string.h>

enum { CATALOG_NONE, CATALOG_DUPLICATE, CATALOG_DELETE, CATALOG_MOVE, CATALOG_RANDOM, CATALOG_RENAME };

static MnCustomStageCatalogAsset assets[MN_CUSTOM_CATALOG_ASSETS];
/* Like visible stage flags, keep appearance values after card workspace teardown. */
static u8 skin_random_enabled[MN_CUSTOM_CATALOG_ASSETS];
static MnCustomStageCatalogEntry entries[MN_CUSTOM_CATALOG_CAPACITY];
static MnCustomStageCatalogEntry unordered[MN_CUSTOM_CATALOG_CAPACITY];
static GrCustomEditCatalogEntry saved[GR_CUSTOM_EDIT_MAX_CATALOG];
static u32 saved_order[GR_CUSTOM_EDIT_MAX_CATALOG_ORDER];
static u32 pending_order[GR_CUSTOM_EDIT_MAX_CATALOG_ORDER];
static u16 count;
static u16 saved_count;
static u16 saved_order_count;
static u16 pending_order_count;
static u8 status;
static bool transient;
static u8 pending_operation;
static u8 retry_after_load;
static u8 pending_template;
static u32 revision;
static u32 pending_id;
static u32 pending_new_id;
static u32 focus_id;
static GrCustomEditBaseIdentity pending_base;
static GrCustomEditOverride record_scratch[GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE];
static u16 pending_record_count;
static u32 pending_record_crc;
static GrCustomEditMusicPreferences pending_music;
static bool pending_random_enabled;
static char pending_name[GR_CUSTOM_EDIT_NAME_LENGTH];
static char pending_copy_name[GR_CUSTOM_EDIT_NAME_LENGTH];
static u32 random_ids[MN_CUSTOM_CATALOG_CAPACITY];
static u8 random_enabled[MN_CUSTOM_CATALOG_CAPACITY];
static u16 random_count;
static bool random_needs_reload;
static u32 reorder_original[MN_CUSTOM_CATALOG_CAPACITY];
static u16 reorder_count;
static u32 reorder_id;
static bool reorder_active;
static bool reorder_restore;
/* Order commits are immediately visible. Keep a separate latest draft while
 * the card owns an immutable pending_order snapshot of an earlier commit. */
static u32 order_draft[MN_CUSTOM_CATALOG_CAPACITY];
static u16 order_draft_count;
static u16 order_delay;
static bool order_dirty;
static bool order_background;
static bool order_save_error;
static u32 order_save_count;
#define CATALOG_ORDER_SAVE_DELAY 30U
static s32 error;

static bool interactive(void)
{
    return status == MN_CUSTOM_CATALOG_READY ||
        (order_background && status != MN_CUSTOM_CATALOG_LOADING);
}

static bool order_matches(const u32* ids, u16 length)
{
    return saved_order_count == length &&
        memcmp(saved_order, ids, (u32) length * sizeof(ids[0])) == 0;
}

static s32 random_find(u32 id)
{
    u16 i;
    for (i = 0; i < random_count; i++) if (random_ids[i] == id) return i;
    return -1;
}

static bool random_value(u32 id)
{
    s32 index = random_find(id);
    if (transient) return true;
    return index >= 0 ? random_enabled[index] != 0 : grCustomEditCardRandomEnabled(id);
}

static bool random_key_is_skin(u32 id)
{
    u16 i;
    for (i = 0; i < MN_CUSTOM_CATALOG_ASSETS; ++i)
        if (id != 0 && assets[i].skin_random_key == id) return true;
    return false;
}

static void random_remove(u16 index)
{
    u16 i;
    for (i = index; i + 1U < random_count; i++) {
        random_ids[i] = random_ids[i + 1U];
        random_enabled[i] = random_enabled[i + 1U];
    }
    --random_count;
}

static void restore_reorder(void)
{
    u16 i, j;
    if (!reorder_restore && !reorder_active) return;
    if (count == reorder_count) {
        for (i = 0; i < count; i++) {
            for (j = 0; j < count; j++)
                if (entries[j].id == reorder_original[i]) break;
            if (j == count) break;
            unordered[i] = entries[j];
        }
        if (i == count) memcpy(entries, unordered, (u32) count * sizeof(entries[0]));
    }
    reorder_active = reorder_restore = false;
    focus_id = reorder_id;
    ++revision;
}

static bool identity_matches(const GrCustomEditCatalogEntry* copy,
                             const MnCustomStageCatalogAsset* asset)
{
    return copy->package_stage_id_hash == asset->identity.stage_id_hash &&
           copy->package_version == asset->identity.package_version &&
           copy->identity_version == asset->identity.identity_version &&
           memcmp(copy->package_sha1, asset->identity.package_sha1,
                  GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE) == 0;
}

static bool stage_record_fingerprint(u32 stage_id, u16* record_count, u32* crc)
{
    u16 i, j;
    u16 used = grCustomEditCardCopyStage(stage_id, record_scratch,
                                        GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE);
    if (used > GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE) return false;
    for (i = 0; i < used; ++i) record_scratch[i].stage_id_hash = 0;
    /* Old banks need not have canonical record ordering. Normalize both that
     * order and the target ID before comparing the source with its copy. */
    for (i = 1; i < used; ++i) {
        GrCustomEditOverride value = record_scratch[i];
        j = i;
        while (j != 0 && memcmp(&value, &record_scratch[j - 1], sizeof(value)) < 0) {
            record_scratch[j] = record_scratch[j - 1];
            --j;
        }
        record_scratch[j] = value;
    }
    *record_count = used;
    *crc = grCustomEditFormatCrc32(record_scratch, (u32) used * sizeof(record_scratch[0]));
    return true;
}

static bool pending_copy_committed(void)
{
    u16 i, record_count;
    u32 crc;
    GrCustomEditMusicPreferences music;
    char name[GR_CUSTOM_EDIT_NAME_LENGTH];
    for (i = 0; i < saved_count; ++i) {
        const GrCustomEditCatalogEntry* item = &saved[i];
        if (item->stage_id_hash == pending_new_id &&
            item->package_stage_id_hash == pending_base.stage_id_hash &&
            item->package_version == pending_base.package_version &&
            item->identity_version == pending_base.identity_version &&
            memcmp(item->package_sha1, pending_base.package_sha1,
                   GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE) == 0)
        {
            memset(&music, 0, sizeof(music));
            grCustomEditCardGetMusicPreferences(pending_new_id, &music);
            music.stage_id_hash = 0;
            grCustomEditCardGetStageName(pending_new_id, name);
            return strcmp(name, pending_copy_name) == 0 &&
                stage_record_fingerprint(pending_new_id, &record_count, &crc) &&
                record_count == pending_record_count && crc == pending_record_crc &&
                memcmp(&music, &pending_music, sizeof(music)) == 0 &&
                grCustomEditCardRandomEnabled(pending_new_id) == pending_random_enabled;
        }
    }
    return false;
}

static bool pending_delete_committed(void)
{
    u16 i;
    if (!grCustomEditCardRandomEnabled(pending_id) ||
        grCustomEditCardGetStageName(pending_id, NULL)) return false;
    for (i = 0; i < saved_count; ++i) {
        if (saved[i].stage_id_hash == pending_id) {
            return saved[i].package_stage_id_hash == pending_id &&
                   saved[i].identity_version == 0;
        }
    }
    /* A deleted packaged stage must have a tombstone; an absent derivative
     * needs no catalog row, even if its package is currently unavailable. */
    for (i = 0; i < MN_CUSTOM_CATALOG_ASSETS; ++i) {
        if (assets[i].identity.stage_id_hash == pending_id) return false;
    }
    return true;
}

static bool pending_name_committed(void)
{
    char name[GR_CUSTOM_EDIT_NAME_LENGTH];
    s32 index = mnCustomStageCatalogFind(pending_id);
    if (index < 0 || !entries[index].editable) return false;
    grCustomEditCardGetStageName(pending_id, name);
    return strcmp(name, pending_name) == 0;
}

static bool pending_order_committed(void)
{
    return order_matches(pending_order, pending_order_count);
}

static bool seed_deleted(u32 id)
{
    u16 i;
    for (i = 0; i < saved_count; ++i) {
        if (saved[i].stage_id_hash == id &&
            saved[i].package_stage_id_hash == id &&
            saved[i].identity_version == 0)
        {
            return true;
        }
    }
    return false;
}

static void add_entry(u16* used, u16 asset_index, u32 id, bool copy)
{
    MnCustomStageCatalogEntry* entry;
    const MnCustomStageCatalogAsset* asset = &assets[asset_index];
    char name[GR_CUSTOM_EDIT_NAME_LENGTH];
    if (*used >= MN_CUSTOM_CATALOG_CAPACITY) return;
    entry = &unordered[(*used)++];
    memset(entry, 0, sizeof(*entry));
    entry->id = id;
    entry->asset = asset_index;
    entry->protected_template = !copy && asset->protected_template;
    entry->folder = copy || (asset->editable && !asset->protected_template) ?
        MN_CUSTOM_FOLDER_CUSTOM : asset->folder;
    if (entry->folder >= MN_CUSTOM_FOLDER_COUNT)
        entry->folder = MN_CUSTOM_FOLDER_CUSTOM;
    entry->editable = asset->editable && !entry->protected_template;
    entry->deletable = entry->editable;
    entry->random_enabled = random_value(id);
    entry->duplicate_asset = (copy || asset->editable) ? asset_index :
        (asset->protected_template ? asset->duplicate_asset : MN_CUSTOM_CATALOG_NO_ASSET);
    entry->duplicatable = entry->duplicate_asset < MN_CUSTOM_CATALOG_ASSETS &&
        assets[entry->duplicate_asset].editable;
    if (copy) {
        /* Keep the complete stable copy serial visible in the fixed label. */
        sprintf(entry->name, "%.23s Copy %lu", asset->name, (unsigned long) id);
    } else {
        memcpy(entry->name, asset->name, sizeof(asset->name));
        entry->name[sizeof(asset->name)] = '\0';
    }
    if (!transient && entry->editable && grCustomEditCardGetStageName(id, name))
        memcpy(entry->name, name, GR_CUSTOM_EDIT_NAME_LENGTH);
}

static void rebuild(void)
{
    u16 i, j, used = 0, view_count = saved_order_count;
    u32 preview_order[MN_CUSTOM_CATALOG_CAPACITY];
    const u32* view_order = saved_order;
    u8 taken[MN_CUSTOM_CATALOG_CAPACITY];
    if (reorder_active) {
        view_count = count;
        for (i = 0; i < count; ++i) preview_order[i] = entries[i].id;
        view_order = preview_order;
    } else if (order_dirty) {
        view_count = order_draft_count;
        view_order = order_draft;
    }
    memset(taken, 0, sizeof(taken));
    /* Defaults are neutral originals, authored stages/copies, then imports.
     * A stored user order remains authoritative below. */
    for (i = 0; i < MN_CUSTOM_CATALOG_ASSETS; ++i)
        if (assets[i].visible && assets[i].identity.stage_id_hash &&
            assets[i].protected_template)
            add_entry(&used, i, assets[i].identity.stage_id_hash, false);
    for (i = 0; i < MN_CUSTOM_CATALOG_ASSETS; ++i)
        if (assets[i].visible && assets[i].identity.stage_id_hash &&
            assets[i].editable && !assets[i].protected_template &&
            !seed_deleted(assets[i].identity.stage_id_hash))
            add_entry(&used, i, assets[i].identity.stage_id_hash, false);
    for (i = 0; i < saved_count; ++i) {
        if (saved[i].stage_id_hash == saved[i].package_stage_id_hash) continue;
        for (j = 0; j < MN_CUSTOM_CATALOG_ASSETS; ++j) {
            if (assets[j].editable && identity_matches(&saved[i], &assets[j])) {
                add_entry(&used, j, saved[i].stage_id_hash, true);
                break;
            }
        }
    }
    for (i = 0; i < MN_CUSTOM_CATALOG_ASSETS; ++i)
        if (assets[i].visible && assets[i].identity.stage_id_hash &&
            !assets[i].editable && !assets[i].protected_template)
            add_entry(&used, i, assets[i].identity.stage_id_hash, false);
    count = 0;
    for (i = 0; i < view_count; ++i) {
        for (j = 0; j < used; ++j) {
            if (!taken[j] && unordered[j].id == view_order[i]) {
                entries[count++] = unordered[j];
                taken[j] = 1;
                break;
            }
        }
    }
    for (j = 0; j < used; ++j) {
        if (!taken[j]) entries[count++] = unordered[j];
    }
    ++revision;
}

static bool read_store(void)
{
    u16 i;
    saved_count = grCustomEditCardCopyCatalog(saved, GR_CUSTOM_EDIT_MAX_CATALOG);
    saved_order_count = grCustomEditCardCopyCatalogOrder(
        saved_order, GR_CUSTOM_EDIT_MAX_CATALOG_ORDER);
    if (saved_count > GR_CUSTOM_EDIT_MAX_CATALOG ||
        saved_order_count > GR_CUSTOM_EDIT_MAX_CATALOG_ORDER)
    {
        saved_count = saved_order_count = 0;
        error = GR_CUSTOM_EDIT_CARD_LIMIT;
        status = MN_CUSTOM_CATALOG_ERROR;
        return false;
    }
    if (order_dirty && order_matches(order_draft, order_draft_count))
        order_dirty = false;
    rebuild();
    for (i = 0; i < MN_CUSTOM_CATALOG_ASSETS; ++i)
        skin_random_enabled[i] = random_value(assets[i].skin_random_key);
    /* A successful fresh read acknowledges matching draft values, including
     * an uncertain write that already committed. Only explicit ID deltas are
     * retained, so external changes to other IDs are never overwritten. A
     * stage removed on card must not be resurrected as an orphan exclusion. */
    for (i = 0; i < random_count;) {
        if ((!random_key_is_skin(random_ids[i]) &&
             mnCustomStageCatalogFind(random_ids[i]) < 0) ||
            grCustomEditCardRandomEnabled(random_ids[i]) == (random_enabled[i] != 0))
            random_remove(i);
        else i++;
    }
    random_needs_reload = false;
    return true;
}

static void current_order(void)
{
    u16 i;
    pending_order_count = count;
    for (i = 0; i < count; ++i) pending_order[i] = entries[i].id;
}

static u16 duplicate_insertion(void)
{
    u16 i, insertion = 0;
    u8 last_group = 0;
    if (!pending_template) return 0xFFFFU;
    for (i = 0; i < count; i++) {
        u8 group = entries[i].protected_template ? 0 : (entries[i].editable ? 1 : 2);
        /* Respect a manually interleaved order: leave the copy adjacent. */
        if (group < last_group) return 0xFFFFU;
        last_group = group;
        if (group < 2) insertion = i + 1U;
    }
    return insertion;
}

static bool submit(void)
{
    bool started = false;
    if (random_needs_reload) {
        if (!grCustomEditCardInit() || !grCustomEditCardBeginLoad(0)) {
            status = MN_CUSTOM_CATALOG_ERROR;
            error = grCustomEditCardGetResult();
            if (!order_dirty) restore_reorder();
            return false;
        }
        retry_after_load = 1;
        status = MN_CUSTOM_CATALOG_LOADING;
        return true;
    }
    if (pending_operation == CATALOG_DUPLICATE) {
        if (pending_template) {
            pending_record_count = 0;
            pending_record_crc = grCustomEditFormatCrc32(record_scratch, 0);
        } else if (!stage_record_fingerprint(pending_id, &pending_record_count, &pending_record_crc)) {
            status = MN_CUSTOM_CATALOG_ERROR;
            error = GR_CUSTOM_EDIT_CARD_LIMIT;
            return false;
        }
        memset(&pending_music, 0, sizeof(pending_music));
        grCustomEditCardGetMusicPreferences(pending_id, &pending_music);
        pending_music.stage_id_hash = 0;
        pending_random_enabled = random_value(pending_id);
        grCustomEditCardGetStageName(pending_id, pending_copy_name);
        started = grCustomEditCardBeginDuplicateAt(0, pending_id,
            &pending_base, pending_order, pending_order_count, &pending_new_id,
            !pending_template, pending_random_enabled, duplicate_insertion());
        if (started) {
            char source_name[GR_CUSTOM_EDIT_NAME_LENGTH];
            memcpy(source_name, pending_copy_name, sizeof(source_name));
            grCustomEditFormatCopyName(source_name, pending_new_id, pending_copy_name);
        }
    } else if (pending_operation == CATALOG_DELETE) {
        started = grCustomEditCardBeginDeleteCatalogStage(0, pending_id,
            pending_order, pending_order_count);
    } else if (pending_operation == CATALOG_MOVE) {
        started = grCustomEditCardBeginReorderCatalog(0, pending_order,
                                                     pending_order_count);
        if (started) ++order_save_count;
    } else if (pending_operation == CATALOG_RENAME) {
        s32 index = mnCustomStageCatalogFind(pending_id);
        if (index < 0 || !entries[index].editable) {
            status = MN_CUSTOM_CATALOG_ERROR;
            error = GR_CUSTOM_EDIT_CARD_STALE;
            return false;
        }
        started = grCustomEditCardBeginSaveStageName(0, pending_id, pending_name);
    } else if (pending_operation == CATALOG_RANDOM) {
        if (!random_count) {
            pending_operation = CATALOG_NONE;
            status = MN_CUSTOM_CATALOG_READY;
            error = GR_CUSTOM_EDIT_CARD_OK;
            return true;
        }
        started = grCustomEditCardBeginSetRandomBatch(0, random_ids,
                                                     random_enabled, random_count);
    }
    if (started) {
        status = MN_CUSTOM_CATALOG_SAVING;
        error = GR_CUSTOM_EDIT_CARD_OK;
    } else {
        status = MN_CUSTOM_CATALOG_ERROR;
        error = grCustomEditCardGetResult();
        if (order_background) order_save_error = true;
        if (!order_dirty) restore_reorder();
    }
    return started;
}

void mnCustomStageCatalogReset(void)
{
    memset(assets, 0, sizeof(assets));
    count = saved_count = saved_order_count = pending_order_count = 0;
    status = MN_CUSTOM_CATALOG_IDLE;
    transient = false;
    pending_operation = CATALOG_NONE;
    retry_after_load = 0;
    pending_template = 0;
    pending_id = pending_new_id = focus_id = 0;
    pending_record_count = 0;
    pending_record_crc = 0;
    memset(&pending_music, 0, sizeof(pending_music));
    pending_random_enabled = true;
    memset(pending_name, 0, sizeof(pending_name));
    memset(pending_copy_name, 0, sizeof(pending_copy_name));
    random_count = 0;
    random_needs_reload = false;
    reorder_count = 0;
    reorder_id = 0;
    reorder_active = reorder_restore = false;
    order_draft_count = order_delay = 0;
    order_dirty = order_background = order_save_error = false;
    order_save_count = 0;
    error = 0;
    ++revision;
}

void mnCustomStageCatalogSetAsset(u16 index,
    const MnCustomStageCatalogAsset* asset)
{
    if (index < MN_CUSTOM_CATALOG_ASSETS && asset != NULL) {
        assets[index] = *asset;
        skin_random_enabled[index] = 1;
        assets[index].name[sizeof(assets[index].name) - 1] = '\0';
    }
}

bool mnCustomStageCatalogBegin(void)
{
    if (mnCustomStageCatalogOrderPending()) return false;
    mnCustomStageCatalogCancelReorder();
    /* A normal re-read must preserve the currently hovered stage, not a
     * duplicate/move destination from an earlier manager transaction. */
    focus_id = 0;
    transient = grCustomTestLaunchIsActive();
    if (transient) {
        /* Test the installed web assets independently of card copies,
         * tombstones and ordering, without changing the saved catalog. */
        saved_count = saved_order_count = random_count = 0;
        random_needs_reload = false;
        pending_operation = CATALOG_NONE;
        retry_after_load = 0;
        rebuild();
        status = MN_CUSTOM_CATALOG_READY;
        error = GR_CUSTOM_EDIT_CARD_OK;
        return true;
    }
    rebuild();
    if (!grCustomEditCardInit() || !grCustomEditCardBeginLoad(0)) {
        status = MN_CUSTOM_CATALOG_ERROR;
        error = grCustomEditCardGetResult();
        return false;
    }
    status = MN_CUSTOM_CATALOG_LOADING;
    return true;
}

void mnCustomStageCatalogPump(void)
{
    u8 completed;
    bool background;
    if (status == MN_CUSTOM_CATALOG_READY && order_dirty &&
        !reorder_active && !order_save_error) {
        if (order_delay) --order_delay;
        else {
            memcpy(pending_order, order_draft, (u32) order_draft_count * sizeof(u32));
            pending_order_count = order_draft_count;
            pending_operation = CATALOG_MOVE;
            order_background = true;
            submit();
        }
        return;
    }
    if (status != MN_CUSTOM_CATALOG_LOADING && status != MN_CUSTOM_CATALOG_SAVING) return;
    grCustomEditCardPump();
    if (grCustomEditCardIsBusy()) return;
    completed = status;
    background = order_background;
    error = grCustomEditCardGetResult();
    if (error != GR_CUSTOM_EDIT_CARD_OK) {
        status = MN_CUSTOM_CATALOG_ERROR;
        if (order_background) order_save_error = true;
        if (!order_dirty) restore_reorder();
        return;
    }
    if (!read_store()) {
        if (order_background) order_save_error = true;
        if (!order_dirty) restore_reorder();
        return;
    }
    status = MN_CUSTOM_CATALOG_READY;
    if (completed == MN_CUSTOM_CATALOG_SAVING) {
        if (pending_operation == CATALOG_DUPLICATE) focus_id = pending_new_id;
        pending_operation = CATALOG_NONE;
        reorder_restore = false;
        order_background = order_save_error = false;
        /* Completion must not pull hover back to the previously moved tile. */
        if (background) focus_id = reorder_active ? reorder_id : 0;
    } else if (retry_after_load) {
        retry_after_load = 0;
        /* An uncertain write may already have committed. Do not duplicate
         * that copy a second time after re-reading its valid bank. */
        if (pending_operation == CATALOG_DUPLICATE && pending_new_id != 0 &&
            pending_copy_committed())
        {
            focus_id = pending_new_id;
            pending_operation = CATALOG_NONE;
        } else if (pending_operation == CATALOG_DELETE &&
                   pending_delete_committed())
        {
            pending_operation = CATALOG_NONE;
        } else if (pending_operation == CATALOG_RENAME && pending_name_committed()) {
            pending_operation = CATALOG_NONE;
        } else if (pending_operation == CATALOG_RANDOM && !random_count)
        {
            pending_operation = CATALOG_NONE;
        } else if (pending_operation == CATALOG_MOVE && pending_order_committed()) {
            pending_operation = CATALOG_NONE;
            reorder_restore = false;
            order_background = order_save_error = false;
        } else if (pending_operation != CATALOG_NONE) {
            if (pending_operation == CATALOG_MOVE) {
                u16 i;
                for (i = 0; i < pending_order_count; ++i) {
                    if (mnCustomStageCatalogFind(pending_order[i]) < 0) break;
                }
                if (i != pending_order_count || count != pending_order_count) {
                    pending_operation = CATALOG_NONE;
                    order_dirty = order_background = order_save_error = false;
                    status = MN_CUSTOM_CATALOG_ERROR;
                    error = GR_CUSTOM_EDIT_CARD_STALE;
                    return;
                }
            } else {
                current_order();
            }
            submit();
        }
    }
}

bool mnCustomStageCatalogShutdown(void)
{
    /* The UI must flush at the boundary and wait for success. Keep the draft
     * authoritative if a caller attempts to leave early or after an error. */
    if (mnCustomStageCatalogDirty() || mnCustomStageCatalogBusy()) return false;
    mnCustomStageCatalogCancelReorder();
    if (transient) {
        transient = false;
        status = MN_CUSTOM_CATALOG_IDLE;
        return true;
    }
    if (!grCustomEditCardShutdown()) return false;
    status = MN_CUSTOM_CATALOG_IDLE;
    return true;
}

bool mnCustomStageCatalogRetry(void)
{
    if (transient || status != MN_CUSTOM_CATALOG_ERROR) return false;
    if (order_dirty && pending_operation == CATALOG_MOVE) {
        memcpy(pending_order, order_draft, (u32) order_draft_count * sizeof(u32));
        pending_order_count = order_draft_count;
    }
    order_background = false;
    if (!grCustomEditCardInit() || !grCustomEditCardBeginLoad(0)) {
        error = grCustomEditCardGetResult();
        return false;
    }
    retry_after_load = pending_operation != CATALOG_NONE;
    status = MN_CUSTOM_CATALOG_LOADING;
    return true;
}

bool mnCustomStageCatalogCanDuplicateAsset(u16 asset_index)
{
    const MnCustomStageCatalogAsset* asset;
    if (asset_index >= MN_CUSTOM_CATALOG_ASSETS) return false;
    asset = &assets[asset_index];
    return asset->editable || (asset->protected_template &&
        asset->duplicate_asset < MN_CUSTOM_CATALOG_ASSETS &&
        assets[asset->duplicate_asset].editable);
}

bool mnCustomStageCatalogDuplicateAsset(u16 index, u16 asset_index)
{
    const MnCustomStageCatalogEntry* entry = mnCustomStageCatalogGet(index);
    const MnCustomStageCatalogAsset* asset;
    u16 duplicate_asset;
    if (transient || status != MN_CUSTOM_CATALOG_READY || mnCustomStageCatalogOrderPending() || reorder_active || entry == NULL ||
        !mnCustomStageCatalogCanDuplicateAsset(asset_index) ||
        count >= MN_CUSTOM_CATALOG_CAPACITY) return false;
    asset = &assets[asset_index];
    /* Only the menu's resolved hidden variant may replace a visible original.
     * Editable copies always duplicate their own package and saved geometry. */
    if (asset_index != entry->asset && (entry->editable || asset->visible ||
        !asset->protected_template || asset->editable)) return false;
    duplicate_asset = asset->editable ? asset_index : asset->duplicate_asset;
    current_order();
    pending_operation = CATALOG_DUPLICATE;
    pending_id = entry->id;
    pending_new_id = 0;
    pending_template = !entry->editable && asset->protected_template;
    pending_base = assets[duplicate_asset].identity;
    focus_id = entry->id;
    return submit();
}

bool mnCustomStageCatalogDuplicate(u16 index)
{
    const MnCustomStageCatalogEntry* entry = mnCustomStageCatalogGet(index);
    return entry != NULL && mnCustomStageCatalogDuplicateAsset(index, entry->asset);
}

bool mnCustomStageCatalogDelete(u16 index)
{
    const MnCustomStageCatalogEntry* entry = mnCustomStageCatalogGet(index);
    if (transient || status != MN_CUSTOM_CATALOG_READY || mnCustomStageCatalogOrderPending() || reorder_active || entry == NULL ||
        !entry->deletable) return false;
    current_order();
    pending_operation = CATALOG_DELETE;
    pending_id = entry->id;
    focus_id = index + 1 < count ? entries[index + 1].id :
               (index > 0 ? entries[index - 1].id : 0);
    return submit();
}

bool mnCustomStageCatalogRename(u16 index, const char* name)
{
    char current[GR_CUSTOM_EDIT_NAME_LENGTH];
    bool has_name;
    const MnCustomStageCatalogEntry* entry = mnCustomStageCatalogGet(index);
    if (transient || status != MN_CUSTOM_CATALOG_READY || mnCustomStageCatalogOrderPending() || reorder_active || entry == NULL ||
        !entry->editable || !grCustomEditFormatNameValid(name)) return false;
    has_name = grCustomEditCardGetStageName(entry->id, current);
    if (strcmp(current, name) == 0 || (!has_name && strcmp(entry->name, name) == 0))
        return true;
    memset(pending_name, 0, sizeof(pending_name));
    memcpy(pending_name, name, strlen(name));
    pending_id = focus_id = entry->id;
    pending_operation = CATALOG_RENAME;
    return submit();
}

bool mnCustomStageCatalogMove(u16 index, s32 direction)
{
    s32 other = mnCustomStageCatalogFolderStep(index, direction);
    u32 id;
    if (transient || status != MN_CUSTOM_CATALOG_READY || mnCustomStageCatalogOrderPending() || reorder_active || index >= count ||
        (direction != -1 && direction != 1) || other < 0 || other >= count || other == index)
        return false;
    current_order();
    id = pending_order[index];
    pending_order[index] = pending_order[other];
    pending_order[other] = id;
    pending_id = focus_id = id;
    pending_operation = CATALOG_MOVE;
    return submit();
}

bool mnCustomStageCatalogBeginReorder(u16 index)
{
    u16 i;
    if (transient || !interactive() || reorder_active || index >= count)
        return false;
    reorder_count = count;
    for (i = 0; i < count; i++) reorder_original[i] = entries[i].id;
    /* Grabbing does not change the view. Request focus only when a preview,
     * commit or cancel actually publishes a revision. */
    reorder_id = entries[index].id;
    reorder_active = true;
    reorder_restore = false;
    return true;
}

bool mnCustomStageCatalogPreviewReorder(u16 target_index)
{
    MnCustomStageCatalogEntry value;
    s32 from;
    u16 i;
    if (!reorder_active || !interactive() || target_index >= count)
        return false;
    from = mnCustomStageCatalogFind(reorder_id);
    if (from < 0 || entries[from].folder != entries[target_index].folder) return false;
    if (from == target_index) return true;
    value = entries[from];
    if (from < target_index) {
        for (i = (u16) from; i < target_index; i++) entries[i] = entries[i + 1U];
    } else {
        for (i = (u16) from; i > target_index; i--) entries[i] = entries[i - 1U];
    }
    entries[target_index] = value;
    focus_id = reorder_id;
    ++revision;
    return true;
}

bool mnCustomStageCatalogCommitReorder(void)
{
    u16 i;
    if (!reorder_active || !interactive()) return false;
    for (i = 0; i < count; i++)
        if (entries[i].id != reorder_original[i]) break;
    reorder_active = reorder_restore = false;
    if (i == count) return true;
    order_draft_count = count;
    for (i = 0; i < count; ++i) order_draft[i] = entries[i].id;
    order_dirty = order_background || random_needs_reload ||
        !order_matches(order_draft, order_draft_count);
    order_delay = CATALOG_ORDER_SAVE_DELAY;
    focus_id = reorder_id;
    ++revision;
    return true;
}

void mnCustomStageCatalogCancelReorder(void)
{
    if (reorder_active) restore_reorder();
}

bool mnCustomStageCatalogReorderActive(void) { return reorder_active; }
s32 mnCustomStageCatalogReorderIndex(void)
{ return reorder_active ? mnCustomStageCatalogFind(reorder_id) : -1; }

bool mnCustomStageCatalogRandomEnabled(u16 index)
{ return index < count && entries[index].random_enabled; }

static bool set_random_value(u32 id, bool enabled)
{
    s32 draft;
    if (!id || transient || !interactive() || reorder_active)
        return false;
    draft = random_find(id);
    if (!random_needs_reload && enabled == grCustomEditCardRandomEnabled(id)) {
        if (draft >= 0) random_remove((u16) draft);
    } else {
        if (draft < 0) {
            if (random_count == MN_CUSTOM_CATALOG_CAPACITY) return false;
            draft = random_count++;
            random_ids[draft] = id;
        }
        random_enabled[draft] = enabled;
    }
    ++revision;
    return true;
}

bool mnCustomStageCatalogToggleRandom(u16 index)
{
    bool enabled;
    if (index >= count) return false;
    enabled = !entries[index].random_enabled;
    if (!set_random_value(entries[index].id, enabled)) return false;
    entries[index].random_enabled = enabled;
    focus_id = entries[index].id;
    return true;
}

bool mnCustomStageCatalogSkinRandomEnabled(u16 asset)
{
    return asset < MN_CUSTOM_CATALOG_ASSETS &&
        assets[asset].skin_random_key != 0 && skin_random_enabled[asset] != 0;
}

bool mnCustomStageCatalogSetSkinRandom(u16 asset, bool enabled)
{
    if (asset >= MN_CUSTOM_CATALOG_ASSETS ||
        !set_random_value(assets[asset].skin_random_key, enabled)) return false;
    skin_random_enabled[asset] = enabled;
    return true;
}

bool mnCustomStageCatalogSetAllRandom(bool enabled)
{
    u16 i, needed = 0;
    if (transient || !interactive() || reorder_active) return false;
    /* All stages affects only logical stages. Keep appearance deltas intact,
     * and preflight capacity before changing either draft or visible state. */
    for (i = 0; i < random_count; ++i)
        if (random_key_is_skin(random_ids[i])) ++needed;
    for (i = 0; i < count; ++i)
        if (random_needs_reload || grCustomEditCardRandomEnabled(entries[i].id) != enabled)
            ++needed;
    if (needed > MN_CUSTOM_CATALOG_CAPACITY) return false;
    for (i = 0; i < random_count;)
        if (!random_key_is_skin(random_ids[i])) random_remove(i);
        else ++i;
    for (i = 0; i < count; i++) {
        if (random_needs_reload || grCustomEditCardRandomEnabled(entries[i].id) != enabled) {
            random_ids[random_count] = entries[i].id;
            random_enabled[random_count++] = enabled;
        }
        entries[i].random_enabled = enabled;
    }
    ++revision;
    return true;
}

bool mnCustomStageCatalogToggleAllRandom(void)
{
    return mnCustomStageCatalogSetAllRandom(mnCustomStageCatalogRandomCount() == 0);
}

bool mnCustomStageCatalogRandomDirty(void) { return random_count != 0; }
bool mnCustomStageCatalogOrderPending(void) { return order_dirty || order_background; }
bool mnCustomStageCatalogOrderSaving(void)
{ return order_background && status == MN_CUSTOM_CATALOG_SAVING; }
bool mnCustomStageCatalogOrderSaveError(void) { return order_save_error; }
u32 mnCustomStageCatalogOrderSaveCount(void) { return order_save_count; }
bool mnCustomStageCatalogDirty(void)
{ return random_count != 0 || mnCustomStageCatalogOrderPending(); }

bool mnCustomStageCatalogFlushRandom(void)
{
    if (transient || reorder_active) return false;
    if (order_background && status == MN_CUSTOM_CATALOG_SAVING) return true;
    if (status != MN_CUSTOM_CATALOG_READY) return false;
    if (order_dirty) {
        memcpy(pending_order, order_draft, (u32) order_draft_count * sizeof(u32));
        pending_order_count = order_draft_count;
        pending_operation = CATALOG_MOVE;
    } else if (random_count) pending_operation = CATALOG_RANDOM;
    else return true;
    return submit();
}

bool mnCustomStageCatalogCancelRandomFlush(void)
{
    if (status != MN_CUSTOM_CATALOG_ERROR ||
        (pending_operation != CATALOG_RANDOM && !(pending_operation == CATALOG_MOVE && order_dirty)))
        return false;
    /* The failed write may have reached the card. Keep subsequent choices as
     * explicit intent until a fresh read, even if they match the stale cache. */
    random_needs_reload = true;
    order_background = false;
    pending_operation = CATALOG_NONE;
    retry_after_load = 0;
    error = GR_CUSTOM_EDIT_CARD_OK;
    status = MN_CUSTOM_CATALOG_READY;
    return true;
}

u16 mnCustomStageCatalogRandomCount(void)
{
    u16 i, enabled = 0;
    for (i = 0; i < count; i++) if (entries[i].random_enabled) enabled++;
    return enabled;
}

s32 mnCustomStageCatalogRandomIndex(u32 roll)
{
    u16 i, enabled = mnCustomStageCatalogRandomCount();
    if (transient || !interactive() || reorder_active || !enabled) return -1;
    roll %= enabled;
    for (i = 0; i < count; i++) {
        if (entries[i].random_enabled && roll-- == 0) return i;
    }
    return -1;
}

/* A folder's ordered subsequence follows the saved identity order. No padded
 * entries are inserted into the catalog, card, random pool or asset tables. */
u16 mnCustomStageCatalogFolderCount(u8 folder)
{
    u16 i, result = 0;
    for (i = 0; i < count; ++i) if (entries[i].folder == folder) ++result;
    return result;
}

const char* mnCustomStageCatalogFolderName(u8 folder)
{
    static const char* names[MN_CUSTOM_FOLDER_COUNT] = {
        "Original Neutrals", "Custom", "Akaneia", "Beyond Melee",
        "ACE Build", "Project RS", "Terminal"
    };
    return folder < MN_CUSTOM_FOLDER_COUNT ? names[folder] : "Stages";
}

static u16 folder_pages(u8 folder, u16 slots)
{
    u16 used = mnCustomStageCatalogFolderCount(folder);
    if (!slots) return 0;
    if (!used) return folder == MN_CUSTOM_FOLDER_CUSTOM ? 1 : 0;
    return (used + slots - 1U) / slots;
}

u16 mnCustomStageCatalogPageCount(u16 slots)
{
    u16 pages = 0;
    u8 folder;
    for (folder = 0; folder < MN_CUSTOM_FOLDER_COUNT; ++folder)
        pages += folder_pages(folder, slots);
    return pages;
}

s32 mnCustomStageCatalogPageFolder(u16 page, u16 slots)
{
    u8 folder;
    u16 pages;
    for (folder = 0; folder < MN_CUSTOM_FOLDER_COUNT; ++folder) {
        pages = folder_pages(folder, slots);
        if (page < pages) return folder;
        page -= pages;
    }
    return -1;
}

s32 mnCustomStageCatalogIndexAt(u16 page, u16 slot, u16 slots)
{
    u8 folder;
    u16 pages, i, ordinal;
    if (!slots || slot >= slots) return -1;
    for (folder = 0; folder < MN_CUSTOM_FOLDER_COUNT; ++folder) {
        pages = folder_pages(folder, slots);
        if (page < pages) {
            ordinal = page * slots + slot;
            for (i = 0; i < count; ++i) {
                if (entries[i].folder != folder) continue;
                if (!ordinal) return i;
                --ordinal;
            }
            return -1;
        }
        page -= pages;
    }
    return -1;
}

s32 mnCustomStageCatalogPageForIndex(u16 index, u16 slots)
{
    u16 i, page = 0, ordinal = 0;
    u8 folder;
    if (index >= count || !slots) return -1;
    folder = entries[index].folder;
    for (i = 0; i < folder; ++i) page += folder_pages(i, slots);
    for (i = 0; i < index; ++i) if (entries[i].folder == folder) ++ordinal;
    return page + ordinal / slots;
}

s32 mnCustomStageCatalogSlotForIndex(u16 index, u16 slots)
{
    u16 i, ordinal = 0;
    if (index >= count || !slots) return -1;
    for (i = 0; i < index; ++i)
        if (entries[i].folder == entries[index].folder) ++ordinal;
    return ordinal % slots;
}

s32 mnCustomStageCatalogFolderStep(u16 index, s32 direction)
{
    s32 next = index, result = index;
    s32 step = direction < 0 ? -1 : 1;
    if (index >= count) return -1;
    while (direction != 0) {
        next += step;
        if (next < 0 || next >= count) break;
        if (entries[next].folder != entries[index].folder) continue;
        result = next;
        direction -= step;
    }
    return result;
}

/* Caller supplies room for the longest folder name plus a page fraction. */
void mnCustomStageCatalogPageLabel(u16 page, u16 slots, char* label)
{
    u8 folder;
    u16 pages;
    for (folder = 0; folder < MN_CUSTOM_FOLDER_COUNT; ++folder) {
        pages = folder_pages(folder, slots);
        if (page < pages) {
            if (pages > 1) sprintf(label, "%s %u/%u",
                mnCustomStageCatalogFolderName(folder), page + 1U, pages);
            else strcpy(label, mnCustomStageCatalogFolderName(folder));
            return;
        }
        page -= pages;
    }
    strcpy(label, "Stages");
}

u16 mnCustomStageCatalogCount(void) { return count; }
const MnCustomStageCatalogEntry* mnCustomStageCatalogGet(u16 index)
{ return index < count ? &entries[index] : NULL; }
s32 mnCustomStageCatalogFind(u32 id)
{
    u16 i;
    for (i = 0; i < count; ++i) if (entries[i].id == id) return i;
    return -1;
}
u8 mnCustomStageCatalogStatus(void) { return status; }
u32 mnCustomStageCatalogRevision(void) { return revision; }
u32 mnCustomStageCatalogFocusId(void) { return focus_id; }
u32 mnCustomStageCatalogTakeFocusId(void)
{
    u32 id = focus_id;
    focus_id = 0;
    return id;
}
s32 mnCustomStageCatalogError(void) { return error; }
bool mnCustomStageCatalogBusy(void)
{ return status == MN_CUSTOM_CATALOG_LOADING ||
    (status == MN_CUSTOM_CATALOG_SAVING && !order_background); }
#endif
