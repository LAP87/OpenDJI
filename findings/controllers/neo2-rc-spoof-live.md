# Neo 2 RC spoof — live Bumblebee HID mapping and Motion 3 / Neo 2 goggles baseline

**Date:** 2026-12-24/25/27 · **Status:** ✅ live captures + ⚠️ static RE; B1 identity/observer/spoof
live-tested on N3 2026-12-26 (see §5); **air-stick path found and live-verified 2026-12-27 (see §6)**.

Companion to [`docs/neo2-rc-spoof-workplan.md`](../../docs/neo2-rc-spoof-workplan.md) and the
`neo2-rc-spoof` mod scaffold (`mods/mods/neo2-rc-spoof/`, `tools/controllers/bumblebee_hid.py`).

## 1. Jumper Bumblebee USB HID on Alioth (verified live)

- Device: `/dev/input/event10`, name **`OpenTX Jumper Bumblebee Joystick`**, HID `0003:1209:4F54`
  (VID `0x1209`, PID `0x4F54`), driver `hid-generic`, `usbhid`.
- Raw report descriptor (hex): `05 01 09 05 a1 01 09 01 a1 00 05 09 75 01 14 25 01 19 01 29 18
  95 18 81 02 05 01 09 30 09 31 09 32 09 33 09 34 09 35 09 36 09 37 14 26 00 08 75 10 95 08
  81 02 c0 05 06 09 20 14 25 64 75 08 95 01 81 02 c0`
  = Gamepad, 24 buttons, 8 × 16-bit absolute axes logical 0..2048 (X, Y, Z, Rx, Ry, Rz, Slider,
  Dial) + 8-bit battery-strength field. Matches EdgeTX `HID_JOYSTICK_ReportDesc`.
- Linux `hid-input` → EdgeTX channel mapping: `ABS_X/Y/Z/RX/RY/RZ/THROTTLE/RUDDER` = CH1..CH8;
  HID buttons 1..24 (`BTN_GAMEPAD`, `BTN_EAST`, `BTN_C`, `BTN_NORTH`, `BTN_WEST`, `BTN_Z`,
  `BTN_TL..`, `0x13f`, `BTN_TRIGGER_HAPPY..HAPPY8`) = CH9..CH32.
- Live axis mapping:
  - `ABS_X` = roll/CH1, `ABS_Y` = pitch/CH2, `ABS_Z` = throttle/CH3, `ABS_RX` = yaw/CH4.
    Center ≈ 1024, range 0..2048 (observed 3..2045), fuzz 8 / flat 128.
  - **`ABS_RY` / CH5 = SF latching switch = ARM** (user-confirmed; 0/2048).
  - **`ABS_RZ` / CH6 = SB 3-way switch = NORMAL/SPORT/MANUAL** (user-confirmed; 0/1024/2048).
  - `ABS_THROTTLE`/CH7 and `ABS_RUDDER`/CH8: 0/2048 aux; buttons observed on CH9–14.
- Repo tooling: `tools/controllers/bumblebee_hid.py` + `test_bumblebee_hid.py` (Gate 0 parser:
  `getevent -lt` parser, CH1–4 normalization, SB N/S/M debounce 80 ms, SF ARM, button→CH9..32;
  tests pass). `mods/mods/neo2-rc-spoof/` contains pure C core (`rc_core.c`, 13-byte DUSS `0x01/0x02`
  payload encoder matching the W2 neutral golden bytes) and B1 spoof/observer mod
  (`preload:true`; interposes `RCProductTypeManager::getRCType(6)`/`isRCTypeValid(1)`/
  `isStandardController(0)`, `RCConnectionHandler::getRcLinkStatus(1)`, `GfskManager::getGfskState(4)`;
  forces `updateRCInfo(6)`; injects 13-byte `0x01/0x02` into `SpecialManager::specialRemoteControl`;
  flag `neo2-rc-spoof-spoof`, kill `rc-kill`). Cross-built as `mod_neo2_rc_spoof.so`; **not yet
  tested on N3**.

## 2. Goggles N3 + Motion 3 + Neo 2 live baseline (fw 1300 / build 38448, read-only logs)

Motion 3 → goggles:
- `gfsk_link_mgr_dump_peer_dev ... sn/hash-id/type/model/sta[7E7XM2J0031K3B, aaf79afe, 6, 1, 1]`,
  `rc-sta[1]`, RF/rssi and hopping visible.
