#include "grcustomeditlibrary.inc"

/* Runtime boundary for the portable controller model. The model never owns
 * JObjs, map collision, memory-card I/O, or the match pause lifecycle. */
static const f32 grCustomEditUITractions[13] = {
    1.0F, 0.05F, 0.10F, 0.20F, 0.35F, 0.50F, 0.70F,
    0.90F, 1.0F, 1.15F, 1.30F, 1.50F, 1.75F
};
static const u16 grCustomEditUIMaterials[8] = { 0, 0, 0, 3, 4, 6, 12, 2 };
static const char* grCustomEditUIMaterialNames[8] = {
    "NATIVE", "BASIC", "ROCK", "GRASS", "WOOD", "METAL", "ICE", "RUBBER"
};

/* Model IDs survive undo; runtime clone slots do not. Keep their card identity
 * separately so replay and rollback never manufacture a different saved base. */
typedef struct GrCustomEditUIModelIdentity {
    s32 model_id;
    u32 component_id_hash;
    u32 prototype_stage_id_hash;
    u32 prototype_component_id_hash;
    u16 source_index;
    u16 ordinal;
} GrCustomEditUIModelIdentity;

static GrCustomEditUIModelIdentity
    grCustomEditUIModelIdentities[GRCEM_MAX_ITEMS];
static GrCustomEditUIModelIdentity
    grCustomEditUIModelIdentityCheckpoint[GRCEM_MAX_ITEMS];

static bool grCustomEditUIModelHasId(const GrCustomEditModelStage* stage,
                                    s32 id);

/* Rebuilt at the start of each synchronous query. Clone slot reuse cannot
 * change the stable model owner; no per-line scan through all editor items. */
static s32 grCustomEditUISnapOriginalOwners[GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS];
static s32 grCustomEditUISnapCloneOwners[GR_CUSTOM_META_MAX_RUNTIME_CLONES];

static int grCustomEditUISnapNext(void* context, int* cursor,
                                 GrCustomEditSnapLine* out)
{
    GrCustomMetaRuntimeSurface line;
    u16 next;
    s32 i, owner;
    if (context != grCustomEditUIWorkspace || cursor == NULL || out == NULL ||
        *cursor < 0 || *cursor > 65535) return 0;
    if (*cursor == 0) {
        for (i = 0; i < GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS; ++i)
            grCustomEditUISnapOriginalOwners[i] = -1;
        for (i = 0; i < GR_CUSTOM_META_MAX_RUNTIME_CLONES; ++i)
            grCustomEditUISnapCloneOwners[i] = -1;
        for (i = 0; i < grCustomEditUIItemCount; ++i) {
            const GrCustomEditUIItem* item = &grCustomEditUIItems[i];
            if (!item->present || item->deleted || item->hidden) continue;
            if (item->is_clone) {
                if (item->clone_slot < GR_CUSTOM_META_MAX_RUNTIME_CLONES)
                    grCustomEditUISnapCloneOwners[item->clone_slot] = item->model_id;
            } else if (item->component_index < GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS)
                grCustomEditUISnapOriginalOwners[item->component_index] = item->model_id;
        }
    }
    next = *cursor;
    while (grCustomMetaNextRuntimeSurface(&next, &line)) {
        *cursor = next;
        if (line.clone != GR_CUSTOM_META_NO_INDEX) {
            if (line.clone >= GR_CUSTOM_META_MAX_RUNTIME_CLONES) continue;
            owner = grCustomEditUISnapCloneOwners[line.clone];
        } else {
            if (line.component >= GR_CUSTOM_META_MAX_RUNTIME_COMPONENTS) continue;
            owner = grCustomEditUISnapOriginalOwners[line.component];
        }
        if (owner < 0) continue;
        out->a.x = line.x0; out->a.y = line.y0;
        out->b.x = line.x1; out->b.y = line.y1;
        out->owner = owner;
        out->source_kind = line.source_kind;
        return 1;
    }
    *cursor = next;
    return 0;
}

/* Cache immutable collision handles for the selected definition. Merely
 * exposing or selecting these points never creates shape cells or save data. */
static s32 grCustomEditUIOutlineVertex(u16 id, f32 x, f32 y)
{
    GrCustomEditUIWorkspace* ws = grCustomEditUIWorkspace;
    s32 i;
    for (i = 0; i < ws->outline.point_count; ++i) {
        GrCustomEditOutlinePoint* point = &ws->outline_points[i];
        if (point->vertex_id == id ||
            (grCustomEditUIAbs(point->x - x) < 0.000001F &&
             grCustomEditUIAbs(point->y - y) < 0.000001F)) return i;
    }
    if (i >= 512) return -1;
    ws->outline_points[i].x = x;
    ws->outline_points[i].y = y;
    ws->outline_points[i].vertex_id = id;
    ws->outline_points[i].mirror = GR_CUSTOM_META_NO_INDEX;
    ++ws->outline.point_count;
    return i;
}

static void grCustomEditUIRefreshOutline(void)
{
    GrCustomEditUIWorkspace* ws = grCustomEditUIWorkspace;
    GrCustomEditModel* model = &ws->model;
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    GrCustomMetaSourceLine source;
    u16 cursor = 0;
    s32 index = model->stage.primary, i, j, match, a, b;
    /* Selection and movement can begin in the same model step. Its borrowed
     * outline must remain immutable until that gesture ends; SetOutline
     * rejects replacement then. Retry on the next idle frame instead of
     * caching that temporary refusal as an invalid source. */
    if (model->gesture_active) return;
    if (index < 0 || index >= model->stage.count || package == NULL) {
        ws->insertion_preview.valid = 0;
        ws->shape_warm_preview.valid = 0;
        grCustomEditModelSetOutline(model, NULL);
        return;
    }
    if (ws->outline.points != NULL &&
        ws->outline.source_index == model->stage.items[index].source_index) {
        if (ws->outline_error != GRCEM_OK) {
            ws->insertion_preview.valid = 0;
            ws->shape_warm_preview.valid = 0;
            grCustomEditModelSetOutline(model, NULL);
            if (model->mode == GRCEM_SHAPE) grCustomEditUIModelError = ws->outline_error;
            return;
        }
        goto attach;
    }
    /* Drop the borrowed descriptor before overwriting its backing arrays. */
    ws->insertion_preview.valid = 0;
    ws->shape_warm_preview.valid = 0;
    grCustomEditModelSetOutline(model, NULL);
    memset(&ws->outline, 0, sizeof(ws->outline));
    ws->outline_error = GRCEM_OK;
    ws->outline.source_index = model->stage.items[index].source_index;
    ws->outline.points = ws->outline_points;
    ws->outline.segments = ws->outline_segments;
    while (grCustomMetaNextPackageComponentSourceLine(package,
        ws->outline.source_index, &cursor, &source)) {
        if (ws->outline.segment_count >= 256) goto capacity;
        a = grCustomEditUIOutlineVertex(source.v0, source.x0, source.y0);
        b = grCustomEditUIOutlineVertex(source.v1, source.x1, source.y1);
        if (a < 0 || b < 0) goto capacity;
        i = ws->outline.segment_count++;
        ws->outline_segments[i].line_id = source.line_id;
        ws->outline_segments[i].a = a;
        ws->outline_segments[i].b = b;
        ws->outline_segments[i].kind = source.kind;
    }
    /* Only unique, reciprocal source matches become associates. Imported
     * float coordinates may differ slightly; targets never participate. */
    for (i = 0; i < ws->outline.point_count; ++i) {
        match = -1;
        for (j = 0; j < ws->outline.point_count; ++j) {
            if (grCustomEditUIAbs(ws->outline_points[i].x +
                    ws->outline_points[j].x - 1.0F) < 0.0001F &&
                grCustomEditUIAbs(ws->outline_points[i].y -
                    ws->outline_points[j].y) < 0.0001F) {
                if (match >= 0) { match = -1; break; }
                match = j;
            }
        }
        ws->outline_points[i].mirror = match < 0 ? GR_CUSTOM_META_NO_INDEX : match;
    }
    for (i = 0; i < ws->outline.point_count; ++i) {
        j = ws->outline_points[i].mirror;
        if (j != GR_CUSTOM_META_NO_INDEX && ws->outline_points[j].mirror != i)
            ws->outline_points[i].mirror = GR_CUSTOM_META_NO_INDEX;
    }
attach:
    ws->outline_error = grCustomEditModelSetOutline(model, &ws->outline);
    if (ws->outline_error != GRCEM_OK) goto invalid;
    return;
capacity:
    ws->outline_error = GRCEM_CAPACITY;
invalid:
    /* Never present an incomplete contour as if all its points were editable. */
    ws->insertion_preview.valid = 0;
    ws->shape_warm_preview.valid = 0;
    ws->outline.point_count = ws->outline.segment_count = 0;
    grCustomEditModelSetOutline(model, NULL);
    if (model->mode == GRCEM_SHAPE) grCustomEditUIModelError = ws->outline_error;
}

