/* An independent, live observation stream. This includes manual inputs and
 * retries; observed.csv is reserved for untouched replay verification. */
#include <melee/ft/ftanim.h>
#include <melee/mp/mplib.h>

static bool lab_boxes_enabled;
static FILE* lab_live_stream;

/* Each tape owns its own future, including saved variations for which the
 * original replay is no longer evidence. Remember transitions encountered
 * during ordinary playback and renderless preloads, outside rollback memory. */
static uint32_t (*lab_motion_history)[4];

static uint32_t lab_motion_key(const Fighter* fp)
{
    return ((uint32_t)(fp->kind + 1) << 16) | (uint16_t)fp->motion_id;
}

static int lab_motion_left(const Fighter* fp, int port)
{
    size_t index = (size_t)(lab.frame - lab.first);
    if (!lab_motion_history || !lab.pristine || index >= lab.count) return 0;
    uint32_t motion = lab_motion_key(fp);
    if (lab_motion_history[index][port] != motion) return 0;
    for (size_t i = index + 1; i < lab.count; ++i) {
        uint32_t next = lab_motion_history[i][port];
        if (!next) break;
        if (next != motion) return (int)(i - index);
    }
    return 0;  /* A gap or the end of a recording is not a state change. */
}

/* Project the animation clock at its current rate. Hitlag suspends this
 * clock. Inputs, collisions and rate changes can end a motion earlier. */
static int lab_animation_left(HSD_GObj* g, const Fighter* fp)
{
    if (fp->anim_id < 0 || fp->frame_speed_mul <= 0) return 0;
    float end = ftAnim_8006F484(g);
    if (fp->motion_id == ftCo_MS_KneeBend) {
        float startup = lab_float((const uint8_t*)&fp->co_attrs + offsetof(ftCo_DatAttrs, jump_startup_time));
        if (startup < end) end = startup;
    }
    /* Match the float additions in HSD_AObjInterpretAnim, including
     * fractional landing-lag and shieldstun rates at an integer boundary. */
    float frame = fp->cur_anim_frame;
    if (!(end > frame)) return 0;
    for (int ticks = 1; ticks <= 4096; ++ticks) {
        frame += fp->frame_speed_mul;
        if (frame >= end) return ticks;
    }
    return 0;
}

static void lab_inspect_boxes(int on)
{
    lab_boxes_enabled = on != 0;
    for (int p = 0; p < 4; ++p) {
        HSD_GObj* g = fighter_gobj(p, false);
        if (g) {
            Fighter* fp = GET_FIGHTER(g);
            if (fp->x21FC_flag.x0.b6 != lab_boxes_enabled) lab.scene_changed = true;
            fp->x21FC_flag.x0.b6 = lab_boxes_enabled;
        }
    }
}

static void lab_inspect_live(void)
{
    if (lab.seeking && lab.frame < lab.target) return;
    if (!lab_live_stream) {
        lab_live_stream = lab_file("live.csv", "wb");
        if (!lab_live_stream) return;
        fputs("frame,port,character,state,x,y,facing,percent,stocks,action_frame,airborne,jumps,shield,hitlag,"
              "l_cancel,intangibility,iasa,buttons,stick_x,stick_y,cstick_x,cstick_y,trigger_l,trigger_r,active_hitboxes,reflections,hitstun,"
              "animation_left,animation_loop,state_left\n",
              lab_live_stream);
    }
    for (int p = 0; p < 4; ++p) {
        HSD_GObj* g = fighter_gobj(p, false);
        if (!g) continue;
        Fighter* fp = GET_FIGHTER(g);
        if (fp->is_sleeping) continue;
        if (fp->x21FC_flag.x0.b6 != lab_boxes_enabled) lab.scene_changed = true;
        fp->x21FC_flag.x0.b6 = lab_boxes_enabled;
        unsigned hits = 0;
        for (unsigned i = 0; i < ARRAY_SIZE(fp->x914); ++i)
            hits += fp->x914[i].state != HitCapsule_Disabled;
        const LabPad pad = lab.current.ports[p];
        const int lcancel = landing_air((uint16_t)fp->motion_id)
            ? (fp->x67F < lab_lcancel_window() ? 1 : 2) : 0;
        fprintf(lab_live_stream,
                "%d,%d,%d,%d,%.9g,%.9g,%d,%.9g,%d,%.9g,%d,%d,%.9g,%.9g,%d,%d,%d,%u,%d,%d,%d,%d,%u,%u,%u,%u,%.9g,%d,%d,%d\n",
                lab.frame,p,fp->kind,fp->motion_id,fp->cur_pos.x,fp->cur_pos.y,
                (int)fp->facing_dir,fp->dmg.x1830_percent,Player_GetStocks(p),
                fp->cur_anim_frame,fp->ground_or_air == GA_Air,
                lab_jumps(fp),fp->shield_health,
                fp->dmg.x195c_hitlag_frames,lcancel,fp->x1990,(int)fp->allow_interrupt,
                (unsigned)pad.buttons,pad.x,pad.y,pad.cx,pad.cy,pad.l,pad.r,hits,lab.reflections[p],
                fp->x221C_b6 ? fp->mv.co.damage.x0 : 0.0f,
                lab_animation_left(g, fp), fp->x594.x0.x594_b1_loop, lab_motion_left(fp, p));
    }
    /* The desktop inspector and one-frame step must see a completed frame immediately. */
    fflush(lab_live_stream);
}

