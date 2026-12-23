# PC video input POCs: phone display, G2 Virtual Flight, G3 PC Display and phone-to-G2

[Display and mods index](README.md) · [odji-vr-shim](odji-vr-shim.md) ·
[Discovery log](../FINDINGS_LOG.md)

## Scope and status

| Field | Value |
|---|---|
| Devices | G3 (ZV902, `e3t_zv902`, build `10.00.67.17`, fw `01.00.1600`) live; Android phone (M2012K11AG alioth, LineageOS 24 / Android 17) live; N3 (ZV300, `e3t_zv300`, build `10.00.62.24`) live panel-capture test during a monitored quiet window; G2 (ZV900, `e3t_zv900`, build `10.00.81.84`) read-only inventory + host/loopback tests, disconnected before live video tests |
| Date | 2026-12-23 to 2026-12-24 |
| Method | **LIVE** phone browser display over `adb reverse`; **LIVE** G3 tinkerglass 0.4.0 + PC Display 0.5.0 deployment, `eyepiece-pc 0.4.0` video and 100 Hz pose; **LIVE** Android phone MediaCodec encoder + DUML dump test; **LIVE** N3 write-back plane capture + host MJPEG relay after a 45 s quiet window; **HOST** G2 Virtual Flight sender loopback/simulator tests; **STATIC** inventory of G2 configfs/init USB rules |
| Evidence status | ✅ PC -> phone display live; ✅ PC -> G3 video + pose live; ✅ phone encoder + DUML packetizer verified on phone; ✅ G2 host sender loopback verified; ✅ N3 panel -> host MJPEG live (~9.9 fps); ⚠️ N3 -> phone final browser screenshot missed because phone Wi-Fi ADB went offline; ⚠️ G2 live MI04 injection pending (G2 not attached; `uvc,adb` lacks MI04); ⚠️ phone -> G2 live USB-host transfer pending OTG cabling |
| Repository | `odji-vr-shim` branch `research/video-input`, commits `2298f73` and `8183098` (local, MIT): `odji_vr_shim/phone_cast.py`, `odji_vr_shim/goggle_cast.py`, `odji_vr_shim/g2_video.py`, `odji_vr_shim/g2_vf.py`, `device/phone/g2_phone_stream.c`, `device/n3/n3_screen_stream.c`, tests (46/46 pass) |

This note records the four POC links built for the video-input thread. The
G2 and phone code is original MIT implementation; tinkerglass and `eyepiece-pc`
are external AGPL-3.0-or-later tools run on the bench, not copied into the MIT
repository.

## Read-only device inventory (2026-12-23)

- **G2** (`transport_id` 70, root `u:r:su:s0`, SELinux permissive): build
  `10.00.81.84`, `sys.usb.config=uvc,bulk,adb` mapped by
  `/system/etc/init/init.e3t.usb.rc` to actual config `uvc,adb`, idProduct
  `0x0021`, 3 interfaces (UVC + ADB; no MI04/RNDIS). `/data/enable_uvc` was
  present and was not touched. Configfs `g1` already had `uvc.usb0`,
  `ffs.adb`, `ffs.bulk`, `ffs.bulk1/4/5/6`, `rndis.0`, `mass_storage.0`;
  `/dev/usb-ffs/*/ep2` existed and the `usb_bulk_raw*` services were running.
  `init.e3t.usb.rc` defines `sys.usb.config=none`, `rndis,mass_storage,bulk,acm`
  and `rndis,mass_storage,bulk,acm,adb` triggers; only the `uvc,bulk,adb`
  trigger sets idProduct `0x0021`.
- **G3** (`transport_id` 58): stock `10.00.67.17` / fw `01.00.1600`,
  `acm,adb` USB, `/vendor/tinkerglass` empty, `/data/tinkerglass` stale,
  `dji_glasses` running.
- **Phone** (`transport_id` 28, ADB-over-TLS): alioth Android 17, 1080x2400
  screen (120 Hz), Jelly default browser, WebView 156.0.8078.47, Wi-Fi
  `192.168.50.144`, screen dozing at start, Magisk `su` grants root to the
  shell. No user data was changed.
- **Bench change during session:** the G2 disappeared from USB and an N3
  (`e3t_zv300`) appeared on port 3-2; the G2 live video checks therefore could
  not be run. The new code only selects products matching `e3t`/ZV900 and
  never opens N3 or G3 interfaces; N3 was not driven or modified.

## 1. PC -> Android phone display (MJPEG + `adb reverse`)

