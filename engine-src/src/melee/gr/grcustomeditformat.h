#ifndef MELEE_GR_GRCUSTOMEDITFORMAT_H
#define MELEE_GR_GRCUSTOMEDITFORMAT_H

#include <Runtime/platform.h>
#if defined(__MWERKS__)
#include <melee/gr/grcustomeditmotion.h>
#include <melee/gr/grcustomeditshape.h>
#include <melee/gr/grcustomeditcollision.h>
#else
#include "grcustomeditmotion.h"
#include "grcustomeditshape.h"
#include "grcustomeditcollision.h"
#endif

#if MELEE_STAGE_BUILDER_MOD

#define GR_CUSTOM_EDIT_FORMAT_MAGIC 0x4D534245U
#define GR_CUSTOM_EDIT_FORMAT_VERSION 13U
#define GR_CUSTOM_EDIT_FORMAT_V12 12U
#define GR_CUSTOM_EDIT_FORMAT_V11 11U
#define GR_CUSTOM_EDIT_FORMAT_V10 10U
#define GR_CUSTOM_EDIT_FORMAT_V9 9U
#define GR_CUSTOM_EDIT_MOTION_ENTRY_SIZE 44U
#define GR_CUSTOM_EDIT_FORMAT_V8 8U
#define GR_CUSTOM_EDIT_FORMAT_V7 7U
#define GR_CUSTOM_EDIT_FORMAT_V6 6U
#define GR_CUSTOM_EDIT_FORMAT_V5 5U
#define GR_CUSTOM_EDIT_FORMAT_V4 4U
#define GR_CUSTOM_EDIT_FORMAT_V3 3U
#define GR_CUSTOM_EDIT_FORMAT_V2 2U
#define GR_CUSTOM_EDIT_BANK_HEADER_SIZE 64U
#define GR_CUSTOM_EDIT_RECORD_SIZE 80U
#define GR_CUSTOM_EDIT_MAX_RECORDS 384U
#define GR_CUSTOM_EDIT_MAX_STAGES 32U
#define GR_CUSTOM_EDIT_MAX_RECORDS_PER_STAGE 128U
#define GR_CUSTOM_EDIT_MAX_FAVORITES 128U
#define GR_CUSTOM_EDIT_MAX_CATALOG 32U
#define GR_CUSTOM_EDIT_MAX_CATALOG_ORDER 128U
#define GR_CUSTOM_EDIT_CATALOG_ENTRY_SIZE 32U
#define GR_CUSTOM_EDIT_MAX_MUSIC_STAGES 128U
#define GR_CUSTOM_EDIT_MAX_MUSIC_TRACKS 16U
#define GR_CUSTOM_EDIT_MUSIC_ENTRY_SIZE 72U
#define GR_CUSTOM_EDIT_MAX_RANDOM_DISABLED 128U
#define GR_CUSTOM_EDIT_MAX_NAMES 128U
#define GR_CUSTOM_EDIT_NAME_LENGTH 32U
#define GR_CUSTOM_EDIT_NAME_ENTRY_SIZE 36U
#define GR_CUSTOM_EDIT_BASE_IDENTITY_VERSION 1U
#define GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE 20U

