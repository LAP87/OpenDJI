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
  when not in use. Whether mere host DUML traffic keeps the timer away is untested.

## 5. 2026-12-26 live: RC-N3 on both USB-C ports + Alioth / DJI Fly

Setup: RC-N3 powered ON, upper USB-C → Alioth USB-C, lower USB-C → PC; DJI Fly running on
Alioth; N3 also attached to PC.

- **Host PC lower port unchanged:** still enumerates as full `2ca3:1020` `C5` 6-interface
  composite (2 vendor bulk + 2 CDC ACM pairs). Passive 4 s read on `/dev/ttyACM0` (read-only,
  termios untouched) returned 45 B = five 9-byte frames `06 0a 01 00 20 06 1e 28 0a`
  (~1.25 Hz); `/dev/ttyACM1` silent. Using the upper port with Alioth does not suppress the
  lower-port raw stream.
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
- **Not captured yet:** phone↔RC LogicLink DUML payloads. In this topology Alioth is the USB
  gadget/accessory (not host), so host-side `usbmon` cannot see the traffic, and
  `/dev/usb_accessory` is held by DJI Fly (do not hijack). Possible next capture: tracefs/kprobe
  on f_accessory read/write, `strace -p 4463` if ptrace is permitted, or a USB analyzer.
  DJI Fly's live `sand1.log`/`cmd_record/*.csdk` fds are deleted-but-open on FUSE and reading
  through `/proc/4463/fd/N` returns ENOENT; no `LOG` directory remains on disk.
- **Beep implication:** manual condition for inactivity alert excludes "connected to DJI Fly";
  with the accessory recognized and open, verify audibly whether RC-N3 still beeps. If it does,
  accessory attach alone is not treated as "connected" by the RC MCU (or the timer lives in
  another path).

## 6. Bench notes for next session

- For sniffing the intended phone↔RC conversation (DJI Fly settings/params), use the **upper port**
  with Alioth as USB host (usbmon/logcat/strace) and LogicLink-wrapped DUML; `SET_INTERFACE` alt1.
- For direct read-only DUML probing, use the **lower port** + `/dev/ttyACM0` raw DUML; restore
  termios. Verify `09/a4=0`, `09/55 0002` Search, `09/45` band 0 before/after.
- Full matrix with Neo 2 + N3 + RC-N3 ± phone/DJI Fly is in the 2026-12-25 test plan.
