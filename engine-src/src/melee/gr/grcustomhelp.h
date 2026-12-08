#ifndef MELEE_GR_CUSTOM_HELP_H
#define MELEE_GR_CUSTOM_HELP_H

/* Tap latches help; holding it previews help until release. Call once per
 * logical input update, using that update's elapsed seconds. A modifier chord
 * or modal owner can cancel the gesture so its release never becomes a tap. */
#define GR_CUSTOM_HELP_HOLD_SECONDS 0.30F

typedef struct GrCustomHelpState {
    float held_seconds;
    int held;
    int latched;
    int canceled;
    int visible;
} GrCustomHelpState;

#if defined(__GNUC__) || defined(__clang__)
#define GR_CUSTOM_HELP_INLINE static __inline__
#elif defined(_MSC_VER)
#define GR_CUSTOM_HELP_INLINE static __inline
#else
#define GR_CUSTOM_HELP_INLINE static inline
#endif

GR_CUSTOM_HELP_INLINE void grCustomHelpReset(GrCustomHelpState* state)
{
    state->held_seconds = 0;
    state->held = 0;
    state->latched = 0;
    state->canceled = 0;
    state->visible = 0;
}

GR_CUSTOM_HELP_INLINE int grCustomHelpVisible(const GrCustomHelpState* state)
{
    return state->visible;
}

GR_CUSTOM_HELP_INLINE int grCustomHelpUpdate(GrCustomHelpState* state, int held,
                                   float dt, int cancel)
{
    held = !!held;
    if (cancel) {
        grCustomHelpReset(state);
        state->held = held;
        state->canceled = held;
        return 0;
    }
    if (held) {
        if (!state->held) {
            state->held_seconds = 0;
            state->canceled = 0;
        }
        state->held = 1;
        if (!state->canceled) {
            /* Saturation makes an indefinitely held button harmless. Ignore
             * invalid negative/NaN deltas rather than misclassifying a tap. */
            if (dt > 0) state->held_seconds += dt;
            if (state->held_seconds > GR_CUSTOM_HELP_HOLD_SECONDS)
                state->held_seconds = GR_CUSTOM_HELP_HOLD_SECONDS;
            state->visible = 1;
        }
    } else {
        if (state->held && !state->canceled) {
            state->latched =
                state->held_seconds < GR_CUSTOM_HELP_HOLD_SECONDS ?
                    !state->latched : 0;
        }
        state->held = 0;
        state->canceled = 0;
        state->held_seconds = 0;
        state->visible = state->latched;
    }
    return state->visible;
}

#undef GR_CUSTOM_HELP_INLINE
#endif
