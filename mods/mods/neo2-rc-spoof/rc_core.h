/* neo2-rc-spoof — pure RC core (host-testable, no Android deps).
 *
 * Maps Jumper Bumblebee evdev controls to canonical RC state, implements the
 * SB 3-position mode switch, SF latching ARM interlock, failsafe neutral and
 * the verified 13-byte DUSS 0x01/0x02 goggle stick payload.
 *
 * Verified live mapping (Alioth, 2026-12-24):
 *   ABS_X=roll(CH1), ABS_Y=pitch(CH2), ABS_Z=throttle(CH3), ABS_RX=yaw(CH4)
 *   ABS_RY=SF latching ARM (CH5), ABS_RZ=SB 3-way N/S/M (CH6)
 *   raw axes 0..2048, center 1024.
 */
#ifndef NEO2_RC_CORE_H
#define NEO2_RC_CORE_H

#include <stdint.h>

#define RC_AXIS_COUNT 8
#define RC_ABS_MIN 0
#define RC_ABS_MAX 2048
#define RC_ABS_CENTER 1024

/* Linux ABS codes (input-event-codes.h). */
#define RC_AXIS_X 0x00
#define RC_AXIS_Y 0x01
#define RC_AXIS_Z 0x02
#define RC_AXIS_RX 0x03
#define RC_AXIS_RY 0x04
#define RC_AXIS_RZ 0x05
#define RC_AXIS_THROTTLE 0x06
#define RC_AXIS_RUDDER 0x07

#define RC_MODE_NORMAL 0
#define RC_MODE_SPORT 1
#define RC_MODE_MANUAL 2

/* DUSS 0x01/0x02 goggle frame uses stick mode 3 for the FPV RC3 path. */
#define RC_STICK_MODE_RC3 3

typedef struct {
    int axis_roll;
    int axis_pitch;
    int axis_throttle;
    int axis_yaw;
    int axis_mode;
    int axis_arm;
    int arm_threshold;
    int mode_debounce_ms;
    int failsafe_timeout_ms;
    float deadband;
    int invert_roll;
    int invert_pitch;
    int invert_throttle;
    int invert_yaw;
} rc_config_t;

typedef struct {
    float roll;
    float pitch;
    float throttle; /* unipolar 0..1, 0 = bottom */
    float yaw;
    float aux;      /* centered -1..1 for 5th channel (gimbal dial test) */
    int mode;       /* RC_MODE_* */
    int arm_switch; /* SF latching switch high */
    int armed;      /* interlocked arm state */
    int failsafe;   /* 1 while HID stale/missing or kill */
    int valid;      /* at least one HID event seen and not stale */
    uint32_t buttons;
    uint32_t last_event_ms;
} rc_state_t;

typedef struct {
    rc_config_t cfg;
    int raw[RC_AXIS_COUNT];
    int has[RC_AXIS_COUNT];
    uint32_t buttons;
    uint32_t last_feed_ms;
    int have_feed;
    int mode_stable;
    int mode_candidate;
    uint32_t mode_since_ms;
    int arm_prev;
    int armed;
    int kill;
    int saw_input;
    int link_ok;
} rc_core_t;

void rc_config_default(rc_config_t *cfg);
void rc_core_init(rc_core_t *c, const rc_config_t *cfg);
void rc_core_reset_state(rc_core_t *c);
void rc_core_set_abs(rc_core_t *c, int axis, int value, uint32_t now_ms);
void rc_core_set_key(rc_core_t *c, uint32_t button_mask, int down);
void rc_core_set_kill(rc_core_t *c, int kill);
void rc_core_set_link(rc_core_t *c, int alive);
void rc_core_update(rc_core_t *c, uint32_t now_ms, rc_state_t *out);

/* Pure conversion helpers. */
float rc_norm_centered(int raw, float deadband);
float rc_norm_throttle(int raw);
int rc_mode_from_raw(int raw);
int rc_axis_to_11bit_centered(float v);
int rc_axis_to_11bit_throttle(float v);

/* Verified 13-byte goggle 0x01/0x02 payload (W1/W2, live 2026-12-27):
 *   [0]=0; [1..8]=5x11-bit LE at bit offsets 0,11,22,33,44;
 *   [9] bits 2..4 = stick mode (3=RC3);
 *   [12] bits 2..3 = flight-mode switch value (1=Manual, 2=Normal, 3=Sport;
 *        requires FC fswitch_selection_2_0=0x00 for Manual mapping);
 *   other bits zero here.
 * Channel order default: ch0=roll, ch1=pitch, ch2=throttle, ch3=yaw, ch4=aux
 * (order is a testable assumption; neutral is unambiguous).
 * To reach the aircraft, send this as DUSS 0x01/0x02 to host 0x0e00
 * (Sparrow2/vt_gnd:0), NOT only to local host 0x1c00. */
void rc_build_stick_payload(const rc_state_t *st, uint8_t out[13]);

/* Neutral/failsafe payload helper. */
void rc_build_neutral_payload(uint8_t out[13]);

#endif
