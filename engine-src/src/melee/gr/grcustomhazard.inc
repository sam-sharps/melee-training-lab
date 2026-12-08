/* Included by grcustommeta.c so actors use the very same live transforms,
 * visibility, clone slots and immutable prototype identity as the editor. */
#define GR_CUSTOM_HAZARD_WHISPY_HASH 0x91AA929AU
#define GR_CUSTOM_HAZARD_TORNADO_HASH 0x457C2E55U

u16 grCustomMetaRuntimeActorCount = 0;
u16 grCustomMetaRuntimeWhispyCount = 0;
u16 grCustomMetaRuntimeTornadoCount = 0;
f32 grCustomMetaRuntimeWhispyWind = 0.0F;
u32 grCustomMetaRuntimeTornadoWindContacts = 0;
u32 grCustomMetaRuntimeTornadoHits = 0;
static u32 grCustomMetaActorHitFrame[12];
static u8 grCustomMetaActorHitValid[12];
/* Queries and lazy palette loads retain the last sampled animation pose. */
static u32 grCustomMetaActorSampleClock = 0;
static lbColl_80008D30_arg1 grCustomMetaTornadoHit = {
    1, 5, 90, 30, 0, 65, 0, 1, 0
};

static void grCustomMetaClearActors(void)
{
    grCustomMetaRuntimeActorCount = 0;
    grCustomMetaRuntimeWhispyCount = 0;
    grCustomMetaRuntimeTornadoCount = 0;
    grCustomMetaRuntimeWhispyWind = 0.0F;
    grCustomMetaRuntimeTornadoWindContacts = 0;
    grCustomMetaRuntimeTornadoHits = 0;
    grCustomMetaActorSampleClock = 0;
    memset(grCustomMetaActorHitFrame, 0, sizeof(grCustomMetaActorHitFrame));
    memset(grCustomMetaActorHitValid, 0, sizeof(grCustomMetaActorHitValid));
}

static bool grCustomMetaActorBounds(u16 index, u16 slot,
    GrCustomMetaBounds* bounds, HSD_JObj** wrapper, f32* scale_x, f32* pose)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    const GrCustomMetaComponent* component;
    GrCustomMetaBounds local;
    f32 x, y, rotation, sx, sy, c, s, world_scale;
    f32 base_x, base_y, base_rotation, base_sx, base_sy, lx, ly;
    u16 corner;
    if (!grCustomMetaCollisionStorageIsLive() || package == NULL ||
        index >= package->component_count) return false;
    component = grCustomMetaGetComponent(package, index);
    if (component == NULL ||
        !(component->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_HAZARD) ||
        !grCustomMetaGetComponentLocalBounds(index, &local)) return false;
    if (slot == GR_CUSTOM_META_NO_INDEX) {
        GrCustomMetaRuntimeComponent* runtime = &grCustomMetaRuntimeComponents[index];
        if (!runtime->registered || runtime->hidden) return false;
        *wrapper = runtime->wrapper;
        base_x = runtime->base_x; base_y = runtime->base_y;
        base_rotation = runtime->base_rotation;
        base_sx = runtime->base_scale_x; base_sy = runtime->base_scale_y;
    } else {
        GrCustomMetaRuntimeClone* clone;
        if (slot >= grCustomMetaRuntimeCloneCapacity) return false;
        clone = &grCustomMetaRuntimeClones[slot];
        if (!clone->active || clone->hidden || clone->source_component_index != index)
            return false;
        *wrapper = clone->wrapper;
        base_x = clone->base_x; base_y = clone->base_y;
        base_rotation = clone->base_rotation;
        base_sx = clone->base_scale_x; base_sy = clone->base_scale_y;
    }
    if (*wrapper == NULL || ((*wrapper)->flags & JOBJ_HIDDEN)) return false;
    if (base_sx == 0.0F || base_sy == 0.0F ||
        component->scale_x <= 0.0F || component->scale_y <= 0.0F) return false;
    /* Invert ApplyWrapperTransformInternal's baseline mapping. The live
     * wrapper is authoritative: the gameplay clock already names the next
     * sample, and a paused editor transform displays the authored origin. */
    rotation = (*wrapper)->rotate.z - base_rotation +
        component->rotation * GR_CUSTOM_META_DEG_TO_RAD;
    sx = (*wrapper)->scale.x * component->scale_x / base_sx;
    sy = (*wrapper)->scale.y * component->scale_y / base_sy;
    c = cosf(component->rotation * GR_CUSTOM_META_DEG_TO_RAD);
    s = sinf(component->rotation * GR_CUSTOM_META_DEG_TO_RAD);
    lx = ((base_x - component->x) * c + (base_y - component->y) * s) /
        component->scale_x;
    ly = (-(base_x - component->x) * s + (base_y - component->y) * c) /
        component->scale_y;
    *scale_x = sx;
    c = cosf(rotation); s = sinf(rotation);
    x = (*wrapper)->translate.x - lx * sx * c + ly * sy * s;
    y = (*wrapper)->translate.y - lx * sx * s - ly * sy * c;
    world_scale = Ground_801C0498();
    if (pose != NULL) {
        pose[0] = rotation;
        pose[1] = (local.right - local.left) * (sx < 0.0F ? -sx : sx) * world_scale;
        pose[2] = (local.top - local.bottom) * sy * world_scale;
    }
    bounds->left = bounds->bottom = 1000000.0F;
    bounds->right = bounds->top = -1000000.0F;
    for (corner = 0; corner < 4; corner++) {
        f32 lx = ((corner & 1) ? local.right : local.left) * sx;
        f32 ly = ((corner & 2) ? local.top : local.bottom) * sy;
        f32 wx = (x + lx * c - ly * s) * world_scale;
        f32 wy = (y + lx * s + ly * c) * world_scale;
        if (wx < bounds->left) bounds->left = wx;
        if (wx > bounds->right) bounds->right = wx;
        if (wy < bounds->bottom) bounds->bottom = wy;
        if (wy > bounds->top) bounds->top = wy;
    }
    return true;
}

