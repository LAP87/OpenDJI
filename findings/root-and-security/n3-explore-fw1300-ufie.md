# N3 fw1300 UFIE Block and ZV900/G2 Anti-Rollback/RPMB Gap (T11)

**Date:** 2026-12-19 · **Worktree:** `research/n3-unexplored` @ `08baaed` · **Scope:** offline/static analysis only.
No device command, TA invoke, DUSS/DUML invoke, flash, write, or commit was performed in T11. Existing live
observations are cited as **LIVE (recorded)** and were not re-run.

**Local archive roots used:**

- `A = ~/Projekt/opendji-archive/artifacts`
- `F = A/fw-1300` (N3 `01.00.1300` files); duplicate source: `A/firmware-archive/assistant-2026-12-02/01.00.1300/`
- `G = ~/dji-firmware/zv900` (15 ZV900 packages, `manifest.tsv`)
- `Z = ~/.opendji-safe/zv900` (extracted G2 AP slot trees and raw pulls)
- `/tmp/zv900/` (N3 pulled binaries/scripts, key-extraction tools, GPU log)
- `/tmp/opencode/zv900_apfull_in/` and `Z/g2_ap_slot2_raw/` (ZV900 extracted AP binaries)
- `~/goggles-backup/n3-oracles-20261219/` (`trackC-key-extract.md`, `live-survey/`, oracle logs)
- Local bench reference (not edited): `~/Projekt/OpenDJI-zv900-decompilation/findings/firmware/zv900-device-images-and-partitions.md`

**Evidence labels:** **LIVE** = read-only hardware observation recorded in a cited report (not re-run in T11);
**REPLAY** = deterministic host-side check against archived files; **STATIC** = binary/header/hash inspection of
archived artifacts; **HYPOTHESIS** = inference not exercised live; **EXTERNAL** = out-of-tree/vendor report.

---

## 0. Executive summary

1. **fw1300 is SHA-verified and its readable/sealed boundary is exact (`STATIC`):** `zv300.cfg.sig` (plaintext XML
   payload) and the `1403` GFSK module (plaintext payload, bit-identical to `0900`/`1000`/`1100`) are readable;
   the `2805` `ZV300_E3T` module is a `PRAK`/`UFIE`-sealed `IM*H` v2 container whose payload cannot be decrypted
   offline. No `system.img`/`vendor.img`/decompiled tree exists for `1300`.
2. **Only metadata can be diffed for `1300` (`STATIC`/`REPLAY`):** tar/`IM*H` header fields, the plaintext XML
   manifest (`antirollback="0"`, `enforce="0"`, `md5`, `md5_unsign`, sizes, dates), and the full plaintext `1403`
   module. All `1300` code/behaviour rows (blackbox `19/31`, `0x54/0x30`, `upgrade_test`, `sys_perf`, props) remain
   **unknown**.
3. **Offline verification oracles are available for any candidate key:** raw module MD5 (`19ca8ede…`),
   `payload_digest` (matches raw payload SHA-256 `68834b01…`), and `md5_unsign`
   `c98c86efdfee4925e632cef4846cabaa` (MD5 of the correctly decrypted chunk, length `295,949,302`). The archived
   `payload_2805.bin` is a **wrong-key output** (MD5 `401fbced…`), not the raw ciphertext; do not use it as a
   ciphertext baseline.
4. **Key state unchanged (`LIVE (recorded)`/`STATIC`):** all public UFIE keys fail `1100`/`1300` and every ZV900
   `2805`/`2803` module; all 8 public PRAK keys fail the `1300` `2805` head signature (post-2021-09 PRAK assumed).
   On N3 fw `0900`, keyrepo cmds 65/67 return `0xffffffff` (no pack) and cmd 11 rejects all tested names/layouts;
   no normal-world key material was found. The keyrepo+efuse key-location statement remains **HYPOTHESIS**.
5. **p12 GPU search has finished with no match (`REPLAY` log `/tmp/zv900/gpu/gpu_jobs.log`):** `[a-z]` len 1–7
   (~8.03 G), `[A-Za-z0-9?!]` len 6 (~68.7 G), `[a-z0-9]` len 7 (~78.4 G) all cleared; combined with earlier CPU
   spaces, no match in any searched space. The extracted device certificate's SHA-1 equals the p12 plaintext
   `localKeyID` (`D4F8BC3C…C60D00`) (`REPLAY`). Cracking remains finite-space negative only; private-key recovery
   from the 3DES bag is still conditional **HYPOTHESIS**.
6. **ZV900/G2 package floor is zero, device gate is untested (`STATIC`/`LIVE (recorded)`):** all 15 public ZV900
   packages (`01.01.0000`–`01.15.0000`) have `antirollback="0"`, `antirollback_ext="cn:0"`, `enforce="0"`,
   `enforce_ext="cn:0"`, and both `2805` and `2803` headers have `anti_version=0`. The bench unit has a healthy A/B
   env (`unrd` active slot 2, no `firmware.antirollback` env key), but the TEE/RPMB anti-rollback counter, eMMC RPMB
   counter, and `EXT_CSD[179]` selector have never been read on ZV900.
7. **Static map correction for ZV900:** unlike N3 `dji_update_engine` (which contains
   `dlopen("libamt_util.so")`, `dji_upgrade_get_unrd`, `firmware.antirollback`, and the `bootarea` `0x423` anti-
   rollback check strings), the ZV900 `dji_update_engine` contains **none** of those strings; its RPMB strings are
   the embedded `mmc_utils` code. The ZV900 anti-rollback check logic is in
   `/system/lib64/libupgrade_upgrade.so` (`upgrade_package_get_current_anti_rollback`,
   `upgrade_package_update_anti_rollback`, `firmware.antirollback`, calls to `dji_upgrade_get_unrd`/`set_unrd`).
   Whether recovery enforces a counter through another path is **unproven**; the older matrix claim "RPMB
   anti-rollback TA is never skipped" on ZV900 is not supported by the ZV900 recovery binary strings and must be
   treated as unverified.
8. **Safe read-only ZV900 checks vs forbidden writes:** read-only `unrd` dump, `mmc_utils extcsd read` /
   `bootpart read`, `mmc_utils rpmb read-counter` (read-only eMMC counter, not the TEE anti-rollback value), device
   node listings, and optionally a read-only raw-TEE `firmware.antirollback` read if a later authorized session
   allows TA invokes. Never run RPMB writes/key injection, `amt_test_cmd efuse`/`rpmb`, `mmc_utils bootpart
   enable`/`bootarea update`/`rpmb write-*`, `boot_control -c/-m/-e`, `unrd -s/-d/-c/-l`, `e3t_rpmb_inject.sh`,
   `rpmb_test.sh`, `keyrepo_upgrade.sh`, `dji_update_engine`, or any update/downgrade.

