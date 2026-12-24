# ZV900 (Goggles 2) Firmware Package Matrix

**Status: ✅ all 15 public ZV900 packages (`01.01.0000`–`01.15.0000`) downloaded and SHA-256 verified on 2026-12-23; all 15 `2805` modules were live-decrypted/verified on a rooted G2, extracted to plaintext trees and fully Ghidra-indexed on 2026-12-23/24. The binaries are kept off-repo; only this manifest and summary tables are committed.**

Source: the DankDroneDownloader web catalog (`https://www.dankdronedownloader.com/DDD2/app`) for the first 11 packages, plus the four later builds (`01.11.0000`, `01.12.0000`, `01.14.0000`, `01.15.0000`) added to the local archive on 2026-12-18. Local archive: `~/dji-firmware/zv900/` with `manifest.tsv`.

> **Safety:** these package copies are for offline analysis only. Do not raw-write or raw-flash them. Device update/recovery uses the official DJI Assistant path only; never write `/system`, boot partitions, or boot-control env by hand.

## Complete public catalog (15 builds)

| Formal | `ro.dji.build.version` | Category | Package size (B) | Package SHA-256 | `2805` size (B) | `2805` header date | Release `from` → `expire` |
|---|---|---|---:|---|---:|---|---|
| `01.01.0000` | `10.01.27.52` | Other | 185,589,760 | `943E88AE96F1BCA051EE80AE82B189F96220F7FD2AA41D35012568A92512045C` | 185,417,920 | 2022-08-18 | 2022-08-23 → 2023-08-23 |
| `01.02.0000` | `10.00.50.55` | Other | 194,385,920 | `C2FE799598E64FAFABEA53D0F5A0AE03F5CC39D86408019C5935D3BEF461EB64` | 194,212,128 | 2022-11-10 | 2022-11-15 → 2023-11-15 |
| `01.03.0000` | `10.00.60.36` | Other | 206,888,960 | `DA68F0934F4D84E30D7B9C7A02D1189EAF22E3A4DF75268040601B302AEEE776` | 206,711,904 | 2022-12-05 | 2022-12-07 → 2023-12-07 |
| `01.04.0000` | `10.00.60.48` | Other | 207,134,720 | `664D420E2545EE56CB9EBAD0171EC082E3D2AF01EDCA2FB73D7E990935589A92` | 206,964,096 | 2023-01-04 | 2023-01-05 → 2024-01-05 |
| `01.05.0000` | `10.00.70.96` | Aircraft | 222,033,920 | `5AEE1A6835C0396A495173B75A8648FE783DFCA26003D297195A4B1C69DE5676` | 221,856,288 | 2023-03-16 | 2023-03-27 → 2024-03-27 |
| `01.06.0000` | `10.05.00.78` | Other | 216,586,240 | `3F5774A74EEC82247190F4BCBA0698180750B70DB8145A736AE30C6F1357CDD9` | 216,411,520 | 2023-04-21 | 2023-04-25 → 2024-04-25 |
| `01.07.0000` | `10.05.72.11` | Other | 228,075,520 | `9E3C0879FF7835C23D047A4EB2513EFA3E562091F677FD10359B255885F424EE` | 227,901,920 | 2023-06-27 | 2023-07-18 → 2024-07-18 |
| `01.08.0000` | `10.00.74.76` | Other | 230,615,040 | `8B2106243C0404ABD597DEF28B5A4B9AE35BCDCC70BA27EEFA9FE575883FE1A6` | 230,439,712 | 2023-09-19 | 2023-09-21 → 2024-09-21 |
| `01.09.0000` | `10.05.75.27` | Other | 232,540,160 | `ADA4A84E97773D1393E5752F10E0E58C8319686AD8CB5EA155BC5A2966DD8BC4` | 232,363,968 | 2023-12-21 | 2023-12-21 → 2024-12-21 |
| `01.10.0000` | `10.00.79.45` | Other | 231,843,840 | `F68AC8D9CDD0C68D53B3A7CD957371CF83010E0B962B096ACD0B9F029F746CBC` | 231,664,288 | 2024-05-16 | 2024-05-28 → 2025-05-28 |
| `01.11.0000` | `10.00.81.54` | Other | 232,253,440 | `3A4DFA16288C9509B30A1ED306FB92274974F2F0C4F03F53102C6B36CD436B3F` | 232,081,024 | 2024-12-25 | 2025-01-07 → 2026-01-07 |
| `01.12.0000` | `10.00.81.84` | Other | 232,468,480 | `65376B1443B556083638739420884263391F5C3E45F2857C037E7F4E88A5E138` | 232,292,512 | 2025-02-27 | 2025-03-05 → 2026-03-05 |
| `01.13.0000` | `10.00.81.94` | Other | 232,724,480 | `AB3B21A28CD1449DCEF306854539B36ECCB21D240DE5FE05B3B0A63D3BD8D175` | 232,552,288 | 2026-06-05 | 2026-07-02 → 2027-07-02 |
| `01.14.0000` | `10.00.81.97` | Other | 232,437,760 | `3F9475FDBD1FA3B266262042C85369426B58B2710386BB090AA43D16971CF0ED` | 232,265,920 | 2026-08-11 | 2026-10-19 → 2027-10-19 |
| `01.15.0000` | `10.00.81.98` | Other | 232,560,640 | `BDA9720FC46210D1925986ACC6609E882636F8794E121B53ADB4EACA33D51ED5` | 232,382,144 | 2026-11-03 | 2026-12-17 → 2027-12-17 |