static GrCustomEditUIItem* grCustomEditUIFindModelItem(s32 id)
{
    u16 i;
    if (id < 0) return NULL;
    for (i = 0; i < grCustomEditUIItemCount; i++) {
        if (grCustomEditUIItems[i].present &&
            grCustomEditUIItems[i].model_id == id) {
            return &grCustomEditUIItems[i];
        }
    }
    return NULL;
}

static GrCustomEditUIModelIdentity* grCustomEditUIModelIdentityFor(s32 id)
{
    u16 i;
    for (i = 0; i < GRCEM_MAX_ITEMS; i++) {
        if (grCustomEditUIModelIdentities[i].component_id_hash != 0 &&
            grCustomEditUIModelIdentities[i].model_id == id)
            return &grCustomEditUIModelIdentities[i];
    }
    return NULL;
}

static bool grCustomEditUIModelRetainsId(s32 id)
{
    GrCustomEditUIWorkspace* ws = grCustomEditUIWorkspace;
    GrCustomEditModel* model = &ws->model;
    s32 i;
    if (grCustomEditUIModelHasId(&model->stage, id) ||
        grCustomEditUIModelHasId(&model->saved, id) ||
        (model->transaction != NULL &&
         grCustomEditUIModelHasId(&model->transaction->stage, id)) ||
        (model->gesture_active &&
         grCustomEditUIModelHasId(&model->gesture_start, id))) return true;
    for (i = 0; i < model->history_count; i++)
        if (grCustomEditUIModelHasId(&model->history[i], id)) return true;
    return false;
}

static bool grCustomEditUIModelHashUsed(u32 hash)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    u16 i;
    for (i = 0; i < GRCEM_MAX_ITEMS; i++)
        if (grCustomEditUIModelIdentities[i].component_id_hash == hash) return true;
    for (i = 0; i < grCustomEditUILoadedRecordCount; i++)
        if (grCustomEditUILoadRecords[i].component_id_hash == hash) return true;
    for (i = 0; i < package->component_count; i++) {
        const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, i);
        if (component != NULL && component->id_hash == hash) return true;
    }
    return false;
}

static GrCustomEditUIModelIdentity* grCustomEditUIReserveModelIdentity(
    const GrCustomEditModelItem* item, const GrCustomMetaComponent* component)
{
    GrCustomEditUIModelIdentity* identity = grCustomEditUIModelIdentityFor(item->id);
    u32 ordinal = 1, hash;
    u16 i;
    if (identity != NULL) return identity;
    for (i = 0; i < GRCEM_MAX_ITEMS; i++) {
        GrCustomEditUIModelIdentity* entry = &grCustomEditUIModelIdentities[i];
        if (entry->component_id_hash != 0 &&
            !grCustomEditUIModelRetainsId(entry->model_id))
            memset(entry, 0, sizeof(*entry));
        if (entry->component_id_hash == 0 && identity == NULL) identity = entry;
        if (entry->component_id_hash != 0 &&
            entry->prototype_component_id_hash == component->id_hash &&
            entry->ordinal >= ordinal) ordinal = (u32) entry->ordinal + 1;
    }
    for (i = 0; i < grCustomEditUILoadedRecordCount; i++) {
        const GrCustomEditOverride* record = &grCustomEditUILoadRecords[i];
        if (record->prototype_component_id_hash == component->id_hash &&
            record->duplicate_ordinal >= ordinal)
            ordinal = (u32) record->duplicate_ordinal + 1;
    }
    if (identity == NULL) return NULL;
    while (ordinal <= 0xFFFFU) {
        hash = grCustomEditUIMakeCloneId(component->id_hash, (u16) ordinal);
        if (!grCustomEditUIModelHashUsed(hash)) {
            identity->model_id = item->id;
            identity->component_id_hash = hash;
            identity->prototype_stage_id_hash = grCustomEditUIPackageStageIdHash;
            identity->prototype_component_id_hash = component->id_hash;
            identity->source_index = (u16) item->source_index;
            identity->ordinal = (u16) ordinal;
            return identity;
        }
        ordinal++;
    }
    return NULL;
}

static u16 grCustomEditUITractionCode(f32 value)
{
    u16 i, best = 8;
    f32 difference = 100.0F;
    for (i = 1; i < 13; i++) {
        f32 delta = grCustomEditUIAbs(value - grCustomEditUITractions[i]);
        if (delta < difference) {
            difference = delta;
            best = i;
        }
    }
    return best;
}

static void grCustomEditUISurfaceToModel(
    const GrCustomMetaSurfaceState* surface, GrCustomEditModelItem* item)
{
    item->surface_values =
        (surface->drop_through ? GRCEM_DROP_THROUGH : 0) |
        (surface->techable ? GRCEM_TECHABLE : 0) |
        (surface->left_ledge ? GRCEM_LEFT_LEDGE : 0) |
        (surface->right_ledge ? GRCEM_RIGHT_LEDGE : 0);
    item->material = 0;
    item->traction = grCustomEditUITractions[
        surface->traction_code <= 12 ? surface->traction_code : 0];
}

static bool grCustomEditUIDefinitionToModel(
    u16 source, GrCustomEditModelItem* item)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, source);
    GrCustomMetaSurfaceState surface;
    GrCustomMetaBounds bounds;
    u16 i;
    if (component == NULL || !grCustomMetaGetComponentLocalBounds(source, &bounds)) {
        return false;
    }
    memset(item, 0, sizeof(*item));
    item->id = source + 1;
    item->source_index = source;
    item->owner_base = GRCEM_NONE;
    item->flags = GRCEM_PRESENT;
    if (grCustomLibraryIsBase(component)) {
        item->flags |= GRCEM_IS_BASE;
        item->owner_base = item->id;
    }
    item->x = component->x;
    item->y = component->y;
    item->rotation = component->rotation;
    item->scale_x = component->scale_x;
    item->scale_y = component->scale_y;
    if (grCustomMetaGetDefaultComponentMotion(source, &item->motion))
        item->motion_kind = item->motion.type;
    item->min_x = bounds.left;
    item->max_x = bounds.right;
    item->min_y = bounds.bottom;
    item->max_y = bounds.top;
    if (component->collision_count != 0) {
        item->flags |= GRCEM_SURFACE;
        item->surface_mask = GRCEM_SURFACE_ALL;
        if (!grCustomMetaGetComponentDefaultSurface(source, &surface)) {
            return false;
        }
        /* The live component may already carry saved/unsaved overrides. */
        for (i = 0; i < grCustomEditUIItemCount; i++) {
            GrCustomEditUIItem* runtime = &grCustomEditUIItems[i];
            if (runtime->present && !runtime->is_clone &&
                runtime->component_index == source) {
                surface = runtime->base_surface;
                break;
            }
        }
        if (surface.traction_code > 12) return false;
        grCustomEditUISurfaceToModel(&surface, item);
    } else {
        item->flags |= GRCEM_DECORATIVE;
        item->traction = 1.0F;
    }
    return true;
}

/* Common contains representatives; All includes every reviewed variant.
 * Unreviewed backing definitions remain loadable for existing saved pieces. */
static const struct {
    const char* prototype;
    const char* label;
} grCustomEditUICommonPlatforms[] = {
    { "primitive_solid", "Platform" },
    { "battlefield_left_platform", "Battlefield Platform" },
    { "dream_land_top_platform", "Dream Land Platform" },
    { "yoshis_story_left_platform", "Yoshi Platform" },
    { "yoshis_story_randall", "Randall the Cloud" },
    { "beyond_melee_diet_ps_surface_02_portable", "Stadium Platform" },
    { "fountain_left_platform", "Fountain Platform" },
    { "ace_build_arena_ferox_surface_03_portable", "Arena Ferox Platform" },
    { "ace_build_scuttle_town_surface_01_portable", "Scuttle Town Platform" },
    { "akaneia_fichina_left_platform", "Fichina Platform" },
    { "akaneia_hyrule64_tent_roof", "Hyrule Tent Roof" },
    { "akaneia_metal_cavern_surface_01_portable", "Metal Cavern Platform" },
    { "akaneia_peachs_castle_64_surface_01_portable", "Peach Castle Platform" },
    { "akaneia_planet_zebes_64_surface_02_portable", "Planet Zebes Platform" },
    { "akaneia_saffron_city_64_west_floating_platform", "Saffron Platform" },
    { "akaneia_saturn_valley_surface_01_portable", "Saturn Valley Platform" },
    { "beyond_melee_smashville_moving_platform", "Smashville Platform" },
    { "beyond_melee_baby_bowsers_castle_surface_02_portable", "Baby Bowser Platform" },
    { "beyond_melee_dual_zone_surface_02_portable", "Dual Zone Platform" },
    { "beyond_melee_kongo_falls_surface_02_portable", "Kongo Falls Platform" },
    { "beyond_melee_kongo_jungle_64_surface_01_portable", "Kongo Jungle Platform" },
    { "beyond_melee_poke_float_stadium_2_surface_02_portable", "Poke Float Platform" },
    { "beyond_melee_sprout_tower_surface_01_portable", "Sprout Tower Platform" },
    { "beyond_melee_vapor_story_surface_02_portable", "Vapor Story Platform" },
    { "beyond_melee_wasteland_surface_01_portable", "Wasteland Platform" },
    { "beyond_melee_yoshi_island_zone_surface_01_portable", "Yoshi Island Platform" },
    { "project_rs_cookie_land_surface_02_portable", "Cookie Land Platform" },
};