---

## 1. fw1300 archive verification and readable vs sealed inventory

### 1.1 SHA-256 / MD5 verification (`STATIC`/`REPLAY`)

`cd A/fw-1300 && sha256sum -c SHA256SUMS.txt` → all 7 files `OK` on 2026-12-19.

| File under `A/fw-1300/` | Size (B) | SHA-256 | MD5 | State |
|---|---:|---|---|---|
| `zv300_2805_v10.00.67.15_20261019.ar0.pro.fw.sig` | 295,949,920 | `8ab8884075939fec7339dc48e439789e416ff3862d9acd43726190834b7a872c` | `19ca8edec6e8cda95680d6dc19578397` | `PRAK`/`UFIE`, **sealed** |
| `zv300_1403_v48.00.07.47_20260113.pro.fw.sig` | 88,128 | `81091ef1623da8765c3e4f79b26adb0c88d9aac1c341ae9b8ecffe358f754be0` | `7ff6a34511634358aff7604dec90db7c` | `PRAK`, no enc, **plaintext payload** |
| `zv300.cfg.sig` | 3,360 | `ac2c2b8b44b2425c962935e74559b59fea73265f0f8fe090e6c033e14f916482` | `33e57716c79a4635b25ecaef5c805bfb` | `PRAK`, no enc, **plaintext XML payload** |
| `V01.00.1300_zv300_dji_system.bin` (local tar wrapper) | 296,048,640 | `b4a78aedbad4c68aca01abdb78e0e6463d2d0b29a1033b05da60811992570075` | — | readable tar (3 members) |
| `payload_2805.bin` (fwsig `-u` output) | 295,949,302 | `95ba545611110d4d4d1c3cbcec71d7a82b3fdceded7823f860042efd972a9020` | `401fbced6ceaa511a740ab5ee4084164` | wrong-key output, still sealed |
| `payload_2805.ini` | 113 | `7dc6f331859e63a78c6a23df1d7d09aa6821fc2b6fda9efa44e4158b0cd619bd` | — | generated chunk header |
| `payload_head.ini` | 348 | `744b3cadf519e17025ffcbb649a6a057e36a101b7dce71b346255e722fc6d439` | — | generated main header |

Provenance: copied locally from `A/firmware-archive/assistant-2026-12-02/01.00.1300/` (fetched via DJI Assistant 2
signed module URL; DDD `download/start` 404 for 1100/1300, so DDD's published tar hash does not apply to the local
wrapper). The module MD5s match DJI's own manifest XML inside `zv300.cfg.sig`. `payload_2805.bin` is the
`dji_imah_fwsig.py -u -f` chunk output from the prior `UFIE-2021-08` attempt; it is identical (MD5
`401fbced…`) to `A/n3-unpack/out1300_2805.bin` and `~/.opendji-safe/keytest/zv300-1300_2805.bin`. It is
**decrypted with the wrong candidate key**, not raw ciphertext: its first bytes `f506e409…` differ from the raw
file bytes at `0x260` (`79c3caa4…`).

### 1.2 Container layout: what is readable vs sealed (`STATIC`)

`IM*H` v2 header fields used below (from `ImgPkgHeader` in `dji_imah_fwsig.py`): `0x00` magic; `0x04` header_version;
`0x08` size; `0x10` header_size (224); `0x14` signature_size (384); `0x18` payload_size; `0x1c` target_size;
`0x20` os/arch/compression; `0x23` anti_version; `0x24` auth_alg; `0x28` auth_key; `0x2c` enc_key; `0x30` encrypted
scramble key (16 B); `0x40` name; `0x60` type; `0x64` version; `0x68` date; `0x6c` encr_cksum; `0x98` plain_cksum;
`0x9c` chunk_num; `0xa0` payload_digest; `0xc0` chunk descriptor (`id` @0, `offset` @4, `size` @8, `attrib` @12,
`address` @16).

| File | IM*H header facts | Payload / readability |
|---|---|---|
| `zv300.cfg.sig` | `IM*H` v2; header `0xe0`, sig `0x180`; payload `0xac0` = 2,752 B; chunk size 2,752; `auth=PRAK`, `enc=` empty; scramble zero; `anti_version=0`; version `0x01000d00`; date `0x20261019`; `plain_cksum=0x6f94f7bb`; `payload_digest=83d42feb98307591…` | **Plaintext XML at `0x260`** (2,752 B, SHA-256 `83d42feb…` in header). Full manifest readable; `md5_unsign` / `md5` and all release/module attributes available. |
| `zv300_1403_…fw.sig` | `IM*H` v2; header `0xe0`, sig `0x180`; payload 87,520 B; chunk size **87,512** (8 B alignment pad); `auth=PRAK`, `enc=` empty; scramble zero; `anti_version=0`; version `0x03000072f` (48.00.07.47); date `0x20260122`; `encr_cksum=0x611e20a9`; `plain_cksum=0x1a0abfdc`; digest `8d54e17b…` | **Plaintext 87,512-byte payload** at `0x260` (GFSK MCU firmware; vector table head `00600020…`); MD5 `9e2d3733e01957b48de0023076f7d69e` = XML `md5_unsign`. Byte-identical to `0900`, `1000`, `1100` copies. |
| `zv300_2805_…fw.sig` | `IM*H` v2; header `0xe0`, sig `0x180`; payload 295,949,312 B; chunk size **295,949,302**; `auth=PRAK`, `enc=UFIE`; `auth_alg=0x40003`; `scramble_key` +0x30 nonzero (`f9e1532e…`, encrypted); `anti_version=0`; version `0x0a00430f` (10.00.67.15); date `0x20261019`; `encr_cksum=0x0511b5ba`; `plain_cksum=0xb88e7d93`; `payload_digest=68834b017b2f012a…`; 384 B PRAK signature at `0xe0` | **Sealed**: entropy `7.9998` over first 1 MB; no ELF/ZIP/ext4 at payload head. `payload_digest` equals SHA-256 of raw payload (`68834b01…`). XML `md5_unsign=c98c86efdfee4925e632cef4846cabaa` is the expected MD5 of the correctly decrypted 295,949,302-byte chunk. Wrong-key output MD5 `401fbced…` ≠ `md5_unsign`. |
| `payload_head.ini` / `payload_2805.ini` | Generated by `dji_imah_fwsig.py` from header: `name=2805`, `pkg_format=2018`, `version=10.00.67.15`, `anti_version=00.00.00.00`, `date=2026-10-19`, `enc_key=UFIE`, `auth_alg=262147` (0x40003), `auth_key=PRAK`, `type=ZV30`, `scramble_key=9B 46 42 56…`, `modules=2805`; chunk `id=2805`, `attrib=0000`, `address=0` | **Metadata only.** The `.ini` `scramble_key` is the AES-ECB unwrap of header `+0x30` under the wrong supplied UFIE key (`UFIE-2021-08`), **not** a leaked plaintext key (see `imah_get_crypto_params` + `imah_write_fwsig_head` in `dji_imah_fwsig.py`). |
| `V01.00.1300_…bin` | POSIX tar; members `zv300.cfg.sig` (3,360), `zv300_1403_…sig` (88,128), `zv300_2805_…sig` (295,949,920); mode 0666, uid/gid 0, mtime 2026-10-19 02:00 | Tar directory metadata readable; no additional files. |

