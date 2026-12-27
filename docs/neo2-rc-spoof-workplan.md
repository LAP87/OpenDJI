# Neo 2 + ELRS (Jumper Bumblebee) → FPV RC3 spoof — work plan

**Goal:** let a rooted DJI Goggles N3/G3 accept sticks from a Jumper Bumblebee (EdgeTX/ELRS) over USB-C HID, spoof the DJI FPV Remote Controller 3 presence/type in the goggles, and deliver Manual/Acro control to a DJI Neo 2 + Digital Transceiver over O4 — **without modifying or replacing hardware** (only software mods on the goggles and a USB-C cable).

**Non-goals / constraints**
- No soldering, no extra receiver/FC inside Neo 2, no replacement of goggles/transceiver/RC3.
- Bumblebee USB-HID is the primary hand input path; RF (ELRS/CRSF) is not expected to talk to DJI goggles.
- All work starts on the bench with props removed. No flight test until the bench gates in W6 pass.
- Repo scope note: OpenDJI has N3/G3/G2 findings, not Neo 2 firmware. Neo 2 behaviour must be treated as unverified until tested against a real unit.

**Update 2026-12-27 (live-verified bench):** the goggle DUSS `0x01/0x02` path to
`0x1c00` is UI-only. The actual stock relay is in Sparrow2 firmware: sending 13-byte
`0x01/0x02` to host `0x0e00` reaches the HIGH_TRA O4 stick channel and changes Neo 2
OSD flight mode (Normal/Sport/Manual, motors off); see
`findings/controllers/neo2-rc-spoof-live.md` §6. Manual mode mapping in that bench
test used `fswitch_selection_2_0=0x00` and `payload[12]` bits 2..3 `1=Manual`,
`2=Normal`, `3=Sport`.

**Working hypothesis (to be proven/falsified):**
```
Jumper Bumblebee (EdgeTX USB HID)
  → USB-C OTG host on rooted goggles
  → goggles mod reads axes/buttons
  → injects into goggles' internal RC representation / spoofs FPV RC3 peer
  → goggles' existing O4 relay sends sticks + Manual mode + arm state to Neo 2 Digital Transceiver
```
Fallback if the goggles RC path is too authenticated: emulate/replay the FPV RC3 2.4 GHz GFSK link from the goggles side (W4).

---

## Workstreams / subagents

| ID | Subgoal | Subagent | Output |
|---|---|---|---|
| W1 | Goggles RC ingress + RC3 pairing/identity/manual-mode gating map | `rc-ingress-map` | `analysis/subagents/neo2-rc-spoof/w1-rc-ingress.md` |
| W2 | Goggles → aircraft/transceiver RC relay: stick/mode/arm commands over O4/WLM/SDRS | `goggles-to-air-relay` | `analysis/subagents/neo2-rc-spoof/w2-relay.md` |
| W3 | Bumblebee USB-HID on goggles OTG + mod read/inject bridge | `hid-spoof-bridge` | `analysis/subagents/neo2-rc-spoof/w3-hid-bridge.md` |
| W4 | FPV RC3 2.4 GHz link / pairing spoof (bypass or fallback) | `rc3-link-spoof` | `analysis/subagents/neo2-rc-spoof/w4-rc3-link.md` |
| W5 | Neo 2 / Digital Transceiver Manual-mode gating and public/O4 evidence | `neo2-manual-gating` | `analysis/subagents/neo2-rc-spoof/w5-neo2-gating.md` |
| W6 | Mod architecture, bench harness, safety/failsafe and integration gates | `bench-mod-integration` | `analysis/subagents/neo2-rc-spoof/w6-integration.md` |

Every subagent: read-only on existing tracked files except its own output file; put scratch work under `/home/lenny/.hermes/cache/scratch/opencode/`; cite file paths/line numbers or URLs; separate **verified** from **hypothesis**; propose concrete next experiments.

---

## W1 — Goggles RC ingress + RC3 pairing/identity gating

