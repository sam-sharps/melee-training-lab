#!/usr/bin/env python3
"""Exercise the shipping exit gate/rollback loop with delayed changed input.

Only the game's simulation and memory copy are represented by a tiny state
model. net.c, input-ring correction detection, rollback dispatch and the
gmscene.c exit gate are production code. Two temporary mutations demonstrate
that the checks catch the old early barrier and a speculative exit published
before input confirmation. No game process or production edit is involved.
"""
from pathlib import Path
import subprocess
import tempfile

from net_test_support import sdl_includes

ROOT = Path(__file__).resolve().parents[1]
scene = (ROOT / "src/melee/gm/gmscene.c").read_text()
gate_start = scene.index("static bool scene_end_gate(")
gate = scene[gate_start:scene.index("\n#endif", gate_start)]
dispatch_start = scene.index("            void (*frame_fn)(void)")
dispatch = scene[dispatch_start:scene.index("\n#else", dispatch_start)]

SOURCE = r'''
static void fixture_save(int frame);
static void fixture_restore(int frame);
static int scene_sends;
#define main resume_harness_main
#include "HARNESS"
#undef main

static int s_scene_end_held;
static struct gm_80479D58_t scene_state;
static int game_value, sim_count, callbacks, exit_on_neutral;
static struct {
    struct gm_80479D58_t state;
    int held, value;
} saved[SNAPS];
static void fixture_save(int frame) {
    saved[frame % SNAPS].state = scene_state;
    saved[frame % SNAPS].held = s_scene_end_held;
    saved[frame % SNAPS].value = game_value;
}
static void fixture_restore(int frame) {
    scene_state = saved[frame % SNAPS].state;
    s_scene_end_held = saved[frame % SNAPS].held;
    game_value = saved[frame % SNAPS].value;
}
GATE
static void on_frame(void) {
    callbacks++;
    if (!exit_on_neutral || HSD_PadMasterStatus[1].button == 0)
        scene_state.unk_C = 1;
}
static bool gm_RunSimTick(void (*frame_fn)(void), struct gm_80479D58_t* st) {
    PadLibData* p = &HSD_PadLibData;
    PADStatus* head = &p->queue->stat[p->qread * 4];
    for (int i = 0; i < 4; i++) HSD_PadMasterStatus[i].button = head[i].button;
    game_value += head[1].button;
    p->qread = (p->qread + 1) % p->qnum;
    p->qcount--;
    sim_count++;
    if (frame_fn) frame_fn();
    return st->unk_C != 0;
}
static void shipping_dispatch(void) {
    struct gm_80479D58_t* temp_r25 = &scene_state;
    for (int i = 0; i < 1; i++) {
DISPATCH
    }
}
static void prepare(void) {
    fight_setup();
    memset(&scene_state, 0, sizeof scene_state);
    s_scene_end_held = game_value = sim_count = callbacks = scene_sends = 0;
    exit_on_neutral = 0;
    net.advance_left = 0;
    net.rb_barrier = 120;
    gmVsMelee_StartData.rules.game_speed = 1.0F;
    s_remote_have = s_remote_newest = 199;
}
static int deliver_until;
static void changed_input(void) {
    Packet p = {0};
    p.first = s_remote_have + 1;
    p.newest = deliver_until;
    p.count = deliver_until - p.first + 1;
    p.ck_frame = -1;
    assert(p.count > 0 && p.count <= REDUNDANCY);
    for (int i = 0; i < p.count; i++) p.pads[i].button = 0x100;
    on_inputs(&p, false);
    peer_heard();
    s_step = NULL;
}
static void peer_exit(int frame) {
    SceneMsg peer = {htonl(s_scene_seq), htonl(frame)};
    net_scene_rel(&peer, sizeof peer);
}
static void prior_prediction(void) {
    prepare();
    /* A live prediction already exists when both exit announcements arrive.
     * The previous implementation immediately put this snapshot behind the
     * future teardown barrier, as in the native match-end failure. */
    s_remote_have = s_remote_newest = 197;
    assert(snapshot_take(snap_slot(198), 198));
    assert(snapshot_take(snap_slot(199), 199));
    HSD_PadLibData.qcount = 0;
    peer_exit(200);
    assert(pc_net_scene_hold());
    deliver_until = 199;
    s_step = changed_input;
    bool replay = pc_net_after_tick(true);
    if (OLD_BARRIER) {
        assert(!replay && s_rb_lost == 1);
        assert(logged("behind the barrier"));
        printf("known-positive: early barrier loses the pending correction\n");
    } else {
        assert(replay && net.resim && s_restored == 198 && s_rb_lost == 0);
        do { gm_RunSimTick(NULL, &scene_state); } while (pc_net_after_tick(true));
        assert(sim_count == 2 && game_value == 0x200 && !net.resim);
        assert(net.rb_barrier == 120 && s_scene_draining);
        /* The held scene now waits for real input, without a new snapshot. */
        HSD_PadLibData.qcount = 1;
        deliver_until = 200;
        s_step = changed_input;
        fresh_tick(pad_head(), true);
        assert(s_remote_have == 200 && snap_slot(200)->frame != 200);
        gm_RunSimTick(NULL, &scene_state);
        assert(!pc_net_after_tick(true));
        assert(s_rb_lost == 0 && game_value == 0x300);
        /* Even an incorrectly ordered caller cannot release unconfirmed,
         * pending-correction, or re-simulation state into asset teardown. */
        net.frame = 220;
        assert(pc_net_scene_hold() && s_scene_seq == 0);
        s_remote_have = 219;
        s_rb_frame = 218;
        assert(pc_net_scene_hold());
        s_rb_frame = -1;
        net.resim = true;
        assert(pc_net_scene_hold());
        net.resim = false;
        assert(!pc_net_scene_hold() && s_scene_seq == 1);
        assert(net.rb_barrier == 219 && !s_scene_draining);
        printf("regression: late correction survives hand-off; held ticks are confirmed; teardown drains\n");
    }
    pc_net_disconnect();
}
static void speculative_exit(void) {
    prepare();
    exit_on_neutral = 1;
    deliver_until = 200;
    s_step = changed_input; /* delivered only when confirmation waits */
    shipping_dispatch();
    if (NO_CONFIRM) {
        assert(scene_sends == 1 && s_scene_end_held == 1 && sim_count == 1);
        printf("known-positive: unconfirmed predicted exit is wrongly announced\n");
    } else {
        assert(s_remote_have == 200 && s_restored == 200 && s_rb_lost == 0);
        assert(sim_count == 2 && callbacks == 2 && game_value == 0x100);
        assert(scene_state.unk_C == 0 && s_scene_end_held == 0);
        assert(scene_sends == 0 && s_scene_exit_local == -1 && !s_scene_draining);
        /* If the exit survives the correction, announce it once and retain
         * the agreed boundary. This is the ordinary natural timer case. */
        HSD_PadLibData.qcount = 1;
        exit_on_neutral = 0;
        deliver_until = 201;
        s_step = changed_input;
        peer_exit(202);
        shipping_dispatch();
        assert(scene_sends == 1 && s_scene_end_held == 1 && s_scene_exit_local == 202);
        assert(s_scene_exit_at == 222 && s_remote_have == 201 && s_rb_lost == 0);
        printf("regression: speculative exit rolls away before publication; confirmed exit publishes once\n");
    }
    pc_net_disconnect();
}
int main(void) {
    if (!NO_CONFIRM) prior_prediction();
    if (!OLD_BARRIER) speculative_exit();
    return 0;
}
'''.replace("GATE", gate).replace("DISPATCH", dispatch)

