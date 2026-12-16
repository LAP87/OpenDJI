# O4 Air Side — Root, Link & Signals

Reference material for the **O4 generation air side**: the O4 Air Unit / "O4 Lite" (`za530`),
O4 Air Unit Pro (`za5305`), the O4/O4+ video link, O4 DroneID, and the SDR Transmission 2
(`DST-2501`) product that shares the board family.

Status key: ✅ live-verified by us · ⚠️ third-party / static / partial · ❌ disproven (scoped).

> **Scope boundary.** This category holds *air-side* material. The goggles' own Sparrow2
> radio, analog reception and UI work stay in [`../sdr/`](../sdr/sparrow2-architecture.md) and
> [`../mods-and-ui/`](../mods-and-ui/mod-framework-and-bionic.md). Our own O4 hardware plan — the one written
> against the units on our bench — is [`../root-and-security/o4-airunit-attack-plan.md`](o4-airunit-attack-plan.md);
> this category does not replace it.

---

## Documents

| Document | Summary | Status |
|---|---|---|
| [`o4-lite-root.md`](o4-lite-root.md) | `dji_blackbox` `19/31` command injection on `za530` at dst `0x1D`: wire format, DUML frame, reply codes, firmware/root/ADB/anti-rollback matrix, ADB composition fix, one-byte SELinux flip, host tooling | ⚠️ third-party live |
| [`o4-link-phy.md`](o4-link-phy.md) | O4/O4+ video-link PHY: ZC lengths/roots, FFT and subcarrier spacing per model, CP, QPSK/64QAM recovery, receiver stages, dataset format | ⚠️ third-party |
| [`o4-droneid.md`](o4-droneid.md) | O4 DroneID: `AA/CRYP` + `87/INFP` packet chain, SM2/AES-128-CTR model, packet and telemetry field offsets, 8- vs 9-symbol PHY, frequency raster and hopping, crypto status | ⚠️ mixed |
| [`o4-droneid-raster.csv`](data/o4-droneid-raster.csv) | Frequency centres and hop schedule, by generation, with source grade | ⚠️ mixed |
| [`o4-droneid-telemetry.csv`](data/o4-droneid-telemetry.csv) | Decrypted `INFP` telemetry field map (offset, type, scale) | ⚠️ third-party |
| [`o4-phy.csv`](data/o4-phy.csv) | Per-model OFDM/ZC parameters | ⚠️ third-party |
| [`o4-gyro-telemetry.md`](o4-gyro-telemetry.md) | "GyroGate": ICM-40609-D / I469D, `INTF_CONFIG1` `0x4D`, reproduction, false-rotation signature, `djmd` 1 kHz attitude track layout, repair approaches and limits | ⚠️ third-party |
| [`gyrogate-icm40609d.csv`](data/gyrogate-icm40609d.csv) | Register values, false-rotation statistics, track parameters | ⚠️ third-party |
| [`sdr-transmission-2.md`](sdr-transmission-2.md) | SDR Transmission 2 (`DST-2501`): topology, USB/AOA path, DUML command table for gimbal and camera, stick range, observed limits, relation to O4 | ⚠️ third-party live |
| [`sdr2-duml-commands.csv`](data/sdr2-duml-commands.csv) | `cmd_set`/`cmd_id` table with receivers and payloads | ⚠️ third-party |
| [`ecosystem-and-sources.md`](ecosystem-and-sources.md) | Repo map: what each of the 24 reference trees contributes, what is already covered here, and what is safe to re-implement | ⚠️ survey |

---

## What is solid, and what is not

**Solid enough to build on:**

- The `19/31` injection point, reply codes and USB pipe are byte-consistent with the goggles'
  `dji_blackbox` handler we measured ourselves; only the destination byte differs.
- DUML framing, `pack-id` math and the CRCs are the same protocol documented in
  [`../protocol/duml-and-duss.md`](../protocol/duml-and-duss.md) and [`../LEXICON.md`](../LEXICON.md).