There is **no** `root/`, `ota/`, `decomp/`, `system.img`, or `vendor.img` under `A/fw-1300/`; only these files. The
archive `A/zv300-0900/` and `A/fw-1000/` have full extracted trees; `A/firmware-archive/` contains only the 1-byte
DDD placeholders for `1100`/`1300` (per its README) and the Assistant package cache.

### 1.3 Metadata comparison with fw0900 / fw1000 / fw1100 (`STATIC`)

**2805 module header comparison**

| N3 fw | Module size (B) | `enc_key` | `auth_alg` | scramble non-zero? | chunk size | version / date | `encr_cksum` / `plain_cksum` | `payload_digest` (first 8 B) |
|---|---:|---|---|---|---:|---|---|---|
| `0900` | 222,053,376 | *(empty)* | `0x3` | no | 222,052,747 | `0x0a003b29` / `0x20260325` | `0xd3834bb2` / `0x4646b880` | `a12b55895951154d` |
| `1000` | 222,314,976 | *(empty)* | `0x3` | no | 222,314,355 | `0x0a003e18` / `0x20260609` | `0xb2e9b002` / `0xe9c162fa` | `cea911c9fd8dedf7` |
| `1100` | 223,251,040 | `UFIE` | `0x40003` | yes | 223,250,405 | `0x0a003e19` / `0x20260820` | `0xbd38caa0` / `0x54913ce8` | `9e9971fa5b728585` |
| `1300` | 295,949,920 | `UFIE` | `0x40003` | yes | 295,949,302 | `0x0a00430f` / `0x20261019` | `0x0511b5ba` / `0xb88e7d93` | `68834b017b2f012a` |

- `auth_alg` changes `0x3` → `0x40003` exactly at the UFIE transition (`1100`), and `scramble_key` becomes nonzero.
- `1300` `2805` size is **+72,698,880 B** vs `1100` (+73,634,944 B vs `1000`); the cause is inside the sealed
  payload and cannot be established offline.
- `anti_version` byte `+0x23` is `0` in all four (`0900`/`1000`/`1100`/`1300`).

**1403 module (all four versions bit-identical, SHA-256 `81091ef1…`):** size 88,128; `auth=PRAK`, `enc=` empty;
scramble zero; `anti_version=0`; version `0x03000072f`; date `0x20260122`; chunk 87,512; `encr_cksum=0x611e20a9`;
`plain_cksum=0x1a0abfdc`; digest `8d54e17b…`. Its payload is plaintext and diffable, but is unchanged from `0900`
through `1300`, so it contributes no `1300`-specific code diff.

**`zv300.cfg.sig` XML comparison (`1100` → `1300`, 2,752 B payload each):** diff is limited to release/module
values: `formal/version` `01.00.1100`→`01.00.1300`; `enforce_time` `2026-08-31T09:27:56+00:00`→
`2026-10-19T13:23:02+00:00`; `from`/`expire` dates; module `2805` version `10.00.62.25`→`10.00.67.15`, size
`223,251,040`→`295,949,920`, filename, `md5_unsign` `db2407541af51501c5704a9d31290174`→
`c98c86efdfee4925e632cef4846cabaa`, `md5` `15bac9b4…`→`19ca8ede…`. `1403` entry unchanged. All structural
attributes are identical across the series, including:

- `<release antirollback="0" antirollback_ext="cn:0" enforce="0" enforce_ext="cn:0" ...>`
- module `2805`: `op_lib_name="libeagle_md_up.so"`, `com_method="V1"`, `com_prama1="0x1c01"`,
  `sec_type="normal"`, `loader_needed="true"`, `post_check_ver="true"`, `reboot_after_fail="true"`,
  `fail_repeat="2"`; `1403`: `op_lib_name="libstandard_md_up.so"`, `com_prama1="0x0e03"`,
  `post_reset="true"`; `<upgrade_center><module name="ZV300_E3T" diff_up_capability="true">`.

**Diffable vs not diffable for `1300`:**

- **Diffable:** tar member list/sizes/mtimes; all `IM*H` header fields of `cfg`, `1403`, `2805`; the XML manifest
  and all `md5`/`md5_unsign` values; full `1403` payload (unchanged); raw `2805` payload integrity
  (`payload_digest`, `encr_cksum`, raw file MD5).
- **Not diffable:** every `1300` AP binary/system/vendor/TEE/modem/kernel/init/SELinux property; therefore
  `firmware/zv300-firmware-matrix.md` and `fw1300-sweep.md` correctly leave all `1300` code rows **unknown**
  (`19/31` whitelist survival, `swarm_md_upgrade` `0x54/0x30`, `upgrade_test`, `sys_perf_log`, props, etc.).

### 1.4 Candidate-key verification recipe (`REPLAY`, no cracking launch)

1. **Head signature:** verify the 384 B signature at `0xe0` over header+chunk descriptors for any candidate
   `PRAK` key (the 8 bag PRAKs `2017-01`…`2021-09` already fail for `1300` `2805`; `1403`/`cfg` are PRAK-signed
   and `1403` is unchanged).
2. **Payload decryption:** for a candidate `UFIE` key, unwrap the 16 B scramble key at `+0x30` with AES-128-ECB,
   then AES-CTR decrypt the chunk at `0x260` with length `chunk.size = 295,949,302` (same scheme as
   `dji_imah_fwsig.py`: 32-byte block padding, nonce/counter from zero). Verify:
   - MD5 of decrypted chunk == `c98c86efdfee4925e632cef4846cabaa` (`md5_unsign`);
   - computed dword checksum == `plain_cksum` `0xb88e7d93`;
   - plausible plaintext structure (ZIP `PK`, ext4 `53 ef`, ELF `7f 45 4c 46`). The old `payload_2805.bin`
     fails MD5 and has entropy ~7.96–7.999.
3. Raw ciphertext integrity is already verified independently: header `payload_digest` equals SHA-256 of the
   295,949,312 B payload at `0x260`; XML `md5` equals MD5 of the full module file.
4. `md5_unsign` semantics are confirmed on plaintext modules: `1000` `2805` extracted `_2805.bin`
   (222,314,355 B) has MD5 `1a4e88ad1c6692ebcac7905304929232` = XML `md5_unsign`; `1403` 87,512 B payload MD5
   `9e2d3733…` = XML `md5_unsign`.