static s32 grCustomEditUICatalogPriority(GrCustomEditModelCatalogEntry* entry)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component = grCustomMetaGetComponent(
        package, entry->item.source_index);
    const char* prototype = component == NULL ? NULL :
        grCustomMetaGetStringByOffset(package, component->prototype_string);
    s32 i;
    entry->favorite_key = component == NULL ? 0 : component->prototype_hash;
    entry->family_key = entry->favorite_key;
    entry->common = entry->category == 3 || entry->category == 5 || entry->category == 6;
    entry->display_name = NULL;
    if (prototype != NULL) {
        for (i = 0; i < (s32) (sizeof(grCustomEditUICommonPlatforms) /
                              sizeof(grCustomEditUICommonPlatforms[0])); i++) {
            if (strcmp(prototype, grCustomEditUICommonPlatforms[i].prototype) == 0) {
                entry->common = 1;
                entry->display_name = grCustomEditUICommonPlatforms[i].label;
                return i;
            }
        }
    }
    return entry->common ? 128 + entry->category : 256;
}

/* Library choices belong to the card, not to an individual stage. Keep the
 * desired keys in the workspace across model resets and failed card retries. */
static bool grCustomEditUIFavoriteContains(const u32* keys, u16 count, u32 key)
{
    u16 i;
    for (i = 0; i < count; i++) {
        if (keys[i] == key) return true;
    }
    return false;
}

static void grCustomEditUIFavoritesSaved(void)
{
    GrCustomEditUIWorkspace* ws = grCustomEditUIWorkspace;
    ws->favorite_baseline_count = ws->favorite_count;
    memcpy(ws->favorite_baseline_keys, ws->favorite_keys,
           ws->favorite_count * sizeof(ws->favorite_keys[0]));
    ws->favorites_loaded = 1;
    ws->favorites_dirty = 0;
}

static bool grCustomEditUIRefreshFavorites(void)
{
    GrCustomEditUIWorkspace* ws = grCustomEditUIWorkspace;
    u32 fresh[GR_CUSTOM_EDIT_MAX_FAVORITES];
    u32 merged[GR_CUSTOM_EDIT_MAX_FAVORITES];
    unsigned int model_keys[GRCEM_MAX_CATALOG];
    u16 fresh_count, count = 0, i;
    bool dirty = false;
    if (ws == NULL || !grCustomEditCardHasLoaded()) return false;
    fresh_count = grCustomEditCardCopyFavorites(
        fresh, GR_CUSTOM_EDIT_MAX_FAVORITES);
    if (fresh_count > GR_CUSTOM_EDIT_MAX_FAVORITES) {
        grCustomEditUIModelError = GRCEM_CAPACITY;
        return false;
    }
    for (i = 0; i < fresh_count; i++) {
        /* Only remove a fresh-card key when this editor removed that key
         * relative to the card snapshot it originally loaded. */
        if (ws->favorites_loaded && ws->favorites_dirty &&
            grCustomEditUIFavoriteContains(ws->favorite_baseline_keys,
                ws->favorite_baseline_count, fresh[i]) &&
            !grCustomEditUIFavoriteContains(ws->favorite_keys,
                ws->favorite_count, fresh[i]))
        {
            dirty = true;
            continue;
        }
        merged[count++] = fresh[i];
    }
    if (ws->favorites_loaded && ws->favorites_dirty) {
        for (i = 0; i < ws->favorite_count; i++) {
            if (grCustomEditUIFavoriteContains(ws->favorite_baseline_keys,
                    ws->favorite_baseline_count, ws->favorite_keys[i]) ||
                grCustomEditUIFavoriteContains(merged, count,
                    ws->favorite_keys[i])) continue;
            if (count == GR_CUSTOM_EDIT_MAX_FAVORITES) {
                grCustomEditUIModelError = GRCEM_CAPACITY;
                return false;
            }
            merged[count++] = ws->favorite_keys[i];
            dirty = true;
        }
    }
    /* Validate the complete merge before replacing either workspace snapshot.
     * The model uses unsigned int while the target platform's u32 is ulong. */
    if (ws->model_ready) {
        for (i = 0; i < count; i++) model_keys[i] = merged[i];
        grCustomEditUIModelError = grCustomEditModelLoadFavorites(
            &ws->model, model_keys, count);
        if (grCustomEditUIModelError != GRCEM_OK) return false;
    }
    memcpy(ws->favorite_keys, merged, count * sizeof(merged[0]));
    ws->favorite_count = count;
    memcpy(ws->favorite_baseline_keys, fresh,
           fresh_count * sizeof(fresh[0]));
    ws->favorite_baseline_count = fresh_count;
    ws->favorites_loaded = 1;
    ws->favorites_dirty = dirty;
    return true;
}

static void grCustomEditUILoadFavorites(void)
{
    GrCustomEditUIWorkspace* ws = grCustomEditUIWorkspace;
    if (ws == NULL) return;
    if (!ws->favorites_loaded && grCustomEditCardHasLoaded()) {
        grCustomEditUIRefreshFavorites();
    }
}

static void grCustomEditUIBeginSaveFavorites(void)
{
    GrCustomEditUIWorkspace* ws = grCustomEditUIWorkspace;
    unsigned int keys[GRCEM_MAX_CATALOG];
    s32 i;
    s32 count = grCustomEditModelFavoriteKeys(&ws->model,
        keys, GRCEM_MAX_CATALOG);
    if (count < 0 || count > (s32) GR_CUSTOM_EDIT_MAX_FAVORITES) {
        grCustomEditUIModelError = GRCEM_CAPACITY;
        lbAudioAx_80024030(0);
        return;
    }
    for (i = 0; i < count; i++) ws->favorite_keys[i] = keys[i];
    ws->favorite_count = count;
    ws->favorites_loaded = 1;
    ws->favorites_dirty = 1;
    if (!grCustomEditUICardLoaded || !grCustomEditCardBeginSaveFavorites(
            GR_CUSTOM_EDIT_UI_CARD_CHANNEL, ws->favorite_keys, count)) {
        grCustomEditUILastCardResult = grCustomEditCardGetResult();
        grCustomEditUICardLoaded = false;
        grCustomEditUIRetryPreservesEdits = true;
        grCustomEditUIState = GR_CUSTOM_EDIT_UI_ERROR;
        grCustomEditUIStatus = "FAVORITES NOT SAVED - A RELOADS / B PLAYS";
        lbAudioAx_80024030(0);
        return;
    }
    grCustomEditUIState = GR_CUSTOM_EDIT_UI_SAVING_FAVORITES;
    grCustomEditUIStatus = "SAVING FAVORITES TO MEMORY CARD...";
}

