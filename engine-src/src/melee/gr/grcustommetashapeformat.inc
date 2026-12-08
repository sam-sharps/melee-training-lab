/* GSHP uses explicit byte reads: records are packed, independently of host ABI. */
static u16 grCustomMetaShapeRead16(const u8* p)
{
    return (u16) ((p[0] << 8) | p[1]);
}

static u32 grCustomMetaShapeRead32(const u8* p)
{
    return ((u32) p[0] << 24) | ((u32) p[1] << 16) |
           ((u32) p[2] << 8) | p[3];
}

static f32 grCustomMetaShapeReadFloat(const u8* p)
{
    GrCustomMetaFloatBits value;
    value.bits = grCustomMetaShapeRead32(p);
    return value.value;
}

/* v7 contains complete, independently sized GSHP/GCKD sections. v5/v6 keep
 * their original bytes and validation rules. No native-ABI casts of records. */
static bool grCustomMetaExtensionSections(const GrCustomMetaHeader* header,
    u32 size, u32* shape_start, u32* shape_size, u32* kinds_start, u32* kinds_size)
{
    const u8* bytes = (const u8*) header;
    u32 start = header->reserved_offset;
    *shape_start = *shape_size = *kinds_start = *kinds_size = 0;
    if (header->version == GR_CUSTOM_META_VERSION)
        return header->flags == 0 && header->reserved0 == 0 && header->reserved1 == 0 &&
            (start == 0 || start == size);
    if (start < header->string_data_offset || start > size ||
        header->reserved0 != 1 || header->reserved1 != 0) return false;
    if (header->version == GR_CUSTOM_META_SHAPE_VERSION) {
        if (header->flags == 0 || header->flags > header->component_count || size - start < 12) return false;
        *shape_start = start; *shape_size = size - start;
        return true;
    }
    if (header->version != GR_CUSTOM_META_COLLISION_KIND_VERSION || header->flags != 0 ||
        size - start < 20 || grCustomMetaShapeRead32(bytes + start) != 0x47455854U ||
        grCustomMetaShapeRead16(bytes + start + 4) != 1 ||
        grCustomMetaShapeRead16(bytes + start + 6) != 0 ||
        grCustomMetaShapeRead32(bytes + start + 8) != size - start) return false;
    *shape_size = grCustomMetaShapeRead32(bytes + start + 12);
    *kinds_size = grCustomMetaShapeRead32(bytes + start + 16);
    if (*shape_size > size - start - 20 || *kinds_size < 12 ||
        *kinds_size != size - start - 20 - *shape_size) return false;
    *shape_start = start + 20;
    *kinds_start = *shape_start + *shape_size;
    return true;
}

static bool grCustomMetaDecodeShapes(const GrCustomMetaHeader* header,
    u32 size, u16 requested, GrCustomEditShape* out)
{
    const u8* bytes = (const u8*) header;
    GrCustomEditShape decoded;
    u32 cursor, end, record, length, kinds_start, kinds_size;
    u16 count, section_version;
    s32 previous = -1;

    if (out != NULL) { memset(out, 0, sizeof(*out)); }
    if (!grCustomMetaExtensionSections(header, size, &cursor, &length, &kinds_start, &kinds_size)) return false;
    if (length == 0) return true;
    if (length < 12) return false;
    count = grCustomMetaShapeRead16(bytes + cursor + 6);
    section_version = grCustomMetaShapeRead16(bytes + cursor + 4);
    if (count == 0 || count > header->component_count ||
        (header->version == GR_CUSTOM_META_SHAPE_VERSION && count != header->flags)) return false;
    if (grCustomMetaShapeRead32(bytes + cursor) != 0x47534850U ||
        (section_version != 1 && section_version != 2) ||
        grCustomMetaShapeRead32(bytes + cursor + 8) != length)
    {
        return false;
    }
    end = cursor + length;
    cursor += 12;
    for (record = 0; record < count; record++) {
        u16 component, points, triangles;
        u32 i;
        bool helpers;
        if (end - cursor < 8) { return false; }
        component = grCustomMetaShapeRead16(bytes + cursor);
        points = grCustomMetaShapeRead16(bytes + cursor + 2);
        helpers = (points & GRCES_HELPER_FLAG) != 0;
        points &= ~GRCES_HELPER_FLAG;
        triangles = grCustomMetaShapeRead16(bytes + cursor + 4);
        if (component >= header->component_count || component <= previous ||
            points < 4 || points > GRCES_MAX_POINTS || triangles < 2 ||
            triangles > GRCES_MAX_TRIANGLES ||
            (helpers && section_version < 2) ||
            grCustomMetaShapeRead16(bytes + cursor + 6) != 0)
        {
            return false;
        }
        cursor += 8;
        if (end - cursor < (u32) points * 16 + (u32) triangles * 4 +
            (helpers ? GRCES_HELPER_BYTES : 0)) {
            return false;
        }
        memset(&decoded, 0, sizeof(decoded));
        decoded.point_count = points;
        decoded.triangle_count = triangles;
        for (i = 0; i < points; i++, cursor += 16) {
            decoded.points[i].source_x = grCustomMetaShapeReadFloat(bytes + cursor);
            decoded.points[i].source_y = grCustomMetaShapeReadFloat(bytes + cursor + 4);
            decoded.points[i].target_x = grCustomMetaShapeReadFloat(bytes + cursor + 8);
            decoded.points[i].target_y = grCustomMetaShapeReadFloat(bytes + cursor + 12);
        }
        for (i = 0; i < triangles; i++, cursor += 4) {
            decoded.triangles[i].a = bytes[cursor];
            decoded.triangles[i].b = bytes[cursor + 1];
            decoded.triangles[i].c = bytes[cursor + 2];
            if (bytes[cursor + 3] != 0) { return false; }
        }
        if (helpers) {
            u8 any = 0;
            for (i = 0; i < GRCES_HELPER_BYTES; i++, cursor++) {
                decoded.helpers[i] = bytes[cursor];
                any |= bytes[cursor];
            }
            if (!any) return false;
        }
        if (!grCustomEditShapeValidate(&decoded)) { return false; }
        if (component == requested && out != NULL) { *out = decoded; }
        previous = component;
    }
    return cursor == end;
}

