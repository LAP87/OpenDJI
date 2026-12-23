# Sparrow2 G3 `01.00.16.00` (`38460`) Variants, `wm1695` Target & SELinux Path Matrix

**Status:** ✅ live-verified on hardware (`e3t_zv902`, build `38460`, volatile RAM only — zero flash writes);
`universal`/`wa030`/`wa530` SDR profiles were added 2026-12-20 and live-validated for
tune/scan/bw/restore, search-hold, gain/DC and the D-cache quiet-window probe (packed L1C scan
record, hold/clamp words, gain/DC DTCM tables — see §4). The fixed D-cache hooks were
live-validated on all three on 2026-12-23 (§4.6). The distinct `wm1695` hold/clamp,
gain-control and DC layouts were derived statically from its decrypted L1C2 plaintext
(§4.7) and live-validated on G3 38460 on 2026-12-23.
**Companion docs:** [`sparrow2-g3-live-surface-scan.md`](sparrow2-g3-live-surface-scan.md) (`32055` / `01.00.14.00` baseline),
[`rxdfe-and-iq-streaming.md`](rxdfe-and-iq-streaming.md) (RXDFE + Band 4 expansion),
[`sparrow2-firmware-map.md`](sparrow2-firmware-map.md) (static census),
[`../firmware/zv902-1600-radio.md`](../firmware/zv902-1600-radio.md) (offline 1600 container decryption, plaintext dedupe, new ARM/DSP index),
[`selinux-and-injection.md`](../root-and-security/selinux-and-injection.md) (`su` / `dji_services` boundaries).

---

## 1. Stock G3 `01.00.16.00` (`38460`) Sparrow2 Variant Inventory & `za530_pro` Identity

Inspected read-only on a live Goggles 3 unit running build `38460`:

- `ro.build.fingerprint=e3t/e3t_zv902/e3t_zv902:9/PD1A.180720.031/38460:userdebug/test-keys`
- `ro.build.display.id=e3t_zv902-userdebug 9 PD1A.180720.031 38460 test-keys`
- `ro.product.device=e3t_zv902`, `ro.boot.slot_suffix=2`, `persist.dji.pigeon_current_type=` (empty on the queried property)

Subdirectories present under `/vendor/modem_firmware/sparrow2/`:
`universal`, `wa020`, `wa030`, `wa140`, `wa233`, `wa520`, `wa521`, `wa530`, `wm1695`, `za530_lite`, `za530_pro`.

Offline decryption of all 60 IM*H/TBIE containers from the pulled 1600 tree
confirms these relations: root/`za530_pro` plaintexts equal 1400-live, `wm1695`
and six other variants reproduce their 1400 plaintexts, while
`universal`/`wa030` are new and `wa530` changed; all three add `L1C3`
(`0x731D8000`). See [`../firmware/zv902-1600-radio.md`](../firmware/zv902-1600-radio.md).

In the root `/vendor/modem_firmware/sparrow2/` directory, the 10 modem/NVRAM files match `/vendor/modem_firmware/sparrow2/za530_pro/` byte-for-byte via hard links (`link count = 2`), while `wm1695/` contains a completely distinct AP/CP/DSP/IPC/L1C build and regulator `pwr.bin`:

| File | Root & `za530_pro/` Size | Root & `za530_pro/` MD5 | `wm1695/` Size | `wm1695/` MD5 |
|---|---:|---|---:|---|
| `ap.img` | 317,344 B | `a55db1ccf6da3f57ec245cc937342bc3` | 309,600 B | `ae7771f480371123a044d944a0a12a9e` |
| `l1c.img` | 644,736 B | `085e410a3ebd1b493c2de12c7b1fc996` | 597,856 B | `62062cb6870c9fb48758a71770240ced` |
| `cp.img` | 509,312 B | `348efc9828e10c39d02bac0660f5ee10` | 430,368 B | `faf7bd59ea513fccb20cacd60788f41f` |
| `dsp.img` | 255,648 B | `141e9ea07991c4f47c60c8d1fa8e8b87` | 359,648 B | `7d56c177f50c3144adff21dce9b80fcd` |
| `ipc.bin` | 608 B | `57a39ff9b328d1b8fdfa59208a39ce3f` | 864 B | `1d743e473df406bf37cd395df07697c3` |
| `pwr.bin` | 123,248 B | `161c0cfbf60b96fbcd1bb1d5e63fd70f` | 123,248 B | `dea07dcdbf2447e2362974ff8229f26c` |
| `scp.img` | 46,816 B | `a871d7d64cc4700c037f9ab8d3e70e6f` | 46,816 B | `ceb2565e7fcb5376c65c4bb1b28d78ef` |
| `cp_nvram.bin` | 1,120 B | `703b38610fb83cafa7c3fc7454092417` | 1,120 B | `703b38610fb83cafa7c3fc7454092417` |
| `rf_nvram.bin` | 10,336 B | `87e17ead9e9d084d2c80b82f7c61b7d4` | 10,336 B | `87e17ead9e9d084d2c80b82f7c61b7d4` |
| `share_info.bin` | 80 B | `66ef7a89644409bfc6a995100ee4ceed` | 80 B | `66ef7a89644409bfc6a995100ee4ceed` |
| `bootarea.img` | 131,072 B | `000ef178fc76a6ef0a7dce285d8feb6b` | *(shared root)* | — |
| `amt.bin` | 428,128 B | `b45fa6a18b0274f55025f7b8e5e718eb` | *(shared `/cali`)* | — |

Staged in volatile LK RAM (`fbflash modem-pub_key`, `modem-sparrow-ap`, `modem-sparrow-l1c`), build `38460` `za530_pro` matches the verified `01.00.14.00` (`TARGET_G3_1400`) hook slot and Band 4 offsets verbatim:

- `dw 0x894 8` -> `0x00000894: 0004b95c 0000a625` (`slot = 0x898`, stock `0x0000a625`). Table
  entry audit: the `do_system_init` table is `{name_ptr, func_ptr}`; `0x894` is name
  `"bsp_version_init"` and `0x898` is its function `0x0000a625`. This is the live-proven
  slot historically labelled `STOCK_OMC_INIT` / `omc_slot = 0x898`; it is kept unchanged
  for live compatibility (the true `omc_init` row is name `0x89c`, func slot
  `0x8a0` = `0x00022d91`, NOT patched).
- `dw 0x71047080 6` -> `0x71047080: 000003e8 0a8009eb` (`l1c_band4_check = 0x71047084`)
- `dw 0x710493f4 8` -> `0x710493f4: 08ec0888 0a8109eb`

---

## 2. Native `wm1695` AP/L1C Memory Map, Band 4 Expansion & Live Verification

Some production G3 units run the `wm1695` Sparrow2 variant natively (`ap.img = 309,600 B`), which requires `TARGET_G3_WM1695` addresses instead of `TARGET_G3_1400`.

### 2.1 Verified AP Thumb-2 Symbols (`omc_slot = 0x890`)

Pre-patch LK check at `0x88c`: `dw 0x88c 8` -> `0x0000088c: 0004a91c 00027a21`.

| Symbol | Thumb-2 Address (bit0 = 1) |
|---|---:|
| `STOCK_OMC_INIT` | `0x00027a21` |
| `AP_LOG` | `0x000058d5` |
| `KAL_TASK_CREATE` | `0x00022aa1` |
| `VTASK_DELAY` | `0x00038341` |
| `XTASK_GET_TICK` | `0x0003c2c9` |
| `DEV_FIND_NAME` | `0x0000f919` |
| `DEV_OPEN_ID` | `0x0000f975` |
| `DEV_READ` | `0x0000f9a1` |
| `DEV_WRITE` | `0x0000fa2d` |

### 2.2 Verified L1C DTCM Map & Scan State (`g_link_ctx` at `0x20054358 + 0x8fc`)

- `L1C_DUMP_BASE_PTR = 0x71201ec8` (live hardware dump engine base `0x50020000`)
- `L1C_RXDFE_DUMP_CTL = 0x71202eac` (disassembled from L1C ITCM `0x71026426..0x710266c4`; `+0x00` enable/tap/`ant_mask`, `+0x04..+0x20` fields match `s2_ap_hook.c` verbatim)
- `L1C_SCAN_BW = 0x71254c54` (bits `[23:16]` = BW code; stock `0x00040402`)
- `L1C_SCAN_SLOT0 = 0x71254c5c` (`nf0 << 16 | ...`; stock `0x03fc0200`)
- `L1C_SCAN_SLOT1 = 0x71254c60` (`flag << 16 | nf1`; stock `0x00010a00`)
- `L1C_RF_CUR_NF = 0x7124f034` (`cur_nf` in low 16 bits; `cur_bw` at `0x7124f044`; stock firmware hops `0x03fc <-> 0x0a00`)

### 2.3 Verified L1C Band 4 Table Expansion (`5470.5–5969.5 MHz`)

Check word at `0x71047158`: `0a8009eb` (NF `0x09eb..0x0a80`, i.e., `5725.5–5874.5 MHz`). Unlike `za530_pro` `1400` (odd-halfword aligned start/count arrays), `wm1695` uses **even-halfword alignment** (`band[2]`..`band[5]` paired `(0x7104AA90, 0x7104AA94)` / `(0x7104AAA0, 0x7104AAA4)`):

| Address | Value | Meaning |
|---:|---:|---|
| `0x7104714C` | `0x00000000` | Disable uncalibrated entry `[3]` |
| `0x71047158` | `0x0ADF08EC` | Expand entry `[4]` to NF `2284..2783` (`5470.5–5969.5 MHz`) |
| `0x7104715C` | `0x00537924` | `base_khz = 5470500` (`@2539 = 5725500 kHz` unchanged) |
| `0x71047164` | `0x00000000` | Disable uncalibrated entry `[5]` |
| `0x7104AA90` | `0x00000888` | Preserve `band[2].start = 0x888`, zero `band[3].start` |
| `0x7104AA94` | `0x000008EC` | Set `band[4].start = 2284`, zero `band[5].start` |
| `0x7104AAA0` | `0x00000064` | Preserve `band[2].count = 0x64`, zero `band[3].count` |
| `0x7104AAA4` | `0x000001F4` | Set `band[4].count = 500`, zero `band[5].count` |

### 2.4 Live Hardware Verification Results (`wm1695` on G3 `38460`)