static bool grCustomEditUIPrototypeInit(void)
{
    GrCustomEditUIWorkspace* ws = grCustomEditUIWorkspace;
    GrCustomEditModelConfig config;
    GrCustomEditModelBounds blast;
    GrCustomMetaBounds runtime_blast;
    GrCustomEditModelPoint spawn_points[2][GRCEM_MAX_PLAYERS];
    GrCustomEditModelPoint spawn_defaults[2][GRCEM_MAX_PLAYERS];
    s32 spawn_counts[2], kind;
    f32 stage_scale = grCustomEditUIStageScale();
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaMetadata* metadata = grCustomMetaGetMetadata(package);
    s32 i, j, base = GRCEM_NONE, base_count = 0, catalog_count = 0;
    s32 catalog_order[GRCEM_MAX_CATALOG];
    unsigned int favorite_keys[GRCEM_MAX_CATALOG];
    if (ws == NULL || metadata == NULL) {
        return false;
    }
    if (ws->model_ready) {
        return true;
    }
    if (grCustomEditUIItemCount > GRCEM_MAX_ITEMS) {
        grCustomEditUIModelError = GRCEM_CAPACITY;
        return false;
    }
    for (i = 0; i < grCustomEditUIItemCount; i++) {
        GrCustomEditUIItem* runtime = &grCustomEditUIItems[i];
        GrCustomEditModelItem* item = &ws->model_items[i];
        if (!runtime->present || runtime->surface.traction_code > 12 ||
            runtime->base_surface.traction_code > 12 ||
            !grCustomEditUIDefinitionToModel(runtime->component_index, item)) {
            grCustomEditUIModelError = GRCEM_BAD_ITEM;
            return false;
        }
        item->id = i + 1;
        /* Reviewed terrain keeps its safety identity even when an older
         * record has no base flag. Ownership remains a separate property. */
        if (runtime->is_base || grCustomLibraryCategory(
                grCustomMetaGetComponent(package, runtime->component_index)->prototype_hash) == 3)
            item->flags |= GRCEM_IS_BASE;
        else item->flags &= ~GRCEM_IS_BASE;
        if (runtime->is_clone) item->flags |= GRCEM_CLONE;
        if (runtime->hidden) item->flags |= GRCEM_HIDDEN;
        if (runtime->deleted) item->flags |= GRCEM_DELETED;
        item->x = runtime->x;
        item->y = runtime->y;
        item->rotation = runtime->rotation;
        item->scale_x = runtime->scale_x;
        item->scale_y = runtime->scale_y;
        item->motion = runtime->motion;
        grCustomEditUISurfaceToModel(&runtime->surface, item);
        item->surface_overrides = runtime->surface_overrides;
        if (runtime->surface_overrides & GRCEM_MATERIAL) {
            for (j = 1; j < 8; j++) {
                if (grCustomEditUIMaterials[j] == runtime->surface.material) {
                    item->material = j;
                    break;
                }
            }
            if (j == 8) {
                grCustomEditUIModelError = GRCEM_UNSUPPORTED;
                return false;
            }
        }
        if (item->flags & GRCEM_IS_BASE) {
            item->owner_base = item->id;
            if (!(item->flags & GRCEM_DELETED)) {
                base = item->id;
                base_count++;
            }
        }
    }
    for (i = 0; i < grCustomEditUIItemCount; i++) {
        GrCustomEditModelItem* item = &ws->model_items[i];
        if (item->flags & GRCEM_IS_BASE) continue;
        item->owner_base = base_count == 1 ? base : GRCEM_NONE;
        if (grCustomEditUIItems[i].has_record &&
            (grCustomEditUIItems[i].record.property_mask & GR_CUSTOM_EDIT_PROPERTY_OWNER))
            item->owner_base = GRCEM_NONE;
        if (grCustomEditUIItems[i].owner_base_hash != 0) {
            item->owner_base = GRCEM_NONE;
            for (j = 0; j < grCustomEditUIItemCount; j++) {
                if (grCustomEditUIItems[j].component_id_hash ==
                    grCustomEditUIItems[i].owner_base_hash &&
                    (ws->model_items[j].flags & GRCEM_IS_BASE) &&
                    (!(ws->model_items[j].flags & GRCEM_DELETED) ||
                     (item->flags & GRCEM_DELETED))) {
                    item->owner_base = ws->model_items[j].id;
                }
            }
            if (item->owner_base == GRCEM_NONE) {
                grCustomEditUIModelError = GRCEM_NO_OWNER;
                return false;
            }
        }
    }
    grCustomEditModelDefaultConfig(&config);
    /* Desktop rebuilds need the same hidden library prototypes. Count every
     * authored piece, including hidden ones, against the remaining package
     * slots. Do not reject older saves that already exceed this add budget. */
    config.visible_limit = GRCEM_MAX_COMPONENTS;
    for (i = 0; i < package->component_count; ++i) {
        const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, i);
        if (component != NULL &&
            (component->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_PALETTE)) {
            --config.visible_limit;
        }
    }
    if (config.visible_limit > GRCEM_MAX_VISIBLE)
        config.visible_limit = GRCEM_MAX_VISIBLE;
    config.material_count = 8;
    config.min_scale = 0.02F;
    config.max_scale = 20.0F;
    config.world.left = config.world.bottom = -4000.0F;
    config.world.right = config.world.top = 4000.0F;
    if (!grCustomMetaGetBlastBounds(&runtime_blast)) {
        grCustomEditUIModelError = GRCEM_BAD_BOUNDS;
        return false;
    }
    /* Geometry is edited in package coordinates. Blast bounds are the engine's
     * world-space values, so convert at this boundary in both directions. */
    blast.left = runtime_blast.left / stage_scale;
    blast.right = runtime_blast.right / stage_scale;
    blast.top = runtime_blast.top / stage_scale;
    blast.bottom = runtime_blast.bottom / stage_scale;
    grCustomEditUIModelError = grCustomEditModelInit(
        &ws->model, &config, ws->model_items, grCustomEditUIItemCount, &blast);
    if (grCustomEditUIModelError != GRCEM_OK) return false;
    ws->model.snap_next = grCustomEditUISnapNext;
    ws->model.snap_geometry = ws;
    for (i = 0; i < grCustomEditUIItemCount; ++i) {
        if (grCustomEditUIItems[i].shape.point_count) {
            grCustomEditUIModelError = grCustomEditModelLoadInitialShape(
                &ws->model, i, &grCustomEditUIItems[i].shape);
            if (grCustomEditUIModelError != GRCEM_OK) return false;
        }
        grCustomEditUIModelError = grCustomEditModelLoadInitialCollisionKinds(
            &ws->model, i, &grCustomEditUIItems[i].collision_kinds);
        if (grCustomEditUIModelError != GRCEM_OK) return false;
    }
    memset(spawn_points, 0, sizeof(spawn_points));
    memset(spawn_defaults, 0, sizeof(spawn_defaults));
    for (kind = 0; kind < 2; kind++) {
        spawn_counts[kind] = grCustomMetaGetSpawnPointCount(kind != 0);
        for (i = 0; i < spawn_counts[kind]; i++) {
            GrCustomMetaSpawn point, original;
            if (!grCustomMetaGetSpawnPoint(kind != 0, i, &point) ||
                !grCustomMetaGetDefaultSpawnPoint(kind != 0, i, &original)) {
                grCustomEditUIModelError = GRCEM_BAD_BOUNDS;
                return false;
            }
            spawn_points[kind][i].x = point.x;
            spawn_points[kind][i].y = point.y;
            spawn_defaults[kind][i].x = original.x;
            spawn_defaults[kind][i].y = original.y;
        }
    }
    grCustomEditUIModelError = grCustomEditModelSetSpawnPoints(&ws->model,
        spawn_points[0], spawn_counts[0], spawn_points[1], spawn_counts[1]);
    if (grCustomEditUIModelError != GRCEM_OK) return false;
    grCustomEditUIModelError = grCustomEditModelSetSpawnDefaults(&ws->model,
        spawn_defaults[0], spawn_defaults[1]);
    if (grCustomEditUIModelError != GRCEM_OK) return false;
    ws->model.default_blast.left = metadata->blast_left / stage_scale;
    ws->model.default_blast.right = metadata->blast_right / stage_scale;
    ws->model.default_blast.top = metadata->blast_top / stage_scale;
    ws->model.default_blast.bottom = metadata->blast_bottom / stage_scale;
    ws->model.cursor.x = 0.0F;
    ws->model.cursor.y = 0.0F;
    for (i = 0; i < package->component_count && catalog_count < GRCEM_MAX_CATALOG; i++) {
        const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, i);
        GrCustomEditModelCatalogEntry* entry = &ws->catalog[catalog_count];
        if (component == NULL || !(component->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WRAPPER)) continue;
        if (grCustomLibraryCategory(component->prototype_hash) == 0) continue;
        /* One tile per definition. Prefer the canonical hidden palette over
         * an authored instance, whose scale or route may have been customized.
         * Duplicate still copies the selected authored item's full state. */
        for (j = 0; j < catalog_count; j++) {
            const GrCustomMetaComponent* previous = grCustomMetaGetComponent(
                package, ws->catalog[j].item.source_index);
            const char* name;
            const char* previous_name;
            if (previous == NULL || component->prototype_hash == 0 ||
                component->prototype_hash != previous->prototype_hash) continue;
            name = grCustomMetaGetStringByOffset(package, component->prototype_string);
            previous_name = grCustomMetaGetStringByOffset(package, previous->prototype_string);
            if (name != NULL && previous_name != NULL &&
                strcmp(name, previous_name) == 0) break;
        }
        if (j < catalog_count) {
            const GrCustomMetaComponent* previous = grCustomMetaGetComponent(
                package, ws->catalog[j].item.source_index);
            if (!(component->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_PALETTE) ||
                (previous->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_PALETTE)) continue;
            entry = &ws->catalog[j];
        }
        /* Authored pieces remain reusable when no canonical palette exists. */
        if (!grCustomEditUIDefinitionToModel(i, &entry->item)) continue;
        /* The package may store unused palette geometry far outside the edit
         * world. A catalog entry is a definition, not that hidden placement;
         * draft_begin supplies its eventual position from the canvas cursor. */
        entry->item.x = 0.0F;
        entry->item.y = 0.0F;
        entry->category = grCustomLibraryCategory(component->prototype_hash);
        /* A newly placed whole base owns itself. */
        if (entry->category == 3) {
            entry->item.flags |= GRCEM_IS_BASE;
            entry->item.owner_base = entry->item.id;
        }
        entry->available = grCustomMetaGetCloneCapacityForComponent(i) > 0;
        if (j == catalog_count) catalog_count++;
    }
    for (i = 0; i < catalog_count; i++)
        catalog_order[i] = grCustomEditUICatalogPriority(&ws->catalog[i]);
    for (i = 1; i < catalog_count; i++) {
        GrCustomEditModelCatalogEntry entry = ws->catalog[i];
        s32 priority = catalog_order[i];
        for (j = i; j > 0 && catalog_order[j - 1] > priority; j--) {
            ws->catalog[j] = ws->catalog[j - 1];
            catalog_order[j] = catalog_order[j - 1];
        }
        ws->catalog[j] = entry;
        catalog_order[j] = priority;
    }
    for (i = 0; i < catalog_count; i++)
        grCustomEditUIPaletteComponents[i] = ws->catalog[i].item.source_index;
    grCustomEditUIModelError = grCustomEditModelSetCatalog(
        &ws->model, ws->catalog, catalog_count);
    if (grCustomEditUIModelError != GRCEM_OK) return false;
    grCustomEditUILoadFavorites();
    for (i = 0; i < ws->favorite_count; i++)
        favorite_keys[i] = ws->favorite_keys[i];
    grCustomEditUIModelError = grCustomEditModelLoadFavorites(&ws->model,
        favorite_keys, ws->favorite_count);
    if (grCustomEditUIModelError != GRCEM_OK) return false;
    memset(grCustomEditUIModelIdentities, 0, sizeof(grCustomEditUIModelIdentities));
    for (i = 0; i < grCustomEditUIItemCount; i++) {
        GrCustomEditUIItem* runtime = &grCustomEditUIItems[i];
        GrCustomEditUIModelIdentity* identity = &grCustomEditUIModelIdentities[i];
        runtime->model_id = ws->model_items[i].id;
        identity->model_id = runtime->model_id;
        identity->component_id_hash = runtime->component_id_hash;
        identity->prototype_stage_id_hash = runtime->prototype_stage_id_hash;
        identity->prototype_component_id_hash = runtime->prototype_component_id_hash;
        identity->source_index = runtime->component_index;
        identity->ordinal = runtime->duplicate_ordinal;
    }
    grCustomEditUIPickerCount = catalog_count;
    ws->model_ready = 1;
    grCustomEditUISelectedItem = GR_CUSTOM_EDIT_UI_NO_SELECTION;
    return true;
}

