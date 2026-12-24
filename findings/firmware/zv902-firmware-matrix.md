# ZV902 (Goggles 3) Firmware Matrix

**Status:** ✅ 8 public OTA packages (`01.00.0029`–`01.00.1400`) downloaded and SHA-256 verified
(packages kept off-repo); ✅ `01.00.1600` / build `38460` pulled read-only from a live unit and verified
(2026-12-20).

Comparison of DJI Goggles 3 (`ZV902`, `e3t_zv902`) public firmware releases, the live `01.00.1600`
build, and the Sparrow2 radio/SDR evolution across builds.

**Related:** [Build requirements](g3-build-support-requirements.md) ·
[Sparrow2 architecture](../sdr/sparrow2-architecture.md) ·
[Sparrow2 G3 variants & SELinux](../sdr/sparrow2-g3-1600-variants-and-selinux.md) ·
[G3 live surface scan](../sdr/sparrow2-g3-live-surface-scan.md) ·
[G3 root and comparison](../root-and-security/g3-root-and-comparison.md) ·
[RXDFE and I/Q streaming](../sdr/rxdfe-and-iq-streaming.md) ·
[Analog receive cycle](../sdr/analog-receive-cycle.md) ·
[O3/O4 compatibility](o3-compat-on-goggles.md)

---

## 1. Verified package archive (`01.00.0029`–`01.00.1400`)

| Version | Package file | Size (B) | SHA-256 |
|---|---|---:|---|
| `01.00.0029` | `V01.00.0029_zv902_dji_system.bin` | 237,977,600 | `E4ED328BB42D148BAA36723C5645F95F83AF3F58DCFC3D0A5B581D94DA2ED4EC` |
| `01.00.0100` | `V01.00.0100_zv902_dji_system.bin` | 238,059,520 | `E107A1202187A66BB6AC8F8947C99F98E5FE151C72681BBAB310793F1A24CB83` |
| `01.00.0200` | `V01.00.0200_zv902_dji_system.bin` | 239,411,200 | `7C6CE519B73B9F9DE661C6FAF797810BE9D645A9FF4BDE6BACDAA40623AA28C3` |
| `01.00.0300` | `V01.00.0300_zv902_dji_system.bin` | 244,592,640 | `ED14F37F9C7A7EAEF21006A451EF72B8C74464A81548A4A00F72505A58F16D37` |
| `01.00.0900` | `V01.00.0900_zv902_dji_system.bin` | 266,639,360 | `7C6BF656ADA5CF3FC40898CA277215CE26082C07EBE70133A381478FF645663A` |
| `01.00.1000` | `V01.00.1000_zv902_dji_system.bin` | 271,441,920 | `F24E577DE232C3786EE2434356E2AA90978DCA6E2C7DE1192853B10FD3F0A6C5` |
| `01.00.1300` | `V01.00.1300_zv902_dji_system.bin` | 282,583,040 | `96CE8342BD96F2A8A9511445F4FFA0B2E2E4DF90B590482CDAADAE321B53076A` |
| `01.00.1400` | `V01.00.1400_zv902_dji_system.bin` | 281,845,760 | `D52F3ED1F95BF6A5CF54629BB0C95198774C581A42AE72DDAB6F3FBBA60A3E9E` |

`01.00.1400` reports build `32055` (`e3t_zv902-userdebug 9 PD1A.180720.031 32055 test-keys`,
`Tue Jun 9 03:27:29 CST 2026`). Earlier builds' module/component versions from the package sets:

| Version | `2805` module | `1403` GFSK |
|---|---|---|
| `01.00.0029` | `zv902_2805_v10.00.10.46_20240326` | `zv902_1403_v48.00.00.78_20240322` |
| `01.00.0100` | `zv902_2805_v10.00.10.52_20240329` | `zv902_1403_v48.00.00.78_20240322` |
| `01.00.0200` | `zv902_2805_v10.00.20.69_20240516` | `zv902_1403_v48.00.00.80_20240414` |
| `01.00.0300` | `zv902_2805_v10.00.30.16_20240718` | `zv902_1403_v48.00.00.83_20240613` |
| `01.00.0900` | `zv902_2805_v10.00.42.40_20250708` | `zv902_1403_v48.00.00.83_20240613` |
| `01.00.1000` | `zv902_2805_v10.00.50.34_20251024` | `zv902_1403_v48.00.00.83_20240613` |
| `01.00.1300` | `zv902_2805_v10.00.59.40_20260325` | `zv902_1403_v48.00.00.84_20260114` |
| `01.00.1400` | `zv902_2805_v10.00.62.24_20260609` | `zv902_1403_v48.00.00.84_20260114` |