**Architecture:** host `odji_vr_shim.phone_cast` runs ffmpeg MJPEG (test,
screen via X11, or looped file), parses concatenated JPEG frames, keeps only
the latest frame and serves `/`, `/stream.mjpeg`, `/snapshot.jpg` and `/status`
on loopback. The phone needs no APK, root or settings change: `adb reverse
tcp:8765 tcp:8765` + open `http://127.0.0.1:8765/` in Jelly/WebView.

**LIVE (2026-12-23):** `--source test --size 960x540 --fps 30 --port 8765`;
after `adb -t 28 reverse` and `am start -a android.intent.action.VIEW`, Jelly
was the resumed activity, host `/status` reported `stream_clients=1`,
`frames=260` in 8.3 s (`seq=260`), and `screencap` showed the live test pattern
full-width in the phone browser. The reverse tunnel was removed and Jelly
force-stopped afterwards. Host-only `--source screen --capture-size 1280x1024
--size 960x540` produced 18 frames / 62 KB in 2.4 s on Xvfb.

**Limits:** MJPEG bandwidth is higher than H.264; browser chrome/status bar
remain visible unless the page goes fullscreen (tap requestFullscreen); screen
timeout still applies unless the phone stays awake.

## 2. PC -> G2 Virtual Flight host sender (`g2_video.py`)

**Architecture:** ffmpeg H.264 Annex-B (`aud=1`, `repeat-headers=1`, x264
zerolatency, no B-frames, CBR) → `AnnexBUnitParser` (AUD split, strips AUD/filler
NALs, hard drops >56,000 B) → `g2_vf.VideoPacketizer` (`0b/53`, 32-byte header,
≤978 B chunks) over Linux usbfs synchronous bulk OUT `0x04` on MI04
(`ff/43/01`), bulk IN `0x85` for heartbeat/identity/simulator-mode replies.
`g2_vf.SequenceAllocator` was added so control requests and video fragments
share one 16-bit allocator and video skips outstanding control sequences.

**Safety:** the sysfs finder requires product text matching `e3t`/ZV900 (or
Goggles 2) and the `ff/43/01` endpoint pair, so the N3 (same stock VID/PID and
interface layout) and G3 are rejected. Oversized AUs are dropped with a log
line, never written. Nothing is flashed or written to device storage.

**Verified (HOST / simulator, 2026-12-23):** 43/43 Python tests pass;
`g2_video --self-test` loopback sent 11 AUs / 96 fragments, max 15,258 B,
identity `E3T ZV900 AC`; `--simulate --source test --size 1280x720 --fps 30
--bitrate 1000000 --duration 1` sent 43 AUs / 222 fragments, max 21,052 B,
`bad=0`. Local `testsrc2` measurements at 1080p60/24 Mbit/s exceeded the
56,000 B cap on ~21/131 AUs (keyframes ~95 KB), while 8 Mbit/s stayed under
the cap (max 51.5 KB); 8 Mbit/s is therefore the safe default and the cap is
enforced per AU.

**Pending live hardware:** the bench G2 was disconnected before the switch.
The approved procedure when a G2 is attached and `/data/enable_uvc` must stay
untouched is: detach a detached root shell/script to set `sys.usb.config none`,
write idProduct `0x0020` (or keep `0x0021`; the sender accepts both), set
`sys.usb.config rndis,mass_storage,bulk,acm,adb`, wait for ADB on the new
transport, confirm MI04 `ff/43/01` EP `0x04/0x85`, open **More -> DJI Virtual
Flight**, then run `python3 -m odji_vr_shim.g2_video --source screen ...`.
Risks to check live: brief ADB loss, AC103 USB state machine, FunctionFS
`bulk4` health, and coexist with the single-ref `fg_pm` keepalive/GFLY pose;
a reboot restores `uvc,bulk,adb` via `/data/enable_uvc`/`test_usb_property.sh`.

## 3. PC -> G3 PC Display (live video + pose)

**Deployment (approved by owner):** official tinkerglass `0.4.0` bundle
(`v0.4.0-3b8fd14e`) installed on G3 via the host CLI with `--mods=pcdisplay
--no-boot-start`. Log: commit 20 files (855 KB), USB switch `acm,adb ->
tinkerglass`, `tgd` healthy at 35 s, `/vendor` read-only, boot start off.
Runtime: USB config `tinkerglass` (10 interfaces, ADB at IF8 `ff/42/01`,
video IF9 `ff/54/03` EP `0x0a/0x8a`), tgd/hub/link/tg-usbd and modded
`dji_glasses` running. The host CLI was run from a scratch copy with a
local `TG_ADB_PRODUCT=e3t_zv902` selector because G2/G3/N3 share the ADB serial
`987654321ABCDEF`; stock files were untouched.