static bool grCustomEditUIModelHasId(const GrCustomEditModelStage* stage, s32 id)
{
    s32 i;
    for (i = 0; i < stage->count; i++) {
        if (stage->items[i].id == id && (stage->items[i].flags & GRCEM_PRESENT)) return true;
    }
    return false;
}

/* Compare only state consumed by ApplyItem, after resolving native surfaces.
 * Saved/dirty/ownership metadata is still reconciled for every model item. */
static bool grCustomEditUIRuntimeStateEqual(const GrCustomEditUIItem* a,
                                           const GrCustomEditUIItem* b)
{
    unsigned int i;
    if (a->x != b->x || a->y != b->y || a->rotation != b->rotation ||
        a->scale_x != b->scale_x || a->scale_y != b->scale_y ||
        a->hidden != b->hidden || a->deleted != b->deleted ||
        a->surface_overrides != b->surface_overrides ||
        a->surface.material != b->surface.material ||
        a->surface.traction_code != b->surface.traction_code ||
        a->surface.drop_through != b->surface.drop_through ||
        a->surface.techable != b->surface.techable ||
        a->surface.left_ledge != b->surface.left_ledge ||
        a->surface.right_ledge != b->surface.right_ledge ||
        a->motion.type != b->motion.type || a->motion.count != b->motion.count ||
        a->motion.period != b->motion.period || a->motion.phase != b->motion.phase ||
        !grCustomEditShapeEqual(&a->shape, &b->shape) ||
        memcmp(&a->collision_kinds, &b->collision_kinds,
               sizeof(a->collision_kinds)) != 0) return false;
    for (i = 0; i < GR_CUSTOM_EDIT_MOTION_POINTS; i++)
        if (a->motion.points[i].x != b->motion.points[i].x ||
            a->motion.points[i].y != b->motion.points[i].y) return false;
    return true;
}

static bool grCustomEditUIApplyModel(void)
{
    GrCustomEditModel* model = &grCustomEditUIWorkspace->model;
    GrCustomMetaBounds blast;
    f32 stage_scale = grCustomEditUIStageScale();
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    s32 i, j;
    u8 created[GRCEM_MAX_ITEMS];
    memset(created, 0, sizeof(created));
    /* Validate identity and ownership before any release, allocation or write. */
    for (i = 0; i < model->stage.count; i++) {
        GrCustomEditModelItem* item = &model->stage.items[i];
        GrCustomEditUIItem* runtime;
        if (!(item->flags & GRCEM_PRESENT)) continue;
        if (package == NULL || item->source_index < 0 ||
            item->source_index >= package->component_count || item->material < 0 ||
            item->material >= 8) {
            grCustomEditUIModelError = GRCEM_BAD_ITEM;
            return false;
        }
        runtime = grCustomEditUIFindModelItem(item->id);
        if ((runtime != NULL &&
             (runtime->component_index != item->source_index ||
              runtime->is_clone != ((item->flags & GRCEM_CLONE) != 0) ||
              runtime->base_surface.traction_code > 12)) ||
            (runtime == NULL && !(item->flags & GRCEM_CLONE))) {
            grCustomEditUIModelError = GRCEM_BAD_ITEM;
            return false;
        }
        if (item->owner_base >= 0) {
            for (j = 0; j < model->stage.count; j++) {
                GrCustomEditModelItem* owner = &model->stage.items[j];
                if (owner->id == item->owner_base &&
                    (owner->flags & GRCEM_PRESENT) && (owner->flags & GRCEM_IS_BASE) &&
                    (!(owner->flags & GRCEM_DELETED) || (item->flags & GRCEM_DELETED))) break;
            }
            if (j == model->stage.count) {
                grCustomEditUIModelError = GRCEM_NO_OWNER;
                return false;
            }
        }
    }
    /* Reconcile identity before transforms. Undoing an insertion actually
     * releases its visual and collision slot, rather than leaking clones. */
    for (i = grCustomEditUIItemCount - 1; i >= 0; i--) {
        GrCustomEditUIItem* runtime = &grCustomEditUIItems[i];
        if (runtime->is_clone && !grCustomEditUIModelHasId(&model->stage, runtime->model_id)) {
            grCustomEditUIReleaseCloneItem(runtime);
            memmove(runtime, runtime + 1,
                (grCustomEditUIItemCount - i - 1) * sizeof(*runtime));
            grCustomEditUIItemCount--;
            memset(&grCustomEditUIItems[grCustomEditUIItemCount], 0, sizeof(*runtime));
        }
    }
    for (i = 0; i < model->stage.count; i++) {
        GrCustomEditModelItem* item = &model->stage.items[i];
        GrCustomEditUIItem* runtime;
        const GrCustomMetaComponent* component;
        GrCustomEditUIModelIdentity* identity;
        if (!(item->flags & GRCEM_PRESENT)) continue;
        runtime = grCustomEditUIFindModelItem(item->id);
        if (runtime != NULL) continue;
        component = grCustomMetaGetComponent(grCustomMetaGetActiveStagePackage(), item->source_index);
        if (component == NULL || !(item->flags & GRCEM_CLONE)) {
            grCustomEditUIModelError = GRCEM_BAD_ITEM;
            return false;
        }
        identity = grCustomEditUIReserveModelIdentity(item, component);
        if (identity == NULL || identity->source_index != item->source_index) {
            grCustomEditUIModelError = GRCEM_CAPACITY;
            return false;
        }
        if (!grCustomEditUICreateCloneItem(item->source_index,
            identity->component_id_hash, identity->prototype_stage_id_hash,
            identity->prototype_component_id_hash, identity->ordinal, &runtime)) {
            grCustomEditUIModelError = GRCEM_CAPACITY;
            return false;
        }
        runtime->model_id = item->id;
        created[i] = 1;
        for (j = 0; j < grCustomEditUILoadedRecordCount; j++) {
            if (grCustomEditUILoadRecords[j].component_id_hash == runtime->component_id_hash) {
                grCustomEditUICaptureRecordBaseline(&runtime->record,
                    &grCustomEditUILoadRecords[j]);
                runtime->has_record = 1;
                break;
            }
        }
    }
    for (i = 0; i < model->stage.count; i++) {
        GrCustomEditModelItem* item = &model->stage.items[i];
        GrCustomEditUIItem* runtime = grCustomEditUIFindModelItem(item->id);
        GrCustomEditUIItem* owner = grCustomEditUIFindModelItem(item->owner_base);
        GrCustomEditUIItem previous;
        bool needs_apply;
        if (!(item->flags & GRCEM_PRESENT)) continue;
        if (runtime == NULL) return false;
        previous = *runtime;
        needs_apply = created[i] || (runtime->is_clone && !runtime->deleted &&
            runtime->clone_slot == GR_CUSTOM_META_NO_INDEX);
        runtime->x = item->x;
        runtime->y = item->y;
        runtime->rotation = item->rotation;
        runtime->scale_x = item->scale_x;
        runtime->scale_y = item->scale_y;
        runtime->motion = item->motion;
        {
            const GrCustomEditShape* shape = grCustomEditModelGetShape(model, i);
            if (shape) runtime->shape = *shape;
            else memset(&runtime->shape, 0, sizeof(runtime->shape));
        }
        {
            const GrCustomEditCollisionKinds* kinds =
                grCustomEditModelGetCollisionKinds(model, i);
            if (kinds) runtime->collision_kinds = *kinds;
            else memset(&runtime->collision_kinds, 0, sizeof(runtime->collision_kinds));
        }
        runtime->hidden = (item->flags & GRCEM_HIDDEN) != 0;
        runtime->deleted = (item->flags & GRCEM_DELETED) != 0;
        runtime->is_base = (item->flags & GRCEM_IS_BASE) != 0;
        for (j = 0; owner != NULL && j < model->stage.count; j++) {
            if (model->stage.items[j].id == item->owner_base &&
                (model->stage.items[j].flags & GRCEM_DELETED)) owner = NULL;
        }
        runtime->owner_base_hash = owner != NULL ? owner->component_id_hash : 0;
        runtime->surface.drop_through = (item->surface_values & GRCEM_DROP_THROUGH) != 0;
        runtime->surface.techable = (item->surface_values & GRCEM_TECHABLE) != 0;
        runtime->surface.left_ledge = (item->surface_values & GRCEM_LEFT_LEDGE) != 0;
        runtime->surface.right_ledge = (item->surface_values & GRCEM_RIGHT_LEDGE) != 0;
        runtime->surface_overrides = item->surface_overrides;
        runtime->surface.material = item->material > 0 && item->material < 8 ?
            grCustomEditUIMaterials[item->material] : runtime->base_surface.material;
        runtime->surface.traction_code =
            grCustomEditUIAbs(item->traction - grCustomEditUITractions[runtime->base_surface.traction_code]) < 0.001F ?
            runtime->base_surface.traction_code : grCustomEditUITractionCode(item->traction);
        runtime->dirty = 1;
        for (j = 0; j < model->saved.count; j++) {
            GrCustomEditModelItem* saved = &model->saved.items[j];
            if (saved->id != item->id) continue;
            runtime->dirty = saved->flags != item->flags ||
                saved->owner_base != item->owner_base || saved->x != item->x ||
                saved->y != item->y || saved->rotation != item->rotation ||
                saved->scale_x != item->scale_x || saved->scale_y != item->scale_y ||
                saved->surface_values != item->surface_values ||
                saved->surface_overrides != item->surface_overrides ||
                saved->material != item->material || saved->traction != item->traction ||
                saved->shape_ref != item->shape_ref ||
                saved->collision_ref != item->collision_ref ||
                memcmp(&saved->motion, &item->motion, sizeof(item->motion)) != 0;
            break;
        }
        /* An inferred owner becomes explicit when another base is added.
         * Persist that relation even if this item's transform never changed. */
        if (!runtime->is_base && runtime->owner_base_hash != 0 &&
            (!runtime->has_record ||
             !(runtime->record.property_mask & GR_CUSTOM_EDIT_PROPERTY_OWNER) ||
             runtime->record.owner_component_id_hash != runtime->owner_base_hash))
            runtime->dirty = 1;
        grCustomEditUIResolveNativeSurface(runtime);
        /* Unchanged pieces already own their validated geometry. This also
         * compares the partially applied UI state during transaction rollback,
         * so every changed piece is restored after a later operation fails. */
        if (needs_apply || !grCustomEditUIRuntimeStateEqual(&previous, runtime)) {
            /* Geometry already refreshes collision using the applied hidden
             * state. Repeating visibility would redo joint bounds/kinds and
             * the surface pass; only actual transitions/new resources need it. */
            bool apply_visibility = needs_apply ||
                previous.hidden != runtime->hidden ||
                previous.deleted != runtime->deleted ||
                previous.is_clone != runtime->is_clone;
            if (!grCustomEditUIApplyItemWithVisibility(runtime, apply_visibility)) {
                grCustomEditUIModelError = GRCEM_OUT_OF_RANGE;
                return false;
            }
        }
    }
    blast.left = model->stage.blast.left * stage_scale;
    blast.right = model->stage.blast.right * stage_scale;
    blast.top = model->stage.blast.top * stage_scale;
    blast.bottom = model->stage.blast.bottom * stage_scale;
    if (!grCustomMetaSetBlastBounds(&blast)) {
        grCustomEditUIModelError = GRCEM_BAD_BOUNDS;
        return false;
    }
    grCustomEditUIWorkspace->bounds_dirty =
        model->stage.blast.left != model->default_blast.left ||
        model->stage.blast.right != model->default_blast.right ||
        model->stage.blast.top != model->default_blast.top ||
        model->stage.blast.bottom != model->default_blast.bottom;
    for (i = 0; i < model->stage.spawn_count; i++) {
        if (!grCustomMetaSetSpawnPoint(false, i,
                model->stage.spawns[i].x,
                model->stage.spawns[i].y)) {
            grCustomEditUIModelError = GRCEM_OUT_OF_RANGE;
            return false;
        }
    }
    for (i = 0; i < model->stage.respawn_count; i++) {
        if (!grCustomMetaSetSpawnPoint(true, i,
                model->stage.respawns[i].x,
                model->stage.respawns[i].y)) {
            grCustomEditUIModelError = GRCEM_OUT_OF_RANGE;
            return false;
        }
    }
    return true;
}

