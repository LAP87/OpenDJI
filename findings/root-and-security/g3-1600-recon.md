# Goggles 3 `fw 01.00.1600` Recon: Session Root Works, Dead ACM, Live DUSS Shell

**Confirmed live (Goggles 3 `e3t_zv902`, fw `01.00.1600`, fresh unrooted retail unit, 2026-12-07, Linux host):**

1. **DUML ADB-enable backdoor survives `1600` (composition switch intact):**
   `tools/root/adb_enable.py --send --yes` scans `0x60..0x64` with ACK replies;
   `0x64` is the command that triggers the enable (per toolya's `contract.rs`,
   empirically corrected for `1600`), and the resulting USB re-enumeration surfaces as a
   disconnect during the following `0x65` send — externally the same signature the repo
   documented on `1400` (`0x60..0x64` ACKs, disconnect on `0x65`). Note `0x65` itself is
   inert on `1600`; the `cmd_id` is not statically isolable, so the scan remains
   necessary. The unit re-enumerates in the
   `acm,adb` composition: `MI_00` ACM (`class 2 / subclass 2 / protocol 1`, AT-commands
   v.25ter + CDC data) and `MI_02` ADB (`ff/42/01`, EP `0x02/0x83`).
2. **Session ADB root works end-to-end on `1600`** (`adb shell id` → `uid=0(root) …
   context=u:r:su:s0`, build `38460`, `userdebug`/`test-keys` — same build flavor as the
   `1400` unit at build `32055`). After the enable scan and re-enumeration, `adb` connects
   with no on-device confirmation.
   - **Test-harness gotchas that can fake a brick wall (documented so nobody repeats
     them):** (a) the goggles present the AOSP placeholder serial `987654321ABCDEF` in the
     `acm,adb` composition — a co-attached consumer Android device (a Samsung phone with
     its own pending `unauthorized` dialog) is easily misattributed to the goggles;
     (b) on an unprivileged-LXC test host without a `udev` rule, the re-enumerated node
     keeps mode `660` and `adb` reports `no permissions` for the goggles — install a host
     udev rule (`SUBSYSTEM=="usb", ATTRS{idVendor}=="2ca3", MODE="0666"`) before
     concluding anything about adbd auth. Neither is a `1600` security change.
3. **ACM `MI_00` is mute (no listener):** with DTR held up for the whole session, passive
   listening, `AT\r\n`, and valid DUML v1 frames (`00/01` get-version to `0xBC`, `00/00`
   heartbeat to `0x1C`) at both `115200` and `921600` produced zero bytes in either
   direction. The interface enumerates but nothing answers on it in the `acm,adb`
   composition.
4. **Power-cycle restores the stock composition** (`rndis,mass_storage,bulk` + vendor-bulk
   DUML `MI_04`) — same as documented for `1400`.
5. **Stock DUML read access fully works:** `00/01` sweep answers on `0xBC` (`zv902 gl
   Ver.04`), `0x3C` (same), `0x1C` (`WM150 GL`), `0x1F` (`zv902 gl Ver.A`), `0x9C` (zeros),
   and `0x5C` → `0xe0` on `00/01` (matches N3 behavior). `00/4F` identity-XML chunk pull
   completes (24 chunks).
6. **Identity XML (`00/4F`) content for `fw 01.00.1600`:**
   - `firmware formal="01.00.1600"`, `antirollback="0"`, `enforce="0"`,
     `enforce_ext="cn:0"` — the documented N3-style downgrade mechanism is therefore not
     anti-rollback blocked (Assistant-2 downgrade to `1400` is plausible but untested on
     G3).
   - CPLD module `2803` `v22.11.11.52` — **identical to fw `1400`** (no CPLD change).
   - E3T module `2805` `v10.00.67.17` (fw `1400` shipped `v10.00.67.15`), size
     `288,007,328 B`, `com_prama1="0x1c01"`.
   - GESK module `1403` `v48.00.00.84` (`zv902_1403_v48.00.00.84_20260114.ar0.pro.fw.sig`).
7. **`duss_event_shell` (`00/89` → replies + `00/8a` pushes) is fully live on `1600`** with
   the same host mapping as `1400`/N3 (`0xBC → 0x1c05`, `0x3C → 0x1c01`, `0x8E → 0x0e04`):
   - `dump` → `dump started`, then the MB route table (Default + Strategy tables,
     `mb_client_obj host_id=0x1c05`) streams back as `00/8a` frames (`802 B` chunks,
     `1,760 B` total).
   - `ping <arg>` → `ping uses host:0x1c05 start!` + per-run ping statistics via `00/8a`.
   - `msg_send host_id=0x1c05 cmd_set=0x0 cmd_id=0x1` → `msg send uses host:0x1c05 start!`,
     `resp_msg` push, and `-1007 Fail for no enough resource` — the same "no route" code
     as documented for on-device `dji_mb_ctrl`, i.e. the msg-bus injection machinery works
     and only the route-key vocabulary (device-side `dji.json`) remains to be mapped.
   - `stat --show` → `stat uses host:0x1c05 needs more args!`; `stat --show 0x1c05` →
     `can't recognize stat type` — the N3 `--show|--reset` vocabulary does not apply
     unchanged on `1600`; the accepted type names are unknown.
   - `help` → `0xe0`; bare `route_control` → `0xe3`; bare `log` → needs args.
   - Periodic `00/81` identity pushes (`ZV902` …) continue throughout shell sessions.
   - Shell replies use a `[status u16][ascii]` payload prefix (`0000`/`0001` observed;
     `0xe0`/`0xe3` appear alone for unknown-command / argument errors).
