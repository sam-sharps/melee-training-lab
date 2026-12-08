/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_NET_H
#define PC_NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Netplay prototype: rollback lockstep between two instances over UDP
 * (src/pc/net.c, docs/netcode-plan.md §4). Enabled at boot by
 * MELEE_NET=<peer host:port> or at runtime by pc_net_connect()
 * (src/pc/net_lan.h); see net.c for the other knobs. */

/* Wire protocol version; a peer with another one is refused (both sides
 * report PEER_INCOMPATIBLE). Bump on any change to the packet layouts,
 * Rules or the handshake. */
/* Version 6 requires sequenced scene exits and acknowledged LAN election.
 * Version 7 adds the sender's frame advantage to every input packet; the
 * phase controller acts on the difference of the two, so a peer that does
 * not send one cannot be synchronised against.
 * Version 8 appends a truncated keyed-BLAKE2b tag to every datagram, so a
 * peer that does not authenticate what it sends cannot be talked to at all
 * once the session key exists (src/pc/net_wire.c).
 * Version 9 widens the input packet to 32 unacked frames and folds each
 * fighter's self and knockback velocity into the frame checksum, so a peer
 * on 8 would read every fight frame as a desync. READY names the start
 * frame it took, since a host whose RULES went stale re-issues one, and
 * input packets carry their pads delta-coded (pads_encode, net_wire.c).
 * A fight reseeds the RNG every tick (fight_reseed) and forces UCF on and
 * free camera off, which an older peer does not. */
/* Version 10 is the private native integration's direct shared-menu policy.
 * Version 9 direct clients require independent SSS votes and must not join
 * a session where either synchronized controller confirms the shared menu. */
/* Version 11 adds explicit direct Host/Join discovery and the host's fixed
 * fight input delay to RULES. Version10 peers cannot interpret either. */
/* Version 12 binds both RULES and READY to the immutable custom-stage pack.
 * Older peers cannot join a session whose stage collision/assets may differ. */
/* Version13 synchronizes the host editor store before shared menus.
 * Version14 supports the complete external-stage programs and negotiates the
 * host civil calendar, advanced by agreed simulation frames for Village. */
/* Version15 assigns gameplay inputs to immutable clock deadlines and requires
 * a common-frame pause/resume exchange when that timeline cannot continue. */
/* Version16 adds bounded advisory connection-quality window telemetry. */
#define PC_NET_PROTO_VERSION 17
bool pc_net_stage_time(uint32_t* seconds);
/* Explicit frame for tick-start recording, before tick_frame is published. */
bool pc_net_stage_time_at(int32_t frame, uint32_t* seconds);
/* Current record/replay tick's civil calendar; game-thread only. */
bool pc_net_record_stage_time(uint32_t* seconds);
void pc_net_init(void);
/* Stable match clock. Menus/editor return the caller's ordinary deadline.
 * A refused fresh tick must never be passed to the simulation. */
uint64_t pc_net_timeline_deadline(uint64_t fallback_ns);
bool pc_net_timeline_active(void);
void pc_net_input_boundary(uint64_t planned_ns);
bool pc_net_catchup_ready(uint64_t now_ns);
bool pc_net_prepare_catchup(uint64_t now_ns);
bool pc_net_tick_ready(void);
void pc_net_set_input_delay(int frames);
/* Launcher setup only: validated settings are retained until pc_net_init
 * starts transport on the game thread. Host is P1; Join is P2. The host's
 * fixed delay (0..4, normally2) wins for both peers for the whole session. */
bool pc_net_host(int local_port, int fixed_delay);
bool pc_net_join(const char* host, int remote_port, int local_port, int fixed_delay);
/* Presentation controls: outbound one-way delay and uniform +/-jitter.
 * Values clamp to0..250 and0..100ms. Changes affect subsequently sent
 * packets; packets already held retain their existing release deadlines. */
void pc_net_set_simulated_latency(int delay_ms, int jitter_ms);
typedef struct PcNetStatus {
    bool active, connected, listening, failed;
    int local_player, local_port, ping_ms, input_delay, fixed_fight_delay;
    int simulated_latency_ms, simulated_jitter_ms;
    uint32_t rollbacks, max_rollback_depth;
    char status[160], peer[256];
} PcNetStatus;
/* A copied presentation snapshot, safe for launcher/F1 reads. */
void pc_net_get_status(PcNetStatus* out);
/* Game-thread presentation hook for a long input wait. It must not advance
 * simulation, alarms or retraces. Returning false cancels the wait. */
void pc_net_set_wait_present(bool (*present)(bool waiting));
bool pc_net_active(void);
/* Direct peer sessions share the ordinary console menus through synced pads. */
bool pc_net_shared_menus(void);
/* Presentation-only quick chat is available in connected noncombat scenes. */
bool pc_net_chat_available(void);
/* Read-only scene query for host timing policy, valid offline too. */
bool pc_net_gameplay_active(void);
/* True when the simulation must be reproducible elsewhere: netplay,
 * record, replay or sync test. Guards machine-seeded retail behaviour. */