| Check / Command | Observed Output |
|---|---|
| LK hook boot (`usb0bulk10`, pre-`sdrs_agent`) | `2ca3:1020` `speed=5000 Mbps`; `PONG tick=3169 dump_id=0xc4670000 dump_cfg=0x00130101 dump_dst=0x731d8000 rxdfetop=0xc4680000 rfc_id=0xc4680000` |
| Post-`dji.sdrs_agent_service=1` ping | `PONG tick=6761 dump_id=0xc4670000 rxdfetop=0xc4680000 rfc_id=0xc4680000` |
| `s2_usb3_ctl bw 4` | `status=0x00000000 reg=0x00040402` |
| `s2_usb3_ctl tune 09ab` (R1, `5658.5 MHz`) | `status=0x00000000 cur_nf=0x000009ab lock_ms=2` |
| `s2_usb3_ctl tune 0aae` (R8, `5917.5 MHz`) | `status=0x00000000 cur_nf=0x00000aae lock_ms=2` |
| `s2_usb3_ctl iq ... 0x3c000 0x00103100 0x0c` | `st=0x731e1a21 len=245760` in `14.1 ms` (`16.66 MB/s`) |
| `s2_usb3_ctl scan 0a3b` | `lock_ms=9 nsamp=16384 rms2=103.64 pk2=764 rms3=87.56 pk3=444 dt_ms=52` |
| `s2_usb3_ctl ant 0a3b g3` | Single chains `0x01=1163`, `0x02=1162`, `0x04=1201` (`BEST`), `0x08=1160` |
| `s2_usb3_ctl antsurvey 0a3b g3` | Active-phase pairs `0x06=1168/1168 (corr=442)`, `0x0a=1975/1993 (corr=442)`, `0x0c=2238/2217 (corr=455)`; dead-phase windows yielded `rms0=28..39` |
| `s2_usb3_ctl demods8 0x10000 0x04 0 -` | `bytes=65536` in `16.6 ms` (`3.77 MB/s`) |
| `s2_usb3_ctl restore` + 12 polls (`0.25 s`, `0x7124f034`) | `RESTORE_DIGITAL status=0x00000000 scan_bw=0x00040402`; resumed stock hopping `000003fc <-> 00000a00` across all 12 polls |
| `s2_sdr_daemon --dir /data/local/odji --target g3 --scan-once common` | `SCAN DONE: ch=47 hits=16 med_rms=7 best=R6(5843MHz -62dBm)` |
| `odji_analog_start.sh --skip-bringup --stage-dir /data/local/odji --dir /data/local/odji` + `analog_ctl.sh route host8` + `--stop` | Daemon online (`temp_c=42`, `route=host16 -> host8`), zero leakage into `/data/local/tmp/odji`, `--stop` restored stock `2ca3:1020` `5000M` |

---

## 3. Stock G3 `38460` SELinux Policy Path Matrix

Extracted directly from the stock G3 `38460` CIL policy (`plat_sepolicy.cil` and `vendor_sepolicy.cil`):

| Domain | `system_data_file` (`/data/local/odji`) | `shell_data_file` (`/data/local/tmp`) | `media_rw_data_file` | Kernel / SELinux Notes |
|---|---|---|---|---|
| `u:r:su:s0` | Full `dir`/`file`/`fifo_file` RW + `create` + `map execute execute_no_trans` | **No allow rules** | — | `module_request`, `setsched`; no `syslog_read` |
| `u:r:adbd:s0` | **No allow rules** | Full `dir`/`file` RW + `create` | Full `dir`/`file` RW + `create` | `selinuxfs` read, `read_policy` |
| `u:r:dji_services:s0` | `system_data_file_28_0` RW + `map` + `fifo_file`/`sock_file` (`dir`: no `create`) | **No allow rules** | — | `kernel_28_0 (system (syslog_mod))`, `selinuxfs_28_0` read |

Relevant CIL rules (`plat_sepolicy.cil` / `vendor_sepolicy.cil`):

```cil
(allow su system_data_file (file (ioctl read write create getattr setattr lock append map unlink rename open)))
(allow su system_data_file (dir (ioctl read write create getattr setattr lock rename add_name remove_name reparent search rmdir open)))
(allow su system_data_file (file (getattr map execute execute_no_trans)))

(allow adbd shell_data_file (dir (ioctl read write create getattr setattr lock rename add_name remove_name reparent search rmdir open)))
(allow adbd shell_data_file (file (ioctl read write create getattr setattr lock append map unlink rename open)))
(allow adbd media_rw_data_file (dir (ioctl read write create getattr setattr lock rename add_name remove_name reparent search rmdir open)))
(allow adbd media_rw_data_file (file (ioctl read write create getattr setattr lock append map unlink rename open)))

(allow dji_services system_data_file_28_0 (dir (ioctl read write getattr lock add_name remove_name search open)))
(allow dji_services system_data_file_28_0 (file (ioctl read write getattr lock append map open)))
(allow dji_services system_data_file_28_0 (fifo_file (ioctl read write create getattr setattr lock append map unlink rename open)))
(allow dji_services system_data_file_28_0 (sock_file (ioctl read write create getattr setattr lock append map unlink rename open)))
```

### Operational Consequence (Why `--stage-dir` / `--dir` + `su` Push Fallback Are Required)

1. **`adbd` cannot write `system_data_file`:** `adb push ... /data/local/odji/...` fails with Permission denied on SELinux-enforcing builds because `adbd` only has write grants on `shell_data_file` and `media_rw_data_file`. Staging into `system_data_file` works cleanly by streaming over `adb shell` (`u:r:su:s0`, `base64 -d > ...`).
2. **`su` and `dji_services` have zero rules on `shell_data_file`:** On SELinux-enforcing root sessions, binaries staged in `/data/local/tmp` (`shell_data_file`) are unreadable/unexecutable from `u:r:su:s0` and unreachable from `u:r:dji_services:s0`. Placing both staged tools (`--stage-dir /data/local/odji`) and daemon/mod IPC (`--dir /data/local/odji`, directory pre-created by `su:s0` since `dji_services` lacks `dir create` on `system_data_file_28_0`) under `system_data_file` satisfies `su:s0` execution (`die_probe`, `s2_usb3_ctl`, `s2_sdr_daemon`) and `dji_services` UI/mod IPC in one location without touching `/vendor`.
3. **Script defaults (2026-12-20):** `s2_ap_bringup.py` and `odji_analog_start.sh` now auto-select
   `/data/local/odji` for both the helper stage and ODJI IPC/state dir on G3 `01.00.1600`
   (build `38460`) / SELinux-enforcing units; N3 (`e3t_zv300`) keeps `/data/local/tmp` and
   `/data/local/tmp/odji`. Explicit `--stage-dir` / `ODJI_STAGE_DIR` / `--dir` / `ODJI_DIR` still
   win. The launcher exports `ODJI_STATE_DIR=$ODJI_DIR` and `ODJI_MODS_DIR=$ODJI_DIR/mods` in the
   UI launch command so mods and the loader resolve state under `/data/local/odji`.

