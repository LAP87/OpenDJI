# O4 Air Unit / O4 Air Unit Pro — bench and drone test plan

**Status:** preparation for owned-hardware tests. The O4 Air Unit (`ZA530_LITE`)
path below is backed by the live/static findings in
[`o4-air-unit-hardware.md`](o4-air-unit-hardware.md) (fw `01.00.0400`, build
`29696`). The O4 Air Unit Pro (`za530_pro` / `za5305`) is **unverified here**:
treat every Pro address, pin, partition and firmware claim as a test question,
not a fact. See also [`o4-tdd-and-baseband.md`](o4-tdd-and-baseband.md),
[`sdr2-dt501-hardware.md`](sdr2-dt501-hardware.md) and the older
[`../root-and-security/o4-airunit-attack-plan.md`](../root-and-security/o4-airunit-attack-plan.md).
Extended scope (Motion 3 / RC-N3, G3 non-binding aircraft, O4+/Avata 360):
[`scope-additions.md`](scope-additions.md).

Tools: [`tools/o4/`](../../tools/o4/README.md) (`o4_identify.py`,
`o4_adb_enable.py`, `o4_recon.py`) and the existing
[`tools/duml/`](../../tools/duml/README.md) client. Scope/hygiene rules:
[`CONTRIBUTING.md`](../../CONTRIBUTING.md) and
[`findings/root-and-security/README.md`](../root-and-security/README.md).

---

## 1. Deep dive — what the merged findings change

### 1.1 O4 Air Unit (`e3t_za530`, build `29696`)

| Surface | Fact to carry into the test |
|---|---|
| Host | E3T, 4× Cortex-A55, 1 GiB DDR (373 MiB Linux), 32 GiB eMMC, Android 9 `userdebug` / `test-keys`, `ro.debuggable=1` |
| Firmware | `01.00.0400` / internal `10.00.17.07` / build `29696`; kernel `5.4.123-rt59`, `CONFIG_KALLSYMS_ALL=n`; active slot 1, A/B slots byte-identical |
| Partitions | 23 GPT partitions, including `reserve` and without the goggles' `meta_raw`/`upgrade`; `/system` dm-verity mode 2, `/vendor` raw ext4; `antirollback=1`; toybox `dd` needs numeric `bs` |
| USB | `2ca3:0020`, `iProduct` `O4-<serial>`, `iSerial` `123456789ABCDEF` (shared default); stock `rndis,mass_storage,bulk,acm`; DUML on iface 4 (`0x04`/`0x85`); stock RNDIS inert |
| DUML map | `network:0=0x07`, `blackbox:0=0x1D`, `ve_air=0x48` broadcasts 1 Hz to `0x2a`; `07/60..6F` silent (no G3 `07/64` personality switch) |
| Root | `19/31` `dji_blackbox` ext handler at `dst 0x1D` from `src 0x0A` (not `0x2A`), **unfiltered** on `29696`; runs as `uid 0` (plain `root`, not `dji_services`) |
| ADB | `adbd` ships disabled; `service.adb.root=1` + `sys.usb.config rndis,mass_storage,bulk,acm,adb` starts it as `u:r:su:s0`; runtime-only, reverts on power cycle; only artifact is `/data/dji/boot-adb.sh` |
| SELinux | enforcing; `su:s0` denied `/dev/bus/usb`, `/proc`, `dmesg`, `/sys/fs/selinux/enforce`; permissive via `devmem 0x11c5999` (`0x11c5998` reads `0x01000100`) **only on build 29696**; stop `dji_sdrs_agent` first or it reverts the byte |
| Sparrow2 die | powered down on USB tether; reset `gpio1`, `sys_power gpio89`, `fem_power gpio2`; LK `P4DKF_LOCAL` on `/dev/ttyS5` is **output-only**; BootROM `2ca3:0040` on bus 1, LK fastboot `2ca3:d00d`; internal 11-interface endpoint map shared with G3 |
| Modem firmware | `/vendor/modem_firmware/sparrow2/` containers product ID `0xb10000`; AP `scp`/`tos`/`normal` product ID `0xb20000`, keyed separately; per-unit KEK table at `0x611149a8`; keyless copy door and populated-slot behavior documented |
| Core diffs vs G3 | AP is pure USB Device (no xHCI/AOA/GFSK `UART4`) and adds `EXT_FC_MGR`, `CRASH_RECOVERY`, `ENH_PAIR`, P2MP/topology, RMC, FWD, temperature; CP has +56 % functions with `CP2` offload (HLC/AMT/RRM); L1C TXDFE descriptor/Doorbell/init functions are byte-exact with 2024 G3 |
| Drone interface | 3-in-1 cable exposes FC `SBUS` / MSP DisplayPort on Sparrow2 UART1/UART3 (`EXT_FC_MGR` on Sparrow2 AP); WLM ↔ Sparrow2 on UART4; air unit is **not USB-powered** |