All 15 package SHA-256 values match `~/dji-firmware/zv900/manifest.tsv` (re-verified 2026-12-23).

### Identity notes

- **`01.12.0000` is the matching package for the bench reference build `10.00.81.84`** (Android incremental `19109`, AP build date 2025-02-26). The earlier note that the bench build had no matching package is obsolete.
- The Pigeon rootfs inside `01.12.0000` reports `dji.build.version=10.00.81.85` (one patch digit above the AP `10.00.81.84`), with the same incremental `19109`. Treat AP and Pigeon build strings separately.
- `01.05.0000` (`10.00.70.96`) is the public G2 stock-mode SSID root-ADB target (OpenG2/GxVRX). `01.14.0000` (`10.00.81.97`) is the root-patched build cited by OpenG2/GxVRX and Tinkerglass.
- `01.15.0000` (`10.00.81.98`) is the newest public package (release date 2026-12-17).
- Every build from `01.02.0000` onward carries the same `2803` CPLD module (`34.08.30.02`, 164,128 B); `01.01.0000` is the only one with `34.07.26.06`.

## Package and module structure

Each `.bin` is a plain POSIX tar archive with three members:

- `zv900.cfg.sig` — 3,200 B `IM*H` v2 `PRAK`-signed, unencrypted XML config (`[release]`, module list, versions, sizes, MD5 values, `antirollback`, `enforce`, dates). All 15 local `~/dji-firmware/zv900-assistant/cfg/<formal>.cfg.sig` files are byte-identical to the tar members.
- `zv900_2803_*.pro.fw.sig` — CPLD module, 164,128 B, `IM*H` v2 `PRAK`/`UFIE` (encrypted).
- `zv900_2805_*.pro.fw.sig` — `ZV900_E3T` AP module, `IM*H` v2 `PRAK`/`UFIE` (encrypted).

All 15 `2805` headers have the same shape:

| Field | Value |
|---|---|
| Container | `IM*H` v2 (header version 2 / pkg format 2018) |
| Auth / encryption | `auth_alg=0x40003`, `auth_key=PRAK`, `enc_key=UFIE` |
| Header / signature / chunk | `0xE0` (224 B) / `0x180` (384 B) / 1 chunk |
| Payload size | module size minus 608 B |
| `anti_version` | `0` |
| `os` / `arch` / `compression` | `0` / `0` / `0` |
| Header date vs filename | header date is UTC (`date` field); filenames use the local build date, sometimes one day earlier |

All 15 configs declare:

- `antirollback="0"`, `antirollback_ext="cn:0"`, `enforce="0"`, `enforce_ext="cn:0"`; `expire` is exactly one year after `from`.
- Module `2805` group `ac`, `upgrade_order="1"`, `wait="2"`, `failure_repeat="2"`, `only_check_ver="false"`, `allow_skip="false"`; module `2803` group `rc`, `upgrade_order="3"`.
- Per-module `md5` and `md5_unsign` values are in the local cfg/manifest rather than repeated here.

## Live-build coverage and offline dumps