## 4. New G3 1600 variants `universal`, `wa030`, `wa530` — derivation (STATIC) + live SDR validation

**Evidence:** STATIC from the decrypted plaintexts under
`/home/lenny/.opendji-safe/g3-1600-full/radio-analysis/decrypted/{universal,wa030,wa530}/`
(`ap_BLLK.bin`, `ap_head.ini`, `l1c_BLLK.bin`, `l1c_L1C2.bin`) + Ghidra per-program indexes
under `.../index/`; §4.3 scan/NF mapping and all §4.5 command results are LIVE on G3
`01.00.16.00` (`38460`, volatile RAM only). Firmware head dates: `universal` 2026-07-29,
`wa030` 2026-09-03, `wa530` 2026-09-07 (all newer L1C builds than `wm1695` 2024-10-12 and
`za530_pro` 2026-04-01). Container relations are in
[`../firmware/zv902-1600-radio.md`](../firmware/zv902-1600-radio.md).

### 4.1 Derived AP Thumb-2 symbols (`bit0 = 1`)

| Symbol | `universal` | `wa030` | `wa530` |
|---|---:|---:|---:|
| `STOCK_OMC_INIT` (actual `omc_init` entry) | `0x0002a4d5` | `0x000260f5` | `0x0002a431` |
| `AP_LOG` | `0x00006811` | `0x000064f9` | `0x00006811` |
| `KAL_TASK_CREATE` | `0x000247f1` | `0x000211f5` | `0x00024791` |
| `VTASK_DELAY` | `0x0003b9ed` | `0x000356ed` | `0x0003b701` |
| `XTASK_GET_TICK` | `0x0003f871` | `0x00039469` | `0x0003f585` |
| `DEV_FIND_NAME` | `0x00011255` | `0x0000f5bd` | `0x00011255` |
| `DEV_OPEN_ID` | `0x000112b1` | `0x0000f619` | `0x000112b1` |
| `DEV_READ` | `0x000112dd` | `0x0000f645` | `0x000112dd` |
| `DEV_WRITE` | `0x00011369` | `0x0000f6d1` | `0x00011369` |

OMC slot/check words (AP `do_system_init` table is `{name_ptr, fn_ptr}` entries from `0x400`
load base): `universal`/`wa530`: check `0x8ac`, slot `0x8b0` (name `"omc_init"`, stock
`0x0002a4d5` / `0x0002a431`); `wa030`: check `0x8a4`, slot `0x8a8` (stock `0x000260f5`).
`DEV_*` and `XTASK_GET_TICK` bodies are byte-identical to the 1400/`wm1695` patterns;
`AP_LOG` (168 B), `KAL_TASK_CREATE` (322 B), `VTASK_DELAY` (64 B) match by Thumb-2
instruction-token similarity ≥0.98/1.0; `STOCK_OMC_INIT` matches the `wm1695`/1400
`omc_init` body shape (168 B). Naming/slot correction (confirmed by Track 5 audit): the
live-proven G3 1400/1600 `za530_pro` profile's row `0x894/0x898` (stock `0x0000a625`) is
`bsp_version_init` (name `"bsp_version_init"` at `0x894`, func at `0x898`) — historically
called `STOCK_OMC_INIT`/`omc_check_addr=0x894`/`omc_slot=0x898` in code. It is kept
unchanged for live compatibility and now labelled `slot_symbol="bsp_version_init"` in
`sdr/s2_ap_bringup.py` and in the hook comment. The true `za530_pro`/1400 `omc_init` row
is name `0x89c`, func slot `0x8a0` = `0x00022d91` (Thumb aligned code `0x22d90`), and is
intentionally NOT patched blindly. The `wm1695` and new `universal`/`wa030`/`wa530`
profiles patch their actual `omc_init` last rows (`slot_symbol="omc_init"`).

### 4.2 Derived L1C Band-4 check/patch tables

The newer L1C BLLK carries two identical-layout copies of the band start/count table
(15 bands each) and a third `L1C3` (`0x731d8000`) data chunk; both start/count copies are
patched. Aligned 32-bit patch words (stock verified against each plaintext):

| Variant | Range check | Range patches (`entry[3]=0`, `nf 0x08ec..0x0adf`, `base_khz=5470500`, `entry[5]=0`) | Start/count table copies (`T0`, `T1`) |
|---|---|---|---|
| `universal` | `0x71041da0` | `0x71041d94=0`, `0x71041da0=0x0adf08ec`, `0x71041da4=0x00537924`, `0x71041dac=0` | `0x71043036`, `0x71043072` |
| `wa030` | `0x71041dd4` | `0x71041dc8=0`, `0x71041dd4=0x0adf08ec`, `0x71041dd8=0x00537924`, `0x71041de0=0` | `0x71043066`, `0x710430a2` |
| `wa530` | `0x71041d4c` | `0x71041d40=0`, `0x71041d4c=0x0adf08ec`, `0x71041d50=0x00537924`, `0x71041d58=0` | `0x71042fde`, `0x7104301a` |