**LIVE (2026-12-23):** `eyepiece-pc 0.4.0 --source test --duration 8 --no-web
--fps 60 --bitrate 20M --encoder x264` launched `pcdisplay_bridge` through the
control link in 204 ms, connected over USB bulk interface 9, negotiated bridge
v4, opened VC8000D hardware H.264 1920x1080, acquired GFX1 plane 6 opaque pane,
and showed 60.0 fps with 0 drops (p50 capture-to-shown 10.4–11.3 ms, p95
12.2–14.6 ms). `tg dev snap` captured the 1920x1080 test pattern on the G3
panel. A second run with `--head-tracking --opentrack 127.0.0.1:4250` drove
`odji-vr-shim g3`: eyepiece reported 100.0 Hz pose, the shim printed 442
samples by 4.65 s (95 Hz average including startup) and 785 samples over the
15.19 s listener window. This is the first live G3 video + pose verification
for this thread and supersedes the earlier stock/read-only status.

**State left on G3:** tinkerglass `0.4.0-3b8fd14e` + `pcdisplay 0.5.0`
installed and running (boot start off, `/vendor` read-only). Stop with the
tinkerglass CLI `tg stop` or remove with `tg uninstall`; reboot without a
session returns stock UI. tinkerglass/`eyepiece-pc` remain AGPL external.

## 4. Phone -> G2 Virtual Flight POC (`g2_phone_stream.c`)

**Architecture:** MIT Android arm64 native binary (no APK) built with NDK 27c:
GLES2 shader test pattern → `AMediaCodec` H.264 surface encoder (Baseline,
CBR 8 Mbit/s, 1 s GOP, low-latency keys; fallback configure attempts) →
AUD/filler strip + 56,000 B cap → DUML V1 `0b/53` packetizer (CRC8/CRC16,
32-byte header, 978 B chunks) → output either as `--dump-h264`/`--dump-duml`
files or over raw usbfs as USB host (`--usb`): sysfs G2/ZV900-only MI04
discovery, claim interface, heartbeat/identity/sim-mode handshake on EP
`0x85`, bulk OUT `0x04`.

**Verified on the phone (LIVE, 2026-12-23):** `--self-test` matched the Python
DUML V1 vectors (heartbeat, identity, simulator mode, CRC). A 2 s run at
1280x720@30/8 Mbit/s (requested) produced 60 Baseline H.264 frames in 1.99 s,
no cap drops, 309 DUML fragments in 288,913 B; the host reassembled 60 AUs
byte-for-byte identical to the 275,008 B raw H.264 dump (actual encoded rate
1.1 Mbit/s on the simple pattern, max frame 8,960 B, SPS present, all frames
≤56,000 B); `ffprobe` decoded 60/60 frames and the host rendered the color-bar
frame. The `--usb` path with no device attached exits cleanly with the
MI04-not-found message. Test files and the pushed binary were removed from the
phone afterwards.

**Pending live hardware:** phone USB-host streaming to a G2 was not run. It
needs a USB-C OTG hub with PD (G2 on a USB-A port, USB-A-to-C data cable; C-to-C
can make the G2 host), G2 in a composition exposing MI04 (not `uvc,adb`),
**More -> DJI Virtual Flight** open on G2, and root on the phone for raw usbfs
(Magisk `su` on the bench phone). The POC currently encodes a generated test
pattern on the phone; forwarding a PC screen stream into the phone app would
be the next step if the phone-as-USB-host route is preferred.

## 5. N3 panel -> phone relay (live N3 capture + host MJPEG)

**Why this route:** the N3 stock firmware has no `screencap` or `screenrecord`
binary, and the shared N3 was in use by another bench thread. The display
controller still exposes its plane state in `/proc/display/plane` and the
write-back plane (`plane 7 - wrb`, 1920x1080, `rgb888-i32`) contains the
composited panel picture. Direct reads of the UI `gfx0` plane buffer produced
torn/garbled stripes on this unit; the WRB plane read back a clean panel image.

**Architecture (clean-room MIT):** `device/n3/n3_screen_stream.c` (NDK arm64,
read-only `/proc/display/plane` + `/dev/mem`) parses the current WRB physical
address each frame (it changes as the write-back buffer rotates), maps/reads
it, downscales by nearest neighbour to 480x270 BGRA and writes raw frames on
stdout. `odji_vr_shim.goggle_cast` builds `adb exec-out` -> ffmpeg (rawvideo ->
MJPEG) -> `phone_cast` viewer; the phone uses the same `adb reverse` + Jelly
URL. The helper's stderr is redirected because N3's `adb exec-out` merges
stderr into stdout, which corrupted the raw stream in the first test.

