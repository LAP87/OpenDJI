# buzzer-mute — silence the N3 PWM button beeps

`dji_glasses` imports `buzzer_play(uint type, char *name, bool loop, uint vol)`
and `buzzer_stop()` from `libapp_util.so`. This mod interposes both in
`LD_PRELOAD` and mutes the button beeps; the first calls are logged with
type/name/loop/vol so safety warnings can be kept later.

```sh
LD_PRELOAD=/vendor/buzzer_mute.so:... ODJI_BUZZER_AUTOSTART=1 \
  setsid /system/bin/dji_glasses -g -f ...
```

Host test: `test_buzzer_mute: OK`. Device: owner confirmed silent
(2026-12-04). The mute covers all buzzer sounds (warnings included); the
visual warnings remain.

**N3-only / not enabled on G3 1600:** the inline-hook worker patches entry
points with a 16-byte absolute jump. On G3 1600 `libapp_util.so` packs the
`SoundWithBuzzerPolicy` methods into 8-byte/12-byte thunks back-to-back
(`0x25d3dc..0x25d410`), so a 16-byte overwrite corrupts adjacent functions.
The manifest lists `devices = ["n3"]`; `bm_hook_worker` also refuses G3 builds
at runtime (logs "refusing 16-byte inline patch") if manually preloaded. Use
`mod_sounds.so` on G3 1600 instead (symbol interposition only).
