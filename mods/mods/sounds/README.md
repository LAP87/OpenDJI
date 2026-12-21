# sounds — mutable buzzer policy

Mute the goggles' button sounds without touching the stock WAV files, with an
opt-in mode that keeps safety tones audible. It is a regular `odji-mods` mod
(`mod_sounds.so`) and must be in `LD_PRELOAD` because it interposes symbols.

Status: **v0.1.0, host-tested**; interposition points verified against
`/system/lib64/libapp_util.so` from N3 `fw 0900` build `29024` and statically
re-checked on G3 `fw 1600` build `38460` (`buzzer_play`/`buzzer_stop` imports
in `dji_glasses`; all `gs_buzzer_*` exports + JUMP_SLOT entries in
`libapp_util.so`; see `findings/mods-and-ui/g3-1600-mods-audit.md`). State
paths honor `ODJI_STATE_DIR` (G3 1600: `/data/local/odji`).

## Modes

| Mode | What you hear |
|---|---|
| `OFF` | Stock sounds, exactly as shipped. |
| `UI` | Navigation clicks are silent; battery, overheat, pairing and any unknown tone stay audible. |
| `ALL` | Every PWM buzzer sound is silent. |

Default is `OFF`. A change applies on the next beep; no UI restart.

Select it in the goggles: **ODJI → GOGGLE → DISPLAY → SOUNDS**. The menu writes
`/data/local/tmp/odji/sounds.mode` (`off`, `ui`, `all`). From a host shell:

```sh
adb shell 'echo ui > /data/local/tmp/odji/sounds.mode'    # mute navigation
adb shell 'echo off > /data/local/tmp/odji/sounds.mode'   # stock
```

## Why this works

The beeps are **PWM notes**, not the WAVs in `/system/etc/audio`. Every path
funnels into `libapp_util.so`'s C sink:

```text
buzzer_play(type, name, loop, vol)        high-level API used by the UI
  -> BuzzerManager -> SoundWithBuzzerPolicy::playBack
     -> gs_buzzer_playback@plt            the PWM sink

gs_buzzer_play_note(ctx, note, extra)     note number -> frequency
  -> gs_buzzer_playback@plt
```

The policy methods call the sinks through the PLT (checked in the disassembly),
so plain `LD_PRELOAD` interposition is enough; no inline hooks and no
firmware-specific addresses. The warning and pairing entry points mark the
calling thread as "system" before forwarding, which is how `UI` keeps them
audible while muting the ten known navigation WAVs:

```text
2-ButtonAndSelectBox.wav  3-Selector.wav       4-Back.wav
5-SwitchSelectedBox.wav   6-EnterMenu.wav      7-ExitMenu.wav
14-SwitchGear.wav         15-MoveFocus.wav     16-ParentMenu.wav
17-SubMenu.wav
```

A named call outside that set is treated as a system sound, so an unknown
future warning is never silenced by `UI`.

## Files

| Path (`<state>` = `$ODJI_STATE_DIR`, `/data/local/odji` on G3 1600, `/data/local/tmp/odji` on N3) | Meaning |
|---|---|
| `<state>/sounds.mode` | `off` / `ui` / `all` (menu-owned) |
| `<state>/sounds.log` | first decisions + mode changes |
| `<state>/sounds.state` | muted/forwarded counters on clean exit |

G3 1600 status: host-tested, static symbol/PLT audit passed, and staged with
matching SHA-256 on SD OS 2026-12-20; live UI buzzer runtime validation remains
pending/blocked after the first modded-UI start lost `G3SDADB` (see
`findings/mods-and-ui/g3-1600-mods-audit.md` §7).

## Build & test

```sh
cd mods && make test-sounds        # host logic test
cd mods && make                    # aarch64/bionic .so (NDK r27c)
```

`test_sounds.c` covers mode parsing, the navigation-name set and the two mute
decisions; the runtime interposers are compiled but not exercised on the host.

## Safety

- No inline code patching; only symbol interposition and forwarding.
- If a symbol cannot be resolved, the call is dropped rather than crashing the
  UI. `OFF` always forwards to the stock implementation.
- `gs_buzzer_enable_bat` is always forwarded: muting a sound never changes the
  UI's battery-warning policy.
- MIT, original code. No vendor binary is included.