`zv902_2803_v22.11.11.52_20231213` is shared across the 1400 release family.

### System/vendor ELF decompilation coverage

All eight releases were exported and repaired to **0 failed rows** (64-hex normalized-body
hashes; 6,758 binaries / 4,153,305 functions total):

| Version | ELF programs | Decompiled functions | Failed rows |
|---|---:|---:|---:|
| `01.00.0029` | 835 | 506,792 | 0 |
| `01.00.0100` | 835 | 506,804 | 0 |
| `01.00.0200` | 836 | 507,742 | 0 |
| `01.00.0300` | 845 | 513,874 | 0 |
| `01.00.0900` | 849 | 521,566 | 0 |
| `01.00.1000` | 849 | 521,787 | 0 |
| `01.00.1300` | 850 | 526,675 | 0 |
| `01.00.1400` | 859 | 548,065 | 0 |

The `01.00.1400` closure also includes a 14 ELF32 set, the live Sparrow2 radio cores + LK,
`Image_k2` (crash kernel) and radio-variant payloads; see
[`../reversing/FUNCTION_INDEX.md`](../reversing/FUNCTION_INDEX.md). All eight
public releases now have published per-release function indexes under
`findings/reversing/index/fw-*zv902.csv.gz` (`01.00.1400`: 859 programs /
548,065 functions / 521,347 named rows, including the 14 ARM32 tools).

---

## 2. Live `01.00.1600` / build `38460` (`10.00.67.17`)

`01.00.1600` was installed through DJI Assistant 2 and its `/system` + `/vendor` tree was pulled
read-only with root ADB; the package is not part of the public archive table above.

| Property | Value |
|---|---|
| Fingerprint / incremental | `e3t_zv902-userdebug 9 PD1A.180720.031 38460 test-keys` |
| DJI build | `ro.dji.build.version=10.00.67.17` (`Mon Oct 19 14:45:31 CST 2026`) |
| Canonical tree | 2,156 files, 745,300,213 B (system/vendor) |
| ELF files | 1,007 files / 840 unique SHA-256 |
| Delta vs `1400` | 1,920 unchanged, 213 changed (133 ELF + 80 non-ELF), 23 new, 32 removed |
| Changed/new ELF index | 135 programs, 136,274 functions, 0 failures/empty |
| Full 1600 combined index | 840 unique ELF hashes (705 unchanged ELF hashes reused from `1400` + 135 changed/new); 536,400 functions / 510,018 named rows in [`../reversing/index/zv902-1600.csv.gz`](../reversing/index/zv902-1600.csv.gz) |
| Crash kernel `Image_k2` | 5,212,168 B; 161 metadata-only changed bytes vs 1400, 0 function-body changes, 35,923 identical kallsyms symbols |
| Sparrow2 tree | 122 files: 49 unchanged, 53 changed, 20 new (`universal/`, `wa030/`); root == `za530_pro` |
| Kernel / build support | `5.4.123-rt59-g4d0cc6697013-ab38460`; see [build requirements](g3-build-support-requirements.md) and [Phase 6 offline targets](../root-and-security/phase6-offline-targets.md) |

### Sparrow2 radio variant evolution

| Release | Radio variant directories (changes relative to previous family) |
|---|---|
| `01.00.0029`–`01.00.0200` | `wa140`, `wa233`, `wa520` |
| `01.00.0300` | adds `wa234`, `wa521`, `wm1695` |
| `01.00.0900` | adds `za530_lite`, `za530_pro` |
| `01.00.1000` | adds `wa020` |
| `01.00.1300` | adds `wa530` |
| `01.00.1400` | 9 variants: `wa020`, `wa140`, `wa233`, `wa520`, `wa521`, `wa530`, `wm1695`, `za530_lite`, `za530_pro` |
| `01.00.1600` | 11 variants: adds new `universal` and `wa030`; `wa530` is a changed build; all three add `L1C3` (`0x731D8000`) |

