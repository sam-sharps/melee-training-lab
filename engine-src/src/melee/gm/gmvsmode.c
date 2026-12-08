#include "gmvsmode.h"
#ifdef TARGET_PC
#include "pc/training_lab.h"
#endif

#include <stdlib.h>
#include <string.h>
#include <melee/lb/forward.h>

#include "forward.h"
#include "gm_1A3F.h"
#include "gm_unsplit.h"
#include "gmapproach.h"
#include "gmmovieend.h"
#include "gmresult.h"
#include "gmvsmelee.h"
#include "types.h"
#include <melee/if/if_2FD9.h>
#include <melee/lb/types.h>
#include <melee/mn/types.h>

#if MELEE_STAGE_BUILDER_MOD
#include "gm_1601.h"
#include "gm_1B03.h"
#include <melee/gr/grcustomtest.h>
#include <melee/gr/stage.h>
#include <melee/lb/lbdvd.h>
#include <melee/lb/lbaudio_ax.h>
#include <sysdolphin/baselib/controller.h>

u8 grCustomTestLaunchConfig[20] = { 'G', 'R', 'T', 'L', 1 };
static bool grCustomTestActive;
static bool grCustomTestPending;
static bool grCustomTestRestart;
static u8 grCustomTestCharacter;
static u8 grCustomTestCamera;
static u32 grCustomTestStageId;
static u16 grCustomTestStageIndex;

bool grCustomTestLaunchConsume(void)
{
    int i;
    u8* data = grCustomTestLaunchConfig;
    bool enabled = data[5] == 1;
    grCustomTestLaunchClear();
    data[5] = 0;
    if (!enabled || data[0] != 'G' || data[1] != 'R' ||
        data[2] != 'T' || data[3] != 'L' || data[4] != 1 ||
        data[6] >= CKind_Playable_Count ||
        data[7] > GR_CUSTOM_TEST_CAMERA_WHOLE_STAGE) return false;
    for (i = 14; i < 20; ++i) {
        if (data[i] != 0) return false;
    }
    grCustomTestStageId = ((u32) data[8] << 24) | ((u32) data[9] << 16) |
        ((u32) data[10] << 8) | data[11];
    grCustomTestStageIndex = ((u16) data[12] << 8) | data[13];
    if (grCustomTestStageId == 0 || grCustomTestStageIndex == 0xFFFF)
        return false;
    grCustomTestCharacter = data[6];
    grCustomTestCamera = data[7];
    grCustomTestActive = true;
    grCustomTestPending = true;
    grCustomTestRestart = false;
    return true;
}

bool grCustomTestLaunchIsActive(void) { return grCustomTestActive; }
bool grCustomTestLaunchIsPending(void) { return grCustomTestPending; }
u32 grCustomTestLaunchStageId(void) { return grCustomTestStageId; }
u16 grCustomTestLaunchStageIndex(void) { return grCustomTestStageIndex; }
u8 grCustomTestLaunchGetCameraMode(void) { return grCustomTestCamera; }
void grCustomTestLaunchSetCameraMode(u8 mode)
{
    if (mode <= GR_CUSTOM_TEST_CAMERA_WHOLE_STAGE) grCustomTestCamera = mode;
}
bool grCustomTestLaunchIgnoresSavedEdits(void) { return grCustomTestActive; }
bool grCustomTestLaunchCanWriteStage(void) { return !grCustomTestActive; }
void grCustomTestLaunchSelected(void) { grCustomTestPending = false; }
void grCustomTestLaunchClear(void)
{
    grCustomTestActive = grCustomTestPending = grCustomTestRestart = false;
    grCustomTestStageId = 0;
    grCustomTestStageIndex = 0xFFFF;
    grCustomTestCamera = GR_CUSTOM_TEST_CAMERA_NORMAL;
}