#define GR_CUSTOM_EDIT_PROPERTY_POSITION 0x00000001U
#define GR_CUSTOM_EDIT_PROPERTY_ROTATION 0x00000002U
#define GR_CUSTOM_EDIT_PROPERTY_SCALE 0x00000004U
#define GR_CUSTOM_EDIT_PROPERTY_HIDDEN 0x00000008U
#define GR_CUSTOM_EDIT_PROPERTY_DROP_THROUGH 0x00000010U
#define GR_CUSTOM_EDIT_PROPERTY_LEFT_LEDGE 0x00000020U
#define GR_CUSTOM_EDIT_PROPERTY_RIGHT_LEDGE 0x00000040U
#define GR_CUSTOM_EDIT_PROPERTY_TECHABLE 0x00000080U
#define GR_CUSTOM_EDIT_PROPERTY_MATERIAL 0x00000100U
#define GR_CUSTOM_EDIT_PROPERTY_TRACTION 0x00000200U
#define GR_CUSTOM_EDIT_PROPERTY_LAYER 0x00000400U
#define GR_CUSTOM_EDIT_PROPERTY_DELETED 0x00000800U
#define GR_CUSTOM_EDIT_PROPERTY_BLAST_BOUNDS 0x00001000U
#define GR_CUSTOM_EDIT_PROPERTY_OWNER 0x00002000U
#define GR_CUSTOM_EDIT_PROPERTY_IS_BASE 0x00004000U
#define GR_CUSTOM_EDIT_PROPERTY_SPAWN 0x00008000U
#define GR_CUSTOM_EDIT_PROPERTY_RESPAWN 0x00010000U
#define GR_CUSTOM_EDIT_PROPERTY_MOTION 0x00020000U
#define GR_CUSTOM_EDIT_PROPERTY_SHAPE 0x00040000U
#define GR_CUSTOM_EDIT_PROPERTY_COLLISION_KINDS 0x00080000U
#define GR_CUSTOM_EDIT_PROPERTY_ALL 0x000FFFFFU
#define GR_CUSTOM_EDIT_PROPERTY_BOOLEAN_MASK 0x000048F8U

typedef enum GrCustomEditFormatResult {
    GR_CUSTOM_EDIT_FORMAT_OK = 0,
    GR_CUSTOM_EDIT_FORMAT_NULL = 1,
    GR_CUSTOM_EDIT_FORMAT_BANK_TOO_SMALL = 2,
    GR_CUSTOM_EDIT_FORMAT_BAD_MAGIC = 3,
    GR_CUSTOM_EDIT_FORMAT_BAD_VERSION = 4,
    GR_CUSTOM_EDIT_FORMAT_BAD_HEADER = 5,
    GR_CUSTOM_EDIT_FORMAT_BAD_HEADER_CRC = 6,
    GR_CUSTOM_EDIT_FORMAT_BAD_PAYLOAD_CRC = 7,
    GR_CUSTOM_EDIT_FORMAT_TOO_MANY_RECORDS = 8,
    GR_CUSTOM_EDIT_FORMAT_TOO_MANY_STAGES = 9,
    GR_CUSTOM_EDIT_FORMAT_TOO_MANY_STAGE_RECORDS = 10,
    GR_CUSTOM_EDIT_FORMAT_BAD_RECORD = 11,
    GR_CUSTOM_EDIT_FORMAT_DUPLICATE_RECORD = 12,
    GR_CUSTOM_EDIT_FORMAT_BASE_MISMATCH = 13,
    GR_CUSTOM_EDIT_FORMAT_LEGACY_VERSION = 14,
    GR_CUSTOM_EDIT_FORMAT_TOO_MANY_FAVORITES = 15,
    GR_CUSTOM_EDIT_FORMAT_BAD_FAVORITES = 16,
    GR_CUSTOM_EDIT_FORMAT_TOO_MANY_CATALOG_ENTRIES = 17,
    GR_CUSTOM_EDIT_FORMAT_BAD_CATALOG = 18,
    GR_CUSTOM_EDIT_FORMAT_TOO_MANY_MUSIC_ENTRIES = 19,
    GR_CUSTOM_EDIT_FORMAT_BAD_MUSIC = 20,
    GR_CUSTOM_EDIT_FORMAT_TOO_MANY_RANDOM_ENTRIES = 21,
    GR_CUSTOM_EDIT_FORMAT_BAD_RANDOM = 22,
    GR_CUSTOM_EDIT_FORMAT_TOO_MANY_NAMES = 23,
    GR_CUSTOM_EDIT_FORMAT_BAD_NAME = 24,
} GrCustomEditFormatResult;

typedef enum GrCustomEditMusicMode {
    GR_CUSTOM_EDIT_MUSIC_DEFAULT = 0,
    GR_CUSTOM_EDIT_MUSIC_RANDOM = 1,
    GR_CUSTOM_EDIT_MUSIC_PLAYLIST = 2,
} GrCustomEditMusicMode;

