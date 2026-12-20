# Goggles 3 `01.00.16.00` / build 38460 (DJI `10.00.67.17`) — partial static inventory, Ghidra index and 1400 delta (2026-12-20)

> **Superseded in scope:** the full 1600 `/system` + `/vendor` tree was pulled
> and swept in [`zv902-1600-full.md`](zv902-1600-full.md) (135 changed/new ELFs,
> 136,274 rows). This page is retained for the 13-ELF symbol-delta details.

**Evidence:** STATIC (offline inspection and Ghidra 12.2 headless decompilation
of locally available partial 1600 artifacts; no device or network access).
**Scope:** partial material found in the local FreeFPV reference tree; this is
not a full 1600 system/vendor image. Raw evidence (13 Ghidra projects, per-ELF
`decomp.c`/`index.csv`, logs, radio comparison, full report) is preserved at
`/home/lenny/.opendji-safe/g3-1600-2026-12-20/`.

Related: [`zv902-decompilation-gaps.md`](zv902-decompilation-gaps.md) §7,
[`../sdr/sparrow2-g3-1600-variants-and-selinux.md`](../sdr/sparrow2-g3-1600-variants-and-selinux.md).

## 1. Build identity and source material

Build identity from the 1600 on-device text dump
(`FreeFPV/dumps/g3-20261209-181836/props.txt`,
`files/system/build.prop`):
`ro.build.fingerprint=e3t/e3t_zv902/e3t_zv902:9/PD1A.180720.031/38460:userdebug/test-keys`,
`ro.build.version.incremental=38460`, `ro.dji.build.version=10.00.67.17`,
`ro.build.date=Mon Oct 19 14:45:31 CST 2026`. The media-work receipt
(`work/g3-stock-media-elf-zcmywomx/receipt.json`) records build `10.00.67.17`
for `e3t_zv902`; the WLM `SHA256SUMS` verifies 10/10 files, and the 4/4 media
receipt hashes match the ELF files.

Local FreeFPV 1600 roots scanned:

- `dumps/g3-20261209-181836/` (35 files: `files/system/bin`, `build.prop`,
  `dji.json`, scripts, text inventories)
- `work/g3-stock-media-elf-zcmywomx/` (39 files: 12 ELFs, receipts/configs,
  disassembly)
- `work/g3-wlm-readonly-20261210T233238Z/` (18 files: 4 ELFs, configs/scripts)

Total **83 files, 23 ELF64 AArch64**, 60 non-ELF. Machine-readable inventory:
[`data/zv902-1600-partial-elf-inventory.csv`](data/zv902-1600-partial-elf-inventory.csv).

## 2. Changed vs unchanged ELFs (against the 1400 corpus)

**13 changed AArch64 ELFs** (all now decompiled, see §4):

| Binary | Size (B) | 1600 rows | 1400 rows | Shared body hashes | Changed same-addr | New/gone addr | Names +/- | Strings +/- |
|---|---:|---:|---:|---:|---:|---|---|---|
| `dji_wlm` | 1,561,896 | 1,840 | 1,840 | 1,837 | 3 | 0 / 0 | +0 / -0 | +22 / -24 |
| `dji_sdrs_agent` | 421,920 | 910 | 894 | 589 | 44 | 694 / 678 | +19 / -2 | +212 / -153 |
| `dji_glasses` | 338,096 | 1,877 | 1,858 | 868 | 1,065 | 671 / 652 | +13 / -1 | +37 / -11 |
| `dji_gfsk_agent` | 216,832 | 346 | 346 | 345 | 1 | 0 / 0 | +0 / -0 | +9 / -8 |
| `dji_media_server` | 203,696 | 641 | 641 | 356 | 14 | 380 / 380 | +13 / -13 | +8 / -3 |
| `libOmxWlVdecSource.so` | 135,424 | 360 | 360 | 305 | 12 | 75 / 75 | +0 / -0 | +4 / -3 |
| `libWorkModeLiveview.so` | 399,848 | 1,036 | 1,031 | 505 | 419 | 457 / 452 | +3 / -1 | +19 / -7 |
| `libduml_frwk.so` | 2,512,592 | 4,071 | 4,069 | 3,084 | 512 | 1,182 / 1,180 | +188 / -186 | +16 / -9 |
| `libduml_hal.so` | 986,240 | 2,151 | 2,151 | 1,947 | 168 | 199 / 199 | +12 / -12 | +0 / -1 |
| `libduml_util.so` | 860,520 | 1,890 | 1,890 | 1,435 | 250 | 503 / 503 | +41 / -41 | +6 / -6 |
| `libduml_vcodec.so` | 332,784 | 644 | 644 | 511 | 136 | 117 / 117 | +0 / -0 | +3 / -3 |
| `libmediabinder.so` | 200,784 | 627 | 627 | 551 | 306 | 201 / 201 | +1 / -1 | +4 / -3 |
| `libwlm.so` | 403,832 | 649 | 649 | 648 | 1 | 0 / 0 | +0 / -0 | +3 / -3 |

