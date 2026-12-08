#include "graknative.h"
#include "grexternal.h"
#include "stage.h"
#include "grakstate.h"
#include "grcustommeta.h"
#include <melee/mp/mplib.h>
#include <melee/mp/types.h>
#include "ground.h"
#include <melee/it/it_3F2F.h>
#include <sysdolphin/baselib/archive.h>
#include <stdint.h>
#include <melee/gm/types.h>
#include <melee/gm/gm_1601.h>
#include <melee/lb/lbtime.h>
#include <sysdolphin/baselib/controller.h>
#include <pc/net.h>
#include <pc/stage_calendar.h>

void grExternalStageNativeDate(datetime* date)
{
    uint32_t seconds;
    if(pc_net_stage_time(&seconds)) {
        PcStageDate d=pc_stage_date_decode(seconds);
        date->year=d.year;date->month=d.month;date->day=d.day;
        date->hour=d.hour;date->minute=d.minute;date->second=d.second;
    } else gm_801692E8(lbTime_GetTimeInSeconds(),date);
}
u32 grExternalStageNativeHeldButtons(void)
{
    /* This is the pad state consumed by the current simulation tick. The
     * network input queue has already installed both players' agreed pads. */
    return HSD_PadMasterStatus[0].button;
}


typedef struct DISC_STRUCT {
    DISC_PTR(u8) code;
    DISC_PTR(void) relocations;
    s32 relocation_count;
    DISC_PTR(void) exports;
    s32 export_count;
    s32 code_size;
    s32 debug_count;
    DISC_PTR(void) debug_symbols;
} AkModule;
DISC_ASSERT_SIZE(AkModule,32);
typedef struct {
    u32 size;
    uint64_t fingerprint;
} AkCodeIdentity;
/* Identity checks bind each native translation to the immutable program that
 * it translates. The launcher additionally authenticates the complete asset
 * disc with its SHA1. Never execute any code bytes from the archive. */
static const AkCodeIdentity stage_code[10] = {
    {0,0},
    {1020,UINT64_C(0x420dc52077ca9d54)},
    {21552,UINT64_C(0xc00b2b1f2f408716)},
    {380,UINT64_C(0x898db8f765c5bc80)},
    {488,UINT64_C(0x89404eea9987ec60)},
    {8040,UINT64_C(0x620aa9d15a43c713)},
    {4536,UINT64_C(0x206e6dd7d49bfc4e)},
    {1316,UINT64_C(0x871ff17bcc6fa80b)},
    {34844,UINT64_C(0xb22ba9598bdda311)},
    {7152,UINT64_C(0xaafdd3b68e41691c)},
};
static const AkCodeIdentity item_code[10] = {
    {0,0}, {3308,UINT64_C(0x797439055d30d56a)}, {0,0},
    {508,UINT64_C(0xa73598cafd16c18d)}, {0,0}, {0,0},
    {956,UINT64_C(0x27f148a7aa1c4a21)}, {0,0}, {0,0}, {0,0},
};
static bool ak_range(HSD_Archive* archive,const void* ptr,size_t size)
{
    uintptr_t base=(uintptr_t)archive->data, address=(uintptr_t)ptr;
    return ptr && address>=base && size<=archive->header.data_size &&
           address-base<=archive->header.data_size-size;
}
static bool ak_verify(HSD_Archive* archive,AkModule* module,
                      const AkCodeIdentity* expected)
{
    const u8* code;
    uint64_t fingerprint=UINT64_C(0xcbf29ce484222325);
    u32 i;
    if(!ak_range(archive,module,sizeof(*module)) ||
       module->code_size!=expected->size) return false;
    code=DP(u8,module->code);
    if(!ak_range(archive,code,expected->size)) return false;
    for(i=0;i<expected->size;i++)
        fingerprint=(fingerprint^code[i])*UINT64_C(0x100000001b3);
    return fingerprint==expected->fingerprint;
}
bool grAkNativeKindSupported(u8 kind)
{
    return kind==GR_EXTERNAL_STAGE_AKANEIA_GAMECUBE ||
           kind==GR_EXTERNAL_STAGE_AKANEIA_DELFINO_PLAZA ||
           kind==GR_EXTERNAL_STAGE_AKANEIA_VILLAGE ||
           kind==GR_EXTERNAL_STAGE_AKANEIA_SECTOR_Z ||
           kind==GR_EXTERNAL_STAGE_AKANEIA_FICHINA ||
           kind==GR_EXTERNAL_STAGE_AKANEIA_HYRULE64 ||
           kind==GR_EXTERNAL_STAGE_AKANEIA_METAL_CAVERN ||
           kind==GR_EXTERNAL_STAGE_AKANEIA_PEACHS_CASTLE64 ||
           kind==GR_EXTERNAL_STAGE_AKANEIA_PLANET_ZEBES64;
}
s32 grAkNativeMapCallbackCount(u8 kind)
{
    /* Exact table lengths from the nine source modules. */
    static const u8 counts[10]={0,3,13,3,3,17,4,4,12,11};
    return kind<10 ? counts[kind] : 0;
}
bool grAkNativeConfigure(u8 kind,HSD_Archive* archive,
                         const StageData* host,StageData* out)
{
    StageData* result=NULL;
    const ItemLogicTable* item=NULL;
    DiscU32* item_functions;
    if(!archive || !host || !out || !grAkNativeKindSupported(kind)) return false;
    if(!ak_verify(archive,HSD_ArchiveGetPublicAddress(archive,"grFunction"),
                  &stage_code[kind])) return false;
    if(item_code[kind].size) {
        item_functions=HSD_ArchiveGetPublicAddress(archive,"itFunction");
        if(!ak_range(archive,item_functions,8) || item_functions[0].v!=1 ||
           !ak_verify(archive,DP(AkModule,item_functions[1].v),&item_code[kind]))
            return false;
    }
    switch(kind) {
    case GR_EXTERNAL_STAGE_AKANEIA_GAMECUBE:
        result=grAkGamecubeConfigure(host); break;
    case GR_EXTERNAL_STAGE_AKANEIA_DELFINO_PLAZA:
        result=grAkDelfinoConfigure(host); break;
    case GR_EXTERNAL_STAGE_AKANEIA_VILLAGE:
        result=grAkVillageConfigure(host); break;
    case GR_EXTERNAL_STAGE_AKANEIA_SECTOR_Z:
        result=grAkSectorConfigure(host); item=grAkSectorItemLogic(); break;
    case GR_EXTERNAL_STAGE_AKANEIA_FICHINA:
        result=grAkFichinaConfigure(host); break;
    case GR_EXTERNAL_STAGE_AKANEIA_HYRULE64:
        result=grAkHyruleConfigure(host); item=grAkHyruleItemLogic(); break;
    case GR_EXTERNAL_STAGE_AKANEIA_METAL_CAVERN:
        result=grAkMetalConfigure(host); break;
    case GR_EXTERNAL_STAGE_AKANEIA_PEACHS_CASTLE64:
        result=grAkPeachConfigure(host); item=grAkPeachItemLogic(); break;
    case GR_EXTERNAL_STAGE_AKANEIA_PLANET_ZEBES64:
        result=grAkZebesConfigure(host); break;
    }
    if(!result) return false;
    *out=*result;
    if(item) {
        /* Prepare saved/restored the retail slot before this installation. */
        it_803F4D20[It_Kind_Heiho-It_Kind_Old_Kuri]=*item;
        if(stage_info.itemdata && stage_info.itemdata[0].v) {
            struct GroundItemData* data=DP(struct GroundItemData,stage_info.itemdata[0].v);
            if(data->unk0==5000) data->unk0=It_Kind_Heiho;
        }
    }
    return true;
}

