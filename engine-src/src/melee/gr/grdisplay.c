#include "grdisplay.h"

#include <melee/lb/forward.h>
#if MELEE_STAGE_BUILDER_MOD
#include <melee/gr/grcustommeta.h>
#include <melee/gr/grcustomshaperender.h>
#endif

#include "ground.h"
#include "inlines.h"
#include <melee/cm/camera.h>
#include <melee/ft/ftlib.h>
#include <melee/lb/lbshadow.h>
#include <sysdolphin/baselib/cobj.h>
#include <sysdolphin/baselib/displayfunc.h>
#include <sysdolphin/baselib/fog.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mtx.h>
#include <sysdolphin/baselib/state.h>
#if MELEE_STAGE_BUILDER_MOD
#include <sysdolphin/baselib/pobj.h>
#endif

/* 1C5B90 */ static void grDisplay_801C5B90(HSD_JObj* jobj, Mtx vmtx, u32 arg2,
                                            u32 rendermode);

#if MELEE_STAGE_BUILDER_MOD
/* Private draw tag, not a material mode. HSD's ZList retains rendermode for
 * deferred TEXEDGE/XLU passes, unlike a temporary traversal-global flag. */
#define GR_DISPLAY_CUSTOM_INSTANCE_CULL 0x80000000U
/* Once a clone enters its shared source subtree, parent pointers describe the
 * original instance. Keep the clone's shape token, including an explicit
 * unshaped token, instead of resolving ownership from those shared parents. */
#define GR_DISPLAY_CUSTOM_INSTANCE_BOUND 0x01000000U

static void (*grDisplayOriginalPObjDisp)(HSD_PObj*, Mtx, Mtx, u32);

static bool grDisplayMatrixIsReflected(Mtx mtx)
{
    f32 determinant;

    if (mtx == NULL) {
        return false;
    }
    determinant =
        mtx[0][0] * (mtx[1][1] * mtx[2][2] - mtx[1][2] * mtx[2][1]) -
        mtx[0][1] * (mtx[1][0] * mtx[2][2] - mtx[1][2] * mtx[2][0]) +
        mtx[0][2] * (mtx[1][0] * mtx[2][1] - mtx[1][1] * mtx[2][0]);
    return determinant < 0.0F;
}

static void grDisplayCustomPObjDisp(HSD_PObj* pobj, Mtx vmtx, Mtx pmtx,
                                    u32 rendermode)
{
    HSD_PObj instance;
    u16 cull;

    rendermode &= ~GR_DISPLAY_CUSTOM_INSTANCE_BOUND;
    if (rendermode & GR_DISPLAY_CUSTOM_INSTANCE_CULL) {
        rendermode &= ~GR_DISPLAY_CUSTOM_INSTANCE_CULL;
        cull = pobj->flags & (POBJ_CULLFRONT | POBJ_CULLBACK);
        if ((cull == POBJ_CULLFRONT || cull == POBJ_CULLBACK) &&
            grDisplayMatrixIsReflected(pmtx))
        {
            /* Instance JObjs share their source DObjs, PObjs and materials.
             * Stock PObjDisp consumes this copy synchronously; its setup_mtx
             * still uses the real current JObj and the queued draw matrices.
             * Never disable culling or alter shared alpha/depth/materials. */
            instance = *pobj;
            instance.flags ^= POBJ_CULLFRONT | POBJ_CULLBACK;
            if (grCustomShapeRenderDraw(&instance, vmtx, pmtx, rendermode)) {
                return;
            }
            rendermode &= ~GR_CUSTOM_SHAPE_RENDER_TOKEN_MASK;
            grDisplayOriginalPObjDisp(&instance, vmtx, pmtx, rendermode);
            return;
        }
        if (grCustomShapeRenderDraw(pobj, vmtx, pmtx, rendermode)) {
            return;
        }
        rendermode &= ~GR_CUSTOM_SHAPE_RENDER_TOKEN_MASK;
    }
    grDisplayOriginalPObjDisp(pobj, vmtx, pmtx, rendermode);
}

static u32 grDisplayCustomRenderMode(void)
{
    if (!grCustomMetaRuntimeStageActive) {
        return 0;
    }
    /* Hook the stock class only, once after initialization (and again if HSD
     * reinitializes it). Subclasses with their own disp retain that behavior.
     * Non-stage draws remain exact passthrough even after this scene ends. */
    if (hsdPObj.disp != grDisplayCustomPObjDisp) {
        grDisplayOriginalPObjDisp = hsdPObj.disp;
        if (grDisplayOriginalPObjDisp == NULL) {
            grDisplayOriginalPObjDisp = HSD_PObjDisp;
        }
        hsdPObj.disp = grDisplayCustomPObjDisp;
    }
    return GR_DISPLAY_CUSTOM_INSTANCE_CULL;
}
#endif

