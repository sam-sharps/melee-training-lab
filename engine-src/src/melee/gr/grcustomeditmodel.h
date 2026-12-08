#ifndef MELEE_GR_GRCUSTOMEDITMODEL_H
#define MELEE_GR_GRCUSTOMEDITMODEL_H

#include <stddef.h>
#if defined(__MWERKS__)
#include <melee/gr/grcustomeditmotion.h>
#include <melee/gr/grcustomeditshape.h>
#include <melee/gr/grcustomeditcollision.h>
#include <melee/gr/grcustomhelp.h>
#else
#include "grcustomeditmotion.h"
#include "grcustomeditshape.h"
#include "grcustomeditcollision.h"
#include "grcustomhelp.h"
#endif

/* Standalone C89 model: no game, allocator, renderer or controller dependency.
 * World Y is up; angles are degrees counterclockwise. L/R are DIGITAL clicks,
 * never analog trigger travel. All structs are caller-owned (use the scene heap for
 * large workspaces and checkpoints); no function allocates memory.
 */
#define GRCEM_MAX_ITEMS 161
#define GRCEM_MAX_COMPONENTS 128
#define GRCEM_MAX_CLONES 33
#define GRCEM_MAX_VISIBLE 33
#define GRCEM_HISTORY 16
#define GRCEM_SHAPE_POOL 128
#define GRCEM_COLLISION_POOL 128
#define GRCEM_OUTLINE_POINTS 512
#define GRCEM_OUTLINE_SEGMENTS 256
#define GRCEM_SHAPE_HANDLES (GRCES_MAX_POINTS + GRCEM_OUTLINE_POINTS)
#define GRCEM_OUTLINE_NONE 65535U
#define GRCEM_OUTLINE_MIRROR_EPS 0.0001f
#define GRCEM_MAX_CATALOG 128
#define GRCEM_RECENT 24
#define GRCEM_MAX_PLAYERS 4
#define GRCEM_SPAWN_INITIAL 0
#define GRCEM_SPAWN_RESPAWN 1
#define GRCEM_NONE (-1)

#define GRCEM_LEFT 0x0001U
#define GRCEM_RIGHT 0x0002U
#define GRCEM_DOWN 0x0004U
#define GRCEM_UP 0x0008U
#define GRCEM_Z 0x0010U
#define GRCEM_R 0x0020U
#define GRCEM_L 0x0040U
#define GRCEM_A 0x0100U
#define GRCEM_B 0x0200U
#define GRCEM_X 0x0400U
#define GRCEM_Y 0x0800U
#define GRCEM_START 0x1000U

#define GRCEM_PRESENT 0x01U
#define GRCEM_DELETED 0x02U
#define GRCEM_DECORATIVE 0x04U
#define GRCEM_IS_BASE 0x08U
#define GRCEM_HIDDEN 0x10U
#define GRCEM_CLONE 0x20U
#define GRCEM_SURFACE 0x40U

#define GRCEM_DROP_THROUGH 0x01U
#define GRCEM_TECHABLE 0x02U
#define GRCEM_LEFT_LEDGE 0x04U
#define GRCEM_RIGHT_LEDGE 0x08U
#define GRCEM_MATERIAL 0x10U
#define GRCEM_TRACTION 0x20U
#define GRCEM_SURFACE_ALL 0x3FU

#define GRCEM_EVENT_CHANGED 0x0001U
#define GRCEM_EVENT_SELECTION 0x0002U
#define GRCEM_EVENT_VIEW 0x0004U
#define GRCEM_EVENT_DUPLICATE 0x0008U
#define GRCEM_EVENT_ADD 0x0010U
#define GRCEM_EVENT_DELETE 0x0020U
#define GRCEM_EVENT_HISTORY 0x0040U
#define GRCEM_EVENT_SAVE_PLAY 0x0080U
#define GRCEM_EVENT_FAVORITE 0x0100U
#define GRCEM_EVENT_FAVORITES GRCEM_EVENT_FAVORITE
#define GRCEM_EVENT_COMMIT 0x0200U
#define GRCEM_EVENT_ROLLBACK 0x0400U
#define GRCEM_EVENT_RESET_STAGE 0x0800U /* Request confirmation; never reset here. */

