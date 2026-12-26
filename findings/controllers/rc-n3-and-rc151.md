# RC-N3 (`OPR186`, `2ca3:1020` C5 / `rc151b` / `rc151`) — USB states, DUML surface, write risk & beeper

**Date:** 2026-12-25 · **Status:** ✅ live read-only probes + ⚠️ static/manual/SDK analysis; DUML writes unmeasured.

Target: DJI RC-N3 remote controller, product code **OPR186** (DJI Fly), USB `2ca3:1020`
product `C5`, `bcdDevice 0x0404`, serial placeholder `123456789abcdef`.
DUML identities: `0x0e` → **`rc151b rc ver.a`**; `0x06` → **`rc151`**; `09/2c` f05 → **`Sparrow`**.
Flight-mode switch was in **Normal** during the probes.

All observations below were **read-only** (descriptor/query/background capture only). No DUML
writes, firmware updates, resets or flashes were sent. No RC-N3 flash backup/rescue path is known.

## 1. Three USB states (verified live on Linux host)

| State | Enumeration | Interfaces | DUML pipe |
|---|---|---|---|
| Powered **OFF**, upper port | **nothing** (`lsusb -d 2ca3:1020` empty, no `/dev/ttyACM*`) | none | none |
| Powered **ON**, **lower** USB-C | `2ca3:1020` `C5`, HS 480 Mbps | 6: IF0/1 vendor bulk `ff/43/01` `"HS/SS-Data Channel"`; IF2–5 two CDC ACM pairs `"ACM DATA"` → `/dev/ttyACM0`, `/dev/ttyACM1` | **raw DUML v1 on `/dev/ttyACM0`** (IF3, EP `0x03/0x83`); `ttyACM1` silent; vendor IF0 OUT times out; IF1 accepts frames but produces no response |
| Powered **ON**, **upper** USB-C (phone port) | `2ca3:1020` `C5`, HS 480 Mbps | 2: IF0 `ff/f0/00` `"iAP Interface"` (EP `0x01/0x81`, OUT times out); IF1 `ff/f0/01` `"com.dji.logiclink"` alt0 no endpoints / **alt1** EP `0x02/0x82` | **LogicLink-wrapped DUML** on IF1 alt1: `55 cc 49 57 <u32 len> <DUML>`; no ttyACM, no HID, no ADB/storage |

- `SET_INTERFACE(IF1, alt1)` on the upper port is a standard USB request; it does not change
  VID/PID/composition or reset the device and is volatile across re-enumeration/power-cycle.
- The upper-port LogicLink bus is continuously active (~68 DUML frames / 3 s passive): e.g.
  `0e→ee 51/29`, `2d→02 00/82` carrying `rc151b…`, `06→02 06/1e` status (`f40900006200`),
  `51/34` with ASCII `8RXUNBR00281QR`, `09/*`, `06/84`, `00/f1`, `00/77`.
- Both powered compositions expose the **same** module identities (`rc151b`/`rc151`/`Sparrow`);
  neither showed an aircraft link (`09/a4=0000`, `09/55 0002 → 000107` Search, `09/45` band/ch 0).
- No HID/joystick/UVC descriptors or interrupt endpoints exist; no stick/button/switch stream
  was seen passively. Input polling remains an open question (unknown commands not sent).

## 2. Verified safe read-only queries

| Query | Target | Result |
|---|---|---|
| `00/00` ping | `0x0e` | reply `cmd_type=0x80`, payload `00` |
| `00/01` get-version | `0x0e` | 30 B payload: `00 00 "rc151b rc ver.a\0" 29 04 00 60 0a 11 00 5f ff 03 00 c0` |
| `00/01` get-version | `0x06` | 30 B payload containing ASCII `rc151` |
| `00/09` get-fw-version | `0x0e` | silent in both powered states |
| `09/45` channel/NF | `0x0e` | `01 00 02 00 00 00 00 00 00 00` (channel 0, band 0) |
| `09/a4` link flag | `0x0e` | `00 00` (no link) |
| `09/55 0002` CP state | `0x0e` | `00 01 07` = `Search` |
| `09/2c` f05 | `0x0e` | `54 4d 1a 05 14 00 00 00 00 00 95 82 "Sparrow" …` |
| `09/2c` f06 | `0x0e` | `54 4d 69 06 04 00 00 00 01 00 00 00` |
| `00/0B` empty | `0x0e` | reply `00`; **ambiguous name** (`set_reboot_device` in Fly table vs RC2 date/time) — avoid until clarified |
| `00/42` | `0x0e` | silent |

