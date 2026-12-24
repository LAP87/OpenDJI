# ZV300 Firmware Matrix (`0112`–`1300`), Security Audit & Downgrade Routes

Comprehensive comparison of DJI Goggles N3 (`ZV300`) firmware releases `01.00.0112` through `01.00.1300`.

---

## 1. Verified Package Archive (`ZV300`, `antirollback = 0` on all)

| Version | Package File | Size (B) | SHA-256 | ELF Count | Payload Crypto | Root Status |
|---|---|---:|---|---:|---|---|
| `01.00.0112` | `V01.00.0112_zv300_dji_system.bin` | 206,100,480 | `F379AFD95B38C53B952686D4D4163056F3849EBADE67FE41CE56EAE41A258313` | 600 | Plaintext ZIP | Binary-identical system to `0200` |
| `01.00.0200` | `V01.00.0200_zv300_dji_system.bin` | 206,100,480 | `04296C06000498D429118AAE09BE5222B8B3AD8DDEF6E98C7FB32911DF290712` | 600 | Plaintext ZIP | Identical to `0112` |
| `01.00.0300` | `V01.00.0300_zv300_dji_system.bin` | 206,776,320 | `6F607603153081FFA7A1F8C6D3E57FC3A5AC595CC4313EB5BA6DB5880FAD9C69` | 600 | Plaintext ZIP | 91 changed files |
| `01.00.0400` | `V01.00.0400_zv300_dji_system.bin` | 208,291,840 | `FCD17B42EF06183E5BCFE454F6D87CB034B9028A924C4425B0FCE29796D081ED` | 600 | Plaintext ZIP | 85 changed files |
| `01.00.0500` | `V01.00.0500_zv300_dji_system.bin` | 208,435,200 | `C753D6CABD030F5C1F7C7B799CDBEBAC450F15FACED48EFAE8931BF438784FC6` | 600 | Plaintext ZIP | 102 changed files |
| `01.00.0600` | `V01.00.0600_zv300_dji_system.bin` | 212,264,960 | `2B6091F730F9E002E5DCABB92DEA8B2E3A79AD867DA6352DED72E3BA94C668EF` | 600 | Plaintext ZIP | 114 changed files |
| **`01.00.0900`** | `V01.00.0900_zv300_dji_system.bin` | 222,156,800 | `21E352920CECD774B3CF4D7CB9D62E9C6B3148B8613E76A0BA6D71EACD3D59E0` | 601 | Plaintext ZIP | **Target root build (`19/31` RCE active)** |
| `01.00.1000` | `V01.00.1000_zv300_dji_system.bin` | 222,412,800 | `BCECE3F22A24EF3D0D1EB2FBC57FA8687C3A176458E6250ADE26EE46B631040B` | 601 | Plaintext ZIP | `19/31` sanitized; `sys_perf` hooks survive OTA |
| `01.00.1100` | `V01.00.1100_zv300_dji_system.bin` | 223,354,880 | `E9D556DEF80F65EEB90D6B935A53019E0FDE1DA7DAF27F9A14E01C347E89218C` | 601 | **`UFIE`; live-decrypted on N3** | `antirollback=0`; plaintext OTA 223,250,405 B, MD5 `db2407541af51501c5704a9d31290174`; 88 changed system files vs `1000`, 42 changed vendor files |
| `01.00.1300` | `V01.00.1300_zv300_dji_system.bin` | 296,048,640 | `B4A78AEDBAD4C68ACA01ABDB78E0E6463D2D0B29A1033B05DA60811992570075` | 607 | **`UFIE`; live-decrypted on N3** | `antirollback=0`; plaintext OTA 295,949,302 B, MD5 `c98c86efdfee4925e632cef4846cabaa`; 11 added system files and 124 changed vs `1100` |

---

## 2. 12-Dimension Audit (`0112` → `1000`) & `0900` → `1000` Diff