- `gfsk_stick_fwd, freq: 198Hz, ..., stick mode: 6` (Motion 3 uses **stick mode 6**; FPV RC3
  expected mode 3).
- `getFpvRCInfoSync(): peer_host=0xd01, msg_id:0xff` → response
  **`NAVI rc221 20240812|110759`** → `device_info RC is rc221` → `RC_TYPE_RC221` (type 5) →
  `updateRCInfo: rc type change from 0 to 5`. Before type set:
  `specialRemoteControl ... rc_ctrl->rc_type invalid`.
- `SpecialManager: channel_4 value ...` updates live via `specialPushChannelsValueToEw()`.
- Peer type/model/sta in `gfsk_agent` was `[6,1,1]` (distinct from device_info type 5).

Neo 2 linked (aircraft powered):
- `wl_mgr`: `dev <UAV-common_UAV-WA020-1581FA6QC25C500CDJKA-0x2874e9b8-4833> ability update`.
- `dji_glasses`: `HSI: uav connect true`, `uav battery capacity percent: 82`,
  `uav_current_product_type = 140`; `RCConnectionHandler: RCSignalPercent: rcSignalPercent=90,
  rc2GlsSignalPercent=90, gls2UavSignalPercent=90, Flag1=1, Flag2=1`.
- Goggles were very laggy during capture; log flood of `LINK_DEBUG ... Timeout to wait ack`,
  `Handle event error -1001/-1003/-1007`, `No enough buf size for resp`, `Can't find target rt
  table` plus continuous `gfsk_agent`/`SpecialManager` lines. Independent of `neo2-rc-spoof`
  (not deployed on that N3 at capture time).

## 3. Spoof implications

- Goggles RC ingress is `dji_gfsk_agent::gfsk_stick_fwd` → DUSS `0x01/0x02` (13 B) + `0x06/0x05`
  (25 B) to `0x1c00` with no peer/type/auth check; `dji_glasses` consumes via
  `SpecialManager::specialRemoteControl` / `RemoteControlManager::pushParameterCB`.
- Identity is a non-cryptographic `strstr` on `device_info`: spoofed reply must contain substring
  **`rc171`** to set type 6 (FPV RC3). Manual UI gating is `DeviceRCInfo.Valid` + RC category
  (standard RC category 2 disabled); `getFpvRCInfoSync` only runs when link status is true.
- Spoofed stick frames should use **stick mode 3** (`out[9]=0x0c`), channels 5×11-bit LE at bits
  0/11/22/33/44, values 364..1024..1684; neutral all-1024 golden payload matches W2.
- Manual mode goggle FC path: `FlyCtrlManager` sends `0x03/0xF9` hash writes
  (`fswitch_selection_2_0`, `fpv_mode_type_0`, `manual_limit_enable_0`) + `0x03/0x2A 0x46` to FC host
  `0x0300`; no dedicated arm DUML found (arm/CSC is raw stick/button state).
- ~~**Open blocker from static RE:** no goggle user-space sender relaying sticks to air was found in
  N3/G3 binaries; whether RC3/Motion 3 controls the aircraft directly or via an uninspected
  WLM/Sparrow2/die path needs live capture (power-off-goggles test).~~ **Resolved 2026-12-27:**
  the relay is in stock Sparrow2 firmware: nRF52810 forwards GFSK sticks over UART4 directly to
  Sparrow2, and DUSS `0x01/0x02` sent to host `0x0e00` is accepted by the stock `HIGH_TRA` injector
  (see §6). Official Neo 2 manual says Manual mode is RC3-only, enabled in goggles menu, max
  distance ≥30 m, entry-level limits.
- No real FPV RC3 is available on the bench; B1 spoof + Motion 3 baseline are the comparison path.

## 4. Neo 2 USB PC/data mode vs O4 link (2026-12-26, read-only)

- With Neo 2 powered and USB-C connected to the Linux host it enumerates as **`2ca3:0020`,
  product `DJI-1581FA6QC25C500CDJKA`**, bcdDevice `0x0504`, serial `123456789ABCDEF`,
  config string **`rndis,mass_storage,bulk,acm`**, 8 interfaces:
  - IF0 `e0/01/03` RNDIS control, IF1 CDC data (`EP 0x01/0x81`) → RNDIS host driver;
  - IF2 `08/06/50` Mass Storage (`EP 0x02/0x83`) → usb-storage;
  - IF3–IF7 five vendor bulk `ff/43/01` `"BULK Interface"` interfaces:
    IF3 `0x03/0x84`, IF4 `0x04/0x85`, IF5 `0x05/0x86`, IF6 `0x06/0x87`, IF7 `0x07/0x88`.
  (No kernel driver bound on IF3–IF7; no ADB/ACM interface despite config string.)