Passive lower-port frame: `06/1e` from `0x06` → `0x0a` about 1 Hz, payload `da 09 00 00 61 01`
(earlier window `c0 09 00 00 60 01`). Field meaning not mapped; switch in Normal.

Protocol notes: replies on these pipes use `cmd_type=0x80` (pushes `0x00/0x20`), not `0xC0`;
the repo DUML codec handles them. `tools/controllers/rc_usb_probe.py` has a read-path bug
(`timeout_ms=` keyword swallowed by `except Exception`) so its `listen`/`duml` negatives are
invalid; `tools/duml` `UsbTransport` assumes goggles MI4 `0x04/0x85`. Use `tools/duml/duml/frame.py`
with a correct `timeout=` read helper, and the LogicLink wrapper on the upper port.

## 3. Write risk & persistence

- **Verified safe/volatile:** only USB/transport operations — descriptor reads, `claim_interface`,
  `SET_INTERFACE(IF1, alt1)`, opening tty and restoring termios, standard USB control reads.
  None survive re-enumeration/power-cycle.
- **No DUML write has been sent to RC-N3** → DUML write persistence on this unit is
  **unmeasured**. Do not assume any setting is volatile until read back after a full power-cycle.
- **No verified low-risk volatile DUML write with a known readback exists yet.** Candidates:
  `09/a5`/`09/a7` watch-mode scan/select (goggles C5 acknowledges `00`; payload undocumented),
  `09/0d` channel select (`09/45` readback exists, but RF/channel side effects; silent when
  goggles unlinked). Best future persistence test would be same-value write-back of a benign
  setting with a matching read command (e.g. `06/53` read / `06/54` set unit language only if
  format is known). Never guess payloads.
- **Assume persistent/risky:** all `06/*` config setters (calibration `06/03`, stick mode
  `06/19`, machine switch `06/11`, custom buttons `06/2D`/`06/8D`, `06/48` `uav_rc_param`,
  pairing/frequency `06/2F`/`06/3D`/`06/46`, password `06/0A`, USB mode `06/3A`), activation/
  security `00/32`/`00/36`/`00/A4`/`00/E5`/`00/E6`, WiFi/regulatory `07/*`, calibration
  `04/08`/`04/13`/`02/A3`/`03/F3`/`03/F9`/`03/FA`, raw RF/link `09/0d`/`09/09`/`09/27`/`09/39`/
  `09/44`/`09/4E`/`09/B3`/`09/F9`/`09/FA`. `09/27` is a raw-write path that can fault CP/DSP
  on goggle C5 evidence — never send.
- **Explicit avoid list:** firmware/upgrade/force-upgrade/debug/test (`00/07`, `00/72`, `00/96`,
  `00/A5`, `00/70`, `00/DE`, `00/F4`, `10/*`, `22/28`, `54/10-12/30`), BootROM/brload/fastboot/LK/
  efuse/MMIO/TXDFE, file delete/format (`00/28`, `00/2A`, `02/72`, `00/EA`), reboot/power/sleep
  (`00/0B`, `00/8D`, `00/91`, `51/1D`, `51/0F`, `51/02`, `51/1A`), security/blackbox (`00/32/36/42`,
  `00/A4/E5/E6`, `00/34`, `01/82-84`, `19/30/31`), factory console (`09/55 00640018 …`; only
  `09/55 0002` is verified read), calibration overwrite, pairing/aircraft control (`01/02`,
  `03/*`, `06/F1`, `06/72`, `06/47`, `07/45-47/B7`), RF power/country/band setters.