---

## 2. TBIE/UFIE/PRAK key state, p12/GPU status, and extraction-option assessment

### 2.1 Container key state (`LIVE (recorded)`/`STATIC`)

| Family | Where observed | Public-key / live result | Assessment |
|---|---|---|---|
| `UFIE` | N3 `1100`/`1300` `2805`; ZV900 `01.01`–`01.15` `2805` + `2803` | All 6 public UFIE keys (`2018-01`, `2018-07`, `2019-11`, `2020-04`, `2021-06`, `2021-08`) fail chunk checksum; all 36 keybag keys were also tried per `fw1300-sweep.md`; ZV900 catalogue scan found 0 ELF hits in 2.3 GB of sealed packages | **Sealed; private/rotated post-2021 UFIE key not present locally.** No known public key opens 2026 modules. |
| `PRAK` | Head signatures of N3 `0900`/`1000`/`1100`/`1300`, ZV900 modules, `cfg`/`1403` | `0900`/`1000` verify with `PRAK-2021-09`; `1300` `2805` fails all 8 bag PRAKs (`2017-01`…`2021-09`); `1403`/`cfg` remain `auth_alg=0x3` PRAK-signed | Post-2021-09 PRAK signing key/private key is not public; no re-signing path. |
| `TBIE` | N3 `/vendor/ta/e91c…ta` (284,384 B, name `teeta`), `09db…ta` (203,296 B, name `djita`); airunit `lite_l1c`/`pro_dsp`; ZV900 `/vendor/ta/e91c…ta` (263,296 B, name `djita`, slot2 SHA `aaf3b6dd…`) and `09db…ta` (203,296 B, SHA `84d83db5…`) | All 6 public TBIE keys fail; `teec.log` on N3 shows boot-time `/vendor/ta` load failure and TA still answers sessions → TAs run from TZOS image | Sealed; private/rotated TBIE key unknown; ZV900 TAs differ by size/hash from N3 and from each other between slots but are also `PRAK`/`TBIE`. |
| Location hypothesis | — | No key material in normal-world binaries; `libdji_secure.so` high-entropy `.rodata` are standard crypto constants; `amt_util` rodata has UUID/fourccs only | **HYPOTHESIS:** keys live in TZ keyrepo pack and/or are derived from efuse/OTP-fused material. Not proven; N3 keyrepo cmds 65/67 return `0xffffffff`. |

`crypto-and-containers.md` §1 is accurate on UFIE encryption and public-key failures. `trackC-key-extract.md` §6.3
presents "primary location = TA keyrepo pack" as an assessment; preserve that as **HYPOTHESIS** (supported by
keyrepo wrappers and no normal-world key, not by a loaded pack or an extracted key). The TA files themselves are
sealed `TBIE`, so TA-internal key storage/derivation cannot be read offline.

### 2.2 Key-extraction / recovery options — what each can and cannot do

| Option | Evidence / current state | What it yields | Safety / verdict |
|---|---|---|---|
| **TA2 `fw_util` verify/load oracle** (N3 fw `0900`) | **LIVE (recorded)**: cmd 2 returned `0` for genuine `ta2.ta`/`amt_ta.ta`, `-13` for 1-byte payload flip, `-4` wrong name, `-1` bad magic; sampled regions of the shared ION buffer read back **zeroed** on success and failures; full buffer unsampled regions not checked. Cmd 1 (`fw_util_load`) and cmds 3–6 not live-probed | Only a **verdict oracle** for sealed containers; no plaintext/key material observed. A future full-buffer dump or cmd-1 test is a **HYPOTHESIS** experiment, not a proven decrypt path | No TA invokes in T11. Would require TA invoke + safe RPC hygiene; no evidence of key recovery. |
| **AMT keyrepo cmds 64–67** | Wrappers in N3 `libamt_util.so` (`0xd780` update_pack, `0xda20` read_pack_version, `0xdd10` read_key, `0xdb70` get_key_length); cmd 66 contract static: name shm + selector + 24 B header (len at +20) + key data. **LIVE (recorded):** N3 cmd 65/67 return `0xffffffff` (no pack); cmd 64 never fired (state-changing). No keyrepo pack image found in N3 packages/archive. N3 `/system/bin/keyrepo_upgrade.sh` (`a4f5f41a…`) calls `/system/bin/amt_util_factory keyrepo update_key <image> <product>`, but `amt_util_factory` is absent from N3 `0900`/`1000` rootfs | If a genuine pack is loaded, cmd 66 could read named keys (`PRAK`/`TBIE`/`UFIE`/…) — **direct key-extraction target**, currently unprovisioned on N3 | Do not run cmd 64/66 without authorization/known pack; cmd 65/67 are read-only but T11 made no TA invokes. |
| **Other device: rooted ZV900/G2** | Active slot2 `10.00.81.84` (`19109`) has `libamt_util.so` SHA `b6e9057a…` exporting keyrepo cmds 64/65/66/67 at `0x8530`/`0x87c8`/`0x8aa4`/`0x8908` (disasm shows cmds `0x40`,`0x41`,`0x42`,`0x43`), same AMT TA UUID `e91c9402-64a0-470f-88e7-bf5d3c606b6a` at `0xa330`; ships `amt_util_factory` (`c668aad3…`) with `keyrepo update_key`/`read_version`, identical `keyrepo_upgrade.sh`, and `/vendor/ta` (sealed). Root shell existed on ZV900 bench per docs | Could probe keyrepo existence read-only (`amt_util_factory keyrepo read_version` or TA cmd 65/67) **if** raw `/dev/tee0` is openable from the ZV900 root context; status untested on ZV900 | **Gap/open path**, not attempted; requires later authorized read-only session; do not run update_key (cmd 64). |
| **AMT cmd 11 `dji_export_secondary_key`** | **LIVE (recorded):** name sweep `TBIE/UFIE/PRAK/device/zv300/e3t/teeta/djita` in 0xff/0xed shapes all `0xffff0006`; statically layout is 14 B name shm + 16 B output shm | Would export a 16 B secondary key if provisioned; currently bad-params on this unit | Parked; likely depends on provisioned keyrepo state; no TA invokes planned. |
| **AMT cmd 13/16 derivation oracle** | **LIVE (recorded):** `amt_get_derive_log_key`/`amt_get_derive_adsb_key` return 32 B device-specific keys for zero 68 B input; deterministic per device | Log/ADSB derivative keys; not container keys. **HYPOTHESIS** only that the same device root secret feeds firmware keys | No evidence it yields UFIE/PRAK without TA internal mapping; no probe in T11. |
| **AMT cmd 48 `cloud_get_device_secret`** | **LIVE (recorded):** ret=0 for types 0–4,0xff; both 16 B outputs fresh per call (nonce + value); captured pairs in `~/goggles-backup/n3-oracles-20261219/oracle-logs/device-full-20261219/` | Per-call oracle, **not** a static secret dump; derivation unproven | No key-recovery path demonstrated; treat captured outputs as device-specific. |
| **eFuse/OTP** | N3/G3 efuse banks/OTP paths documented; N3 TA `efuse_pro`/cmd 111; ZV900 `amt_test_cmd efuse` (`efuse_pro`), `libamt_util efuse_pro`; no console/fastboot efuse command on shipping G3; N3/G3 radio LK inner key efuse-derived | **HYPOTHESIS:** fused TZ/radio key material is a root source; no readable extraction path, no normal-world copy | **Forbidden** to invoke `efuse`/`efuse_pro`/OTP writes (irreversible, hazard H8); do not touch. |
| **Other leaks/devices** | Pigeon/ZV900 packages all `PRAK`/`UFIE`; O4 airunit `dsp`/`l1c` `PRAK`/`TBIE`; only public key tables known through 2021/2024 | Would require new public leak of post-2021-09 PRAK/UFIE or device-specific extraction; none in archive | **EXTERNAL/gap**, not an offline step. |
| **Live plaintext dump from a 1100/1300 device** | Not performed; N3 stays on `0900`; no rooted 1300 dump in archive | Only proven route to actual `1300` code/system/vendor images (hardware-touching session) | Out of scope/unauthorized; no device access in T11. |
| **p12 password / device private key** | `/tmp/zv900/device.p12` 2,479 B SHA-256 `c7b0867cb20c74742f89f13d86d11832e1a46dc9b6ca5073993f45556c464154`; live cmd 24 extracted 885 B cert (`live-survey/device_cert.der`, SHA-256 `dc9590dcd9fa01ac15404465bbb6c1cd25294e5e28ef17b61ffda9ffd9629b5d`) without password | Device identity cert/possible RSA-2048 private key if p12 password found; **unrelated to UFIE/PRAK container keys** | Search completed with no match in finite spaces (§2.3); private key still conditional hypothesis. |