typedef enum GrCustomEditModelError {
    GRCEM_OK = 0,
    GRCEM_BAD_ARGUMENT,
    GRCEM_BAD_ITEM,
    GRCEM_BAD_BOUNDS,
    GRCEM_CAPACITY,
    GRCEM_NO_SELECTION,
    GRCEM_NO_OWNER,
    GRCEM_MIXED_OWNERS,
    GRCEM_MIRROR_BASE,
    GRCEM_MIRROR_AXIS,
    GRCEM_UNSUPPORTED,
    GRCEM_EMPTY_HISTORY,
    GRCEM_LAST_ITEM,
    GRCEM_OUT_OF_RANGE,
    GRCEM_BAD_SHAPE,
    GRCEM_NO_MIRROR,
    GRCEM_REQUIRED_POINT,
    GRCEM_PROTECTED_BASE,
    GRCEM_RESET_BASE_SHAPE,
    GRCEM_BASE_FLOOR
} GrCustomEditModelError;

typedef enum GrCustomEditModelMode {
    GRCEM_CANVAS = 0, GRCEM_CATALOG, GRCEM_DRAFT, GRCEM_BOUNDS, GRCEM_SPAWNS, GRCEM_ROUTE, GRCEM_SHAPE,
    GRCEM_PROPERTIES
} GrCustomEditModelMode;

typedef enum GrCustomEditModelHold {
    GRCEM_HOLD_NONE = 0, GRCEM_HOLD_BODY, GRCEM_HOLD_MARQUEE,
    GRCEM_HOLD_CORNER, GRCEM_HOLD_ORBIT, GRCEM_HOLD_ROUTE, GRCEM_HOLD_SHAPE
} GrCustomEditModelHold;

typedef struct GrCustomEditModelPoint { float x, y; } GrCustomEditModelPoint;
/* Borrowed live geometry, in package/world coordinates. The adapter merges
 * collinear subdivision fragments; bends and distinct source edges survive.
 * owner is a stable model item ID. next returns 1 for a line, 0 at the end. */
typedef struct GrCustomEditSnapLine {
    GrCustomEditModelPoint a, b;
    int owner;
    unsigned int source_kind; /* Immutable GRCECK_*; zero if unavailable. */
} GrCustomEditSnapLine;
typedef int (*GrCustomEditSnapNext)(void* context, int* cursor,
                                  GrCustomEditSnapLine* line);

#define GRCEM_SNAP_X 1
#define GRCEM_SNAP_Y 2
#define GRCEM_SNAP_ANGLE 4
#define GRCEM_SNAP_POINT 8
enum GrCustomEditSnapLabel {
    GRCEM_SNAP_NONE, GRCEM_SNAP_CENTER, GRCEM_SNAP_MIDPOINT,
    GRCEM_SNAP_QUARTER, GRCEM_SNAP_EDGE, GRCEM_SNAP_PARALLEL,
    GRCEM_SNAP_AXIS, GRCEM_SNAP_HANDLE
};
typedef struct GrCustomEditModelBounds {
    float left, right, bottom, top;
} GrCustomEditModelBounds;

typedef struct GrCustomEditModelItem {
    int id;                  /* Stable nonnegative model ID, not array index. */
    int source_index;        /* Parent's immutable runtime/prototype mapping. */
    int owner_base;          /* Base ID, self for bases, or GRCEM_NONE. */
    unsigned int flags;
    float x, y, rotation, scale_x, scale_y;
    float min_x, max_x, min_y, max_y; /* Unscaled local geometry bounds. */
    unsigned int surface_mask;      /* Declared editable properties. */
    unsigned int surface_values;    /* Boolean property bits above. */
    unsigned int surface_overrides; /* Explicit edits; zero keeps native lines. */
    int material;                  /* Index into parent's material palette. */
    float traction;
    int motion_kind; /* Immutable supported route type, or zero. */
    GrCustomEditMotion motion;
    unsigned int shape_ref; /* Zero inherits the undeformed cage; immutable pool ID + 1. */
    unsigned int collision_ref; /* Zero: every source edge uses Auto. */
    float shape_left, shape_right, shape_bottom, shape_top; /* Normalized target bounds. */
} GrCustomEditModelItem;

typedef struct GrCustomEditModelStage {
    GrCustomEditModelItem items[GRCEM_MAX_ITEMS];
    int count;
    unsigned char selected[GRCEM_MAX_ITEMS];
    int primary;             /* Array index, or GRCEM_NONE. */
    int active_base;         /* Stable ID, or GRCEM_NONE. */
    GrCustomEditModelBounds blast;
    GrCustomEditModelPoint spawns[GRCEM_MAX_PLAYERS];
    GrCustomEditModelPoint respawns[GRCEM_MAX_PLAYERS];
    int spawn_count, respawn_count;
} GrCustomEditModelStage;