**10 byte-identical to 1400** (whole-file SHA-256): `aaa_perf_test`,
`dji_hardlink_test`, `dji_player_performance_test`, `libOmxDuss.so`,
`libcmediabinder.so`, `libusb.so`, `libwl_codec.so`, `libwlm_liveview.so`,
`wlm_mid_info_dump`, `wlm_share_info_dump`. Six system `*.sh` scripts and the two
WLM test scripts are also byte-identical to 1400. Full delta table:
[`data/zv902-1600-partial-diff-vs-1400.csv`](data/zv902-1600-partial-diff-vs-1400.csv).

Notable deltas (symbol/string-level; full samples in the local report):

- `libWorkModeLiveview.so` adds audience-mode API (`setAudienceMode`,
  `innerSetAudienceMode`, `is_audience_mode`,
  `MEDIA_MESSAGE_ID_C_SET_AUDIENCE_MODE`, audience-not-ready logs);
  `libmediabinder.so` and `dji_media_server` gain
  `kLiveviewIsAudienceMode`/`liveview_is_audience_mode`.
- `dji_sdrs_agent` adds multi-type/NVRAM/aircraft conversion helpers
  (`sa_convert_drone_type_2_fw_id`, `sa_convert_sdr_id_2_drone_type`,
  `sa_multi_type_switch_nvram`, `sa_update_multi_drone_type`,
  `sa_get_current_drone_name`, …) and `[multi_type]` logs become
  `MULTI_BIN`/`SDRAGENT` events.
- `dji_glasses` adds daylight/alt-limit dialog tracking and aircraft-type
  handlers (`daylight_notice_on_confirm`, `eventDaylightOnlyFlightDialogClick`,
  `gs_sysmode_set_aircraft_type`, …).
- `libduml_frwk.so` adds `[wl_prot_vdec] strm_to_vdec exit: …` diagnostics;
  build strings change from `Jun  9 2026` to `Oct 19 2026` across changed ELFs.
- `dji_gfsk_agent`, `dji_wlm`, `libwlm.so` have only 1, 3 and 1 changed
  same-address function bodies respectively (mostly build/string/one-code
  delta); `libduml_frwk.so` (512 changed + 1,182 new / 1,180 gone) and
  `libWorkModeLiveview.so` (419 changed) show real code/layout changes.

Non-ELF deltas: `files/system/build.prop` differs in 8 lines (build
`32055→38460`, display/fingerprint, date `Tue Jun 9 2026 → Mon Oct 19 2026`,
host, recovery id); `files/vendor/build.prop` is 1600-only (no local 1400 vendor
tree); `files/system/etc/dji.json` grows 6,206→6,370 leaves (+164 added, 0
removed/changed; new `interconnect_service` 76 leaves, route-table additions,
blackbox additions); `app_liveview_pipe.json` changes `bitRate`
`10000000→20000000`; `dji_media_service.json`, latency/WLM pipeline configs are
identical to 1400. Text inventories (`bins.txt` 770 lines, `libs.txt` 470 lines,
`dmesg.txt`, `props.txt`, etc.) are hashed in the local manifest.

## 3. Note on the earlier `za530_pro` radio blanket claim