### 2.3 p12 and GPU cracker status (`REPLAY`, updated from `n3-live-oracles` §7–8)

- `device.p12` structure (from `trackC-key-extract.md`): PKCS#12 with RC2-40 cert bag (iter 2048) + 3DES
  `pkcs8ShroudedKeyBag` (iter 2048) + SHA-1 MAC (iter 1, salt `550698b325ee8800`). Empty password fails MAC.
  Format fingerprint matches OpenSSL `pkcs12 -export -legacy -iter 2048 -nomaciter` (with 8-byte MAC salt
  difference); that provenance is a **HYPOTHESIS**, not proof.
- **Certificate extraction verified (`REPLAY`):** extracted `device_cert.der` (885 B) SHA-1 is
  `d4f8bc3ca95fec3ac3825644ce30529683c60d00`, **exactly matching** the p12 plaintext `localKeyID`
  `D4F8BC3CA95FEC3AC3825644CE30529683C60D00`. Subject `C=CN, ST=GuangDong, L=ShenZhen, O=zv300,
  CN=<board-id>, DC=<device-serial>`; issuer `CN=WM CA, O=DJI WM`; RSA-2048; serial
  `D59ACFB11B2CEF21CDCC57205C63A107`. Private key was not returned by cmd 24.
- **GPU search status (`/tmp/zv900/gpu/gpu_jobs.log`):** all jobs finished 2026-12-19 14:23:18, each printed
  `[-] no match in searched space` (`=== ALL GPU JOBS DONE 14:23:18 ===`):
  - `alpha1_7`: `[a-z]`, lengths 1–7 (~8.03 G), 12:52–12:57;
  - `cs64_6`: `[A-Za-z0-9?!]`, length 6 (~68.7 G), 12:57–13:37;
  - `low36_7`: `[a-z0-9]`, length 7 (~78.36 G), 13:37–14:23.
  CPU had previously cleared: 2,028 identity-derived candidates, 40,678,932 mutation dictionary, ~111 M numeric
  PINs length 1–8, ~1.09 B `[A-Za-z0-9?!]` length ≤5, `[a-z0-9]` length ≤6, hex length ≤8, numeric 9–10. The 50
  `/tmp/zv900/bf2_*.log` CPU slice logs contain no `MATCH`.
- **Remaining / caveats:** absence is **scoped to those searched spaces**; not searched: mixed-case/punctuation
  length 7, all lengths ≥8 (except covered sub-spaces), longer dictionaries, per-device random 32-char passwords.
  The 3DES key bag has never been decrypted; "password ⇒ RSA private key" is a **conditional HYPOTHESIS** (proof
  would be decrypting the bag and matching the cert public key). No new cracker launches requested or performed.
- The p12 password being TA-internal is a **HYPOTHESIS** (live fact: cmd 24 parses without a normal-world password
  argument; internal MAC/password handling inside TA was not observed).

### 2.4 Next offline / read-only steps (no cracking launches, no TA invokes)

1. **Keyrepo pack hunt (offline):** inspect `amt_util_factory` (ZV900 binary `c668aad3…`) and its `keyrepo
   update_key`/`read_version` argument paths for pack format/filename expectations; search N3/ZV900/G3 raw images
   and archives for a keyrepo image (`key_repo*.img`, `/factory_data`, `/cali`, upgrade part dirs) without
   extracting raw user data. Check whether the N3 `keyrepo_upgrade.sh` target `amt_util_factory` is absent only
   from the archived N3 rootfs or present on a live partition.
2. **Key candidate verifier (offline):** keep §1.4 recipe; if any post-2021-09 PRAK/UFIE material appears in a
   new archive/leak, verify head signature + `md5_unsign` + `payload_digest` before trusting any unpack.
3. **Metadata-only archival:** record the `1300` header/XML table in the archive manifest (already captured here
   and in `fw1300-sweep.md`); do not claim binary diffs.
4. **Read-only TA/device probes only if explicitly authorized later:** N3 DUSS cid `0x01`/TA cmd 65 pack-version
   read; ZV900 raw-TEE `VERSION`/cmd 35/65/67 read-only if `/dev/tee0` is accessible from its root shell; full
   post-invoke sample/unsampled buffer dump for TA2 cmd 2 to close the "only sampled regions checked" gap.
   T11 performed none of these; never invoke cmd 64 (keyrepo write), efuse, or any state-changing TA/DUSS
   command (cmd 11/48 probes were read-only but are not part of T11).
5. **p12 only if resumed:** remaining spaces are much larger; no need to launch now. Independent of firmware
   container key recovery.

---

## 3. ZV900 (Goggles 2) anti-rollback / RPMB gap

### 3.1 Package-level anti-rollback fields (`STATIC`)

