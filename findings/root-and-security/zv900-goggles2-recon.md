# ZV900 (Goggles 2) Recon — Public Root Vector

**Status: ⚠️ static / source-analysis only (no hardware in this repo yet).**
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