typedef struct GrCustomEditModelConfig {
    int component_limit, clone_limit; /* May LOWER the runtime caps only. */
    int visible_limit; /* New additions only; old larger saves remain editable. */
    float min_scale, max_scale;
    GrCustomEditModelBounds world;
    float min_blast_width, min_blast_height;
    int material_count;
} GrCustomEditModelConfig;

typedef struct GrCustomEditModelInput {
    unsigned int held;
    float stick_x, stick_y, cstick_x, cstick_y; /* Raw [-1, 1], Y up. */
    float dt;                /* Seconds since last poll; motion caps at 32ms. */
    float units_per_pixel;   /* Positive world distance per screen pixel. */
} GrCustomEditModelInput;

typedef struct GrCustomEditModelResult {
    unsigned int events;
    GrCustomEditModelError error;
    int created_count;
    int created[GRCEM_MAX_CLONES]; /* New array indices; inspect source_index. */
} GrCustomEditModelResult;

typedef struct GrCustomEditModelCatalogEntry {
    GrCustomEditModelItem item; /* Full defaults, including signed scale. */
    int category;             /* 3 bases, 4 platforms, 5 walls, 6 hazards. */
    int available;            /* False refuses draft/add with UNSUPPORTED. */
    unsigned int favorite_key; /* Stable prototype identity; 0 is session-only. */
    unsigned int family_key;   /* Common family identity; 0 means unique. */
    int common;               /* Curated representative; starred entries join it. */
    const char* display_name;  /* Optional short family label in Common. */
} GrCustomEditModelCatalogEntry;

typedef struct GrCustomEditModelFrame {
    float x, y, width, height, rotation;
} GrCustomEditModelFrame;

typedef struct GrCustomEditModelRepeat {
    int x, y, mode, applications;
    float elapsed, next;
} GrCustomEditModelRepeat;

typedef struct GrCustomEditModelTransaction GrCustomEditModelTransaction;

typedef struct GrCustomEditOutlinePoint {
    float x, y; /* Immutable normalized component source coordinates. */
    unsigned short vertex_id, mirror; /* Package ID; outline index or NONE. */
} GrCustomEditOutlinePoint;
typedef struct GrCustomEditOutlineSegment {
    unsigned short line_id, a, b;
    unsigned char kind; /* Original source kind, GRCECK_*. */
} GrCustomEditOutlineSegment;
typedef struct GrCustomEditOutline {
    const GrCustomEditOutlinePoint* points;
    const GrCustomEditOutlineSegment* segments;
    int source_index, point_count, segment_count;
} GrCustomEditOutline;
typedef struct GrCustomEditModelShapeHandle {
    float source_x, source_y, target_x, target_y;
    int handle; /* Visible handle ID (actual or virtual), -1 for a new point. */
    int point, mirror; /* Materialized point/-1; mirrored handle ID/-1. */
} GrCustomEditModelShapeHandle;