/* DEFAULT is represented by absence. Stable keys survive unavailable tracks;
 * playlist order is retained, with distinct nonzero keys and zero tail. */
typedef struct GrCustomEditMusicPreferences {
    u32 stage_id_hash;
    u8 mode;
    u8 count;
    u16 reserved;
    u32 track_keys[GR_CUSTOM_EDIT_MAX_MUSIC_TRACKS];
} GrCustomEditMusicPreferences;

typedef struct GrCustomEditBaseIdentity {
    u32 stage_id_hash;
    u16 package_version;
    u16 identity_version;
    u8 package_sha1[GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE];
} GrCustomEditBaseIdentity;

/* Internal store records retain offsets, never pointers into another store.
 * Encoded fields are immutable and may be shared by duplicated records. */
typedef struct GrCustomEditStoredOverride {
    u32 stage_id_hash;
    u32 component_id_hash;
    u32 prototype_stage_id_hash;
    u32 prototype_component_id_hash;
    u32 property_mask;
    u32 property_values;
    f32 x;
    f32 y;
    f32 rotation;
    f32 scale_x;
    f32 scale_y;
    u16 material;
    u16 traction_code;
    s16 layer;
    u16 duplicate_ordinal;
    /* OWNER gates this word; zero explicitly clears ownership. */
    u32 owner_component_id_hash;
    u16 base_package_version;
    u16 base_identity_version;
    u8 base_package_sha1[GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE];
    /* Stored in the v10 sparse motion table, not the 80-byte base record. */
    GrCustomEditMotion motion;
    u16 shape_offset;
    u16 shape_size;
    u16 collision_offset;
    u16 collision_size;
} GrCustomEditStoredOverride;

#define GR_CUSTOM_EDIT_STORE_SHAPE_CAPACITY 65536U
#define GR_CUSTOM_EDIT_OVERRIDE_PREFIX_SIZE (GR_CUSTOM_EDIT_RECORD_SIZE + 40U)

typedef struct GrCustomEditOverride {
    u32 stage_id_hash;
    u32 component_id_hash;
    u32 prototype_stage_id_hash;
    u32 prototype_component_id_hash;
    u32 property_mask;
    u32 property_values;
    f32 x;
    f32 y;
    f32 rotation;
    f32 scale_x;
    f32 scale_y;
    u16 material;
    u16 traction_code;
    s16 layer;
    u16 duplicate_ordinal;
    /* OWNER gates this word; zero explicitly clears ownership. */
    u32 owner_component_id_hash;
    u16 base_package_version;
    u16 base_identity_version;
    u8 base_package_sha1[GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE];
    /* Stored in the v10 sparse motion table, not the 80-byte base record. */
    GrCustomEditMotion motion;
    /* v11 variable sparse table; zero points explicitly restores no warp. */
    GrCustomEditShape shape;
    /* v12 sparse source-line kinds; an empty group explicitly restores Auto. */
    GrCustomEditCollisionKinds collision_kinds;
} GrCustomEditOverride;

/* A copy binds an independent logical stage to an immutable GRCS package.
 * A tombstone has equal stage/package IDs and all identity fields zero. */
typedef struct GrCustomEditCatalogEntry {
    u32 stage_id_hash;
    u32 package_stage_id_hash;
    u16 package_version;
    u16 identity_version;
    u8 package_sha1[GR_CUSTOM_EDIT_PACKAGE_SHA1_SIZE];
} GrCustomEditCatalogEntry;

/* BLAST_BOUNDS is an exclusive record: component_id_hash=0, x=left,
 * y=right, rotation=top, scale_x=bottom. All other edit fields are zero.
 * SPAWN/RESPAWN are exclusive records: component_id_hash=0,
 * duplicate_ordinal=player index0..3, x/y=stage coordinates. All other edit
 * fields are zero. Their keys are separate from blast/component records.
 * Component SCALE uses signed X (mirror) and positive Y. */

typedef struct GrCustomEditStageName {
    u32 stage_id_hash;
    char name[GR_CUSTOM_EDIT_NAME_LENGTH];
} GrCustomEditStageName;