For each copy `T`: `T+6 = 0x08ec0000` (start[3]=0, start[4]=2284), `T+10 = 0x001e0000`
(start[5]=0, preserve start[6]), `T+34 = 0x00000064` (count[2]=0x64, count[3]=0),
`T+38 = 0x000001f4` (count[4]=500, count[5]=0). Resulting band[2..6]: starts
`0888,0,08ec,0,001e`; counts `0064,0,01f4,0,0227` (band[3]/[5] disabled, band[4] expanded
to `0x08ec..0x0adf` = 5470.5–5969.5 MHz with exact 5725.5 MHz match at `0x09eb`). The
host test `sdr/test_s2_ap_bringup_1600_variants.py` locks all 12 aligned words per variant.

### 4.3 L1C runtime map and live-verified packed scan/NF layout

- `L1C_DUMP_BASE_PTR = 0x7120183c` (local `0x2000183c`): the 162 B L1C2 accessor at
  `0x7302e614` (same shape as 1400 `0x730191ae` / `wm1695` `0x73191794`) loads this DTCM
  pointer; identical in all three variants.
- `L1C_RXDFE_DUMP_CTL = 0x71201edc` (local `0x20001edc`): the 178 B L1C2 accessor at
  `0x7302f56a` is instruction-identical to 1400 `0x7301e52a` and loads this pointer
  (fields `+0x14/+0x22/+0x23/...` match the dump-control layout); identical in all three.
- **L1C2 link context (`g_link_ctx`-equivalent):** base literal `0x20075c98` (AP
  `0x71275c98`) on `universal`/`wa030`, and `0x20075c48` (AP `0x71275c48`) on `wa530`;
  stride `0x59d0`, two contexts (index 0 is the active 5 GHz scan link). The L1C2
  accessor returns `ctx + 0x11da` (`FUN_73063f64` universal, `FUN_73063edc` wa530).
  The scan record is **byte-packed unaligned** (so the hook touches aligned 32-bit words
  `entry+0x02..entry+0x19`):
  `+0x03 count=2; +0x04 flag0=1; +0x05 u16 nf0; +0x07 u8 bw0; +0x0b flag1=1;
  +0x0c u16 nf1; +0x0e u8 bw1; +0x12 mirror count=2; +0x13 u16 nf0 mirror;
  +0x15 u8 bw0 mirror; +0x16 u16 nf1 mirror; +0x18 u8 bw1 mirror`.
  - Scan record base (`L1C_SCAN_ENTRY`): `0x71276e72` (`universal`/`wa030`),
    `0x71276e22` (`wa530`). Stock aligned words on all three at fresh boot:
    `W0=0xfc010200, W1=0x00000403, W2=0x0a000100, W3=0x00000004, W4=0x0403fc02,
    W5=0x00040a00` -> slot0 NF `0x03fc`/bw4, slot1 NF `0x0a00`/bw4 (also what L1C2
    static init `FUN_7306e446` writes). Stock hopping observed `0x03fc <-> 0x0a00`.
  - Current RF NF poll (`L1C_RF_CUR_NF`, high 16 bits): `0x7124a234`
    (`universal`/`wa030`), `0x7124a22c` (`wa530`, the `0x2004a...` global cluster shifts
    -8 bytes). Active-slot mirrors `0x71214138`/`0x7122e498` hold `bw<<16 | nf`.
  - `CMD_TUNE_5G` writes `nf` to the four packed NF fields (slot0/slot1 + mirrors),
    preserving flags/bw, and polls `L1C_RF_CUR_NF >> 16`; `CMD_SET_BW` updates the four
    packed `bw` bytes; `CMD_RESTORE_DIGITAL` writes the six stock words above.
  - Search-hold and gain/DC were ported from the 1600 L1C2 plaintexts and live DTCM
    dumps, then live-verified on all three variants:
    - hold branch word: `universal`/`wa030` `0x7303ba04`, `wa530` `0x7303b9c8`;
      stock `0xe02de140` -> patch `0xe115e116` (tbb cases 2/3 redirected to the
      keep-window block `0x7303bc34` / `0x7303bbf8`).
    - ANT clamp: `universal`/`wa030` `0x7303f466` stock `0xfb6af7fd`; `wa530`
      `0x7303f3ee` stock `0xfb88f7fd`; both -> patch `0xbf004608` (`mov r0,r1` + NOP).
    - gain-control tables: `0x7121cb68`, stride `0x1b4`, 5 records; word `a` at `+0`
      stock `0x0aec1900`; aligned word at `+4` stock `0x2d1e082d` (table 4
      `0x281e0828`), gain byte `g2` in its high byte (`+7`); patch sets bytes `+2/+3`
      and the high byte of `+4`.
    - DC-correction records: `0x71226e76` (2-byte aligned), stride `0x1c`, 16 records
      (4 antennas x 4 bandwidths). Stock first word `0x01000100`, records 4-7
      `0x01000001`; slow tracking `0x00000100`. The hook uses 16-bit stores for the
      unaligned control word and restores each record's saved original.
    - `ODJI_HOLD_GAIN_UNSUPPORTED=0`; runtime validators still fail closed
      (`ODJI_ERR_UNSUPPORTED_LAYOUT = 0xe0000005`) on any stock/layout mismatch
      (e.g. N3 `0900` or cross-variant stock words; `wm1695` has its own layout,
      §4.7).
  - Hook size note: AP hook lives at `0x51000`; on `wa030` AP rodata/init tables start at
    `0x53000`, so the new-variant hooks must stay below `0x2000` bytes. Enabling packed
    scan + tune/bw/scan/restore initially pushed `wa030` to 8409 B and overwrote the
    AP `omc_init` table (hardfault at `pc=0xeef41f2e`); adding hold/gain/DC took the
    non-LTO build to 8765 B. Final LTO hooks are `7141/7137/7141` B default and
    `8120/8116/8120` B with `ODJI_M7_DCACHE=1` (`universal`/`wa030`/`wa530`) with
    `-flto`, `-ffunction-sections -fdata-sections -Wl,--gc-sections` and the single weak
    `odji_atan_q8` LUT. The D-cache fit came from outlining the shared RXDFE dump-engine
    arm/stop helpers, shortened logs, and omitting the bench-only
    `CMD_IQ_CAPTURE_ALIGN` command (`ODJI_TARGET_G3_1600_NEW`) on these three targets;
    packed scan, tune/scan/bw, hold/gain/DC, IQ capture/stream/demod, dump, ping and
    D-cache remain. `sdr/build.sh` rejects any new-variant hook above 8192 B in both
    modes.