typedef struct GrCustomEditModel {
    GrCustomEditModelConfig config;
    GrCustomEditModelStage stage;
    GrCustomEditModelStage gesture_start;
    GrCustomEditModelStage corner_start, dpad_end;
    int history_count, history_pos, gesture_active, dirty, next_id;
    GrCustomEditModelMode mode;
    GrCustomEditModelMode property_return_mode;
    int property_index; /* Visible supported row, not a property bit. */
    /* Bare actions sharing a Z chord resolve on release, unless Z consumes
     * them first. Preserve shoulder modifiers through either release order. */
    unsigned int chord_pending, chord_modifiers;
    GrCustomEditModelHold hold;
    GrCustomEditModelPoint cursor, velocity, marquee_start, pin, pivot;
    GrCustomEditModelBounds cursor_bounds; /* Session viewport, not geometry limits. */
    int cursor_bounds_enabled;
    GrCustomEditModelFrame frame;
    GrCustomEditModelFrame corner_frame;
    int corner, hovered, help_open;
    int motion_point;
    int shape_point;
    int shape_mirror_point; /* Source-reflected selection; -1 single, self at center. */
    int shape_surface_mode, shape_segment;
    GrCustomEditOutline outline; /* Borrowed immutable selected-source outline. */
    unsigned char shape_junctions[(GRCEM_OUTLINE_POINTS + 7) / 8];
    int shape_mixed_outline; /* Derived once when the immutable outline changes. */
    /* Editing policy only: solved targets use the existing saved shape format.
     * The prepared rest cage is stable for one drag and covered by rollback. */
    int shape_stretch;
    int preserve_active, preserve_item, preserve_point, preserve_mirror;
    int preserve_axis, preserve_thin, preserve_helpers;
    GrCustomEditShape preserve_rest;
    unsigned char preserve_fixed[GRCES_MAX_POINTS]; /* Visible/original pins latched for this drag. */
    /* Session preference and transient magnets, never part of a saved stage.
     * Residual motion keeps the raw intent moving while the result is snapped. */
    int snap_enabled, snap_flags, snap_label, snap_context, snap_bypass;
    float snap_units, snap_angle_offset, snap_rotation_basis;
    GrCustomEditModelPoint snap_offset;
    GrCustomEditModelPoint snap_target_x, snap_target_y;
    GrCustomEditModelPoint snap_anchor_x, snap_anchor_y;
    GrCustomEditModelPoint snap_angle_a, snap_angle_b;
    GrCustomEditSnapNext snap_next;
    void* snap_geometry;
    unsigned int previous_held;
    GrCustomHelpState help;
    int help_from_editor, level_latch, layout_latch, b_pending, b_consumed;
    int c_active, c_fixed_seen, c_mode, c_direction;
    float c_elapsed, c_next;
    float c_start_rotation[GRCEM_MAX_ITEMS];
    GrCustomEditModelPoint c_delta[GRCEM_MAX_ITEMS];
    float draft_c_start;
    GrCustomEditModelRepeat dpad, navigation, surface_repeat;
    GrCustomEditModelStage dpad_start;
    GrCustomEditModelPoint dpad_cursor;
    GrCustomEditModelItem dpad_draft;
    GrCustomEditModelFrame dpad_frame;
    int dpad_catalog_index;
    GrCustomEditModelItem draft;
    int draft_definition;
    const GrCustomEditModelCatalogEntry* catalog; /* Caller keeps alive. */
    int catalog_count, catalog_category, catalog_index;
    int catalog_all; /* 0 Common (default), 1 every variant. */
    unsigned char favorites[GRCEM_MAX_CATALOG];
    unsigned int favorite_keys[GRCEM_MAX_CATALOG];
    int favorite_count;
    int recent[GRCEM_RECENT], recent_count;
    GrCustomEditModelBounds default_blast;
    GrCustomEditModelPoint default_spawns[GRCEM_MAX_PLAYERS];
    GrCustomEditModelPoint default_respawns[GRCEM_MAX_PLAYERS];
    int spawn_kind, spawn_player; /* Group above; player index or GRCEM_NONE. */
    GrCustomEditModelTransaction* transaction;
    /* Keep immutable saved baseline, overwritten-per-step scratch and history
     * outside the compact transaction's live-state prefix. */
    GrCustomEditModelStage saved;
    GrCustomEditModelStage work;
    GrCustomEditModelStage history[GRCEM_HISTORY + 1];
    /* Immutable versions, shared by item references in all stage snapshots.
     * Outside the transaction prefix: rollback retains references, not copies. */
    GrCustomEditShape shape_pool[GRCEM_SHAPE_POOL];
    GrCustomEditCollisionKinds collision_pool[GRCEM_COLLISION_POOL];
} GrCustomEditModel;

#define GRCEM_TRANSACTION_COMMITS 2
struct GrCustomEditModelTransaction {
    GrCustomEditModelStage stage;
    /* sizeof is an integer constant even with the target MSL's pre-C99
     * offsetof macro. Any trailing host alignment padding is harmless. */
    unsigned char state[sizeof(GrCustomEditModel) -
                        (GRCEM_HISTORY + 4) * sizeof(GrCustomEditModelStage) -
                        GRCEM_SHAPE_POOL * sizeof(GrCustomEditShape) -
                        GRCEM_COLLISION_POOL * sizeof(GrCustomEditCollisionKinds)];
    unsigned char shape_roots[GRCEM_SHAPE_POOL];
    unsigned char collision_roots[GRCEM_COLLISION_POOL];
    struct {
        GrCustomEditModelStage current, displaced;
        int position, shifted;
    } commits[GRCEM_TRANSACTION_COMMITS];
    int count, overflow;
};

void grCustomEditModelDefaultConfig(GrCustomEditModelConfig* config);
/* Camera changes constrain only navigation; never move authored geometry.
 * NULL clears the viewport and restores the configured world limits. */