/* Responses are ordinary game inputs. Holding guard, leaving shieldstun,
 * colliding with the stage and escaping a grab still use Melee's rules. */
static LabPad lab_dummy_pad(int mode, int port, int frame)
{
    LabPad pad = {0};
    HSD_GObj* g = fighter_gobj(port, false);
    if (!g) return pad;
    Fighter* fp = GET_FIGHTER(g);
    int state = fp->motion_id;
    int repframe = frame - lab.record_origin;
    /* Tech, SDI and out-of-shield presets share the reaction code below.
     * A shield preset actively guards. A shield override alone does not. */
    if ((mode >= 9 && mode <= 12) || mode == 18) {
        if (fp->ground_or_air == GA_Ground) {
            pad.buttons = PAD_TRIGGER_L;
            pad.l = 220;
        }
    } else if (mode == 15) {
        if (state == ftCo_MS_DownWaitU || state == ftCo_MS_DownWaitD)
            pad.buttons = PAD_BUTTON_A;
    } else if (mode == 16) {
        if (state >= ftCo_MS_CapturePulledHi && state <= ftCo_MS_CaptureFoot) {
            const uint16_t inputs[] = {PAD_BUTTON_A, PAD_BUTTON_B, PAD_BUTTON_X, PAD_BUTTON_Y};
            pad.buttons = inputs[(unsigned)repframe % 4];
            pad.x = (repframe & 1) ? 100 : -100;
        }
    }
    return pad;
}

static int lab_di, lab_sdi, lab_tech, lab_getup, lab_shield;
static bool lab_has_response(void)
{
    return lab.opponent || lab_di || lab_sdi || lab_tech || lab_getup || lab_shield;
}

static bool lab_set_response(const char* cmd, int value)
{
    struct Entry { const char* key; int* target; int max; };
    const struct Entry entries[] = {
        {"di",&lab_di,6}, {"sdi",&lab_sdi,5}, {"tech_response",&lab_tech,4},
        {"getup",&lab_getup,5}, {"shield_response",&lab_shield,5}
    };
    for (size_t i = 0; i < sizeof entries / sizeof entries[0]; ++i) {
        if (!strcmp(cmd, entries[i].key)) {
            if (value >= 0 && value <= entries[i].max) {
                *entries[i].target = value;
                if (!lab_has_response()) lab.response_active = false;
            } else lab_message("Unknown defensive response");
            return true;
        }
    }
    return false;
}

/* Draw once per event, keeping a direction through one hit, throw or
 * knockdown. Historical frames play the logged pads without drawing again. */
typedef struct {
    int last, option, choice;
} LabReaction;
static struct {
    LabReaction di, sdi, tech, getup;
    int guard_frame, guard_mode;
    bool shieldstun, jump_cancel;
} reactions;

static void lab_reset_reactions(void)
{
    memset(&reactions, 0, sizeof reactions);
}