- `s2_ap_bringup.py` sets `scan_layout_supported=True` for all three live-validated
  profiles and still rejects unprofiled G3 variants (`wa020`, `wa140`, `wa233`, `wa520`,
  `wa521`, `za530_lite`) instead of silently using the base G3 hook.

### 4.4 D-cache / ring policy and target labels

| Target | Hook binary | Quiet ring `0x73340000` | D-cache window (`ODJI_M7_DCACHE=1`) |
|---|---|---|---|
| N3 `0900` | `s2_ap_hook.bin` | always (unless `ODJI_RING_QUIET=0`) | `M7C_TARGET_N3_0900` |
| G3 `1400` / `1600 za530_pro` | `s2_ap_hook_g3.bin` | forced off (old `0x731d8000`) | refused (`M7C_TARGET_G3_1400`) |
| G3 `1600 wm1695` | `s2_ap_hook_g3_wm1695.bin` | only with `ODJI_M7_DCACHE=1` | `M7C_TARGET_G3_1600` (live-probed window) |
| G3 `1600 universal`/`wa030`/`wa530` | `s2_ap_hook_g3_{universal,wa030,wa530}.bin` | only with `ODJI_M7_DCACHE=1` | `M7C_TARGET_G3_1600` (same policy; live-probed 2026-12-20) |

`EXPECTED_AP_SIZES` updated for container `ap.img` sizes: `universal=390336`,
`wa030=345024`, `wa530=388992` (plus existing `za530_pro=317344`, `wm1695=309600`,
N3 `298688`); host tests cover stage redirection of the 7 modem files and preflight.
The quiet-window question is cleared for all three, and the hooks now fit the 8 KiB
slot in both modes (`7141/7137/7141` B default; `8120/8116/8120` B with
`ODJI_M7_DCACHE=1`). `ODJI_M7_DCACHE=1` remains off by default. See §4.6 for the
2026-12-20/21 pre-fix run and the 2026-12-23 fixed-binary live validation.

### 4.5 Live validation (2026-12-20, G3 build 38460, volatile RAM)

Each variant was staged with `python3 sdr/s2_ap_bringup.py --product e3t_zv902
--variant <name> --stage-dir /data/local/odji` (pre/post `PING OK`, dump base
`0x50020000`), then exercised with `/data/local/odji/s2_usb3_ctl`:

| Command | `universal` | `wa030` | `wa530` |
|---|---|---|---|
| fresh scan record | `W0..W5` stock 03fc/0a00 bw4 | same | same |
| `tune 0a3b` | `status=0 cur_nf=0x0a3b lock_ms=141` | `status=0 cur_nf=0x0a3b lock_ms=118` | `status=0 cur_nf=0x0a3b lock_ms=144` |
| active mirror after tune | `0x71214138=0x00040a3b` | `0x00040a3b` | `0x00040a3b` |
| `bw 4` / `bw 5` | `reg=0x00040a3b` / `0x00050a3b` | same | same |
| `scan 0a3b` | `nsamp=16384 rms2=258.68 rms3=85.12 dt_ms=9` | `rms2=13.16 rms3=4.08 dt_ms=10` | `rms2=1512.80 rms3=1330.04 dt_ms=8` |
| `hold status` (stock) | `status=0 active=0 branch=0xe02de140 clamp=0xfb6af7fd` | same | `status=0 active=0 branch=0xe02de140 clamp=0xfb88f7fd` |
| `hold on` | `status=0 active=1 branch=0xe115e116 clamp=0xbf004608`; `scan 0a3b` rises from ~273–299 to ~1199–1757 RMS2 | `status=0 active=1`; `scan 0a3b` ~1379 RMS2 | `status=0 active=1`; `scan 0a3b` ~1502 RMS2 |
| `gain 44 slowdc` | `status=0 tbl0_a=0x2c2c1900 tbl0_b=0x2c1e082d`; all 16 DC words `0x00000100` | same | same |
| `gain 20 slowdc` / `gain stock` | `status=0`, then restored `tbl0_a=0x0aec1900 tbl0_b=0x2d1e082d`; DC originals restored (records 4–7 `0x01000001`) | same | same |
| `hold off` | `status=0 active=0` stock branch/clamp words | same | same |
| `restore` | `status=0 scan_bw=0x000403fc`, stock record restored, `0x71214138` hops `0x03fc <-> 0x0a00` | same | same |
| post-commands `ping` | `PONG ... dump_base 0x50020000` | same | same |

Quiet-window probes (`sdr/quiet_window_probe.py --adb G3SDADB --tool
/data/local/odji/s2_usb3_ctl --samples 30 --interval-ms 100`) returned `CONFIRMED`
on all three new variants: the `0x73340000` quiet window changed 0 bytes while
the `HARQRAM0` positive control changed 11,686,964 (`universal`), 11,592,470
(`wa030`) and 11,329,697 (`wa530`) bytes across 29/30 sample pairs; the old-ring
negative control changed 0 bytes. `ODJI_M7_DCACHE=1` stays off by default.
A `za530_pro` regression with the same hook build also passed hold/gain/restore
(`hold status` stock `branch=0xe027e146 clamp=0xfe1ff7fb`, `gain stock`
`tbl0_a=0x0aec1900 tbl0_b=0x06121e2d`, `restore` OK).