typedef struct GrCustomEditStore {
    u16 record_count;
    u16 reserved;
    GrCustomEditStoredOverride records[GR_CUSTOM_EDIT_MAX_RECORDS];
    u16 favorite_count;
    u16 favorites_reserved;
    /* Global component prototype hashes, nonzero and strictly increasing. */
    u32 favorite_keys[GR_CUSTOM_EDIT_MAX_FAVORITES];
    u16 catalog_count;
    u16 catalog_order_count;
    u32 next_catalog_id;
    GrCustomEditCatalogEntry catalog[GR_CUSTOM_EDIT_MAX_CATALOG];
    u32 catalog_order[GR_CUSTOM_EDIT_MAX_CATALOG_ORDER];
    u16 music_count;
    u16 music_reserved;
    GrCustomEditMusicPreferences music[GR_CUSTOM_EDIT_MAX_MUSIC_STAGES];
    u16 random_disabled_count;
    u16 random_reserved;
    /* Absent means enabled. Retain unavailable logical IDs across builds. */
    u32 random_disabled[GR_CUSTOM_EDIT_MAX_RANDOM_DISABLED];
    u16 name_count;
    u16 names_reserved;
    GrCustomEditStageName names[GR_CUSTOM_EDIT_MAX_NAMES];
    /* Shared encoded arena for shapes and collision-kind groups. */
    u32 shape_bytes;
    u8 shape_data[GR_CUSTOM_EDIT_STORE_SHAPE_CAPACITY];
} GrCustomEditStore;

/* Full records are expanded only at UI/API boundaries. Appending validates the
 * record before mutation; a failed append leaves the store unchanged. */
bool grCustomEditFormatGetRecord(const GrCustomEditStore* store, u16 index,
    GrCustomEditOverride* out_record);
GrCustomEditFormatResult grCustomEditFormatAppendRecord(GrCustomEditStore* store,
    const GrCustomEditOverride* record);

u32 grCustomEditFormatCrc32(const void* data, u32 size);
bool grCustomEditFormatGenerationIsNewer(u32 lhs, u32 rhs);
GrCustomEditFormatResult grCustomEditFormatValidateStore(
    const GrCustomEditStore* store);
GrCustomEditFormatResult grCustomEditFormatEncodeBank(
    void* bank, u32 bank_size, u32 generation,
    const GrCustomEditStore* store);
GrCustomEditFormatResult grCustomEditFormatDecodeBank(
    const void* bank, u32 bank_size, GrCustomEditStore* out_store,
    u32* out_generation);
GrCustomEditFormatResult grCustomEditFormatReplaceStage(
    const GrCustomEditStore* source, u32 stage_id_hash,
    const GrCustomEditOverride* replacements, u16 replacement_count,
    GrCustomEditStore* out_store);
GrCustomEditFormatResult grCustomEditFormatDeleteStage(
    const GrCustomEditStore* source, u32 stage_id_hash,
    GrCustomEditStore* out_store);
/* Validates the complete key set before changing out_store; source and
 * out_store may alias. Stage records are preserved. Input order is arbitrary. */
GrCustomEditFormatResult grCustomEditFormatReplaceFavorites(
    const GrCustomEditStore* source, const u32* keys, u16 count,
    GrCustomEditStore* out_store);
u16 grCustomEditFormatCopyFavorites(const GrCustomEditStore* store,
                                    u32* out_keys, u16 capacity);
u16 grCustomEditFormatCopyCatalog(const GrCustomEditStore* store,
    GrCustomEditCatalogEntry* out_entries, u16 capacity);
u16 grCustomEditFormatCopyCatalogOrder(const GrCustomEditStore* store,
    u32* out_ids, u16 capacity);
u16 grCustomEditFormatCopyMusicPreferences(const GrCustomEditStore* store,
    GrCustomEditMusicPreferences* out_entries, u16 capacity);
bool grCustomEditFormatGetMusicPreferences(const GrCustomEditStore* store,
    u32 stage_id_hash, GrCustomEditMusicPreferences* out_entry);