static bool grCustomMetaDecodePackageKinds(const GrCustomMetaHeader* header,
    u32 size, u16 requested, GrCustomEditCollisionKinds* out, const u8** out_group)
{
    const u8* bytes = (const u8*) header;
    u32 cursor, length, shape_start, shape_size, end;
    u16 groups, group;
    s32 previous_component = -1;
    if (out != NULL) memset(out, 0, sizeof(*out));
    if (out_group != NULL) *out_group = NULL;
    if (!grCustomMetaExtensionSections(header, size, &shape_start, &shape_size, &cursor, &length)) return false;
    if (length == 0) return true;
    groups = grCustomMetaShapeRead16(bytes + cursor + 6);
    if (grCustomMetaShapeRead32(bytes + cursor) != 0x47434B44U ||
        grCustomMetaShapeRead16(bytes + cursor + 4) != 1 ||
        groups == 0 || groups > header->component_count ||
        grCustomMetaShapeRead32(bytes + cursor + 8) != length) return false;
    end = cursor + length; cursor += 12;
    for (group = 0; group < groups; group++) {
        u16 component, count, i;
        s32 previous_line = -1;
        const GrCustomMetaComponent* owner;
        if (end - cursor < 4) return false;
        component = grCustomMetaShapeRead16(bytes + cursor);
        count = grCustomMetaShapeRead16(bytes + cursor + 2);
        owner = grCustomMetaGetComponent(header, component);
        if (component <= previous_component || owner == NULL ||
            !(owner->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_WRAPPER) ||
            count == 0 || count > GRCECK_MAX_ENTRIES || end - cursor - 4 < (u32) count * 4) return false;
        if (component == requested) {
            if (out_group != NULL) *out_group = bytes + cursor;
            if (out != NULL) out->count = count;
        }
        cursor += 4;
        for (i = 0; i < count; i++, cursor += 4) {
            u16 id = grCustomMetaShapeRead16(bytes + cursor);
            u8 kind = bytes[cursor + 2];
            const GrCustomMetaLine* line = grCustomMetaGetLine(header, id);
            if (id <= previous_line || line == NULL || line->component_index != component ||
                grCustomMetaPackageLineEmpty(header, line) || kind < GRCECK_FLOOR ||
                kind > GRCECK_RIGHT_WALL || bytes[cursor + 3] != 0) return false;
            if (component == requested && out != NULL) {
                out->entries[i].line_id = id; out->entries[i].kind = kind;
            }
            previous_line = id;
        }
        previous_component = component;
    }
    return cursor == end;
}

static bool grCustomMetaValidateShapes(const GrCustomMetaHeader* header, u32 size)
{
    return grCustomMetaDecodeShapes(header, size, GR_CUSTOM_META_NO_INDEX, NULL) &&
        grCustomMetaDecodePackageKinds(header, size, GR_CUSTOM_META_NO_INDEX, NULL, NULL);
}

bool grCustomMetaGetPackageComponentCollisionKinds(const GrCustomMetaHeader* package,
    u16 component, GrCustomEditCollisionKinds* out)
{
    return package != NULL && out != NULL && component < package->component_count &&
        grCustomMetaDecodePackageKinds(package, package->total_size, component, out, NULL);
}

bool grCustomMetaGetDefaultComponentCollisionKinds(u16 component, GrCustomEditCollisionKinds* out)
{
    return grCustomMetaGetPackageComponentCollisionKinds(grCustomMetaGetActiveStagePackage(), component, out);
}

static bool grCustomMetaDecodeDefaultShape(const GrCustomMetaHeader* header,
    u16 component_index, GrCustomEditShape* out)
{
    if (header == NULL || out == NULL || component_index >= header->component_count) {
        return false;
    }
    return grCustomMetaDecodeShapes(header, header->total_size, component_index, out);
}