- **MMIO/TXDFE are not exposed** on the RC-N3 USB surfaces; no goggle-style `CMD_WRITE_MEM`/hook
  exists here. They are high risk because RC-N3's register map is unverified, wrong writes can
  wedge CP/L1C or cause unintended RF, and there is no known RC-N3 rescue path. (TXDFE/CP-release
  guard in `sdr/s2_ap_hook.c`; releasing TX core under a running CP is refused in both builds.)
- If firmware is ever patched, the likely buzzer/inactivity owner is the RC-side `rc151` MCU at
  `0x06` (piezo buzzer/PWM), not the `0x0e` C5 radio; C5/Sparrow2 images contain no buzzer strings.

## 4. RC-N3 beeps / inactivity alert — no software mute found

**Official manual (Neo 2 v1.2 §DJI RC-N3):**
- Inactivity alert occurs when powered on but **not connected to aircraft or DJI Fly app**;
  controller beeps and auto-powers off after the alert stops. **Move sticks or press any button
  to cancel** the alert. Low-battery alert cancels via power button; critical-low and RTH alerts
  cannot be cancelled. No mute/volume setting is documented for RC-N3.
- Older RC-N2 family manual: typical **5 min alert / 6 min auto-power-off**. RC 2 (screen)
  documents swipe-down → Mute / volume 0; that does not apply to RC-N3.
- Manual also notes RC beeps/powers off after long disconnect without operation.

**DJI Fly 1.21.8 APK static dive (no UI/preference/config/developer setting):**
- Only warning strings exist: `check_rc_timeout` "Remote Controller has been idle for too long"
  (`0x7f130378`), `fpv_checklist_rc_standby_state` (`0x7f130e54`),
  `fpv_capsule_rc_standby_state` (`0x7f130c48`), across 15/24 locales; no adjacent setting.
- `BEEP_ENABLED` is **scanner/ZXing** (`BeepManager`, `zxing_beep`), not RC.
- `RcAudioNsLevel` is RC microphone/audio-upload noise suppression, not buzzer volume.
- `RC_VIBRATE`/`RC_IDLE_TOO_LONG` are status/constant strings only.
- RC settings UI classes cover pairing, calibration, button customization, stick mode, control
  feel, RC firmware, RC mic/audio/Hdmi/SN — none contain beep/buzzer/sound/volume/vibration/
  inactivity/auto-power-off.
- RC-N3 is `OPR186`; no OPR186-specific beep settings. Native DUML table has **no** RC
  buzzer/beep/volume/inactivity/auto-power-off command; `0x06/0x6B` is racing-RC vibration motor,
  `0x06/0x11` is multi-RC master/slave switch, `0x06/0x48` is generic `uav_rc_param`.
- No RC-N3 firmware embedded; only upgrade strings `RC151-series`, `RCSparrowUAV67VerA`,
  `OPR186` and base `https://firmware-dl.djicorp.com`. Local archive has **no** rc151/RC-N3
  firmware; DJI Assistant/Fly cache route would need captured update flow/product_id.

**Legacy/public:**
- Old `dji-firmware-tools` tables list legacy `0x06/0xF7` "RC Push Buzzer To MCU" and
  `0x00/0x5A` "Play Sound" — no payload/dissector, absent from Fly 1.21.8 table, **not verified
  on RC-N3**. Do not send blind.
- No public verified software/button-combo/Fly setting found; only community hardware mod
  (single YouTube teardown `-wMFEZjVxts`: tap/crush piezo buzzer with a nail) silences all alerts
  permanently; invasive, single-source, kills low-battery/RTH cues too. Old Mavic Pro `SilencioRC`
  firmware patch and `battery_type_0 0` tricks do not apply to RC-N3.
- Practical no-hardware workaround: keep RC connected to aircraft or DJI Fly (documented condition
  excluding inactivity alert), cancel each alert by moving a stick/pressing a button, or power off
  when not in use. **Confirmed 2026-12-26:** user reports RC-N3 has been sitting idle connected to
  DJI Fly for a long time and is **audibly silent** (no inactivity beep); it also stayed
  powered/streaming >22 min in this state (see §5/§6). So merely keeping the DJI Fly accessory
  link open prevents the inactivity alert — no software mute or hardware mod is needed.

## 5. 2026-12-26 live: RC-N3 on both USB-C ports + Alioth / DJI Fly