**Quiet-window check and LIVE test (2026-12-24):** a watcher checked that
nothing under `/data/local/tmp/odji` changed and no other host `adb` client
was running for 45 s (transport 10), then the helper was pushed to our own
`/data/local/tmp/odji-video/` (not the other thread's `/data/local/tmp/odji`),
run as root with `adb exec-out`, and the relay served **248 MJPEG frames in
25.08 s (~9.9 fps)** at 960x540; `/snapshot.jpg` showed the N3 panel
(household wallpaper/UI) and the stream stayed clean. The helper directory
was removed afterwards and the other N3 files were left untouched.

**Phone leg:** the phone's Wi-Fi ADB dropped before this run (ping 100% loss,
mDNS no services), so the final Jelly screenshot showing the N3 stream was
not captured. The identical `phone_cast` MJPEG -> Jelly path was live-verified
earlier in section 1; once the phone reconnects, `adb reverse` + opening the
same URL shows the N3 relay without any phone-side change.

## Limitations and next checks

- N3 -> host MJPEG relay is live-verified (~9.9 fps at 960x540 from 480x270
  capture) with the helper cleaned up; only the combined phone screenshot is
  missing because phone Wi-Fi ADB went offline at test time.
- The N3 capture is a read-only `/dev/mem` write-back read; it may tear on
  rapid full-screen motion (static/home panel and MJPEG snapshots were clean)
  and it reads the write-back plane rather than an encoded hardware stream.
- G2 -> phone and G3 -> phone adapters remain open: G2 has outbound UVC/MJPEG
  debug camera (host V4L2/`uvcvideo` or phone UVC host app), while G3 has
  tinkerglass Screen Cast (`screencast` mod not installed; liveview needs a
  video source) or slow panel snapshots (~3 s/frame with `tg dev snap`).
- G2 is currently absent from the bench (an N3 occupies its USB port), so
  neither PC -> G2 live injection nor phone -> G2 live OTG streaming could be
  captured. Reconnect G2, keep `/data/enable_uvc`, and run the two pending
  checks above.
- G2 Virtual Flight live coexistence with GFLY/`fg_pm` keepalive and AC103 USB
  state machine remains unverified; verify whether Virtual Flight changes the
  M7 timer and whether 8 Mbit/s default or a higher cap-safe profile is needed.
- Phone -> G2 live path needs physical OTG cabling; the encoded test pattern
  is intentionally simple (actual bitrate 1.1 Mbit/s) and should be measured
  with real content and a QP/bitrate guard for the 56 KB frame cap.
- Phone display uses MJPEG + browser (no APK); it is proven for test patterns
  and host X11 capture, not measured for motion-to-photon latency.
- G3 live video/pose works with tinkerglass 0.4.0 + eyepiece-pc 0.4.0; test
  pattern only (no interactive desktop latency measurement) and the mod is
  left installed with boot start off. Stop/uninstall with `tg` if desired.

## Sources and artifacts

- MIT code: `odji-vr-shim` branch `research/video-input`, commits `2298f73`
  and `8183098` (`odji_vr_shim/phone_cast.py`,
  `odji_vr_shim/goggle_cast.py`, `odji_vr_shim/g2_video.py`,
  `odji_vr_shim/g2_vf.py`, `device/phone/g2_phone_stream.c`,
  `device/n3/n3_screen_stream.c`, tests).
- G3 host/device tools: external tinkerglass `v0.4.0` release bundle and
  `eyepiece-pc 0.4.0` binary built from the local checkout; both AGPL-3.0+.
- Protocol facts: G2 Virtual Flight wire format documented in [G2 head
  tracking § USB composition and PC route](../protocol/g2-headtracking.md#usb-composition-and-pc-route)
  and `odji_vr_shim.g2_vf`; no GPL/AGPL code was copied into `odji-vr-shim`.
- Captured evidence (host scratch, not committed): phone display screenshot,
  G3 panel snapshot, H.264/DUML dump and logs under
  `/home/lenny/.hermes/cache/scratch/opencode/` (`phone_cast.png`,
  `video-input/g3_pc_video.png`, `video-input/g2_phone.*`,
  `video-input/g3-install.log`, `video-input/n3_cap_one.png`,
  `video-input/n3_phone_relay_snapshot.jpg`).
