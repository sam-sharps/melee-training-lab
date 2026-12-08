#include <melee/gr/grcustomeditformat.h>

#if MELEE_STAGE_BUILDER_MOD

#include <string.h>
#include <stdio.h>

#define GR_CUSTOM_EDIT_HEADER_MAGIC_OFFSET 0U
#define GR_CUSTOM_EDIT_HEADER_VERSION_OFFSET 4U
#define GR_CUSTOM_EDIT_HEADER_SIZE_OFFSET 6U
#define GR_CUSTOM_EDIT_HEADER_GENERATION_OFFSET 8U
#define GR_CUSTOM_EDIT_HEADER_BANK_SIZE_OFFSET 12U
#define GR_CUSTOM_EDIT_HEADER_PAYLOAD_SIZE_OFFSET 16U
#define GR_CUSTOM_EDIT_HEADER_RECORD_COUNT_OFFSET 20U
#define GR_CUSTOM_EDIT_HEADER_STAGE_COUNT_OFFSET 22U
#define GR_CUSTOM_EDIT_HEADER_RECORD_SIZE_OFFSET 24U
#define GR_CUSTOM_EDIT_HEADER_FLAGS_OFFSET 26U
#define GR_CUSTOM_EDIT_HEADER_PAYLOAD_CRC_OFFSET 28U
#define GR_CUSTOM_EDIT_HEADER_CRC_OFFSET 32U
#define GR_CUSTOM_EDIT_HEADER_FAVORITE_COUNT_OFFSET 36U
#define GR_CUSTOM_EDIT_HEADER_CATALOG_COUNT_OFFSET 38U
#define GR_CUSTOM_EDIT_HEADER_ORDER_COUNT_OFFSET 40U
#define GR_CUSTOM_EDIT_HEADER_COLLISION_COUNT_OFFSET 42U
#define GR_CUSTOM_EDIT_HEADER_NEXT_CATALOG_ID_OFFSET 44U
#define GR_CUSTOM_EDIT_HEADER_MUSIC_COUNT_OFFSET 48U
#define GR_CUSTOM_EDIT_HEADER_RANDOM_COUNT_OFFSET 50U
#define GR_CUSTOM_EDIT_HEADER_NAME_COUNT_OFFSET 52U
#define GR_CUSTOM_EDIT_HEADER_MOTION_COUNT_OFFSET 54U
#define GR_CUSTOM_EDIT_HEADER_MOTION_SIZE_OFFSET 56U
#define GR_CUSTOM_EDIT_HEADER_SHAPE_COUNT_OFFSET 58U
#define GR_CUSTOM_EDIT_HEADER_SHAPE_BYTES_OFFSET 60U

#define GR_CUSTOM_EDIT_RECORD_STAGE_OFFSET 0U
#define GR_CUSTOM_EDIT_RECORD_COMPONENT_OFFSET 4U
#define GR_CUSTOM_EDIT_RECORD_PROTOTYPE_STAGE_OFFSET 8U
#define GR_CUSTOM_EDIT_RECORD_PROTOTYPE_COMPONENT_OFFSET 12U
#define GR_CUSTOM_EDIT_RECORD_PROPERTY_MASK_OFFSET 16U
#define GR_CUSTOM_EDIT_RECORD_PROPERTY_VALUES_OFFSET 20U
#define GR_CUSTOM_EDIT_RECORD_X_OFFSET 24U
#define GR_CUSTOM_EDIT_RECORD_Y_OFFSET 28U
#define GR_CUSTOM_EDIT_RECORD_ROTATION_OFFSET 32U
#define GR_CUSTOM_EDIT_RECORD_SCALE_X_OFFSET 36U
#define GR_CUSTOM_EDIT_RECORD_SCALE_Y_OFFSET 40U
#define GR_CUSTOM_EDIT_RECORD_MATERIAL_OFFSET 44U
#define GR_CUSTOM_EDIT_RECORD_TRACTION_OFFSET 46U
#define GR_CUSTOM_EDIT_RECORD_LAYER_OFFSET 48U
#define GR_CUSTOM_EDIT_RECORD_DUPLICATE_OFFSET 50U
#define GR_CUSTOM_EDIT_RECORD_RESERVED_OFFSET 52U
#define GR_CUSTOM_EDIT_RECORD_BASE_PACKAGE_VERSION_OFFSET 56U
#define GR_CUSTOM_EDIT_RECORD_BASE_IDENTITY_VERSION_OFFSET 58U
#define GR_CUSTOM_EDIT_RECORD_BASE_PACKAGE_SHA1_OFFSET 60U

typedef union GrCustomEditFloatBits {
    f32 value;
    u32 bits;
} GrCustomEditFloatBits;

STATIC_ASSERT(sizeof(GrCustomEditMotion) == 40U);
STATIC_ASSERT(sizeof(GrCustomEditOverride) == GR_CUSTOM_EDIT_RECORD_SIZE + 40U + sizeof(GrCustomEditShape) + sizeof(GrCustomEditCollisionKinds));
STATIC_ASSERT(sizeof(GrCustomEditStoredOverride) == GR_CUSTOM_EDIT_OVERRIDE_PREFIX_SIZE + 8U);
STATIC_ASSERT(sizeof(GrCustomEditCatalogEntry) == GR_CUSTOM_EDIT_CATALOG_ENTRY_SIZE);
STATIC_ASSERT(sizeof(GrCustomEditStageName) == GR_CUSTOM_EDIT_NAME_ENTRY_SIZE);

static u16 grCustomEditReadU16(const u8* data)
{
    return (u16) (((u16) data[0] << 8) | data[1]);
}

static u32 grCustomEditReadU32(const u8* data)
{
    return ((u32) data[0] << 24) | ((u32) data[1] << 16) |
           ((u32) data[2] << 8) | data[3];
}

static void grCustomEditWriteU16(u8* data, u16 value)
{
    data[0] = (u8) (value >> 8);
    data[1] = (u8) value;
}

static void grCustomEditWriteU32(u8* data, u32 value)
{
    data[0] = (u8) (value >> 24);
    data[1] = (u8) (value >> 16);
    data[2] = (u8) (value >> 8);
    data[3] = (u8) value;
}

static f32 grCustomEditReadF32(const u8* data)
{
    GrCustomEditFloatBits bits;

    bits.bits = grCustomEditReadU32(data);
    return bits.value;
}

static void grCustomEditWriteF32(u8* data, f32 value)
{
    GrCustomEditFloatBits bits;

    bits.value = value;
    grCustomEditWriteU32(data, bits.bits);
}

static bool grCustomEditFloatIsFinite(f32 value)
{
    GrCustomEditFloatBits bits;

    bits.value = value;
    return (bits.bits & 0x7F800000U) != 0x7F800000U;
}

