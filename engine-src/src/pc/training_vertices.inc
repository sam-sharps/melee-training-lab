/* Geometry first loaded after the beginning of the match has no entry in the
 * fresh process's vertex upload table. On restore, derive those bounds again
 * from the actual meshes that the restored scene submits for drawing. */
typedef struct {
    const HSD_VtxDescList* verts;
    const u8* display;
    u16 chunks;
} LabDrawMesh;

static bool lab_recover_vertices;
static LabDrawMesh lab_draw_meshes[1024];

void pc_training_reset_vertices(void)
{
    lab_recover_vertices = true;
    memset(lab_draw_meshes, 0, sizeof lab_draw_meshes);
    if (s_cap) memset(s_table, 0, (size_t) s_cap * sizeof *s_table);
    s_count = 0;
}

bool pc_training_prepare_vertices(const HSD_PObj* pobj)
{
    if (!lab_recover_vertices || !pobj->verts) return false;
    const u32 hash = hash_ptr(pobj->display) ^ hash_ptr(pobj->verts);
    LabDrawMesh* mesh = &lab_draw_meshes[hash % (sizeof lab_draw_meshes / sizeof lab_draw_meshes[0])];
    if (mesh->verts == pobj->verts && mesh->display == pobj->display && mesh->chunks == pobj->n_display) return false;
    scan_display_list(pobj->verts, pobj->display, pobj->display ? (u32) pobj->n_display << 5 : 0);
    *mesh = (LabDrawMesh) {pobj->verts, pobj->display, pobj->n_display};
    return true;
}