/* Telemetry observes the complete struct bytes, including inactive tails.
 * Keep an owned snapshot rather than relying on a revision or reused slot. */
static u32 grCustomEditUICachedShapeHash(const GrCustomEditShape* shape)
{
    static GrCustomEditShape previous;
    static u32 hash;
    static bool valid;
    if (shape == NULL || shape->point_count == 0) return 0;
    if (!valid || memcmp(&previous, shape, sizeof(*shape)) != 0) {
        memcpy(&previous, shape, sizeof(*shape));
        hash = grCustomEditFormatCrc32(shape, sizeof(*shape));
        valid = true;
    }
    return hash;
}

static void grCustomEditUIPrototypeTelemetry(void)
{
    GrCustomEditModel* model = &grCustomEditUIWorkspace->model;
    GrCustomEditUIItem* item = NULL;
    bool measure_shape = model->mode == GRCEM_SHAPE;
    bool draft_mode = model->mode == GRCEM_DRAFT ||
        (model->mode == GRCEM_PROPERTIES && model->property_return_mode == GRCEM_DRAFT);
    u32 phase_started = measure_shape ? OSGetTick() : 0;
    const GrCustomMetaComponent* draft_component = draft_mode ?
        grCustomMetaGetComponent(grCustomMetaGetActiveStagePackage(), model->draft.source_index) : NULL;
    f32 stage_scale = grCustomEditUIStageScale();
    s32 i;
    grCustomEditUIHoldKind = model->hold;
    grCustomEditUISnapEnabled = model->snap_enabled != 0;
    grCustomEditUISnapFlags = model->snap_flags;
    grCustomEditUISnapLabel = model->snap_label;
    grCustomEditUISnapX = model->snap_anchor_x.x;
    grCustomEditUISnapY = model->snap_anchor_y.y;
    grCustomEditUIPinX = model->pin.x;
    grCustomEditUIPinY = model->pin.y;
    grCustomEditUIBlastLeft = model->stage.blast.left * stage_scale;
    grCustomEditUIBlastRight = model->stage.blast.right * stage_scale;
    grCustomEditUIBlastTop = model->stage.blast.top * stage_scale;
    grCustomEditUIBlastBottom = model->stage.blast.bottom * stage_scale;
    grCustomEditUICatalogIndex = model->catalog_index;
    grCustomEditUICatalogCount = model->catalog_count;
    grCustomEditUICatalogCategory = model->catalog_category;
    grCustomEditUICatalogAll = model->catalog_all;
    grCustomEditUICatalogVisibleCount = grCustomEditModelCatalogIndices(model, NULL, 0);
    grCustomEditUIFavoriteCount = model->favorite_count;
    grCustomEditUIDraftPrototypeHash = draft_component != NULL ? draft_component->prototype_hash : 0;
    grCustomEditUIDraftVisualLive = draft_mode &&
        grCustomEditUIPickerPreviewWrapper != NULL;
    grCustomEditUICursorX = model->cursor.x;
    grCustomEditUICursorY = model->cursor.y;
    grCustomEditUIPrototypeMode = model->mode;
    grCustomEditUISpawnKind = model->spawn_kind;
    grCustomEditUISpawnIndex = model->spawn_player;
    grCustomEditUISpawnCount = model->spawn_kind == GRCEM_SPAWN_RESPAWN ?
        model->stage.respawn_count : model->stage.spawn_count;
    grCustomEditUISpawnX = grCustomEditUISpawnY = 0.0F;
    if (model->spawn_player >= 0 && model->spawn_player < grCustomEditUISpawnCount) {
        const GrCustomEditModelPoint* point = model->spawn_kind == GRCEM_SPAWN_RESPAWN ?
            &model->stage.respawns[model->spawn_player] : &model->stage.spawns[model->spawn_player];
        grCustomEditUISpawnX = point->x * stage_scale;
        grCustomEditUISpawnY = point->y * stage_scale;
    }
    grCustomEditUIHelpOpen = model->help_open;
    grCustomEditUIHistoryCount = model->history_count;
    grCustomEditUIHistoryPosition = model->history_pos;
    grCustomEditUISelectionCount = 0;
    for (i = 0; i < model->stage.count; i++) {
        if (model->stage.selected[i]) grCustomEditUISelectionCount++;
    }
    if (model->stage.primary >= 0 && model->stage.primary < model->stage.count) {
        item = grCustomEditUIFindModelItem(model->stage.items[model->stage.primary].id);
    }
    grCustomEditUISelectedItem = item == NULL ? GR_CUSTOM_EDIT_UI_NO_SELECTION : item - grCustomEditUIItems;
    grCustomEditUISelectedComponentIdHash = item == NULL ? 0 : item->component_id_hash;
    grCustomEditUISelectedX = item == NULL ? 0 : item->x;
    grCustomEditUISelectedY = item == NULL ? 0 : item->y;
    grCustomEditUISelectedRotation = item == NULL ? 0 : item->rotation;
    grCustomEditUISnapAngle = draft_mode ?
        model->draft.rotation : grCustomEditUISelectedRotation;
    grCustomEditUISelectedScaleX = item == NULL ? 0 : item->scale_x;
    grCustomEditUISelectedScaleY = item == NULL ? 0 : item->scale_y;
    grCustomEditUISelectedHidden = item == NULL ? 0 : item->hidden;
    grCustomEditUISelectedDeleted = item == NULL ? 0 : item->deleted;
    grCustomEditUISelectedIsClone = item == NULL ? 0 : item->is_clone;
    grCustomEditUISelectedMaterial = item == NULL ? 0 : item->surface.material;
    grCustomEditUISelectedTractionCode = item == NULL ? 0 : item->surface.traction_code;
    grCustomEditUISelectedDropThrough = item == NULL ? 0 : item->surface.drop_through;
    grCustomEditUISelectedTechable = item == NULL ? 0 : item->surface.techable;
    grCustomEditUISelectedLeftLedge = item == NULL ? 0 : item->surface.left_ledge;
    grCustomEditUISelectedRightLedge = item == NULL ? 0 : item->surface.right_ledge;
    grCustomEditUIShapePointCount = item == NULL ? 0 :
        (item->shape.point_count ? item->shape.point_count : 4);
    grCustomEditUIShapeTriangleCount = item == NULL ? 0 :
        (item->shape.point_count ? item->shape.triangle_count : 2);
    grCustomEditUIShapeSelectedPoint = model->mode == GRCEM_SHAPE ?
        model->shape_point : GR_CUSTOM_META_NO_INDEX;
    grCustomEditUIShapeMirrorPoint = model->mode == GRCEM_SHAPE &&
        model->shape_mirror_point >= 0 ? model->shape_mirror_point : GR_CUSTOM_META_NO_INDEX;
    grCustomEditUIOutlinePointCount = model->mode == GRCEM_SHAPE ?
        model->outline.point_count : 0;
    grCustomEditUISourceLine = GR_CUSTOM_META_NO_INDEX;
    grCustomEditUICollisionKind = grCustomEditUICollisionEffectiveKind = GRCECK_AUTO;
    if (item != NULL && model->mode == GRCEM_SHAPE && model->shape_surface_mode &&
        model->shape_segment >= 0 && model->shape_segment < model->outline.segment_count) {
        grCustomEditUISourceLine = model->outline.segments[model->shape_segment].line_id;
        grCustomEditUICollisionKind = grCustomEditModelGetCollisionKind(model,
            model->stage.primary, grCustomEditUISourceLine);
        grCustomEditUICollisionEffectiveKind = grCustomMetaGetEffectiveLineKind(
            item->component_index, item->is_clone ? item->clone_slot : GR_CUSTOM_META_NO_INDEX,
            grCustomEditUISourceLine);
    }
    grCustomEditUIShapeHash = grCustomEditUICachedShapeHash(
        item != NULL ? &item->shape : NULL);
    item = grCustomEditUIFindModelItem(model->stage.active_base);
    grCustomEditUIActiveBaseId = item == NULL ? 0 : item->component_id_hash;
    grCustomEditUIMode = model->mode == GRCEM_CATALOG ? GR_CUSTOM_EDIT_UI_MODE_PICKER :
        model->mode == GRCEM_PROPERTIES ? GR_CUSTOM_EDIT_UI_MODE_SURFACE : GR_CUSTOM_EDIT_UI_MODE_TRANSFORM;
    if (measure_shape) {
        grCustomEditUIShapeTelemetryTicks += OSGetTick() - phase_started;
        grCustomEditUIShapeTelemetryCalls++;
    }
}