bool pc_net_deterministic(void);
bool pc_net_pure_load(const char* filename); /* served from memory, no barrier */

/* Netplay scene hand-off: true while the scene that asked to end must keep
 * ticking, so both peers leave it on the same frame however long their loads
 * took (src/melee/gm/gmscene.c, docs/netcode-plan.md section 5.2). */
bool pc_net_scene_hold(void);
/* Controller port the local player drives (0 = P1/host, 1 = P2/guest). */
int pc_net_local_player(void);

/* Frame of the tick being simulated (-1 before the first); identical on both
 * peers, so a scene change scheduled for a given frame lands in sync. */
int32_t pc_net_frame(void);
/* Scheduled lobby exit, including a still-pending host handshake. */
int32_t pc_net_start_frame(void);
/* Service transport without advancing simulation (lobby start fence). */
void pc_net_poll(void);
/* Internet rendezvous transfers its already-bound IPv4 socket. Ownership
 * transfers on success only; no new NAT mapping is created. */
bool pc_net_connect_socket(
    intptr_t socket, const char* ip, uint16_t port, int player, uint32_t seed);
/* Offered every IPv4 datagram on the session socket before the session sees
 * it; true consumes it. Runs on net.c's receive thread, and
 * pc_net_set_datagram_handler() returns only once no call into the previous
 * handler is still running, so what one reads must stay fixed while it is
 * installed. */
typedef bool (*PcNetDatagramHandler)(const void*, size_t, uint32_t, uint16_t);
void pc_net_set_datagram_handler(PcNetDatagramHandler handler);
bool pc_net_send_datagram(const void* data, size_t size, uint32_t address, uint16_t port);

/* RNG seed agreed for the session (pc_net_connect / match handshake). */
uint32_t pc_net_seed(void);

/* Match handshake progress: 0 idle, 1 pending, 2 done, 3 failed (15 s). */
int pc_net_handshake_state(void);

/* Match rules in force from the RULES handshake until disconnect: unlock-all
 * is on for both peers, frozen stadium is the host's setting. False when no
 * rules are in force (use the local prefs).
 *
 * While a session is in force the unlock masks in the save data are actually
 * written all-unlocked (net_handshake.c), so this flag now agrees with them
 * instead of overriding them; the direct mask readers agree too. */
bool pc_net_rules(bool* unlock_all, bool* frozen_stadium);

/* Called once per simulation tick before the pad queue head is consumed.
 * Replaces the head sample's four ports with the synced inputs for this
 * frame, predicting the remote one when it has not arrived (stalling only
 * when the remote is more than the rollback window behind). */
void pc_net_sync(void);

/* Called after each tick. Returns true when the tick must be run again
 * (rollback re-simulation or the MELEE_NET_SYNCTEST self-check). */
/* Finish rollback/bookkeeping, but defer fresh advances during scene exit. */
bool pc_net_after_tick(bool scene_ending);
void pc_net_render_audit(bool after); /* MELEE_NET_RENDER_AUDIT, net_snapshot.c */

/* Game-thread registration scoped to one fresh tick and its draw/XFB wait.
 * The callbacks and context are host-owned: rollback must not rewind their
 * lifetime. tick runs only an already-recorded simulation tick; complete
 * reconciles scene-exit requests and returns whether this scope remains safe.
 * Neither callback may capture/publish a fresh controller sample. Clear this
 * before a scene exit/skipped draw and after the XFB wait. Eligible ordinary
 * corrections may defer once to this scope, without confirming their records. */
void pc_net_set_idle_replay(bool (*tick)(void*), bool (*complete)(void*), void* context);
/* Before the next fresh scene tick, finish any correction left deferred by
 * its prior draw. This rare fallback retires CPU renderer reads but never waits
 * for GPU completion. False suppresses this iteration's fresh simulation:
 * the renderer refused the rewind or the corrected history held/ended a scene.
 * No pending deferral is a no-op returning true. */
bool pc_net_finish_deferred_replay(bool (*tick)(void*), bool (*complete)(void*),
                                    void* context);
/* Opportunistically finish known corrections inside an existing pacing wait.
 * deadline_ns is SDL_GetTicksNS time. False leaves correction to the ordinary
 * after-tick path; true means a complete correction batch ran. A started batch
 * always finishes, including normal exit/editor confirmation when required. */
bool pc_net_idle_replay(uint64_t deadline_ns);

/* Called by the frame boundary (src/pc/vi.c) after the pad alarm ran; the
 * returned ns are added to the next pacing wait. Time-sync corrections are
 * paid here rather than by sleeping inside a tick, and only ever lengthen a
 * frame: the peer that is behind is caught by the one ahead slowing down. */
uint64_t pc_net_pace_adjust_ns(void);