u32 grCustomEditFormatCrc32(const void* data, u32 size)
{
    const u8* bytes = data;
    u32 crc = 0xFFFFFFFFU;
    u32 i;

    if (data == NULL && size != 0) {
        return 0;
    }
    for (i = 0; i < size; i++) {
        u32 bit;

        crc ^= bytes[i];
        for (bit = 0; bit < 8; bit++) {
            u32 mask = 0U - (crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    return ~crc;
}

bool grCustomEditFormatGenerationIsNewer(u32 lhs, u32 rhs)
{
    return lhs != rhs && (s32) (lhs - rhs) > 0;
}

static bool grCustomEditMotionIsValid(const GrCustomEditMotion* motion)
{
    u16 i;
    if (motion->reserved != 0 || motion->type > 2) return false;
    if (motion->type == 0) {
        if (motion->count || motion->period || motion->phase) return false;
    } else if ((motion->type == 1 && motion->count != 2) ||
               (motion->type == 2 && (motion->count < 2 || motion->count > 4)) ||
               motion->period < 2 || motion->phase >= motion->period) {
        return false;
    }
    for (i = 0; i < 4; i++) {
        f32 x = motion->points[i].x, y = motion->points[i].y;
        if (!grCustomEditFloatIsFinite(x) || !grCustomEditFloatIsFinite(y) ||
            x < -GR_CUSTOM_EDIT_MOTION_LIMIT || x > GR_CUSTOM_EDIT_MOTION_LIMIT ||
            y < -GR_CUSTOM_EDIT_MOTION_LIMIT || y > GR_CUSTOM_EDIT_MOTION_LIMIT ||
            (i >= motion->count && (x != 0.0F || y != 0.0F))) return false;
    }
    return true;
}

static u16 grCustomEditMotionCount(const GrCustomEditStore* store)
{
    u16 i, count = 0;
    for (i = 0; i < store->record_count; i++)
        if (store->records[i].property_mask & GR_CUSTOM_EDIT_PROPERTY_MOTION) count++;
    return count;
}

static bool grCustomEditCollisionValid(const GrCustomEditCollisionKinds* kinds)
{
    u16 i;
    if (kinds->count > GRCECK_MAX_ENTRIES || kinds->reserved) return false;
    for (i = 0; i < kinds->count; ++i) {
        const GrCustomEditCollisionKindEntry* entry = &kinds->entries[i];
        if (entry->line_id == 0xFFFFU || entry->kind < GRCECK_FLOOR ||
            entry->kind > GRCECK_RIGHT_WALL || entry->reserved ||
            (i && kinds->entries[i - 1].line_id >= entry->line_id)) return false;
    }
    return true;
}

static u16 grCustomEditCollisionEncode(u8* bytes,
    const GrCustomEditCollisionKinds* kinds)
{
    u16 i;
    grCustomEditWriteU16(bytes, kinds->count);
    for (i = 0; i < kinds->count; ++i) {
        grCustomEditWriteU16(bytes + 2 + i * 4, kinds->entries[i].line_id);
        bytes[4 + i * 4] = kinds->entries[i].kind;
        bytes[5 + i * 4] = 0;
    }
    return (u16) (2 + kinds->count * 4);
}

static bool grCustomEditCollisionDecode(const u8* bytes, u32 size,
    GrCustomEditCollisionKinds* kinds)
{
    u16 i, count;
    if (size < 2) return false;
    count = grCustomEditReadU16(bytes);
    if (count > GRCECK_MAX_ENTRIES || size != 2U + (u32) count * 4U) return false;
    memset(kinds, 0, sizeof(*kinds));
    kinds->count = count;
    for (i = 0; i < count; ++i) {
        kinds->entries[i].line_id = grCustomEditReadU16(bytes + 2 + i * 4);
        kinds->entries[i].kind = bytes[4 + i * 4];
        kinds->entries[i].reserved = bytes[5 + i * 4];
    }
    return grCustomEditCollisionValid(kinds);
}

static bool grCustomEditRecordIsValid(const GrCustomEditOverride* record)
{
    bool has_prototype_stage;
    bool has_prototype_component;
    bool has_package_hash = false;
    u32 i;

    if (!grCustomEditCollisionValid(&record->collision_kinds) ||
        (!(record->property_mask & GR_CUSTOM_EDIT_PROPERTY_COLLISION_KINDS) &&
         record->collision_kinds.count)) return false;
    if (record->shape.point_count != 0) {
        if (!(record->property_mask & GR_CUSTOM_EDIT_PROPERTY_SHAPE) ||
            !grCustomEditShapeValidate(&record->shape)) return false;
    } else if (record->shape.triangle_count != 0) return false;
    if (!grCustomEditMotionIsValid(&record->motion) ||
        (!(record->property_mask & GR_CUSTOM_EDIT_PROPERTY_MOTION) &&
         record->motion.type != 0)) return false;
    if (record->stage_id_hash == 0) {
        return false;
    }
    for (i = 0; i < GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE; i++) {
        has_package_hash |= record->base_package_sha1[i] != 0;
    }
    if (record->base_package_version == 0 ||
        record->base_identity_version != GR_CUSTOM_EDIT_BASE_IDENTITY_VERSION ||
        !has_package_hash)
    {
        return false;
    }
    if (record->property_mask == GR_CUSTOM_EDIT_PROPERTY_SPAWN ||
        record->property_mask == GR_CUSTOM_EDIT_PROPERTY_RESPAWN)
    {
        return record->component_id_hash == 0 &&
               record->prototype_stage_id_hash == 0 &&
               record->prototype_component_id_hash == 0 &&
               record->property_values == 0 && record->rotation == 0.0F &&
               record->scale_x == 0.0F && record->scale_y == 0.0F &&
               record->material == 0 && record->traction_code == 0 &&
               record->layer == 0 && record->duplicate_ordinal < 4 &&
               record->owner_component_id_hash == 0 &&
               grCustomEditFloatIsFinite(record->x) &&
               grCustomEditFloatIsFinite(record->y) &&
               record->x >= -10000.0F && record->x <= 10000.0F &&
               record->y >= -10000.0F && record->y <= 10000.0F;
    }
    if (record->property_mask == GR_CUSTOM_EDIT_PROPERTY_BLAST_BOUNDS) {
        return record->component_id_hash == 0 &&
               record->prototype_stage_id_hash == 0 &&
               record->prototype_component_id_hash == 0 &&
               record->property_values == 0 && record->scale_y == 0.0F &&
               record->material == 0 && record->traction_code == 0 &&
               record->layer == 0 && record->duplicate_ordinal == 0 &&
               record->owner_component_id_hash == 0 &&
               grCustomEditFloatIsFinite(record->x) &&
               grCustomEditFloatIsFinite(record->y) &&
               grCustomEditFloatIsFinite(record->rotation) &&
               grCustomEditFloatIsFinite(record->scale_x) &&
               record->x >= -10000.0F && record->y <= 10000.0F &&
               record->scale_x >= -10000.0F &&
               record->rotation <= 10000.0F &&
               record->y - record->x >= 1.0F &&
               record->rotation - record->scale_x >= 1.0F;
    }
    if (record->component_id_hash == 0 ||
        (record->property_mask & (GR_CUSTOM_EDIT_PROPERTY_BLAST_BOUNDS |
                                  GR_CUSTOM_EDIT_PROPERTY_SPAWN |
                                  GR_CUSTOM_EDIT_PROPERTY_RESPAWN)) != 0 ||
        ((record->property_mask & GR_CUSTOM_EDIT_PROPERTY_OWNER) == 0 &&
         record->owner_component_id_hash != 0) ||
        record->owner_component_id_hash == record->component_id_hash)
    {
        return false;
    }
    if ((record->property_mask & ~GR_CUSTOM_EDIT_PROPERTY_ALL) != 0 ||
        (record->property_values &
         ~GR_CUSTOM_EDIT_PROPERTY_BOOLEAN_MASK) != 0 ||
        (record->property_values & ~record->property_mask) != 0)
    {
        return false;
    }
    has_prototype_stage = record->prototype_stage_id_hash != 0;
    has_prototype_component = record->prototype_component_id_hash != 0;
    if (has_prototype_stage != has_prototype_component) {
        return false;
    }
    if (!has_prototype_stage && record->duplicate_ordinal != 0) {
        return false;
    }
    if ((record->property_mask & GR_CUSTOM_EDIT_PROPERTY_POSITION) != 0 &&
        (!grCustomEditFloatIsFinite(record->x) ||
         !grCustomEditFloatIsFinite(record->y)))
    {
        return false;
    }
    if ((record->property_mask & GR_CUSTOM_EDIT_PROPERTY_POSITION) == 0 &&
        (record->x != 0.0F || record->y != 0.0F))
    {
        return false;
    }
    if ((record->property_mask & GR_CUSTOM_EDIT_PROPERTY_ROTATION) != 0 &&
        !grCustomEditFloatIsFinite(record->rotation))
    {
        return false;
    }
    if ((record->property_mask & GR_CUSTOM_EDIT_PROPERTY_ROTATION) == 0 &&
        record->rotation != 0.0F)
    {
        return false;
    }
    if ((record->property_mask & GR_CUSTOM_EDIT_PROPERTY_SCALE) != 0 &&
        (!grCustomEditFloatIsFinite(record->scale_x) ||
         !grCustomEditFloatIsFinite(record->scale_y) ||
         record->scale_x == 0.0F || record->scale_y <= 0.0F))
    {
        return false;
    }
    if ((record->property_mask & GR_CUSTOM_EDIT_PROPERTY_SCALE) == 0 &&
        (record->scale_x != 0.0F || record->scale_y != 0.0F))
    {
        return false;
    }
    if ((record->property_mask & GR_CUSTOM_EDIT_PROPERTY_MATERIAL) == 0 &&
        record->material != 0)
    {
        return false;
    }
    if ((record->property_mask & GR_CUSTOM_EDIT_PROPERTY_TRACTION) == 0 &&
        record->traction_code != 0)
    {
        return false;
    }
    if ((record->property_mask & GR_CUSTOM_EDIT_PROPERTY_LAYER) == 0 &&
        record->layer != 0)
    {
        return false;
    }
    return true;
}

/* Shape bytes use their stable wire encoding, so store assignment is a deep
 * copy without pointer rebasing. No decoded 64-point object is reserved for
 * records that do not contain a shape. */
bool grCustomEditFormatGetRecord(const GrCustomEditStore* store, u16 index,
    GrCustomEditOverride* out_record)
{
    const GrCustomEditStoredOverride* record;
    unsigned int consumed;
    if (store == NULL || out_record == NULL || index >= store->record_count ||
        store->record_count > GR_CUSTOM_EDIT_MAX_RECORDS ||
        store->shape_bytes > GR_CUSTOM_EDIT_STORE_SHAPE_CAPACITY) return false;
    record = &store->records[index];
    memset(out_record, 0, sizeof(*out_record));
    memcpy(out_record, record, GR_CUSTOM_EDIT_OVERRIDE_PREFIX_SIZE);
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_SHAPE) {
        if (record->shape_size < 4 || record->shape_offset > store->shape_bytes ||
            record->shape_size > store->shape_bytes - record->shape_offset ||
            !grCustomEditShapeDecode(store->shape_data + record->shape_offset,
                record->shape_size, &out_record->shape, &consumed) ||
            consumed != record->shape_size) return false;
    } else if (record->shape_offset || record->shape_size) return false;
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_COLLISION_KINDS) {
        if (record->collision_offset > store->shape_bytes ||
            record->collision_size > store->shape_bytes - record->collision_offset ||
            !grCustomEditCollisionDecode(store->shape_data + record->collision_offset,
                record->collision_size, &out_record->collision_kinds)) return false;
    } else if (record->collision_offset || record->collision_size) return false;
    return true;
}

/* Resolve existing immutable bytes without mutating the arena. Appending both
 * optional blobs is preflighted before either one is published. */
static u32 grCustomEditBlobOffset(const GrCustomEditStore* store,
    const u8* bytes, u16 size)
{
    u16 i;
    for (i = 0; i < store->record_count; ++i) {
        const GrCustomEditStoredOverride* previous = &store->records[i];
        if (previous->shape_size == size && previous->shape_offset <= store->shape_bytes &&
            size <= store->shape_bytes - previous->shape_offset &&
            memcmp(store->shape_data + previous->shape_offset, bytes, size) == 0)
            return previous->shape_offset;
        if (previous->collision_size == size && previous->collision_offset <= store->shape_bytes &&
            size <= store->shape_bytes - previous->collision_offset &&
            memcmp(store->shape_data + previous->collision_offset, bytes, size) == 0)
            return previous->collision_offset;
    }
    return store->shape_bytes;
}

static void grCustomEditStoreBlob(GrCustomEditStore* store, const u8* bytes,
    u16 size, u16* offset, u16* stored_size)
{
    u32 at;
    *offset = *stored_size = 0;
    if (!size) return;
    at = grCustomEditBlobOffset(store, bytes, size);
    if (at == store->shape_bytes) {
        memcpy(store->shape_data + at, bytes, size);
        store->shape_bytes += size;
    }
    *offset = (u16) at;
    *stored_size = size;
}

GrCustomEditFormatResult grCustomEditFormatAppendRecord(GrCustomEditStore* store,
    const GrCustomEditOverride* record)
{
    GrCustomEditStoredOverride compact;
    u8 encoded[GRCES_ENCODED_MAX_SIZE];
    unsigned int size = 0;
    u8 collision[2 + GRCECK_MAX_ENTRIES * 4];
    u16 collision_size = 0;
    u32 needed = 0;
    if (store == NULL || record == NULL) return GR_CUSTOM_EDIT_FORMAT_NULL;
    if (store->record_count >= GR_CUSTOM_EDIT_MAX_RECORDS)
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_RECORDS;
    if (!grCustomEditRecordIsValid(record)) return GR_CUSTOM_EDIT_FORMAT_BAD_RECORD;
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_SHAPE) {
        size = grCustomEditShapeEncode(encoded, sizeof(encoded), &record->shape);
        if (!size) return GR_CUSTOM_EDIT_FORMAT_BAD_RECORD;
    }
    if (record->property_mask & GR_CUSTOM_EDIT_PROPERTY_COLLISION_KINDS)
        collision_size = grCustomEditCollisionEncode(collision, &record->collision_kinds);
    if (store->shape_bytes > GR_CUSTOM_EDIT_STORE_SHAPE_CAPACITY)
        return GR_CUSTOM_EDIT_FORMAT_BAD_RECORD;
    if (size && grCustomEditBlobOffset(store, encoded, (u16) size) == store->shape_bytes)
        needed += size;
    if (collision_size && grCustomEditBlobOffset(store, collision, collision_size) == store->shape_bytes)
        needed += collision_size;
    if (needed > GR_CUSTOM_EDIT_STORE_SHAPE_CAPACITY - store->shape_bytes)
        return GR_CUSTOM_EDIT_FORMAT_BANK_TOO_SMALL;
    memcpy(&compact, record, GR_CUSTOM_EDIT_OVERRIDE_PREFIX_SIZE);
    grCustomEditStoreBlob(store, encoded, (u16) size, &compact.shape_offset, &compact.shape_size);
    grCustomEditStoreBlob(store, collision, collision_size, &compact.collision_offset, &compact.collision_size);
    store->records[store->record_count++] = compact;
    return GR_CUSTOM_EDIT_FORMAT_OK;
}

static bool grCustomEditCopyStoredRecord(const GrCustomEditStore* source,
    u16 index, GrCustomEditStore* target)
{
    GrCustomEditOverride record;
    return grCustomEditFormatGetRecord(source, index, &record) &&
        grCustomEditFormatAppendRecord(target, &record) == GR_CUSTOM_EDIT_FORMAT_OK;
}

bool grCustomEditFormatRecordMatchesBase(
    const GrCustomEditOverride* record,
    const GrCustomEditBaseIdentity* identity)
{
    return record != NULL && identity != NULL &&
           record->stage_id_hash == identity->stage_id_hash &&
           record->base_package_version == identity->package_version &&
           record->base_identity_version == identity->identity_version &&
           memcmp(record->base_package_sha1, identity->package_sha1,
                  GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE) == 0;
}

static u16 grCustomEditCountStages(const GrCustomEditStore* store)
{
    u16 stage_count = 0;
    u16 i;

    for (i = 0; i < store->record_count; i++) {
        u16 j;

        for (j = 0; j < i; j++) {
            if (store->records[j].stage_id_hash ==
                store->records[i].stage_id_hash)
            {
                break;
            }
        }
        if (j == i) {
            stage_count++;
        }
    }
    return stage_count;
}

/* Stage-level records use a disjoint kind/index namespace. Component
 * hashes may have any nonzero value, including a spawn index. */
static bool grCustomEditRecordsHaveSameKey(
    const GrCustomEditStoredOverride* lhs, const GrCustomEditStoredOverride* rhs)
{
    if (lhs->stage_id_hash != rhs->stage_id_hash ||
        lhs->component_id_hash != rhs->component_id_hash)
    {
        return false;
    }
    if (lhs->component_id_hash != 0) {
        return true;
    }
    return lhs->property_mask == rhs->property_mask &&
           lhs->duplicate_ordinal == rhs->duplicate_ordinal;
}

static bool grCustomEditIdsContain(const u32* ids, u16 count, u32 id)
{
    u16 i;
    for (i = 0; i < count; i++) if (ids[i] == id) return true;
    return false;
}

static bool grCustomEditCatalogIsHidden(const GrCustomEditCatalogEntry* entry)
{
    return entry->stage_id_hash == entry->package_stage_id_hash;
}

static bool grCustomEditCatalogIdentityValid(const GrCustomEditCatalogEntry* entry)
{
    bool has_sha1 = false;
    u16 i;
    if (!entry->stage_id_hash || !entry->package_stage_id_hash) return false;
    for (i = 0; i < GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE; i++)
        has_sha1 |= entry->package_sha1[i] != 0;
    if (grCustomEditCatalogIsHidden(entry))
        return !entry->package_version && !entry->identity_version && !has_sha1;
    return entry->package_version != 0 &&
        entry->identity_version == GR_CUSTOM_EDIT_BASE_IDENTITY_VERSION && has_sha1;
}

bool grCustomEditFormatNameValid(const char* name)
{
    u16 i;
    if (name == NULL) return false;
    for (i = 0; i < GR_CUSTOM_EDIT_NAME_LENGTH; i++) {
        char c = name[i];
        if (!c) return i == 0 || (name[0] != ' ' && name[i - 1] != ' ');
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == ' ' || c == '-')) return false;
    }
    return false;
}

void grCustomEditFormatCopyName(const char* source, u32 id, char* out_name)
{
    char suffix[17];
    u16 length, i = 0;
    memset(out_name, 0, GR_CUSTOM_EDIT_NAME_LENGTH);
    if (source == NULL || !source[0]) return;
    sprintf(suffix, " Copy %lu", (unsigned long) id);
    length = (u16) strlen(suffix);
    while (source[i] && i < GR_CUSTOM_EDIT_NAME_LENGTH - 1U - length) {
        out_name[i] = source[i];
        i++;
    }
    while (i && out_name[i - 1] == ' ') i--;
    memcpy(out_name + i, suffix, length + 1U);
}

u16 grCustomEditFormatCopyStageNames(const GrCustomEditStore* store,
    GrCustomEditStageName* out_entries, u16 capacity)
{
    u16 count;
    if (store == NULL) return 0;
    count = store->name_count < capacity ? store->name_count : capacity;
    if (out_entries != NULL) memcpy(out_entries, store->names,
        (u32) count * sizeof(store->names[0]));
    return store->name_count;
}

bool grCustomEditFormatGetStageName(const GrCustomEditStore* store,
    u32 stage_id_hash, char* out_name)
{
    u16 i;
    if (out_name != NULL) memset(out_name, 0, GR_CUSTOM_EDIT_NAME_LENGTH);
    if (store == NULL) return false;
    for (i = 0; i < store->name_count; i++) {
        if (store->names[i].stage_id_hash != stage_id_hash) continue;
        if (out_name != NULL) memcpy(out_name, store->names[i].name, GR_CUSTOM_EDIT_NAME_LENGTH);
        return true;
    }
    return false;
}