Only two public builds have unencrypted live `system`/`vendor` trees and decrypted Pigeon images available offline. These came from the bench G2's two slots, not from the sealed public packages.

| Formal | Android build | Incremental | Live/offline artifacts | Identity |
|---|---|---|---|---|
| `01.10.0000` | `10.00.79.45` | `13472` | `g2_ap_slot1/` (957 `system`+`vendor` files), `g2_ap_partitions/` slot-1 images, `g2_ap_slot1/pigeon_dec/` | AP build date 2024-05-16; Pigeon `dji.build.version=10.00.79.45`, kernel `4.9.130-rt125-g7603def9` (Thu May 16 04:14:42 CST 2024) |
| `01.12.0000` | `10.00.81.84` | `19109` | `g2_ap_slot2_raw/` (957 files), `g2_ap_full/` (active pull + `pigeon_dec`), `g2_display/`, `g2_display_full/`, `g2_ap_partitions/` slot-2 images, `g2-19109-live/` | AP build date 2025-02-26; Pigeon rootfs `dji.build.version=10.00.81.85`, kernel `4.9.130-rt125-gcc9451ceb` (Wed Feb 26 12:29:23 CST 2025) |

The AP partition dumps `normal`/`normal_2`, `tos`/`tos_2`, `scp`/`scp_2` and `boot0`/`boot1` are `PRAK`/`TBIE` sealed; no public TBIE key opens them. The `/system` and `/vendor` ext4 images are plaintext and fully extracted for these two builds. The Pigeon `normal.img`, `cp.img` and `info.img` containers use `PRAK`/`TBIE` and decrypt with the public `TBIE-2020-02` + `PRAK-2020-01` keys (3/3 `plain_cksum` verified) for both builds.

### Delta `01.10.0000` → `01.12.0000`

- **AP `/system` + `/vendor`:** both extracted trees have 957 regular files (excluding the extracted `pigeon_dec/` helper directory). 941 paths are shared; 173 of those files differ byte-wise. By area: 57 `system/lib64` libraries, 48 `system/lib/modules` `.ko` files, 29 `system/bin` programs, 17 Pigeon modem images under `vendor/modem_firmware`, 11 `system/etc` configs, 4 `vendor/etc` files, and the rest in `system/xbin`, `vendor/ta`, build props and `default.prop`.
- **Notable size changes:** `libew_gls.so` 67,060,328 → 67,979,952 B; `libWorkModeLiveview.so` 135,264 → 201,968 B; `libapp_util.so` 2,453,744 → 2,518,080 B; `dji_arhome` 280,656 → 283,056 B; `dji_glasses` 271,056 → 271,160 B. Display/media libraries (`libduml_hal.so`, `libduml_fb.so`, `libdisp_eng.so`, `libOmx*`, `libwlm.so`, `libduml_frwk.so`) all changed; function-level hashes differ in 69 indexed AP ELFs (`cross_build_ap_diff.tsv`).
- **Path changes:** the later slot moves several vendor binaries/init files into `system/` (`iriscfg`, `irisdbg*`, `libhwminijail.so`, configstore service) and adds `pigeon_za530` / `pigeon_za530_lite` modem data plus `optical_distortion_param.json`; the older slot has the corresponding files under `vendor/` and no `pigeon_za530*` directories.
- **Pigeon:** `normal_KERN.bin` and decompressed `normal_vmlinux.bin` changed (same decompressed size 17,424,384 B; build strings above), `bootarea_BLLK.bin` and `bootarea_BLFA.bin` changed, `normal_TZOS.bin`, `normal_LDTB.bin` and `info_SHRI.bin` are identical. `normal_LRFS` has 183 files in both; 45 files changed (40 ELF), including `dji_hdvt_gnd`, `dji_sys`, `libduml_util.so`, `libduml_hal.so`, `libwlm.so`, `libc.so`, `libLLVM.so`, `pigeon_modem.ko`, `adbd`, `init`, and the SELinux policy blobs.
- **Consequence:** AP and Pigeon code changed in both the 01.10 → 01.12 step and the surrounding release families; build-gated hooks/addresses (boot hook, SELinux word, UI/display offsets, Pigeon commands) must be validated per build, not carried across builds by assumption.

## Full 15-build plaintext trees and Ghidra index (2026-12-23/24)

