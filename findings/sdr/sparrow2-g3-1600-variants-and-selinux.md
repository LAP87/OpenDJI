# Sparrow2 G3 `01.00.16.00` (`38460`) Variants, `wm1695` Target & SELinux Path Matrix

**Status:** ✅ live-verified on hardware (`e3t_zv902`, build `38460`, volatile RAM only — zero flash writes)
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

- `dw 0x894 8` -> `0x00000894: 0004b95c 0000a625` (`omc_slot = 0x898`, `STOCK_OMC_INIT = 0x0000a625`)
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
