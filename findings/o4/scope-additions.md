# O4 bench scope additions — controllers, G3 binding and O4+/Avata 360

**Status:** scope and test questions only; no measurements for these targets
yet. Complements [`o4-drone-test-plan.md`](o4-drone-test-plan.md),
[`o4-air-unit-hardware.md`](o4-air-unit-hardware.md),
[`../firmware/o3-compat-on-goggles.md`](../firmware/o3-compat-on-goggles.md) and
[`../protocol/g3-mb-route-map.md`](../protocol/g3-mb-route-map.md).

---

## 1. Motion 3 and RC-N3 — same ODJI routine, own profile

Targets to put through read-only identification, session root/ADB probing,
recon and verified backup alongside the O4 Air Unit and O4 Air Unit Pro.

- **Do not assume the O4 profile.** `o4_safe_restore.py` is hard-scoped to
  `e3t_za530*`; controllers have different SoCs, partitions and blackbox
  destinations. `o4_identify.py` defaults to USB `iProduct` prefix `O4` and
  will ignore a controller; enumerate USB descriptors first, then select or
  add a profile only after identity is known.
- **Existing G3 map:** the RC appears as MB host `0x60` (plus `0x65`) in AMT,
  sec_upgrade, sdrs_agent, diag and gls_sdr tables; RC-N3/Motion 3 traffic is
  one DUML hop from `vt_gnd` (sdrs/gfsk/wl_manager). The G3 logs
  `DUSS6F gfsk_agent: gfsk_link_mgr_query_peer_rc_info` every 1 s and
  `DUSS6C report_pigeon_state_2_wlm`; `tools/controllers/rc_watch.sh` tails
  these into `/data/local/tmp/rc_events.log`. `rc_usb_probe.py` is the
  existing USB probe (`--iface 1` for the MI1 path) but the earlier pass never
  had a controller physically present.
- **Capture for each controller:**
  - USB descriptors / VID:PID / `iProduct` / `iSerial` (hash serials), interface
    and endpoint layout, `dmesg` attach/rebind;
  - DUML version/host map and identity XML, `dji.json`, `device_info.json`,
    partition table and firmware/OTA manifest;
  - root entry surface and reply codes (is there a `dji_blackbox` `19/31`
    handler, at which dst, from which src, filtered or not?);
  - Android/kernel/build/SoC/storage identity, SELinux posture;
  - controller↔Goggles 3 and controller↔O4 Air Unit/Pro pairing logs,
    `system.log` / `upgrade.log` DUSS events, `rc_watch.sh` capture;
  - radio/pairing modules and whether the unit runs O3, O4 or O4+ firmware.
- **Questions:** SoC/platform family (E3T, Eagle4 or other); whether ADB root
  is exposed and by which path; whether the controller can bind to O4 Air
  Unit/Pro; what the pairing exchange contains; whether Motion 3 shares the
  RC-N3 radio firmware or adds a separate O4+/O4 link personality.

---

## 2. Goggles 3 → aircraft that do not bind natively

Riebart's target list for the G3 compatibility gap: **Mini 3 Pro (O3)**,
**Mini 5 Pro (O4+)** and the **Lito series**. The G3 hardware/firmware supports
O3 and O4 Radio links officially, yet these aircraft do not bind.

Separate these hypotheses before changing anything:

1. **Binding allowlist / model identity** in G3 firmware (`dji.json`,
   compatibility tables, product/model IDs, `upgrade.log` DUSS63
   compatible-check cycle).
2. **Radio/PHY or firmware variant** — O3 vs O4 vs O4+; for example
   [`o4-link-phy.md`](o4-link-phy.md) already shows Mini 5 Pro O4+ using
   `15 kHz` / 2048 FFT while O4 Air 3S uses `30 kHz` / 1024 FFT. "O4+"
   is not one waveform.
3. **Pairing/security state** — binding table, keys, region/account or
   version-gated state (capture, do not assume).
4. **Firmware version gates** — `formal`/`enforce` windows, module IDs,
   `device_info.json` and `antirollback`.
5. **G3 vs N3 support difference** — G3 release notes list O3 from
   `01.00.0300`; the N3 release notes surveyed did not announce O3.

**Bench approach (read-only first):**

- Root the G3 and capture baseline `system.log`, `upgrade.log`, `dji.json`,
  pairing UI state and `device_info.json`.
- Pair a known-supported peer (O4 Air Unit / Pro) and a non-binding target
  (Mini 3 Pro O3, Mini 5 Pro O4+) on the **same G3 build**; diff the DUSS logs
  around discovery, selection, security exchange and link start.
- Use `tools/controllers/rc_watch.sh` plus direct `/blackbox/system/` reads;
  keep `upgrade.log` DUSS63 and `system.log` DUSS48/6C/6F/70/73 timestamps
  aligned.
- Compare the aircraft-side firmware metadata (module IDs, container sizes,
  `CP2`/L1C/CP hashes, `device_info`, OTA XML) without committing vendor
  binaries or keys.
- Only after the failure stage is known, test an isolated G3-side change
  with a verified backup; do not spoof a Remote ID or flight-control identity.

**Pass criterion:** record the exact stage where binding fails (discovery,
model allowlist, version check, security exchange, radio handshake or PHY
mismatch) with builds and logs from both sides.

---

## 3. Avata 360 "O4+" vs O4 Air Unit Pro / Lite

Question: what makes Avata 360 "O4+" compared with the standard O4 Pro/Lite,
and why do they carry different radio firmwares?

Compare against the existing baselines:

- O4 Air Unit / Lite: `e3t_za530`, `za530_lite`, product `0xb10000` modem
  containers, `CP2` capability `0xbe01`.
- O4 Air Unit Pro: `za530_pro` / `za5305`, `CP2` capability `0xbc01`.
- SDR 2 receiver: Eagle4 `eagle4_dt501`, distinct AP and radio firmware sets,
  separate RX/TX modem builds.
- O4+ link observation: Mini 5 Pro uses `15 kHz` / 2048 FFT and 1201-length
  multi-ZC; O4 Air 3S uses `30 kHz` / 1024 FFT and single 601-length ZC.

**Capture/compare:**

- Module and product identity (`iProduct`, host map, `dji.json`,
  `device_info.json`, module `0802`-style names).
- Modem firmware inventory and container/plain hashes only (`ap`, `cp`, `dsp`,
  `l1c`, `scp`, `bootarea`, `SDRH` blobs) plus TDD mode table, `E_DJI_BW`
  codes, `CP2` capability id, PWR/AMT/IPC differences.
- CP/L1C function-structure diffs vs O4 Lite/Pro and G3 (same-source
  relinked vs new modules) — offline, no binaries committed.
- Link PHY captures if an SDR is available: FFT/SCS, ZC length/root, CP
  lengths, modulation; DroneID raster/format differences.
- Binding behavior with G3 (if the Avata 360 aircraft is in the G3 test set)
  and whether "O4+" is a PHY generation, a product/region firmware branch, or
  both.

**Decision:** if O4+ is a different CP/L1C PHY generation (as the Mini 5 Pro
captures suggest), porting G3 reception/binding is radio-side work, not just
an allowlist. If the silicon and PHY tables match and only the product/radio
firmware branch differs, a binding path may be software-only.