GrCustomEditFormatResult grCustomEditFormatReplaceStageName(
    const GrCustomEditStore* source, u32 stage_id_hash, const char* name,
    GrCustomEditStore* out_store)
{
    GrCustomEditStageName value;
    GrCustomEditFormatResult result;
    u16 i, j, index;
    if (source == NULL || out_store == NULL) return GR_CUSTOM_EDIT_FORMAT_NULL;
    result = grCustomEditFormatValidateStore(source);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) return result;
    if (!stage_id_hash || !grCustomEditFormatNameValid(name))
        return GR_CUSTOM_EDIT_FORMAT_BAD_NAME;
    for (i = 0; i < source->catalog_count; i++)
        if (source->catalog[i].stage_id_hash == stage_id_hash &&
            grCustomEditCatalogIsHidden(&source->catalog[i]))
            return GR_CUSTOM_EDIT_FORMAT_BAD_NAME;
    index = 0;
    while (index < source->name_count && source->names[index].stage_id_hash < stage_id_hash) index++;
    if (name[0] && (index == source->name_count || source->names[index].stage_id_hash != stage_id_hash) &&
        source->name_count == GR_CUSTOM_EDIT_MAX_NAMES)
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_NAMES;
    memset(&value, 0, sizeof(value));
    value.stage_id_hash = stage_id_hash;
    memcpy(value.name, name, strlen(name));
    *out_store = *source;
    if (index < out_store->name_count && out_store->names[index].stage_id_hash == stage_id_hash) {
        for (j = index; j + 1U < out_store->name_count; j++) out_store->names[j] = out_store->names[j + 1U];
        out_store->name_count--;
    }
    if (name[0]) {
        for (j = out_store->name_count; j > index; j--) out_store->names[j] = out_store->names[j - 1U];
        out_store->names[index] = value;
        out_store->name_count++;
    }
    memset(out_store->names + out_store->name_count, 0,
        (GR_CUSTOM_EDIT_MAX_NAMES - out_store->name_count) * sizeof(value));
    return GR_CUSTOM_EDIT_FORMAT_OK;
}

GrCustomEditFormatResult grCustomEditFormatValidateStore(
    const GrCustomEditStore* store)
{
    u16 i;

    if (store == NULL) {
        return GR_CUSTOM_EDIT_FORMAT_NULL;
    }
    if (store->record_count > GR_CUSTOM_EDIT_MAX_RECORDS) {
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_RECORDS;
    }
    if (store->reserved != 0 ||
        store->shape_bytes > GR_CUSTOM_EDIT_STORE_SHAPE_CAPACITY) {
        return GR_CUSTOM_EDIT_FORMAT_BAD_RECORD;
    }
    if (store->favorite_count > GR_CUSTOM_EDIT_MAX_FAVORITES)
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_FAVORITES;
    if (store->favorites_reserved != 0)
        return GR_CUSTOM_EDIT_FORMAT_BAD_FAVORITES;
    for (i = 0; i < store->favorite_count; i++) {
        if (store->favorite_keys[i] == 0 ||
            (i != 0 && store->favorite_keys[i - 1] >= store->favorite_keys[i]))
            return GR_CUSTOM_EDIT_FORMAT_BAD_FAVORITES;
    }
    if (store->catalog_count > GR_CUSTOM_EDIT_MAX_CATALOG ||
        store->catalog_order_count > GR_CUSTOM_EDIT_MAX_CATALOG_ORDER)
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_CATALOG_ENTRIES;
    for (i = 0; i < store->catalog_order_count; i++) {
        if (!store->catalog_order[i] || grCustomEditIdsContain(
                store->catalog_order, i, store->catalog_order[i]))
            return GR_CUSTOM_EDIT_FORMAT_BAD_CATALOG;
    }
    for (i = 0; i < store->catalog_count; i++) {
        const GrCustomEditCatalogEntry* entry = &store->catalog[i];
        bool hidden = grCustomEditCatalogIsHidden(entry);
        u16 j;
        if (!grCustomEditCatalogIdentityValid(entry) ||
            grCustomEditIdsContain(store->catalog_order,
                store->catalog_order_count, entry->stage_id_hash) == hidden)
            return GR_CUSTOM_EDIT_FORMAT_BAD_CATALOG;
        for (j = 0; j < i; j++) {
            if (entry->stage_id_hash == store->catalog[j].stage_id_hash)
                return GR_CUSTOM_EDIT_FORMAT_BAD_CATALOG;
        }
        for (j = 0; j < store->record_count; j++) {
            const GrCustomEditStoredOverride* record = &store->records[j];
            if (record->stage_id_hash != entry->stage_id_hash) continue;
            if (hidden || record->base_package_version != entry->package_version ||
                record->base_identity_version != entry->identity_version ||
                memcmp(record->base_package_sha1, entry->package_sha1,
                    GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE) != 0)
                return GR_CUSTOM_EDIT_FORMAT_BASE_MISMATCH;
        }
    }
    if (store->music_count > GR_CUSTOM_EDIT_MAX_MUSIC_STAGES)
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_MUSIC_ENTRIES;
    if (store->music_reserved != 0) return GR_CUSTOM_EDIT_FORMAT_BAD_MUSIC;
    for (i = 0; i < store->music_count; i++) {
        const GrCustomEditMusicPreferences* music = &store->music[i];
        u16 j, k;
        if (!music->stage_id_hash || music->reserved ||
            (i && store->music[i - 1].stage_id_hash >= music->stage_id_hash) ||
            (music->mode != GR_CUSTOM_EDIT_MUSIC_RANDOM &&
             music->mode != GR_CUSTOM_EDIT_MUSIC_PLAYLIST) ||
            music->count > GR_CUSTOM_EDIT_MAX_MUSIC_TRACKS ||
            (music->mode == GR_CUSTOM_EDIT_MUSIC_RANDOM && music->count != 0) ||
            (music->mode == GR_CUSTOM_EDIT_MUSIC_PLAYLIST && music->count == 0))
            return GR_CUSTOM_EDIT_FORMAT_BAD_MUSIC;
        for (j = 0; j < GR_CUSTOM_EDIT_MAX_MUSIC_TRACKS; j++) {
            if (j >= music->count) {
                if (music->track_keys[j]) return GR_CUSTOM_EDIT_FORMAT_BAD_MUSIC;
            } else {
                if (!music->track_keys[j]) return GR_CUSTOM_EDIT_FORMAT_BAD_MUSIC;
                for (k = 0; k < j; k++)
                    if (music->track_keys[k] == music->track_keys[j])
                        return GR_CUSTOM_EDIT_FORMAT_BAD_MUSIC;
            }
        }
        for (j = 0; j < store->catalog_count; j++)
            if (store->catalog[j].stage_id_hash == music->stage_id_hash &&
                grCustomEditCatalogIsHidden(&store->catalog[j]))
                return GR_CUSTOM_EDIT_FORMAT_BAD_MUSIC;
    }
    if (store->random_disabled_count > GR_CUSTOM_EDIT_MAX_RANDOM_DISABLED)
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_RANDOM_ENTRIES;
    if (store->random_reserved != 0) return GR_CUSTOM_EDIT_FORMAT_BAD_RANDOM;
    for (i = 0; i < store->random_disabled_count; i++) {
        u16 j;
        u32 id = store->random_disabled[i];
        if (!id || (i && store->random_disabled[i - 1] >= id))
            return GR_CUSTOM_EDIT_FORMAT_BAD_RANDOM;
        for (j = 0; j < store->catalog_count; j++)
            if (store->catalog[j].stage_id_hash == id &&
                grCustomEditCatalogIsHidden(&store->catalog[j]))
                return GR_CUSTOM_EDIT_FORMAT_BAD_RANDOM;
    }
    if (store->name_count > GR_CUSTOM_EDIT_MAX_NAMES)
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_NAMES;
    if (store->names_reserved) return GR_CUSTOM_EDIT_FORMAT_BAD_NAME;
    for (i = 0; i < store->name_count; i++) {
        const GrCustomEditStageName* entry = &store->names[i];
        u16 j, length;
        if (!entry->stage_id_hash || !entry->name[0] ||
            !grCustomEditFormatNameValid(entry->name) ||
            (i && store->names[i - 1].stage_id_hash >= entry->stage_id_hash))
            return GR_CUSTOM_EDIT_FORMAT_BAD_NAME;
        length = (u16) strlen(entry->name);
        for (j = length; j < GR_CUSTOM_EDIT_NAME_LENGTH; j++)
            if (entry->name[j]) return GR_CUSTOM_EDIT_FORMAT_BAD_NAME;
        for (j = 0; j < store->catalog_count; j++)
            if (store->catalog[j].stage_id_hash == entry->stage_id_hash &&
                grCustomEditCatalogIsHidden(&store->catalog[j]))
                return GR_CUSTOM_EDIT_FORMAT_BAD_NAME;
    }
    for (i = 0; i < store->record_count; i++) {
        u16 j;
        u16 records_for_stage = 0;
        GrCustomEditOverride record;

        if (!grCustomEditFormatGetRecord(store, i, &record) ||
            !grCustomEditRecordIsValid(&record)) {
            return GR_CUSTOM_EDIT_FORMAT_BAD_RECORD;
        }
        for (j = 0; j < store->record_count; j++) {
            if (store->records[j].stage_id_hash ==
                store->records[i].stage_id_hash)
            {
                records_for_stage++;
            }
        }
        if (records_for_stage > GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE) {
            return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_STAGE_RECORDS;
        }
        for (j = 0; j < i; j++) {
            if (grCustomEditRecordsHaveSameKey(
                    &store->records[j], &store->records[i]))
            {
                return GR_CUSTOM_EDIT_FORMAT_DUPLICATE_RECORD;
            }
            if (store->records[j].stage_id_hash ==
                    store->records[i].stage_id_hash &&
                (store->records[j].base_package_version !=
                     store->records[i].base_package_version ||
                 store->records[j].base_identity_version !=
                     store->records[i].base_identity_version ||
                 memcmp(store->records[j].base_package_sha1,
                        store->records[i].base_package_sha1,
                        GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE) != 0))
            {
                return GR_CUSTOM_EDIT_FORMAT_BASE_MISMATCH;
            }
        }
    }
    if (grCustomEditCountStages(store) > GR_CUSTOM_EDIT_MAX_STAGES) {
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_STAGES;
    }
    return GR_CUSTOM_EDIT_FORMAT_OK;
}

static void grCustomEditEncodeRecord(u8* data,
                                     const GrCustomEditStoredOverride* record)
{
    grCustomEditWriteU32(data + GR_CUSTOM_EDIT_RECORD_STAGE_OFFSET,
                         record->stage_id_hash);
    grCustomEditWriteU32(data + GR_CUSTOM_EDIT_RECORD_COMPONENT_OFFSET,
                         record->component_id_hash);
    grCustomEditWriteU32(data + GR_CUSTOM_EDIT_RECORD_PROTOTYPE_STAGE_OFFSET,
                         record->prototype_stage_id_hash);
    grCustomEditWriteU32(
        data + GR_CUSTOM_EDIT_RECORD_PROTOTYPE_COMPONENT_OFFSET,
        record->prototype_component_id_hash);
    grCustomEditWriteU32(data + GR_CUSTOM_EDIT_RECORD_PROPERTY_MASK_OFFSET,
                         record->property_mask);
    grCustomEditWriteU32(data + GR_CUSTOM_EDIT_RECORD_PROPERTY_VALUES_OFFSET,
                         record->property_values);
    grCustomEditWriteF32(data + GR_CUSTOM_EDIT_RECORD_X_OFFSET, record->x);
    grCustomEditWriteF32(data + GR_CUSTOM_EDIT_RECORD_Y_OFFSET, record->y);
    grCustomEditWriteF32(data + GR_CUSTOM_EDIT_RECORD_ROTATION_OFFSET,
                         record->rotation);
    grCustomEditWriteF32(data + GR_CUSTOM_EDIT_RECORD_SCALE_X_OFFSET,
                         record->scale_x);
    grCustomEditWriteF32(data + GR_CUSTOM_EDIT_RECORD_SCALE_Y_OFFSET,
                         record->scale_y);
    grCustomEditWriteU16(data + GR_CUSTOM_EDIT_RECORD_MATERIAL_OFFSET,
                         record->material);
    grCustomEditWriteU16(data + GR_CUSTOM_EDIT_RECORD_TRACTION_OFFSET,
                         record->traction_code);
    grCustomEditWriteU16(data + GR_CUSTOM_EDIT_RECORD_LAYER_OFFSET,
                         (u16) record->layer);
    grCustomEditWriteU16(data + GR_CUSTOM_EDIT_RECORD_DUPLICATE_OFFSET,
                         record->duplicate_ordinal);
    grCustomEditWriteU32(data + GR_CUSTOM_EDIT_RECORD_RESERVED_OFFSET,
                         record->owner_component_id_hash);
    grCustomEditWriteU16(
        data + GR_CUSTOM_EDIT_RECORD_BASE_PACKAGE_VERSION_OFFSET,
        record->base_package_version);
    grCustomEditWriteU16(
        data + GR_CUSTOM_EDIT_RECORD_BASE_IDENTITY_VERSION_OFFSET,
        record->base_identity_version);
    memcpy(data + GR_CUSTOM_EDIT_RECORD_BASE_PACKAGE_SHA1_OFFSET,
           record->base_package_sha1, GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE);
}

