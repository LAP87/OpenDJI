# ZV300 `01.00.1300` — Fetch Attempt & Root-Surface Sweep (UFIE-blocked)

Status 2026-12-16 — STATIC/offline: package **fetched & verified** (from the
Assistant-2 cache; DDD 404s) · `system.img`/`vendor.img` **not producible offline**
(`UFIE`, no key in the keybag) · decomp sweep therefore run as
**0900 vs 1000 re-verification** with 1300 carried at package level only.
No adb device was touched.

---

## 1. Fetch & provenance

| File | Size (B) | SHA-256 | Check |
|---|---:|---|---|
| `zv300_2805_v10.00.67.15_20261019.ar0.pro.fw.sig` | 295,949,920 | `8ab8884075939fec7339dc48e439789e416ff3862d9acd43726190834b7a872c` | OK |
| `zv300_1403_v48.00.07.47_20260113.pro.fw.sig` | 88,128 | `81091ef1623da8765c3e4f79b26adb0c88d9aac1c341ae9b8ecffe358f754be0` | OK |
| `zv300.cfg.sig` | 3,360 | `ac2c2b8b44b2425c962935e74559b59fea73265f0f8fe090e6c033e14f916482` | OK |
| `V01.00.1300_zv300_dji_system.bin` (local tar wrapper) | 296,048,640 | `b4a78aedbad4c68aca01abdb78e0e6463d2d0b29a1033b05da60811992570075` | OK |

All copied 2026-12-16 to `~/Projekt/opendji-archive/artifacts/fw-1300/`
(`README.md`, `SHA256SUMS.txt`, `payload_2805.bin` = stripped-but-still-encrypted
2805 payload) from `artifacts/firmware-archive/assistant-2026-12-02/01.00.1300/`.

Download-route history for the N3 archive:

1. `0112`–`1000`: DankDroneDownloader DDD2 (proxies `dl.djicdn.com`), SHA-256
   verified — `artifacts/firmware-archive/MANIFEST.json`.
2. `1100`/`1300`: DDD preview publishes `sha256_published`
   (`88603B44EBD5A36D71083D2482E420BC99C7E6CE08A6E10070E70946739332D0` for
   1300) but `download/start` returns **404**; the 1-byte placeholder tars in
   `firmware-archive/` are the record of that failure.
   Working route: DJI Assistant 2 (Consumer Drones Series) V2.1.42, module URL
   `https://mydjiflight.dji.com/getfile/firmware` captured from the
   Assistant process memory on 2026-12-02 **before** any download/flash
   started; the goggles stayed on `01.00.0900`
   (`firmware-archive/assistant-2026-12-02/README.md`).

First-party verification from the manifest XML inside `zv300.cfg.sig` (1300):

- `formal="01.00.1300"`, `from="2026/10/19"`,
  `enforce_time="2026-10-19T13:23:02+00:00"`
- `antirollback="0"`, `enforce="0"` (also `_ext cn:0`) — downgrade to `0900`
  remains policy-allowed
- module `2805` `v10.00.67.15` (`ZV300_E3T`): `size="295949920"`,
  `md5="19ca8edec6e8cda95680d6dc19578397"` (recomputed, matches),
  `md5_unsign="c98c86efdfee4925e632cef4846cabaa"`
- module `1403` `v48.00.07.47` (`ZV300_GFSK`): `size="88128"`,
  `md5="7ff6a34511634358aff7604dec90db7c"` — bit-identical module to 1100's

## 2. Unpack attempt: blocked by `UFIE` (no key offline)

Replicated the `fw-1000` flow (`dji_imah_fwsig.py -u -f`, then
zip → brotli → `sdat2img`):

- `payload_head.ini` for 1300: `enc_key=UFIE`, `auth_key=PRAK`,
  `auth_alg=262147`, `scramble_key=9B 46 42 56 …`, `date=2026-10-19`.