GrCustomEditModelError grCustomEditModelSetCursorBounds(GrCustomEditModel* model,
    const GrCustomEditModelBounds* bounds);
/* Caller owns arrays until replaced/cleared. Selection only: never allocates
 * shape topology or edits history. Source identity guards stale descriptors. */
GrCustomEditModelError grCustomEditModelSetOutline(GrCustomEditModel* model,
    const GrCustomEditOutline* outline);
int grCustomEditModelGetShapeHandle(const GrCustomEditModel* model, int id,
    GrCustomEditModelShapeHandle* out);
/* Pure pre-movement scaffold for the selected imported point/pair. Neither
 * model nor output changes on refusal. Target-dependent repair remains the
 * responsibility of the real movement; callers must key warm data exactly. */
int grCustomEditModelPrepareShapeMove(const GrCustomEditModel* model,
    GrCustomEditShape* out);
/* Pure nearest warped source-edge preview. A non-NULL mirror requests the
 * reflected source counterpart; no topology or history is allocated. */
GrCustomEditModelError grCustomEditModelProjectShapeInsertion(
    const GrCustomEditModel* model, float target_x, float target_y,
    GrCustomEditModelShapeHandle* out, GrCustomEditModelShapeHandle* mirror);
int grCustomEditModelNextShapeHandle(const GrCustomEditModel* model, int id,
    int direction);
const GrCustomEditCollisionKinds* grCustomEditModelGetCollisionKinds(
    const GrCustomEditModel* model, int item_index);
GrCustomEditModelError grCustomEditModelLoadInitialCollisionKinds(
    GrCustomEditModel* model, int item_index, const GrCustomEditCollisionKinds* kinds);
unsigned int grCustomEditModelGetCollisionKind(const GrCustomEditModel* model,
    int item_index, unsigned short line_id);
void grCustomEditModelSetCollisionKind(GrCustomEditModel* model,
    unsigned short line_id, unsigned int kind, GrCustomEditModelResult* result);
const GrCustomEditShape* grCustomEditModelGetShape(
    const GrCustomEditModel* model, int item_index);
/* Initial package/card load only; keeps the clean saved/history baseline. */
GrCustomEditModelError grCustomEditModelLoadInitialShape(
    GrCustomEditModel* model, int item_index, const GrCustomEditShape* shape);
void grCustomEditModelEnterShape(GrCustomEditModel* model,
                                GrCustomEditModelResult* result);
/* Session preference; changing it does not rewrite any saved geometry. */
void grCustomEditModelSetShapeStretch(GrCustomEditModel* model, int stretch,
                                    GrCustomEditModelResult* result);
/* Normalized target coordinates. Move joins the current gesture; Finish/Cancel
 * commit or roll it back. Insert/Reset are complete history commands. */
void grCustomEditModelMoveShapePoint(GrCustomEditModel* model, int point,
    float x, float y, GrCustomEditModelResult* result);
/* Normalized target cursor; snap to nearest outside edge in world distance.
 * Existing endpoints are selected without changing the shape or history. */
void grCustomEditModelInsertShapePoint(GrCustomEditModel* model,
    float x, float y, GrCustomEditModelResult* result);
/* Original collision vertices and the four cage corners are required.
 * Delete the selected added control(s) as one history command. In Preserve,
 * thin platforms also remove their matching source-column support controls. */
int grCustomEditModelCanDeleteShapePoint(const GrCustomEditModel* model, int point);
void grCustomEditModelDeleteShapePoint(GrCustomEditModel* model,
    int mirrored, GrCustomEditModelResult* result);
void grCustomEditModelResetShape(GrCustomEditModel* model,
                                GrCustomEditModelResult* result);
GrCustomEditModelError grCustomEditModelInit(
    GrCustomEditModel* model, const GrCustomEditModelConfig* config,
    const GrCustomEditModelItem* items, int count,
    const GrCustomEditModelBounds* blast);
GrCustomEditModelError grCustomEditModelSetCatalog(
    GrCustomEditModel* model, const GrCustomEditModelCatalogEntry* entries,
    int count);
/* Preference data is separate from stage history/dirty state. Unknown keys
 * remain in the global list across stage catalogs. Import rejects overflow
 * atomically. Export returns the count, writing at most capacity entries. */
GrCustomEditModelError grCustomEditModelLoadFavorites(
    GrCustomEditModel* model, const unsigned int* keys, int count);
