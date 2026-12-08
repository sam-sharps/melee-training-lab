/* Training uses only the geometry loaded from the mounted retail disc. */
typedef struct GrCustomArtworkMeshSource {
    u32 prototype_hash;
    const GrCustomShapeRenderArtworkBinding* binding;
    u32 display_hash, position_hash;
    u16 flags, display_blocks, position_first, position_count;
    u8 path_count, path_length[2], paths[2][4];
    u8 dobj_index, pobj_index;
    u32 descriptors[3][6];
    f32 normalized_pose[2][4];
} GrCustomArtworkMeshSource;
static const GrCustomEditShape* grCustomArtworkProfileForPrototype(u32 prototype_hash)
{
    (void)prototype_hash;
    return NULL;
}

static const GrCustomArtworkMeshSource* grCustomArtworkMeshForPrototype(u32 prototype_hash)
{
    (void)prototype_hash;
    return NULL;
}