### 1.2 Sibling reference — SDR 2 receiver (`eagle4_dt501`)

The same merged PR documents an Eagle4 DT501 RX (fw `01.03.06.03`, build
`35728`). It is a useful contrast, **not** an O4 template: stock UVC touchscreen
mode gives `2ca3:0023` (`uvc,uac1,adb`) with `adbd --root_seclabel=u:r:su:s0`;
SELinux permissive uses a `dji_blackbox_v2` FIFO → `sel_services` →
`core_pattern` helper chain because `/dev/mem` is `STRICT_DEVMEM`; its LK
console is interactive on `/dev/ttyS3`; slot A and slot B carry distinct
`dt501_rx` / `dt501_tx` modem builds. Do not copy its ADB or SELinux sequence
to the O4 Air Unit.

### 1.3 TDD / baseband answers already on paper

- Master baseband clock `122.88 MHz`; TDD modes `0` (1 ms RC), `1` (1 ms),
  `2` (2.5 ms standard O4), `4` (5 ms extended), `8` (5 ms UL-heavy), with
  `MIN_TA` guards and the 2026 CP policy dispatcher.
- `E_DJI_BW 0..9`: `7 = 60 MHz` (3584 SC @ 15 kHz / 1792 @ 30 kHz),
  `8 = 80 MHz`, `9 = 100 MHz`. This is the static answer to the old
  `60/80 MHz` open question; the air/goggles negotiation itself is still an
  open live test. Goggles L1C table stops at `bw_code 6` (~40 MHz), so a link
  test may need both ends.
- `CP2` capability ids: `za530_pro = 0xbc01/0x1bc01`,
  `za530_lite = 0xbe01/0x1be01` (G3 `0x8cc1`, N3 `0xa8c1`).
- Wire framing references: `BULKMT_V2`, `6D` liveview slice header,
  `0xFEEDFACE` AP↔CP local command header, DA outer frames (`0x64f5..0x64f8`).

### 1.4 What is still unknown (especially for the Pro)