bool grCustomTestLaunchBeginVs(void)
{
    VsModeData* vs;
    struct GameCache* cache;
    int i;
    u8 stocks;
    if (!grCustomTestActive || !grCustomTestPending) return false;
    vs = gmVsMelee_GetVsData();
    stocks = grCustomStageTournamentStockCount;
    if (!stocks) stocks = 4;
    gm_SetupAllPlayerDefaults(vs->start.players);
    for (i = 0; i < Gm_Player_NumMax; ++i) {
        vs->start.players[i].slot_type = Gm_PKind_NA;
        vs->start.players[i].ckind = ChKind_None;
    }
    gm_SetupHumanPlayer(&vs->start.players[0], grCustomTestCharacter, 0, stocks, 0);
    vs->start.rules.is_teams = false;
    /* Mirror the native CSS preload contract, including absent slots. SSS and
     * VS retain their ordinary preload/scene teardown and audio transitions. */
    lbDvd_SetupVsPreloadCache();
    cache = &lbDvd_GetPreloadCacheScene()->game_cache;
    for (i = 0; i < 8; ++i) {
        cache->entries[i].char_id = i == 0 ? grCustomTestCharacter : ChKind_None;
        cache->entries[i].color = 0;
    }
    lbDvd_80018254();
    lbAudioAx_80026F2C(20);
    lbAudioAx_8002702C(4, lbAudioAx_80026E84(grCustomTestCharacter));
    lbAudioAx_80027168();
    return true;
}

bool grCustomTestLaunchRestartInput(u32 held, u32 trigger)
{
    const u32 restart = HSD_PAD_L | HSD_PAD_R | HSD_PAD_START;
    if (!grCustomTestActive || grCustomTestPending || (held & HSD_PAD_A) ||
        (held & restart) != restart || !(trigger & HSD_PAD_START)) return false;
    grCustomTestRestart = true;
    return true;
}
#endif

/* 1B13B8 */ static void onEnterDebugVs(GameModeState*);
/* 1B14A0 */ static void onEnterCss(GameModeState*);
/* 1B14DC */ static void onExitCss(GameModeState*);
/* 1B1514 */ static void onEnterSss(GameModeState*);
/* 1B154C */ static void onExitSss(GameModeState*);
/* 1B1588 */ static void onEnterVs(GameModeState*);
/* 1B15C8 */ static void onExitVs(GameModeState*);
/* 1B1648 */ static void onEnterSuddenDeath(GameModeState*);
/* 1B1688 */ static void onExitSuddenDeath(GameModeState*);
/* 1B16A8 */ static void onEnterResults(GameModeState*);
/* 1B16C8 */ static void onExitResults(GameModeState*);

GameModeState gm_Mode_Vs_States[] = {
    {
        gmVsMode_State_Css,
        lbDvdPreload_3,
        0,
        onEnterCss,
        onExitCss,
        {
            GS_CSS,
            &gmVsMelee_CssData,
            &gmVsMelee_CssData,
        },
    },
    {
        gmVsMode_State_Sss,
        lbDvdPreload_3,
        0,
        onEnterSss,
        onExitSss,
        {
            GS_SSS,
            &gmVsMelee_SssData,
            &gmVsMelee_SssData,
        },
    },
    {
        gmVsMode_State_Vs,
        lbDvdPreload_3,
        0,
        onEnterVs,
        onExitVs,
        {
            GS_VS,
            &gmVsMelee_StartData,
            &gmVsMelee_VsExitInfo,
        },
    },
    {
        gmVsMode_State_SuddenDeath,
        lbDvdPreload_3,
        0,
        onEnterSuddenDeath,
        onExitSuddenDeath,
        {
            GS_SUDDEN_DEATH,
            &gmVsMelee_StartData,
            &gmVsMelee_SuddenDeathExitInfo,
        },
    },
    {
        gmVsMode_State_Results,
        lbDvdPreload_3,
        0,
        onEnterResults,
        onExitResults,
        {
            GS_RESULTS,
            &gmVsMelee_ResultsEnterData,
            NULL,
        },
    },
    {
        gmVsMode_State_Approach,
        lbDvdPreload_2,
        0,
        gm_ModeState_Approach_OnEnter,
        NULL,
        {
            GS_APPROACH,
            &gmVsMelee_ApproachData,
            &gmVsMelee_ApproachData,
        },
    },
    {
        gmVsMode_State_ApproachVs,
        lbDvdPreload_2,
        0,
        gm_ModeState_ApproachVs_OnEnter,
        gm_ModeState_ApproachVs_OnExit,
        {
            GS_VS,
            &gmVsMelee_StartData,
            &gmVsMelee_VsExitInfo,
        },
    },
    {
        gmVsMode_State_Prize,
        lbDvdPreload_2,
        0,
        gm_ModeState_Prize_OnEnter,
        gm_ModeState_Prize_OnExit,
        {
            GS_PRIZE_INTERFACE,
            &if_Scene_Prize_EnterData,
            NULL,
        },
    },
    { GM_GAMEMODESTATE_TERMINATE },
};

