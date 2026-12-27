#include "rc_core.h"
#include <string.h>

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void rc_config_default(rc_config_t *cfg)
{
    if (!cfg) return;
    memset(cfg, 0, sizeof *cfg);
    cfg->axis_roll = RC_AXIS_X;
    cfg->axis_pitch = RC_AXIS_Y;
    cfg->axis_throttle = RC_AXIS_Z;
    cfg->axis_yaw = RC_AXIS_RX;
    cfg->axis_mode = RC_AXIS_RZ;
    cfg->axis_arm = RC_AXIS_RY;
    cfg->arm_threshold = RC_ABS_CENTER; /* 0/2048 latching switch */
    cfg->mode_debounce_ms = 80;
    cfg->failsafe_timeout_ms = 200;
    cfg->deadband = 0.03f;
}

void rc_core_init(rc_core_t *c, const rc_config_t *cfg)
{
    if (!c) return;
    memset(c, 0, sizeof *c);
    if (cfg) c->cfg = *cfg;
    else rc_config_default(&c->cfg);
    c->mode_stable = RC_MODE_NORMAL;
    c->mode_candidate = RC_MODE_NORMAL;
    c->link_ok = 1;
}

void rc_core_reset_state(rc_core_t *c)
{
    if (!c) return;
    rc_config_t cfg = c->cfg;
    rc_core_init(c, &cfg);
}

float rc_norm_centered(int raw, float deadband)
{
    float v = clampf((float)(raw - RC_ABS_CENTER) / (float)RC_ABS_CENTER, -1.0f, 1.0f);
    if (deadband < 0.0f) deadband = 0.0f;
    return (v > -deadband && v < deadband) ? 0.0f : v;
}

float rc_norm_throttle(int raw)
{
    return clampf((float)raw / (float)RC_ABS_MAX, 0.0f, 1.0f);
}

int rc_mode_from_raw(int raw)
{
    if (raw < 512) return RC_MODE_NORMAL;
    if (raw < 1536) return RC_MODE_SPORT;
    return RC_MODE_MANUAL;
}

void rc_core_set_abs(rc_core_t *c, int axis, int value, uint32_t now_ms)
{
    if (!c || axis < 0 || axis >= RC_AXIS_COUNT) return;
    c->raw[axis] = value;
    c->has[axis] = 1;
    c->last_feed_ms = now_ms;
    c->have_feed = 1;
    c->saw_input = 1;
    if (axis == c->cfg.axis_mode) {
        int cand = rc_mode_from_raw(value);
        if (cand == c->mode_stable) {
            c->mode_candidate = cand;
            c->mode_since_ms = now_ms;
        } else if (cand != c->mode_candidate) {
            c->mode_candidate = cand;
            c->mode_since_ms = now_ms;
        } else if (c->cfg.mode_debounce_ms <= 0 ||
                   (uint32_t)(now_ms - c->mode_since_ms) >=
                       (uint32_t)c->cfg.mode_debounce_ms) {
            c->mode_stable = cand;
        }
    }
}

void rc_core_set_key(rc_core_t *c, uint32_t button_mask, int down)
{
    if (!c) return;
    if (down) c->buttons |= button_mask;
    else c->buttons &= ~button_mask;
}

void rc_core_set_kill(rc_core_t *c, int kill)
{
    if (!c) return;
    c->kill = kill ? 1 : 0;
}

void rc_core_set_link(rc_core_t *c, int alive)
{
    if (!c) return;
    c->link_ok = alive ? 1 : 0;
}

static int get_axis(const rc_core_t *c, int axis, int def)
{
    if (axis < 0 || axis >= RC_AXIS_COUNT) return def;
    return c->has[axis] ? c->raw[axis] : def;
}