Setup: RC-N3 powered ON, upper USB-C → Alioth USB-C, lower USB-C → PC; DJI Fly running on
Alioth; N3 also attached to PC.

- **Host PC lower port unchanged:** still enumerates as full `2ca3:1020` `C5` 6-interface
  composite (2 vendor bulk + 2 CDC ACM pairs). A naive read with default tty line discipline
  mangled the 19-byte DUML frames (XON/XOFF etc.); with raw termios (12 s passive read, termios
  restored) `/dev/ttyACM0` returned 11 complete frames `06->0a seq=0001 t=0x20 06/1e
  payload=280a00006401` (~1 Hz), matching the phone's `06->02 06/1e` exactly; `/dev/ttyACM1`
  silent. Using the upper port with Alioth does not suppress the lower-port raw stream.
- **Alioth upper port (accessory role):** M2012K11AG, LineageOS 24, rooted; ADB TLS
  `adb-2e8bb420-TAv5Ta._adb-tls-connect._tcp`. `dumpsys usb`: `current_functions=ACCESSORY`,
  `connected=true`, `configured=true`, `host_connected=false`, `sink_power=true` (phone
  charging), `current_accessory`: manufacturer `DJI`, model `com.dji.logiclink`,
  description `DJI RC-N2/3` (logcat; dumpsys prints `DJI`), serial `123456789abcdef`.
- **DJI Fly attach handling:** logcat `USB_ACCESSORY_ATTACHED` at 14:48:01 →
  `DJILauncherActivity`; `entering USB accessory mode` + `USB_ACCESSORY_ATTACHED` at
  14:48:24 and 14:48:35 (re-attach) → `DJIAoaActivity` with description `DJI RC-N2/3`.
  At 14:48:36 DJI Fly attempted `persist.rc.country=SE` and `persist.rc.country.is_in_eu=1`
  (denied by SELinux for `untrusted_app`; harmless), consistent with RC attach data being
  processed.
- **DJI Fly has the accessory open:** `dji.go.v5` pid 4463 (uid `u0_a174`) holds fd 377 →
  `/dev/usb_accessory` (`fdinfo` flags `02400002`, O_RDWR). Foreground screen (14:50) is the
  home page with **Connect to Aircraft**; no aircraft/RC link shown, BLE scanner continues
  ~every 20 s.
- **AOA capture done afterwards:** phone↔RC LogicLink DUML payloads were captured on Alioth via
  kernel kprobes (`aoacap`) at ~15:07 — see §6. Alioth is the USB gadget/accessory (not host), so
  host-side `usbmon` cannot see the traffic and `/dev/usb_accessory` is held by DJI Fly (do not
  hijack). DJI Fly's live `sand1.log`/`cmd_record/*.csdk` fds are deleted-but-open on FUSE and
  reading through `/proc/4463/fd/N` returns ENOENT; no `LOG` directory remains on disk.
- **Beep implication:** manual condition for inactivity alert excludes "connected to DJI Fly";
  RC-N3 remained powered and streaming `06/05`/`06/1e` >22 min idle (14:48–15:10) with the
  accessory open on Alioth, so no auto-power-off occurred. **User confirmed 2026-12-26 it is
  audibly silent** after sitting idle a long time in this state.

## 6. 2026-12-26 AOA kernel capture: DJI Fly ↔ RC-N3 LogicLink

Method (Alioth only; no controller writes): loaded `/data/local/tmp/aoacap.ko` (source
`/home/lenny/Projekt/alioth-kernel/aoacap/aoacap.c`; kprobes `usb_ep_queue` and
`acc_complete_out`, debugfs `/sys/kernel/debug/aoacap/log`). The original module's `%*ph`
format capped lines at 64 bytes, so a rebuilt `aoacap_full.ko` (manual hex + monotonic ns
timestamps; `maxdump=512`) was loaded instead. Raw capture (`2026-12-26_aoacap_fly_rcn3_15s.txt`)
and summary are under `analysis/subagents/rc-n3-probe/` (ignored); parser + tests are
`tools/controllers/rcn3_aoacap_parse.py` / `test_rcn3_aoacap_parse.py` (12 controller tests pass).