- The O4 `AA/CRYP` / `87/INFP` packet roles and the SM2-wrapped-session-key model are
  publicly confirmed by more than one party.
- The ICM-40609-D register difference is from the vendor datasheet and reproduces on a bench.

**Not solid:**

- Anything marked *single public claim* — notably `dst 0x1D` on retail air units, the
  `za530` ↔ retail-name mapping, and every "all O4 devices behave the same" statement.
- The O4 DroneID decryption path: no public reproducible dongle-free decoder exists.
- SDR Transmission 2 command IDs were observed on an Osmo Pocket 4 Pro, not on an O4 air unit.

**Deliberately excluded:** redistribution of firmware, vendor binaries, extracted rootfs
images, and real session keys or flight tracks. See [`../../CONTRIBUTING.md`](../../CONTRIBUTING.md).

---

## Evidence labels used here

| Label | Meaning |
|---|---|
| **live (ours)** | Measured on our hardware; would be ✅ |
| **third-party live** | Author reports a run on real hardware, with code or transcript |
| **static** | Read out of a binary, image, datasheet or filing |
| **public spec** | Published protocol description with reference code or test vectors |
| **public claim** | Stated publicly, implementation or key material not released |
| **open** | Unresolved in public sources |


## Full index summaries (from findings/README.md)

Third-party and static material for the air units and the SDR 2 link. Category index:
[`o4/README.md`](README.md). Our own hardware plan stays in
[`o4/o4-airunit-attack-plan.md`](o4-airunit-attack-plan.md).

| Document | Summary | Status |
|---|---|---|
| [`o4/o4-lite-root.md`](o4-lite-root.md) | `za530` `dji_blackbox` `19/31` RCE at dst `0x1D`: payload, frame, reply codes, fw/root/ADB/anti-rollback matrix, ADB composition fix, `0x011c5998` SELinux byte, host tools | ⚠️ third-party live |
| [`o4/o4-link-phy.md`](o4-link-phy.md) | O4/O4+ video-link PHY: 30 kHz/1024-FFT (Air 3S) vs 15 kHz/2048-FFT (Mini 5 Pro), ZC 601/1201, roots, CP, QPSK/64QAM, MAT dataset format | ⚠️ third-party |
| [`o4/o4-droneid.md`](o4-droneid.md) | O4 DroneID `AA/CRYP` + `87/INFP`, SM2/AES-128-CTR model, packet and telemetry offsets, 8- vs 9-symbol PHY, 7-centre raster and 163.84 s supercycle, crypto status | ⚠️ mixed |
| [`o4/o4-gyro-telemetry.md`](o4-gyro-telemetry.md) | "GyroGate": ICM-40609-D / I469D, `INTF_CONFIG1 0x4D`, bench and flight signature, `djmd` 1 kHz quaternion track, six repair tools and their limits | ⚠️ third-party |
| [`o4/sdr-transmission-2.md`](sdr-transmission-2.md) | SDR Transmission 2 (`DST-2501`): AOA path, full DUML command table for gimbal/camera, stick encoding, UDP wrapper, observed limits, O4 overlap | ⚠️ third-party live |
| [`o4/ecosystem-and-sources.md`](ecosystem-and-sources.md) | Repo map for all 24 reference trees: contribution, grade, licence, coverage, safe-to-reimplement list, gaps | ⚠️ survey |


## Additional reports

| Document | Summary | Status |
|---|---|---|
| [`o4/o4-airunit-attack-plan.md`](o4-airunit-attack-plan.md) | Air-side plan for O4 Air Unit / Pro (`za530`/`za5305`): same `dji_blackbox` `19/31` RCE at dst `0x1D`, identical USB DUML pipe (`2ca3:0020` MI4 `0x04/0x85`), goggles-route fallback (`ve_air 0x82/0x86`, `s_to_p_air 0xf2`), `UFIE`/PRAK limits, first-session steps and payload list | ⚠️ plan |