- **IF4 (`0x04`/`0x85`) is a live DUML pipe**: passive 6 s read-only capture (no writes) got
  **429 frames / 25,962 B**. Routes: `04->2a t=00 04/05` 50 B x253 (~42 Hz); `03->0a t=00
  03/43` 85 B x51 (~8.5 Hz); `92->2a 03/ce` 28 B x50 (~8.3 Hz); `04->8a` + `04->2a`
  `00/f1` 8 B zeros x25 each (~4 Hz); `48->2a t=40 00/82` 64 B x25 (~4 Hz) containing ASCII
  `WA020` identity/model string. IF3/5/6/7 timed out silently in this window.
  Raw capture: `analysis/subagents/neo2-rc-spoof/2026-12-26_neo2-if4-passive-6s.jsonl`
  (ignored); descriptors `2026-12-26_neo2-usb-lsusb.txt`.
- **While Neo 2 USB was attached, N3 showed no aircraft link** (`/blackbox/system/system.log`
  16:07): `wlm_link_state_manage_task(460): failed to get target dev, ret 7`,
  `DevNotify: disconnect with 801 more than 5 seconds, reconnect`,
  `GimbalManager: ... uav disconnected`, `report_pigeon_state_2_wlm ... state = 0`, with
  repeated `DevNotify: register to 0x801 failed, result is -1002`. User also observed Neo 2
  does not link to DJI Fly or N3 while USB is connected. So Neo 2's USB-C PC/data mode
  appears to take priority over / prevent the O4 RF link (unplug USB for RF link tests; N3
  itself was USB-connected during its earlier successful Motion 3/Neo 2 baseline, so this
  behavior is specific to Neo 2 USB data mode). No USB writes were sent to Neo 2; IF4 gives
  a direct read-only telemetry/identity bench channel while attached.

### After Neo 2 USB unplug (same session)

Immediately after unplugging Neo 2 USB, **DJI Fly on Alioth (via RC-N3) started receiving live
video**, confirming the O4 RF link resumed on the RC-N3 path. RC-N3 lower-port read-only queries
then showed `09/55 0002` → `00 01 02` (not Search `07`) and `09/45` → `01 00 02 2a 03 ...` active
channel/band (`09/a4` still `0000`, unreliable link flag). **N3 goggles remained waiting for
connection** with the same `uav disconnected` / WLM ret 7 log flood. Caveat: user notes N3 was
likely not properly paired to Neo 2, so N3+RC-N3 coexistence remains untested; docs list N3 for
Motion 3 / FPV RC3, not RC-N3.

## 5. B1 deploy + Bumblebee live test on N3 (2026-12-26)

Deployed and launched through DCS/`dji_services`: `/vendor/libodji_loader.so` (md5
`df00a80624df0a693fd9b5de286f136a`) + `/vendor/mod_neo2_rc_spoof.so` (md5
`dd13d19ceffec095dd43a69d28532c5c`), state dir `/data/local/tmp/odji`, spoof flag
`neo2-rc-spoof-spoof`; stock init `dji.glasses_service=0`, manual `dji_glasses` PID 12960 alive
through the test. DCS sys_perf hooks were removed afterwards (`hooks=0`). `/vendor` left `ro`.

- **B1 identity spoof works:** loader log `mod loaded: neo2-rc-spoof v0.1.0-observer`; N3 log
  repeatedly `RCProductTypeManager: rc product type from unknown type to RC_TYPE_RC171` (516 hits
  by 21:09), `RCSignalPercent: ... isGfskSupported 1, StandardRCConnected 0,
  isStandardRcOwnFlightAuth 0`. User confirmed the goggles still had live Neo 2 image and the
  Remote Controller settings page appeared, auto-populating everything except **C1 Double Press =
  Nothing** (expected: that value comes from RC3 button-config DUML `06/2E` / `06/8E` and our
  observer mod does not synthesize `0x06/0x05`/config replies).
- **Bumblebee enumerates directly on N3 OTG:** `/dev/input/event4`, name
  `OpenTX Jumper Bumblebee Joystick`; unplug caused `poll error/hangup; closing evdev`. Mod log:
  `opened /dev/input/event4 ...`, then `spoof injection started`.