static void grCustomEditDecodeRecord(const u8* data,
                                     GrCustomEditStoredOverride* record)
{
    record->stage_id_hash =
        grCustomEditReadU32(data + GR_CUSTOM_EDIT_RECORD_STAGE_OFFSET);
    record->component_id_hash =
        grCustomEditReadU32(data + GR_CUSTOM_EDIT_RECORD_COMPONENT_OFFSET);
    record->prototype_stage_id_hash = grCustomEditReadU32(
        data + GR_CUSTOM_EDIT_RECORD_PROTOTYPE_STAGE_OFFSET);
    record->prototype_component_id_hash = grCustomEditReadU32(
        data + GR_CUSTOM_EDIT_RECORD_PROTOTYPE_COMPONENT_OFFSET);
    record->property_mask =
        grCustomEditReadU32(data + GR_CUSTOM_EDIT_RECORD_PROPERTY_MASK_OFFSET);
    record->property_values = grCustomEditReadU32(
        data + GR_CUSTOM_EDIT_RECORD_PROPERTY_VALUES_OFFSET);
    record->x = grCustomEditReadF32(data + GR_CUSTOM_EDIT_RECORD_X_OFFSET);
    record->y = grCustomEditReadF32(data + GR_CUSTOM_EDIT_RECORD_Y_OFFSET);
    record->rotation =
        grCustomEditReadF32(data + GR_CUSTOM_EDIT_RECORD_ROTATION_OFFSET);
    record->scale_x =
        grCustomEditReadF32(data + GR_CUSTOM_EDIT_RECORD_SCALE_X_OFFSET);
    record->scale_y =
        grCustomEditReadF32(data + GR_CUSTOM_EDIT_RECORD_SCALE_Y_OFFSET);
    record->material =
        grCustomEditReadU16(data + GR_CUSTOM_EDIT_RECORD_MATERIAL_OFFSET);
    record->traction_code =
        grCustomEditReadU16(data + GR_CUSTOM_EDIT_RECORD_TRACTION_OFFSET);
    record->layer =
        (s16) grCustomEditReadU16(data + GR_CUSTOM_EDIT_RECORD_LAYER_OFFSET);
    record->duplicate_ordinal =
        grCustomEditReadU16(data + GR_CUSTOM_EDIT_RECORD_DUPLICATE_OFFSET);
    record->owner_component_id_hash =
        grCustomEditReadU32(data + GR_CUSTOM_EDIT_RECORD_RESERVED_OFFSET);
    record->base_package_version = grCustomEditReadU16(
        data + GR_CUSTOM_EDIT_RECORD_BASE_PACKAGE_VERSION_OFFSET);
    record->base_identity_version = grCustomEditReadU16(
        data + GR_CUSTOM_EDIT_RECORD_BASE_IDENTITY_VERSION_OFFSET);
    memcpy(record->base_package_sha1,
           data + GR_CUSTOM_EDIT_RECORD_BASE_PACKAGE_SHA1_OFFSET,
           GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE);
}

GrCustomEditFormatResult grCustomEditFormatEncodeBank(
    void* bank, u32 bank_size, u32 generation,
    const GrCustomEditStore* store)
{
    GrCustomEditFormatResult result;
    u32 payload_size;
    u8* bytes = bank;
    u16 i, motion_count, shape_count = 0, collision_count = 0;
    u32 motion_bytes, shape_bytes = 0, collision_bytes = 0;
    bool helpers = false;

    if (bank == NULL || store == NULL) {
        return GR_CUSTOM_EDIT_FORMAT_NULL;
    }
    result = grCustomEditFormatValidateStore(store);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) {
        return result;
    }
    motion_count = grCustomEditMotionCount(store);
    motion_bytes = (u32) motion_count * GR_CUSTOM_EDIT_MOTION_ENTRY_SIZE;
    for (i = 0; i < store->record_count; ++i) {
        if (store->records[i].property_mask & GR_CUSTOM_EDIT_PROPERTY_SHAPE) {
            shape_count++;
            shape_bytes += 4 + store->records[i].shape_size;
            if (grCustomEditReadU16(store->shape_data + store->records[i].shape_offset) &
                GRCES_HELPER_FLAG) helpers = true;
        }
        if (store->records[i].property_mask & GR_CUSTOM_EDIT_PROPERTY_COLLISION_KINDS) {
            collision_count++;
            collision_bytes += 2 + store->records[i].collision_size;
        }
    }
    payload_size = (u32) store->record_count * GR_CUSTOM_EDIT_RECORD_SIZE +
                   (u32) store->favorite_count * 4U +
                   (u32) store->catalog_count * GR_CUSTOM_EDIT_CATALOG_ENTRY_SIZE +
                   (u32) store->catalog_order_count * 4U +
                   (u32) store->music_count * GR_CUSTOM_EDIT_MUSIC_ENTRY_SIZE +
                   (u32) store->random_disabled_count * 4U +
                   (u32) store->name_count * GR_CUSTOM_EDIT_NAME_ENTRY_SIZE;
    if (bank_size < GR_CUSTOM_EDIT_BANK_HEADER_SIZE ||
        payload_size + motion_bytes + shape_bytes + collision_bytes > bank_size - GR_CUSTOM_EDIT_BANK_HEADER_SIZE)
    {
        return GR_CUSTOM_EDIT_FORMAT_BANK_TOO_SMALL;
    }

    memset(bytes, 0, bank_size);
    for (i = 0; i < store->record_count; i++) {
        grCustomEditEncodeRecord(
            bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE +
                (u32) i * GR_CUSTOM_EDIT_RECORD_SIZE,
            &store->records[i]);
    }
    for (i = 0; i < store->favorite_count; i++) {
        grCustomEditWriteU32(bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE +
            (u32) store->record_count * GR_CUSTOM_EDIT_RECORD_SIZE +
            (u32) i * 4U, store->favorite_keys[i]);
    }
    for (i = 0; i < store->catalog_count; i++) {
        const GrCustomEditCatalogEntry* entry = &store->catalog[i];
        u8* data = bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE +
            (u32) store->record_count * GR_CUSTOM_EDIT_RECORD_SIZE +
            (u32) store->favorite_count * 4U +
            (u32) i * GR_CUSTOM_EDIT_CATALOG_ENTRY_SIZE;
        grCustomEditWriteU32(data, entry->stage_id_hash);
        grCustomEditWriteU32(data + 4, entry->package_stage_id_hash);
        grCustomEditWriteU16(data + 8, entry->package_version);
        grCustomEditWriteU16(data + 10, entry->identity_version);
        memcpy(data + 12, entry->package_sha1, GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE);
    }
    for (i = 0; i < store->catalog_order_count; i++) {
        grCustomEditWriteU32(bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE +
            (u32) store->record_count * GR_CUSTOM_EDIT_RECORD_SIZE +
            (u32) store->favorite_count * 4U +
            (u32) store->catalog_count * GR_CUSTOM_EDIT_CATALOG_ENTRY_SIZE +
            (u32) i * 4U, store->catalog_order[i]);
    }
    for (i = 0; i < store->music_count; i++) {
        const GrCustomEditMusicPreferences* entry = &store->music[i];
        u16 j;
        u8* data = bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE + payload_size -
            (u32) (store->music_count - i) * GR_CUSTOM_EDIT_MUSIC_ENTRY_SIZE -
            (u32) store->random_disabled_count * 4U -
            (u32) store->name_count * GR_CUSTOM_EDIT_NAME_ENTRY_SIZE;
        grCustomEditWriteU32(data, entry->stage_id_hash);
        data[4] = entry->mode;
        data[5] = entry->count;
        for (j = 0; j < GR_CUSTOM_EDIT_MAX_MUSIC_TRACKS; j++)
            grCustomEditWriteU32(data + 8U + (u32) j * 4U, entry->track_keys[j]);
    }

    for (i = 0; i < store->random_disabled_count; i++)
        grCustomEditWriteU32(bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE +
            payload_size - (u32) (store->random_disabled_count - i) * 4U -
            (u32) store->name_count * GR_CUSTOM_EDIT_NAME_ENTRY_SIZE,
            store->random_disabled[i]);

    for (i = 0; i < store->name_count; i++) {
        u8* data = bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE + payload_size -
            (u32) (store->name_count - i) * GR_CUSTOM_EDIT_NAME_ENTRY_SIZE;
        grCustomEditWriteU32(data, store->names[i].stage_id_hash);
        memcpy(data + 4, store->names[i].name, GR_CUSTOM_EDIT_NAME_LENGTH);
    }

    {
        u16 index = 0;
        for (i = 0; i < store->record_count; i++) {
            const GrCustomEditMotion* motion = &store->records[i].motion;
            u8* data;
            u16 j;
            if (!(store->records[i].property_mask & GR_CUSTOM_EDIT_PROPERTY_MOTION)) continue;
            data = bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE + payload_size +
                (u32) index++ * GR_CUSTOM_EDIT_MOTION_ENTRY_SIZE;
            grCustomEditWriteU16(data, i);
            data[4] = motion->type; data[5] = motion->count;
            grCustomEditWriteU16(data + 6, motion->period);
            grCustomEditWriteU16(data + 8, motion->phase);
            for (j = 0; j < 4; j++) {
                grCustomEditWriteF32(data + 12 + (u32) j * 8, motion->points[j].x);
                grCustomEditWriteF32(data + 16 + (u32) j * 8, motion->points[j].y);
            }
        }
    }
    payload_size += motion_bytes;
    for (i = 0; i < store->record_count; ++i) {
        u8* data;
        u32 length;
        if (!(store->records[i].property_mask & GR_CUSTOM_EDIT_PROPERTY_SHAPE)) continue;
        data = bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE + payload_size;
        grCustomEditWriteU16(data, i);
        length = store->records[i].shape_size;
        memcpy(data + 4, store->shape_data + store->records[i].shape_offset, length);
        payload_size += length + 4;
    }
    for (i = 0; i < store->record_count; ++i) {
        u8* data;
        u16 length;
        if (!(store->records[i].property_mask & GR_CUSTOM_EDIT_PROPERTY_COLLISION_KINDS)) continue;
        data = bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE + payload_size;
        grCustomEditWriteU16(data, i);
        length = store->records[i].collision_size;
        memcpy(data + 2, store->shape_data + store->records[i].collision_offset, length);
        payload_size += 2 + length;
    }
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_COLLISION_COUNT_OFFSET, collision_count);
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_MOTION_COUNT_OFFSET, motion_count);
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_MOTION_SIZE_OFFSET, GR_CUSTOM_EDIT_MOTION_ENTRY_SIZE);
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_SHAPE_COUNT_OFFSET, shape_count);
    grCustomEditWriteU32(bytes + GR_CUSTOM_EDIT_HEADER_SHAPE_BYTES_OFFSET, shape_bytes);

    grCustomEditWriteU32(bytes + GR_CUSTOM_EDIT_HEADER_MAGIC_OFFSET,
                         GR_CUSTOM_EDIT_FORMAT_MAGIC);
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_VERSION_OFFSET,
                         helpers ? GR_CUSTOM_EDIT_FORMAT_VERSION :
                         (collision_count ? GR_CUSTOM_EDIT_FORMAT_V12 : GR_CUSTOM_EDIT_FORMAT_V11));
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_SIZE_OFFSET,
                         GR_CUSTOM_EDIT_BANK_HEADER_SIZE);
    grCustomEditWriteU32(bytes + GR_CUSTOM_EDIT_HEADER_GENERATION_OFFSET,
                         generation);
    grCustomEditWriteU32(bytes + GR_CUSTOM_EDIT_HEADER_BANK_SIZE_OFFSET,
                         bank_size);
    grCustomEditWriteU32(bytes + GR_CUSTOM_EDIT_HEADER_PAYLOAD_SIZE_OFFSET,
                         payload_size);
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_RECORD_COUNT_OFFSET,
                         store->record_count);
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_STAGE_COUNT_OFFSET,
                         grCustomEditCountStages(store));
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_RECORD_SIZE_OFFSET,
                         GR_CUSTOM_EDIT_RECORD_SIZE);
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_FLAGS_OFFSET, 0);
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_FAVORITE_COUNT_OFFSET,
                         store->favorite_count);
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_CATALOG_COUNT_OFFSET,
                         store->catalog_count);
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_ORDER_COUNT_OFFSET,
                         store->catalog_order_count);
    grCustomEditWriteU32(bytes + GR_CUSTOM_EDIT_HEADER_NEXT_CATALOG_ID_OFFSET,
                         store->next_catalog_id);
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_MUSIC_COUNT_OFFSET,
                         store->music_count);
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_RANDOM_COUNT_OFFSET,
                         store->random_disabled_count);
    grCustomEditWriteU16(bytes + GR_CUSTOM_EDIT_HEADER_NAME_COUNT_OFFSET, store->name_count);
    grCustomEditWriteU32(
        bytes + GR_CUSTOM_EDIT_HEADER_PAYLOAD_CRC_OFFSET,
        grCustomEditFormatCrc32(
            bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE, payload_size));
    grCustomEditWriteU32(bytes + GR_CUSTOM_EDIT_HEADER_CRC_OFFSET, 0);
    grCustomEditWriteU32(
        bytes + GR_CUSTOM_EDIT_HEADER_CRC_OFFSET,
        grCustomEditFormatCrc32(bytes, GR_CUSTOM_EDIT_BANK_HEADER_SIZE));
    return GR_CUSTOM_EDIT_FORMAT_OK;
}