/* Hash actual collision coordinates and hazard state, not native object
 * addresses. This catches stage divergence before it reaches a fighter. */
u32 grExternalStageNativeStateHash(void)
{
    u32 h=2166136261U;
    if(!grExternalStageGetActiveRuntimeData())return grAkHashWord(h,0);
    h=grAkHashWord(h,grExternalStageRuntimeKind);
    MapCollData* data=stage_info.coll_data;
    CollVtx* vertices=mpGetGroundCollVtx();
    CollLine* lines=mpGetGroundCollLine();
    CollJoint* joints=mpGetGroundCollJoint();
    if(!data || data->vert_count<0 || data->vert_count>GR_CUSTOM_META_MAX_COLLISION_VERTICES ||
       data->line_count<0 || data->line_count>GR_CUSTOM_META_MAX_COLLISION_LINES ||
       data->joint_count<0 || data->joint_count>256)
        return grAkHashWord(h,0xffffffffU);
    h=grAkHashWord(h,data->vert_count);h=grAkHashWord(h,data->line_count);h=grAkHashWord(h,data->joint_count);
    if(vertices)for(int i=0;i<data->vert_count;i++){
        h=grAkHashFloat(h,vertices[i].base_pos.x);h=grAkHashFloat(h,vertices[i].base_pos.y);
        h=grAkHashFloat(h,vertices[i].pos.x);h=grAkHashFloat(h,vertices[i].pos.y);
        h=grAkHashFloat(h,vertices[i].prev_pos.x);h=grAkHashFloat(h,vertices[i].prev_pos.y);
    }
    if(lines)for(int i=0;i<data->line_count;i++)h=grAkHashWord(h,lines[i].flags);
    if(joints)for(int i=0;i<data->joint_count;i++){
        h=grAkHashWord(h,joints[i].flags);h=grAkHashWord(h,joints[i].xE);
        h=grAkHashFloat(h,joints[i].bounding_min.x);h=grAkHashFloat(h,joints[i].bounding_min.y);
        h=grAkHashFloat(h,joints[i].bounding_max.x);h=grAkHashFloat(h,joints[i].bounding_max.y);
    }
    switch(grExternalStageRuntimeKind){
    case GR_EXTERNAL_STAGE_AKANEIA_HYRULE64:return grAkHyruleStateHash(h);
    case GR_EXTERNAL_STAGE_AKANEIA_VILLAGE:return grAkVillageStateHash(h);
    case GR_EXTERNAL_STAGE_AKANEIA_PEACHS_CASTLE64:return grAkPeachStateHash(h);
    case GR_EXTERNAL_STAGE_AKANEIA_DELFINO_PLAZA:return grAkDelfinoStateHash(h);
    case GR_EXTERNAL_STAGE_AKANEIA_PLANET_ZEBES64:return grAkZebesStateHash(h);
    case GR_EXTERNAL_STAGE_AKANEIA_SECTOR_Z:return grAkSectorStateHash(h);
    case GR_EXTERNAL_STAGE_AKANEIA_FICHINA:return grAkFichinaStateHash(h);
    case GR_EXTERNAL_STAGE_AKANEIA_GAMECUBE:return grAkGamecubeStateHash(h);
    default:return h;
    }
}