Every official `2805` module was decrypted in place on the rooted G2 with
stock `/system/bin/dji_fw_verify` (see
[on-device-fw-verify-oracle.md](../root-and-security/on-device-fw-verify-oracle.md));
all 15 outputs matched their cfg `md5_unsign` values, were extracted to
`system`/`vendor` + Pigeon trees, and were fully indexed with Ghidra 12.2. The
global index deduplicated **9,768 ELF entries to 2,270 unique ELF hashes** and
**100 raw Pigeon entries to 54 unique variants**; canonical outputs contain
2,158,445 ELF function rows (2,158,321 non-empty hashes) and 389,714 raw
function rows. No vendor binaries or full index CSVs are committed.

| Formal | ELF entries | Raw Pigeon images | ELF function rows | Raw function rows | Total rows |
|---|---:|---:|---:|---:|---:|
| `01.01.0000` | 660 | 7 | 423,362 | 38,363 | 461,725 |
| `01.02.0000` | 660 | 7 | 424,460 | 38,360 | 462,820 |
| `01.03.0000` | 664 | 7 | 427,824 | 38,359 | 466,183 |
| `01.04.0000` | 664 | 7 | 427,874 | 38,391 | 466,265 |
| `01.05.0000` | 660 | 7 | 416,132 | 38,392 | 454,524 |
| `01.06.0000` | 660 | 7 | 421,654 | 38,392 | 460,046 |
| `01.07.0000` | 660 | 7 | 422,376 | 38,392 | 460,768 |
| `01.08.0000` | 660 | 7 | 425,051 | 38,392 | 463,443 |
| `01.09.0000` | 654 | 7 | 422,241 | 38,392 | 460,633 |
| `01.10.0000` | 638 | 7 | 419,931 | 38,392 | 458,323 |
| `01.11.0000` | 638 | 6 | 420,407 | 31,784 | 452,191 |
| `01.12.0000` | 638 | 6 | 420,452 | 31,784 | 452,236 |
| `01.13.0000` | 638 | 6 | 420,429 | 31,784 | 452,213 |
| `01.14.0000` | 637 | 6 | 419,646 | 31,784 | 451,430 |
| `01.15.0000` | 637 | 6 | 419,648 | 31,784 | 451,432 |

Per-build function rows in this table are unions over that build's unique ELF
and raw hashes; shared hashes are counted once per build.

## Per-build compatibility status

`Package` = package SHA-256 and cfg/header metadata verified offline. `Live code` = plaintext `system`/`vendor` plus decrypted Pigeon snapshot available offline (all 15 builds now have this via the on-device oracle and Ghidra index; hardware runtime behavior is still only live-verified for `01.10`/`01.12` unless noted). `Tinkerglass` = verified data-only runtime status from `contract/firmware.json`; every non-reference build stays read-only until validated on hardware.

| Formal | Package | Live code | Tinkerglass | Notes |
|---|---|---|---|---|
| `01.01.0000` | ✅ | ✅ (plaintext + index) | read-only | earliest public; unique CPLD `34.07.26.06` |
| `01.02.0000` | ✅ | ✅ (plaintext + index) | read-only | CPLD switches to `34.08.30.02` |
| `01.03.0000` | ✅ | ✅ (plaintext + index) | read-only | |
| `01.04.0000` | ✅ | ✅ (plaintext + index) | read-only | |
| `01.05.0000` | ✅ | ✅ (plaintext + index) | read-only | public stock-mode SSID root-ADB target |
| `01.06.0000` | ✅ | ✅ (plaintext + index) | read-only | |
| `01.07.0000` | ✅ | ✅ (plaintext + index) | read-only | |
| `01.08.0000` | ✅ | ✅ (plaintext + index) | read-only | |
| `01.09.0000` | ✅ | ✅ (plaintext + index) | read-only | |
| `01.10.0000` | ✅ | ✅ (`g2_ap_slot1` + plaintext + index) | read-only | old slot-1 live baseline; Pigeon kernel `g7603def9` |
| `01.11.0000` | ✅ | ✅ (plaintext + index) | read-only | |
| `01.12.0000` | ✅ | ✅ (`g2_ap_slot2_raw` / `g2_ap_full` + index) | **supported** | reference build `10.00.81.84`, Pigeon build prop `10.00.81.85` |
| `01.13.0000` | ✅ | ✅ (plaintext + index) | read-only | latest DDD-catalog package `10.00.81.94` |
| `01.14.0000` | ✅ | ✅ (plaintext + index) | read-only | `10.00.81.97`; public root vector reported patched |
| `01.15.0000` | ✅ | ✅ (plaintext + index) | read-only | newest public package `10.00.81.98` |