Questions:
1. Which process/thread receives RC sticks from the 2.4 GHz controller link on N3/G3? Start from `gfsk_agent` (`gfsk_link_mgr_query_peer_rc_info`, `tools/controllers/rc_watch.sh`), `dji_glasses`, `dji_sys`, `dji_wlm`, `hdvt`.
2. What is the DUML/MB representation of RC input on the goggles? `findings/protocol/g3-mb-route-map.md` names MB host `0x60`/`0x65` = rc; map message ids, payload structs, who receives/sends them.
3. Where is the controller type/identity checked to enable Manual mode in the goggles menu (`Settings > Control > Remote Controller > Button Customization > Custom Mode > Manual Mode`)? What distinguishes FPV RC3 from RC-N3 / Motion 3?
4. What pairing/auth state does `gfsk_agent` require before `peer_rc_info` becomes valid? Is any of it spoofable in a user-space mod (function hook, MB message injection) without RF?

Deliverable: call graph with addresses/md5s from `findings/reversing/` where available, message tables, named hook candidates, and a concrete capture/bench experiment list (on rooted goggles, no RF first).

## W2 — Goggles → Neo 2/transceiver RC relay + Manual mode command

Questions:
1. Which DUML/DUSS/WLM path carries sticks/mode/arm from goggles to aircraft/transceiver? Inspect `dji_glasses`, `dji_sys`, `dji_wlm`, `sdrs_agent`, `hdvt` and repo command tables:
   - `0x01/0x02 uav_action_virtual_rc_joystick`
   - `0x01/0x0A` special TLV sticks (see public `Kolya080808/DJI-Link` reverse docs for Mavic Mini; check applicability)
   - `0x03/0x8E` FLYC joystick
   - `0x06/F1` etc.
2. What payload encodes sticks, 3-position mode switch (N/S/M), arm/start-stop, gimbal, buttons? Which sender/receiver roles?
3. Does Manual mode require a specific pairing flag, capability negotiation, or mode enum from RC3? Can a rooted-goggle DUML injection select Manual mode without a real RC3 RF link?
4. What happens when HID/stick stream stops — what failsafe must the mod send?

Deliverable: byte-level message catalog with confidence levels, exact injection frames for a bench test (props off), and open questions that require live capture.

## W3 — Bumblebee USB-HID + OTG host bridge on goggles

Questions:
1. Does Bumblebee EdgeTX USB-C simulator/HID mode enumerate on N3/G3 kernel 5.4.123-rt59 (`hid`, `usbhid`, `joydev`, `evdev`, `uinput`)? Inspect repo live-surface findings and kernel config/module lists; design a minimal probe (no ADB conflict or host-mode note).
2. USB-C OTG host mode constraints: `otg_state`, ADB drop, VBUS sourcing (repo says unverified), keep-awake/suspend, self-powered Bumblebee. What is the cleanest topology (USB-C direct vs powered hub)?
3. How can an OpenDJI mod read HID axes/buttons and inject them? Options: uinput virtual device, LD_PRELOAD hook in `dji_glasses`/`gfsk_agent`, MB socket injection from a service-context process, or injecting into `gfsk_agent` state. Note G3 LSM/service-domain boundary from `findings/protocol/g3-mb-route-map.md`.
4. Mapping: 4 axes (roll/pitch/throttle/yaw) + mode switch (Manual), arm/start-stop, gimbal dial, shuttered buttons; calibration/ranges/deadband/inversion; failsafe on HID disappearance.

Deliverable: probe command list, kernel/driver findings (static where possible), a concrete mod skeleton design (files/hooks/permissions), and host-side parser/test plan for HID reports.

## W4 — FPV RC3 2.4 GHz link / pairing spoof