### 4.6 D-cache live status (2026-12-20/21 pre-fix; 2026-12-23 fixed)

The `ODJI_M7_DCACHE=1` hooks are now `8120/8116/8120` B
(`universal`/`wa030`/`wa530`, <=8192 B). Live validation on G3 SD OS build
38460 with the earlier `8104/8100/8104` B D-cache hooks:

* `wa030`: full flow passed: ping/tune/bw/scan/hold/gain/restore, `iq`
  capture (262144 B), `stream` (131072 B), `streamraw` (131072 B), and three
  `demods8 0x40000 0x04 0 --dcache` pairs gave 262144 B phase at
  `4.93/4.60/4.82` MB/s vs `4.41/4.32/4.30` MB/s uncached, no `0xe0000005`;
  afterwards `CCR` = `0x00040200` (DC clear), RNR=13 RASR = 0, and ping showed
  `dump_dst=0x73340000`.
* `universal`: non-D-cache commands passed; `demods8 --dcache` crashed the
  AP/USB (`bulk IN rc=-108`) because `m7c_all` used CCSIDR's minus-one
  NumSets/Associativity fields (maintained 63×3 instead of 64×4). Fixed in
  `sdr/m7_cache.h` with `test_m7_cache.c` T11; fixed binary 8108 B.
* `wa530`: bringup/ping/hold worked, but `tune 0a3b` timed out (`cur_nf=0`),
  `scan` returned `nsamp=0`, `gain 44 slowdc` returned `0xe0000005`, and later
  stream commands timed out; the G3 then left SD-OS ADB for stock USB composite
  without `G3SDADB`.

**Fixed-binary live run (2026-12-23, G3 SD OS build 38460).** All three
`ODJI_M7_DCACHE=1` hooks (`8120/8116/8120` B) were re-staged and exercised:
bringup/ping/tune/bw/scan/hold-on/off/restore, IQ capture, `stream`,
`streamraw` and three paired uncached vs `demods8 --dcache` runs completed on
`universal`, `wa030` and `wa530`; every `demods8` returned 262144 B. Cached
rates were `4.98/4.51/4.68` MB/s vs `4.28/3.89/4.13` uncached (`universal`),
`4.66/4.72/4.90` vs `4.23/4.30/4.18` (`wa030`), `4.68/4.70/4.68` vs
`4.26/4.35/4.07` (`wa530`). `gain 44 slowdc`/`gain stock` returned status 0
with stock/restored `tbl0_a=0x0aec1900`, `tbl0_b=0x2d1e082d` on `wa030` and
`wa530`; `universal`'s first combined run returned `0xe0000005` once, then
succeeded on the diagnostic and two repeat runs (`status=0`, DC dump showed
the expected live stock `01000100`/`01000001` words and all-slow
`00000100`, restored afterwards). After each variant `r32 0xe000ed14` =
`0x00040200`, RNR=13 RASR = 0, and `ping` reported `dump_dst=0x73340000`;
final `restore` returned `scan_bw=0x000403fc` with no daemon left. Live RF
captures differ run-to-run, so cached/uncached phase files were checked for
size/status/rate rather than bit identity. Evidence:
`/home/lenny/.opendji-safe/g3-1600-live/dcache-20261223/`,
`dcache-diag-20261223/`, `dcache-diag2-20261223/`. A separate clean `universal`
rerun completed 26/26 commands on attempt 1 with no retries and no
`0xe0000005` (mean 4.31 vs 4.52 MB/s; evidence
`/home/lenny/.opendji-safe/g3-1600-live/dcache-universal-clean-20261223/`).
`ODJI_M7_DCACHE=1` stays off by default.

### 4.7 `wm1695` search-hold, gain and DC layout (STATIC from L1C2 plaintext)

The native `wm1695` L1C2 overlay is a separate older build loaded at `0x73190000`
(not the shared `0x73018000` of `za530_pro`/`universal`/`wa030`/`wa530`), so the
other layouts do not apply.  Derivation is from
`radio-analysis/decrypted/wm1695/l1c_L1C2.bin` (SHA-256 `0c3d6b8d…`, load base
`0x73190000`) with the Ghidra/capstone disassembly and cross-checked against the
`wm1695` `l1c_BLLK.bin` accessors; no proprietary plaintext is copied here.

- **Search-hold branch/clamp.** The `tbb` search state machine is at
  `0x731a13bc` (`[r4]` cases 0–10); case 2 jumps directly to `0x731a1522` and
  case 3 through a 16-bit branch stub at `0x731a15ba`.  The shared keep-window
  block is `0x731a15f6` (flag-dependent output `0xbd`/`0xba` followed by the
  counter updates and `thunk_EXT_FUN_0001c660`), and the closing path writes
  `#0xbb` at `0x731a1580`/`0x731a163e`.  The hook redirects both cases to the
  keep-window block with two 16-bit stores (both sites are 2-byte aligned):
  - case 2, `0x731a1522`: stock `0xf1ba` = low half of `cmp.w sl,#1`;
    patch `0xe068` = `b 0x731a15f6`.
  - case 3 stub, `0x731a15ba`: stock `0xe040` = `b 0x731a163e`;
    patch `0xe01c` = `b 0x731a15f6`.
  - ANT clamp: `FUN_731a73aa` inlines the clamp instead of calling a helper.
    At `0x731a7624` stock `0xd10d2805` = `cmp r0,#5; bne 0x731a7644` guards
    two clamps (`mode==5 && count>2 -> 2` at `0x731a7628..0x731a762e`, then
    `local_28==1 && count>1 -> 1` at `0x731a7632..0x731a7640`).  Patch
    `0xbf00e00e` = `b 0x731a7644; nop` skips both clamps and leaves the
    original count byte in `[r4+0x72]` (same effect as the `mov r0,r1` + NOP
    patch on the newer L1C2 builds).
  - `ODJI_G3_HOLD_BRANCH16=1`, `ODJI_G3_HOLD_WM1695=1`; validation requires
    both branch half-words and the clamp word to match stock or patched values,
    so N3 `0900` (`0x21062001`/`0x71aaf204`) and all other variant words still
    fail closed with `ODJI_ERR_UNSUPPORTED_LAYOUT = 0xe0000005`.