GrCustomEditFormatResult grCustomEditFormatDecodeBank(
    const void* bank, u32 bank_size, GrCustomEditStore* out_store,
    u32* out_generation)
{
    const u8* bytes = bank;
    GrCustomEditFormatResult result;
    u32 expected_header_crc;
    u32 actual_header_crc;
    u32 payload_size;
    u16 record_count;
    u16 stage_count;
    u16 version;
    u16 favorite_count;
    u16 catalog_count = 0, order_count = 0, music_count = 0;
    u16 random_count = 0, name_count = 0, motion_count = 0;
    u32 motion_bytes = 0, shape_bytes = 0, collision_bytes = 0, fixed_bytes;
    u16 shape_count = 0, collision_count = 0;
    u8 header_copy[GR_CUSTOM_EDIT_BANK_HEADER_SIZE];
    u16 i;

    if (bank == NULL || out_store == NULL || out_generation == NULL) {
        return GR_CUSTOM_EDIT_FORMAT_NULL;
    }
    if (bank_size < GR_CUSTOM_EDIT_BANK_HEADER_SIZE) {
        return GR_CUSTOM_EDIT_FORMAT_BANK_TOO_SMALL;
    }
    if (grCustomEditReadU32(bytes + GR_CUSTOM_EDIT_HEADER_MAGIC_OFFSET) !=
        GR_CUSTOM_EDIT_FORMAT_MAGIC)
    {
        return GR_CUSTOM_EDIT_FORMAT_BAD_MAGIC;
    }
    if (grCustomEditReadU16(
            bytes + GR_CUSTOM_EDIT_HEADER_VERSION_OFFSET) == 1U)
    {
        return GR_CUSTOM_EDIT_FORMAT_LEGACY_VERSION;
    }
    version = grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_VERSION_OFFSET);
    if (version != GR_CUSTOM_EDIT_FORMAT_VERSION &&
        version != GR_CUSTOM_EDIT_FORMAT_V12 &&
        version != GR_CUSTOM_EDIT_FORMAT_V11 &&
        version != GR_CUSTOM_EDIT_FORMAT_V10 &&
        version != GR_CUSTOM_EDIT_FORMAT_V9 &&
        version != GR_CUSTOM_EDIT_FORMAT_V8 &&
        version != GR_CUSTOM_EDIT_FORMAT_V7 &&
        version != GR_CUSTOM_EDIT_FORMAT_V6 &&
        version != GR_CUSTOM_EDIT_FORMAT_V5 &&
        version != GR_CUSTOM_EDIT_FORMAT_V4 &&
        version != GR_CUSTOM_EDIT_FORMAT_V3 &&
        version != GR_CUSTOM_EDIT_FORMAT_V2)
    {
        return GR_CUSTOM_EDIT_FORMAT_BAD_VERSION;
    }
    if (grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_SIZE_OFFSET) !=
            GR_CUSTOM_EDIT_BANK_HEADER_SIZE ||
        grCustomEditReadU32(bytes + GR_CUSTOM_EDIT_HEADER_BANK_SIZE_OFFSET) !=
            bank_size ||
        grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_RECORD_SIZE_OFFSET) !=
            GR_CUSTOM_EDIT_RECORD_SIZE ||
        grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_FLAGS_OFFSET) != 0)
    {
        return GR_CUSTOM_EDIT_FORMAT_BAD_HEADER;
    }

    expected_header_crc =
        grCustomEditReadU32(bytes + GR_CUSTOM_EDIT_HEADER_CRC_OFFSET);
    memcpy(header_copy, bytes, GR_CUSTOM_EDIT_BANK_HEADER_SIZE);
    grCustomEditWriteU32(header_copy + GR_CUSTOM_EDIT_HEADER_CRC_OFFSET, 0);
    actual_header_crc =
        grCustomEditFormatCrc32(header_copy, GR_CUSTOM_EDIT_BANK_HEADER_SIZE);
    if (expected_header_crc != actual_header_crc) {
        return GR_CUSTOM_EDIT_FORMAT_BAD_HEADER_CRC;
    }
    favorite_count = version >= GR_CUSTOM_EDIT_FORMAT_V5 ?
        grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_FAVORITE_COUNT_OFFSET) : 0;
    if (favorite_count > GR_CUSTOM_EDIT_MAX_FAVORITES)
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_FAVORITES;
    if (version == GR_CUSTOM_EDIT_FORMAT_V5) {
        for (i = GR_CUSTOM_EDIT_HEADER_FAVORITE_COUNT_OFFSET + 2U;
             i < GR_CUSTOM_EDIT_BANK_HEADER_SIZE; i++) {
            if (bytes[i] != 0) return GR_CUSTOM_EDIT_FORMAT_BAD_HEADER;
        }
    }
    if (version >= GR_CUSTOM_EDIT_FORMAT_V6) {
        catalog_count = grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_CATALOG_COUNT_OFFSET);
        order_count = grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_ORDER_COUNT_OFFSET);
        if (catalog_count > GR_CUSTOM_EDIT_MAX_CATALOG ||
            order_count > GR_CUSTOM_EDIT_MAX_CATALOG_ORDER)
            return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_CATALOG_ENTRIES;
        collision_count = version >= 12 ? grCustomEditReadU16(bytes + 42) : 0;
        if (collision_count > GR_CUSTOM_EDIT_MAX_RECORDS ||
            (version < 12 && grCustomEditReadU16(bytes + 42) != 0))
            return GR_CUSTOM_EDIT_FORMAT_BAD_HEADER;
        if (version >= GR_CUSTOM_EDIT_FORMAT_V7) {
            music_count = grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_MUSIC_COUNT_OFFSET);
            if (music_count > GR_CUSTOM_EDIT_MAX_MUSIC_STAGES)
                return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_MUSIC_ENTRIES;
        }
        if (version >= GR_CUSTOM_EDIT_FORMAT_V8) {
            random_count = grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_RANDOM_COUNT_OFFSET);
            if (random_count > GR_CUSTOM_EDIT_MAX_RANDOM_DISABLED)
                return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_RANDOM_ENTRIES;
        }
        if (version >= GR_CUSTOM_EDIT_FORMAT_V9) {
            name_count = grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_NAME_COUNT_OFFSET);
            if (name_count > GR_CUSTOM_EDIT_MAX_NAMES) return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_NAMES;
        }
        if (version >= GR_CUSTOM_EDIT_FORMAT_V10) {
            motion_count = grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_MOTION_COUNT_OFFSET);
            if (motion_count > GR_CUSTOM_EDIT_MAX_RECORDS ||
                grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_MOTION_SIZE_OFFSET) != GR_CUSTOM_EDIT_MOTION_ENTRY_SIZE)
                return GR_CUSTOM_EDIT_FORMAT_BAD_HEADER;
            motion_bytes = (u32) motion_count * GR_CUSTOM_EDIT_MOTION_ENTRY_SIZE;
        }
        if (version >= GR_CUSTOM_EDIT_FORMAT_V11) {
            shape_count = grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_SHAPE_COUNT_OFFSET);
            shape_bytes = grCustomEditReadU32(bytes + GR_CUSTOM_EDIT_HEADER_SHAPE_BYTES_OFFSET);
            if (shape_count > GR_CUSTOM_EDIT_MAX_RECORDS ||
                shape_bytes > bank_size - GR_CUSTOM_EDIT_BANK_HEADER_SIZE)
                return GR_CUSTOM_EDIT_FORMAT_BAD_HEADER;
        }
        for (i = version >= GR_CUSTOM_EDIT_FORMAT_V11 ? 64 :
                 (version >= GR_CUSTOM_EDIT_FORMAT_V10 ? 58 :
                 (version >= GR_CUSTOM_EDIT_FORMAT_V9 ? 54 :
                 (version >= GR_CUSTOM_EDIT_FORMAT_V8 ? 52 :
                 (version >= GR_CUSTOM_EDIT_FORMAT_V7 ? 50 : 48))));
             i < GR_CUSTOM_EDIT_BANK_HEADER_SIZE; i++)
            if (bytes[i] != 0) return GR_CUSTOM_EDIT_FORMAT_BAD_HEADER;
    }

    payload_size =
        grCustomEditReadU32(bytes + GR_CUSTOM_EDIT_HEADER_PAYLOAD_SIZE_OFFSET);
    record_count =
        grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_RECORD_COUNT_OFFSET);
    stage_count =
        grCustomEditReadU16(bytes + GR_CUSTOM_EDIT_HEADER_STAGE_COUNT_OFFSET);
    if (record_count > GR_CUSTOM_EDIT_MAX_RECORDS) {
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_RECORDS;
    }
    if (stage_count > GR_CUSTOM_EDIT_MAX_STAGES) {
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_STAGES;
    }
    fixed_bytes = (u32) record_count * GR_CUSTOM_EDIT_RECORD_SIZE +
        (u32) favorite_count * 4U + (u32) catalog_count * GR_CUSTOM_EDIT_CATALOG_ENTRY_SIZE +
        (u32) order_count * 4U + (u32) music_count * GR_CUSTOM_EDIT_MUSIC_ENTRY_SIZE +
        (u32) random_count * 4U + (u32) name_count * GR_CUSTOM_EDIT_NAME_ENTRY_SIZE +
        motion_bytes + shape_bytes;
    if (payload_size < fixed_bytes || payload_size > bank_size - GR_CUSTOM_EDIT_BANK_HEADER_SIZE ||
        (version < 12 && payload_size != fixed_bytes))
        return GR_CUSTOM_EDIT_FORMAT_BAD_HEADER;
    collision_bytes = payload_size - fixed_bytes;
    if ((!collision_count && collision_bytes) || collision_bytes < (u32) collision_count * 4U)
        return GR_CUSTOM_EDIT_FORMAT_BAD_HEADER;
    if (grCustomEditReadU32(bytes + GR_CUSTOM_EDIT_HEADER_PAYLOAD_CRC_OFFSET) !=
        grCustomEditFormatCrc32(
            bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE, payload_size))
    {
        return GR_CUSTOM_EDIT_FORMAT_BAD_PAYLOAD_CRC;
    }

    payload_size -= motion_bytes + shape_bytes + collision_bytes;
    memset(out_store, 0, sizeof(*out_store));
    out_store->record_count = record_count;
    out_store->favorite_count = favorite_count;
    out_store->catalog_count = catalog_count;
    out_store->catalog_order_count = order_count;
    out_store->music_count = music_count;
    out_store->random_disabled_count = random_count;
    out_store->name_count = name_count;
    if (version >= GR_CUSTOM_EDIT_FORMAT_V6)
        out_store->next_catalog_id = grCustomEditReadU32(
            bytes + GR_CUSTOM_EDIT_HEADER_NEXT_CATALOG_ID_OFFSET);
    for (i = 0; i < record_count; i++) {
        grCustomEditDecodeRecord(
            bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE +
                (u32) i * GR_CUSTOM_EDIT_RECORD_SIZE,
            &out_store->records[i]);
        if (version < 12 &&
            (out_store->records[i].property_mask & GR_CUSTOM_EDIT_PROPERTY_COLLISION_KINDS)) goto bad_shape;
        if (version < GR_CUSTOM_EDIT_FORMAT_V10 &&
            (out_store->records[i].property_mask & GR_CUSTOM_EDIT_PROPERTY_MOTION)) {
            memset(out_store, 0, sizeof(*out_store));
            return GR_CUSTOM_EDIT_FORMAT_BAD_RECORD;
        }
        if (version == GR_CUSTOM_EDIT_FORMAT_V3 &&
            (out_store->records[i].property_mask & ~0x00007FFFU) != 0)
        {
            memset(out_store, 0, sizeof(*out_store));
            return GR_CUSTOM_EDIT_FORMAT_BAD_RECORD;
        }
        if (version == GR_CUSTOM_EDIT_FORMAT_V2 &&
            ((out_store->records[i].property_mask & ~0x00000FFFU) != 0 ||
             out_store->records[i].owner_component_id_hash != 0 ||
             out_store->records[i].scale_x < 0.0F))
        {
            memset(out_store, 0, sizeof(*out_store));
            return GR_CUSTOM_EDIT_FORMAT_BAD_RECORD;
        }
    }
    for (i = 0; i < favorite_count; i++) {
        out_store->favorite_keys[i] = grCustomEditReadU32(
            bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE +
            (u32) record_count * GR_CUSTOM_EDIT_RECORD_SIZE + (u32) i * 4U);
    }
    for (i = 0; i < catalog_count; i++) {
        GrCustomEditCatalogEntry* entry = &out_store->catalog[i];
        const u8* data = bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE +
            (u32) record_count * GR_CUSTOM_EDIT_RECORD_SIZE +
            (u32) favorite_count * 4U +
            (u32) i * GR_CUSTOM_EDIT_CATALOG_ENTRY_SIZE;
        entry->stage_id_hash = grCustomEditReadU32(data);
        entry->package_stage_id_hash = grCustomEditReadU32(data + 4);
        entry->package_version = grCustomEditReadU16(data + 8);
        entry->identity_version = grCustomEditReadU16(data + 10);
        memcpy(entry->package_sha1, data + 12, GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE);
    }
    for (i = 0; i < order_count; i++) {
        out_store->catalog_order[i] = grCustomEditReadU32(
            bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE +
            (u32) record_count * GR_CUSTOM_EDIT_RECORD_SIZE +
            (u32) favorite_count * 4U +
            (u32) catalog_count * GR_CUSTOM_EDIT_CATALOG_ENTRY_SIZE + (u32) i * 4U);
    }
    for (i = 0; i < music_count; i++) {
        GrCustomEditMusicPreferences* entry = &out_store->music[i];
        u16 j;
        const u8* data = bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE + payload_size -
            (u32) (music_count - i) * GR_CUSTOM_EDIT_MUSIC_ENTRY_SIZE -
            (u32) random_count * 4U - (u32) name_count * GR_CUSTOM_EDIT_NAME_ENTRY_SIZE;
        entry->stage_id_hash = grCustomEditReadU32(data);
        entry->mode = data[4];
        entry->count = data[5];
        entry->reserved = grCustomEditReadU16(data + 6);
        for (j = 0; j < GR_CUSTOM_EDIT_MAX_MUSIC_TRACKS; j++)
            entry->track_keys[j] = grCustomEditReadU32(data + 8U + (u32) j * 4U);
    }
    for (i = 0; i < random_count; i++)
        out_store->random_disabled[i] = grCustomEditReadU32(bytes +
            GR_CUSTOM_EDIT_BANK_HEADER_SIZE + payload_size -
            (u32) (random_count - i) * 4U - (u32) name_count * GR_CUSTOM_EDIT_NAME_ENTRY_SIZE);
    for (i = 0; i < name_count; i++) {
        const u8* data = bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE + payload_size -
            (u32) (name_count - i) * GR_CUSTOM_EDIT_NAME_ENTRY_SIZE;
        out_store->names[i].stage_id_hash = grCustomEditReadU32(data);
        memcpy(out_store->names[i].name, data + 4, GR_CUSTOM_EDIT_NAME_LENGTH);
    }
    {
        u16 previous = 0;
        for (i = 0; i < motion_count; i++) {
            const u8* data = bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE + payload_size +
                (u32) i * GR_CUSTOM_EDIT_MOTION_ENTRY_SIZE;
            u16 index = grCustomEditReadU16(data), j;
            GrCustomEditMotion* motion;
            if (index >= record_count || (i && index <= previous) ||
                grCustomEditReadU16(data + 2) != 0 ||
                !(out_store->records[index].property_mask & GR_CUSTOM_EDIT_PROPERTY_MOTION)) {
                memset(out_store, 0, sizeof(*out_store));
                return GR_CUSTOM_EDIT_FORMAT_BAD_RECORD;
            }
            previous = index;
            motion = &out_store->records[index].motion;
            motion->type = data[4]; motion->count = data[5];
            motion->period = grCustomEditReadU16(data + 6);
            motion->phase = grCustomEditReadU16(data + 8);
            motion->reserved = grCustomEditReadU16(data + 10);
            for (j = 0; j < 4; j++) {
                motion->points[j].x = grCustomEditReadF32(data + 12 + (u32) j * 8);
                motion->points[j].y = grCustomEditReadF32(data + 16 + (u32) j * 8);
            }
        }
        if (grCustomEditMotionCount(out_store) != motion_count) {
            memset(out_store, 0, sizeof(*out_store));
            return GR_CUSTOM_EDIT_FORMAT_BAD_RECORD;
        }
    }
    {
        u32 offset = payload_size + motion_bytes, end = offset + shape_bytes;
        u16 expected = 0;
        for (i = 0; i < record_count; ++i) {
            unsigned int consumed;
            GrCustomEditShape decoded;
            const u8* data;
            if (!(out_store->records[i].property_mask & GR_CUSTOM_EDIT_PROPERTY_SHAPE)) continue;
            if (version < GR_CUSTOM_EDIT_FORMAT_V11 || expected >= shape_count || end - offset < 8)
                goto bad_shape;
            data = bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE + offset;
            if (grCustomEditReadU16(data) != i || grCustomEditReadU16(data + 2) != 0 ||
                (version < 13 && (grCustomEditReadU16(data + 4) & GRCES_HELPER_FLAG)) ||
                !grCustomEditShapeDecode(data + 4, end - offset - 4,
                    &decoded, &consumed)) goto bad_shape;
            if (consumed > GR_CUSTOM_EDIT_STORE_SHAPE_CAPACITY - out_store->shape_bytes ||
                out_store->shape_bytes > 0xFFFFU) goto bad_shape;
            out_store->records[i].shape_offset = (u16) out_store->shape_bytes;
            out_store->records[i].shape_size = (u16) consumed;
            memcpy(out_store->shape_data + out_store->shape_bytes, data + 4, consumed);
            out_store->shape_bytes += consumed;
            offset += consumed + 4;
            expected++;
        }
        if (expected != shape_count || offset != end) goto bad_shape;
    }
    {
        u32 offset = payload_size + motion_bytes + shape_bytes, end = offset + collision_bytes;
        u16 expected = 0;
        for (i = 0; i < record_count; ++i) {
            const u8* data;
            u32 length;
            GrCustomEditCollisionKinds decoded;
            GrCustomEditStoredOverride* record = &out_store->records[i];
            if (!(record->property_mask & GR_CUSTOM_EDIT_PROPERTY_COLLISION_KINDS)) continue;
            if (expected >= collision_count || end - offset < 4) goto bad_shape;
            data = bytes + GR_CUSTOM_EDIT_BANK_HEADER_SIZE + offset;
            length = 2U + (u32) grCustomEditReadU16(data + 2) * 4U;
            if (grCustomEditReadU16(data) != i || length > end - offset - 2 ||
                !grCustomEditCollisionDecode(data + 2, length, &decoded) ||
                length > GR_CUSTOM_EDIT_STORE_SHAPE_CAPACITY - out_store->shape_bytes) goto bad_shape;
            grCustomEditStoreBlob(out_store, data + 2, (u16) length,
                &record->collision_offset, &record->collision_size);
            offset += length + 2;
            expected++;
        }
        if (expected != collision_count || offset != end) goto bad_shape;
    }
    result = grCustomEditFormatValidateStore(out_store);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) {
        memset(out_store, 0, sizeof(*out_store));
        return result;
    }
    if (grCustomEditCountStages(out_store) != stage_count) {
        memset(out_store, 0, sizeof(*out_store));
        return GR_CUSTOM_EDIT_FORMAT_BAD_HEADER;
    }
    *out_generation =
        grCustomEditReadU32(bytes + GR_CUSTOM_EDIT_HEADER_GENERATION_OFFSET);
    return GR_CUSTOM_EDIT_FORMAT_OK;
