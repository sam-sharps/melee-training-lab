#ifndef MELEE_GR_CUSTOM_EDIT_DRAW_H
#define MELEE_GR_CUSTOM_EDIT_DRAW_H

#include <Runtime/platform.h>

/* All canvas coordinates are 640x480 pixels, origin top-left, Y down.
 * Supply transformed corners in perimeter order (NW, NE, SE, SW locally).
 * This renderer has no dependency on the editor's model or world camera. */
#define GR_CUSTOM_EDIT_DRAW_CATALOG_SIZE 24
#define GR_CUSTOM_EDIT_DRAW_MAX_OBJECTS 144
#define GR_CUSTOM_EDIT_DRAW_MAX_LINES 512
#define GR_CUSTOM_EDIT_DRAW_MAX_TRIANGLES 256
#define GR_CUSTOM_EDIT_DRAW_MAX_SPAWNS 4
#define GR_CUSTOM_EDIT_DRAW_MAX_SHAPE_HANDLES 576

typedef struct GrCustomEditDrawPoint {
    f32 x, y;
} GrCustomEditDrawPoint;

typedef struct GrCustomEditDrawRect {
    f32 left, top, right, bottom;
} GrCustomEditDrawRect;

typedef struct GrCustomEditDrawTriangle {
    GrCustomEditDrawPoint p[3];
} GrCustomEditDrawTriangle;

enum GrCustomEditDrawSelection {
    GR_CUSTOM_EDIT_DRAW_UNSELECTED,
    GR_CUSTOM_EDIT_DRAW_PRIMARY,
    GR_CUSTOM_EDIT_DRAW_SECONDARY
};

enum GrCustomEditDrawSurfaceFlags {
    GR_CUSTOM_EDIT_DRAW_SURFACE = 1 << 0,
    GR_CUSTOM_EDIT_DRAW_DROP = 1 << 1,
    GR_CUSTOM_EDIT_DRAW_TECH = 1 << 2,
    GR_CUSTOM_EDIT_DRAW_LEDGE_START = 1 << 3,
    GR_CUSTOM_EDIT_DRAW_LEDGE_END = 1 << 4,
    GR_CUSTOM_EDIT_DRAW_BADGE = 1 << 5,
    GR_CUSTOM_EDIT_DRAW_CHARACTER = 1 << 6
};

typedef struct GrCustomEditDrawLine {
    GrCustomEditDrawPoint a, b;
    u8 flags;
} GrCustomEditDrawLine;

typedef struct GrCustomEditDrawOutlineLine {
    GrCustomEditDrawPoint a, b;
    u8 kind, selected;
} GrCustomEditDrawOutlineLine;

typedef struct GrCustomEditDrawObject {
    GrCustomEditDrawPoint corners[4];
    u8 selection;
    u8 hovered;
    u8 draft;
} GrCustomEditDrawObject;

typedef struct GrCustomEditDrawSurface {
    u8 flags;
    /* Hundredths: 5 -> 0.05x, 100 -> 1.00x. Clamped to 999 for display. */
    u16 traction_hundredths;
    const char* material;
} GrCustomEditDrawSurface;

#define GR_CUSTOM_EDIT_DRAW_MAX_PROPERTIES 6
typedef struct GrCustomEditDrawProperty {
    const char* label;
    char value[24];
} GrCustomEditDrawProperty;

typedef struct GrCustomEditDrawCatalogEntry {
    const char* name;
    GrCustomEditDrawSurface surface;
    /* Definition-local coordinates. bounds must enclose triangles AND lines.
     * No per-tile labels. Missing geometry gets a neutral unavailable mark,
     * never an invented component silhouette. */
    GrCustomEditDrawRect bounds;
    const GrCustomEditDrawTriangle* triangles;
    u16 triangle_count;
    const GrCustomEditDrawLine* lines;
    u16 line_count;
    u8 favorite;
    u8 unavailable;
} GrCustomEditDrawCatalogEntry;

enum GrCustomEditDrawMode {
    GR_CUSTOM_EDIT_DRAW_CANVAS,
    GR_CUSTOM_EDIT_DRAW_PLACEMENT,
    GR_CUSTOM_EDIT_DRAW_CATALOG,
    GR_CUSTOM_EDIT_DRAW_BOUNDS,
    GR_CUSTOM_EDIT_DRAW_PAUSE,
    GR_CUSTOM_EDIT_DRAW_DIALOG,
    GR_CUSTOM_EDIT_DRAW_SPAWNS,
    GR_CUSTOM_EDIT_DRAW_ROUTE,
    GR_CUSTOM_EDIT_DRAW_SHAPE,
    GR_CUSTOM_EDIT_DRAW_PROPERTIES
};

enum GrCustomEditDrawGesture {
    GR_CUSTOM_EDIT_DRAW_FREE,
    GR_CUSTOM_EDIT_DRAW_BODY,
    GR_CUSTOM_EDIT_DRAW_CORNER,
    GR_CUSTOM_EDIT_DRAW_ORBIT,
    GR_CUSTOM_EDIT_DRAW_DRAFT_SIZE
};

#define GR_CUSTOM_EDIT_DRAW_SNAP_X 1U
#define GR_CUSTOM_EDIT_DRAW_SNAP_Y 2U
#define GR_CUSTOM_EDIT_DRAW_SNAP_ANGLE 4U
#define GR_CUSTOM_EDIT_DRAW_SNAP_POINT 8U