8. **The full volatile Sparrow2 SDR stack runs on `1600` with zero porting** (same
   session, stock die images): `odji_analog_start.sh` → `s2_ap_bringup.py` auto-detected
   `e3t_zv902`, the **`expected_omc` guard accepted the die's AP image** (`0x894` =
   `0x0000a625`, i.e. the `TARGET_G3_1400` profile applies to the `1600` die without any
   changes), Band 4 patches and
   `s2_ap_hook_g3.bin` (`0x00051000`) injected, BootROM → `brload` → LK chain live, and
   post-`dji.sdrs_agent_service` restart the hook answered **`PONG`** over
   `usb0bulk10` (`dump_dst=0x731d8000`, `rxdfetop=0xc4680000`). `s2_sdr_daemon` deployed to
   `/data/local/tmp` came online (`die=Sparrow2-USB3-5G`, `air_sw=s2-ap-hook-b4`) and
   completed a 47-channel 5.8 GHz hardware scan (`temp_c=42`, `scan_mask` populated).
   Die USB: `2ca3:1020` at `5000M`. Everything volatile: `--stop` / power-cycle restores
   stock.
9. **Live over-the-air analog FPV video decode on `1600`** (same session, real analog
   VTX): the 68-channel scan found the VTX (`best=R3(5732MHz -38dBm)`), `set-mode analog
   band R ch 3 freq 5732` locked (`link=1`), and the integrated FM-CVBS demodulator decoded
   **905 fields** into `sdr-canvas.bin` (two pulled frames 3 s apart differ in 93.6% of
   pixels — live motion, not a frozen image). Measured on-device decode rate:
   **~4 fields/s** on the E3T Cortex-A53 (vs `242 fps` on the x86 host suite) —
   functional but not yet smooth FPV; NEON/LUT atan2, `bw=3` (7.68 MSPS), and skipping
   FFT/waterfall rendering while H-sync-locked are the identified optimization levers.
10. **`set-mode digital` (CMD_RESTORE_DIGITAL) verified live on `1600`:** switching back
    released the analog lock (`link=0`, `signal_db=-110`) without a die reboot, returning
    the stock O4 scan registers in <100 ms with the hook still resident; switching to
    `set-mode analog` again re-locked (`link=1`, `-38 dBm`) within seconds.
11. **First-ever on-device visual verification of the ODJI UI stack** (previously scoped
    "untested" in the findings even for `1400`): after building the mods with the Docker
    NDK image (`opendji-mods-builder`, bionic API 28) and the standard M1 session
    injection (stop init's `dji_glasses`, relaunch with
    `LD_PRELOAD=libodji_loader.so` from the root shell), the stock UI came up with the
    injected **ODJI sidebar row visible**, and `mod_sdr_view.so` rendered the live SDR
    canvas on the goggles display (spectrum/waterfall/bars view visually
    confirmed on the display). The
    analog menu could be opened and its `set-mode digital` action demonstrably reached
    the daemon (link dropped and later re-locked via `analog.cmd`).
    - Observed on `1600` (backlog items for `mods/`): the relaunched UI froze once after
      in-menu clicking (trigger not isolated; freeze-then-restart), decode rate while the
      modded UI runs dropped from ~4 to ~2–3 fields/s (E3T CPU shared with UI rendering),
      and with marginal H-sync (`-66 dBm`) the canvas stays in the FFT/waterfall fallback
      rather than showing decoded video — bring the VTX closer (at `-38 dBm` the lock
      was solid).