static int lab_choice(LabReaction* event, int frame, int option, int random)
{
    if (event->option != option || event->last + 1 != frame) {
        event->option = option;
        event->choice = option == random ? 1 + SDL_rand_r(&lab.choice_rng, random - 1) : option;
    }
    event->last = frame;
    return event->choice;
}

/* Cast from the fighter's collision box along a short descending arc, so
 * we don't waste the tech window high above a floor or far offstage. */
static bool lab_floor_soon(const Fighter* fp)
{
    float vx = fp->self_vel.x + fp->x8c_kb_vel.x;
    float vy = fp->self_vel.y + fp->x8c_kb_vel.y;
    if (vy > 0) return false;
    const CollData* coll = &fp->coll_data;
    float x = fp->cur_pos.x + coll->ecb.bottom.x;
    float y = fp->cur_pos.y + coll->ecb.bottom.y;
    float gravity = lab_float((const uint8_t*)&fp->co_attrs + offsetof(ftCo_DatAttrs, gravity));
    const float ticks = 5;
    float end_y = y + ticks * vy - gravity * ticks * (ticks + 1) / 2;
    return mpCheckFloor(x, y, x + ticks * vx, end_y, 0, NULL, NULL, NULL, NULL,
                        coll->floor_skip, coll->joint_id_skip, coll->joint_id_only, NULL, NULL);
}

static bool lab_shield_reply(LabPad* pad, HSD_GObj* g, int frame, int toward, int mode)
{
    const Fighter* fp = GET_FIGHTER(g);
    if (mode == 10 && fp->kind != Ft_Kind_Fox && fp->kind != Ft_Kind_Falco)
        return false;
    if (reactions.guard_frame + 1 != frame || reactions.guard_mode != mode)
        reactions.shieldstun = reactions.jump_cancel = false;
    reactions.guard_frame = frame;
    reactions.guard_mode = mode;
    int state = fp->motion_id;
    if (state == ftCo_MS_GuardSetOff) {
        reactions.shieldstun = true;
        *pad = (LabPad){ .buttons = PAD_TRIGGER_L, .l = 220 };
        return true;
    }
    if (reactions.shieldstun && (state == ftCo_MS_Guard || state == ftCo_MS_GuardReflect)) {
        reactions.shieldstun = false;
        reactions.jump_cancel = mode == 10;
        *pad = (LabPad){ .buttons = PAD_TRIGGER_L, .l = 220 };
        if (mode == 9 || mode == 10) pad->buttons |= PAD_BUTTON_X;
        if (mode == 11) pad->x = (int8_t)toward;
        if (mode == 12) pad->x = (int8_t)-toward;
        if (mode == 18) pad->buttons |= PAD_BUTTON_A;
        return true;
    }
    if (reactions.jump_cancel && (state == ftCo_MS_KneeBend || fp->ground_or_air == GA_Air)) {
        /* Down-B needs a new press as jumpsquat ends. Holding B throughout
         * jumpsquat spends that edge before a reflector is possible. */
        *pad = (LabPad){0};
        if (fp->ground_or_air == GA_Air || lab_animation_left(g, fp) == 1) {
            *pad = (LabPad){ .buttons = PAD_BUTTON_B, .y = -100 };
            reactions.jump_cancel = false;
        }
        return true;
    }
    reactions.shieldstun = reactions.jump_cancel = false;
    return false;
}