int grCustomEditModelFavoriteKeys(const GrCustomEditModel* model,
    unsigned int* keys, int capacity);
/* Initialize spawn data after Init and before editing/transactions. Points are
 * world coordinates; zero counts keep legacy callers valid. Current points
 * become the saved/history baseline and initially the reset defaults. */
GrCustomEditModelError grCustomEditModelSetSpawnPoints(
    GrCustomEditModel* model, const GrCustomEditModelPoint* spawns, int spawn_count,
    const GrCustomEditModelPoint* respawns, int respawn_count);
/* Optional authored defaults, using the counts initialized above. This keeps X
 * reset distinct from undo/cancel and the current saved-card baseline. */
GrCustomEditModelError grCustomEditModelSetSpawnDefaults(
    GrCustomEditModel* model, const GrCustomEditModelPoint* spawns,
    const GrCustomEditModelPoint* respawns);
void grCustomEditModelStep(GrCustomEditModel* model,
    const GrCustomEditModelInput* input, GrCustomEditModelResult* result);
void grCustomEditModelFinish(GrCustomEditModel* model,
    GrCustomEditModelResult* result); /* Disconnect: commit, release all input. */
void grCustomEditModelCancel(GrCustomEditModel* model,
    GrCustomEditModelResult* result); /* Roll back the entire active gesture. */
void grCustomEditModelUndo(GrCustomEditModel* model, int redo,
    GrCustomEditModelResult* result);
void grCustomEditModelMarkSaved(GrCustomEditModel* model);
/* Properties always target the primary selected item, or the unplaced draft.
 * Unsupported/decorative rows are omitted. Item is NULL outside this mode;
 * PropertyAt returns a GRCEM_* property bit, or zero for an invalid row. */
const GrCustomEditModelItem* grCustomEditModelPropertiesItem(
    const GrCustomEditModel* model);
int grCustomEditModelPropertyCount(const GrCustomEditModel* model);
unsigned int grCustomEditModelPropertyAt(const GrCustomEditModel* model, int row);

/* Runtime transaction: checkpoint BEFORE Step/Undo/Finish, apply every changed
 * item + blast + spawn point atomically in the parent, then keep the result or Restore on
 * failure. Restore includes history/IDs/input so no partial clone/history leak
 * remains. Parent must roll back its runtime too. Do not MarkSaved until actual
 * save success. SAVE_PLAY is a request, never a claim that data was persisted.
 * Reconcile the complete stage on HISTORY/ROLLBACK (including removed clones).
 * Deleted clones live only in undo snapshots and release their live capacity.
 */
void grCustomEditModelCheckpoint(const GrCustomEditModel* model,
    GrCustomEditModel* checkpoint);
void grCustomEditModelRestore(GrCustomEditModel* model,
    const GrCustomEditModel* checkpoint, GrCustomEditModelResult* result);
/* Compact runtime transaction around one Step/Undo/Finish. Two commits cover
 * finishing an existing gesture and committing the new command. Accept must
 * run before another operation; MarkSaved/Init are outside a transaction.
 * Rollback restores input, identities and history; work is disposable scratch.
 * Unexpected extra commits reject and roll back the entire transaction. */
void grCustomEditModelBeginTransaction(GrCustomEditModel* model,
    GrCustomEditModelTransaction* transaction);
void grCustomEditModelAcceptTransaction(GrCustomEditModel* model);
void grCustomEditModelRollbackTransaction(GrCustomEditModel* model,
    GrCustomEditModelResult* result);
GrCustomEditModelError grCustomEditModelSelect(GrCustomEditModel* model,
    const int* indices, int count, int primary);
/* Exact rectangle hit; Step adds screen-scaled tolerance for unambiguous
 * cursor hover/body selection while preserving empty-space marquee input. */
int grCustomEditModelHitTest(const GrCustomEditModel* model, float x, float y);
int grCustomEditModelSelectionFrame(const GrCustomEditModel* model,
    GrCustomEditModelFrame* frame);
void grCustomEditModelFrameCorner(const GrCustomEditModelFrame* frame,
    int corner, GrCustomEditModelPoint* point); /* 0=NW, 1=NE, 2=SE, 3=SW. */
int grCustomEditModelCatalogIndices(const GrCustomEditModel* model,
    int* indices, int capacity); /* Category 0 all, 1 recent, 2 favorites. */
const char* grCustomEditModelErrorString(GrCustomEditModelError error);

#endif
