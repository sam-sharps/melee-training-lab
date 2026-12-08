#ifndef MELEE_GR_GRCUSTOMHAZARD_H
#define MELEE_GR_GRCUSTOMHAZARD_H

/* Host-independent actor behavior. The stage runtime supplies transformed
 * bounds and its gameplay-only clock; editing never advances this clock.
 * There are no native-stage globals, item slots, or camera coordinates here. */
#define GR_CUSTOM_HAZARD_WHISPY 1
#define GR_CUSTOM_HAZARD_TORNADO 2
#define GR_CUSTOM_HAZARD_WHISPY_PERIOD 720U
#define GR_CUSTOM_HAZARD_HIT_COOLDOWN 90U

static float grCustomHazardWhispyWind(unsigned int frame, int mirrored)
{
    unsigned int phase = frame % GR_CUSTOM_HAZARD_WHISPY_PERIOD;
    float direction = ((frame / GR_CUSTOM_HAZARD_WHISPY_PERIOD) & 1U)
        ? -1.0F : 1.0F;
    float envelope;
    /* Inhale after two seconds, blow for four, then rest. Ramp the first and
     * last half-second so an actor never introduces a one-frame shove. */
    if (phase < 180U || phase >= 420U) return 0.0F;
    envelope = phase < 210U ? (float) (phase - 180U) / 30.0F :
        phase >= 390U ? (float) (420U - phase) / 30.0F : 1.0F;
    return direction * (mirrored ? -1.0F : 1.0F) * 0.18F * envelope;
}

static int grCustomHazardTornadoWind(float x, float y, float left,
    float right, float bottom, float top, float* wind_x, float* wind_y)
{
    float height = top - bottom;
    float half_width = (right - left) * 0.5F;
    float center = (left + right) * 0.5F;
    float relative_height, radius, dx;
    *wind_x = *wind_y = 0.0F;
    if (!(height > 0.0F && half_width > 0.0F) || y < bottom || y > top)
        return 0;
    relative_height = (y - bottom) / height;
    radius = half_width * (0.35F + 0.65F * relative_height);
    dx = x - center;
    if (dx < -radius || dx > radius) return 0;
    *wind_x = -dx / radius * 0.65F;
    *wind_y = 1.25F + 0.75F * relative_height;
    return 1;
}

static int grCustomHazardTornadoWindTransformed(float x, float y,
    float center_x, float center_y, float width, float height, float c, float s,
    float* wind_x, float* wind_y)
{
    float dx = x - center_x, dy = y - center_y, wx, wy;
    if (!grCustomHazardTornadoWind(dx * c + dy * s, -dx * s + dy * c,
            -width * 0.5F, width * 0.5F, -height * 0.5F, height * 0.5F,
            &wx, &wy)) {
        *wind_x = *wind_y = 0.0F;
        return 0;
    }
    *wind_x = wx * c - wy * s;
    *wind_y = wx * s + wy * c;
    return 1;
}

#endif
