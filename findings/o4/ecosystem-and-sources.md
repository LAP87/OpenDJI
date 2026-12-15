# O4 / SDR 2 Reference Ecosystem

Map of the reference trees cloned under `references/repos/` for this category: what each one
actually contributes, how strong the evidence is, its licence, and whether its knowledge is
already captured in OpenDJI.

⚠️ Survey of third-party work. Nothing here is vendored into the build; `references/` is
gitignored research input.

---

## 1. O4 root / DUML / air side

| Tree | Contributes | Grade | Licence | In OpenDJI |
|---|---|---|---|---|
| `He-no3opbc9l/dji-o4-root` | `za530` `19/31` root, wire format, reply codes, firmware/ADB/anti-rollback matrix, SELinux byte, host tools | third-party live | none declared | [`o4-lite-root.md`](o4-lite-root.md) |
| `Jamie2020/dji-o4-root` | empty fork of the above | — | none | nothing new |
| `Rhys-liuliu/dji-goggles-o3-compat` | O3-vs-O4 compatibility: firmware container (`IM*H`, `UFIE`, scramble), G3 plaintext vs N3 encrypted, `wlm_cfg.json`, `libwlm.so` symbol/behaviour analysis, DUML probe | third-party live + static | MIT | firmware/container facts → [`../root-and-security/crypto-and-containers.md`](../root-and-security/crypto-and-containers.md) and [`../firmware/`](../firmware/zv300-firmware-matrix.md); the O3 verdict is written up in [`../firmware/o3-compat-on-goggles.md`](../firmware/o3-compat-on-goggles.md) |
| `456erddgr/OpenRC2` | RC 2 / RC Pro / RC Plus 2 → EdgeTX port: HAL, UDP/CRSF bridge, stick path and rate measurements | third-party live | GPL | not extracted; RC-side, not air-side |

## 2. O4 link / DroneID / RF

| Tree | Contributes | Grade | Licence | In OpenDJI |
|---|---|---|---|---|
| `luyii-code-1/dji-ocusync-droneid-research` | O4 `CRYP`/`INFP` packet layout, SM2/AES model, telemetry offsets, 8- vs 9-symbol PHY, raster presets, evidence ledger | mixed (see source labels) | GPL | [`o4-droneid.md`](o4-droneid.md) |
| `huangjiansheng321-cloud/dji-drone-ocusync-research` | O4/O4+ video-link PHY: ZC lengths/roots, FFT, SCS, CP, QPSK/64QAM recovery, MAT dataset | third-party | none declared | [`o4-link-phy.md`](o4-link-phy.md) |
| `juanmicl/tacet` | Bench RF signature of the O4 video link (SNR, flatness, duty, channel agility) + ELRS detector | third-party live | MIT | [`o4-droneid.md`](o4-droneid.md) §5 |

## 3. O4 gyro / telemetry

| Tree | Contributes | Grade | Licence | In OpenDJI |
|---|---|---|---|---|
| `vadimbryl/o4fix` | Root-cause report: ICM-40609-D, `INTF_CONFIG1` `0x4D`, bench reproduction, flight statistics, `djmd` track layout, burst repair | third-party live | MIT | [`o4-gyro-telemetry.md`](o4-gyro-telemetry.md) |
| `parhipov/DJIFix` | Video-as-reference repair, external motion-data output, GyroGate summary | third-party live | MIT | same doc |
| `steamvogue/djgyrofix` | Bounded smoothing, scan/fix/revert, honest negative results | third-party live | GPL | same doc |
| `shoeys-for-newey/o4-gyro-surgeon` | SLERP bridging of user-selected windows + `twitchmap.py` verification | third-party | MIT | same doc |
| `sigsegv0x0b/gyrodoctor` | Rust core, three-pass detection, lossless chunk merge, Android app | third-party | GPL | same doc |
| `jiri-fpv-zone/RockSteadyFix` | Optical-flow repair for footage shot with RockSteady on | third-party live | GPL | same doc |

## 4. SDR Transmission 2