- Head signature fails under **all 8 PRAK keys** in the keybag
  (2017-01 … 2021-09, one run each) → 1300 is signed with a
  post-2021-09 PRAK whose key is not in the bag (matches
  `crypto-and-containers.md`: "PRAK > 2021-09 is private").
- Fresh `UFIE-2021-08` run on the 1300 module: chunk checksum verification
  fails and the output payload stays encrypted — magic `f506e409e076c48d`,
  `sb@1080 = 83dc` (not ext4 `53ef`), entropy **7.96**.
- Prior attempts (recorded, not repeated in full): `keys/.tried` — all 36
  keybag keys incl. `UFIE-2018-01/-2018-07/-2019-11/-2020-04/-2021-06/-2021-08`
  tried 2026-12-11/12 (`zv300_key_test.py`); the stripped payloads
  `~/.opendji-safe/keytest/zv300-1300_2805.bin` (295,949,302 B) and
  `artifacts/n3-unpack/out1300_2805.bin` both verify as still encrypted
  (entropy 7.96, no `PK`/`hsqs`/`53ef`).

**Conclusion:** with the material on this machine, `system.img`/`vendor.img`
for 1300 cannot be produced offline. Production of the 1300 tree requires
either the post-2021-09 PRAK+UFIE key pair or a live plaintext dump from a
1300-running device (out of scope here — the attached N3 was not touched).
Per the sweep brief: documented and stopped there; **no 1300 binary claims
are made anywhere in this report.**

## 3. Sweep method (what *was* verifiable)

- Trees: `artifacts/zv300-0900/{decomp,root}` and `artifacts/fw-1000/{decomp,root}`
  (Ghidra-exported C, one file per binary) + raw `root/bin` binaries.
- Tree integrity check: `debugfs`-dumped `dji_sys` from
  `zv300-0900/images/system.img` is byte-identical to
  `zv300-0900/root/bin/dji_sys` (`181f4d39946ba7ca…`) — the 0900 root tree
  was not modified after extraction.
- Tools: `diff`, `strings`, `grep`, `cmp`, `readelf` only (no Ghidra re-run).

## 4. Findings per binary

### `dji_blackbox` — the `19/31` log-export RCE

| | 0900 | 1000 |
|---|---|---|
| `bb_event_cb_log_export_ext` | `0x5ff80` | `0x602d0` |
| `bb_exp_ext_log_export_start` | `0x604f0` | `0x60890` |
| `bb_misc_path_char_whitelist_check` | **absent** | `0x381f0` (360 B) |
| Sink `snprintf("busybox df \| grep %s", client_str)` → `bb_misc_system` | present, ungated | present, **gated** |

- 0900 (vulnerable): DUML `0x0a→0x5d, set 0x19, id 0x31, type 0x40` payload
  `01 02 00 <len> <client string> 00` reaches
  `bb_event_cb_log_export_ext` → `bb_exp_ext_log_export_start`, which runs
  `system("busybox df | grep <client string>")` unquoted (`bb_misc_system`),
  uid 0, `u:r:dji_services:s0`. No character validation on the client string.
- 1000 (sanitized): `bb_misc_path_char_whitelist_check` runs on the client
  string (`param_3 + 4`) before the sink — decomp lines 45146 (in the event
  callback), 46786 (in `bb_exp_ext_log_export_start`), 47678 (third export
  path) = the three export paths the matrix lists as `0x60608`, `0x60a6c`,
  `0x62b2c`. Accepted set: `[A-Za-z0-9._/-]` (alnum via case-folded range
  check, plus `-`, `.`, `/`, `_`); `..` rejected outright; anything else logs
  `"path_char_whitelist_check: '%s' contains disallowed char '0x%02x' at pos %ld"`
  and the export path aborts with
  `"special store path contains invalid characters, rejected: %s"`. Shell
  metacharacters (`;`, `$`, space, backtick, quote) cannot reach
  `bb_misc_system`. The sink itself survives as root-executed
  `busybox df | grep <clean-path>` — injection dead, surface narrowed.
- 1000 build stamp: `blackbox service version … built: Jun 9 2026 03:32:12`
  (matches `prop.default` `ro.bootimage.build.date`).