- **Security baseline across all 8 plaintext releases (`0112`–`1000`):**
  - 41 init services, SELinux policy, `dji_fw_verify`, and `check_secure_debug` remain identical.
  - `otacerts.zip` uses standard AOSP **testkey** (`CN=Android`, valid through 2035) across all versions.
  - `/xbin/su` (`04750 root:2000`), `/xbin/procmem` (`06755`), `gdbserver`, `strace`, `tcpdump`, `fastboot`, `kexec`, and 149 test binaries remain present in all builds `0112`–`1000`.
- **`0900` → `1000` diff (`91` modified files, `0` added/removed):**
  - `dji_blackbox` (+1,176 B) added `bb_misc_path_char_whitelist_check` (`0x381f0`, 360 B), called from all three export paths (`0x60608`, `0x60a6c`, `0x62b2c`).
  - `dji_wlm` added a 12–20 B length check in `wlm_link_switch_handler`; `libwlm.so` and `dji_sdrs_agent` had **0** changed functions.

---

## 2a. `01.00.1100` and `01.00.1300` plaintext trees (2026-12-24)

Both `UFIE`-sealed `2805` modules were decrypted on-device and unpacked into
`system` and `vendor` trees; full hashes, counts and per-file deltas are in
[ZV300 `1100`/`1300` plaintext trees](zv300-1100-1300-plaintext.md).

- **File counts:** `1100` has 1,266 system files (601 ELF) + 180 vendor files
  (5 ELF), the same file set as `1000`; `1300` has 1,277 system files (607
  ELF) + 200 vendor files (5 ELF). `1300` adds 11 system files (6 ELF:
  `dji_glasses_ic`, `interconnect_service`, `interconnect_test`,
  `libapp_util_ic.so`, `libew_gls_ic.so`, `libew_gls_res.so`) and 20 vendor
  files (new Sparrow2 `universal` and `wa030` radio sets).
- **`1000` → `1100`:** 88 changed system files (82 ELF) and 42 changed vendor
  files (0 ELF); vendor changes include both TA blobs, all Sparrow2 radio
  images and DSP firmware. `etc/upgrade.json` changes the FTP fallback from
  `192.0.2.2` to `192.168.60.2`.
- **`1100` → `1300`:** 124 changed system files (115 ELF) plus 11 added and 46
  changed vendor files (0 ELF), including the vendor SELinux policy files and
  both TA blobs. The new root `dji_glasses_ic` service is gated by
  `/data/interconnect` through `product_config.sh`; `interconnect_service`
  adds a new service-ID configuration.
- **Unchanged verification baseline:** `dji_fw_verify`, `libfw_util.so`,
  `libfw_util_ca.so`, `libteec.so`, `check_secure_debug`, `adbd`,
  `dji_upgrade` and `dji_network` are byte-identical across `1000`, `1100`
  and `1300`; `/xbin/su`, `/xbin/procmem` and `test-keys` remain present.
  `dji_blackbox` changed in each build; its live `19/31` behavior on
  `1100`/`1300` was not tested.
- **Plaintext identity:** `1100` OTA 223,250,405 B / MD5
  `db2407541af51501c5704a9d31290174`; `1300` OTA 295,949,302 B / MD5
  `c98c86efdfee4925e632cef4846cabaa`; both match their `zv300.cfg.sig`
  `md5_unsign` values.
