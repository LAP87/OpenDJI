# ZV900 (Goggles 2) Recon — Public Root Vector

**Status: ✅ ROOTED on the bench ZV900 (2026-12-16): device identified, vector executed
(marker + reboot over DUML), ADB up as uid=0, system map recorded.** Static analysis came
first (below), then the bench confirmed it (§2b).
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

## 2b. Bench result (2026-12-10 → 2026-12-16, our unit)

- **Identity:** DUML version sweep over `2ca3:0020` stock PC mode: `0xbc`/`0x3c` reply
  **"zv900 gl Ver.05"**, `0x1c` "WM150 GL" — this unit is **Goggles 2 (ZV900), fw Ver.05
  = V01.05 = build 10.00.70.96, the affected build**. The default SSID is
  `DJI-ZV900-0A08`.
- **Wire framing (the bug that cost a bench day):** `getSsid` (07/07) replies
  `[status 00][len][name]`, but `setSsid` (07/08) takes **`[len][name]` — one length
  byte, no status byte** (GxVRX `writeSsid`: `payload[0] = name.byteLength`). Our first
  script sent the bare name and echoed the raw get-reply back on restore; the module
  read the first payload byte as the length, saw 39 > 32, and **silently ignored every
  set** — ACKs kept coming, so the whole first session's "marker planted" was false
  (verified 2026-12-16: after a real power-cycle the unit came back in *stock* mode
  and `getSsid` still returned the original). Fixed in `tools/root/zv900_ssid_root.py`
  (framing-proof step: write `DJI-FRMT-TEST`, read back, then plant).
- **Root achieved (2026-12-16, live):** correct framing → `'\ntouch /data/enable_uvc\n'`
  + `'\nsync\n'` executed (root shell at set time), SSID restored byte-exact
  (`DJI-ZV900-0A08` verified by read-back), then `'\nreboot\n'` **rebooted the device
  over DUML** — it dropped off USB and returned as **`2ca3:0021` (diagnostic mode)**
  with **ADB up as `uid=0(root)`** (`context=u:r:su:s0`). The wireless module's shell
  has reboot rights over the main SoC; no physical power-cycle is needed, which
  GxVRX's flow does not know (their README requires one).
- **Session-root scan negative on this build:** the Toolya-style `0x07/0x60..0x6F`
  scan (payload `[0x01]`) produced ACKs only — no disconnect, no ADB. The ZV900 path
  is the marker file + reboot, not the session command.
- **System map (via root ADB, read-only):** `e3t_zv900`, Android 9
  (`e3t/e3t_zv900/e3t_zv900:9/PD1A.180720.031/19109:userdebug/test-keys` — userdebug
  **test-keys**, security patch 2018-09-05), 3× Cortex-A55, Linux
  `4.9.130-rt125` **PREEMPT_RT** (built 2025-02-26). eMMC 7.6 GB, MTK-style A/B pairs:
  `normal/system/vendor/tos/scp` + `_2` twins, `factory/cali/blackbox`, dm-0 (verity)
  on `/system`. Same agent architecture as our G3 work: `dji_sdrs_agent`,
  `dji_config_store`, `dji_fcdump`, `dji_network` all running; `irq/66-video-tx`
  thread present. **SELinux wall even for the su domain:** `getenforce`, `ls /dev`
  and `/proc/meminfo` are denied despite uid 0 (same wall documented for G3 in
  `ap-entry-surfaces.md`; `setenforce 0` is also blocked from this context).
- **Next on this unit:** O4-PHY extraction from the ZV900 Pigeon/modem firmware
  (Ghidra index already published, commit `c37ac9e`), and testing whether the
  G2 analog pipeline (built on 10.00.81.84) runs on V01.05.

## 3. Mapping to this repository

- Our Python DUML client (`tools/` + `findings/protocol/duml-and-duss.md`) already
  speaks the frame format; porting `getVersion`/`getSsid`/`setSsid` is three commands.
- Persistence model differs from N3/G3: no `sys_perf`/blackbox dance — the marker file
  IS the persistence (`/data/enable_uvc`).
- Unknowns for the bench day: (1) does the ZV900 radio carry a Sparrow2-generation die
  (the LK/brload methodology may port) or something newer; (2) which fw builds are on
  current retail units; (3) whether `/data/enable_uvc` survives firmware updates.
- Ethics/safety note (their own words, agreed): brick risk is real; firmware updates
  from a rooted unit are unverified — do not update over a rooted goggle.

## 4. Related

- [poc-backlog.md](../sdr/poc-backlog.md) §3.1 — this track's queue entry.
- [g3-root-and-comparison.md](g3-root-and-comparison.md) — the G3 session-root method
  (Toolya `07/60..65`) for comparison; the ZV900 vector is a *different* command family
  (SSID shell injection vs session-root).
- GxVRX README: "Goggles3: Not started, no root" — our G3 surface map is directly
  shareable with them when a channel opens.