harness = (ROOT / "tools/test_net_resume.c").read_text()
reliable = "    assert(type == REL_RESUME);"
assert harness.count(reliable) == 1
harness = harness.replace(reliable,
    "    if (type == REL_SCENE) { scene_sends++; return true; }\n" + reliable)
take = "    s->frame = frame;\n    return true;"
assert harness.count(take) == 1
harness = harness.replace(take, "    fixture_save(frame);\n" + take)
restore = "    s_restored = s->frame;"
assert harness.count(restore) == 1
harness = harness.replace(restore, restore + "\n    fixture_restore(s->frame);")
net = (ROOT / "src/pc/net.c").read_text()
barrier_marker = '        pc_log_line("net: scene %u ends at frame'
confirm_marker = 'if (scene_ending && !wait_input(net.frame - 1, "scene exit confirmation"))'
assert net.count(barrier_marker) == net.count(confirm_marker) == 1
includes = [ROOT / "extern/aurora/include", ROOT / "src", ROOT / "src/sdk_include",
            ROOT / "extern/monocypher", *sdl_includes(ROOT)]
with tempfile.TemporaryDirectory(prefix="net_scene_drain_") as temporary:
    work = Path(temporary)
    for variant in ("fixed", "early-barrier", "unconfirmed-exit"):
        net_copy = work / f"net_{variant}.c"
        altered = net
        if variant == "early-barrier":
            altered = altered.replace(barrier_marker,
                "        barrier_raise(s_scene_exit_at);\n" + barrier_marker)
        elif variant == "unconfirmed-exit":
            altered = altered.replace(confirm_marker, "if (false)")
        net_copy.write_text(altered)
        harness_copy = work / f"harness_{variant}.c"
        harness_copy.write_text(harness.replace('"../src/pc/net.c"', f'"{net_copy}"')
            .replace('"../src/pc/net_wire.c"', f'"{ROOT / "src/pc/net_wire.c"}"')
            .replace('"../src/sysdolphin/baselib/rumble.c"',
                     f'"{ROOT / "src/sysdolphin/baselib/rumble.c"}"'))
        c = work / f"scene_drain_{variant}.c"
        binary = work / f"scene_drain_{variant}"
        c.write_text(SOURCE.replace("HARNESS", str(harness_copy)))
        subprocess.run(["cc", "-std=gnu11", "-DTARGET_PC=1", "-DMELEE_PC=1", "-DAURORA",
            f"-DOLD_BARRIER={int(variant == 'early-barrier')}",
            f"-DNO_CONFIRM={int(variant == 'unconfirmed-exit')}", f"-I{ROOT / 'src/pc'}",
            *[f"-I{p}" for p in includes], str(c),
            str(ROOT / "extern/monocypher/monocypher.c"), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True, timeout=10)