/* Actor ordinals include authored pieces followed by reusable clone slots. */
static const GrCustomMetaComponent* grCustomMetaActorAt(u16 ordinal,
    GrCustomMetaBounds* bounds, HSD_JObj** wrapper, f32* scale_x, f32* pose)
{
    const GrCustomMetaHeader* package = grCustomMetaGetActiveStagePackage();
    u16 index, slot = GR_CUSTOM_META_NO_INDEX;
    if (package == NULL) return NULL;
    index = ordinal;
    if (ordinal >= package->component_count) {
        slot = ordinal - package->component_count;
        if (slot >= grCustomMetaRuntimeCloneCapacity) return NULL;
        index = grCustomMetaRuntimeClones[slot].source_component_index;
    }
    if (!grCustomMetaActorBounds(index, slot, bounds, wrapper, scale_x, pose)) return NULL;
    return grCustomMetaGetComponent(package, index);
}

static bool grCustomMetaActorTornadoWind(f32 x, f32 y,
    const GrCustomMetaBounds* bounds, const f32* pose, f32* wind_x, f32* wind_y)
{
    f32 center_x = (bounds->left + bounds->right) * 0.5F;
    f32 center_y = (bounds->bottom + bounds->top) * 0.5F;
    f32 c = cosf(pose[0]), s = sinf(pose[0]);
    return grCustomHazardTornadoWindTransformed(x, y, center_x, center_y,
        pose[1] * 0.45F, pose[2], c, s, wind_x, wind_y) != 0;
}

bool grCustomMetaGetActorWind(f32 x, f32 y, f32* wind_x, f32* wind_y)
{
    const GrCustomMetaHeader* package;
    u16 i;
    *wind_x = *wind_y = 0.0F;
    if (!grCustomMetaRuntimeStageActive || grCustomEditUIBlocksGameplay()) return false;
    package = grCustomMetaGetActiveStagePackage();
    if (package == NULL) return false;
    for (i = 0; i < package->component_count + grCustomMetaRuntimeCloneCapacity; i++) {
        GrCustomMetaBounds bounds;
        HSD_JObj* wrapper;
        f32 sx, wx, wy, pose[3];
        const GrCustomMetaComponent* actor = grCustomMetaActorAt(i, &bounds, &wrapper, &sx, pose);
        if (actor == NULL) continue;
        if (actor->prototype_hash == GR_CUSTOM_HAZARD_WHISPY_HASH) {
            *wind_x += grCustomHazardWhispyWind(grCustomMetaActorSampleClock, sx < 0.0F);
        } else if (actor->prototype_hash == GR_CUSTOM_HAZARD_TORNADO_HASH &&
                   grCustomMetaActorTornadoWind(x, y, &bounds, pose, &wx, &wy)) {
            *wind_x += wx; *wind_y += wy;
            grCustomMetaRuntimeTornadoWindContacts++;
        }
    }
    /* Several placeable actors compose without bypassing ordinary collision.
     * Bound the aggregate so a crowded authored stage cannot teleport a player. */
    if (*wind_x > 2.0F) *wind_x = 2.0F;
    if (*wind_x < -2.0F) *wind_x = -2.0F;
    if (*wind_y > 3.0F) *wind_y = 3.0F;
    if (*wind_y < -3.0F) *wind_y = -3.0F;
    return *wind_x != 0.0F || *wind_y != 0.0F;
}