enum state_debug {
    state_debug_vs = 1,
    state_debug_results = 3,
};

GameModeState gm_Mode_DebugVs_States[] = {
    {
        state_debug_vs,
        lbDvdPreload_2,
        0,
        onEnterDebugVs,
        NULL,
        {
            GS_VS,
            &gmVsMelee_StartData,
            &gmVsMelee_VsExitInfo,
        },
    },
    {
        state_debug_results,
        lbDvdPreload_2,
        0,
        onEnterResults,
        NULL,
        {
            GS_RESULTS,
            &gmVsMelee_ResultsEnterData,
            NULL,
        },
    },
    { GM_GAMEMODESTATE_TERMINATE },
};

void onEnterDebugVs(GameModeState* state)
{
    StartMeleeData* start = gm_GetGameModeStateEnterData(state);
    ssize_t i;

    gm_SetupRulesDefaults(&start->rules);
    start->rules.stkind = St_Kind_Last;
    start->rules.item_freq = -1;
    start->rules.sd_penalty = -1;
    start->rules.match_kind = MatchKind_Time;

    for (i = 0; i < Gm_Player_NumMax; i++) {
        gm_SetupPlayerDefaults(&start->players[i]);
        start->players[i].stocks = 0;
        start->players[i].cpu_kind = 4;
    }

    start->players[0].ckind = CKind_Link;
    start->players[1].ckind = CKind_Mario;
    start->players[2].ckind = CKind_Link;
    start->players[3].ckind = CKind_Link;

    start->players[0].slot_type = Gm_PKind_Human;
    start->players[1].slot_type = Gm_PKind_Human;
    start->players[2].slot_type = Gm_PKind_NA;
    start->players[3].slot_type = Gm_PKind_NA;
#ifdef TARGET_PC
    /* MELEE_DEBUG_VS_STAGE=<StKind>: the debug match on one stage instead of
     * the last-used one, so the harness can reach a stage's mid-match loads
     * (3 is Pokemon Stadium, whose transformations load from disc). */
    if (getenv("MELEE_DEBUG_VS_STAGE") != NULL) {
        int st = atoi(getenv("MELEE_DEBUG_VS_STAGE"));
        if (st > St_Kind_Test && st <= St_Kind_Last) {
            start->rules.stkind = (StKind) st;
        }
    }
    if (getenv("MELEE_DEBUG_VS") != NULL && strcmp(getenv("MELEE_DEBUG_VS"), "cpu") == 0) {
        start->players[1].slot_type = Gm_PKind_Cpu;
    } else if (getenv("MELEE_DEBUG_VS") != NULL && strcmp(getenv("MELEE_DEBUG_VS"), "cpu4") == 0) {
        /* Four CPUs fighting each other: the worst-case scene for a
         * frame-time gate, with no input needed to keep it busy. */
        static const CharacterKind kinds[4] = {
            CKind_Link, CKind_Mario, CKind_Fox, CKind_Donkey,
        };
        const char* base_env = getenv("MELEE_DEBUG_VS_FIGHTER_BASE");
        char* end;
        long base = base_env ? strtol(base_env, &end, 10) : -1;
        bool selected = base_env && end != base_env && *end == '\0' &&
                        base >= 0 && base < CKind_Playable_Count;
        for (i = 0; i < 4; i++) {
            start->players[i].ckind = selected ?
                (CharacterKind) ((base + i) % CKind_Playable_Count) : kinds[i];
            start->players[i].slot_type = Gm_PKind_Cpu;
        }
    }
    /* MELEE_DEBUG_VS_STOCKS=<n>: a stock match instead of an untimed time
     * one, so a run can end on GAME! with stocks the replay (src/pc/slp.c)
     * must carry. */
    if (getenv("MELEE_DEBUG_VS_STOCKS") != NULL) {
        int stocks = atoi(getenv("MELEE_DEBUG_VS_STOCKS"));
        if (stocks > 0 && stocks < 100) {
            start->rules.match_kind = MatchKind_Stock;
            start->rules.is_stock = true;
            for (i = 0; i < Gm_Player_NumMax; i++) {
                start->players[i].stocks = stocks;
            }
        }
    }
#endif

#ifdef TARGET_PC
    pc_lab_setup(start);
#endif
    start->players[0].rumble_enabled = false;
    start->players[1].rumble_enabled = false;
    start->players[2].rumble_enabled = false;
    start->players[3].rumble_enabled = false;

    gm_LoadAnnouncer();
}