/* Called by the frame boundary before its pacing sleep with how late the
 * boundary is against its schedule; returns how much of that to run off by
 * skipping the sleep. The rest is dropped. */
uint64_t pc_net_catch_up_ns(uint64_t late_ns);

/* True while re-simulating: sound/music/rumble starts must be suppressed. */
bool pc_net_resim(void);
/* Reconcile physical motors after rollback; hardware state is not snapshotted. */
void pc_net_rumble_command(unsigned port, unsigned command);

/* The simulation asks the audio engine two questions whose answers live
 * outside every snapshot and move in real time: "did this sound start, and
 * with what voice id" (AXDriver_8038CFF4) and "is that voice still playing"
 * (AXDriver_8038D9D8 -> HSD_SynthSFXCheck, whose nodes sit in the excluded
 * HSD_Synth heap and whose voice state the audio engine clears when the
 * sample ends). A rollback re-runs a frame one round trip later, so on any
 * link with real latency the second answer differs from the first, the
 * simulation branches differently (src/melee/sfx/crowdsfx.c,
 * src/melee/gr/ground.c) and the frame's checksum diverges from the peer
 * that never re-ran it. So the answers are journalled per frame: the first
 * simulation of a frame asks the engine and records, every later
 * simulation of that frame replays the same answers and touches nothing.
 * MELEE_NET_AUDIO_JOURNAL=off restores the old behaviour.
 *
 * replay: true when this frame already has an answer at this point in its
 * call order, and *out is it. record: stores and returns v. Both are no-ops
 * outside a netplay tick on the game thread. */
bool pc_net_audio_replay(int32_t* out);
int32_t pc_net_audio_record(int32_t v);

/* The second question -- "is that voice still playing" (AXDriver_8038D9D8 ->
 * HSD_SynthSFXCheck) -- cannot be journalled into agreement, because each
 * peer's audio engine runs on its own wall clock and a peer that stalled for
 * a round trip has aged the voice further than the peer that did not. During
 * a session the simulation is therefore told "no, it finished" (true return,
 * *answer = false); outside one the real answer stands. That is a behaviour
 * change: crowd cheers no longer wait for the previous cheer to end and the
 * ground.c:3125 gate reads as "the stage sound is over".
 * MELEE_NET_AUDIO_DEAF=off restores the real answer.
 * pc_net_audio_deaf_note() records what the engine would have said, so the
 * periodic report can show how often that differs. */
bool pc_net_audio_deaf(bool* answer);
void pc_net_audio_deaf_note(bool live);

/* True in a netplay session on the game thread: sound starts then go through
 * pc/net_sfx.c, which hands the game virtual handles instead of engine voice
 * ids, logs each tick's starts and settles a rollback's sounds once it has
 * caught up. MELEE_NET_SFX_LOG=off falls back to the journal above. */
bool pc_net_sfx_on(void);

/* Called whenever the game issues a disc request: a tick that did I/O can
 * never be re-simulated (completions land on worker threads). */
void pc_net_note_io(void);

/* Live netplay numbers for the HUD. False when netplay is not active. */
bool pc_net_stats(int* ping_ms, int* delay_frames, unsigned* rollbacks);

/* Link quality for the HUD/lobby: 0 stable, 1 warning (loss, jitter or
 * deep rollbacks in the last second), 2 stalling (a stall over 500 ms in the
 * last two seconds, or the peer announced it is leaving), 3 reconnecting
 * (the peer has been silent past the stall timeout and the session is being
 * resumed, net.c's MELEE_NET_RECONNECT_MS). A reader that only knows 0-2
 * must treat anything above 2 as at least as bad as 2. */
int pc_net_quality(void);

/* True once this session's checksums have disagreed with the peer's. The
 * simulations have parted and no rollback will bring them back; the match is
 * no longer a match. Reported so the player can see it -- it used to be a
 * log line and nothing else, which left two players finishing a game that
 * only one of them was playing. */
bool pc_net_desync(void);

/* Why the last session ended (kept until the next connect): 0 still up /
 * never broke, 1 the peer left (BYE), 2 timeout, 3 desync, 4 incompatible
 * protocol version, 5 an interruption could not be resumed (the input gap
 * outran the rings, or the peer answered for another session or seed). */
enum {
    PC_NET_PEER_OK,
    PC_NET_PEER_LEFT,
    PC_NET_PEER_TIMEOUT,
    PC_NET_PEER_DESYNC,
    PC_NET_PEER_INCOMPATIBLE,
    PC_NET_PEER_RESUME
};
int pc_net_peer_status(void);
void pc_net_peer_status_clear(void);

/* Latch this deadline with the editor request in snapshotted game state.
 * Allocation and persistence may begin only on the common confirmed live tick. */
int32_t pc_net_builder_edit_after(void);
bool pc_net_builder_edit_ready(int32_t deadline);
void pc_net_builder_restore_local(void);

#ifdef __cplusplus
}
#endif

#endif