Checked all 15 packages in `G = ~/dji-firmware/zv900/zv900_01.*.bin` (manifest has
`01.01.0000`…`01.15.0000`; latest `01.15.0000` = module `10.00.81.98`). `01.12.0000` (`10.00.81.84`) matches the
bench active slot 2 build.

- Every `zv900.cfg.sig` `<release>` has `antirollback="0"`, `antirollback_ext="cn:0"`, `enforce="0"`,
  `enforce_ext="cn:0"` (no package-requested minimum version).
- Every main `2805` module `IM*H` header has `anti_version` byte at `+0x23` = `0`, `auth=PRAK`, `enc=UFIE`,
  `auth_alg=0x40003`; every `2803` module also has `anti_version=0`, `PRAK`/`UFIE` (`01.01` is CPLD
  `34.07.26.06`; `01.02`–`01.15` are `34.08.30.02`).
- Package XML contains `md5`/`md5_unsign` for `2805`/`2803` (e.g. `01.15` `2805` md5 `dc573ff1…`,
  `md5_unsign` `d45c3ada…`), but the payloads are `UFIE`-sealed; the tar contains only `cfg.sig`, `2803`, `2805`
  (no separate `bootarea.img` or anti-rollback file). The inner `bootarea` anti-rollback byte (N3 uses header
  `+0x423`, magic at `+0x400`) is **not readable offline** for ZV900 because the `2805` payload is sealed; package
  `antirollback=0`/`anti_version=0` is verified but the embedded bootarea byte is not independently inspectable.

### 3.2 Documented device state (`LIVE (recorded)`)

From `findings/firmware/zv900-firmware-matrix.md` and the local G2 partition report
(`zv900-device-images-and-partitions.md`), bench unit `e3t_zv900`, build `10.00.81.84` / `19109`, active slot 2,
root shell `u:r:su:s0`:

- `unrd`: both slots bootable/successful; `slot_2` active, `slot_1` not; `boot_partition1.slot=1`,
  `boot_partition2.slot=2`; `boot.mode=none`; `force_ota=no`; `crash_counter=0`; `bootrom_change_num=0`;
  `dji.build.version=10.00.81.84`; **no `firmware.antirollback` key** (expected: that item is TEE/RPMB space, not
  `/dev/unrd`). `boot_control` reported `current slot is 2`.
- Slot 2 (`p14`/`p16`) is `19109`/`10.00.81.84`; slot 1 (`p13`/`p15`) is `13472`/`10.00.79.45`; raw `p2` env
  matches live `unrd`. `/cache/recovery/last_log` shows a successful previous `dji_update_engine` install from
  `/cache/ota.zip` to slot 2 (`OTA UPGRADE (A/B) INSTALL SUCCESS!!`).
- **Not tested / not measured on ZV900:** TEE AMT TA cmd 35 `firmware.antirollback` or cmd 8 `dji_get_unrd`,
  keyrepo cmd 65/67, raw `/dev/tee0` access from `su`, `dji_active_rpmb_get/set`, eMMC RPMB write counter,
  `mmc_utils extcsd read`/`bootpart read`/`rpmb read-counter`, `EXT_CSD[179]` hardware boot selector, the numeric
  anti-rollback counter value, whether a downgrade is accepted, or whether recovery enforces the counter.

### 3.3 Static comparison: where the ZV900 anti-rollback gate actually lives (`STATIC`)

**N3 fw-1000** `/tmp/zv900/dji_update_engine` (1,237,384 B, SHA-256 `335be8de57a05d3e…`) contains:
`libamt_util.so`, `dlopen libamt_util.so error`, `dji_upgrade_get_unrd`, `firmware.antirollback`,
`Anti-rollback value in image header:`, `Anti-rollback value in rpmb:`, `Anti-rollback check pass/failed`,
`bootarea` header offset `0x423` logic.

**ZV900** `dji_update_engine` (slot 2 active, 1,883,408 B, SHA-256 `c4dea1956e66a0c7…`; slot 1 1,883,424 B,
SHA-256 `3288b3b207468b37…`) contains `verify_package`, `[AB_OTA]` slot switching, `/cache/recovery/command`,
`unrd -g boot.mode`, and embedded `mmc_utils` RPMB read/write/counter strings, but **no**
`firmware.antirollback`, `libamt_util.so`, `dji_upgrade_get_unrd`, `Anti-rollback`, or `0x423` strings. Thus the
older matrix statement that ZV900 `dji_update_engine` has the same RPMB anti-rollback gate as N3 is based only on
the shared RPMB/mmc code and is **not supported** for the counter check itself.

**ZV900 anti-rollback logic is in `/system/lib64/libupgrade_upgrade.so`** (slot 2 SHA `6bb302916879d436…`;
slot 1 SHA `edbf0abdf8283fe1…`), which imports `dji_upgrade_get_unrd`, `dji_upgrade_set_unrd`, `dji_get_unrd`,
`dji_set_unrd` from `libamt_util.so` and exports:

- `upgrade_package_get_current_anti_rollback` @ `0x181fc` (calls indirect ops table; logs `get current
  anti-rollback:%d` / failure);
- `upgrade_package_get_target_anti_rollback` @ `0x19948`; `upgrade_package_update_anti_rollback` @ `0x199a0`;
- `eagle_up_sec_get_unrd` @ `0x2bf18` (calls `dji_upgrade_get_unrd` @ `0x2bc9c` or `dji_get_unrd` @ `0x2bfc4`
  depending on item); `eagle_up_sec_set_unrd` @ `0x2c098` (calls `dji_upgrade_set_unrd` @ `0x2be78` /
  `dji_set_unrd` @ `0x2c1c8`).

Relevant strings at `0x33c06`–`0x3d826`: `firmware.antirollback`, `firmware.enforce`,
`upgrade_check_anti_rollback`, `First we get antirollback from secure storage!`, `Get anti-rollback in secure
storage [%d] done.`, `Get anti-rollback in secure storage error with 0x%x`, `anti_rollback_current = %d,
anti_rollback_target = %d, anti-rollback check failed/success`, `get failed over %d times, so we think rpmb is
empty, default = 0`, `Antirollback version update from %d to %d done/failed`, `anti-rollback upgrade ver(%d) <
current ver(sec:%d)`. This shows the numeric anti-rollback gate is in the upgrade-daemon library path, reading
secure storage via `libamt_util` TEE cmd 35/8 and updating via cmd 17/7. Whether a direct recovery install (which
runs `dji_update_engine`) skips that check is a **HYPOTHESIS/untested** from static string absence — do **not**
test it; treat downgrade as unproven and the recovery path as safety-critical.

**ZV900 `libamt_util.so`** (slot 1 and slot 2 identical, 68,712 B, SHA-256 `b6e9057a7e2c6cec…`):

