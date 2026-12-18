# ZV900 (Goggles 2) Recon — Public Root Vector

**Status: ✅ live on the bench ZV900 (2026-12-10): device identified, vector executed,
marker planted, root ADB active.** Static analysis came first (below), then the bench
day confirmed it (§2b). Public root was subsequently carried through the official
update to **V01.14** by OpenG2 (§5, 2026-12-18).
Everything below is verified against the public GxVRX source (`Twotoz/GxVRX`, MIT-free
to *read*; their tooling is a WebUSB browser app) — mapped onto our DUML client so the
ZV900 track can start the moment a Goggles 2 lands on the bench.

---

## 1. The device

- Codename family: `ZV900` = Goggles 2 (LEXICON); distinct from ZV902 (Goggles 3) and
  ZV300 (N3). Display pipeline references a `pigeon` channel name (`zv900_liveview_pigeon_chn`,
  `analog-cpu-re.md`) — a different display path than the goggles we cover.
- Root ADB status per GxVRX: **fw V01.05 (build `10.00.70.96`) exploitable**, V01.14
  (build `10.00.81.97`) not **directly**; OpenG2 carries root across the official
  update by keeping the `/data/enable_uvc` marker (see §5). The GxVRX firmware gate reads
  the version reply minor at offset 19 (22-byte reply, command `00/01`).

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
- **Next:** power-cycle the goggles (physical), then ADB should enumerate rooted
  (GxVRX's diagnostic PID `2ca3:0021`); then identity XML, partition map, radio-die
  family dump (Sparrow2 generation or newer), and the LK methodology port.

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

## 5. Update 2026-12-18 — OpenG2 V01.14 root and post-root ecosystem

- **OpenG2 (unRealityWorks/OpenG2):** public ZV900 root project. On V01.05 its
  `host/enable_adb.py` performs the same SSID injection as GxVRX to create
  `/data/enable_uvc`; the marker is preserved by the official update to V01.14
  and the new firmware still launches `test_usb_property.sh 1`, giving root ADB
  on PID `2ca3:0021`. Upstream reports one end-to-end unit on 2026-12-09 and
  issue #5 has an independent tester confirmation on `V01.14.0000`. The project
  explicitly labels Analog SDR as **in progress, nothing to use yet**. Its
  `host/probe.py` is a read-only DUML sweep for Integra/stock G2; an issue #8
  probe reported a Goggles 2 on `01.11` with module `10.00.81.54`.
- **OpenG2 fork `350d/OpenG2` (post-root notes):** adds code not in upstream:
  SELinux permissive by writing one mapped kernel word (`selinux_enforcing`,
  physical `0x12c85b4` on the author's build) with `busybox devmem`; a
  `ptrace` + remote-`dlopen` injector for the live `dji_glasses` process and a
  `DisplayPortProcess` detour that exposes unused MSP `attr` bits 2–7; a
  one-shot boot autostart via `upgrade_test load_cmd` in
  `/cache/upgrade_test/`; and a display-plane screenshot tool. The fork README
  says its V01.14 unit reports `ro.dji.build.version` `10.00.81.84`
  (2025-02-26), whereas other V01.14 reports give `10.00.81.97`; treat all
  hard-coded addresses (including `0x12c85b4`) as build-specific until
  re-derived on the target image. None of this is a flashing/persistence patch;
  `devmem` and injected code are volatile and revert on reboot.
- **`devilcg/pigeon-view`:** an AGPL-3.0 scaffold for fullscreen G2 display-plane
  injection (Stage B, external SDR → `dji_glasses`/plane 6) and a Stage C
  research backlog for fully internal Pigeon radio reception. It is explicitly
  untested on hardware and does not yet ship a working analog path; it is useful
  as a display-plane/test_disp reference and task list.
- **`AndriiShramko/shramko-analog-fpv-link` issue #75:** G2 owner `350d`
  confirmed on a rooted V01.14 unit that the radio is Pigeon `2ca3:5002` / RTA7,
  not Sparrow2; the decode side is portable, the receive path is G2-specific.
  This matches our Pigeon map.

Sources: <https://github.com/unRealityWorks/OpenG2>,
<https://github.com/350d/OpenG2>,
<https://github.com/devilcg/pigeon-view>,
<https://github.com/AndriiShramko/shramko-analog-fpv-link/issues/75>,
<https://github.com/Ammaar-Alam/goggles-bridge>.