### `dji_sys` — swarm upgrade task, `0x54/0x30`, platform hook

| Surface | 0900 | 1000 |
|---|---|---|
| `swarm_md_upgrade_task` | `0x16030` | `0x16030` (same) |
| `sys_platform_e1e_wm280_post_init` hook (`*(param_1 + 0xb8) = …`) | present (line 119923) | present (line 119923) |
| `duss_event_register_dynamic_command(…, 0x54, 0x30, …)` | line 120366 → `PTR_sys_event_swarm_upgrade_control_002a0ce8` | line 120366, same PTR address |

- Decomp diff 0900↔1000: 1,408 / 216,145 lines (0.65 %), dominated by shifted
  `.rodata` string addresses (`&DAT_0011977f` → `&DAT_00119782`,
  `&DAT_0010d67d` → `&DAT_0010d674`); the three surfaces above are
  byte-for-byte the same code at the same addresses. The binary differs in
  291,648 / 1,729,688 bytes (same size) — a rebuild with table/pointer
  shifts, no functional change at the audited surfaces.

### `dji_agent`, `dji_upgrade`, `dji_fw_verify`

Bit-identical 0900↔1000 (`dji_agent` 39,280 B; `dji_upgrade` 28,960 B;
`dji_fw_verify` 7,584 B).

### `dji_wlm`

+56 B (1,570,096 → 1,570,152 B); decomp diff is pointer-table
shifts (+0x10) plus the matrix-reported 12–20 B length check in the link-switch
path; `libwlm.so`/`dji_sdrs_agent` unchanged functionally (matrix §2;
`dji_sdrs_agent` same size, 48,796-byte rebuild noise).

### `upgrade_test` surface (test-harness root wedge)

| Item | 0900 | 1000 |
|---|---|---|
| `/system/bin/upgrade_test` | `8a8ba68747f4434d…` | **identical** |
| `/system/bin/start_upgrade_test.sh` | `fb16646b6872fb74…` | **identical** |
| `/system/etc/init/upgrade_test.rc` | identical | identical |
| Strings in binary | `/cache/upgrade_test/`, `load_cmd` | same |
| In script | `TEST_PARAM_FILE="/data/upgrade_test_param"`, `-e` → exec | same |

`upgrade_test.rc` (both): `service upgrade_test /system/bin/start_upgrade_test.sh
-e dji.upgrade_test_param`, `disabled`, `oneshot`, `class core`, `user root`,
`group root` — a root-context one-shot whose parameter file
(`/data/upgrade_test_param`, OTA-surviving) and work dir (`/cache/upgrade_test/`)
are fully attacker-writable paths if `dji.upgrade_test_param` can be set or the
file planted. Unchanged between 0900 and 1000.

### init / props

- `init.e3t.rc` line 54 (both): `service sys_perf_log /system/bin/sys_perf_monitor`
  — the 4-dir unquoted-filename hook surface persists (see
  `n3-root-and-persistence.md`; `sys_perf` hooks survive OTA via `/blackbox`).
- `service.adb.root` / `ro.debuggable`: **absent** from all stock
  `build.prop`/`prop.default`/rc files in both versions — they are runtime
  properties set by the `boot-adb.sh` injection, not firmware defaults.
- `etc/prop.default`: build fingerprint `29024` → `32056`, build date
  Mar 25 → Jun 9 2026, sample `ip_addr` `192.168.60.2` → `192.0.2.2`.
  Still `userdebug/test-keys`.
- `/system/etc/dji.json`: same size (208,942 B), SHA
  `8f284849…` → `fe6d9a0a…`; full diff = `pwm_duty` 30→55 and `fan` 50→55
  (thermal config only). Carries `/process/dji_upgrade` log config and
  `/process/dji_sys/sysmode/start_upgrade_bitmap` — no new test/upgrade
  surfaces.

### Scope note

`bin/ + lib64/ + etc.` hash scan: 39 changed files 0900→1000 (the matrix's
"91 modified files" covers the whole system image).