bad_shape:
    memset(out_store, 0, sizeof(*out_store));
    return GR_CUSTOM_EDIT_FORMAT_BAD_RECORD;
}

static int grCustomEditCompareRecords(const GrCustomEditStoredOverride* lhs,
                                      const GrCustomEditStoredOverride* rhs)
{
    if (lhs->stage_id_hash != rhs->stage_id_hash) {
        return lhs->stage_id_hash < rhs->stage_id_hash ? -1 : 1;
    }
    if (lhs->component_id_hash != rhs->component_id_hash) {
        return lhs->component_id_hash < rhs->component_id_hash ? -1 : 1;
    }
    if (lhs->component_id_hash == 0) {
        if (lhs->property_mask != rhs->property_mask) {
            return lhs->property_mask < rhs->property_mask ? -1 : 1;
        }
        if (lhs->duplicate_ordinal != rhs->duplicate_ordinal) {
            return lhs->duplicate_ordinal < rhs->duplicate_ordinal ? -1 : 1;
        }
    }
    return 0;
}

static void grCustomEditSortStore(GrCustomEditStore* store)
{
    u16 i;

    for (i = 1; i < store->record_count; i++) {
        GrCustomEditStoredOverride value = store->records[i];
        u16 insert_at = i;

        while (insert_at > 0 &&
               grCustomEditCompareRecords(
                   &value, &store->records[insert_at - 1]) < 0)
        {
            store->records[insert_at] = store->records[insert_at - 1];
            insert_at--;
        }
        store->records[insert_at] = value;
    }
}

GrCustomEditFormatResult grCustomEditFormatReplaceStage(
    const GrCustomEditStore* source, u32 stage_id_hash,
    const GrCustomEditOverride* replacements, u16 replacement_count,
    GrCustomEditStore* out_store)
{
    GrCustomEditFormatResult result;
    u16 i;

    if (source == NULL || out_store == NULL ||
        (replacement_count != 0 && replacements == NULL) ||
        stage_id_hash == 0)
    {
        return GR_CUSTOM_EDIT_FORMAT_NULL;
    }
    result = grCustomEditFormatValidateStore(source);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) {
        return result;
    }
    if (replacement_count > GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE) {
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_STAGE_RECORDS;
    }

    if (source == out_store) return GR_CUSTOM_EDIT_FORMAT_NULL;
    *out_store = *source;
    out_store->record_count = 0;
    out_store->shape_bytes = 0;
    memset(out_store->shape_data, 0, sizeof(out_store->shape_data));
    memset(out_store->records, 0, sizeof(out_store->records));
    for (i = 0; i < source->record_count; i++) {
        if (source->records[i].stage_id_hash != stage_id_hash) {
            if (out_store->record_count >= GR_CUSTOM_EDIT_MAX_RECORDS) {
                return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_RECORDS;
            }
            if (!grCustomEditCopyStoredRecord(source, i, out_store)) {
                memset(out_store, 0, sizeof(*out_store));
                return GR_CUSTOM_EDIT_FORMAT_BANK_TOO_SMALL;
            }
        }
    }
    for (i = 0; i < replacement_count; i++) {
        if (replacements[i].stage_id_hash != stage_id_hash) {
            memset(out_store, 0, sizeof(*out_store));
            return GR_CUSTOM_EDIT_FORMAT_BAD_RECORD;
        }
        if (out_store->record_count >= GR_CUSTOM_EDIT_MAX_RECORDS) {
            memset(out_store, 0, sizeof(*out_store));
            return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_RECORDS;
        }
        result = grCustomEditFormatAppendRecord(out_store, &replacements[i]);
        if (result != GR_CUSTOM_EDIT_FORMAT_OK) {
            memset(out_store, 0, sizeof(*out_store));
            return result;
        }
    }
    grCustomEditSortStore(out_store);
    result = grCustomEditFormatValidateStore(out_store);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) {
        memset(out_store, 0, sizeof(*out_store));
    }
    return result;
}

GrCustomEditFormatResult grCustomEditFormatDeleteStage(
    const GrCustomEditStore* source, u32 stage_id_hash,
    GrCustomEditStore* out_store)
{
    return grCustomEditFormatReplaceStage(source, stage_id_hash, NULL, 0,
                                          out_store);
}

GrCustomEditFormatResult grCustomEditFormatReplaceFavorites(
    const GrCustomEditStore* source, const u32* keys, u16 count,
    GrCustomEditStore* out_store)
{
    GrCustomEditFormatResult result;
    u32 sorted[GR_CUSTOM_EDIT_MAX_FAVORITES];
    u16 i, j;
    if (source == NULL || out_store == NULL || (count != 0 && keys == NULL))
        return GR_CUSTOM_EDIT_FORMAT_NULL;
    if (count > GR_CUSTOM_EDIT_MAX_FAVORITES)
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_FAVORITES;
    result = grCustomEditFormatValidateStore(source);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) return result;
    for (i = 0; i < count; i++) {
        u32 key = keys[i];
        if (key == 0) return GR_CUSTOM_EDIT_FORMAT_BAD_FAVORITES;
        j = i;
        while (j != 0 && sorted[j - 1] > key) {
            sorted[j] = sorted[j - 1];
            j--;
        }
        if (j != 0 && sorted[j - 1] == key)
            return GR_CUSTOM_EDIT_FORMAT_BAD_FAVORITES;
        sorted[j] = key;
    }
    if (source != out_store) *out_store = *source;
    out_store->favorite_count = count;
    out_store->favorites_reserved = 0;
    memset(out_store->favorite_keys, 0, sizeof(out_store->favorite_keys));
    memcpy(out_store->favorite_keys, sorted, (u32) count * sizeof(u32));
    return GR_CUSTOM_EDIT_FORMAT_OK;
}

u16 grCustomEditFormatCopyFavorites(const GrCustomEditStore* store,
                                    u32* out_keys, u16 capacity)
{
    u16 count;
    if (store == NULL) return 0;
    count = store->favorite_count < capacity ? store->favorite_count : capacity;
    if (out_keys != NULL)
        memcpy(out_keys, store->favorite_keys, (u32) count * sizeof(u32));
    return store->favorite_count;
}

u16 grCustomEditFormatCopyCatalog(const GrCustomEditStore* store,
    GrCustomEditCatalogEntry* out_entries, u16 capacity)
{
    u16 count;
    if (store == NULL) return 0;
    count = store->catalog_count < capacity ? store->catalog_count : capacity;
    if (out_entries != NULL && count != 0)
        memcpy(out_entries, store->catalog, (u32) count * sizeof(*out_entries));
    return store->catalog_count;
}

u16 grCustomEditFormatCopyCatalogOrder(const GrCustomEditStore* store,
    u32* out_ids, u16 capacity)
{
    u16 count;
    if (store == NULL) return 0;
    count = store->catalog_order_count < capacity ? store->catalog_order_count : capacity;
    if (out_ids != NULL && count != 0)
        memcpy(out_ids, store->catalog_order, (u32) count * sizeof(*out_ids));
    return store->catalog_order_count;
}