Questions:
1. Which hardware in N3/G3 handles the FPV RC3 link: `1403` GFSK module, Pigeon, or another path? Reconcile `findings/sdr/radio-control-and-telemetry.md` §5 + `findings/protocol/g3-mb-route-map.md`.
2. What is known about pairing/auth/framing (AES-CCM v1, APP_PAIR/APP_SLEEP, gfsk agent commands)? Is the controller identity authenticated, or only presence + proprietary GFSK frames?
3. Can a rooted-goggle mod bypass RF entirely by injecting RC peer info? If not, what would RF capture/emulation require (frequency/hopping, modulation, burst timing) and can the goggles' own SDR/1403 observe it?
4. Is there a simpler replay/spoof of RC3 pairing from a rooted goggle or a separate SDR? State clearly whether this needs extra hardware (which would violate the no-hardware constraint).

Deliverable: evidence-backed verdict on whether W4 is needed as fallback, capture plan, and go/no-go criteria.

## W5 — Neo 2 / Digital Transceiver Manual-mode gating

Questions:
1. Official Neo 2 manual / FPV RC3 manual facts (local copies were fetched to `/tmp/neo2_manual.txt`, `/tmp/frc3_manual.txt` if still present; re-fetch from DJI CDN if not):
   - Manual mode only with FPV RC3; enabled in goggles menu; max distance >=30 m; entry-level limits.
   - FPV RC3 links to goggles (2.4 GHz) and goggles link aircraft; Digital Transceiver required for O4/goggles.
2. Public evidence on Neo 2/O4 air unit RC link, manual-mode checks, virtual stick acceptance, pairing/authorization. Check repo `findings/o4/`, `docs/`, `references/repos/`; public sources if reachable (GitHub, DJI docs). Keep verified vs rumor separate.
3. What bench-visible telemetry can tell us whether Neo 2 accepted Manual mode (goggles UI, flight mode telemetry, DUML responses, O4 link status)? What does Neo 2 do if mode switch is sent without valid RC3 identity?
4. Safety: what is the minimum safe bench setup (props removed, motor disabled, tether, kill switch) and what failure modes must be assumed?

Deliverable: go/no-go gate list for Neo 2 acceptance, documented manual quotes/links, and bench observation protocol.

## W6 — Mod architecture, bench harness, safety/integration

Questions:
1. Review `mods/` loader, injection capabilities (`mods/README.md`, `mods/loader`, `mods/mods/input-guard`, `headtrack` mods) and how a new `neo2-rc-spoof` mod should be structured, including config file and logging.
2. Design the staged validation ladder:
   - Gate 0: host-side parsing tests (HID report → 4 axes/mode/buttons).
   - Gate 1: rooted goggles + Bumblebee enumerated, no aircraft link.
   - Gate 2: goggles linked to Neo 2/transceiver on bench, props off, verify spoofed RC3/manual UI and telemetry only.
   - Gate 3: motors disabled/blocked or on a restrained test rig, verify failsafe/kill switch and no unexpected motor start.
   - Gate 4: only after all prior gates pass, controlled flight test with safety observer.
3. Define failsafe invariants: neutral/stop on HID loss, watchdog, explicit kill switch, no auto-arm, rate limiting, logging of every injected frame, ability to restore stock with `--stop`.
4. Identify likely blockers/decision points from W1–W5 and prepare integration plan for whichever injection point wins (service hook vs MB/DUML injection).

Deliverable: architecture diagram/text, file plan, test matrix, safety checklist, and integration order once W1–W5 report.

---

## Decision tree

- If W1/W2 show the goggles RC relay accepts user-space/MB injection and Manual mode is just a controller-type flag → implement `Bumblebee HID → goggles RC pipeline` mod (preferred, no RF spoof).
- If Manual mode requires RC3-only signed/auth state not spoofable → either find a hook that fakes RC3 state in `gfsk_agent`/`dji_glasses` or fall back to W4 RF emulation (may require extra RF hardware, so re-check constraint).
- If goggles kernel lacks HID/uinput or USB host cannot be made to work without ADB loss → consider Bumblebee PPM capture hardware (violates no-hardware) or a different wired input path; report blocker early.
- If Neo 2 rejects spoofed/manual commands at O4/FC level → stop and report no-go; do not attempt flight.
