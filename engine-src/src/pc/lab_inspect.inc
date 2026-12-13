/* An independent, live observation stream. This includes manual inputs and
 * retries; observed.csv is reserved for untouched replay verification. */
#include <melee/ft/ftanim.h>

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
    HSD_GObj* other = fighter_gobj(lab.human, false);
    if (!g || !other) return pad;
    Fighter* fp = GET_FIGHTER(g);
    int state = fp->motion_id;
    int toward = GET_FIGHTER(other)->cur_pos.x >= fp->cur_pos.x ? 100 : -100;
    int repframe = frame - lab.record_origin;
    static int guard_hit[4], previous_frame[4], previous_mode[4];
    if (previous_frame[port] + 1 != frame || previous_mode[port] != mode || repframe == 0)
        guard_hit[port] = 0;
    previous_frame[port] = frame;
    previous_mode[port] = mode;
    if (mode <= 12 || mode == 18) {
        if (fp->ground_or_air != GA_Air) {
            pad.buttons = PAD_TRIGGER_L;
            pad.l = 220;
        }
        if (state == ftCo_MS_GuardSetOff) guard_hit[port] = 1;
        if (guard_hit[port] && (state == ftCo_MS_Guard || state == ftCo_MS_GuardReflect)) {
            guard_hit[port] = mode == 10 ? 2 : 0;
            if (mode == 9 || mode == 10) pad.buttons |= PAD_BUTTON_X;
            if (mode == 11) pad.x = (int8_t)toward;
            if (mode == 12) pad.x = (int8_t)-toward;
            if (mode == 18) pad.buttons |= PAD_BUTTON_A;
        } else if (guard_hit[port] == 2 && (state == ftCo_MS_KneeBend || fp->ground_or_air == GA_Air)) {
            pad.buttons = PAD_BUTTON_B;
            pad.l = 0;
            pad.y = -100;
            if (fp->ground_or_air == GA_Air) guard_hit[port] = 0;
        }
    } else if (mode == 13 || mode == 14) {
        if (state >= ftCo_MS_DamageHi1 && state <= ftCo_MS_DamageFlyRoll) {
            pad.x = (int8_t)(mode == 13 ? toward : -toward);
            if (fp->x67F >= 40) { pad.buttons = PAD_TRIGGER_L; pad.l = 192; }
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
    } else if (mode == 17 && fp->dmg.x195c_hitlag_frames > 0) {
        if ((repframe & 1) == 0) pad.y = 100;
    }
    return pad;
}

static int lab_di, lab_sdi, lab_tech, lab_getup, lab_shield;
static bool lab_phase_override[4];

static bool lab_set_response(const char* cmd, int value)
{
    struct Entry { const char* key; int* target; int max; };
    const struct Entry entries[] = {
        {"di",&lab_di,6}, {"sdi",&lab_sdi,5}, {"tech_response",&lab_tech,4},
        {"getup",&lab_getup,5}, {"shield_response",&lab_shield,5}
    };
    for (size_t i = 0; i < sizeof entries / sizeof entries[0]; ++i) {
        if (!strcmp(cmd, entries[i].key)) {
            if (value >= 0 && value <= entries[i].max) *entries[i].target = value;
            else lab_message("Unknown defensive response");
            return true;
        }
    }
    return false;
}

static int lab_variation(int count, int port)
{
    return (int)((lab.choice_rng ^ (uint32_t)(lab.record_origin + 17 * port)) % (unsigned)count);
}

static LabPad lab_phases(LabPad pad, int port, int frame)
{
    lab_phase_override[port] = false;
    if (!(lab_di || lab_sdi || lab_tech || lab_getup || lab_shield)) return pad;
    HSD_GObj* g = fighter_gobj(port,false);
    HSD_GObj* other = fighter_gobj(lab.human,false);
    if (!g || !other) return pad;
    Fighter* fp = GET_FIGHTER(g);
    int state = fp->motion_id;
    int toward = GET_FIGHTER(other)->cur_pos.x >= fp->cur_pos.x ? 100 : -100;
    int hitlag = (int) fp->dmg.x195c_hitlag_frames;
    bool launched = state >= ftCo_MS_DamageHi1 && state <= ftCo_MS_DamageFlyRoll;
    if (lab_di && launched) {
        int choice = lab_di==6 ? 1+lab_variation(5,port) : lab_di;
        pad.x = choice==2 ? (int8_t)toward : choice==3 ? (int8_t)-toward : 0;
        pad.y = choice==4 ? 100 : choice==5 ? -100 : 0;
        lab_phase_override[port]=true;
    }
    if (lab_sdi && launched && hitlag>1) {
        int choice=lab_sdi==5 ? 1+lab_variation(4,port) : lab_sdi;
        bool pulse=((frame-lab.record_origin)&1)==0;
        pad.x = pulse && choice==3 ? (int8_t)toward : pulse && choice==4 ? (int8_t)-toward : 0;
        pad.y = pulse && choice==1 ? 100 : pulse && choice==2 ? -100 : 0;
        lab_phase_override[port]=true;
    }
    if (lab_tech && launched && !hitlag && fp->ground_or_air==GA_Air && fp->self_vel.y+fp->x8c_kb_vel.y<=0) {
        int choice=lab_tech==4 ? 1+lab_variation(3,port) : lab_tech;
        pad.x = choice==2 ? (int8_t)toward : choice==3 ? (int8_t)-toward : 0;
        pad.buttons &= ~(PAD_TRIGGER_L|PAD_TRIGGER_R);
        pad.l=pad.r=0;
        if (fp->x67F>=40) { pad.buttons|=PAD_TRIGGER_L; pad.l=192; }
        lab_phase_override[port]=true;
    }
    if (lab_getup && (state==ftCo_MS_DownWaitU || state==ftCo_MS_DownWaitD)) {
        int choice=lab_getup==5 ? 1+lab_variation(4,port) : lab_getup;
        pad=(LabPad){0};
        if (choice==1) pad.y=100;
        if (choice==2) pad.buttons=PAD_BUTTON_A;
        if (choice==3 || choice==4) pad.x=(int8_t)(choice==3?toward:-toward);
        lab_phase_override[port]=true;
    }
    if (lab_shield && !launched && (state==ftCo_MS_Wait || state==ftCo_MS_GuardOn ||
        state==ftCo_MS_Guard || state==ftCo_MS_GuardReflect || state==ftCo_MS_GuardSetOff ||
        state==ftCo_MS_KneeBend)) {
        const int modes[]={0,18,9,10,11,12};
        pad=lab_dummy_pad(modes[lab_shield],port,frame);
        lab_phase_override[port]=true;
    }
    return pad;
}