15.24 s window, DJI Fly active on home screen (no aircraft linked), RC-N3 untouched/neutral:
1212 log lines -> 1484 complete LogicLink-wrapped DUML frames = 449 `R` (RC→app) + 586 genuine
app writes `W` + 449 stale `W 10240` duplicates (f_accessory OUT-request requeues). A single
write can coalesce multiple LogicLink frames; parser walks concatenated frames and excludes stale
`W 10240`.

**Genuine app→RC traffic (all small/periodic; no config/beep/sleep/power writes):**

- `02->0e 00/00` ping x152 (~10 Hz); `02->0e 00/0e` t=0x80 reply `000100` x51 (~3.3 Hz) to
  RC `0e->02 00/0e` t=0x40 request x46 (~3 Hz).
- `02->0e 06/07` `uav_rc_get_machine_mode` x15 (~1 Hz) -> reply `0e->02 06/07` `20` x10.
- `02->0e 09/21` `uav_ofdm_get_sdr_conf` x40 (~2.6 Hz, no reply captured); `02->0e 09/09`
  `uav_ofdm_frequency_power_push` `00` occasional; `02->09 09/26` `uav_ofdm_read_sdr_param`
  `00026300ffff` x60 (~4 Hz, no reply); `ee->0e 09/a0` `uav_ofdm_get_sssfn` -> `0015e01100`.
- `ce->0e 07/19` `uav_wifi_get_country_code` x1 -> `0e->ce 07/19` **`00 53 45 00` = `\0SE\0`**;
  explains DJI Fly's `persist.rc.country=SE` attempt in §5.
- `02->28 00/51` `uav_general_get_fetch_serial_number` `06` x15 (~1 Hz, no reply);
  `02->88 00/e5` `uav_general_get_secure_binding` `040401` x60 (~4 Hz, no reply);
  `02->07 12/0c` `uav_bt_get_bt_mac_addr` empty x60 (~4 Hz, no reply).
- `02->2d 00/82` identity ack `00` x15 (~1 Hz). `02->03 03/20` 13 B varying x15 (~1 Hz) and
  `02->03 11/4a` 21 B varying x30 (~2 Hz) (old-table/unknown; no reply).
- `ee->0e 51/0c` 16 B `01010101010000000000010f00000000` x19 (~1.25 Hz);
  `ee->0e 51/34` / `ee->e9 51/34` 74 B x2 each (contains UUID-ish
  `237e9af1-b7d5-4758-…` + `8RXUNBR00281QR`).
- `ce->c8 18/36,18/37,18/3c` x16 each (~1 Hz): IPv6 `666580::7ba3:7816:61fc:44d4%rmnet_data0`
  plus network state (Android network info forwarding; not RC control).

**RC→app traffic:**

- **`06->02 06/05` x101 (~9 Hz, median 110 ms), 13 B `00040004000400040004001000`** = five
  LE u16 channels all 1024 (`0x0400`) + `00 10 00`. Old RC table names `0x06/0x05` "RC Parameter
  Get/Push"; this is the RC-N3 input/state stream candidate (distinct 13 B shape from the
  goggles' 25 B DUSS `06/05`). Constant because RC was untouched; field mapping of final 3 bytes
  and stick/mode/button response still need a physical stick/mode test.
- **`06->02 06/1e` x11 (~0.7 Hz), 6 B `280a00006401`** = RC battery info push (old table
  `0x06/0x1e`). Values fit remaining capacity/percent: here `0x0a28`=2600 / `0x64`=100% / `01`;
  earlier PC-upper `f40900006200`=2548 / 98% / `00`; lower `da0900006101`=2522 / 97% / `01`
  (all match 2600 mAh percentage rounding; byte5 state/charging unknown). Lower `ttyACM0`
  mirrors this frame exactly.
- `0e->02 06/07` `20` x10; `06->02 00/f1` `00000000` x12; `06->02 00/77`
  `0004ba000000000000` x11; `0e->02 06/84` `0100` x11; `09/08` `00` x14; `09/43` `0200` x24;
  `19/67` `000200000102080100` x7; `09/36` `00000000` x5.
