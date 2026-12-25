# ZV900 (Goggles 2) Recon — Public Root Vector

**Status: historical (2026-12-10): device identified and GxVRX vector executed; later
bench work live-verified Pigeon root/analog and Route C `VIDEO0`, and recovery to stock
`01.12` left root ADB absent. G2 media/runtime/persistence remain open.** Static
analysis came first (below), then the bench day confirmed it (§2b).
Everything below is verified against the public GxVRX source (`Twotoz/GxVRX`, MIT-free
to *read*; their tooling is a WebUSB browser app) — mapped onto our DUML client so the
ZV900 track can start the moment a Goggles 2 lands on the bench.

---

## 1. The device

- Codename family: `ZV900` = Goggles 2 (LEXICON); distinct from ZV902 (Goggles 3) and
  ZV300 (N3). Display pipeline references a `pigeon` channel name (`zv900_liveview_pigeon_chn`,
  `analog-cpu-re.md`) — a different display path than the goggles we cover.
- Root ADB status per GxVRX: **fw V01.05 (build `10.00.70.96`) exploitable**, V01.14
  (build `10.00.81.97`) not. Their firmware gate reads the version reply minor at
  offset 19 (22-byte reply, command `00/01`).

## 2. The root vector (DUML command injection, wireless module)

| Element | Value |
|---|---|
| Vector | SSID set command interpolates the name **unescaped into a shell command** inside the wireless module handler |
| Module | `0x1b` (`wireless`; host sender is `0x2a`, camera `0xbc`) |
| Read SSID | command set `0x07`, id `0x07` |
| Write SSID | command set `0x07`, id `0x08` |
| Payload | `'`\n`touch /data/enable_uvc`\n`'` — quote, newline, command, newline, quote |
| Effect | marker file `/data/enable_uvc` keeps root ADB enabled **across reboots** (persistent) |
| Fix state | V01.14 patched (version-gated exploit) |

Frame format is standard DUML: sender/receiver/sequence, CRC-8 over the first 3 bytes,
CRC-16 over the body (`duml.js`), and periodic unsolicited telemetry frames `00:81`
and `09:43` that must be ignored while waiting for replies.

## 2b. Bench result (2026-12-10, our unit)

- **Identity:** DUML version sweep over `2ca3:0020` stock PC mode: `0xbc`/`0x3c` reply
  **"zv900 gl Ver.05"**, `0x1c` "WM150 GL" — this unit is **Goggles 2 (ZV900), fw Ver.05
  = V01.05 = build 10.00.70.96, the affected build**. The default SSID is
  `DJI-ZV900-0A08`.
- **getSsid (07/07) works from our client** (`tools/duml`); reply payload is
  `\x00\x0e` + name.
- **Injection executed:** `tools/root/zv900_ssid_root.py` ran the full sequence
  (read → touch marker → sync → restore → verify); the SSID restored byte-exact.
  No flash writes.
- **Session-root scan negative on this build:** the Toolya-style `0x07/0x60..0x6F`
  scan (payload `[0x01]`) produced ACKs only — no disconnect, no ADB. The ZV900 path
  is the marker file + reboot, not the session command.
- **Next (historical):** power-cycle the goggles (physical), then ADB should enumerate rooted
  (GxVRX's diagnostic PID `2ca3:0021`); then identity XML, partition map, radio-die
  family dump (Sparrow2 generation or newer), and the LK methodology port.
- **Later status (2026-12-25):** the subsequent bench work live-verified the Pigeon
  die root/recovery, analog NTSC and Route C `VIDEO0`; recovery to stock `01.12`
  left root ADB absent (Pigeon is not Sparrow2-generation). The 15-build static
  identity/config/policy inventory and remaining G2 gaps are in the
  [cross-device static audit](../firmware/cross-device-static-audit.md#1-g2--zv900-15-public-builds).

## 3. Mapping to this repository

- Our Python DUML client (`tools/` + `findings/protocol/duml-and-duss.md`) already
  speaks the frame format; porting `getVersion`/`getSsid`/`setSsid` is three commands.
- Persistence model differs from N3/G3: no `sys_perf`/blackbox dance — the marker file
  IS the persistence (`/data/enable_uvc`).
- Historical bench-day unknowns: (1) does the ZV900 radio carry a Sparrow2-generation die
  (now known to be Pigeon, not Sparrow2); (2) which fw builds are on current retail
  units (all 15 public builds are now in the static matrix); (3) whether
  `/data/enable_uvc` survives firmware updates (still untested; do not update over a
  rooted unit).
- Ethics/safety note (their own words, agreed): brick risk is real; firmware updates
  from a rooted unit are unverified — do not update over a rooted goggle.

## 4. Related

- [poc-backlog.md](../sdr/poc-backlog.md) §3.1 — this track's queue entry.
- [g3-root-and-comparison.md](g3-root-and-comparison.md) — the G3 session-root method
  (Toolya `07/60..65`) for comparison; the ZV900 vector is a *different* command family
  (SSID shell injection vs session-root).
- GxVRX README: "Goggles3: Not started, no root" — our G3 surface map is directly
  shareable with them when a channel opens.