Local 1600 `za530_pro` plaintexts match `g3-1400-live` for **`l1c_BLLK`,
`l1c_L1C2`, `dsp_BLLK` and `cp_BLLK`** (both CP runs deterministic), but
**`cp_CP2` is not wholly identical**: it shares the first 54,472 / 56,900 bytes
and differs in 2,381 tail bytes (1600 SHA-256 `e764140c…` vs 1400-live
`4b9b1e41…`). The 16/16 1600 container manifest hashes verify, but offline
public `TBIE` probes failed checksum validation and are not firmware; 1600
`za530_pro` AP/SCP plaintext is not locally extracted. FreeFPV repo-root
committed `ap_BLLK`/`l1c_BLLK`/`l1c_L1C2` do not match 1400-live or the fw1600
manifest and are not 1600 evidence.

## 4. Ghidra decompilation of the 13 changed ELFs

Pipeline: Ghidra 12.2 headless (`AARCH64:LE:64:v8A`, `Export1600.java` derived
from the 1400 `g3-full`/`ExportIndexRetry` conventions; per-function timeout
90 s). Every exported body was independently re-hashed from `decomp.c` and
matches its CSV row.

| Binary | Rows | OK | Failures | Empty hashes |
|---|---:|---:|---:|---:|
| `dji_gfsk_agent` | 346 | 346 | 0 | 0 |
| `dji_glasses` | 1,877 | 1,877 | 0 | 0 |
| `dji_media_server` | 641 | 641 | 0 | 0 |
| `dji_sdrs_agent` | 910 | 910 | 0 | 0 |
| `dji_wlm` | 1,840 | 1,840 | 0 | 0 |
| `libOmxWlVdecSource.so` | 360 | 360 | 0 | 0 |
| `libWorkModeLiveview.so` | 1,036 | 1,036 | 0 | 0 |
| `libduml_frwk.so` | 4,071 | 4,071 | 0 | 0 |
| `libduml_hal.so` | 2,151 | 2,151 | 0 | 0 |
| `libduml_util.so` | 1,890 | 1,890 | 0 | 0 |
| `libduml_vcodec.so` | 644 | 644 | 0 | 0 |
| `libmediabinder.so` | 627 | 627 | 0 | 0 |
| `libwlm.so` | 649 | 649 | 0 | 0 |
| **Total** | **17,042** | **17,042** | **0** | **0** |

Published combined 64-hex normalized-body index:
[`../reversing/index/fw-1600-partial.csv.gz`](../reversing/index/fw-1600-partial.csv.gz)
(`binary,addr,addr_hex,size,hash,name`, 17,042 rows; not included in the
cross-version `FUNCTION_INDEX` totals). Per-ELF exports and the 13 read-only
Ghidra projects remain under the local evidence directory above
(`artifacts/<binary>/{index.csv,decomp.c,<binary>.csv}` and `projects/`).

## 5. What remained blocked / not verified in this partial snapshot

> **Historical snapshot (superseded by [`zv902-1600-full.md`](zv902-1600-full.md)):**
> the full 1600 `/system` + `/vendor` tree, radio plaintexts and 135-ELF index
> were completed 2026-12-20. The items below describe only this earlier
> partial subset.

- Full 1600 `system`/`vendor` tree/inventory: only the partial dump, 12 media
  ELFs/configs and 4 WLM files exist locally; text inventories name ~800+
  further binaries but provide no ELF bodies.
- 1600 vendor partition: only `vendor/build.prop`; no extracted vendor tree or
  local 1400 vendor tree for comparison.
- 1600 `wm1695` radio files: 0 local hits (device-only paths in
  `radio_files.txt`); 1600 `za530_pro` AP/SCP plaintext not available.
- No 1600 hardware verification was performed in this partial pass.
- Reproduction: `scripts/{inventory_1600.py,run_1600_decomp.py,postprocess.py,`
  `radio_compare.py,make_report.py}` and `Export1600.java` under
  `/home/lenny/.opendji-safe/g3-1600-2026-12-20/`; full narrative report at
  `g3-1600-partial-report.md` there.