bool grCustomMetaGetActorHit(u16 fighter_slot, f32 x, f32 y,
    HSD_GObj** ground, void** hit)
{
    const GrCustomMetaHeader* package;
    u16 i;
    if (!grCustomMetaRuntimeStageActive || grCustomEditUIBlocksGameplay() ||
        fighter_slot >= 12 || ground == NULL || hit == NULL) return false;
    if (grCustomMetaActorHitValid[fighter_slot] &&
        grCustomMetaRuntimeMotionClock - grCustomMetaActorHitFrame[fighter_slot] <
            GR_CUSTOM_HAZARD_HIT_COOLDOWN) return false;
    package = grCustomMetaGetActiveStagePackage();
    if (package == NULL) return false;
    for (i = 0; i < package->component_count + grCustomMetaRuntimeCloneCapacity; i++) {
        GrCustomMetaBounds bounds;
        HSD_JObj* wrapper;
        f32 sx, wx, wy, pose[3];
        const GrCustomMetaComponent* actor = grCustomMetaActorAt(i, &bounds, &wrapper, &sx, pose);
        if (actor == NULL || actor->prototype_hash != GR_CUSTOM_HAZARD_TORNADO_HASH ||
            !grCustomMetaActorTornadoWind(x, y, &bounds, pose, &wx, &wy)) continue;
        *ground = Ground_GetMapGObj(actor->wrapper_map_id);
        if (*ground == NULL) continue;
        grCustomMetaTornadoHit.kb_angle = (s32) (90.0F + pose[0] / GR_CUSTOM_META_DEG_TO_RAD);
        grCustomMetaTornadoHit.kb_angle = ((grCustomMetaTornadoHit.kb_angle % 360) + 360) % 360;
        *hit = &grCustomMetaTornadoHit;
        grCustomMetaActorHitValid[fighter_slot] = 1;
        grCustomMetaActorHitFrame[fighter_slot] = grCustomMetaRuntimeMotionClock;
        grCustomMetaRuntimeTornadoHits++;
        return true;
    }
    return false;
}

/* Source selectors are emitted in their original DObj order, each beneath an
 * independent selection JObj. Attach the native material list in that order;
 * source joint animation must never overwrite authored transforms. */
static HSD_MatAnim* grCustomMetaBindActorMaterials(HSD_JObj* joint,
    HSD_MatAnim* anim)
{
    for (; joint != NULL && anim != NULL; joint = joint->next) {
        HSD_DObj* dobj;
        if (joint->flags & JOBJ_INSTANCE) continue;
        for (dobj = joint->u.dobj; dobj != NULL && anim != NULL; dobj = dobj->next) {
            HSD_MObjAddAnim(dobj->mobj, anim);
            anim = GR_CUSTOM_DP(HSD_MatAnim, anim->next);
        }
        anim = grCustomMetaBindActorMaterials(joint->child, anim);
    }
    return anim;
}

static void grCustomMetaAnimateActorMaterials(HSD_JObj* joint, f32 frame)
{
    for (; joint != NULL; joint = joint->next) {
        HSD_DObj* dobj;
        if (joint->flags & JOBJ_INSTANCE) continue;
        for (dobj = joint->u.dobj; dobj != NULL; dobj = dobj->next) {
            HSD_MObjReqAnim(dobj->mobj, frame);
            HSD_MObjAnim(dobj->mobj);
        }
        grCustomMetaAnimateActorMaterials(joint->child, frame);
    }
}

static HSD_JObj* grCustomMetaActorMaterialJoint(HSD_JObj* joint, s32* ordinal)
{
    for (; joint != NULL; joint = joint->next) {
        HSD_DObj* dobj;
        HSD_JObj* found;
        if (joint->flags & JOBJ_INSTANCE) continue;
        for (dobj = joint->u.dobj; dobj != NULL; dobj = dobj->next) {
            if ((*ordinal)-- == 0) return joint;
        }
        found = grCustomMetaActorMaterialJoint(joint->child, ordinal);
        if (found != NULL) return found;
    }
    return NULL;
}