- **Full 1600 function index:** `zv902-1600.csv.gz` combines the 705 unchanged ELF
  hashes reused from the `1400` matrix with the 135 changed/new 1600 ELFs (136,274
  functions) to cover all 840 unique ELF hashes in the canonical 1600 tree
  (including the 14 unchanged ARM32 tools); 536,400 functions total / 510,018
  named rows published.
- **1600 radio closure:** all 60 IM\*H/TBIE containers across root + 11 variants were decrypted
  (86 chunks, both DJI checksums verified); 68 unique plaintexts, 17 new ARM/Thumb payloads +
  3 new DSP payloads (`universal`, `wa030`, `wa530`). `universal`/`wa030` are new; `wa530`
  changed 7 data chunks; all three add `L1C3` and a newer packed L1C scan layout.
- **Live SDR validation (2026-12-20, build 38460):** `universal`, `wa030` and `wa530` were
  staged and validated for `tune 0a3b`, `bw 4/5`, `scan 0a3b` and `restore`; stock scan record
  is slot0 `0x03fc`/bw4 + slot1 `0x0a00`/bw4 (`0x03fc <-> 0x0a00` hopping after restore).
  Search-hold, gain/DC and the D-cache quiet-window probe were also live-verified on all three
  (hold/gain/restore status 0; quiet window 0 changed bytes while the HARQRAM0 positive control
  moved); detailed 1600 variant evidence is on the `research/zv902-decompilation` branch. See
  [`../sdr/sparrow2-g3-1600-variants-and-selinux.md`](../sdr/sparrow2-g3-1600-variants-and-selinux.md).
- **Live SD-card OS test (2026-12-20, build 38460; follow-up 2026-12-23):** after backing up
  the 10 existing SD-card MOV clips to host storage, the external SD card was formatted and
  provisioned with the second-sight 38460 bundle (`NATARTOS`, `G3ROOT`, `G3VENDOR`,
  `G3VIDEO`); the G3 booted the SD OS (`G3SDADB`, root `u:r:su:s0`, kernel
  `5.4.123-rt59-g4d0cc6697013-ab38460`, `/vendor` on G3VENDOR, `/mnt/media_rw/emulated` on
  G3VIDEO, internal eMMC disabled) with stock services running, and card-present autoboot is
  installed in `/vendor/g3_sd_boot` + `/data/g3_sd_boot`. Deeper read-only validation in
  [SD OS 1600 live validation](zv902-1600-sdos-live.md) confirms VOP/compositor/Iris6 output,
  camera/DSP/OP-TEE readiness and DVR configuration; the **2026-12-23 follow-up** verified
  two 1920×1080 dmabuf frame captures, Real View/VST enter+exit via the stock test FIFO, a
  3-second H.264 DVR clip and orderly reboot persistence (SD OS returns to `G3SDADB` with
  stock UI and intact G3VIDEO; the SD card re-enumerated as `mmcblk0` after reboot vs
  `mmcblk1` before, internal eMMC still absent).
- **1400 baseline:** live inventory, root method, RXDFE captures and analog receive cycle are in
  [`../sdr/sparrow2-g3-live-surface-scan.md`](../sdr/sparrow2-g3-live-surface-scan.md),
  [`../sdr/rxdfe-and-iq-streaming.md`](../sdr/rxdfe-and-iq-streaming.md) and
  [`../root-and-security/g3-root-and-comparison.md`](../root-and-security/g3-root-and-comparison.md).

---

## 3. Build support, root and recovery

- [G3 build support requirements](g3-build-support-requirements.md) compares the `35808`/`01.00.1500`
  second-sight profile with a stock `32055`/`01.00.1400` unit and lists stable vs per-build files.
- [Sparrow2 G3 variants & SELinux](../sdr/sparrow2-g3-1600-variants-and-selinux.md) covers the
  `za530_pro` / `wm1695` / new 1600 variant inventory, L1C Band-4 expansion and the
  `/data/local/odji` vs `/data/local/tmp` path matrix.
- [G3 root and comparison](../root-and-security/g3-root-and-comparison.md) documents the root
  surface, SELinux state and radio/display comparison with N3.
- [O3 and O4 compatibility](o3-compat-on-goggles.md) compares official support with firmware
  evidence across G2, G3 and N3.

> **Scope:** For personally owned hardware and interoperability/repair research only. The
> firmware packages are kept off-repo; only this matrix and hashes are published.