u16 grCustomEditFormatCopyMusicPreferences(const GrCustomEditStore* store,
    GrCustomEditMusicPreferences* out_entries, u16 capacity)
{
    u16 count;
    if (store == NULL) return 0;
    count = store->music_count < capacity ? store->music_count : capacity;
    if (out_entries != NULL && count)
        memcpy(out_entries, store->music, (u32) count * sizeof(*out_entries));
    return store->music_count;
}

bool grCustomEditFormatGetMusicPreferences(const GrCustomEditStore* store,
    u32 stage_id_hash, GrCustomEditMusicPreferences* out_entry)
{
    u16 i;
    if (out_entry != NULL) memset(out_entry, 0, sizeof(*out_entry));
    if (store == NULL || !stage_id_hash) return false;
    for (i = 0; i < store->music_count; i++) {
        if (store->music[i].stage_id_hash != stage_id_hash) continue;
        if (out_entry != NULL) *out_entry = store->music[i];
        return true;
    }
    return false;
}

GrCustomEditFormatResult grCustomEditFormatReplaceMusicPreferences(
    const GrCustomEditStore* source, u32 stage_id_hash, u8 mode, u8 count,
    const u32* keys, GrCustomEditStore* out_store)
{
    GrCustomEditFormatResult result;
    GrCustomEditMusicPreferences value;
    u16 i, j, position;
    bool found;
    if (source == NULL || out_store == NULL || !stage_id_hash ||
        (count && keys == NULL)) return GR_CUSTOM_EDIT_FORMAT_NULL;
    result = grCustomEditFormatValidateStore(source);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) return result;
    if (mode > GR_CUSTOM_EDIT_MUSIC_PLAYLIST ||
        count > GR_CUSTOM_EDIT_MAX_MUSIC_TRACKS ||
        (mode != GR_CUSTOM_EDIT_MUSIC_PLAYLIST && count != 0) ||
        (mode == GR_CUSTOM_EDIT_MUSIC_PLAYLIST && count == 0))
        return GR_CUSTOM_EDIT_FORMAT_BAD_MUSIC;
    for (i = 0; i < source->catalog_count; i++)
        if (source->catalog[i].stage_id_hash == stage_id_hash &&
            grCustomEditCatalogIsHidden(&source->catalog[i]))
            return GR_CUSTOM_EDIT_FORMAT_BAD_MUSIC;
    memset(&value, 0, sizeof(value));
    value.stage_id_hash = stage_id_hash;
    value.mode = mode;
    value.count = count;
    for (i = 0; i < count; i++) {
        if (!keys[i]) return GR_CUSTOM_EDIT_FORMAT_BAD_MUSIC;
        for (j = 0; j < i; j++)
            if (keys[j] == keys[i]) return GR_CUSTOM_EDIT_FORMAT_BAD_MUSIC;
        value.track_keys[i] = keys[i];
    }
    for (position = 0; position < source->music_count; position++)
        if (source->music[position].stage_id_hash >= stage_id_hash) break;
    found = position < source->music_count &&
        source->music[position].stage_id_hash == stage_id_hash;
    if (!found && mode != GR_CUSTOM_EDIT_MUSIC_DEFAULT &&
        source->music_count == GR_CUSTOM_EDIT_MAX_MUSIC_STAGES)
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_MUSIC_ENTRIES;
    if (source != out_store) *out_store = *source;
    if (mode == GR_CUSTOM_EDIT_MUSIC_DEFAULT) {
        if (found) {
            for (i = position; i + 1U < out_store->music_count; i++)
                out_store->music[i] = out_store->music[i + 1U];
            out_store->music_count--;
            memset(&out_store->music[out_store->music_count], 0, sizeof(value));
        }
    } else {
        if (!found) {
            for (i = out_store->music_count; i > position; i--)
                out_store->music[i] = out_store->music[i - 1U];
            out_store->music_count++;
        }
        out_store->music[position] = value;
    }
    return GR_CUSTOM_EDIT_FORMAT_OK;
}

u16 grCustomEditFormatCopyRandomDisabled(const GrCustomEditStore* store,
    u32* out_ids, u16 capacity)
{
    u16 count;
    if (store == NULL) return 0;
    count = store->random_disabled_count < capacity ?
        store->random_disabled_count : capacity;
    if (out_ids != NULL && count)
        memcpy(out_ids, store->random_disabled, (u32) count * sizeof(u32));
    return store->random_disabled_count;
}

bool grCustomEditFormatRandomEnabled(const GrCustomEditStore* store, u32 id)
{
    return id != 0 && (store == NULL || !grCustomEditIdsContain(
        store->random_disabled, store->random_disabled_count, id));
}

GrCustomEditFormatResult grCustomEditFormatSetRandomEnabled(
    const GrCustomEditStore* source, u32 id, bool enabled,
    GrCustomEditStore* out_store)
{
    GrCustomEditFormatResult result;
    u16 i, position;
    bool found;
    if (source == NULL || out_store == NULL || !id)
        return GR_CUSTOM_EDIT_FORMAT_NULL;
    result = grCustomEditFormatValidateStore(source);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) return result;
    for (i = 0; i < source->catalog_count; i++)
        if (source->catalog[i].stage_id_hash == id &&
            grCustomEditCatalogIsHidden(&source->catalog[i]))
            return GR_CUSTOM_EDIT_FORMAT_BAD_RANDOM;
    for (position = 0; position < source->random_disabled_count; position++)
        if (source->random_disabled[position] >= id) break;
    found = position < source->random_disabled_count &&
        source->random_disabled[position] == id;
    if (!enabled && !found &&
        source->random_disabled_count == GR_CUSTOM_EDIT_MAX_RANDOM_DISABLED)
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_RANDOM_ENTRIES;
    if (source != out_store) *out_store = *source;
    if (enabled && found) {
        for (i = position; i + 1U < out_store->random_disabled_count; i++)
            out_store->random_disabled[i] = out_store->random_disabled[i + 1U];
        out_store->random_disabled[--out_store->random_disabled_count] = 0;
    } else if (!enabled && !found) {
        for (i = out_store->random_disabled_count; i > position; i--)
            out_store->random_disabled[i] = out_store->random_disabled[i - 1U];
        out_store->random_disabled[position] = id;
        out_store->random_disabled_count++;
    }
    return GR_CUSTOM_EDIT_FORMAT_OK;
}

GrCustomEditFormatResult grCustomEditFormatReorderCatalog(
    const GrCustomEditStore* source, const u32* ordered_ids, u16 count,
    GrCustomEditStore* out_store)
{
    u32 order[GR_CUSTOM_EDIT_MAX_CATALOG_ORDER];
    u16 i, j, merged_count = count;
    GrCustomEditFormatResult result;
    if (source == NULL || out_store == NULL || source == out_store ||
        (count != 0 && ordered_ids == NULL)) return GR_CUSTOM_EDIT_FORMAT_NULL;
    result = grCustomEditFormatValidateStore(source);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) return result;
    if (count > GR_CUSTOM_EDIT_MAX_CATALOG_ORDER)
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_CATALOG_ENTRIES;
    for (i = 0; i < count; i++) {
        if (!ordered_ids[i] || grCustomEditIdsContain(order, i, ordered_ids[i]))
            return GR_CUSTOM_EDIT_FORMAT_BAD_CATALOG;
        for (j = 0; j < source->catalog_count; j++) {
            if (source->catalog[j].stage_id_hash == ordered_ids[i] &&
                grCustomEditCatalogIsHidden(&source->catalog[j]))
                return GR_CUSTOM_EDIT_FORMAT_BAD_CATALOG;
        }
        order[i] = ordered_ids[i];
    }
    /* Installed packages may change. Keep ordering IDs that this ISO cannot
     * currently resolve instead of discarding another package's preferences. */
    for (i = 0; i < source->catalog_order_count; i++) {
        u32 id = source->catalog_order[i];
        if (grCustomEditIdsContain(order, merged_count, id)) continue;
        if (merged_count == GR_CUSTOM_EDIT_MAX_CATALOG_ORDER)
            return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_CATALOG_ENTRIES;
        order[merged_count++] = id;
    }
    *out_store = *source;
    out_store->catalog_order_count = merged_count;
    memset(out_store->catalog_order, 0, sizeof(out_store->catalog_order));
    memcpy(out_store->catalog_order, order, (u32) merged_count * sizeof(u32));
    return GR_CUSTOM_EDIT_FORMAT_OK;
}

static bool grCustomEditCatalogIdUsed(const GrCustomEditStore* store, u32 id)
{
    u16 i;
    if (!id || grCustomEditIdsContain(store->catalog_order,
            store->catalog_order_count, id)) return true;
    for (i = 0; i < store->catalog_count; i++) {
        if (store->catalog[i].stage_id_hash == id ||
            store->catalog[i].package_stage_id_hash == id) return true;
    }
    for (i = 0; i < store->record_count; i++)
        if (store->records[i].stage_id_hash == id) return true;
    for (i = 0; i < store->music_count; i++)
        if (store->music[i].stage_id_hash == id) return true;
    for (i = 0; i < store->name_count; i++)
        if (store->names[i].stage_id_hash == id) return true;
    if (grCustomEditIdsContain(store->random_disabled,
            store->random_disabled_count, id)) return true;
    return false;
}

static GrCustomEditFormatResult grCustomEditDuplicateStage(
    const GrCustomEditStore* source, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, GrCustomEditStore* out_store, u32* out_new_id,
    bool copy_geometry, bool random_enabled, u16 insertion_index)
{
    GrCustomEditFormatResult result;
    GrCustomEditCatalogEntry entry;
    GrCustomEditBaseIdentity record_identity;
    u32 id;
    u16 i, source_records = 0, source_position, attempts = 0;
    bool bound = false;
    if (source == NULL || package == NULL || out_new_id == NULL ||
        source_stage_id_hash == 0) return GR_CUSTOM_EDIT_FORMAT_NULL;
    memset(&entry, 0, sizeof(entry));
    entry.stage_id_hash = package->stage_id_hash == 1U ? 2U : 1U;
    entry.package_stage_id_hash = package->stage_id_hash;
    entry.package_version = package->package_version;
    entry.identity_version = package->identity_version;
    memcpy(entry.package_sha1, package->package_sha1, sizeof(entry.package_sha1));
    if (!grCustomEditCatalogIdentityValid(&entry))
        return GR_CUSTOM_EDIT_FORMAT_BASE_MISMATCH;
    result = grCustomEditFormatReorderCatalog(source, current_order,
        order_count, out_store);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) return result;
    if (source->catalog_count == GR_CUSTOM_EDIT_MAX_CATALOG ||
        out_store->catalog_order_count == GR_CUSTOM_EDIT_MAX_CATALOG_ORDER)
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_CATALOG_ENTRIES;
    for (i = 0; i < source->catalog_count; i++) {
        const GrCustomEditCatalogEntry* original = &source->catalog[i];
        if (original->stage_id_hash != source_stage_id_hash) continue;
        if (grCustomEditCatalogIsHidden(original) ||
            original->package_stage_id_hash != package->stage_id_hash ||
            original->package_version != package->package_version ||
            original->identity_version != package->identity_version ||
            memcmp(original->package_sha1, package->package_sha1,
                GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE) != 0)
            return GR_CUSTOM_EDIT_FORMAT_BASE_MISMATCH;
        bound = true;
    }
    /* Protected imported originals retain their native order/music ID while
     * their immutable editor template has a separate GRCS identity. Template
     * copies inherit no source geometry; the source must still be in the
     * validated catalog order below. Geometry copies require exact binding. */
    if (copy_geometry && !bound && source_stage_id_hash != package->stage_id_hash)
        return GR_CUSTOM_EDIT_FORMAT_BASE_MISMATCH;
    record_identity = *package;
    record_identity.stage_id_hash = source_stage_id_hash;
    for (i = 0; i < source->record_count; i++) {
        if (!copy_geometry ||
            source->records[i].stage_id_hash != source_stage_id_hash) continue;
        if (source->records[i].base_package_version != record_identity.package_version ||
            source->records[i].base_identity_version != record_identity.identity_version ||
            memcmp(source->records[i].base_package_sha1, record_identity.package_sha1,
                GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE) != 0)
            return GR_CUSTOM_EDIT_FORMAT_BASE_MISMATCH;
        source_records++;
    }
    if (source->record_count + source_records > GR_CUSTOM_EDIT_MAX_RECORDS)
        return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_RECORDS;
    for (source_position = 0; source_position < out_store->catalog_order_count;
         source_position++)
        if (out_store->catalog_order[source_position] == source_stage_id_hash) break;
    if (source_position == out_store->catalog_order_count)
        return GR_CUSTOM_EDIT_FORMAT_BAD_CATALOG;
    id = source->next_catalog_id ? source->next_catalog_id : 1U;
    while (id == package->stage_id_hash || grCustomEditCatalogIdUsed(out_store, id)) {
        id++;
        if (!id) id = 1U;
        if (++attempts > GR_CUSTOM_EDIT_MAX_RECORDS +
            GR_CUSTOM_EDIT_MAX_CATALOG_ORDER + 2U * GR_CUSTOM_EDIT_MAX_CATALOG +
            GR_CUSTOM_EDIT_MAX_MUSIC_STAGES + GR_CUSTOM_EDIT_MAX_RANDOM_DISABLED + GR_CUSTOM_EDIT_MAX_NAMES)
            return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_CATALOG_ENTRIES;
    }
    if (insertion_index != 0xFFFFU) {
        if (insertion_index > order_count) return GR_CUSTOM_EDIT_FORMAT_BAD_CATALOG;
        source_position = insertion_index - 1U;
    }
    entry.stage_id_hash = id;
    out_store->catalog[out_store->catalog_count++] = entry;
    source_position++;
    for (i = out_store->catalog_order_count; i > source_position; i--)
        out_store->catalog_order[i] = out_store->catalog_order[i - 1U];
    out_store->catalog_order[source_position] = id;
    out_store->catalog_order_count++;
    out_store->next_catalog_id = id + 1U;
    if (!out_store->next_catalog_id) out_store->next_catalog_id = 1U;
    for (i = 0; i < source->record_count; i++) {
        GrCustomEditStoredOverride* copy;
        if (!copy_geometry ||
            source->records[i].stage_id_hash != source_stage_id_hash) continue;
        copy = &out_store->records[out_store->record_count++];
        *copy = source->records[i];
        copy->stage_id_hash = id;
    }
    for (i = 0; i < source->music_count; i++) {
        const GrCustomEditMusicPreferences* music = &source->music[i];
        if (music->stage_id_hash != source_stage_id_hash) continue;
        result = grCustomEditFormatReplaceMusicPreferences(out_store, id,
            music->mode, music->count, music->track_keys, out_store);
        if (result != GR_CUSTOM_EDIT_FORMAT_OK) return result;
        break;
    }
    if (!random_enabled) {
        result = grCustomEditFormatSetRandomEnabled(out_store, id, false, out_store);
        if (result != GR_CUSTOM_EDIT_FORMAT_OK) return result;
    }
    for (i = 0; i < source->name_count; i++) {
        char name[GR_CUSTOM_EDIT_NAME_LENGTH];
        if (source->names[i].stage_id_hash != source_stage_id_hash) continue;
        grCustomEditFormatCopyName(source->names[i].name, id, name);
        result = grCustomEditFormatReplaceStageName(out_store, id, name, out_store);
        if (result != GR_CUSTOM_EDIT_FORMAT_OK) return result;
        break;
    }
    grCustomEditSortStore(out_store);
    result = grCustomEditFormatValidateStore(out_store);
    if (result == GR_CUSTOM_EDIT_FORMAT_OK) *out_new_id = id;
    return result;
}