12. **Decoded analog FPV video visibly presented on the goggles display (session finale):**
    with the VTX powered, the drone's camera picture — including the VTX's own OSD
    overlay — was visible on the display, rendered by `mod_sdr_view.so`, alternating
    with the FFT/waterfall fallback as the marginal H-sync (`-66 dBm`) dropped in and
    out; the picture was blurred with artifacts at that SNR. This closes the previously
    untested scope (visual on-device presentation) on `fw 1600`: the full chain
    `Sparrow2 RXDFE → I/Q over usb0bulk10 → fm_cvbs_demod on E3T → sdr-canvas.bin →
    mod_sdr_view in dji_glasses` is now visually verified end-to-end. Concrete next
    contributions identified: mode hysteresis in `s2_sdr_daemon.c` (hold video mode N
    frames after lock, fall back only after M misses) and demodulator throughput work
    (NEON/LUT atan2, `bw=3`, skip FFT render while locked) toward smooth ~60 fields/s.
    - Two `field_daemon.py` defects found on first-ever injection (patched in-tree):
      a `ValueError` on the missing `loader.log` before the very first injection (the
      shell's redirection error leaks into adb stdout; `2>/dev/null` does not catch it),
      and the crash leaves the init UI stopped with the daemon waiting for a stock UI
      that never comes — the injection should be restart-safe.

---

## 1. Impact on the G3 `1600` SDR / root port

| Layer | Status on `1600` | Consequence |
|---|---|---|
| DUML protocol + ADB-enable backdoor | ✅ live | Composition switch works; DUML research channel unaffected by the fw bump. |
| Session ADB root (`adb_enable.py`) | ✅ live (`uid=0 su:s0`, build `38460` userdebug/test-keys) | The SDR stack (`s2_sdr_daemon` deploy, `mods/`, LK bringup via on-device shell) is driveable on `1600` (point 8). |
| `MI_00` ACM serial | ❌ dead (no listener) | No service answers on the port in the `acm,adb` composition. |
| `duss_event_shell` + `msg_send` | ✅ live | Primary protocol-level research channel for `1600`: route discovery, internal-agent queries, log control — no binary offsets required. |
| Sparrow2 SDR stack (`TARGET_G3_1400` profile) | ✅ live, zero porting | `expected_omc` guard passes, hook + daemon + 47-ch scan run on `1600`. Only the UI mods (NDK build) remain to exercise the on-screen analog view. |
| Downgrade to `1400` | unnecessary for root or SDR | `antirollback="0"`, `enforce="0"` in the `1600` identity XML; kept on record only as a fallback (mechanism documented for N3). |

## 2. Tooling Fixes Required on `1600` (live-verified)

The `fw 1600` unit (build `38460`) exposed three `safe_restore.py`/environment defects
that earlier firmware or test setups masked — all fixed in-tree:

1. **toybox `dd` rejects `bs=4M`** ("illegal number"): a default backup silently wrote
   36 B `dd` error texts instead of images. Fix: numeric `bs=4096` in all three `dd`
   invocations.
2. **toybox `dd` disables `conv` options** ("dd: conv option disabled"): the restore path
   `dd … conv=fsync` would fail on `1600`. Fix: plain `dd` + the existing trailing
   `sync; rm`.
3. **This adbd merges stderr into `exec-out`**: toybox's records summary (with variable
   timing text) is appended to every streamed image, making double-read hashes
   non-deterministic. Fix: `2>/dev/null` on the two *read* `dd` paths (the write path
   deliberately keeps stderr — its records line is the success check).

Also fixed (repo hygiene): `sdr/` + `mods/` shell scripts were tracked without the
executable bit (they abort under `set -e` when invoked as `./build.sh`).

**Not yet fixed (open tooling gap):** `odji_analog_start.sh` / `s2_ap_bringup.py` assume
`/data/local/tmp/die_probe` already exists on the device and fail on a fresh deploy with
`/system/bin/sh: /data/local/tmp/die_probe: not found` (after already having pulsed
`gpio0`, leaving the die in BootROM). Push `sdr/die-usb/die_probe` to the device before
the first bringup until the launcher deploys it itself.

Backup sanity: 14 critical partitions (~184 MiB raw) compress to ~3.3 MiB because the
small firmware blobs (boot0/boot1 ≈ 682 KB, tos ≈ 514 KB, scp ≈ 96 KB, env ≈ 13 KB) sit
in zero-padded fixed-size partitions; per-partition SHA-256 is double-read-verified and
A/B pairs hash differently, as expected.

**Live-written partitions discovered via `verify --live`:** `cali` and `cali_raw1` are
actively rewritten by the stock radio stack (a `dji.sdrs_agent_service` restart flushed
updated calibration — 16,887 B of 16 MiB on `cali`, 10 B on `cali_raw1`, within ~10 min
of radio activity). A `verify --live` that reports DIFFERS on `cali`/`cali_raw1` after
radio use is therefore **not** a backup integrity failure; re-run
`backup --partitions cali cali_raw1` to refresh them before archiving.

## 3. Open Questions (scoped, next steps)

- Sparrow2 die image parity with `1400` is **answered**: the live `expected_omc` guard
  pass (`0x894 = 0x0000a625`), identical image sizes, hook `PONG`, and the daemon scan
  confirm the **`TARGET_G3_1400` profile works on `1600` without changes** (a full
  image SHA-256 comparison against a `1400` dump was not performed). E3T-side changes
  (`67.15 → 67.17`) do not touch the radio.
- `stat` type vocabulary, `log` / `route_control` / `capture` argument formats on `1600`.
- `msg_send` route keys for internal agents (`dji.json` on-device; partial route tables
  already visible via `dump`).
- Update `tools/root/adb_enable.py` / docs to disambiguate the goggles' placeholder ADB
  serial (`987654321ABCDEF`) from co-attached Android devices, and to require a host udev
  rule before diagnosing adbd auth.