static void grCustomMetaUpdateActors(const GrCustomMetaHeader* package)
{
    u16 i;
    grCustomMetaRuntimeActorCount = 0;
    grCustomMetaRuntimeWhispyCount = 0;
    grCustomMetaRuntimeTornadoCount = 0;
    grCustomMetaRuntimeWhispyWind = 0.0F;
    for (i = 0; i < package->component_count + grCustomMetaRuntimeCloneCapacity; i++) {
        GrCustomMetaBounds bounds;
        HSD_JObj* wrapper;
        f32 sx, pose[3];
        const GrCustomMetaComponent* actor = grCustomMetaActorAt(i, &bounds, &wrapper, &sx, pose);
        if (actor == NULL) continue;
        grCustomMetaRuntimeActorCount++;
        if (actor->prototype_hash == GR_CUSTOM_HAZARD_WHISPY_HASH) {
            grCustomMetaRuntimeWhispyCount++;
            grCustomMetaRuntimeWhispyWind += grCustomHazardWhispyWind(
                grCustomMetaActorSampleClock, sx < 0.0F);
        } else if (actor->prototype_hash == GR_CUSTOM_HAZARD_TORNADO_HASH) {
            grCustomMetaRuntimeTornadoCount++;
        }
    }
    /* Palette clones share the source tree. Animate each source once with an
     * absolute sample so duplication cannot double its animation speed. */
    for (i = 0; i < package->component_count; i++) {
        const GrCustomMetaComponent* component = grCustomMetaGetComponent(package, i);
        GrCustomMetaRuntimeComponent* runtime = &grCustomMetaRuntimeComponents[i];
        HSD_JObj* visual;
        HSD_MatAnimJoint* materials;
        HSD_AnimJoint* joints = NULL;
        u16 state = 0;
        f32 frame;
        if ((component->prototype_hash != GR_CUSTOM_HAZARD_TORNADO_HASH &&
             component->prototype_hash != GR_CUSTOM_HAZARD_WHISPY_HASH) ||
            !runtime->registered || runtime->wrapper == NULL) continue;
        visual = runtime->wrapper->child;
        if (visual == NULL) continue;
        if (runtime->actor_matanim == NULL && runtime->actor_matanims == NULL &&
            !(component->flags & GR_CUSTOM_META_COMPONENT_FLAG_EDITOR_PALETTE)) {
            UnkArchiveStruct* archive = grDatFiles_GetArchive();
            if (archive != NULL && archive->unk0 != NULL) {
                runtime->actor_matanim = HSD_ArchiveGetPublicAddress(
                    archive->unk0, "editor_actor_matanim");
                runtime->actor_matanims = HSD_ArchiveGetPublicAddress(
                    archive->unk0, "editor_whispy_matanims");
                runtime->actor_jointanims = HSD_ArchiveGetPublicAddress(
                    archive->unk0, "editor_whispy_jointanims");
            }
        }
        if (component->prototype_hash == GR_CUSTOM_HAZARD_WHISPY_HASH) {
            u32 phase = grCustomMetaActorSampleClock % GR_CUSTOM_HAZARD_WHISPY_PERIOD;
            if (runtime->actor_matanims == NULL || runtime->actor_jointanims == NULL) continue;
            state = ((grCustomMetaActorSampleClock / GR_CUSTOM_HAZARD_WHISPY_PERIOD) & 1U) ? 2 : 0;
            if (phase >= 120U && phase < 420U) { state++; frame = (f32) (phase - 120U); }
            else frame = (f32) (grCustomMetaActorSampleClock % 36U);
            materials = GR_CUSTOM_PTR_AT(HSD_MatAnimJoint, runtime->actor_matanims, state);
            joints = GR_CUSTOM_PTR_AT(HSD_AnimJoint, runtime->actor_jointanims, state);
        } else {
            materials = runtime->actor_matanim;
            frame = (f32) (grCustomMetaActorSampleClock % 23U);
        }
        if (materials == NULL) continue;
        if (runtime->actor_visual != visual || runtime->actor_bound_matanim != materials) {
            s32 ordinal = 10; /* Five trunk/root meshes, five crown panels. */
            grCustomMetaBindActorMaterials(visual, GR_CUSTOM_DP(HSD_MatAnim, materials->matanim));
            runtime->actor_visual = visual;
            runtime->actor_bound_matanim = materials;
            runtime->actor_face = NULL;
            if (joints != NULL) {
                HSD_JObj* leaf = grCustomMetaActorMaterialJoint(visual, &ordinal);
                if (leaf != NULL && leaf->parent != NULL && leaf->parent->parent != NULL) {
                    runtime->actor_face = leaf->parent->parent;
                    HSD_JObjAddAnimAll(runtime->actor_face, joints, NULL, NULL);
                }
            }
        }
        grCustomMetaAnimateActorMaterials(visual, frame);
        if (runtime->actor_face != NULL) {
            HSD_JObjReqAnimAll(runtime->actor_face, frame);
            HSD_JObjAnimAll(runtime->actor_face);
        }
    }
}