void rc_core_update(rc_core_t *c, uint32_t now_ms, rc_state_t *out)
{
    if (!c || !out) return;
    memset(out, 0, sizeof *out);
    int r = get_axis(c, c->cfg.axis_roll, RC_ABS_CENTER);
    int p = get_axis(c, c->cfg.axis_pitch, RC_ABS_CENTER);
    int t = get_axis(c, c->cfg.axis_throttle, RC_ABS_MIN);
    int y = get_axis(c, c->cfg.axis_yaw, RC_ABS_CENTER);
    int m = get_axis(c, c->cfg.axis_mode, 0);
    int a = get_axis(c, c->cfg.axis_arm, 0);

    float roll = rc_norm_centered(r, c->cfg.deadband);
    float pitch = rc_norm_centered(p, c->cfg.deadband);
    float yaw = rc_norm_centered(y, c->cfg.deadband);
    float thr = rc_norm_throttle(t);
    if (c->cfg.invert_roll) roll = -roll;
    if (c->cfg.invert_pitch) pitch = -pitch;
    if (c->cfg.invert_yaw) yaw = -yaw;
    if (c->cfg.invert_throttle) thr = 1.0f - thr;

    /* Mode update (also handles calls without new ABS). */
    int cand = rc_mode_from_raw(m);
    if (cand == c->mode_stable) {
        c->mode_candidate = cand;
        c->mode_since_ms = now_ms;
    } else if (cand != c->mode_candidate) {
        c->mode_candidate = cand;
        c->mode_since_ms = now_ms;
    } else if (c->cfg.mode_debounce_ms <= 0 ||
               (uint32_t)(now_ms - c->mode_since_ms) >=
                   (uint32_t)c->cfg.mode_debounce_ms) {
        c->mode_stable = cand;
    }

    /* evdev only emits events when values change, so held sticks / idle HID
     * produce long event gaps. Failsafe is driven by explicit HID-link loss
     * (fd error/ENODEV/poll error) or kill, not by event inactivity. */
    int stale = !c->link_ok || !c->have_feed;
    int failsafe = stale || c->kill;

    int arm_switch = a >= c->cfg.arm_threshold;
    /* ARM interlock: rising edge only, throttle low, not failsafe/kill. */
    if (arm_switch && !c->arm_prev && thr <= 0.05f && !failsafe)
        c->armed = 1;
    if (!arm_switch || failsafe)
        c->armed = 0;
    c->arm_prev = arm_switch;

    out->roll = failsafe ? 0.0f : roll;
    out->pitch = failsafe ? 0.0f : pitch;
    out->yaw = failsafe ? 0.0f : yaw;
    out->throttle = failsafe ? 0.0f : thr;
    out->mode = failsafe ? c->mode_stable : c->mode_stable;
    out->arm_switch = arm_switch;
    out->armed = failsafe ? 0 : c->armed;
    out->failsafe = failsafe;
    out->valid = c->saw_input && !failsafe;
    out->buttons = c->buttons;
    out->last_event_ms = c->last_feed_ms;
}

int rc_axis_to_11bit_centered(float v)
{
    v = clampf(v, -1.0f, 1.0f);
    int out = (int)(1024.0f + v * 660.0f + (v >= 0.0f ? 0.5f : -0.5f));
    return clampi(out, 364, 1684);
}

int rc_axis_to_11bit_throttle(float v)
{
    v = clampf(v, 0.0f, 1.0f);
    int out = (int)(364.0f + v * 1320.0f + 0.5f);
    return clampi(out, 364, 1684);
}

void rc_build_stick_payload(const rc_state_t *st, uint8_t out[13])
{
    if (!out) return;
    memset(out, 0, 13);
    if (!st) return;
    uint64_t ch0 = (uint64_t)rc_axis_to_11bit_centered(st->roll) & 0x7ff;
    uint64_t ch1 = (uint64_t)rc_axis_to_11bit_centered(st->pitch) & 0x7ff;
    uint64_t ch2 = (uint64_t)rc_axis_to_11bit_throttle(st->throttle) & 0x7ff;
    uint64_t ch3 = (uint64_t)rc_axis_to_11bit_centered(st->yaw) & 0x7ff;
    uint64_t ch4 = (uint64_t)rc_axis_to_11bit_centered(st->aux) & 0x7ff; /* aux/dial */
    uint64_t v = ch0 | (ch1 << 11) | (ch2 << 22) | (ch3 << 33) | (ch4 << 44);
    for (int i = 0; i < 8; i++) out[1 + i] = (uint8_t)((v >> (8 * i)) & 0xff);
    out[0] = 0;
    out[9] = (uint8_t)((RC_STICK_MODE_RC3 & 7) << 2);
    out[10] = 0;
    out[11] = 0;
    /* Live-verified 2026-12-27 via Sparrow2 host 0x0e00 -> HIGH_TRA -> O4:
     * payload[12] bits 2..3 are the 3-position flight-mode value. With
     * fswitch_selection_2_0=0x00 (goggle Custom Mode = Manual), 1=Manual
     * (OSD flyc_state 0), 2=Normal (6), 3=Sport (31). Value 0 also showed
     * Sport but is treated as undefined; use 3 for Sport. */
    out[12] = (uint8_t)(((st->mode == RC_MODE_MANUAL) ? 1u :
                         (st->mode == RC_MODE_SPORT) ? 3u : 2u) << 2);
}

void rc_build_neutral_payload(uint8_t out[13])
{
    rc_state_t st;
    memset(&st, 0, sizeof st);
    st.mode = RC_MODE_NORMAL;
    st.throttle = 0.5f; /* all five channels = 1024 for the UI neutral frame */
    rc_build_stick_payload(&st, out);
}