| Tree | Contributes | Grade | Licence | In OpenDJI |
|---|---|---|---|---|
| `cherrywalter/osmo4p-sdr2-rc-bridge` | AOA enumeration, DUML command table for Pocket gimbal/camera, stick encoding, UDP wrapper, observed limits | third-party live | GPL | [`sdr-transmission-2.md`](sdr-transmission-2.md) |

## 5. Goggles-side trees that also touch O4

These are goggles/analog projects, but they matter here because they carry the same
`dji_blackbox` root method, N3 persistence notes, or O4 pairing facts.

| Tree | Contributes | Grade | Licence | Note |
|---|---|---|---|---|
| `morrob955/OpenGoggles` | Goggles 3 persistent root + analog mods, installer | third-party live | MIT | contains copies of OpenDJI findings |
| `LeZed97/OpenG3` | Boot-persistent G3 modding, provisioning/safety docs | third-party | AGPL | mod platform, not O4 |
| `SkinyShark/djAI` | Analog FPV on G3, built on OpenDJI | third-party | MIT (© LAP87) | derivative of our tree; no new O4 facts |
| `TamairNV/analog-n3` | N3 analog variant, same `bb_event` method | third-party | GPL | derivative of our tree |
| `instant-picture/GogglesRoot-OpenDJI` | One-click root installer driving OpenDJI artefacts | third-party | MIT | packaging only |
| `pdrohm/goggles3-analog-sdr` | G3 analog RX on internal radio | third-party | AGPL | Sparrow2 analog |
| `FelipeCris/wtf-g3` | G3 Sparrow2 modem/DSP firmware matrix, FM/CVBS demod | third-party | MIT | Sparrow2 analog |
| `devilcg/aerorush-demod` | Software 5.8 GHz FM/NTSC demodulator | third-party | none declared | Sparrow2 analog |
| `neonlightzz/goggles-v2-analog-sdr` | Goggles V2 analog SDR PoC | third-party | MIT | G2 analog |
| `jesuslg123/dji-goggles-v2-analog` | Goggles V2 analog RX | third-party | GPL | G2 analog |
| `mojavemesa-lgtm/fuck-visor` | G3 analog via internal radio (same tree as `free-visor`) | third-party | GPL | Sparrow2 analog |

The goggles-side material belongs to [`../sdr/`](../sdr/sparrow2-architecture.md) and
[`../mods-and-ui/`](../mods-and-ui/mod-framework-and-bionic.md); it is listed here only to keep the O4
inventory complete.

---

## 6. What is safe to re-implement

Per [`../../CONTRIBUTING.md`](../../CONTRIBUTING.md), we take facts and methods, not code or
assets.

**Safe (facts / methods / protocol observations):**

- DUML frame layout, CRC parameters, pack-id math, reply codes.
- The `19/31` payload shape and the `0x1D` destination (as a claim to verify, not a
  guarantee).
- O4 DroneID packet roles and field offsets; the SM2/AES model.
- OFDM/ZC parameters and the raster table, with source grades attached.
- `djmd` track layout (1 kHz, duplicated, `[w,x,y,z]`) and the ICM-40609-D register fact.
- AOA enumeration sequence and the SDR 2 command IDs.

**Not safe to copy:**

- Any code from GPL/AGPL trees into our MIT tree. Facts may be re-expressed; source may not.
- Prebuilt binaries (`selinux_permissive`), firmware, rootfs images, vendor blobs.
- Real session keys, flight tracks, serial numbers, or capture files with identifying data.
- Whole documents from derivative trees that are themselves copies of our findings.

## 7. Coverage gaps

| Area | Status |
|---|---|
| `za5305` (Pro) root | assumed, not demonstrated |
| Firmware `0500+` hardening | unknown |
| O4 air-unit `bw_code` for 60/80 MHz | unknown |
| DroneID v3 follower | not implemented anywhere public |
| Dongle-free O4 DroneID decode | not public |
| SDR 2 command surface against an O4 (not Pocket) | unknown |
| Air-side sensor init path | encrypted firmware, unread |