- Exports `dji_upgrade_get_unrd` @ `0x4b50` → TEEC cmd **35** (`0x23`) with paramTypes `0xed`;
  `dji_upgrade_set_unrd` @ `0x495c` → cmd **17** (`0x11`) paramTypes `0xdd`;
  `dji_get_unrd` @ `0x2fc4` → cmd **8**; `dji_set_unrd` @ `0x2d28`.
- Exports `dji_active_rpmb_get` @ `0x3364`, `dji_active_rpmb_set` @ `0x31c0`, `rpmb_key_inject` @ `0x2c00`,
  `dji_generate_rpmb_clear_msg` @ `0x81e0`, `dji_verify_rpmb_clear_msg` @ `0x8388`, and keyrepo wrappers
  `dji_keyrepo_update_pack` @ `0x8530` (cmd 0x40), `read_pack_version` @ `0x87c8` (cmd 0x41),
  `read_key` @ `0x8aa4` (cmd 0x42), `get_key_length` @ `0x8908` (cmd 0x43).
- **No** `dji_rpmb_anti_msg` and **no** `anti_rs_*`/`efuse_bit_rw` exports (N3 has 102 exported funcs; ZV900 has
  73; e.g. N3-only `dji_rpmb_anti_msg`, `anti_rs_*`, `amt_efuse_bit_rw`). The AMT TA UUID in-memory
  `02 94 1c e9 a0 64 0f 47 88 e7 bf 5d 3c 60 6b 6a` (`e91c9402-64a0-470f-88e7-bf5d3c606b6a`) is at `0xa330`.
- ZV900 ships `/system/lib64/libteec.so`, `/system/bin/tee-supplicant`, `/system/bin/tee`, and sealed
  `/vendor/ta/*.ta` (`PRAK`/`TBIE`, name `djita`). TEE support exists statically; live raw access untested.

### 3.4 Tools and commands available on ZV900 (`STATIC`)

From active slot 2 `Z/g2_ap_slot2_raw/system/` (also in slot 1):

| Tool (hash) | Read-only-safe forms | State-changing / forbidden forms |
|---|---|---|
| `/system/xbin/mmc_utils` (70,712 B, `5dc952c3…`) | `extcsd read /dev/block/mmcblk0` (prints EXT_CSD incl. `PARTITION_CONFIG` byte 179, `BOOT_SIZE_MULT`, `RPMB_SIZE_MULT`); `bootpart read /dev/block/mmcblk0` (selected boot partition from EXT_CSD); `rpmb read-counter /dev/block/mmcblk0rpmb` (read-only eMMC RPMB write counter; no key; **not** the TEE anti-rollback value) | `bootpart enable <n> <ack> <dev>` (writes `EXT_CSD[179]`), `bootarea update <dev>` (writes inactive boot partition, zeroes tail markers), `rpmb write-key`, `rpmb write-block`, `writeprotect set`, `hwreset enable`, `bkops enable`, `sanitize`, `gp create`, `enh_area set`, `write_reliability set` |
| `/system/bin/unrd` (68,560 B, `d230a32f…`) | `unrd` (show all), `unrd <key>` (get) | `unrd -s/-d/-b/-l/-c/--clear_all` and any set/delete/clear (writes `/dev/unrd` env) |
| `/system/bin/boot_control` (404,672 B, `4495f88d…`) | no-argument read-only status previously reported `current slot is 2` (confirm usage in binary before running) | `-m` (mark successful), `-c` (set all slots), `-e` (zero last 512 B of both boot partitions), any env/slot write |
| `/system/bin/amt_test_cmd` (68,336 B, `512027e4…`; 3 commands) | `pro_state`/`pro` if read-only (not needed) | `efuse` (`efuse_pro`), `rpmb` (`rpmb_key_inject`) — irreversible OTP/RPMB key injection |
| `/system/bin/amt_util_factory` (68,488 B, `c668aad3…`) | `keyrepo read_version` / test read forms (if exposed) — inspect before running | `keyrepo update_key <img> <product>` → TA keyrepo pack write (cmd 64) |
| `/system/bin/e3t_rpmb_inject.sh` (196 B, `2156b8e9…`) | **do not run** | calls `amt_test_cmd rpmb` when `mp_state != engineering`; RPMB key injection |
| `/system/bin/keyrepo_upgrade.sh` (772 B, `a4f5f41a…`, identical on N3) | **do not run** | calls `amt_util_factory keyrepo update_key`; keyrepo pack update |
| `/system/xbin/dji_update_engine` (slot 2 `c4dea195…`) | **do not run** | OTA/recovery install, writes slots/bootarea/env, updates counter |
| `/system/bin/dji_update_engine` / update flows | — | any DJI Assistant update/downgrade, recovery `--update_package`, sideload |

N3 also ships `rpmb_test.sh` / `ufs_rpmb_test.sh` (hardcoded test key; injects RPMB key / writes blocks) and
`keyrepo_upgrade.sh`; these are **test scripts, never run**. ZV900 packages/AP tree contain the same
`e3t_rpmb_inject.sh` and `keyrepo_upgrade.sh`; its `/system/bin` also has `amt_util_factory`.

### 3.5 Safe read-only checks vs forbidden writes

**Safe read-only (future, only if a session is authorized; none performed in T11):**

- Plain `unrd`/`unrd <key>` dump; `cat /proc/cmdline`, `getprop`, `/proc/mounts`, `/proc/devices`, device node
  listings (`ls -l /dev/block/mmcblk0* /dev/tee* /dev/teepriv* /sys/block/mmcblk0boot*/force_ro`).
- `mmc_utils extcsd read /dev/block/mmcblk0` and `mmc_utils bootpart read /dev/block/mmcblk0` — read-only EXT_CSD
  queries; require opening the block node (SELinux may deny from `su:s0`; on N3 `su:s0` was denied).
- `mmc_utils rpmb read-counter /dev/block/mmcblk0rpmb` — read-only eMMC RPMB counter query; distinct from the TEE
  `firmware.antirollback` counter and does not modify RPMB. Use only as a read-only check; it is not the
  anti-rollback value. Note `safe_restore` G8 refuses RPMB targets unconditionally even for backup; treat any RPMB
  access as sensitive and only under explicit approval.
- If a later authorized session permits TEE read-only invokes: raw `/dev/tee0` open + `VERSION` and AMT cmd 35
  (`dji_upgrade_get_unrd("firmware.antirollback", 22)`), cmd 65/67 (keyrepo read version/length), with timeout/log
  and `ps` check (H9). T11 performed no TA invokes.

**Forbidden writes / hazards (do not execute):**

