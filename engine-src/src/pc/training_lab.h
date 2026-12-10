#ifndef PC_TRAINING_LAB_H
#define PC_TRAINING_LAB_H
#include <stdbool.h>
#include <stdint.h>
struct StartMeleeData;
void pc_lab_setup(struct StartMeleeData* start);
void pc_lab_match_begin(void);
bool pc_lab_prepare_tick(void);
bool pc_lab_active(void);
bool pc_lab_offscreen(int port);
bool pc_lab_online(void);
bool pc_lab_ucf(int port);
int pc_lab_raw_axis(int port, bool y);
void pc_lab_reflection(int port);
bool pc_lab_fountain(int side, float* height, float* next_height);
int pc_lab_whispy(int original);
bool pc_lab_frozen_stadium(bool preference);
bool pc_lab_stadium(int* state, int* kind);
bool pc_lab_fast_seek(void);
bool pc_lab_poll_paused(void);
bool pc_lab_skip_draw(void);
void pc_lab_count_draw(void);
#ifdef __APPLE__
void aurora_training_mark_draw(int frame, bool paused);
#endif
bool aurora_training_paused_draw(bool changed, bool scanning);
bool aurora_training_poster_pending(void);
void aurora_training_request_scrub(int frame);
int aurora_training_scrub_result(void);
int pc_lab_playback_multiplier(void);
bool pc_lab_frame_ready(void);
bool pc_lab_audio_ready(void);
void aurora_training_hide(void);
void aurora_training_set_parked(bool parked, bool retain_frame);
bool aurora_training_wait_for_command(void);
void aurora_training_present(bool ready, bool audible);
bool aurora_training_audio_muted(void);
struct HSD_GObj;
void pc_lab_fighter_input(struct HSD_GObj* gobj);
void pc_lab_seed_tick(void);
void pc_lab_observe(uint64_t proc_mask);
#endif