typedef struct GrCustomEditDrawView {
    u8 visible;
    u8 mode;
    u8 help;
    u8 camera_active;
    u8 gesture;
    /* Projected accepted snap references, never the free cursor position. */
    u8 snap_visible, snap_enabled, snap_bypassed, snap_flags, snap_label;
    GrCustomEditDrawPoint snap_anchor_x, snap_anchor_y;
    GrCustomEditDrawPoint snap_target_x, snap_target_y;
    GrCustomEditDrawPoint snap_angle_a, snap_angle_b;
    /* Current initial/respawn group in player order. -1 means no selection. */
    GrCustomEditDrawPoint spawn_points[GR_CUSTOM_EDIT_DRAW_MAX_SPAWNS];
    GrCustomEditDrawPoint route_points[4];
    u8 route_count, route_type, route_selected;
    u16 route_period, route_phase;
    u8 route_available;
    GrCustomEditDrawPoint shape_points[64];
    u8 shape_triangles[122][3];
    u8 shape_count, shape_triangle_count, shape_available;
    u16 shape_selected, shape_mirror_selected; /* 65535 means no handle. */
    GrCustomEditDrawPoint shape_handles[GR_CUSTOM_EDIT_DRAW_MAX_SHAPE_HANDLES];
    u16 shape_handle_ids[GR_CUSTOM_EDIT_DRAW_MAX_SHAPE_HANDLES];
    u16 shape_handle_count;
    const GrCustomEditDrawOutlineLine* shape_outline;
    u16 shape_outline_count;
    u8 shape_has_outline, shape_surface_mode;
    u8 shape_stretch, shape_deletable, shape_base_protected;
    u8 shape_surface_kind, shape_effective_kind;
    u16 shape_segment_selected, shape_segment_count;
    GrCustomEditDrawPoint shape_insert, shape_mirror_insert;
    u8 shape_insert_visible; /* Nearest outside-edge insertion preview. */
    u8 shape_mirror_insert_visible;
    u8 spawn_count;
    u8 spawn_respawn;
    s8 spawn_selected;
    const GrCustomEditDrawObject* objects;
    u16 object_count;
    const GrCustomEditDrawLine* lines;
    u16 line_count;
    GrCustomEditDrawPoint cursor;
    u8 cursor_visible;
    u8 cursor_has_target;
    u8 cursor_over_handle;
    u8 handles_visible;
    GrCustomEditDrawPoint handles[4];
    /* -1 when inactive. The diagonal opposite becomes a hollow pinned ring. */
    s8 active_handle;
    s8 hot_handle;
    u8 marquee_visible;
    GrCustomEditDrawRect marquee;
    u8 blast_visible;
    GrCustomEditDrawRect blast;
    u8 base_visible;
    GrCustomEditDrawPoint base;
    /* Only show requested alignment axes, never a persistent movement grid. */
    u8 alignment_visible;
    f32 alignment_x;
    u8 surface_visible;
    f32 surface_target_y;
    GrCustomEditDrawSurface surface;
    /* Fixed borrowed view storage; the property menu never allocates. */
    GrCustomEditDrawProperty properties[GR_CUSTOM_EDIT_DRAW_MAX_PROPERTIES];
    u8 property_count, property_selected, property_multiple, property_draft;
    const char* property_target_name;
    GrCustomEditDrawRect property_target_bounds;
    /* Optional transient corner/draft-size readout, e.g. "120 X 24  15 DEG".
     * Ignored outside CORNER/ORBIT/DRAFT_SIZE gestures. */
    const char* gesture_readout;
    const GrCustomEditDrawCatalogEntry* catalog;
    u8 catalog_count;
    u8 catalog_selected;
    const char* catalog_category;
    u8 catalog_category_index;
    u8 catalog_all;
    u16 catalog_page; /* 1-based */
    u16 catalog_page_count;
    /* Optional short-lived refusal/error only; NULL during ordinary editing.
     * Keep to 47 ASCII characters. Parent owns expiry and wording. */
    const char* status;
    /* Card/lifecycle presentation shares the editor font, colors and buttons.
     * A busy dialog is non-interactive; primary/secondary labels map to A/B. */
    u8 dialog_busy;
    u8 dialog_warning;
    const char* dialog_title;
    const char* dialog_message;
    const char* dialog_detail;
    const char* dialog_primary;
    const char* dialog_secondary;
} GrCustomEditDrawView;

#if MELEE_STAGE_BUILDER_MOD
/* Create once per editor session; destroy BEFORE scene GObj teardown.
 * A late GXLinkMax callback draws after gameplay/HUD cameras, even when the
 * stock interface is hidden. No process callback or gameplay input is owned.
 * SetView borrows the view and all its pointers until SetView(NULL)/Destroy;
 * use persistent storage, update it before rendering, never a stack view.
 * No allocation occurs on SetView or during rendering. Create is idempotent.
 */
bool grCustomEditDrawCreate(void);
/* Opaque initial-load cover. Call after scene rendering; allocates nothing. */
void grCustomEditDrawLoading(void);
/* Update/teardown boundary only: may retire prior asynchronous panel commands. */
void grCustomEditDrawSetView(const GrCustomEditDrawView* view);
void grCustomEditDrawDestroy(void);
#endif

#endif