GrCustomEditFormatResult grCustomEditFormatDuplicateStage(
    const GrCustomEditStore* source, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, GrCustomEditStore* out_store, u32* out_new_id)
{
    return grCustomEditDuplicateStage(source, source_stage_id_hash, package,
        current_order, order_count, out_store, out_new_id, true,
        grCustomEditFormatRandomEnabled(source, source_stage_id_hash), 0xFFFFU);
}

GrCustomEditFormatResult grCustomEditFormatDuplicateTemplate(
    const GrCustomEditStore* source, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, GrCustomEditStore* out_store, u32* out_new_id)
{
    return grCustomEditDuplicateStage(source, source_stage_id_hash, package,
        current_order, order_count, out_store, out_new_id, false,
        grCustomEditFormatRandomEnabled(source, source_stage_id_hash), 0xFFFFU);
}

GrCustomEditFormatResult grCustomEditFormatDuplicateWithRandom(
    const GrCustomEditStore* source, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, GrCustomEditStore* out_store, u32* out_new_id,
    bool copy_geometry, bool random_enabled)
{
    return grCustomEditDuplicateStage(source, source_stage_id_hash, package,
        current_order, order_count, out_store, out_new_id, copy_geometry,
        random_enabled, 0xFFFFU);
}

GrCustomEditFormatResult grCustomEditFormatDuplicateAt(
    const GrCustomEditStore* source, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, GrCustomEditStore* out_store, u32* out_new_id,
    bool copy_geometry, bool random_enabled, u16 insertion_index)
{
    return grCustomEditDuplicateStage(source, source_stage_id_hash, package,
        current_order, order_count, out_store, out_new_id, copy_geometry,
        random_enabled, insertion_index);
}

GrCustomEditFormatResult grCustomEditFormatDeleteCatalogStage(
    const GrCustomEditStore* source, u32 stage_id_hash,
    const u32* current_order, u16 order_count, GrCustomEditStore* out_store)
{
    GrCustomEditFormatResult result;
    u16 i, count;
    bool copy = false;
    if (!stage_id_hash) return GR_CUSTOM_EDIT_FORMAT_NULL;
    result = grCustomEditFormatReorderCatalog(source, current_order, order_count, out_store);
    if (result != GR_CUSTOM_EDIT_FORMAT_OK) return result;
    if (!grCustomEditIdsContain(out_store->catalog_order,
            out_store->catalog_order_count, stage_id_hash))
        return GR_CUSTOM_EDIT_FORMAT_BAD_CATALOG;
    count = 0;
    for (i = 0; i < source->catalog_count; i++) {
        if (source->catalog[i].stage_id_hash == stage_id_hash) {
            if (grCustomEditCatalogIsHidden(&source->catalog[i]))
                return GR_CUSTOM_EDIT_FORMAT_BAD_CATALOG;
            copy = true;
        } else out_store->catalog[count++] = source->catalog[i];
    }
    if (!copy) {
        GrCustomEditCatalogEntry* hidden;
        if (count == GR_CUSTOM_EDIT_MAX_CATALOG)
            return GR_CUSTOM_EDIT_FORMAT_TOO_MANY_CATALOG_ENTRIES;
        hidden = &out_store->catalog[count++];
        memset(hidden, 0, sizeof(*hidden));
        hidden->stage_id_hash = hidden->package_stage_id_hash = stage_id_hash;
    }
    out_store->catalog_count = count;
    count = 0;
    for (i = 0; i < source->name_count; i++)
        if (source->names[i].stage_id_hash != stage_id_hash)
            out_store->names[count++] = source->names[i];
    out_store->name_count = count;
    memset(out_store->names + count, 0,
        (GR_CUSTOM_EDIT_MAX_NAMES - count) * sizeof(out_store->names[0]));
    count = 0;
    for (i = 0; i < source->random_disabled_count; i++)
        if (source->random_disabled[i] != stage_id_hash)
            out_store->random_disabled[count++] = source->random_disabled[i];
    out_store->random_disabled_count = count;
    memset(out_store->random_disabled + count, 0,
        (GR_CUSTOM_EDIT_MAX_RANDOM_DISABLED - count) * sizeof(u32));
    count = 0;
    for (i = 0; i < source->record_count; i++)
        if (source->records[i].stage_id_hash != stage_id_hash)
            out_store->records[count++] = source->records[i];
    out_store->record_count = count;
    count = 0;
    for (i = 0; i < source->music_count; i++)
        if (source->music[i].stage_id_hash != stage_id_hash)
            out_store->music[count++] = source->music[i];
    out_store->music_count = count;
    memset(out_store->music + count, 0,
        (GR_CUSTOM_EDIT_MAX_MUSIC_STAGES - count) * sizeof(out_store->music[0]));
    count = 0;
    for (i = 0; i < out_store->catalog_order_count; i++)
        if (out_store->catalog_order[i] != stage_id_hash)
            out_store->catalog_order[count++] = out_store->catalog_order[i];
    out_store->catalog_order_count = count;
    return grCustomEditFormatValidateStore(out_store);
}

u16 grCustomEditFormatListStages(const GrCustomEditStore* store,
                                 u32* out_stage_ids, u16 capacity)
{
    u16 stage_count = 0;
    u16 i;

    if (store == NULL) {
        return 0;
    }
    for (i = 0; i < store->record_count; i++) {
        u16 j;

        for (j = 0; j < i; j++) {
            if (store->records[j].stage_id_hash ==
                store->records[i].stage_id_hash)
            {
                break;
            }
        }
        if (j == i) {
            if (out_stage_ids != NULL && stage_count < capacity) {
                out_stage_ids[stage_count] =
                    store->records[i].stage_id_hash;
            }
            stage_count++;
        }
    }
    return stage_count;
}

u16 grCustomEditFormatCopyStage(const GrCustomEditStore* store,
                                u32 stage_id_hash,
                                GrCustomEditOverride* out_records,
                                u16 capacity)
{
    u16 record_count = 0;
    u16 i;

    if (store == NULL || stage_id_hash == 0) {
        return 0;
    }
    for (i = 0; i < store->record_count; i++) {
        if (store->records[i].stage_id_hash == stage_id_hash) {
            if (out_records != NULL && record_count < capacity) {
                if (!grCustomEditFormatGetRecord(store, i, &out_records[record_count])) return 0;
            }
            record_count++;
        }
    }
    return record_count;
}

GrCustomEditFormatResult grCustomEditFormatGetStageIdentity(
    const GrCustomEditStore* store, u32 stage_id_hash,
    GrCustomEditBaseIdentity* out_identity)
{
    u16 i;

    if (store == NULL || out_identity == NULL || stage_id_hash == 0) {
        return GR_CUSTOM_EDIT_FORMAT_NULL;
    }
    for (i = 0; i < store->record_count; i++) {
        const GrCustomEditStoredOverride* record = &store->records[i];

        if (record->stage_id_hash != stage_id_hash) {
            continue;
        }
        out_identity->stage_id_hash = record->stage_id_hash;
        out_identity->package_version = record->base_package_version;
        out_identity->identity_version = record->base_identity_version;
        memcpy(out_identity->package_sha1, record->base_package_sha1,
               GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE);
        return GR_CUSTOM_EDIT_FORMAT_OK;
    }
    memset(out_identity, 0, sizeof(*out_identity));
    return GR_CUSTOM_EDIT_FORMAT_BAD_RECORD;
}

bool grCustomEditFormatStoresEqual(const GrCustomEditStore* lhs,
                                   const GrCustomEditStore* rhs)
{
    u16 i;

    if (lhs == NULL || rhs == NULL ||
        lhs->record_count > GR_CUSTOM_EDIT_MAX_RECORDS ||
        rhs->record_count > GR_CUSTOM_EDIT_MAX_RECORDS ||
        lhs->shape_bytes > GR_CUSTOM_EDIT_STORE_SHAPE_CAPACITY ||
        rhs->shape_bytes > GR_CUSTOM_EDIT_STORE_SHAPE_CAPACITY ||
        lhs->record_count != rhs->record_count ||
        lhs->reserved != rhs->reserved ||
        lhs->favorite_count != rhs->favorite_count ||
        lhs->favorites_reserved != rhs->favorites_reserved ||
        lhs->catalog_count != rhs->catalog_count ||
        lhs->catalog_order_count != rhs->catalog_order_count ||
        lhs->next_catalog_id != rhs->next_catalog_id ||
        lhs->music_count != rhs->music_count ||
        lhs->music_reserved != rhs->music_reserved ||
        lhs->random_disabled_count != rhs->random_disabled_count ||
        lhs->random_reserved != rhs->random_reserved ||
        lhs->name_count != rhs->name_count || lhs->names_reserved != rhs->names_reserved)
    {
        return false;
    }
    for (i = 0; i < lhs->record_count; i++) {
        if (memcmp(&lhs->records[i], &rhs->records[i],
                   GR_CUSTOM_EDIT_OVERRIDE_PREFIX_SIZE) != 0 ||
            lhs->records[i].collision_size != rhs->records[i].collision_size ||
            lhs->records[i].collision_offset > lhs->shape_bytes ||
            rhs->records[i].collision_offset > rhs->shape_bytes ||
            lhs->records[i].collision_size > lhs->shape_bytes - lhs->records[i].collision_offset ||
            rhs->records[i].collision_size > rhs->shape_bytes - rhs->records[i].collision_offset ||
            memcmp(lhs->shape_data + lhs->records[i].collision_offset,
                   rhs->shape_data + rhs->records[i].collision_offset,
                   lhs->records[i].collision_size) != 0 ||
            lhs->records[i].shape_size != rhs->records[i].shape_size ||
            lhs->records[i].shape_offset > lhs->shape_bytes ||
            rhs->records[i].shape_offset > rhs->shape_bytes ||
            lhs->records[i].shape_size > lhs->shape_bytes - lhs->records[i].shape_offset ||
            rhs->records[i].shape_size > rhs->shape_bytes - rhs->records[i].shape_offset ||
            memcmp(lhs->shape_data + lhs->records[i].shape_offset,
                   rhs->shape_data + rhs->records[i].shape_offset,
                   lhs->records[i].shape_size) != 0)
        {
            return false;
        }
    }
    if (memcmp(lhs->favorite_keys, rhs->favorite_keys,
               (u32) lhs->favorite_count * sizeof(u32)) != 0) return false;
    if (memcmp(lhs->catalog, rhs->catalog,
               (u32) lhs->catalog_count * sizeof(lhs->catalog[0])) != 0 ||
        memcmp(lhs->catalog_order, rhs->catalog_order,
               (u32) lhs->catalog_order_count * sizeof(u32)) != 0) return false;
    if (memcmp(lhs->music, rhs->music,
               (u32) lhs->music_count * sizeof(lhs->music[0])) != 0) return false;
    if (memcmp(lhs->random_disabled, rhs->random_disabled,
               (u32) lhs->random_disabled_count * sizeof(u32)) != 0) return false;
    if (memcmp(lhs->names, rhs->names,
               (u32) lhs->name_count * sizeof(lhs->names[0])) != 0) return false;
    return true;
}

#endif