static f32 grCustomEditUIUnitsPerPixel(void)
{
    f32 ax = 0.0F, ay = 0.0F, bx = 0.0F, by = 0.0F;
    if (!grCustomEditUIProjectWorld(0.0F, 0.0F, &ax, &ay) ||
        !grCustomEditUIProjectWorld(100.0F * grCustomEditUIStageScale(), 0.0F, &bx, &by)) return 0.5F;
    return bx != ax ? 100.0F / grCustomEditUIAbs(bx - ax) : 0.5F;
}

static void grCustomEditUIUpdateCursorBounds(GrCustomEditModel* model)
{
    GrCustomEditModelBounds bounds;
    f32 ax, ay, bx, by, cx, cy, x1, x2, y1, y2;
    f32 scale = 100.0F * grCustomEditUIStageScale();
    /* Editor cameras face the Z=0 editing plane without roll. Invert the
     * actual rendered projection, including stage scale and VI conversion,
     * rather than estimating from a potentially stale zoom/pan setting.
     * 24 logical pixels keep the complete cursor glyph inside all four edges. */
    if (!grCustomEditUIProjectWorld(0, 0, &ax, &ay) ||
        !grCustomEditUIProjectWorld(scale, 0, &bx, &by) ||
        !grCustomEditUIProjectWorld(0, scale, &cx, &cy) ||
        grCustomEditUIAbs(bx - ax) < 0.0001F ||
        grCustomEditUIAbs(cy - ay) < 0.0001F) return;
    x1 = (24.0F - ax) * 100.0F / (bx - ax);
    x2 = (616.0F - ax) * 100.0F / (bx - ax);
    y1 = (24.0F - ay) * 100.0F / (cy - ay);
    y2 = (456.0F - ay) * 100.0F / (cy - ay);
    bounds.left = x1 < x2 ? x1 : x2;
    bounds.right = x1 > x2 ? x1 : x2;
    bounds.bottom = y1 < y2 ? y1 : y2;
    bounds.top = y1 > y2 ? y1 : y2;
    grCustomEditModelSetCursorBounds(model, &bounds);
}

static void grCustomEditUIEnsureRoutePointsVisible(const GrCustomEditModel* model)
{
    GrCustomEditModelPoint points[GR_CUSTOM_EDIT_MOTION_POINTS];
    const GrCustomEditModelItem* item;
    s32 i;
    if (model->stage.primary < 0 || model->stage.primary >= model->stage.count) return;
    item = &model->stage.items[model->stage.primary];
    if (item->motion.count < 2 || item->motion.count > GR_CUSTOM_EDIT_MOTION_POINTS) return;
    for (i = 0; i < item->motion.count; ++i) {
        points[i].x = item->x + item->motion.points[i].x;
        points[i].y = item->y + item->motion.points[i].y;
    }
    /* Shared marker framing reserves the route HUD and handle labels. */
    grCustomEditUIEnsureSpawnPointsVisible(points, item->motion.count);
}