- O4 Air Unit Pro: USB `iProduct`, DUML destination (does `0x1D` hold?),
  `19/31` filter state, ADB composition, build/antirollback, partition table,
  SELinux `selinux_state` address, modem pins (`gpio1`/`89`/`2` or other),
  LK console behavior, KEK table/container addresses. **Local-reference
  update (EXTERNAL, 2026-12-25):** the bundled `dji-goggles3-display-unit` kit
  reports `iProduct` `O4 Pro-<serial>`, engine/module `za5305`/`ZA5305_E3T`,
  the same `2ca3:0020` composition/interfaces/DUML pipe as the Lite,
  `antirollback=2`, and cfg.sig names for `01.00.0600`/`01.00.0700`; these are
  prior third-party measurements, not OpenDJI live verification. See the
  [cross-device static audit](../firmware/cross-device-static-audit.md#2-o4-air-unit--pro-and-sdr-transmission-2-dt501).
- Whether the `60/80/100 MHz` codes are reachable in stock O4 link negotiation
  or only in the air-side `l1c` tables.
- Whether any AP-side hook can reach the air unit's radio die without an
  interactive LK console (`/dev/ttyS5` is output-only); the keyless copy door is
  a read mechanism, not a convenient console.
- Whether TXDFE parity is enough for analog/custom waveforms; no live TX has
  been demonstrated on O4, and the CP owns airtime/power scheduling.
- Whether the Pro's microSD/camera/encoder pipeline differs from the Lite;
  both share `OV48B2Q`/`IMX581` camera configs in the Lite image, but the Pro
  image is not measured here.

---

## 2. Bench and drone setup

### 2.1 Hardware and power

- Two drones: O4 Air Unit (Lite) and O4 Air Unit Pro mounted as intended,
  with their cameras and flight controllers.
- **Props off and motors inhibited** for every desk test. Do not arm; do not
  run Betaflight motor tests with the unit attached. For field tests, only
  after all bench phases pass and the unit is back on stock firmware/state.
- Power the air unit through the drone's 3-in-1 cable / bench supply:
  Air Unit DC `3.7–13.2 V`, Pro `7.4–26.4 V`. USB-C is **setup/data only** and
  does not power the unit. Verify voltage before plugging USB-C into the host.
- USB-C data cable to host. O4 stock RNDIS is inert; USB ADB is the control
  path after activation.
- Host: Python 3 + `pyusb` (`pip install pyusb`), `adb`, udev rule or root for
  `2ca3`. The O4 units share `2ca3:0020` and the default serial with goggles;
  select by `iProduct` prefix (`O4`) or `--bus/--addr`.
- For any RF/analog experiment later: dummy load/attenuator, lowest power,
  no shared-spectrum live runs. Never carry an experimental TX configuration
  on a flying drone.

### 2.2 Recording baseline (before touching anything)

Record on the host, not in the repo: USB descriptors, `iProduct`, `iSerial`
(keep private), firmware/build strings, `lsusb -v`, `dmesg`, and the output of
the read-only identification tool below. Never commit serials, keys, firmware
images or logs ([`CONTRIBUTING.md`](../../CONTRIBUTING.md)).

---

## 3. Test phases

### Phase 0 — Safety gate

- [ ] Props removed / motors disabled; drone cannot arm.
- [ ] Correct power source and voltage for Lite vs Pro.
- [ ] Host can see the unit; host backup directory has free space.
- [ ] No other DJI device with the same PID/serial is being targeted by
      mistake (use `--bus/--addr` or unplug goggles).
- [ ] Read §6 (stop conditions) and §7 (O4 Pro unknowns) before proceeding.

### Phase 1 — Read-only identification (no root, no writes)

```sh
python3 tools/o4/o4_identify.py
python3 tools/o4/o4_identify.py --sweep --timeout 0.2 --listen 3
python3 tools/o4/o4_identify.py --xml --xml-out /tmp/o4-identity.xml
```

- Lite pass: `iProduct` starts `O4-`; `00/01` answers populate the air host
  map; 1 Hz beacon from `0x48` → `0x2a` is visible; `07/60..6F` is silent.
- Pro pass: record exact `iProduct`, all answering host ids, identity XML
  (if served), and whether any host differs from Lite.
- Save a redacted transcript (hash serials, no raw serials in repo).
- **Stop** if the selected product is not `O4*`; fix selection first.

### Phase 2 — Session root probe and ADB

Dry-run first:

```sh
python3 tools/duml/exp_blackbox_rce.py --dst 0x1D --src 0x0A --probe
python3 tools/o4/o4_adb_enable.py
python3 tools/o4/o4_adb_enable.py --probe-only --send --yes
```

Expected probe reply: `e8` (shell ran, `grep` missed) or `00` (rc 0). `e0` =
no handler / wrong destination; `d6` = filtered; `d7` = busy. Stop on anything
other than `e8`/`00` and record it.

Then activate session ADB:

```sh
python3 tools/o4/o4_adb_enable.py --send --yes
adb devices -l
adb shell 'id; getprop sys.usb.state; getprop init.svc.adbd'
```

Pass criteria: `id` shows `uid=0(root)` and `context=u:r:su:s0`;
`sys.usb.state` contains `adb`; `init.svc.adbd=running`. The DUML/USB link
drops and returns after ~15 s; if the gadget is stuck, power-cycle the drone
/ air unit (the composition reverts to stock).

Notes: only `src=0x0A` is answered by the Lite blackbox handler; `0x2A`
times out. The planted script is `/data/dji/boot-adb.sh` (inert after reboot);
no partition or `/system` write occurs.

### Phase 3 — Read-only recon and verified backup

```sh
python3 tools/o4/o4_recon.py --out ~/o4-recon/lite-$(date +%Y%m%d)
```

This captures selected properties, kernel/cmdline, `/proc/partitions`,
`/dev/block/by-name` sizes, mounts, SELinux posture, modem firmware file list
and SHA-256s, and pulls `/system/etc/dji.json` and
`/data/upgrade/device_info.json`.

Use the O4-profile tool for the double-verified read-only backup. It knows the
O4 23-partition table (`gpt`, `env`, `panic`, `factory`, `factory_raw`, `cali`,
`cali_raw1`, `cali_raw2`, `scp*`, `tos*`, `normal*`, `system*`, `vendor*`,
`userdata`, `blackbox`, `reserve`, `media`, `cache`) plus `boot0`/`boot1` when
present, and does not assume the goggles table:

```sh
# Boot-critical kit: gpt/env/boot0/boot1/factory/cali/scp/tos/normal/panic
python3 tools/o4/o4_safe_restore.py backup --out ~/o4-backup/lite-$(date +%Y%m%d)
# Add the full system/vendor/normal pairs (and data with --with-data):
python3 tools/o4/o4_safe_restore.py backup --out ~/o4-backup/lite-full --full
# Full 25-target kit includes media (23.8 GiB) + reserve (3.5 GiB): check disk first
python3 tools/o4/o4_safe_restore.py backup --out ~/o4-backup/lite-all --all
python3 tools/o4/o4_safe_restore.py verify ~/o4-backup/lite-20261224 --complete
python3 tools/o4/o4_safe_restore.py verify ~/o4-backup/lite-20261224 --live
```

- The tool probes direct `su:s0` block-device writes and falls back to the
  air-side `19/31` RCE (`--auto`, dst `0x1D`, src `0x0A`, chunked through
  `/data/local/tmp` capped for O4's 64 MiB `/data`). It refuses a kit/device
  or build mismatch (G10/G11), active-slot restores (G5), and unguarded
  `boot0`/`boot1`/`env` writes (G6/G7).
- First restore validation is deliberately idempotent: `rehearse` writes the
  backed-up `panic` bytes back and verifies the readback. `panic` is 16 MiB
  all-zero on O4.
- Do not restore `media`/`reserve` during the first pass; they are data-class.
  `reserve` is all-zero; `media` is flight storage. `--all` is for an offline
  bench/archival kit, not the field kit.

Phase 3 pass: `dji.json`, `device_info.json`, partition sizes, modem hashes,
the O4 backup manifest, and the `panic` write-path rehearsal are verified; no
`/system`/`/vendor`/`env` writes.

### Phase 4 — SELinux permissive and Sparrow2 modem bring-up (advanced, bench only)

Skip this for the first Lite/Pro comparison unless needed for modem/LK work.
It requires root ADB and takes the O4 radio link down; do not do it on a drone
that must keep its link or on a flight test.

On Lite build `29696` (verified values, not Pro):

```sh
adb shell 'getprop ro.product.device; getprop ro.build.version.incremental'
adb shell 'busybox devmem 0x11c5998 32'     # expect 0x01000100 on build 29696
adb shell 'setprop dji.sdrs_agent_service 0'   # stop agent FIRST
adb shell 'busybox devmem 0x11c5999 8 0x00'   # runtime-only; verify shape before this
adb shell 'getenforce; runcon u:r:dji_services:s0 id'
```

- On Pro, **do not** write `0x11c5999`; the address is build-specific and has
  not been derived. Read `0x11c5998` first and stop unless it matches the
  expected `0x01000100` shape and a Pro-specific derivation exists.
- Sparrow2 pins on Lite: reset `gpio1`, `sys_power gpio89`, `fem_power gpio2`.
  The modem is powered down on USB tether until brought up. LK console is
  output-only on `/dev/ttyS5`; BootROM is `2ca3:0040` on USB bus 1, LK is
  `2ca3:d00d` (`P4DKF_LOCAL`, target `SPARROW2_ZA530_TEST`).
- `brload`/`fastboot` fail from `su:s0`; run under
  `runcon u:r:dji_services:s0` and use `-B 1`. Do **not** flash a stock valid
  `ap.img` as a probe (it chain-loads and ends the console); never flash
  partitions in this phase. Restore with `start dji_sdrs_agent` / power-cycle.
- Record only: `/dev/ttyS5` boot log, `getvar product`, whether `brload`
  reaches `2ca3:d00d`, and the agent state afterward. No key bytes or key-table
  hashes in repo logs.

### Phase 5 — Drone-mounted, link-on tests (props off)

With the drone powered, camera connected and goggles linked (air unit on
stock O4 video + session root ADB if needed):

- Verify camera/liveview and goggles OSD still work with the root session
  active. Do not stop `dji_sdrs_agent` while the link is in use.
- Capture `o4_recon.py` for Lite and Pro; compare `dji.json`
  (`sdrs_agent_service.configuration`, route/host map) and
  `device_info.json` (module/version/antirollback).
- For FC telemetry/OSD: the 3-in-1 cable carries `UART RX/TX` (MSP
  DisplayPort / SBUS) to Sparrow2 UART1/UART3 (`EXT_FC_MGR` on the Sparrow2
  AP). Test stock FC OSD/telemetry; if probing the wire, use a high-impedance
  logic analyzer / UART sniffer and keep the drone disarmed. No RC or flight
  commands.
- Compare Lite vs Pro: camera/encoder behavior, microSD presence, video
  settings, link stability, host map, firmware versions.
- Pass: link and video remain healthy during read-only capture; both units
  produce comparable recon manifests. Record differences, not assumptions.

### Phase 6 — RF/TDD and analog TX investigation (separate bench, later)

Do not put an experimental RF configuration on a flying drone.

- **60/80/100 MHz link test:** `E_DJI_BW 7/8/9` values are static from the
  CP/L1C tables; test whether the stock air unit and a compatible goggles
  build negotiate them. The goggles L1C table stops at `bw_code 6`, so a
  receiver-side update may be required. Keep this read-only until the
  bandwidth path is understood.
- **TDD/mode tests:** modes `0/1/2/4/8` and 2026 CP policies are mapped
  statically; changing mode over live DUML/CP is not prepared and should not
  be attempted blindly.
- **Analog video TX:** the Lite L1C contains byte-exact TXDFE descriptor,
  doorbell and init parity with 2024 G3, and the air unit has TX paths, but no
  live TX or analog FM-CVBS waveform has been demonstrated on O4. `TXDFE` is
  guarded in the existing AP hook; CP owns airtime, PA enable and power
  tables; FEM pins are `gpio89`/`gpio2`. Reaching the air-side die needs a new
  O4 bring-up profile (reset `gpio1`, output-only `/dev/ttyS5`, BootROM bus 1,
  fastboot `2ca3:d00d`), a TX-enable bench build, and a dummy load/attenuator.
  Treat it as a separate bench research project, not a drone test.

### Phase 7 — Cleanup and stock check

- Remove `/data/dji/boot-adb.sh` if it is no longer wanted; power-cycle the
  air unit. Session ADB and permissive SELinux revert to stock.
- Re-run `o4_identify.py` and confirm `sys.usb.state` is the stock
  `rndis,mass_storage,bulk,acm` (no `adb`), SELinux is enforcing, and
  `dji_sdrs_agent` is running.
- Confirm no writes to `/system`, `/vendor`, `env` or radio partitions.
- Before any flight: restore stock state, props on only after pre-flight
  checks, and do not carry bench-only hooks or a permissive SELinux state.

---

## 4. Test matrix summary

| ID | Test | Device writes | Pass signal | Stop / rollback |
|---|---|---|---|---|
| T0 | `o4_identify.py` read-only | none | `iProduct O4-*`, known host replies, beacon | wrong product → fix selection |
| T1 | `19/31` probe at `dst 0x1D`, `src 0x0A` | none | `e8`/`00` | `e0`/`d6`/`d7` → stop, record build |
| T2 | `o4_adb_enable.py --send --yes` | `/data/dji/boot-adb.sh` (runtime) | `adb shell id` = uid 0 `su:s0`, `sys.usb.state` has `adb` | gadget stuck → power-cycle |
| T3 | `o4_recon.py` + `o4_safe_restore.py backup` | none (read-only) | manifest + hashes of configs and boot-critical partitions | any write/read error → stop |
| T4 | SELinux/modem bench (optional) | runtime `devmem` byte / agent stop | shape `0x01000100`, permissive verified, modem BootROM/LK responds | wrong shape/address → no write; power-cycle |
| T5 | Drone-mounted link + FC capture (props off) | none | video/link/OSD healthy; Lite/Pro recon differ as recorded | link drop / unexpected behavior → power-cycle, restore stock |
| T6 | RF/TDD/analog bench (later) | bench-only | separate plan; dummy load, lowest power | never on flying drone |

---

## 5. O4 Pro first-session questions to settle

Local-reference external evidence now answers parts of questions 1 and 4 for the
tested Pro kit (see §1.4 and the [cross-device static audit](../firmware/cross-device-static-audit.md#2-o4-air-unit--pro-and-sdr-transmission-2-dt501));
re-confirm them on the owned unit together with the remaining items.

1. `iProduct` / `iSerial` / PID / interface map vs Lite.
2. `dji_blackbox` handler at `dst 0x1D`? unfiltered? same reply codes?
3. ADB composition and `adbd` context; does stock USB include hidden `adb`?
4. Firmware version/build, `antirollback`, slot state, partition count and
   whether A/B slots are identical.
5. `dji.json` host map and `sdrs_agent_service.configuration` (pins, UART,
   fastboot JSON path).
6. `selinux_state` derivation (do not reuse `0x11c5999`).
7. Modem containers/product IDs, KEK table address, container/plain hashes.
8. `CP2` capability id `0xbc01/0x1bc01` behavior and 60/80/100 MHz table use.
9. Camera/encoder/microSD differences and drone FC/UART wiring.

---

## 6. Stop conditions and recovery

- Stop immediately on: wrong USB product, `e0`/`d6` from `19/31`, failed
  script verification, unexpected `sys.usb.config` behavior, USB/gadget stuck
  after ~20 s, SELinux write without verified shape, or any boot/link failure.
- Rollback for the session root path is a **power cycle** (stock composition
  returns). Use `o4_safe_restore.py` for O4 partition work; do not use the
  goggles `vendor_push.py` target (hard-coded to `0x5D`).
- There is no exposed interactive LK console on the Lite (`/dev/ttyS5`
  output-only). Treat bootloader/flash experiments as high risk; have a
  BootROM/die rescue plan and a verified backup first.
- Never touch RPMB/OTP/efuses, never write `/system`, and never leave `/vendor`
  mounted rw.