- `2d->02 00/11` x48, 266 B each, unique: begins `00 "rclog"` and contains RC internal log
  strings (`search`, `idle`, `wireless`, `Android`, `SDR_LOG`, `usbh_evts WARNING:200e03`);
  no beep/buzz/sound/audio/mute/idle-timeout strings found in this window.
- `0e->ee 51/29` x135 (120×11 B `ebfeefbe03000300000100` + 15×56 B with `8RXUNBR00281QR`);
  `51/34` 74 B x8 + 34 B x2; `51/2a` `000300000701` x2; `09/a0` `0015e01100` x1.

**Conclusions:** (1) DJI Fly's live conversation with RC-N3 (no aircraft) contains **no**
beep/buzzer/mute/inactivity/sleep/reboot/config command; only ping/heartbeat, status queries,
identity ack, network info and OFDM/RC queries. This agrees with the APK/DUML static finding of
no software mute. (2) The mystery input stream is `06->02 06/05` at ~9 Hz, available passively
while DJI Fly is attached; earlier 3 s PC-host passive upper capture did not show it (possibly
needs app handshake). (3) RC-N3 stayed powered >22 min idle with DJI Fly accessory active, so
auto-power-off did not trigger; user confirmed 2026-12-26 the RC-N3 is audibly silent after
sitting idle a long time in this state (practical no-hardware mute confirmed).

## 7. Bench notes for next session

- For sniffing phone↔RC traffic, the working method is Alioth gadget-side `aoacap` kprobes
  (`usb_ep_queue`/`acc_complete_out`, debugfs log) — not host usbmon. Rebuild full-line module
  (`maxdump<=512`, manual hex + timestamp) since `%*ph` caps at 64 B; unload/remove module after.
- For direct read-only DUML probing, use the **lower port** + `/dev/ttyACM0` raw DUML with raw
  termios (restore after). Verify `09/a4=0`, `09/55 0002` Search, `09/45` band 0 before/after.
- Next input mapping: with DJI Fly + Alioth capture active, move RC-N3 sticks/mode/buttons and
  diff `06->02 06/05` (13 B) + rclog/battery fields; no controller writes required.
- Full matrix with Neo 2 + N3 + RC-N3 ± phone/DJI Fly is in the 2026-12-25 test plan.

## 8. 2026-12-26 live: Neo 2 USB unplug → RC-N3 links to DJI Fly; N3 stays waiting

- While Neo 2 was USB-connected, N3 log showed `uav disconnected` / WLM ret 7. Immediately after
  unplugging Neo 2 USB, **video started in DJI Fly on Alioth** (through RC-N3 upper accessory +
  DJI Fly), confirming the O4 RF link resumed on the RC-N3 path.
- Read-only RC-N3 lower-port (`/dev/ttyACM0`) queries in this state: `09/55 0002` reply
  **`00 01 02`** (no longer `00 01 07` Search) and `09/45` reply **`01 00 02 2a 03 00 00 00 00 00`**
  (channel/band `0x2a`/`03` active, vs all-zero unlinked); `09/a4` still `0000` — so `09/a4` is
  not a reliable link indicator; use `09/55 0002`/`09/45` instead.
- Meanwhile the N3 goggles remained at "waiting for connection": `/blackbox/system/system.log`
  continued `GimbalManager: ... uav disconnected`, `DevNotify: disconnect with 801 >5 s`,
  `wlm_link_state_manage_task ... failed to get target dev, ret 7`, and `gfsk rc-sta[0]`.
- **Observation vs caveat:** with RC-N3 as standard controller the phone/DJI Fly video works,
  while N3 stayed waiting. **User notes N3 had likely not been properly paired with Neo 2**, so
  this is **not a fair N3+RC-N3 coexistence test** and does not prove N3 cannot receive O4 while
  RC-N3 controls. Fair retest: with RC-N3 off, pair N3 to Neo 2 and confirm `uav connect`/video;
  then power on RC-N3 and observe whether N3 stays linked. Official docs still list Goggles N3
  only with RC Motion 3 / FPV RC3 and say only one remote controller controls the aircraft at a
  time.