/* Input/out stores may alias. Invalid input leaves output unchanged. */
GrCustomEditFormatResult grCustomEditFormatReplaceMusicPreferences(
    const GrCustomEditStore* source, u32 stage_id_hash, u8 mode, u8 count,
    const u32* keys, GrCustomEditStore* out_store);
u16 grCustomEditFormatCopyRandomDisabled(const GrCustomEditStore* store,
    u32* out_ids, u16 capacity);
bool grCustomEditFormatRandomEnabled(const GrCustomEditStore* store,
    u32 stage_id_hash);
/* Input/output may alias; invalid input leaves output unchanged. */
GrCustomEditFormatResult grCustomEditFormatSetRandomEnabled(
    const GrCustomEditStore* source, u32 stage_id_hash, bool enabled,
    GrCustomEditStore* out_store);
/* Empty clears the override; nonempty names use SIS-safe ASCII, max31 bytes. */
bool grCustomEditFormatNameValid(const char* name);
void grCustomEditFormatCopyName(const char* source, u32 id, char* out_name);
u16 grCustomEditFormatCopyStageNames(const GrCustomEditStore* store,
    GrCustomEditStageName* out_entries, u16 capacity);
bool grCustomEditFormatGetStageName(const GrCustomEditStore* store,
    u32 stage_id_hash, char* out_name);
GrCustomEditFormatResult grCustomEditFormatReplaceStageName(
    const GrCustomEditStore* source, u32 stage_id_hash, const char* name,
    GrCustomEditStore* out_store);
/* Explicit insertion index for grouped neutral copies, in one transaction. */
GrCustomEditFormatResult grCustomEditFormatDuplicateAt(
    const GrCustomEditStore* source, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, GrCustomEditStore* out_store, u32* out_new_id,
    bool copy_geometry, bool random_enabled, u16 insertion_index);
/* Catalog mutations require distinct source/output stores. They preserve all
 * unrelated records, favorites, music and random flags. Copy inherits music
 * and eligibility; catalog delete removes both for its target. DeleteStage
 * above resets geometry only. Caller enforces
 * immutable template policy. */
GrCustomEditFormatResult grCustomEditFormatDuplicateStage(
    const GrCustomEditStore* source, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, GrCustomEditStore* out_store, u32* out_new_id);
/* A retail neutral starts from its static package defaults. Keep historical
 * source overrides untouched and inherit its music and random eligibility. */
GrCustomEditFormatResult grCustomEditFormatDuplicateTemplate(
    const GrCustomEditStore* source, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, GrCustomEditStore* out_store, u32* out_new_id);
/* Explicit eligibility applies only to the copy; source preferences stay intact. */
GrCustomEditFormatResult grCustomEditFormatDuplicateWithRandom(
    const GrCustomEditStore* source, u32 source_stage_id_hash,
    const GrCustomEditBaseIdentity* package, const u32* current_order,
    u16 order_count, GrCustomEditStore* out_store, u32* out_new_id,
    bool copy_geometry, bool random_enabled);
GrCustomEditFormatResult grCustomEditFormatDeleteCatalogStage(
    const GrCustomEditStore* source, u32 stage_id_hash,
    const u32* current_order, u16 order_count, GrCustomEditStore* out_store);
GrCustomEditFormatResult grCustomEditFormatReorderCatalog(
    const GrCustomEditStore* source, const u32* ordered_ids, u16 count,
    GrCustomEditStore* out_store);
u16 grCustomEditFormatListStages(const GrCustomEditStore* store,
                                 u32* out_stage_ids, u16 capacity);
u16 grCustomEditFormatCopyStage(const GrCustomEditStore* store,
                                u32 stage_id_hash,
                                GrCustomEditOverride* out_records,
                                u16 capacity);
bool grCustomEditFormatRecordMatchesBase(
    const GrCustomEditOverride* record,
    const GrCustomEditBaseIdentity* identity);
GrCustomEditFormatResult grCustomEditFormatGetStageIdentity(
    const GrCustomEditStore* store, u32 stage_id_hash,
    GrCustomEditBaseIdentity* out_identity);
bool grCustomEditFormatStoresEqual(const GrCustomEditStore* lhs,
                                   const GrCustomEditStore* rhs);

#endif

#endif