static LabPad lab_phases(LabPad pad, int port, int frame)
{
    lab_phase_override[port] = false;
    int mode = lab.opponent;
    int tech = lab_tech ? lab_tech : mode == 7 ? 1 : mode == 13 ? 2 : mode == 14 ? 3 : 0;
    int sdi = lab_sdi ? lab_sdi : mode == 17 ? 1 : 0;
    const int shield_modes[] = {0, 18, 9, 10, 11, 12};
    int shield = lab_shield ? shield_modes[lab_shield] :
                 ((mode >= 9 && mode <= 12) || mode == 18) ? mode : 0;
    if (!(lab_di || sdi || tech || lab_getup || shield)) return pad;
    HSD_GObj* g = fighter_gobj(port, false);
    HSD_GObj* other = fighter_gobj(lab.human, false);
    if (!g || !other) return pad;
    Fighter* fp = GET_FIGHTER(g);
    int state = fp->motion_id;
    int toward = GET_FIGHTER(other)->cur_pos.x >= fp->cur_pos.x ? 100 : -100;
    float hitlag = fp->dmg.x195c_hitlag_frames;
    bool damage = state >= ftCo_MS_DamageHi1 && state <= ftCo_MS_DamageFlyRoll;
    bool thrown = (state >= ftCo_MS_ThrownF && state <= ftCo_MS_ThrownlwWomen) ||
                  (state >= ftCo_MS_ThrownFF && state <= ftCo_MS_ThrownFLw);

    /* Fighter_procHitlag and the thrower's animation both run BEFORE the
     * next pad is sampled. A strike reads launch DI from the pad that leaves
     * one hitlag tick, and throws read the pad held just before release. */
    bool launch = damage && hitlag > 1 && hitlag <= 2;
    if (lab_di && (thrown || launch)) {
        int choice = lab_choice(&reactions.di, frame, lab_di, 6);
        pad.x = choice == 2 ? (int8_t)toward : choice == 3 ? (int8_t)-toward : 0;
        pad.y = choice == 4 ? 100 : choice == 5 ? -100 : 0;
        lab_phase_override[port] = true;
    } else if (sdi && damage && hitlag > 2) {
        int choice = lab_choice(&reactions.sdi, frame, sdi, 5);
        /* Reset an already-held direction first. A pulse into the same
         * deadzone as the last recorded stick does not register as SDI. */
        pad.x = choice == 3 ? (int8_t)toward : choice == 4 ? (int8_t)-toward : 0;
        pad.y = choice == 1 ? 100 : choice == 2 ? -100 : 0;
        size_t axis = pad.x ? offsetof(ftCommonData, horizontal_stick_smash_deadzone)
                            : offsetof(ftCommonData, vertical_stick_smash_deadzone);
        float deadzone = lab_float((const uint8_t*)p_ftCommonData + axis);
        if (fp->input.lstick[0].x * pad.x + fp->input.lstick[0].y * pad.y >= 100 * deadzone)
            pad.x = pad.y = 0;
        lab_phase_override[port] = true;
    }

    bool tumble = (state >= ftCo_MS_DamageFlyHi && state <= ftCo_MS_DamageFlyRoll) ||
                  state == ftCo_MS_DamageFall;
    if (tech && tumble && fp->ground_or_air == GA_Air) {
        /* Block early shoulder presses in the base tape. A digital press
         * starts a lockout even before the fighter begins descending. */
        if (pad.buttons & (PAD_TRIGGER_L | PAD_TRIGGER_R)) {
            pad.buttons &= ~(PAD_TRIGGER_L | PAD_TRIGGER_R);
            pad.l = pad.r = 0;
            lab_phase_override[port] = true;
        }
        if (hitlag <= 1 && lab_floor_soon(fp)) {
            int choice = lab_choice(&reactions.tech, frame, tech, 4);
            lab_phase_override[port] = true;
            pad.x = choice == 2 ? (int8_t)toward : choice == 3 ? (int8_t)-toward : 0;
            unsigned lockout = lab_u32((const uint8_t*)p_ftCommonData + offsetof(ftCommonData, x1C));
            if (fp->x680 >= lockout && !(fp->input.held_buttons[0] & HSD_PAD_L)) {
                pad.buttons |= PAD_TRIGGER_L;
                pad.l = 192;
            }
        }
    }
    if (lab_getup && (state == ftCo_MS_DownWaitU || state == ftCo_MS_DownWaitD)) {
        int choice = lab_choice(&reactions.getup, frame, lab_getup, 5);
        pad = (LabPad){0};
        if (choice == 1) pad.y = 100;
        if (choice == 2) pad.buttons = PAD_BUTTON_A;
        if (choice == 3 || choice == 4) pad.x = (int8_t)(choice == 3 ? toward : -toward);
        lab_phase_override[port] = true;
    }
    if (shield && lab_shield_reply(&pad, g, frame, toward, shield)) lab_phase_override[port] = true;
    return pad;
}