For the 13 builds whose hardware runtime was not directly exercised, root-ADB trigger, SELinux address/word layout, boot-hook timing, UI/input/GLFY deltas and live Pigeon behavior remain unverified on hardware. Static analysis is now available for every build from the on-device `dji_fw_verify` plaintext trees and Ghidra index; hardware validation still requires a live unit with read-only probes and official recovery.

## Downgrade / anti-rollback

**Package level: no anti-rollback floor.** Every one of the 15 packages has `antirollback="0"` / `antirollback_ext="cn:0"` / `enforce="0"` / `enforce_ext="cn:0"` on `[release]`, and every `2805` `IM*H` header has `anti_version=0`. The package itself does not request a minimum version.

**Device level: RPMB is the gate.** The ZV900 host ships `/system/xbin/dji_update_engine` (1,883,408 B) with the same `verify_package` + RPMB stack seen on N3/G3:

```text
(profile) begin verify_package
(profile) end verify_package
RPMB read counter operation failed, retcode 0x%04x
RPMB operation failed, retcode 0x%04x
RPMB MAC missmatch
RPMB ioctl failed
[AB_OTA] current on slot %d and boot %d
[AB_OTA] Success switch to slot %d and boot partition %d !
```

Live `unrd` on a healthy bench state previously showed no `firmware.antirollback` key, both slots bootable/successful, active slot 2, `boot.mode=none`, `force_ota=no`, `crash_counter=0`, `bootrom_change_num=0`; `boot_control` reported `current slot is 2`. That is a healthy A/B state, not proof that a downgrade passes.

**Bench recovery result (2026-12-23):** the G2 had fallen back to slot 1 (`10.00.79.45`) after slot 2 (`10.00.81.84`) reached `crash_counter = 3`. With `/data/enable_uvc` removed to enter stock USB mode (`2ca3:0020`), official **DJI Assistant 2 (Consumer Drones Series) V2.1.42** in the `win-assistant` Windows VM flashed its cached `01.12.0000` package and reached 100%; after reboot the unit reports formal `01.12.0000` / `2805` `10.00.81.84` over Linux USB DUML and enumerates stock `2ca3:0020` (bus 3 port 1). The VM USB hostdev was pinned to G2 bus 3 port 1 so the N3 on port 2 remained untouched. Slot suffix and `crash_counter` after the update were **not observable** without root ADB, and no manual `boot_control`/env writes were made; whether the official update cleared the counter or switched slots remains unverified. Root ADB is absent in stock `10.00.81.84` afterwards.

**Verdict:** a package-level downgrade is not blocked by the public `cfg.sig`/header flags, but it is **not proven allowed** by the device RPMB/TEE gate. A failed update or power loss during a slot/bootloader/env write is a separate recovery risk. Keep manual raw writes out of the plan; any recovery uses stable power, the official updater, and a verified backup where applicable.

## AP module (`2805`) is `UFIE`-sealed — offline keys fail; rooted device decrypts in place

The package `.bin` is a plain **tar** archive: `zv900.cfg.sig` (3,200 B XML after its `IM*H`/`PRAK` header), the `2803` CPLD module, and the `2805` `ZV900_E3T` module. The `2805` module is an `IM*H` v2 container with `auth=PRAK`, **`enc=UFIE`** — header `0xE0`, signature `0x180`, one chunk. All 15 builds use the same container scheme.

We tried every public UFIE key in the o-gs `dji_imah_fwsig.py` table (`UFIE-2018-01`, `-2018-07`, `-2019-11`, `-2020-04`, `-2021-06`, `-2021-08`) with `-u -k PRAK-2020-01 -k <UFIE>` on the tested builds:

| Key | Decrypted-chunk checksum | Payload head |
|---|---|---|
| `UFIE-2018-01` | **fail** | high-entropy garbage |
| `UFIE-2018-07` | **fail** | high-entropy garbage |
| `UFIE-2019-11` | **fail** | high-entropy garbage |
| `UFIE-2020-04` | **fail** | high-entropy garbage |
| `UFIE-2021-06` | **fail** | high-entropy garbage |
| `UFIE-2021-08` | **fail** | high-entropy garbage |

All six also fail the RSA head-signature check (expected: `PRAK-2020-01` is a different key family). `01.13.0000`, `01.14.0000` and `01.15.0000` are `PRAK`/`UFIE` as well.

**Scope of the result.** The tested keys did not yield a verified AP rootfs from the public packages. The two live-build studies used files pulled read-only from the unit's `/system` and `/vendor`, plus decrypted Pigeon images from `/vendor/modem_firmware/pigeon/`.

**On-device unlock (2026-12-23/24).** The official signed modules can be decrypted on a rooted G2 without flashing: stock `/system/bin/dji_fw_verify -n 2805 -c 2805 -o <out> <module.fw.sig>` talks to TEE TA `09db16c0-873b-4fed-b87e-a5d2b86293a2`, verifies `PRAK` and unwraps `UFIE`, writing the plaintext OTA zip. The `2803` path was live-verified on the bench G2 (output 163,492 B, MD5 `037241cca65d64078f86b79f7243f5ac`); the `2805` path is recorded in the device upgrade log for `01.12` (232,291,903 B, MD5 `1f01ab9e26d3e2fe57e6e53156b5aabb`). All 15 public `2805` builds were then decrypted and MD5-verified in sequence on the bench G2 (outputs 185,417,305–232,551,678 B, all matching cfg `md5_unsign`; see [on-device-fw-verify-oracle.md](../root-and-security/on-device-fw-verify-oracle.md)). No recovery, slot switch or partition write occurs in that CLI path.

**Consequence:** the published ZV900 function index (`zv900-0105.csv.gz`) remains the historical one-tree file for the `01.12.0000` (`10.00.81.84` / 19109) reference build, while the full 15-build plaintext trees and global Ghidra index described above are now available locally for per-release comparison. No per-release binaries are present in the sealed public packages themselves, but the rooted-device `dji_fw_verify` oracle produces the plaintext `2805` OTA for every official build without flashing each build.

## Catalog-wide payload scan — no version is extractable

Every package in the 15-build catalog was scanned end to end for a plaintext ELF header and for the ext4 superblock magic byte pair:

| Package | Size | `\x7fELF` hits | `53 ef` hits |
|---|---:|---:|---:|
| `01.01.0000` | 185.6 MB | 0 | 2,869 |
| `01.02.0000` | 194.4 MB | 0 | 2,964 |
| `01.03.0000` | 206.9 MB | 0 | 3,230 |
| `01.04.0000` | 207.1 MB | 0 | 3,194 |
| `01.05.0000` | 222.0 MB | 0 | 3,405 |
| `01.06.0000` | 216.6 MB | 0 | 3,289 |
| `01.07.0000` | 228.1 MB | 0 | 3,564 |
| `01.08.0000` | 230.6 MB | 0 | 3,556 |
| `01.09.0000` | 232.5 MB | 0 | 3,502 |
| `01.10.0000` | 231.8 MB | 0 | 3,537 |
| `01.11.0000` | 232.3 MB | 0 | 3,602 |
| `01.12.0000` | 232.5 MB | 0 | 3,510 |
| `01.13.0000` | 232.7 MB | 0 | 3,528 |
| `01.14.0000` | 232.4 MB | 0 | 3,558 |
| `01.15.0000` | 232.6 MB | 0 | 3,574 |

**Not one ELF header in the full catalog.** The `53 ef` counts are byte-pair coincidences in ciphertext; a real ext4 volume would carry a contiguous inode table and matching group descriptor.

So the `UFIE` seal is applied to the whole catalog, not just the older releases. Per-version binaries exist nowhere in the plaintext package bytes; the sources for ZV900 code are a live unit, a future offline key, or the rooted device's `dji_fw_verify` fw_verify-TA decryption oracle (see [on-device-fw-verify-oracle.md](../root-and-security/on-device-fw-verify-oracle.md)). The public packages alone remain unextractable offline, but the oracle sweep produced plaintext trees and a Ghidra index for all 15 builds; live hardware behavior has only been exercised on the reference builds noted above.