void grDisplay_801C5B90(HSD_JObj* jobj, Mtx vmtx, u32 flags, u32 rendermode)
{
    HSD_GObj* cur;
    HSD_CObj* cobj;
    Mtx mtx;
    Vec3 fighter_pos;
    u32 unused[6];

    if (jobj != NULL) {
#if MELEE_STAGE_BUILDER_MOD
        if ((rendermode & GR_DISPLAY_CUSTOM_INSTANCE_CULL) &&
            !(rendermode & GR_DISPLAY_CUSTOM_INSTANCE_BOUND)) {
            rendermode = grCustomShapeRenderTag(jobj, vmtx, rendermode);
        }
        if ((rendermode & GR_DISPLAY_CUSTOM_INSTANCE_CULL) &&
            grCustomMetaIsCloneVisualInstance(jobj)) {
            rendermode |= GR_DISPLAY_CUSTOM_INSTANCE_BOUND;
        }
#endif
        if (jobj->flags & JOBJ_INSTANCE) {
            if (!(jobj->flags & JOBJ_HIDDEN)) {
                HSD_JObj* child;
                HSD_JObjSetupMatrix(jobj);
                if ((child = jobj->child) != NULL && HSD_JObjMtxIsDirty(child))
                {
                    HSD_JObjSetupMatrixSub(child);
                }

#if MELEE_STAGE_BUILDER_MOD
                if (grCustomMetaIsCloneVisualInstance(jobj)) {
                    PSMTXInverse(jobj->child->mtx, mtx);
                    PSMTXConcat(jobj->mtx, mtx, mtx);
                } else
#endif
                {
                    HSD_MtxInverseConcat(jobj->child->mtx, jobj->mtx, mtx);
                }
                cobj = HSD_CObjGetCurrent();
                HSD_ASSERT(82, cobj);
#if MELEE_STAGE_BUILDER_MOD
                PSMTXConcat((rendermode & GR_DISPLAY_CUSTOM_INSTANCE_CULL) && vmtx != NULL
                    ? vmtx : HSD_CObjGetViewingMtxPtrDirect(cobj), mtx, mtx);
#else
                PSMTXConcat(HSD_CObjGetViewingMtxPtrDirect(cobj), mtx, mtx);
#endif
                grDisplay_801C5B90(jobj->child, mtx, flags, rendermode);
            }
        } else {
            if (jobj->flags & (flags << 18)) {
                for (cur = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER];
                     cur != NULL; cur = cur->next)
                {
                    LbShadow* shadow = ftLib_GetShadow(cur);
                    ftLib_GetPos(cur, &fighter_pos);
                    if (Camera_80030B24() || stage_info.on_check_shadow_render(
                                                 &fighter_pos, -1, jobj))
                    {
                        shadow->x0_b4 = false;
                    } else {
                        shadow->x0_b4 = true;
                    }
                }
                lbShadow_8000EFEC();
                HSD_JObjDisp(jobj, vmtx, flags, rendermode);
            }
            if (jobj->flags & (flags << 28)) {
                for (jobj = jobj->child; jobj != NULL; jobj = jobj->next) {
                    grDisplay_801C5B90(jobj, vmtx, flags, rendermode);
                }
            }
        }
    }
}

#if MELEE_STAGE_BUILDER_MOD
/* The ordinary ground path has no per-node fighter shadow work. Keep its
 * stock traversal, with one additional per-instance tag before shared children
 * lose the identity of their parent. Tags survive queued transparent draws. */