- **Throttle reached `SpecialManager`/EW:** N3 system.log (internal clock) shows
  `SpecialManager:stick mode changed from 255 to 3`, then channel 0/1/3/4 `0->1024` and
  `SpecialManager: channel_2 value 365->561 ... 1081->369 ...` matching the mod's logged throttle
  movement (`t=0.149..0.533..0.001`, `valid=1 fs=0`, r/p/y=0, buttons=0 because user only moved
  throttle). This proves HID → `rc_core` → 13-byte `0x01/0x02` payload → `specialRemoteControl` →
  EW channel push end-to-end inside the goggles.
- **Not yet proven:** (1) roll/pitch/yaw/SB/SF/C1/C2 mapping live on N3 (only throttle was
  exercised); (2) whether injected stick channels reach the Neo 2 aircraft — the W2 relay blocker
  is unchanged, and this test only observed goggle-side `SpecialManager`/EW state. After this test
  N3 log ended in `DevNotify: disconnect with 801` / `uav disconnected` (aircraft state at that
  moment not recorded).


## 6. Breakthrough: DUSS 0x01/0x02 to host 0x0e00 drives Neo 2 O4 sticks (live 2026-12-27)

Bench setup: N3 fw `1300` / build `38448` linked to Neo 2 + Digital Transceiver; props off;
Motion 3 powered off; N3 audio muted (`sounds.mode=all` + `mod_sounds.so`); no arm/start
command sent. Motion 3 was turned off so its GFSK UART4 frames could not collide with our
injections.

### 6.1 Path and mechanism

- The goggle Linux `dji_gfsk_agent` → `0x1c00` DUSS path is **UI/OSD/ARHome only** (confirmed by
  earlier live capture and static analysis) and does **not** carry sticks to the aircraft.
- The nRF52810/1403 modem is wired by UART4 directly to the Sparrow2 AP, bypassing goggle Linux.
  The stock Sparrow2 firmware (`dji_hdvt_gnd` / ap image) accepts a **DUSS/DUML v1 push
  `0x01/0x02`** at host **`0x0e00`** (`vt_gnd:0`) with a 13-byte RC payload, stamps the live
  SSFN into the payload, and writes a 26-byte DUML v1 frame with sender `0x0e` → receiver `0xc3`
  (`0x0306` = `flight:6`) into the HIGH_TRA O4 shared-RAM ring. There is no signature/auth or
  sender allowlist on this handler; only cmd_type push/0x00 and length 13 are required.
- Linux routing already forwards host `0x0e00` from `dji_glasses` / `duss_shell` through
  `dji_sys` to `/bulk/s2` (USB IF4 EP 0x05/0x85). `dji_sys` forward capture confirmed
  `msg_id:0x00010002 ... msg_len:13 sed_host:0x1c00 rec_host:0x0e00 result:0`.
- Test stream used a small `LD_PRELOAD` helper (`/tmp/opencode/mod_rc_stream.so`, not part of
  the repo) in `dji_glasses` reusing the existing GimbalManager DUSS client and calling
  `duss_event_send(client, {msg_id=0x00010002, host=0x0e00, attr=0, len=13, payload})`.

### 6.2 Live result (OSD `0x03/0x43` from `0x0e00` → `0x1c00`; byte30 & 0x7f = `flyc_state`)

- Baseline FC params read via `0x03/0xF8` hashes: `fswitch_selection_2_0=0x07`,
  `fpv_mode_type_0=0x00`, `manual_limit_enable_0=0x01`.
- With `fswitch_selection_2_0=0x00` (this is what the goggle Custom Mode = Manual path writes;
  `gs_fc_set_switch_mode(0)` maps to value 0), neutral 13-byte payload to `0x0e00` changed OSD
  mode within ~0.5–1 s:

  | `payload[12]` bits 2..3 | OSD `flyc_state` byte30 | Goggles UI / meaning |
  |---:|---:|---|
  | 2 (`0x08`) | `6` | **Normal** (user-confirmed on screen) |
  | 1 (`0x04`) | `0` | **Manual/Acro** (user saw “Manual mode” popup + careful-takeoff warning; Cometa maps `0x00` to Manual) |
  | 3 (`0x0c`) | `31` (0x1f) | **Sport** (user-confirmed on screen) |
  | 0 (`0x00`) | `31` | Sport-like/undefined fallback; use 3 for Sport |

  `fswitch_selection_2_0` values `0x07`/`0x08`/`0x0f` did **not** produce Manual for mode value 1
  (those produced Normal/Sport); value `0x00` + mode value 1 did. Restore stock value `0x07`
  after tests.
