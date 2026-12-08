/* Exercise the shipping SSS tick with synchronized controller inputs.
 * Rendering, audio, transport and scene transitions are boundary stubs. */
#define __assert libc_assert
#include <assert.h>
#undef __assert
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "../src/melee/mn/mnstagesel.c"

static bool fixture_active, fixture_shared;
static int fixture_local, exits, polls, rolls, resolved_logs;
HSD_PadStatus HSD_PadCopyStatus[4];
bool pc_net_active(void) { return fixture_active; }
bool pc_net_shared_menus(void) { return fixture_active && fixture_shared; }
bool pc_rank_session_active(void) { return false; }
int pc_net_local_player(void) { return fixture_local; }
uint32_t pc_net_seed(void) { return 7; }
int pc_net_peer_status(void) { return 0; }
int pc_net_recv_reliable(uint8_t* type, void* out, int cap) {
    (void)type; (void)out; (void)cap; polls++; return -1;
}
void pc_log_line(const char* fmt, ...) {
    if (strstr(fmt, "sss: resolved cell")) resolved_logs++;
}
bool gm_80164330(s32 stage) { (void)stage; return true; }
s32 HSD_Randi(s32 max) { assert(max == NUM_STAGES); rolls++; return 7; }
bool mn_8022F218(void) { return false; }
void mn_8022F268(void) {}
void lb_800145F4(void) {}
void HSD_GObjFree(HSD_GObj* gobj) { (void)gobj; }
void gm_ChangeGameModeAfterCurrentScene(int mode) { (void)mode; }
void gm_801A4B60(void) { exits++; }
void lbAudioAx_80024030(int sound) { (void)sound; }

static SSSData data;
static void reset(bool shared) {
    memset(&data, 0, sizeof data);
    memset(HSD_PadCopyStatus, 0, sizeof HSD_PadCopyStatus);
    data.force_stage_id = -1;
    data.no_lras = 1;
    sss_data = &data;
    rank_text = NULL;
    mnStageSel_804D50A0 = -1;
    mnStageSel_804D6CA4 = 0;
    mnStageSel_804D6CAF = 2;
    mnStageSel_804D6CAE = 24; /* Battlefield */
    net_local_pick = net_remote_pick = -1;
    fixture_active = true;
    fixture_shared = shared;
    exits = polls = rolls = resolved_logs = 0;
    for (int i = 0; i < NUM_STAGES; i++) mnStageSel_803F06D0[i].x4 = 0;
}

int main(void) {
    for (fixture_local = 0; fixture_local < 2; fixture_local++) {
        reset(true);
        assert(!netStageSel_Active());
        mnStageSel_Scene_OnFrame();
        assert(exits == 1 && polls == 0 && rolls == 0 && resolved_logs == 1);
        assert(data.vs.start.rules.stkind == 31);

        reset(true);
        mnStageSel_804D6CAE = 30;
        mnStageSel_Scene_OnFrame();
        assert(exits == 1 && polls == 0 && rolls == 1 && resolved_logs == 1);
        assert(data.vs.start.rules.stkind == mnStageSel_803F06D0[7].stkind);

        reset(true);
        mnStageSel_804D6CAF = 0;
        HSD_PadCopyStatus[fixture_local].trigger = 0x100;
        HSD_PadCopyStatus[fixture_local].stickX = 60;
        mnStageSel_Scene_OnFrame();
        assert(mnStageSel_804D6CA0 == 0x100 && mnStageSel_804D6CAC == 30);
        assert(exits == 0 && polls == 0);
    }
    reset(false);
    assert(netStageSel_Active());
    mnStageSel_Scene_OnFrame();
    assert(exits == 0 && polls == 1); /* existing lobby still waits for both picks */
    fixture_active = false;
    assert(!netStageSel_Active());
    puts("PASS: direct shared SSS accepts either pad, resolves without votes, and uses retail RNG; lobby still votes");
    return 0;
}