static void grDisplayCustomShapeDispAll(HSD_JObj* jobj, Mtx view, u32 flags,
                                        u32 rendermode)
{
    HSD_JObj* child;
    Mtx instance_view;
    HSD_CObj* camera;
    if (jobj == NULL) return;
    if (!(rendermode & GR_DISPLAY_CUSTOM_INSTANCE_BOUND)) {
        rendermode = grCustomShapeRenderTag(jobj, view, rendermode);
    }
    if (grCustomMetaIsCloneVisualInstance(jobj)) {
        rendermode |= GR_DISPLAY_CUSTOM_INSTANCE_BOUND;
    }
    if (jobj->flags & JOBJ_INSTANCE) {
        if (!(jobj->flags & JOBJ_HIDDEN) && jobj->child != NULL) {
            HSD_JObjSetupMatrix(jobj);
            HSD_JObjSetupMatrix(jobj->child);
            PSMTXInverse(jobj->child->mtx, instance_view);
            PSMTXConcat(jobj->mtx, instance_view, instance_view);
            camera = HSD_CObjGetCurrent();
            PSMTXConcat(view != NULL ? view : HSD_CObjGetViewingMtxPtrDirect(camera), instance_view,
                        instance_view);
            grDisplayCustomShapeDispAll(jobj->child, instance_view, flags,
                                         rendermode);
        }
    } else {
        if (jobj->flags & (flags << 18))
            HSD_JObjDisp(jobj, view, flags, rendermode);
        if (jobj->flags & (flags << 28))
            for (child = jobj->child; child != NULL; child = child->next)
                grDisplayCustomShapeDispAll(child, view, flags, rendermode);
    }
}
#endif

void grDisplay_801C5DB0(HSD_GObj* gobj, intptr_t code)
{
    Ground* gp;
    HSD_GObj* camgobj;
    HSD_GObj* foggobj;
    HSD_Fog* fog;
    int i;
    HSD_GObj* fighter;
    u32 unused[14];
#if MELEE_STAGE_BUILDER_MOD
    u32 custom_rendermode;
#endif

    gp = GET_GROUND(gobj);
    if (gp->x11_flags.b012 == Camera_8003108C()) {
        if (gp->x18 != NULL) {
            if (((intptr_t) gp->x18 & ~0x7FFFFFFF) == 0) {
                OSReport("oioi... %08x\n", gp->x18);
            }
            if (HSD_GObj_804D7818->hsd_obj != gp->x18->hsd_obj) {
                HSD_CObj* cobj;
                if (gp->x10_flags.b3 == 0) {
                    return;
                }
                camgobj = Camera_80030A50();
                if (camgobj == NULL) {
                    return;
                }

                if ((cobj = GET_COBJ(camgobj)) == NULL) {
                    return;
                }

                if (HSD_CObjGetCurrent() != cobj) {
                    return;
                }
            }
        } else if (Ground_801C2C8C(HSD_GObj_804D7818->hsd_obj) != false) {
            return;
        }

        if (Camera_80030A78() == false && Camera_80030AC4() != false) {
            if (gp->x10_flags.b2 == 0) {
                HSD_FogSet(0);
            }
            HSD_StateInvalidate(-1);
#if MELEE_STAGE_BUILDER_MOD
            custom_rendermode = grDisplayCustomRenderMode();
#endif

            if (gp->x10_flags.b5 != 0) {
                HSD_JObj* jobj = GET_JOBJ(gobj);
#if MELEE_STAGE_BUILDER_MOD
                grDisplay_801C5B90(jobj, NULL, HSD_GObj_80390EB8(code),
                                   custom_rendermode);
#else
                grDisplay_801C5B90(jobj, NULL, HSD_GObj_80390EB8(code), 0);
#endif
            } else {
                for (fighter = HSD_GObjPLinkHead[HSD_GOBJ_PLINK_FIGHTER];
                     fighter != NULL; fighter = fighter->next)
                {
                    LbShadow* shadow = ftLib_GetShadow(fighter);
                    shadow->x0_b4 = 0;
                    lbShadow_8000EEE0(fighter);
                }
#if MELEE_STAGE_BUILDER_MOD
                if (custom_rendermode != 0) {
                    grDisplayCustomShapeDispAll(GET_JOBJ(gobj), NULL,
                                     HSD_GObj_80390EB8(code),
                                     custom_rendermode);
                } else
#endif
                {
                    HSD_GObj_JObjCallback(gobj, code);
                }
            }

            if (gp->x10_flags.b2 == 0 && Camera_80030A78() == false &&
                Ground_801C1E18() != 0)
            {
                foggobj = Ground_801C1E84();
                if (foggobj != NULL) {
                    if (foggobj->hsd_obj != NULL) {
                        HSD_FogSet(GET_FOG(foggobj));
                    }
                }
            }
        }
    }
}

void grDisplay_801C5F60(HSD_GObj* gobj, intptr_t code)
{
    HSD_CObj* cobj = GET_COBJ(gobj);
    if (HSD_CObjSetCurrent(cobj)) {
        gobj->gxlink_prios = 8;
        Camera_800310A0(0);
        HSD_GObj_80390ED0(gobj, 7);
        HSD_CObjEndCurrent();
    }
}