- Motors remained off (`b32=0`) throughout; no arm/start bits were sent (`payload[11]=0`,
  `payload[12]` button bits 0/4/5 = 0).
- Mode switch is edge-triggered / not sticky across a stream gap: when the 13-byte stream
  stopped, Manual auto-exited back to Normal (`flyc_state 6`); restarting a stream with the
  same mode value (1) did not re-enter Manual until a different mode value was sent first
  (e.g. 3 → 1, or 2 → 1). Continuous stream held Manual.
- `fswitch_selection_2_0=0x08`/`0x0f` writes were confirmed by `0x03/F8` readback; `0x03/F9`
  writes via push (`attr=0`) were accepted by FC. `0x03/0x2A 0x46` is not required for the
  ground OSD Manual transition under this path (response byte `04` observed from sync send).
- Local-only/earlier virtual-stick tests (`0x01/0x0A` to `0x0905` with source host `0x0200`,
  `0x01/0x02` to `0x1c00`/`0x1c06`) never moved FC mode; only `0x01/0x02` → `0x0e00` did.

### 6.3 Integration notes / open items

- `mods/mods/neo2-rc-spoof` now builds `payload[12]` mode bits (Normal=2, Manual=1, Sport=3)
  and sends `0x01/0x02` to **host `0x0e00`** through the GimbalManager DUSS client (instead of
  calling local `SpecialManager::specialRemoteControl`). Host tests updated; build verified
  with NDK r27c.
- **Patched mod live bench test (later 2026-12-27, props off, Motion 3 off):** only a single
  `dji_glasses` instance must be running (an earlier extra instance left the new UI's
  GimbalManager DUSS client unready). With one UI, `/vendor/mod_neo2_rc_spoof.so` test build
  (same logic, state/log paths redirected to `/data/local/odji` because adb `su` cannot
  traverse `/data/local/tmp/odji`) logged `opened /dev/input/event4 name=OpenTX Jumper
  Bumblebee Joystick`, `Sparrow2 air client ready host=1c00`, `inject first ret=0`, `spoof
  injection started`. Moving the Bumblebee SB switch produced mode lines `mode=0` (Normal),
  `mode=1` (Sport), `mode=2` (Manual) in the mod log (243/8/22 samples); unplugging Bumblebee
  logged `poll error/hangup`, `HID lost; sent neutral and stopped injection`. With
  `fswitch_selection_2_0=0x00` this validates Bumblebee HID → `rc_core` → DUSS `0x01/0x02` →
  host `0x0e00` → Sparrow2 HIGH_TRA end-to-end. After the test `fswitch_selection_2_0` was
  restored to `0x07`, the original `/vendor/mod_neo2_rc_spoof.so` restored, `/vendor` left `ro`,
  and N3 returned to single mute-only UI.
- **Injection-rate root cause found and fixed (2026-12-27):** `duss_event_send` itself returned
  in 0–1 ms wall time (one occasional 100 ms outlier), and thread timer slack was only 50 µs.
  The real limiter was the **cgroup**: a `dji_glasses` launched from the `sys_perf` agent hook
  inherits `cpu:/sys_perf` with `cpu.cfs_quota_us=10000` / `cpu.cfs_period_us=100000` (10 % of
  one CPU). That capped the UI at ~12.7 fps and the mod at ~10–12 Hz, with 5 ms sleeps often
  stretching to ~95–100 ms. Writing the UI PID to `/dev/cpuctl/cgroup.procs` (`cpu:/`, full CPU)
  restored 5 ms sleeps and measured **~48–49 injected frames/s** (neutral injection loop: 36,
  61, 109, 158, 206, 255, 304, 352 frames over 1 s intervals, `inj` counters in mod log).
  The mod now also calls `prctl(PR_SET_TIMERSLACK, 1000)` and reports `inj=<ok> err=<err>` in its
  periodic state log. **Deployment note:** when starting `dji_glasses` from a service/sys_perf
  shell, move its PIDs to `/dev/cpuctl/cgroup.procs` after launch; otherwise injection is capped
  at ~10 Hz and UI FPS at ~13.
- Mode value mapping requires FC `fswitch_selection_2_0=0x00`; with the goggle UI's RC3 spoof
  and Custom Mode = Manual (or direct `0x03/F9` write) this is set. Restore to `0x07` when done.
- Arm/start-stop and C1/C2/record/shutter button bits remain unverified; keep props off and
  never send arm patterns until the remaining gates pass.