- **Gain-control tables.** The wm1695 analog of the newer gain-control
  structure is initialized by `FUN_731b840c` at DTCM local `0x20082cf0`
  (AP `0x71282cf0`), 2 chips x 4 subcontexts x 5 records; record base is
  `+4 + i*0x124` and the record stride is `0x124`.  Each record carries 12
  max-gain clamp bytes at `record+0x24..0x2f`, initialized to `0x2d` (45) for
  every entry; records 0–4 therefore give 5 tables at AP `0x71282d18` with
  three 32-bit words per record (offset 0, +4, +8) all stock `0x2d2d2d2d`.
  BLLK `FUN_7101d34c` clamps `record+0x48` gain shorts against these
  `record+0x24[entry]` bytes, and `FUN_731a067e`/`FUN_731a12dc` drive the
  per-entry gain updates; the hook stores the same `gain_db` byte in all three
  words (12 clamp bytes) of all 5 records, preserving the original words for
  `gain stock`/restore.  (The older wm1695 BLLK setter `FUN_71036874` reads its
  three nominal mode steps `[-20, 10, 45]` from the static BLLK table at local
  `0x499c4` = AP `0x710499c4`; the hook intentionally does not touch L1C code
  RAM and instead limits the DTCM clamp bytes consumed by the gain loop.)
- **DC-correction records.** `FUN_73191544` is the wm1695 analog of the newer
  L1C2 DC setup (`FUN_7302e3d4`): it takes the base literal
  `0x733c3b14` (HARQRAM1, inside the hook's `0x73000000..0x733fffff` R12 map),
  indexes 4 antennas (`+0, +0x1c, +0x38, +0x54`) per context (`*0x70`) and
  writes the control byte at `+0x14` in each 0x1c record.  Therefore the
  16-record DC table starts at AP `0x733c3b28` (`base + 0x14`), stride `0x1c`,
  count 16 (4 antennas x 4 bandwidths), 4-byte aligned (`DC_WORD_UNALIGNED=0`).
  `FUN_73194f48` initializes all 4x4 records with `FUN_731918b2`, which stores
  bytes `00 01 00 01` at record `+0x14..+0x17` (`0x01000100`);
  `FUN_73191544` sets byte `+0` for active contexts, so live records are
  `0x01000100` or `0x01000101`. The hook accepts both plus slow `0x00000100`
  and restores the exact saved originals.
- **Dual branch write fix.** The initial static port wrote the same 16-bit value to both
  branch sites; because case 2 (`0xf1ba -> 0xe068`) and case 3 (`0xe040 ->
  0xe01c`) have different encodings, `hold on` corrupted case 3 and the radio
  die vanished. `hold_write_branch_values()` now
  takes separate branch/case-3 values for all stock/patch writes (host test
  source assertions added).
- **Hook size.** With separate branch writes, the extra 16-bit branch, wm1695
  clamp and third gain word, the LTO `s2_ap_hook_g3_wm1695.bin` is 7665 B
  default and 8628 B with `ODJI_M7_DCACHE=1` (the wm1695 AP plaintext ends at
  0x4baf4, so the wa030 8 KiB rodata limit does not apply; new-variant hooks
  are 7141/7137/7141 B default and 8120/8116/8120 B with D-cache). Host
  `test_search_hold.c` covers `TARGET_G3_WM1695` in the build target loop.
- **Live status (2026-12-23): live-verified on G3 build 38460 SD OS.** Evidence:
  `/home/lenny/.opendji-safe/g3-1600-live/wm1695-live-20261223b/` (volatile
  bringup + stock restore; N3 never targeted):
  - `bringup --variant wm1695` loaded the 7665 B hook; ping/tune/scan OK
    (`scan 0a3b` `rms2=8.52`).
  - `hold status` stock `active=0 branch=0xf1ba clamp=0xd10d2805`;
    `hold on` -> `active=1 status=0 branch=0xe068 clamp=0xbf00e00e`; held
    `scan 0a3b` `rms2=1623.04`; `hold status` stayed `active=1`; `hold off`
    restored stock; `scan` returned to `rms2=158.20`.
  - `gain 44 slowdc` -> `status=0 tbl0_a=0x2c2c2c2c tbl0_b=0x2c2c2c2c`;
    `gain 20 slowdc` -> `status=0` `0x14141414`; `gain stock` -> `status=0`
    `0x2d2d2d2d`. Pulled gain table showed all 5 records × 3 words changed
    and restored. DC stock read `0x01000100` × 12 + `0x01000101` × 4 (records
    4–7 active); `gain 44 slowdc` wrote `0x00000100` to all 16; `gain stock`
    restored the DC dump byte-for-byte (0 differing bytes).
  - `restore` -> `status=0 scan_bw=0x00040402`; second restore/ping OK; no
    `s2_sdr_daemon` running.
