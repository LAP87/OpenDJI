# Firmware archive — N3 (`zv300`) and G3 (`zv902`)

Inventory of the local firmware archive (`opendji-archive/artifacts/firmware-archive`,
`.../ddd-2026-12-07`, `.../fw-*`, `references/repos/EklavyaSehraway/FreeFPV`).
Last checked 2026-12-13.

## What a profile needs vs what a package gives

- **Full OTA** (`V01.00.XXXX_<product>_dji_system.bin`) is the A55 system package. It
  gives the build, the A55 binaries, and the encrypted Sparrow2 images in
  `modem_firmware/sparrow2/`.
- **Sparrow2 images** (`ap.img`, `l1c.img`, `cp.img`) are `IM*H`/`PRAK`/`TBIE` containers.
  `ap.img` is the AP firmware, `l1c.img` the radio L1C, `cp.img` the CP.
- **Runtime addresses for a Raven profile** (AP symbols, `l1c_runtime`, `search_hold`,
  `gain`, band-4 sites) come from the **plaintext** Sparrow2 images or a live die.
  Offline un-signing with `dji_imah_fwsig.py` fails on `ap.img`: the head `PRAK`
  signature does not verify with the public DJI keys (the Sparrow2 product key is
  different). Only live dumps (`sparrow2-plaintext/`) or a unit on that build give the
  plaintext. So a new profile needs a unit/dump, not just the OTA.

## N3 (`zv300`, e3t_zv300) — complete for 0112–1300

| Version | Full OTA | Sparrow2 images | Notes |
|---|---|---|---|
| 01.00.0112 | `V01.00.0112_zv300_dji_system.bin` | `fw-0112` (ap 298688) | plaintext ZIP |
| 01.00.0200 | `V01.00.0200_zv300_dji_system.bin` | `fw-0200` | plaintext ZIP |
| 01.00.0300 | `V01.00.0300_zv300_dji_system.bin` | `fw-0300` | plaintext ZIP |
| 01.00.0400 | `V01.00.0400_zv300_dji_system.bin` | `fw-0400` | plaintext ZIP |
| 01.00.0500 | `V01.00.0500_zv300_dji_system.bin` | `fw-0500` | plaintext ZIP |
| 01.00.0600 | `V01.00.0600_zv300_dji_system.bin` | `fw-0600` | plaintext ZIP |
| 01.00.0900 | `V01.00.0900_zv300_dji_system.bin` | `zv300-0900` + `sparrow2-plaintext/` | **our unit**; plaintext AP/L1C/CP |
| 01.00.1000 | `V01.00.1000_zv300_dji_system.bin` | `fw-1000` | `19/31` sanitized |
| 01.00.1100 | `V01.00.1100_zv300_dji_system.bin` (Assistant) | — | `UFIE` encrypted; Sparrow2 not extracted |
| 01.00.1300 | `V01.00.1300_zv300_dji_system.bin` (Assistant) | — | `UFIE` encrypted; Sparrow2 not extracted |

N3 has no 0029/0100; the archive starts at 0112. Nothing published between 0112 and 1300
is missing.

## G3 (`zv902`, e3t_zv902) — gaps at 0400–0800, 1100, 1200, 1500

| Version | Full OTA | Sparrow2 images | Notes |
|---|---|---|---|
| 01.00.0029 | `ddd/V01.00.0029_zv902…` | `ddd/V01.00.0029/sparrow2` | |
| 01.00.0100 | `ddd/V01.00.0100_zv902…` | `ddd/V01.00.0100/sparrow2` | |
| 01.00.0200 | `ddd/V01.00.0200_zv902…` | `ddd/V01.00.0200/sparrow2` | |
| 01.00.0300 | `ddd/V01.00.0300_zv902…` | `ddd/V01.00.0300/sparrow2` | |
| 01.00.0400 | — | — | **missing** |
| 01.00.0500 | — | — | **missing** |
| 01.00.0600 | — | — | **missing** |
| 01.00.0700 | — | — | **missing (if published)** |
| 01.00.0800 | — | — | **missing (if published)** |
| 01.00.0900 | `ddd/V01.00.0900_zv902…` | `ddd/V01.00.0900/sparrow2` | |
| 01.00.1000 | `ddd/V01.00.1000_zv902…` | `ddd/V01.00.1000/sparrow2` | |
| 01.00.1100 | — | — | **missing (if published)** |
| 01.00.1200 | — | — | **missing (if published)** |
| 01.00.1300 | `ddd/V01.00.1300_zv902…` | `ddd/V01.00.1300/sparrow2` | |
| 01.00.1400 | `V01.00.1400_zv902_dji_system.bin` | `fw-1400zv902` | |
| 01.00.1500 | — | — | **missing (if published)** |
| 01.00.1600 | — | `FreeFPV/work/g3-sparrow2-fw1600-za530_pro-…` | **our G3 unit**; plaintext |

## Other products in the archive

- `za530` (O4 Air Unit): `V01.00.0400_za530_dji_system.bin`.
- `wa020` (Neo 2): `V01.00.0800_wa020_dji_system.bin`.

## Filling the gaps

The missing G3 versions are DJI releases; the local DDD2 (`DankDroneDownloader.exe`) and
the DJI Assistant are Windows tools. The DDD2 metadata for a version gives the
`sha256_published` to verify against. Add a downloaded package as
`firmware-archive/V01.00.XXXX_zv902_dji_system.bin` and extract the Sparrow2 images with
the same TBIE path used for the existing `ddd/V01.00.XXXX/sparrow2` trees.

Raven profiles can only be completed for a version with a plaintext Sparrow2 dump or a
unit on that build; the encrypted images alone do not carry the runtime addresses.
