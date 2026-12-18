# N3 `/blackbox` boot carrier & persistent mute UI

Payload scripts for the DJI Goggles N3 (`e3t_zv300`, fw `01.00.0900`, build
`29024`) that make the `sys_perf` perma-root chain independent of `/data` and
provide the persistent buzzer mute UI. Captured from the device on 2026-12-17;
they were deployed and verified live on 2026-12-14/15.

**Evidence:** LIVE on one N3 (`e3t_zv300`, fw `01.00.0900`, build `29024`),
2026-12-14/15. A cold boot re-rooted through the `/blackbox` carrier and
`mute-ui.sh` loaded 20 inline buzzer hooks. The 2026-12-17 capture was
read-only; see the state notes below for the limits at that time.

## Files

| File | Purpose |
|---|---|
| `boot-adb.sh` | `boot-adb.sh` v2 patched for the `/blackbox` carrier. `rearm()` points the 16 `sys_perf` hooks at `/blackbox/system/odji/boot-adb.sh` and clears old `ktop.log.*` entries first. Self-heals `/data/dji/{boot-adb.sh,usb_adb.sh,mute-ui.sh}` and `/data/local/tmp/n3mods.list` from `/blackbox/system/odji/` if `/data` was wiped. |
| `usb_adb.sh` | USB composition helper (same as [`../usb_adb.sh`](../usb_adb.sh)). |
| `mute-ui.sh` | Persistent PWM buzzer mute UI: stops the stock UI, launches `dji_glasses` with `/vendor/n3mods.so:/vendor/buzzer_mute.so:/vendor/resource_redirect.so` in `LD_PRELOAD` (20 inline buzzer hooks), marks one switch per boot. Kill switch: `/data/dji/mute_ui_off`. |
| `n3mods.list` | Mods list read by `n3mods.so` (`menu_inject3.so`, `buzzer_mute.so`). |

## Deployment

1. Copy the files to `/blackbox/system/odji/` and `chmod 755` the scripts.
2. Arm four hooks per `/blackbox/system/sys_perf/0..3` named
   `ktop.log.999990N;x=${PATH:0:1};sh ${x}blackbox${x}system${x}odji${x}boot-adb.sh`
   (`N` = 1..4). The `sys_perf` compressor clears the active directory on each
   boot; the other three directories plus `boot-adb.sh`'s `rearm()` keep the
   chain alive. Verify 4/4/4/4 after the boot.
3. Kill switches: `/data/dji/perma_off` disables `boot-adb.sh`;
   `/data/dji/mute_ui_off` disables `mute-ui.sh`.

## State notes (2026-12-17)

- The scripts were still present in `/blackbox/system/odji/` on the device, but
  `/data/dji/perma_off` was present and the `sys_perf` hook count was 0/0/0/0
  at capture; the scripts were not re-enabled. `/data/dji/boot-adb.sh` was the
  older 4820-byte copy at that time; the `/blackbox` copy is the patched
  5129-byte version.
- The carrier must not be re-enabled blindly: remove `/data/dji/perma_off`,
  re-arm the 16 hooks, and verify on a cold boot.
- `boot-adb.sh` calls `mute-ui.sh` on each boot; `/data/dji/mute_ui.lock` can be
  cleared before launch if a stale lock blocks it after an unclean reboot.

## Provenance

`boot-adb.sh` derives from [`../boot-adb.sh`](../boot-adb.sh) (`tools/rescue`
assets, v2) with the `/blackbox` carrier patch and self-heal added 2026-12-14.
`mute-ui.sh` is the persistent mute UI script from `/data/dji/mute-ui.sh`.