void onEnterCss(GameModeState* state)
{
    gmVsMelee_EnterCss(state, gmVsMelee_GetVsData(), VS_MELEE);
}

void onExitCss(GameModeState* state)
{
    gmVsMelee_ExitCss(state, gmVsMelee_GetVsData());
}

void onEnterSss(GameModeState* state)
{
    gmVsMelee_EnterSss(state, gmVsMelee_GetVsData());
}

void onExitSss(GameModeState* state)
{
    gmVsMelee_ExitSss(state, gmVsMelee_GetVsData(), gmVsMode_State_Css);
}

void onEnterVs(GameModeState* state)
{
#if MELEE_STAGE_BUILDER_MOD
    if (grCustomTestLaunchIsActive()) grCustomTestLaunchSelected();
#endif
    gmVsMelee_EnterVs(state, gmVsMelee_GetVsData(), NULL, NULL);
}

void onExitVs(GameModeState* state)
{
    MatchExitInfo* mei;
    ssize_t i;

#if MELEE_STAGE_BUILDER_MOD
    if (grCustomTestActive && grCustomTestRestart) {
        grCustomTestRestart = false;
        grCustomTestPending = true;
        grCustomTestLaunchBeginVs();
        gm_SetNextGameModeStateId(gmVsMode_State_Sss);
        return;
    }
    if (grCustomTestActive) grCustomTestLaunchClear();
#endif

    gmVsMelee_ExitVs(state, gmVsMode_State_Results,
                     gmVsMode_State_SuddenDeath);
    mei = gm_GetGameModeStateExitData(state);
    for (i = 0; i < GM_MAX_PLAYERS; i++) {
        if (mei->match_end.player_standings[i].pkind != Gm_PKind_NA) {
            gm_80162A98(mei->match_end.player_standings[i].x20);
            gm_RecordSelfDestructs(
                mei->match_end.player_standings[i].self_destructs);
            gm_80162A4C(mei->match_end.player_standings[i].x44);
        }
    }
}

void onEnterSuddenDeath(GameModeState* state)
{
    gmVsMelee_EnterSuddenDeath(state, gmVsMelee_GetVsData(), NULL, NULL);
}

void onExitSuddenDeath(GameModeState* state)
{
    gmVsMelee_ExitSuddenDeath(state);
}

void onEnterResults(GameModeState* state)
{
    gmVsMelee_EnterResults(state);
}

void onExitResults(GameModeState* state)
{
    gmVsMelee_ExitResults(state, gmVsMelee_GetVsData(), gmVsMode_State_Css);
    if (!gm_WasMatchCanceled(gmVsMelee_ResultsEnterData.match_end.outcome)) {
        gm_801623A4(&gmVsMelee_ResultsEnterData.match_end);
    }
}
