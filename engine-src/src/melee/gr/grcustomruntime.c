#include <melee/gr/grcustommeta.h>

#if MELEE_STAGE_BUILDER_MOD

#include <melee/gr/ground.h>
#include <melee/gr/types.h>
#include <sysdolphin/baselib/jobj.h>

static GrCustomMetaSpawn grCustomMetaSpawnOverrides[2][4];
static u8 grCustomMetaSpawnOverrideValid[2][4];

static bool grCustomMetaSpawnPointIsValid(const GrCustomMetaSpawn* point)
{
    /* Ordered bounds comparisons reject infinities and NaNs as well. */
    return point != NULL && point->x >= -10000.0F && point->x <= 10000.0F &&
           point->y >= -10000.0F && point->y <= 10000.0F;
}

void grCustomMetaClearSpawnPointOverrides(void)
{
    u16 kind, i;
    for (kind = 0; kind < 2; kind++) {
        for (i = 0; i < 4; i++) {
            grCustomMetaSpawnOverrideValid[kind][i] = 0;
        }
    }
}

u16 grCustomMetaGetSpawnPointCount(bool respawn)
{
    const GrCustomMetaHeader* package;
    u16 count;
    if (!grCustomMetaRuntimeStageActive) {
        return 0;
    }
    package = grCustomMetaGetActiveStagePackage();
    if (package == NULL) {
        return 0;
    }
    count = respawn ? package->respawn_count : package->spawn_count;
    return count < 4 ? count : 4;
}

bool grCustomMetaGetDefaultSpawnPoint(bool respawn, u16 index,
                                      GrCustomMetaSpawn* out_point)
{
    const GrCustomMetaHeader* package;
    const GrCustomMetaSpawn* point;
    if (out_point == NULL || index >= grCustomMetaGetSpawnPointCount(respawn)) {
        return false;
    }
    package = grCustomMetaGetActiveStagePackage();
    point = respawn ? grCustomMetaGetRespawn(package, index)
                    : grCustomMetaGetSpawn(package, index);
    if (!grCustomMetaSpawnPointIsValid(point)) {
        return false;
    }
    *out_point = *point;
    return true;
}

bool grCustomMetaGetSpawnPoint(bool respawn, u16 index,
                               GrCustomMetaSpawn* out_point)
{
    if (!grCustomMetaGetDefaultSpawnPoint(respawn, index, out_point)) {
        return false;
    }
    if (grCustomMetaSpawnOverrideValid[respawn ? 1 : 0][index]) {
        *out_point = grCustomMetaSpawnOverrides[respawn ? 1 : 0][index];
    }
    return true;
}

static bool grCustomMetaApplyHostLandmark(bool respawn, u16 index,
                                          const GrCustomMetaSpawn* point)
{
    HSD_JObj* landmark = Ground_801C2CF4(index + (respawn ? 4 : 0));
    if (landmark == NULL || !grCustomMetaSpawnPointIsValid(point)) {
        return false;
    }
    landmark->translate.x = point->x;
    landmark->translate.y = point->y;
    HSD_JObjSetMtxDirtySub(landmark);
    return true;
}

bool grCustomMetaSetSpawnPoint(bool respawn, u16 index, f32 x, f32 y)
{
    GrCustomMetaSpawn point;
    if (index >= grCustomMetaGetSpawnPointCount(respawn)) {
        return false;
    }
    point.x = x;
    point.y = y;
    if (!grCustomMetaApplyHostLandmark(respawn, index, &point)) {
        return false;
    }
    grCustomMetaSpawnOverrides[respawn ? 1 : 0][index] = point;
    grCustomMetaSpawnOverrideValid[respawn ? 1 : 0][index] = 1;
    return true;
}

bool grCustomMetaResetSpawnPoints(void)
{
    GrCustomMetaSpawn defaults[2][4];
    u16 counts[2];
    u16 kind, i;
    if (!grCustomMetaRuntimeStageActive ||
        grCustomMetaGetActiveStagePackage() == NULL)
    {
        return false;
    }
    /* Validate all writes before changing either group. */
    for (kind = 0; kind < 2; kind++) {
        counts[kind] = grCustomMetaGetSpawnPointCount(kind != 0);
        for (i = 0; i < counts[kind]; i++) {
            if (!grCustomMetaGetDefaultSpawnPoint(kind != 0, i,
                                                   &defaults[kind][i]) ||
                Ground_801C2CF4(i + kind * 4) == NULL)
            {
                return false;
            }
        }
    }
    grCustomMetaClearSpawnPointOverrides();
    for (kind = 0; kind < 2; kind++) {
        for (i = 0; i < counts[kind]; i++) {
            grCustomMetaApplyHostLandmark(kind != 0, i, &defaults[kind][i]);
        }
    }
    return true;
}

MapCollData* grCustomMetaPrepareActiveStageCollision(void)
{
    GrCustomMetaSpawn point;
    u16 kind, i;
    /* Native visual templates differ between shared/per-player respawn.
     * Authored GRCS respawn entries always belong to the corresponding port. */
    if (grCustomMetaGetSpawnPointCount(true) != 0) {
        stage_info.unk8C.b4 = true;
    }
    /* This also runs after countdown/unpause: never overwrite a card/editor
     * override with the package default at those lifecycle checkpoints. */
    for (kind = 0; kind < 2; kind++) {
        for (i = 0; i < grCustomMetaGetSpawnPointCount(kind != 0); i++) {
            if (grCustomMetaGetSpawnPoint(kind != 0, i, &point)) {
                grCustomMetaApplyHostLandmark(kind != 0, i, &point);
            }
        }
    }
    return grCustomMetaBuildActiveStageCollision();
}

#endif