- **Ghidra coverage:** 1,212 per-build ELF entries deduplicated to 724 unique
  ELF hashes (505 exact-SHA reused from earlier N3 decompilation + 219 newly
  indexed, 48 batches, 0 failures); 564,246 canonical function rows across
  724 CSVs. Per build: `1100` 603 unique ELF / 399,787 rows; `1300` 609 unique
  ELF / 452,725 rows. Details and key-program counts are in
  [ZV300 `1100`/`1300` plaintext trees](zv300-1100-1300-plaintext.md#5-ghidra-coverage).

---

## 2b. Static decompilation coverage (2026-12-17 closeout)

- Merged N3 `01.00.0900` tag: [`reversing/index/zv300-0900-plus.csv.gz`](../reversing/index/zv300-0900-plus.csv.gz) — **647 programs, 506,559 function rows, 506,558 non-empty 64-hex hashes, 1 documented non-code empty row** (`.rodata` false positive in `usr/bin/busybox`; `out/p9_allowed_failures.tsv`; closeout report [`zv300-decompilation-closeout.md`](zv300-decompilation-closeout.md), deep dives [`zv300-post-closeout-deep-dives.md`](zv300-post-closeout-deep-dives.md)).
- Included: canonical AP userland (587 binaries, rehashed to 64-hex SHA-256), 16 legacy-only ELF:er + all 11 canonical P1 failures recovered (14/15 allowed failures recovered in residual pass; only a `.rodata` false positive remains), nested x86-64 busybox, crash kernel `Image_k2` (17,232 functions), production kernel (32,146 functions), live rootfs `/init` + `/sbin/init_part`, `gnssmodem`/`wcnmodem`, all 7 Sparrow2 radio variants (AP/CP/CP2/L1C/L1C2/SCP + N3 LK), `fw-1000` OTA `update-binary`.
- CEVA-X DSPs (all 7 variants): re-analyzed as typed record containers with E420Z SDK; 592,688 true type-1 code cells; SDK baseline 142,441 recognized entries extended to 146,845 instruction entries / 248,127 cells plus 11,007 `0x3Dxx` metadata cells, leaving 333,554 `.cells`; external code at `0x73340000`, 0 vector-check/alignment failures; see [`dsp/tooling.md`](../dsp/tooling.md) §8 and [`zv300-post-closeout-deep-dives.md`](zv300-post-closeout-deep-dives.md) §4.
- External blockers (not claimed as decompiled): AP boot chain inner-layer encryption (`boot0/1`, `normal`, `tos`, AP `scp`), N3 TBIE-keyed `ss_dsp0/1.fw` + 2 TAs (320 unique candidates / 1,280 tests, 0 pass; expanded local/public search found no keyrepo image or newer key; live fw_util TA rejects encrypted containers), Sparrow2 BootROM `2ca3:0040`/mask-ROM (SWD/JTAG), TRACE32/CEVA-X front-end licence/portal. P5 live chunks: clean kickoff-skip capture resolves the checksum caveat; 35/35 containers / 48/48 chunks match `plain_cksum` (2026-12-18). Frida/dynamic coverage is out of scope (no N3 Frida artifacts). A 2026-12-20 LIVE evaluation of the permissive SD-card OS (`enforce=0`) found no reduction of these blockers ([`n3-sd-os-selinux-permissive.md`](n3-sd-os-selinux-permissive.md)).

## 3. Downgrading to `01.00.0900`

Because `antirollback="0"` and `enforce="0"` remain set even in `01.00.1300`, downgrading an unrooted N3 to `01.00.0900` is supported via **DJI Assistant 2 (Consumer Drones Series)** under **GOGGLES → Firmware Update** (select `01.00.0900` and flash; verify SHA-256 first if archiving offline). Note: `enable_storage_upgrading` is disabled in `/system/etc/upgrade.json`.

**On-device `UFIE` unlock (live-verified 2026-12-24).** The `01.00.1100` and `01.00.1300` `2805` modules are `UFIE`-sealed offline, and none of the public historical `UFIE` keys decrypt them. On rooted N3, stock `/system/bin/dji_fw_verify -n 2805 -c 2805 -o <out> <sig>` decrypted both without flashing or partition changes: `01.00.1100` produced a 223,250,405 B plaintext signed OTA ZIP with MD5 `db2407541af51501c5704a9d31290174` (N3 `01.00.1000`, build `32056`, slot 1), and `01.00.1300` produced a 295,949,302 B plaintext signed OTA ZIP with MD5 `c98c86efdfee4925e632cef4846cabaa` (N3 `01.00.0900`, build `29024`, slot 2). Both match their `zv300.cfg.sig` `md5_unsign` values and pass `unzip -t`; the CLI is separate from the updater and recovery (see [update-engine-repair.md](../root-and-security/update-engine-repair.md), [on-device-fw-verify-oracle.md](../root-and-security/on-device-fw-verify-oracle.md) and [plaintext trees](zv300-1100-1300-plaintext.md)).