- **RPMB (H1, G8):** `/dev/block/mmcblk0rpmb` writes, `mmc_utils rpmb write-key|write-block`, `amt_test_cmd rpmb`,
  `e3t_rpmb_inject.sh`, `rpmb_test.sh`, `ufs_rpmb_test.sh`, TA cmd 6 `rpmb_key_inject`, cmd 14
  `dji_active_rpmb_set`; RPMB is write-once/counter storage with no recovery. (Cmd 15 `dji_active_rpmb_get` is
  the read-only counterpart, but T11 did not invoke it either.)
- **Anti-rollback write (H2):** TA cmd 17 `dji_upgrade_set_unrd` / cmd 7 `dji_set_unrd` on
  `firmware.antirollback`/`firmware.enforce`; DUSS `sec_comm` subcmd 3; cmd 61/62 downstream update flow; N3 cmd 84
  `dji_rpmb_anti_msg` (absent in ZV900 libamt_util but present in N3). Never fire.
- **Boot/slot/env (H4):** `mmc_utils bootpart enable`, `mmc_utils bootarea update`, `boot_control -c/-m/-e`,
  `unrd -s/-d/-c/-l`, writes to `mmcblk0boot0/1` or `env`, any flashing/system/vendor write, slot switch, reboot
  into recovery/update, DJI Assistant update/downgrade. These can brick or create an unrecoverable slot/boot env;
  LK is doubly encrypted and there is no AP BootROM/fastboot fallback.
- **eFuse/OTP (H8):** `amt_test_cmd efuse`, TA `efuse_pro`/cmd 111, `amt_efuse_bit_rw`, Pigeon OTP scripts —
  irreversible by construction.
- **Keyrepo/license/debug/password state (H10/H11):** TA cmd 64 `dji_keyrepo_update_pack`/`keyrepo_upgrade.sh`,
  DUSS state-changing cids (`0x74`, `0x32`, `0xe0`–`0xe2`, `0xe5`), secure-debug activation, device-password
  change/reset; state mutation and possible brick. `n3-operational-hazards.md` §1–2 and G8 stand.
- **Shared hardware (H13):** serialize any device access; no concurrent sessions.

### 3.6 Gaps / open questions

1. **ZV900 TEE/RPMB counter never read:** `firmware.antirollback` value, its format, and whether the N3 magic
   `0xdc61` high-word convention applies to ZV900 are unknown; `dji_upgrade_get_unrd` wrapper exists in ZV900
   `libamt_util.so` but no live TA invoke has been done.
2. **Enforcement boundary unproven:** static strings place the anti-rollback check in `libupgrade_upgrade.so`
   (upgrade daemon library), not `dji_update_engine`. Whether recovery or bootloader also enforces a counter, and
   whether `upgrade_check_anti_rollback` is always reached in the normal Assistant/upgrade flow, remains
   unverified; do not treat as bypassable or bypass.
3. **Hardware boot selector `EXT_CSD[179]` and eMMC RPMB write counter:** unmeasured on ZV900; `su:s0` SELinux may
   deny block nodes (N3 precedent). `unrd` showing active slot 2 does not prove `EXT_CSD[179]` selection.
4. **Inner bootarea anti-rollback byte:** sealed inside ZV900 `2805`; only package-level `antirollback=0` and
   header `anti_version=0` are verified. N3-style `bootarea.img` `+0x423` byte cannot be checked offline for G2.
5. **Downgrade/rollback:** package floor is zero across all 15 packages (`01.01`…`01.15`), but the device gate is
   untested; bench is `01.12` (`10.00.81.84`), so `01.05`/`01.10`/`01.01` downgrade behavior is unknown. Do not
   test on the loaner; requires sacrificial unit or verified backup/recovery plan and read-only counter study
   first.
6. **Keyrepo/TA keys on ZV900:** ZV900 has the same AMT TA UUID and keyrepo wrappers; whether a keyrepo pack is
   provisioned or `/dev/tee0` is openable from its rooted shell is also untested (cross-link Part A).

---

## 4. Concrete next safe steps (ordered, no cracks / no TA now)

1. **Offline static (ZV900 `libupgrade_upgrade.so`):** finish disassembly of `upgrade_check_anti_rollback`
   (string xrefs `0x38890`–`0x38a7f`; `upgrade_package_get_current_anti_rollback` `0x181fc`,
   `update_anti_rollback` `0x199a0`, `eagle_up_sec_get_unrd` `0x2bf18`) to document the exact counter item names
   (`firmware.antirollback`/`firmware.enforce`), return-code handling, whether `0xdc61` is tested, and how
   `upgrade_package_update_anti_rollback` writes via cmd 17/7. Compare slot1 (`edbf0abd…`) vs slot2 (`6bb30291…`)
   to see if `01.10`→`01.12` changed the gate.
2. **Offline static (ZV900 `dji_update_engine`):** confirm by disassembly whether recovery has any numeric
   anti-rollback check beyond `verify_package`/slot logic; document the absence of `firmware.antirollback`/AMT TA
   calls as a scoped static result, not as a bypass.
3. **Offline static (tools):** verify `mmc_utils extcsd read`/`bootpart read`/`rpmb read-counter` are read-only
   code paths in the ZV900 binary; verify `boot_control` no-arg read-only behavior; document exact output fields
   (`PARTITION_CONFIG` byte, `RPMB_SIZE_MULT`, counter).
4. **Offline keyrepo survey:** inspect `amt_util_factory` (`c668aad3…`) and `/system/bin/keyrepo_upgrade.sh` in
   the ZV900 raw tree; search N3/ZV900 images for a keyrepo image/pack filename; compare N3/ZV900/G3 `libamt_util`
   cmd 64/65/66/67 wrappers; check `n3-unpack`/`firmware-archive` for any pack candidate. No writes.
5. **Optional later read-only hardware (explicit operator approval, serialized):** ZV900 `unrd` + `mmc_utils
   extcsd read` / `bootpart read` + `mmc_utils rpmb read-counter`; if `/dev/tee0` accessible from the rooted
   context, read-only AMT cmd 35 (`firmware.antirollback`) and cmds 65/67; N3 DUSS cid `0x01`/TA cmd 65 version
   read. Record raw outputs, no state-changing commands; stop on any unexpected state.
6. **If new PRAK/UFIE material appears:** validate all candidates offline with §1.4 before any unpack/deployment;
   check N3 `1300` `2805` first (`md5_unsign c98c86ef…`), then `1100` (`db240754…`) and ZV900 modules.
7. **Do not:** run any cracker job (GPU/CPU), invoke TA/DUSS/DUML, run `keyrepo_upgrade.sh`, `e3t_rpmb_inject.sh`,
   `rpmb_test.sh`, `amt_test_cmd efuse/rpmb`, `mmc_utils bootpart enable/bootarea update/rpmb write-*`,
   `boot_control -m/-c/-e`, `unrd -s/-d/-c/-l`, update/downgrade, or write partitions.