static void grCustomEditUIPrototypeInput(HSD_PadStatus* pad)
{
    GrCustomEditUIWorkspace* ws = grCustomEditUIWorkspace;
    GrCustomEditModelInput input;
    GrCustomEditModelResult result;
    bool camera_control, camera_available, camera_help, applied;
    u32 phase_started;
    s32 i;
    GrCustomEditModelError apply_error;
    GrCustomHelpState input_help;
    GrCustomEditModelRepeat input_navigation;
    unsigned int input_held, input_chord_pending, input_chord_modifiers;
    int input_help_open, input_help_from_editor, input_level_latch;
    s32 runtime_ids[GRCEM_MAX_ITEMS];
    u32 runtime_owners[GRCEM_MAX_ITEMS];
    u8 runtime_dirty[GRCEM_MAX_ITEMS];
    u16 runtime_count;
    u8 bounds_dirty;
    GrCustomEditModelMode previous_mode = ws->model.mode;
    s32 previous_spawn_kind = ws->model.spawn_kind;
    grCustomEditUIRefreshOutline();
    grCustomEditUIUpdateCursorBounds(&ws->model);
    grCustomEditUIPrototypeTelemetry();
    camera_available =
        ((ws->model.mode == GRCEM_CANVAS && grCustomEditUISelectionCount == 0) ||
         ws->model.mode == GRCEM_SPAWNS || ws->model.mode == GRCEM_ROUTE ||
         ws->model.mode == GRCEM_SHAPE);
    camera_control = pad->err == 0 && !ws->model.help_open && camera_available &&
        (pad->button & (HSD_PAD_L | HSD_PAD_R)) == (HSD_PAD_L | HSD_PAD_R) &&
        !(pad->button & HSD_PAD_Z);
    camera_help = pad->err == 0 && camera_available &&
        (pad->button & (HSD_PAD_L | HSD_PAD_R)) == (HSD_PAD_L | HSD_PAD_R) &&
        ((pad->button & HSD_PAD_Z) || ws->model.help_open);
    grCustomEditUICameraControlActive = camera_control || camera_help;
    if (grCustomEditUIResetConfirmPending) {
        grCustomEditUICameraControlActive = 0;
        return;
    }
    if (camera_control && (pad->button & GRCEM_B) &&
        !(ws->model.previous_held & GRCEM_B)) {
        /* Preserve the stage-scoped confirmation owned by the outer UI.
         * This is not a model reset, card erase, or an undo/redo command. */
        grCustomEditModelFinish(&ws->model, &result);
        ws->model.previous_held = pad->button;
        grCustomEditUICameraControlActive = 0;
        grCustomEditUIResetConfirmPending = 1;
        grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_RESET_STAGE;
        grCustomEditUIStatus = "PRESS A TO RESET THIS STAGE / B TO CANCEL";
        lbAudioAx_80024030(0);
        grCustomEditUIPrototypeTelemetry();
        grCustomEditUIUpdateOverlay();
        return;
    }
    if (camera_control) {
        /* Camera ownership must not swallow A-release and leave a live marquee
         * or cursor velocity behind when the user returns to the canvas. */
        grCustomEditModelFinish(&ws->model, &result);
        grCustomEditUIHandleCameraInput(pad);
        ws->model.previous_held = pad->button;
        grCustomEditUIPrototypeTelemetry();
        return;
    }
    memset(&input, 0, sizeof(input));
    input.held = pad->button;
    /* Camera help describes controls without editing the stage. Only its
     * own Z gesture and B close remain actionable while it owns input. */
    if (camera_help)
        input.held &= GRCEM_Z | (ws->model.help_open ? GRCEM_B : 0);
    input.stick_x = pad->nml_stickX;
    input.stick_y = pad->nml_stickY;
    input.cstick_x = pad->nml_subStickX;
    input.cstick_y = pad->nml_subStickY;
    if (camera_help) {
        input.stick_x = input.stick_y = 0;
        input.cstick_x = input.cstick_y = 0;
    }
    input.dt = 1.0F / 60.0F;
    input.units_per_pixel = grCustomEditUIUnitsPerPixel();
    /* Reshape cannot allocate/release clones during a point gesture. Refresh
     * again on the next non-gesture input before catalog choices can use it. */
    if (!(ws->model.mode == GRCEM_SHAPE && ws->model.gesture_active)) {
        for (i = 0; i < ws->model.catalog_count; i++) {
            ws->catalog[i].available = grCustomMetaGetCloneCapacityForComponent(
                ws->catalog[i].item.source_index) > 0;
        }
    }
    phase_started = OSGetTick();
    grCustomEditUIShapeTransactionCalls++;
    grCustomEditModelBeginTransaction(&ws->model, &ws->scratch.checkpoint);
    grCustomEditUIShapeTransactionTicks += OSGetTick() - phase_started;
    phase_started = OSGetTick();
    grCustomEditUIShapeModelCalls++;
    if (pad->err != 0) grCustomEditModelFinish(&ws->model, &result);
    else grCustomEditModelStep(&ws->model, &input, &result);
    grCustomEditUIShapeModelTicks += OSGetTick() - phase_started;
    /* Remember suppressed buttons too, so closing camera help cannot invent
     * an editor press for a button that was already held inside the help. */
    if (camera_help) {
        ws->model.previous_held = pad->button & ~(GRCEM_L | GRCEM_R);
        ws->model.help_from_editor = 0;
    }
    input_help = ws->model.help;
    input_held = ws->model.previous_held;
    input_help_open = ws->model.help_open;
    input_help_from_editor = ws->model.help_from_editor;
    input_level_latch = ws->model.level_latch;
    input_navigation = ws->model.navigation;
    input_chord_pending = ws->model.chord_pending;
    input_chord_modifiers = ws->model.chord_modifiers;
    grCustomEditUIModelError = result.error;
    if (result.events & GRCEM_EVENT_CHANGED) {
        runtime_count = grCustomEditUIItemCount;
        bounds_dirty = ws->bounds_dirty;
        for (i = 0; i < runtime_count; i++) {
            runtime_ids[i] = grCustomEditUIItems[i].model_id;
            runtime_owners[i] = grCustomEditUIItems[i].owner_base_hash;
            runtime_dirty[i] = grCustomEditUIItems[i].dirty;
        }
        memcpy(grCustomEditUIModelIdentityCheckpoint, grCustomEditUIModelIdentities,
               sizeof(grCustomEditUIModelIdentities));
        phase_started = OSGetTick();
        grCustomEditUIShapeApplyCalls++;
        applied = grCustomEditUIApplyModel();
        grCustomEditUIShapeApplyTicks += OSGetTick() - phase_started;
        if (!applied) {
            apply_error = (GrCustomEditModelError) grCustomEditUIModelError;
            grCustomEditModelRollbackTransaction(&ws->model, &result);
            /* A rejected edit rolls back authoring, not the observed button
             * edges or a canceled help gesture. Holding a failed shortcut
             * must not invent a fresh press or latch help on release. */
            ws->model.help = input_help;
            ws->model.previous_held = input_held;
            ws->model.help_open = input_help_open;
            ws->model.help_from_editor = input_help_from_editor;
            ws->model.level_latch = input_level_latch;
            ws->model.chord_pending = input_chord_pending;
            ws->model.chord_modifiers = input_chord_modifiers;
            if (previous_mode == GRCEM_PROPERTIES)
                ws->model.navigation = input_navigation;
            memcpy(grCustomEditUIModelIdentities, grCustomEditUIModelIdentityCheckpoint,
                   sizeof(grCustomEditUIModelIdentities));
            if (!grCustomEditUIApplyModel()) {
                grCustomEditUIState = GR_CUSTOM_EDIT_UI_ERROR;
                grCustomEditUIStatus = "EDIT FAILED - A RELOADS / B PLAYS";
            } else {
                for (i = 0; i < runtime_count; i++) {
                    GrCustomEditUIItem* runtime = grCustomEditUIFindModelItem(runtime_ids[i]);
                    if (runtime != NULL) {
                        runtime->owner_base_hash = runtime_owners[i];
                        runtime->dirty = runtime_dirty[i];
                    }
                }
                ws->bounds_dirty = bounds_dirty;
            }
            grCustomEditUIModelError = apply_error;
            lbAudioAx_80024030(0);
        } else {
            grCustomEditUIModelRevision++;
            grCustomEditUILastAction = (result.events & GRCEM_EVENT_ADD) ? GR_CUSTOM_EDIT_UI_ACTION_ADD_PART :
                (result.events & GRCEM_EVENT_DUPLICATE) ? GR_CUSTOM_EDIT_UI_ACTION_DUPLICATE :
                (result.events & GRCEM_EVENT_DELETE) ? GR_CUSTOM_EDIT_UI_ACTION_DELETE : GR_CUSTOM_EDIT_UI_ACTION_MOVE;
        }
    } else if (result.events & GRCEM_EVENT_SELECTION) {
        grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_SELECT;
    } else if (result.events & GRCEM_EVENT_VIEW) {
        grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_MODE;
    }
    grCustomEditModelAcceptTransaction(&ws->model);
    if (ws->model.mode == GRCEM_SPAWNS &&
        (previous_mode != GRCEM_SPAWNS || previous_spawn_kind != ws->model.spawn_kind)) {
        grCustomEditUIEnsureSpawnPointsVisible(
            ws->model.spawn_kind == GRCEM_SPAWN_RESPAWN ? ws->model.stage.respawns : ws->model.stage.spawns,
            ws->model.spawn_kind == GRCEM_SPAWN_RESPAWN ? ws->model.stage.respawn_count : ws->model.stage.spawn_count);
    }
    if (ws->model.mode == GRCEM_ROUTE && !ws->model.gesture_active &&
        grCustomEditUIModelError == GRCEM_OK &&
        (previous_mode != GRCEM_ROUTE ||
         (result.events & (GRCEM_EVENT_COMMIT | GRCEM_EVENT_HISTORY | GRCEM_EVENT_ROLLBACK)))) {
        grCustomEditUIEnsureRoutePointsVisible(&ws->model);
    }
    /* Reshape changes handles, not framing. Preserve the user's camera on
     * entry, point edits and history; L+R camera controls remain explicit. */
    if (result.error != GRCEM_OK) lbAudioAx_80024030(0);
    grCustomEditUIPrototypeTelemetry();
    if ((result.events & GRCEM_EVENT_RESET_STAGE) && grCustomEditUIModelError == GRCEM_OK) {
        grCustomEditUIResetConfirmPending = 1;
        grCustomEditUILastAction = GR_CUSTOM_EDIT_UI_ACTION_RESET_STAGE;
        grCustomEditUIStatus = "PRESS A TO RESET THIS STAGE / B TO CANCEL";
        grCustomEditUIUpdateOverlay();
    } else if ((result.events & GRCEM_EVENT_FAVORITES) && grCustomEditUIModelError == GRCEM_OK) {
        grCustomEditUIBeginSaveFavorites();
    } else if ((result.events & GRCEM_EVENT_SAVE_PLAY) && grCustomEditUIModelError == GRCEM_OK) {
        grCustomEditUIBeginSaveAndPlay();
    }
}