## 5. Comparison table `0900` vs `1000` vs `1300`

| Dimension | 0900 | 1000 | 1300 |
|---|---|---|---|
| Package | `V01.00.0900_zv300_dji_system.bin`, 222,156,800 B, plaintext ZIP | `…1000…`, 222,412,800 B, plaintext ZIP | `zv300_2805_v10.00.67.15_20261019.ar0.pro.fw.sig`, 295,949,920 B, **UFIE** |
| SHA-256 (module) | `21E35292…D59E0` | `BCECE3F2…1040B` | `8ab88840…872c` (verified) |
| Release / enforce date | 2026-06-09 build | 2026-06-09 build (fingerprint 32056) | 2026-10-19 (`enforce_time` 13:23:02Z) |
| Head signature | PRAK-2021-09 (verifies) | PRAK-2021-09 (verifies) | **fails all 8 bag PRAKs** (post-2021-09 key) |
| `bb_event_cb_log_export_ext` | `0x5ff80`, ungated sink | `0x602d0`, whitelist-gated | **unknown — encrypted** |
| `bb_misc_path_char_whitelist_check` | absent | `0x381f0`, 3 call sites | **unknown** |
| `swarm_md_upgrade_task` | `0x16030` | `0x16030` | **unknown** |
| `duss_event_register_dynamic_command 0x54/0x30` → `PTR_sys_event_swarm_upgrade_control` | `…002a0ce8` | same | **unknown** |
| `sys_platform_e1e_wm280_post_init` hook | present | present | **unknown** |
| `upgrade_test` + `start_upgrade_test.sh` + rc | present, root oneshot | bit-identical | **unknown** |
| `sys_perf_log` service (`init.e3t.rc:54`) | present | present | **unknown** |
| `service.adb.root`/`ro.debuggable` in stock props | absent | absent | **unknown** |
| `antirollback` / `enforce` | `0` / `0` | `0` / `0` | `0` / `0` (from DJI cfg XML — the one 1300 fact that is binary-independent) |
| `md5_unsign` (2805) | — | — | `c98c86efdfee4925e632cef4846cabaa` |

## 6. Do `19/31`, `0x54/0x30` and `upgrade_test` survive in 1300?

**Not provable from this machine.** The 2805 payload is `UFIE`-encrypted under
a key outside the 36-key bag, and the head is signed with a post-2021-09 PRAK,
so no 1300 binary can be produced or checked offline. Package-level facts only:
`antirollback=0` + `enforce=0` still hold (downgrade to `0900` remains the
fallback route), and the 1403 GFSK module is unchanged from 1100. Judging by
DJI's 0900→1000 pattern (narrow whitelist patch, everything else untouched),
the `0x54/0x30` swarm registration and the `upgrade_test` wedge likely persist —
but that is inference, not evidence, and this report deliberately makes no
claim. Verification paths that would settle it: (a) obtain the post-2021-09
PRAK/UFIE keys, or (b) dump the 1300 system partition in plaintext from a
device running 1300 (separate, hardware-touching session).

## 7. Files & reproduction

```sh
cd ~/Projekt/opendji-archive/artifacts/fw-1300 && sha256sum -c SHA256SUMS.txt
# UFIE evidence:
python3 ~/Projekt/opendji-archive/reference/repos/dji-firmware-tools/dji_imah_fwsig.py \
  -i fw-1300/zv300_2805_v10.00.67.15_20261019.ar0.pro.fw.sig \
  -m /tmp/p1300 -f -u -k UFIE-2021-08   # → checksum verify fails, entropy 7.96
# Surfaces (0900 / 1000):
grep -n "bb_misc_path_char_whitelist_check" artifacts/fw-1000/decomp/dji_blackbox.c
grep -n "0x54,0x30" artifacts/{zv300-0900,fw-1000}/decomp/dji_sys.c
sha256sum artifacts/{zv300-0900,fw-1000}/root/bin/upgrade_test
```
