# N3 minimal-reboot/flash campaign schedule (executed 2026-12-26)

[N3 remaining tracks](n3-remaining-tracks.md) · [N3 1100 preparation](../root-and-security/phase6-offline-targets.md#12-n3-1100-preparation-and-live-closure-offline-2026-12-24-live-2026-12-26) · [N3 root and persistence](../root-and-security/n3-root-and-persistence.md) · [N3 SD-OS probe](n3-sdos-probe.md) · [N3 SDR baseline §17](../sdr/n3-sdr-baseline.md#17-n3-1300-daemon-bit-25-d-cache-route-and-30-minute-ap8-soak-live-2026-12-2526) · [ZV300 plaintext §8](zv300-1100-1300-plaintext.md#8-live-1300-service-defaults-and-cross-thread-firmware-answers-2026-12-26)

| Field | Value |
|---|---|
| Date | 2026-12-26 |
| Scope | Remaining N3 `e3t_zv300` live work across firmware `1300`, optional `1100`, persistence, SD-OS/DVR, SDR/analog/TX and cross-thread follow-ups; schedule ends on stock `1300` slot 2 |
| Method | **STATIC/HOST** schedule prepared offline; **LIVE execution 2026-12-26** on N3 `e3t_zv300` with root ADB/DCS, verified backups, `dji_services` sys_perf transport, runtime Permissive and safe-restore, keeping N3 muted and G2 transport 33 untouched (§10). Host mute watchdog (`pid 2002842`) stayed running |
| Status | **EXECUTED 2026-12-26** — `1100` Path A flash/live closure, `1300` runtime Permissive, perma-root cold-boot attempt (failed on `1300`; see §10), kill-switch guard live check, and slot-1 `1000` restore completed; final state stock `1300`/38448 slot 2, slot 1 `1000` fallback, `Enforcing`, `/vendor ro` 29. Remaining hardware/rig lanes stay blocked; see §10 |
| Short answer | Do all no-reboot/no-flash work first on the current `1300` slot-2 boot: **0 reboots, 0 flashes** (ending state unchanged: `1300` slot 2). Optional persistence cold boot + kill switch: **2 reboots, 0 flashes**. Optional `1100` validation via inactive slot 1: **1 flash + 2 reboots** (or **1 flash + 3 reboots** when the persistence cold-boot/kill-switch test is folded into the return boot); restoring the `1000` fallback on slot 1 afterwards adds **1 inactive-slot flash, 0 reboots**. Never flash slot 2/`1300`; if the live mirror-alias check does not match the expected inactive-slot mapping, skip `1100` in this minimal campaign |

## 1. Current baseline and hard invariants

### 1.1 Last confirmed N3 state

Last successful N3 audit: 2026-12-26 00:21 GMT, evidence under
`/home/lenny/.opendji-safe/n3-live4-20261225/` and
`/home/lenny/.opendji-safe/n3-reground-20261225/`.

| Item | Last confirmed value | Implication for the schedule |
|---|---|---|
| Model / build / slot | `e3t_zv300`, build `38448` (`ro.dji.build.version=10.00.67.15`), slot 2 active `1/1/1` | Baseline and required end state |
| Boot id | `6b0a00e8-8eae-4ddc-a6f5-0ff773d84c4e` | Compare every reboot against a fresh boot id |
| SELinux / mounts | `Enforcing`; `/system` and `/vendor` `ro`; `/vendor` on `mmcblk0p16` | Keep `Enforcing` at the end and `/vendor` `ro` |
| `/vendor` entries | 29 = 14 stock + 15 Tinkerglass flat files (`/vendor/tg_*`); stock `build.prop` `4169a1c4…`, `default.prop` `faf80fc5…` | **Preserve Tinkerglass**; do not write or restore slot-2 vendor during the campaign |
| Tinkerglass boot trigger | Plan assumed `/cache/upgrade_test/upgrade_info` + `UP_INFO_BLK_UP_TEST_SAVED_CMD` planted. **Live 2026-12-26 preflight:** `upgrade_info`/`upgrade_info_temp` were empty 0 B and `UP_INFO_BLK_UP_TEST_SAVED_CMD` absent (trigger not armed); `/cache/upgrade_test/tgtest_c3`/`c4` and `/data/tinkerglass/current` intact | Snapshot/restore only if armed; live run preserved the files unchanged (hashes recorded in §10) |
| Slot 1 fallback | `1000`, build `32056`, `0/1/1`; no Tinkerglass files in slot-1 vendor | Optional `1100` Path A overwrites slot 1; slot 2/`1300` remains the fallback |
| Env / EXT_CSD | `boot.mode=none`, `force_ota=no`, `crash_counter=0`, `wipe_counter=0`, `bootrom_change_num=0`, `lk_log_num=0`, `slot_switched` absent, bind `1→1`/`2→2`; `PARTITION_CONFIG=0x50`; boot0/boot1 `force_ro=1` | Preflight and final verification must prove unchanged values |
| Radio / telemetry | stock `2ca3:1020` 5000M C5, active `za530_lite` CP-NVRAM md5 `8fc140d6293077eb6e774b53488f3984`, inactive `wa020` `1b66394ca10c27ff8c807bfdc34e2ecb`; last M7 54%/6982 mV/31.0 °C | Battery is marginal for a long flash window; require charge/operator confirmation before flash or multi-reboot cluster |
| Mute | `pwm1` absent; on-device mute loop pid `2027` alive; host watchdog alive | Keep muted; verify after every reconnect/reboot; no UI/audio/beeps |
| Clean state | 0 sys_perf hooks, no DCS/stage/forward, `/data/local/odji` removed; `/data/dji` retains 34 MiB of older debug residue including old `perma.log`/`perma_bootid` and approved `boot-adb.sh`/`usb_adb.sh` | Cleanup is a no-reboot gated task; never delete approved helpers without approval |
| USB now | N3 gone; only `G3SDADB` (`product:e3t_zv902`, `usb:3-3.3`, transport `30`) | Do not reuse transport IDs or touch G3; reconnect/identify N3 first |

### 1.2 Hard invariants

- Owned N3 only; G3 and other devices are out of scope unless explicitly targeted by their own thread.
- Keep N3 muted: on-device `/data/local/n3_mute_loop.sh` plus host `/tmp/opencode/n3_mute_watchdog.sh`; unexport `pwm1`; no UI/audio/beeps.
- Verify fresh, SHA-256-checked backups before any partition write, slot switch, env/EXT_CSD change, panic carrier, `/vendor` write or bootloader-adjacent operation.
- Never write `/system`, `mmcblk0rpmb`, OTP/eFuse, or `boot0`/`boot1` outside the explicit OTA/slot path with verified backups; keep `/vendor` `ro` at the end.
- No RF/TX without dummy load + positive attenuator + reference receiver + explicit approval; never write power tables outside the approved gate.
- Preserve evidence labels, raw logs, technical identifiers and the end state: **stock `1300` build `38448` slot 2, `Enforcing`, `/vendor` `ro`, root-ADB/DCS path restored, `boot.mode=none`.**

## 2. Minimality rules

1. **Batch every no-reboot/no-flash task on the current `1300` slot-2 boot first.** This is the only zero-cost state and avoids adding boot cycles for read-only, volatile SDR/analog/TX, DVR, cleanup, cross-thread checks and optional runtime-permissive probes.
2. **A reboot is paid only when a gate truly requires a cold boot.** Reboot-requiring gates are kept in one cluster per booted build; the persistence test is folded into the `1100` return boot when `1100` is selected.
3. **Do not reflash slot 2/`1300`.** It is the currently working, Tinkerglass-populated build. The only flash candidate in the minimal campaign is `1100` into inactive slot 1 (Path A), preserving slot 2 as fallback.
4. **Path A only for `1100`.** `init_part` evidence from N3 active slot 2 (`n3-phase22-live/dmesg-phase22.log:987-996`) shows `by-name/system >> mirror/system_2`, i.e. `mirror/*_2` is the inactive-slot alias (p13/p15/p11/p9/p7). This is confirmed live before any write. If the live link differs, `n3_1100_update.sh` refuses; stop and defer `1100` rather than using Path B, because Path B overwrites `1300` on slot 2 and requires extra flash/reboots to end on `1300`.
5. **Use one planned stock boot as the no-root/no-ADB window.** The kill-switch boot (ADB off, hooks silent) is the clean window for Tinkerglass PR #334's stock `tg adb` test and an optional card-absent stock check; no extra reboot is needed.
6. **Tinkerglass trigger handling is mandatory before any slot switch.** Back up both `/cache/upgrade_test` files and remove them before switching away; restore exact bytes after returning to slot 2. Otherwise the stock reader consumes the trigger on the `1100` boot and Tinkerglass start-at-power-on is lost.

## 3. Task classification: reboot/flash budget

| Work item | Required state | Reboots | Flashes | Gate/notes |
|---|---|---:|---:|---|
| Reconnect, identity, mute, read-only state/slot/mirror/EXT_CSD preflight | Current `1300` slot 2 | 0 | 0 | N3 must be enumerated; G3 untouched |
| Fresh verified backup kit (minimal 4 + full slot-chain/26-target) | Current `1300` slot 2 root ADB | 0 | 0 | Existing 4-file kit from 2026-12-25 verifies image OK but is incomplete for `--complete`; older full kits are build `29024` and stale for current `1300`; host has 1.6 TiB free |
| Cross-thread checks: `/data/interconnect`, Tinkerglass PR #312/#334, coverage items | Current `1300` slot 2 | 0 | 0 | `tg adb` from stock/no-root is better on a planned stock boot; static answers already sent |
| Coverage runtime-Permissive `su` block write / `safe_restore rehearse panic` | Current `1300` slot 2 | 0 | 0 | Needs `n3_selinux.py --target n3-1300` enable/disable/restore; backup first; live test still open on 1300 |
| SDR/analog hardware session (moving-counter VTX, per-field trace, cadence, panel, 4-lane, 1403 analyzer, read-only telemetry) | Current `1300` slot 2 | 0 | 0 | External rig + explicit approval; beep-mute first; 5–10 min/condition + 30 min panel soak |
| TX/RF bench POC 2.2/2.1/2.3/2.4 | Current `1300` slot 2 | 0 | 0 | Separate explicit approval + dummy load/attenuator/reference receiver; never GPIO 96 without separate approval |
| BackgroundRecord/DVR landing, analog DVR 10-min soak/playback/DAR | Current `1300` slot 2 or SD-OS | 0 | 0 | eMMC/media-wear approval or SD-OS; volatile test hooks; clean clips |
| `/data/dji` residue cleanup/audit | Current `1300` slot 2 | 0 | 0 | Operator approval; preserve approved `boot-adb.sh`/`usb_adb.sh`; confirm DCS re-entry |
| Optional `/vendor` flat `mod_sounds` live bring-up | Current `1300` slot 2 | 0 | 0 | Explicit `/vendor` write approval + fresh vendor backup; runtime preload/relaunch, preserve all 29 entries, restore `ro`; cold-boot test would cost +1 reboot and is not in default plan |
| Perma-root cold boot + kill switch on `1300` slot 2 | Current `1300` slot 2 | 2 | 0 | Arm fixed hooks → boot #1 self-root; set `perma_off` → boot #2 silent; DCS recovery/cleanup; can serve as stock `tg adb` window |
| Optional `1100` live validation (Path A) | Current `1300` slot 2 → slot 1/`1100` → slot 2/`1300` | 2 (or 3 with persistence folded) | 1 | Requires live mirror match, fresh full backup, battery charge, explicit approval; target slot1 overwritten; slot2 `1300` preserved; Tinkerglass trigger snapshot/restore |
| Restore slot 1 `1000` fallback after `1100` test | Back on slot 2/`1300` root | 0 | 1 | Restore inactive-slot partitions + slot1 LK (`boot0`) + matching pre-1100 env from fresh backup; verify hashes; optional if leaving `1100` fallback is acceptable |
| Optional Tinkerglass trigger restore | Back on slot 2/`1300` root | 0 | 0 | Restore `/cache/upgrade_test` pair from snapshot (small `/cache` write, not flash); verify permissions/bytes |
| Optional `1000` daemon route/soak | Slot 1/`1000` | +2 | 0 | Requires boot to slot 1 and back; must happen before slot 1 is overwritten or after restoring `1000`; not folded into default plan |
| Optional SD-OS cold-boot/kill/cancel/card-absent/3–5-boot stress | SD-OS via `kexec` + stock returns | ≥3 stock return reboots + ≥3 SD-OS boots (3–5 cycle gate) | 0 (one-shot staged) or `/vendor` write if autoboot carrier installed | Independent optional lane; each SD-OS boot requires a return to stock; always end stock slot 2/`1300`; not part of minimal campaign |
| Exact `0900` support | — | — | — | Not needed; `0900` reflash is explicitly excluded |
| Other owned devices / CEVA-X DSP | Separate hardware/tooling | 0 | 0 | Not scheduled on N3 time |

## 4. Scheduled stages

### Stage 0 — Host/offline preparation (done/prepared, no N3 access)

Verified during this preparation:

- Host tests: `python3 -m unittest tools.root.tests.test_n3_selinux_1100_update` → **19 tests OK**.
- `tools/root/n3_1100_update.sh` `b9addb93fabc800907c9f884cbca0a359394ec9713f2e7b841b04a7ab0d8d9da`;
  `tools/root/n3_1100_switch_slot1.sh` `5b7c636a6604718a7e8bd3721b23f14246e2dd3ea6e81df1c833f5f3c060eb9e`.
- `1100` OTA `/home/lenny/.hermes/cache/scratch/opencode/n3-1100-prep/ota_1100.zip`:
  223,250,405 B SHA-256 `c40895cfe999b4a621c7891a46b322f4226d8eb83e546899131076480ef4640d`;
  image `odji_ota_1100.img`: 8,388,608 B SHA-256 `3b15dbcacde4aa655430254473813ea0a14b7ddcb16f0e776f823960952ccfd0`.
- `selinux-build-n3-1100`: dmslice 42,584 B SHA-256 `2859ad451133623a4640ba3c99c0a35b19287ca3fb89886ed0b604cee7caf2f8`;
  permissive module `82114b5db4ba1a9f54942c35b72c56bf95283c002ce4427902f72a8cd5606724`;
  enforcing module `4f6efb9e79901e6afd6d976560005c451e9366505618c07efbb22d73c5c36041`.
- `1300` rollback/reflash OTA `/home/lenny/.opendji-safe/zv300/plaintext/01.00.1300/ota.zip`:
  295,949,302 B SHA-256 `1f8d9df2d967abb479fd8347cb9b5ec1d39c377b056046d8b2d36c4f61ead80e`
  (identical to `/home/lenny/.hermes/cache/scratch/opencode/n3-1300-tee/1300_2805_system.zip`).
- Host free space: 1.6 TiB (`/home/lenny` and `/tmp`).
- Existing 2026-12-25 minimal kit:
  `/home/lenny/.opendji-safe/n3-reground-20261225/dcache-live-20261225/backup/`
  (env `5dfbda19…`, boot0 `5c423178…`, boot1 `ee3a51f8…`, panic `b1dcfe03…`; image hashes verify; `--complete` fails only because the other 22 targets are absent).
- Older full kits `/home/lenny/goggles-backup/n3-20261212-full/` and
  `/home/lenny/goggles-backup/n3-20261223-n31000-boot/` are build `29024` captures and do not contain the current `1300` slot-2 system/vendor/Tinkerglass state; use them only after fresh hash comparison.

Before execution, the operator/agent should also:

1. Create an evidence directory e.g. `/home/lenny/.opendji-safe/n3-campaign-<date>/` and archive every pre/post state.
2. Confirm N3 battery is charged enough for the chosen window (last reading 54%/6982 mV/31 °C; full backup + flash need stable power; skip `1100` if margin is poor).
3. Coordinate with the Tinkerglass thread and any live hardware rigs; pause Tinkerglass sessions during reboots and preserve its `/vendor` files.
4. Snapshot and keep ready the exact `/cache/upgrade_test` trigger pair and `/data/tinkerglass/current` state before any slot switch.
5. Re-run the relevant host tests and hash checks after any tooling/artifact touch.

### Stage 1 — Reconnect, read-only preflight and fresh backups (0 reboots, 0 flashes)

On the current `1300` slot-2 boot, after N3 enumerates as `product:e3t_zv300`:

1. **Identity/mute:** confirm `e3t_zv300`, build `38448`, slot `2`, `Enforcing`; host watchdog and on-device mute loop alive; `pwm1` absent; no UI/audio action.
2. **State capture:** `getprop`, `/proc/cmdline`, mounts, `/vendor` entries + key hashes, `unrd` all keys, `mmc_utils extcsd read` `PARTITION_CONFIG`, `boot0/boot1 force_ro`, panics, `/data/dji`, `/vendor/tg_*` vs stock 14 entries, `/cache/upgrade_test` files, `/data/tinkerglass` marker, `/data/interconnect`, `/proc/sys/fs/selinux/enforce`, hooks/stage/forward/TCP 4444, radio identity and CP-NVRAM hashes, battery via approved M7/OMC path.
3. **Mirror/link preflight (critical branch):**
   Read-only as root/`dji_services`:
   `ls -la /dev/block/mirror` and `readlink -f` for all five `mirror/{system,vendor,normal,tos,scp}_2` and their `by-name` targets.
   - Expected on slot 2 from `init_part` evidence:
     `mirror/{system,vendor,normal,tos,scp}_2 -> /dev/block/mmcblk0p13/p15/p11/p9/p7`
     (same as `readlink -f /dev/block/by-name/{system,vendor,normal,tos,scp}`).
   - If all match: **`1100` Path A is eligible** (still requires explicit flash approval).
   - If any mismatch/error: **do not run the `1100` flash**; use Stage 3A only and leave `1100` pending. Do not fall back to Path B in the minimal campaign.
4. **Existing backup verification:** verify the 2026-12-25 minimal kit; take fresh minimal `env/boot0/boot1/panic` only if any changed or if the manifest is older than the current boot-state; never rely on stale `env`.
5. **Fresh full backup before writes:** before `1100`, `/vendor` mods, runtime-permissive dmslice, or persistence-arm writes, capture to host:
   - full slot/chain set: `gpt`, `env`, `boot0`, `boot1`, `panic`, `system`, `vendor`, `normal`, `tos`, `scp`, `system_2`, `vendor_2`, `normal_2`, `tos_2`, `scp_2` (full 26-target kit recommended for `safe_restore.py verify --complete`; data partitions may be snapshotted or explicitly acknowledged);
   - for the `1100` path also record the exact pre-1100 `env.img`, slot-1 partition images and `boot0` (slot-1 LK) as the restore source for optional `1000` fallback restoration;
   - verify SHA-256 and metadata (device/build/slot/boot_id); store a second copy on separate media if practical.
   - Tinkerglass `/vendor/tg_*` files and `/cache/upgrade_test` pair are included in this backup.
6. **End of preflight:** no writes; leave root ADB active and mute loop/watchdog running. Report identity/battery/approval status before Stage 2.

### Stage 2 — No-reboot/no-flash live work on `1300` slot 2 (0 reboots, 0 flashes)

Batch these into one or more bench windows while keeping the same boot; clean up fully after each volatile experiment. All are gated by their own approval/rig.

**2A — Firmware/cross-thread checks (no reboot):**

- Coverage thread: `ls -l /data/interconnect` and `getprop`/`ps`/`pidof` for `dji_glasses`, `dji_glasses_ic`, `interconnect_service`; verify the static/live finding that normal `dji_glasses` UI runs and IC UI is inactive.
- Coverage thread: runtime-Permissive `su` block-read/write check (`n3_selinux.py --target n3-1300 --build ... status/enable/disable/restore`; direct `su` test or `safe_restore.py rehearse <backup> --yes` on `panic` only, not `--auto`); backup `panic` first, restore byte-exact, finish `Enforcing`/dmslice absent; this writes the inactive p15 4 MiB slice until `restore`, so restore and verify before any flash.
- Coverage thread lower-priority static/live extras if approved: `dji_ftpd` login/status probe on port 21 (expect static 530 due missing `/etc/ftp.conf`), packaged `1100/1300` TA/TEE smoke only if a safe smoke exists, passive `dji_sdrs_agent` `0x0676`/`0x0679` observation.
- Tinkerglass PR #312: read the 1300 `dji_media_server`/MDC log confirming `zv900_app_liveview_chn` buffer size `456` (static evidence predicts 456; see ZV300 plaintext §8).
- Tinkerglass PR #334: complete file-based `sys_perf` full `tg install` if still pending; leave stock/no-root `tg adb` test for the planned stock boot in Stage 3.

**2B — SDR/analog/TX/telemetry/DVR hardware windows (no reboot):**

- Analog/video hardware session: moving-counter 5.8 GHz VTX + camera + optical/high-speed camera or photodiode; per-field trace host16/host8/ap8; `sdr-view` cadence/optical panel capture; N3-02 four-lane shielding; `1403` analyzer + passive SPI/`gate-scan`; read-only battery/thermal samples; 30-min panel soak. External rig + approval required; beep-mute first.
- TX/RF bench: POC 2.2 GPIO99 FEM half only; POC 2.1 prerequisites/measurements; POC 2.3 block-0-only 32-request gate with baseline/restore hash; POC 2.4 external. Dummy load, positive attenuator, reference receiver, verified backup and separate explicit approval; never GPIO96 without separate approval; never flash writes while RF active.
- Telemetry/codec: read-only telemetry across idle/analog/digital; codec logger active bench is already complete; SD-OS/permissive tmpfs run belongs to the optional SD-OS lane.
- DVR/BackgroundRecord: short stock BackgroundRecord start/landing with `mmcblk0p24`/`mmcblk1p3` stat deltas (explicit eMMC-wear/media approval) or SD-OS variant; analog DVR 10-min soak/playback/DAR; clean clips/settings/UI/radio after.
- `/data/dji` cleanup/audit: remove only approved old residue (dbg-Image/logs/test binaries/old locks/hooks), preserve approved helpers and document any retained items; verify DCS re-entry path.

**2C — Optional `/vendor` mod_sounds live check (no reboot):**

Requires explicit `/vendor` write approval and fresh `vendor_2` backup. Use `vendor_push.py --transport sys_perf` with `ODJI_STATE_DIR=/data/local/odji` (or approved fallback), keep `/vendor/tg_*` untouched, verify `mod loaded`, silence behavior, kill-switch, remove `mod_sounds.so`/state, remount/verify `/vendor ro` 29 entries and stock hashes. Do not fold a cold-boot `/vendor` test into the default reboot cluster.

**Stage 2 cleanup checklist:** stop daemons/listeners, remove hooks/forward, restore stock radio, remove `/data/local/odji` and test clips, ensure 0 hooks/TCP 4444 closed, `Enforcing`, `/vendor ro` 29, stock radio/UI, mute loop alive, boot_id unchanged. Record evidence.

### Stage 3 — Reboot cluster (choose 3A or 3B)

#### Stage 3A — Reboot-only minimal: perma-root cold boot + kill switch (2 reboots, 0 flashes)

Preconditions: Stage 1 fresh backup verified; Tinkerglass trigger pair backed up and removed from `/cache/upgrade_test` (or cooldown/coordination confirmed); old hooks/locks/DCS residue cleaned; no pending volatile state; battery sufficient; explicit approval for reboot + persistence hook writes.

1. **Arm:** Plant the fixed 16-hook `sys_perf` payload using the exact canonical names from `n3_rescue.py`/`boot-adb.sh` (`ktop.log.9999901..04;x=${PATH:0:1};sh ${x}data${x}dji${x}boot-adb.sh`; no trailing ` #.9999` — that suffix belongs to `sys_perf_transport.py` listener hooks, not the perma-root asset) and a unique lock file; clear `/data/dji/perma_off`; record existing `perma.log`/`perma_bootid`, `boot_id`, slot/env state.
2. **Reboot #1:** `sync`; reboot via `dji_services` (`busybox reboot -f`), not `su` `reboot`; let N3 boot stock slot 2/`1300` with no host DCS trigger. Verify new boot_id, new `perma.log` entry/boot_id, 16 hooks fired self-root, root ADB/`u:r:su:s0` present without DCS; check slot/env/EXT_CSD/`/vendor ro`/mute.
3. **Kill-switch reboot #2:** Write `/data/dji/perma_off`; reboot via `dji_services`. Verify stock boot with hooks silent and **no root ADB**; this is the clean stock/no-root window for Tinkerglass PR #334 `tg adb` (coordinate before boot; allow their host test to finish). Optionally remove the SD card for this boot to confirm card-absent stock boot (card already has `.n3-boot/DISABLED` and `/data/dji/n3sd_autoboot.off`), then reinsert.
4. **Recovery/cleanup:** Regain root via fresh-name DCS tar + sys_perf hook path; clear `/data/dji/perma_off`; remove test hooks/payload/lock/DCS files; restore Tinkerglass trigger pair from backup with original permissions; verify no hooks/DCS/forward/4444, `/vendor ro` 29, Enforcing, stock radio, boot_id final, mute alive.
5. **End state:** slot 2 active `1300`/38448, slot 1 `1000` fallback unchanged; this is the minimal reboot-only campaign ending on `1300`.

#### Stage 3B — Combined `1100` + persistence via inactive slot 1 (1 flash + 3 reboots, or 2 flashes + 3 reboots with slot-1 `1000` restore)

Only if Stage 1 mirror preflight matches Path A, fresh full backup verified, battery charged, Tinkerglass trigger backed up/removed, and explicit `1100` flash approval exists.

1. **Flash `1100` into inactive slot 1 while still on slot 2/`1300`:**
   - Push `ota_1100.zip` 223,250,405 B `c40895cf…` to `/data/odji_1100_ota.zip`; `odji_ota_1100.img` 8,388,608 B `3b15dbca…` to `/data/dji/odji_ota.img`; fresh `panic` backup 16,777,216 B `b1dcfe03…` to `/data/dji/panic_orig.img`; verify sizes/SHA on device and free space.
   - Run `sh /data/dji/n3_1100_update.sh --yes` through the `dji_services`/sys_perf transport. It checks current slot 2, all five canonical mirror aliases, bind identity, env (`boot.mode=none`, counters 0, slot2 active/bootable/successful, slot1 inactive), `EXT_CSD=0x50`, OTA/image/panic hashes, pre-marks target slot1 `bootable=0`/`successful=0`, runs the panic-mounted `update-binary`, restores panic/`force_ro=1`, verifies target active/bootable, old slot fallback `0/1/1`, target `successful=0`, and flips `EXT_CSD=0x48`.
   - On any nonzero rc/mismatch: **do not reboot**; verify script's env/bootpart rollback to slot 2 (`EXT_CSD=0x50`), restore/verify panic and `force_ro=1`, clean staging/carrier, inspect logs and abort.
2. **Reboot #1 → slot 1/`1100`:**
   - Expected: build `35808` (`ro.dji.build.version=10.00.62.25`), kernel `...ab35808`, slot1 active, slot2 `0/1/1` fallback, `PARTITION_CONFIG=0x48`, `Enforcing`, `/vendor` `ro`; verify Tinkerglass `/vendor/tg_*` absent on slot1/slot2 unchanged.
   - Root via DCS fresh-name tar; run `n3_selinux.py --target n3-1100 --build .../selinux-build-n3-1100 status/enable/disable/restore` (backup/verify; ends Enforcing, dmslice absent, slice zeroed, `/vendor` ro).
   - Run approved volatile `1100` validation (LK AP/L1C/L1C2 plaintext dump / SDR bring-up / active `pwr` block read/write/restore / packaged TA and `19/31` behavior as scoped by Phase 6 §12); keep radio restored, no `/vendor` writes, clean hooks/locks/DCS before next reboot.
   - **Fold persistence here (optional but default for minimal combined plan):** just before switching back, arm the 16 fixed perma-root hooks on shared `/blackbox`/`/data` from slot1 root, clear `perma_off`, and record pre-state. (If not folding, skip and separately budget Stage 3A's 2 reboots.)
3. **Reboot #2 → slot 2/`1300`:**
   - Verify slot2 active/bootable/successful set, slot1 active `0`, `boot.mode=none`, `force_ota=no`, counters 0, `slot_switched` absent, `mmc_utils bootpart enable 2 1`, `EXT_CSD=0x50`, sync.
   - `dji_services busybox reboot -f`; boot slot 2/`1300` build `38448`, slot1/`1100` `0/1/1` fallback; with folded persistence verify new boot_id, new `perma.log` boot_id, 16 hooks self-root, root ADB without DCS; check Tinkerglass files intact in slot2 vendor, radio/mute.
4. **Kill-switch boot #3 (if persistence folded):**
   - Set `/data/dji/perma_off`; reboot via `dji_services`. Verify hooks silent/no root ADB; use stock no-root boot for Tinkerglass PR #334 `tg adb` (and optional card-absent check); DCS fresh-name recovery; clear `perma_off`; remove hooks/payload/lock/DCS files; restore Tinkerglass trigger pair from backup; verify final state.
   - If persistence was not folded, stop after Reboot #2 and keep `/vendor`/root clean; persistence remains Stage 3A's 2 reboots.
5. **Optional restore slot-1 `1000` fallback (no reboot, +1 flash):**
   - While on slot 2/`1300` root with pre-1100 backup verified, restore inactive slot-1 partitions `system`, `vendor`, `normal`, `tos`, `scp` and slot-1 LK `boot0` from the pre-1100 backup; restore the matching pre-1100 `env` only if its active slot-2 state matches the current env (slot2 active/bootable/successful, slot1 inactive/bootable/successful), verify raw hashes and `unrd` slot show; do not reboot. If env restore is not safe/verified, either leave slot 1 at `1100` fallback (safe, 1 flash total) or schedule restoration in a later approved window.
   - End state after optional restore: slot 2 `1300`/38448 active, slot 1 `1000` fallback, matching original pre-campaign layout.
6. **End state:** slot 2 active `1300`/38448, `Enforcing`, `/vendor ro` 29, Tinkerglass files and trigger restored, root ADB/DCS path active, mute alive, `boot.mode=none`, `EXT_CSD=0x50`.

### Stage 4 — Optional independent lanes (not counted in the minimal default)

- **SD-OS cold-boot/kill/cancel/card-absent/3–5-boot stress:** one-shot `kexec -e` SD-OS cycles already have a working card payload (`499e8c61…`) and stock rollback; remaining gate needs ≥3–5 SD-OS boots with return to stock, kill/cancel and card-absent checks, `mmcblk0/stat` deltas, and optional autoboot carrier validation (which requires `/vendor` write approval and extra cold boots). Budget at least 3–5 SD-OS transitions plus return reboots; always end stock slot 2/`1300`; clean staged payload/card state.
- **N3 `1000` daemon route/soak:** +2 reboots, 0 flashes while slot 1 still has `1000` (or +2 after restoring it); run while slot 1 active, then return to slot 2/`1300`; not foldable into the `1100` flash because slot 1 is overwritten.
- **Cold-boot `/vendor` mod check:** +1 reboot if required; keep separate because Tinkerglass vendor files and `/vendor ro` restoration must be preserved.
- **Exact `0900` support:** not scheduled; no reflash needed.
- **Other devices/DSP:** separate hardware/tooling; no N3 reboot/flash credit.

## 5. Reboot/flash budget summary

| Scenario | Reboots | Flashes | End state | Notes |
|---|---:|---:|---|---|
| 0 — No-reboot/no-flash work only (Stage 1 + 2) | 0 | 0 | `1300` slot 2, slot 1 `1000` fallback | Cheapest; all read-only/volatile/bench/cleanup work |
| 1 — + persistence cold boot + kill switch (Stage 3A) | 2 | 0 | `1300` slot 2, slot 1 `1000` fallback | Stock `tg adb` window folded into kill-switch boot |
| 2 — + `1100` Path A, no persistence fold (Stage 3B steps 1–4 without kill-switch) | 2 | 1 | `1300` slot 2, slot 1 `1100` fallback | Slot 2 untouched; requires live mirror match |
| 3 — + `1100` + persistence folded (Stage 3B full) | 3 | 1 | `1300` slot 2, slot 1 `1100` fallback | Saves 1 reboot vs doing 3A separately |
| 3+restore — Scenario 3 + restore slot 1 `1000` | 3 | 2 | `1300` slot 2, slot 1 `1000` fallback | Extra flash is inactive slot 1 only; no reboot |
| Optional `1000` daemon/soak on top of Scenario 0/1 | +2 | 0 | `1300` slot 2, slot 1 `1000` | Or on top of Scenario 3+restore; not foldable with `1100` |
| Optional SD-OS stress | ≥3 return reboots + ≥3 SD-OS boot transitions (3–5 cycle gate) | 0 (one-shot) | `1300` slot 2 | Independent; autoboot carrier would require `/vendor` write/reboots |

`kexec -e` SD-OS boots are counted separately from `reboot` because each still requires a stock return reboot; both consume battery/bench time.

## 6. Approval and precondition gates

| Gate | Required before |
|---|---|
| Reconnect/identify N3 as `product:e3t_zv300`; never touch G3 | Any live action |
| Mute watchdog + on-device loop alive; `pwm1` absent | Every live action |
| Battery/charge confirmed; host free space; evidence dir ready | Backup/reboot/flash |
| Fresh minimal backup for reboot-only; fresh full slot-chain/26-target backup for flash/`/vendor`/runtime-permissive | Stage 2 writes, Stage 3 |
| Explicit approval for reboot window / persistence hook writes / kill switch | Stage 3A or 3B |
| Explicit approval + live mirror alias match (all five) + fresh backup + charge + Tinkerglass trigger snapshot | Stage 3B `1100` flash |
| Explicit `/vendor` write approval (mod_sounds/mod_syms; Tinkerglass files preserved; `/vendor ro` restored) | Stage 2C |
| Explicit runtime-Permissive/block-write test approval on `1300` (dmslice p15 slice restored) | Stage 2A coverage test |
| Explicit RF/TX bench approval + dummy load/positive attenuator/reference receiver | Stage 2B TX |
| Explicit analog/DVR/eMMC-wear approval and external rig | Stage 2B |
| Explicit approval for `/data/dji` residue cleanup; preserve approved helpers | Stage 2B |
| Tinkerglass thread coordinated/paused; trigger pair backed up and restored | Any slot switch / reboot cluster |
| Explicit SD-OS stress/card-write/autoboot approval | Stage 4 |

## 7. Failure handling and rollback

- **Mirror preflight mismatch or `1100` updater nonzero:** do not reboot; verify env/bootpart still point to slot 2 and `EXT_CSD=0x50`; verify panic/`force_ro=1`; clean staging/carrier; leave `1300` slot 2 intact; defer `1100` to a separately approved plan.
- **`1100` boot failure:** stay on slot 1 if usable; if slot 1 is unbootable, use LK fallback/slot switch to slot 2 (`env`/`mmc_utils bootpart enable 2 1`, `EXT_CSD=0x50`) or restore slot-2 from fresh backup; never touch both boot partitions; panic restore is independent.
- **Persistence cold boot fails/root absent:** boot falls back to stock; if hooks did not fire, do not loop abnormal resets (watchdog resets increment `crash_counter`); use DCS tar/Python path or physical power-cycle policy; inspect `unrd` counters/slot state; restore verified env/boot backup only with gates.
- **Kill-switch boot leaves no root:** use DCS file-server tar recovery with fresh filename and sys_perf hooks, or stock boot fallback; clear `perma_off` before removing hooks; never leave hooks armed with kill switch as the final state.
- **Tinkerglass trigger consumed:** restore exact `/cache/upgrade_test` pair from backup while root on slot 2; verify `/vendor` 29 entries and `/data/tinkerglass/current`; coordinate with Tinkerglass thread if a live session is desired.
- **Any unexpected slot/EXT_CSD/env mismatch:** stop further mutating steps; capture `unrd`, EXT_CSD, mounts, build/kernel, boot_id; do not flash; use verified backups only.

## 8. Final end-state verification checklist

Before declaring the campaign complete:

- [x] Build `38448`, `ro.dji.build.version=10.00.67.15`, slot 2 active, `androidboot.slot_suffix=2`, fresh boot_id (or documented unchanged if no reboot); kernel `...ab38448`.
- [x] Env: `boot.mode=none`, `force_ota=no`, `crash_counter=0`, `wipe_counter=0`, `bootrom_change_num=0`, `lk_log_num=0`, `slot_switched` absent; slot 2 `1/1/1`; slot 1 expected fallback `0/1/1` (`1000` build `32056` or documented `1100` choice).
- [x] `PARTITION_CONFIG=0x50`; boot0/boot1 `force_ro=1`; panic SHA-256 `b1dcfe03ac36fa62dc26a9f8d1db7908611758ff05b103604f5de634fe811dcd`; mirror links match slot 2 active mapping.
- [x] `Enforcing`; `/system` and `/vendor` `ro`; `/vendor` 29 entries with stock `build.prop` `4169a1c4…`/`default.prop` `faf80fc5…` and Tinkerglass `tg_*` intact; `/cache/upgrade_test` trigger pair restored; `/data/tinkerglass` intact; `dji.glasses_service=1` normal UI/stock radio `2ca3:1020` 5000M C5; CP-NVRAM recorded (active `za530_lite` hash at end; do not assume prior value if stock service refreshed it).
- [x] Root ADB `u:r:su:s0` reachable via documented DCS/sys_perf path; 0 hooks; no DCS/lock/export residue; no `/data/local/odji`; no adb forward/TCP 4444; no daemon; `pwm1` absent and mute loop/watchdog alive.
- [x] All evidence saved under the campaign directory; no G3/other-thread interference; git docs/tests updated if source changes.

## 9. Cross-thread firmware answers recorded during preparation

Replies were sent to the other active N3 threads; details are recorded in
[ZV300 plaintext §8](zv300-1100-1300-plaintext.md#8-live-1300-service-defaults-and-cross-thread-firmware-answers-2026-12-26) and the 2026-12-26 log.

- **N3 1300 coverage thread:** 1300 live metadata shows `dji.interconnect_service=1`, `interconnect_service` running, `dji.glasses_service=1`, normal `dji_glasses` running and IC UI inactive; `/data/interconnect` was confirmed absent on 2026-12-26. `su` block write/`rehearse panic` under runtime Permissive on `1300` passed live 2026-12-26; perma-root cold-boot self-root was attempted and failed on `1300` (§10), while the kill-switch guard was verified live. `upgrade_test` is byte-identical `0900`/`1100`/`1300`; `dji_ftpd` runs by default on `1300` with no `/etc/ftp.conf` (static login 530); packaged `1300` TAs have not had a live TA/TEE smoke; `dji_sdrs_agent` `0x0676`/`0x0679` strings are mapped for optional passive capture. Their desired end state matches this schedule.
- **N3 Tinkerglass thread:** PR #312 static evidence says `1300` uses the same `app_liveview_pipe.json` and byte-identical `libOmxMdcSenderSink.so` as `0900`/`1100`, whose AVC sender constructor sets `buffer_size=456`; live log confirmation is still desirable but no static evidence of a change to `816`. PR #334 full flat install/stock `tg adb` can be scheduled on N3 return; the stock no-root kill-switch boot is the natural window for `tg adb`, with DCS tar root recovery known on `1300`; Tinkerglass `/vendor` files and trigger must be preserved/restored as described above.
- **C920 live-view thread:** contacted for firmware-specific tasks; no reply had arrived at write time. Any follow-up that concerns N3 camera/USB-host/OTG belongs in the Stage 2 no-reboot hardware gate; G2/G3 work is outside this N3 schedule.

### Evidence labels

- **LIVE:** last N3 audit, backups, codec/SDR/telemetry runs and slot round trips listed in the linked findings.
- **STATIC/HOST:** cross-thread binary/string analysis, host tests (19 `n3_1100_update` tests OK), hash verification and this schedule.
- **PLAN/HYPOTHESIS → resolved live 2026-12-26 where executed:** mirror Path A, runtime-Permissive `su` block write on `1300`, `1100` live behavior, kill-switch guard and slot-1 `1000` restore were exercised; perma-root cold boot gave a scoped **negative** result on `1300` (§10), and blocked hardware/rig lanes remain untested.


## 10. Execution record (LIVE, 2026-12-26)

| Field | Value |
|---|---|
| Device / start | N3 `e3t_zv300` build `38448` (`10.00.67.15`) slot 2 active `1/1/1`, slot 1 `1000` fallback `0/1/1`, `Enforcing`, `/vendor` ro 29 (15 `tg_*`), `boot_id` `9f422fb8-84d2-4cbe-a971-1e86372271e0`; G2 transport 33 untouched |
| Evidence | `/home/lenny/.opendji-safe/n3-workplan-20261226/` (`01`–`54-*`, `backup/` fresh 21-partition kit, logs `16-1100-*`, SELinux logs `04`–`09`, `20`–`25`, `42`–`50`) |

**Stage 2A (`1300`, no reboot/flash):** `/data/interconnect` absent confirmed; runtime-Permissive `su` block write via `n3_selinux.py --target n3-1300` + `safe_restore.py rehearse ... --partitions panic --yes` passed (`WRITE PATH VERIFIED`, panic `b1dcfe03…` read back, final `Enforcing`/dmslice absent, boot_id unchanged, mute alive). Tinkerglass PR #312 live log confirmation was not captured; PR #334 full install/stock `tg adb` was not run (no reply/task from the Tinkerglass thread); C920 thread had no firmware-specific tasks. External SDR/analog/TX/DVR/BackgroundRecord lanes were not run because no rigs/hardware approvals were attached.

**Stage 3B (`1100` Path A + live closure):** fresh pre-1100 backup verified (`21` partitions, 1.8 GiB, SHA-256 manifest; `env fc4e6ac6…`, `boot0 695ecd41…`, `boot1 ee3a51f8…`, `panic b1dcfe03…`, `system 266d9214…`, `vendor 248c637b…`, `system_2 6a184e53…`, `vendor_2 7398f36b…`). All five live mirror aliases matched inactive slot 1 (`mirror/*_2` → `p13/p15/p11/p9/p7`). The original `n3_1100_update.sh` failed before any write with `awk: not found`; the live run used a copy with `/system/xbin/busybox awk` (SHA-256 `5803dda7…`), and the repo script now uses `"$BUSYBOX" awk` with the host mock updated (19 tests OK). Path A ran through `dji_services` sys_perf shell with `rc=0`: slot-1 `system/vendor/normal/tos/scp` + boot0 written/verified, target `active/bootable=1`, old slot 2 `0/1/1`, `EXT_CSD=0x48`, panic `b1dcfe03…`, `force_ro=1/1`, staging removed. Slot 1/`1100` booted: build `35808`, fw `10.00.62.25`, `boot_id` `0d7d38c4-282e-4664-9318-281ac8236682`, root ADB `u:r:su:s0`, `/vendor` p15 `ro` 14 entries, `Enforcing`. Full `n3_selinux.py --target n3-1100 --build .../selinux-build-n3-1100` closure passed: status `Enforcing`/dmslice absent → enable `Permissive` → disable `Enforcing` → restore (inactive p16 slice zeroed/verified, dmslice removed) → final `Enforcing`/dmslice absent; slot 1 `1/1/1`, slot 2 `0/1/1`, `EXT_CSD=0x48`, panic intact, `force_ro=1/1`. Active `za530_lite` CP-NVRAM md5 on the 1100 boot was `fbec5604f06d280626eb5e787d636b95` (1300 start `8fc140d6…`); inactive `wa020` stayed `1b66394c…`.

**Return to `1300` + persistence:** switched env active slot + `mmc_utils bootpart enable 2 1` → `EXT_CSD=0x50`, rebooted to slot 2/`1300` (`boot_id` `9b0c9c8e-15fc-429d-92bd-67a79713d5ff`), root ADB via DCS, mute intact. A first arm attempt proved the trailing ` #.9999` variant belongs to transport listener hooks and did not fire the perma-root asset; canonical no-suffix hooks were then armed in all four dirs and the unit was cold-booted (`dji_services busybox reboot -f`). **Perma-root cold boot failed on `1300`:** ADB never appeared after ~1000 s, `perma.log` had no entry for the new boot `c745904c-4338-4e92-b35b-3f51799fa6ae`. Live inspection after DCS recovery (`odji_1300r28.tar`) showed active `sys_perf` dir `3` (`cur_flight_is_3`, `emmc_index=3`) cleared at boot, previous dir `2` packed into `log.tar.gz` (containing the four boot-adb hook entries), and dirs `0/1` hooks retained but never executed; this is a scoped negative for this `1300` boot state and qualifies the 2026-12-08 `0900` cold-boot result. Kill-switch guard was verified live on the recovered boot without another reboot: with `/data/dji/perma_off` present, armed hooks logged `disabled by /data/dji/perma_off` within 42 s, `perma_bootid` stayed at the previous boot id, and no `usb_switched_<bootid>` marker was created; hooks/`perma_off` were then removed. A cold-boot kill-switch test could not be separated from the failed cold-boot hook execution; the stock no-root `tg adb` window was therefore not exercised.

**Slot-1 `1000` restore + cleanup:** on slot 2/`1300` root, runtime Permissive was enabled with the `n3-1300` SELinux tool, then `safe_restore.py restore` wrote and verified inactive slot-1 `system` (`266d9214…`), `vendor` (`248c637b…`), `normal` (`1598ca9b…`), `tos` (`575b1433…`), `scp` (`9c2dac61…`) and `boot0` (`695ecd41…`) from the pre-1100 backup; `boot1` stayed `ee3a51f8…`. Because overwriting `vendor` had zeroed the SELinux inactive slice, `disable` reported image-not-found; dmslice+image were re-staged, the enforcing module loaded `Enforcing`, and `restore` zeroed/verified the slice and removed dmslice. Final SELinux status: `Enforcing` both domains, dmslice absent. `env` was left in its live state (slot 2 `1/1/1`, slot 1 `0/1/1`, `boot.mode=none`, `force_ota=no`, counters 0, `slot_switched` absent; pre-1100 env byte image not rewritten). Cleanup removed all hooks, our DCS tars (`odji_1300r26/27/28.tar`) from `/data/export/exported` and `exist`, `/cache/bootarea.img`, `/data/local/tmp/odji_manual_*1100*` logs, adb forwards and the TCP 4444 listener; old unrelated `/data/dji` and `/data/local/tmp/odji` (2026-12-23) residue was preserved. Tinkerglass files were unchanged: `/vendor` 29 entries (15 `tg_*`, stock `build.prop 4169a1c4…`, `default.prop faf80fc5…`), `/cache/upgrade_test/tgtest_c3 6dcc7ca7…`, `tgtest_c4 7c56bc97…`, empty `upgrade_info`/`upgrade_info_temp`, `/data/tinkerglass/current` intact.

**Final verified state:** build `38448`, `10.00.67.15`, slot 2, `boot_id` `c745904c-4338-4e92-b35b-3f51799fa6ae`, `Enforcing`, `/vendor` p16 `ro` 29 entries; slot 2 `1/1/1`, slot 1 `0/1/1`, `boot.mode=none`, `force_ota=no`, `EXT_CSD=0x50`, `force_ro=1/1`, panic `b1dcfe03…`; root ADB `u:r:su:s0` (transport 40 at capture), DCS path proven, `hooks=0`, `odji_adb_lock*`/`l_1300r2*`=0, `dcs_export=0`, no adb forward, no TCP 4444 LISTEN, `perma_off` absent; `pwm1` absent, on-device mute loop alive (`pid 9739`) and host watchdog alive (`pid 2002842`); pigeon `za530_lite`, active CP-NVRAM md5 `4e32e7ebb21cad8ebd6c0c7a2824ae02`, inactive `wa020` `1b66394ca10c27ff8c807bfdc34e2ecb`.

**Not run / blocked:** TX/RF, analog/optical/1403 analyzer, DVR/BackgroundRecord live tests (no external rigs/hardware approvals); `1100` LK plaintext/SDR bring-up/active `pwr`/packaged-TA checks (no host UART `/dev/ttyUSB*`/`ttyACM*` and no validated 1100 hook/radio profile); SD-OS 3–5 boot stress/autoboot carrier (optional lane, extra reboots/card writes); Tinkerglass PR #312 live log and PR #334 full install/stock `tg adb` (no live task from that thread); cold-boot kill-switch validation (perma-root hooks did not auto-execute on `1300` cold boot).
