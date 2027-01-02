# G2 (ZV900) read-only baseline for WA020 / Neo 2 (W4 partial)

**Date:** 2027-01-02  
**Collection window:** 2027-01-02 19:55–19:58 UTC (host clock); device clock reported 20:56–20:59 GMT (≈ +1 h vs host UTC).  
**Device:** Goggles 2 `e3t_zv900`, ADB serial `987654321ABCDEF` (the Alioth phone `adb-2e8bb420-…` was ignored).  
**Status:** ✅ **LIVE, strictly read-only baseline.** No files were written, created, deleted, pulled onto, or remounted on the device. No `setprop`, `reboot`, pairing trigger, radio command, flash, eMMC/bootloader/partition access, or reboot was performed. Only `getprop`, `id`, `getenforce`, `uname`, `uptime`, `date`, `ls`, `sha256sum`, `md5sum`, `cat`, `od`, `ps`, `mount`, `df`, `getprop`, `logcat -d`, `dmesg`, `grep`/`head`/`tail` on read paths, `unrd -g` (get-only), and `adb exec-out cat` to host temp files were used. Host-side raw outputs stayed under `/tmp/opencode/wa020-baseline-raw/`; no vendor binaries are committed.

**Key conclusions (LIVE unless marked STATIC):**

1. Device is a **userdebug/test-keys `e3t_zv900` build `39158`** (`ro.dji.build.version=10.00.81.98` / formal `01.15.0000`), running **root ADB** (`uid=0(root)`, `context=u:r:su:s0`) with **SELinux runtime `Permissive`** (kernel cmdline/`ro.boot.selinux` still says `enforcing`), active **slot 1**.
2. `/system/etc/dji.json` is byte-identical to the offline `01.15.0000` slot-2 extraction (`SHA-256 ef9344d6…`). Its nested `sdrs_agent_service.configuration.multi_type_compatibility.multi_type_list.support_type` has **14 entries** and **no `wa020` / Neo 2 entry**; no `pigeon_wa020` or `nvram_wa020` exists.
3. Runtime selection is **`za530_lite`**: `/cali/sdr/pigeon_current_type` = `za530_lite`, `/data/us_uav.db` `uav_current_product_type = 113` (`0x71`), AP logs `get_curr_multi_type=0x71`. `/vendor/modem_firmware/pigeon/cp.img` is copied from **`pigeon_za530/cp.img`** (`d5aea357…`) and `/vendor/modem_firmware/pigeon/rta7_nvram_r2.bin` from **`pigeon_za530_lite`** (`0933de82…`).
4. Current logs show no Neo 2/WA020 identity. Recent AP logs poll pairing status (`cp_state=7,pairing_state=6`) and report `device detect timeout, set to abnormal` at role-mode push; no `wa020`, `neo2`, `0x9e` or `drone_name` entries appear in `logcat -d` or AP60–AP68.
5. Removable SD card is present and mounted (external `mmcblk1p3` exFAT at `/mnt/media_rw/sdcard0`, 55.5 GB; `mmcblk1p2` ext4 read-only at `/sbin`); internal media at `/mnt/media_rw/emulated`.
6. **Caveat:** the unit is a bench/userdebug device with Tinkerglass (`v0.5.0-dev-ba173cd1-d32e7e6c`), ODJI SD boot artifacts, `/data/enable_uvc`, prior bench files in `/data/local/tmp`, and a `/cali/sdr/nvram_wa520` directory from earlier activity. It is not a pristine retail state.

---

## 1. Identity, root, SELinux, slots and storage (LIVE)

### 1.1 Identity and properties

| Property / query | Value |
|---|---|
| `id` | `uid=0(root) gid=0(root) groups=0(root),… context=u:r:su:s0` |
| `getenforce` | `Permissive` |
| `ro.boot.selinux` / cmdline `androidboot.selinux` | `enforcing` |
| `ro.boot.veritymode` / cmdline `androidboot.veritymode` | `enforcing` |
| `ro.boot.secure_debug` / cmdline | `0` |
| `ro.product.device` / `.name` | `e3t_zv900` |
| `ro.product.brand` / `.manufacturer` | `e3t` / `DJI` |
| `ro.product.model` | `Android NATIVE on E3T zv900` |
| `ro.build.display.id` | `e3t_zv900-userdebug 9 PD1A.180720.031 39158 test-keys` |
| `ro.build.fingerprint` | `e3t/e3t_zv900/e3t_zv900:9/PD1A.180720.031/39158:userdebug/test-keys` |
| `ro.build.version.incremental` / `.release` / `.sdk` | `39158` / `9` / `28` |
| `ro.build.type` / `ro.build.tags` | `userdebug` / `test-keys` |
| `ro.build.date` | `Mon Nov  2 20:15:39 CST 2026` |
| `ro.dji.build.version` | `10.00.81.98` (formal `01.15.0000`) |
| `ro.boot.slot_suffix` | `1` |
| `ro.boot.init_rc` | *(empty)* |
| `ro.boot.verifiedbootstate` / `ro.boot.flash.locked` | *(empty)* |
| `ro.secure` / `ro.debuggable` | `1` / `1` |
| `persist.sys.usb.config` | `adb` |
| `sys.usb.config` / `sys.usb.state` | `uvc,bulk,adb` |
| `uname -a` | `Linux localhost 4.9.130-rt125-gcc9451ce #1 SMP PREEMPT RT Mon Nov 2 20:39:13 CST 2026 aarch64` |
| `uptime` | about 8 h 32 min at first query |
| `/proc/cmdline` notable fields | `mp_state=production`, `androidboot.hardware=e3t`, `androidboot.selinux=enforcing`, `androidboot.veritymode=enforcing`, `androidboot.verity=1`, `androidboot.secure_debug=0`, `androidboot.slot_suffix=1`, `androidboot.hw_version=03.05.01.00` (identity/SN/wifi fields omitted here) |

**Root / mod caveats:**
- `/system/xbin/su` exists (`-rwsr-x--- root:shell`, 68,400 B); `/system/bin/su` does not.
- `/data/enable_uvc` exists (0 B, mtime 2026-12-24 02:16), the persistent USB/ADB marker used by the bench root path.
- Tinkerglass is installed and running: `/data/tinkerglass/current -> v0.5.0-dev-ba173cd1-d32e7e6c`; processes `tgd`, `dji_glasses`, `tinkerglass_hub` present; `/data/tinkerglass/log/tinkerglass.log` last written 2027-01-02 16:58.
- `/data/dji/g2sd_autoboot.log` records `manifest ok device=e3t_zv900 build=39158 portable=.g2-boot/19109`, `stock: disabled by card settings marker` at 2027-01-02 12:24:21. `/data/dji/g2_boot_silence.log` records `start_dji_system` context.
- `/data/local/tmp` contains many prior bench artifacts/scripts/binaries (not modified). `/cali/sdr/nvram_wa520/rta7_nvram_r2.bin` exists with mtime 2027-01-02 12:32 (prior state; no `nvram_wa020`).
- `ro.boot.selinux=enforcing` but runtime `Permissive`; `getprop` still has `dji_sdrs_agent_service=1`, `dji.sdrs_agent_service=1`, `dji.g2sd.boot=1`.

### 1.2 Slots and env (read-only `unrd -g`)

`ro.boot.slot_suffix=1` and `/proc/cmdline` `androidboot.slot_suffix=1`. `/sbin/unrd` is present. Get-only queries returned:

| Key | Value |
|---|---|
| `boot.mode` | `none` |
| `force_ota` | `no` |
| `crash_counter` | `0` |
| `bootrom_change_num` | `0` |
| `firmware.antirollback` | *(key absent / `unrd_get_length failed`)* |
| `slot_switched` | *(key absent)* |
| `slot_1.status_active` / `bootable` / `successful` | `1` / `1` / `1` |
| `slot_2.status_active` / `bootable` / `successful` | `0` / `1` / `1` |
| `startup_counter` | *(key absent)* |

Partition links are A/B (`normal`/`normal_2`, `system`/`system_2`, `vendor`/`vendor_2`, `scp`/`scp_2`, `tos`/`tos_2`, `cali`/`cali_raw1`/`cali_raw2`, `env`, `factory`, `factory_raw`, `media`, `cache`, `blackbox`, `upgrade`, `userdata`; GPT `mmcblk0p1`–`p24`; boot0/boot1 4 MiB each; RPMB 512 KiB).

### 1.3 Mounted storage / SD card

| Mount | Device | FS / options | Size / use |
|---|---|---|---|
| `/system` | `/dev/block/dm-0` | ext4 `ro` | 487,460 KB, 45% used |
| `/vendor` | `/dev/block/mmcblk0p15` | ext4 `ro` | 141,024 KB, 81% used |
| `/data` | `/dev/block/mmcblk0p22` | ext4 `rw` | 499,656 KB, 92% used |
| `/cali` | `/dev/block/mmcblk0p5` | ext4 `rw` | 11,760 KB, 6% used |
| `/blackbox` | `/dev/block/mmcblk0p21` | ext4 `rw` | 4,062,912 KB, 58% used |
| `/cache` | `/dev/block/mmcblk0p20` | ext4 `rw` | 237,536 KB |
| `/factory_data` | `/dev/block/mmcblk0p4` | ext4 `rw` | 11,760 KB |
| `/sbin` | `/dev/block/mmcblk1p2` | ext4 `ro` | 6,114,912 KB, 5% used |
| `/mnt/media_rw/sdcard0` | `/dev/block/vold/sdcard0` | exFAT `rw` | 55,482,624 KB, 1% used (≈55.5 GB) |
| `/mnt/media_rw/emulated` | `/dev/block/mmcblk0p24` | exFAT `rw` | 294,656 KB, 25% used |

- External SD card `mmcblk1` present: 62,367,744 KB total with `p1` 64 MiB, `p2` 6 GiB ext4 (mounted read-only on `/sbin`), `p3` ≈55.5 GB exFAT (mounted `sdcard0` via vold), `p4` 512 MiB. `sdcard0` top-level contains `DCIM`, `MISC`, `System Volume Information`.
- `/mnt/media_rw/emulated` contains `rec0`…`rec9` (camera recordings from 2026-07-24).
- `/sdcard` → `/storage/self/primary`; `/storage/self` itself is not visible in the adb shell namespace (only `/storage` empty and the symlink), and `sm` is not installed.

### 1.4 Host binary hashes (for baseline/rollback reference)

| Path | Size (B) | SHA-256 |
|---|---:|---|
| `/system/bin/dji_sdrs_agent` | 342,024 | `a06f8cd7fcb91199f87c8da7bf0c978b0e292d2689b7f93b492bc0449e96ac28` |
| `/system/bin/dji_glasses` | 271,160 | `caef81b2656708dbf7f801e81934cbc5954af8e7cebf35eec9fdf35ff1f22db4` |
| `/system/bin/dji_sys` | 898,832 | `7f19ffa9589f4a498bba80da567296743e9f48e39e8eecbd01eacc6c6715f6db` |
| `/system/bin/dji_wlm` | 628,128 | `e94daa704cf0eae2e2d1f5cdd7021267a92edf2e006223bd2b6587a38ee1a8ef` |
| `/system/lib64/libwlm.so` | 334,144 | `8ab86a9c4e8e1faa84fb16f05e807c109655dc8f34d4211591f5e5e9838aafc9` |

`dji_hdvt_gnd` is **not** present in `/system/bin`, `/system/xbin` or `/vendor/bin` on the AP; it belongs to the Pigeon die rootfs (per `pigeon-zv900-architecture.md`). Relevant Pigeon helper scripts present on AP: `get_upload_pigeon_0.sh`, `burn_otp_pigeon_0.sh`, `switch_to_pigeon_mipi.sh`, `test_pigeon_reset.sh` (not executed).

---

## 2. `/system/etc/dji.json` — WA020/Neo 2 selection fields (LIVE + STATIC)

- `/system/etc/dji.json`: 183,969 B, mode `0644`, SHA-256 `ef9344d69b425727ef95817f23b784e8b5ee7e6000189dabd4cea446c1391c31`, MD5 `6732fd211b2476b661be22dde8e963dd`.
- Byte-identical SHA-256 to offline `/home/lenny/.opendji-safe/zv900/plaintext/01.15.0000/extracted/slot2/system/etc/dji.json` (device runs slot 1; this file matches slot-2 extraction).
- `/vendor/etc/dji.json` does not exist.
- Raw text search: `wa020` 0 hits, `WA020` 0 hits, `neo2` 0 hits, `neo 2` 0 hits, `Neo 2` 0 hits. There is no top-level `support_type`; the only `support_type` is the nested list below.

`sdrs_agent_service.configuration.multi_type_compatibility`:

```json
{
  "status": 1,
  "switch_ap_mask": 0,
  "firmware_path": {
    "multi_default": "/vendor/modem_firmware/pigeon/",
    "nvram_default": "/cali/sdr/nvram/",
    "multi_firware": "/vendor/modem_firmware/",
    "nvram_firmware": "/cali/sdr/"
  },
  "multi_type_list": {
    "multi_type_default": "wm169",
    "support_type": [ /* 14 entries, table below */ ]
  }
}
```

| # | `drone_name` | `drone_type` | `sdr_id` | `firmware_fold` | `nvram_fold` | Extra |
|---|---|---:|---:|---|---|---|
| 1 | `wm170` | 61 | 4608 | `pigeon_wm170` | `nvram_wm170` | |
| 2 | `wm260` | 68 | 7680 | `pigeon_wm260` | `nvram_wm260` | |
| 3 | `wm162` | 73 | 11776 | `pigeon_wm162` | `nvram_wm162` | |
| 4 | `wm169` | 75 | 10240 | `pigeon_wm169` | `nvram_wm169` | default type |
| 5 | `wm169_unit` | 80 | 10280 | `pigeon_wm169_unit` | `nvram_wm169_unit` | |
| 6 | `wm150_unit` | 253 | 1 | `pigeon_wm150_unit` | `nvram_wm150_unit` | |
| 7 | `universal` | 254 | 65278 | `pigeon_universal` | `nvram_universal` | |
| 8 | `wm2605` | 86 | 17920 | `pigeon_wm2605` | `nvram_wm2605` | |
| 9 | `wm261` | 84 | 16384 | `pigeon_wm261` | `nvram_wm261` | |
| 10 | `wa233` | 90 | 32769 | `pigeon_wa233` | `nvram_wa233` | |
| 11 | `wa140` | 93 | 34305 | `pigeon_wa140` | `nvram_wa140` | |
| 12 | `wa520` | 94 | 34817 | `pigeon_wa520` | `nvram_wa520` | |
| 13 | `za530_pro` | 114 | 48129 | `pigeon_za530` | `nvram_za530` | |
| 14 | `za530_lite` | 113 | 48641 | `pigeon_za530` | `nvram_za530_lite` | `firmware_nvram: pigeon_za530_lite` |

**No `wa020` entry** (expected `drone_type` 124 / `sdr_id` 158 / `pigeon_wa020` / `nvram_wa020` from G3/N3, per workplan) exists anywhere in the file.

`sdrs_agent_service.configuration.nvram_files` (default pigeon paths):

- `cp_nvram`: vendor `/vendor/modem_firmware/pigeon/rta7_nvram_r2.bin`, original `/cali/sdr/nvram/rta7_nvram_r2.bin`, backup `/cali/sdr/nvram/rta7_nvram_r2_bak.bin`
- `rf_nvram`: vendor `/vendor/modem_firmware/pigeon/rf_nvram.bin`, original `/cali/sdr/nvram/rf_nvram.bin`, backup `/cali/sdr/nvram/rf_nvram_bak.bin`
- `amt`: vendor `/vendor/modem_firmware/pigeon/amt.bin`, original `/cali/sdr/nvram/amt.bin`, backup `/cali/sdr/nvram/amt_bak.bin`

`sdrs_agent_service.configuration.bootctrl` fastboot target images: `modem-pub_key` → `/vendor/modem_firmware/pigeon/bootarea.img`; `modem-share_info` → `/vendor/modem_firmware/pigeon/info.img`; `modem-rta7_nvram` → `/cali/sdr/nvram/rta7_nvram_r2.bin`; `modem-rf_nvram` → `/cali/sdr/nvram/rf_nvram.bin`; `modem-amt` → `/cali/sdr/nvram/amt.bin`; `modem-package` → `/vendor/modem_firmware/pigeon/cp.img`; `modem-normal` → `/vendor/modem_firmware/pigeon/normal.img` (each timeout 2000 ms). The default `pigeon/` directory is therefore used for the selected `za530_lite` (which points `firmware_fold` to `pigeon_za530`, `firmware_nvram` to `pigeon_za530_lite`).

---

## 3. `/vendor/modem_firmware/pigeon*` and `/cali/sdr/nvram*` inventory (LIVE)

`/vendor/modem_firmware/` has **15 directories** and **no `pigeon_wa020`**. Files are root-owned mode `0644` (runtime-populated `pigeon/cp.img` and `pigeon/rta7_nvram_r2.bin` are mode `0600`). Timestamps shown as device clock; most package files show epoch `1970-01-01 01:00`.

### 3.1 All `pigeon*` directories — `cp.img` / `cp_info.txt` / `rta7_nvram_r2.bin`

| Directory | `cp.img` (B / SHA-256) | `cp_info.txt` (B / SHA-256) | `rta7_nvram_r2.bin` (B / SHA-256) |
|---|---|---|---|
| `pigeon` (default/runtime) | 6,318,496 / `d5aea357e352af87da298e0863c7c4fdcde3c54eec59e448ec42a4fc927de77b` | *(absent)* | 2,096 / `0933de823222f771ee12fd2a6219f09962381ea7066fb9eaf145f9ef708162ec` |
| `pigeon_universal` | 6,000,224 / `e0b6051388fbdb13983bc1a00b7b56198112d857390bf9428a86e0878ce9098b` | 136 / `8061457357fb8ada79615debee4398b2af95c9441ce358f8eec5858c3987f668` | 2,096 / `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` |
| `pigeon_wa140` | 6,226,464 / `5fb5bf53f3c6833c792e6f9b2bfa23caab1242cdbc00cce0107be798336f8a75` | 137 / `c1a16c592862aefa934bbcb119172077968eeb963b71d8ae6fe88fe2aec96149` | 2,096 / `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` |
| `pigeon_wa233` | 6,218,624 / `51826f29cf572218feaf5d0570bb344d5eb3192710f3676d4fd22e23ef7b7d11` | 137 / `cea68feee5fc24fb6ac7ef8f821b7db64d046a0ed279ffa1041b8cb248441982` | 2,096 / `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` |
| `pigeon_wa520` | 6,316,736 / `46ce46afde167c3c37fad08d29c3a06f7413004c89edc14805424c17b472b7b0` | 137 / `bc62c8169c232615b6e564c4cd232170a7a158d081a850aafac96bd4a4b96981` | 2,096 / `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` |
| `pigeon_wm150_unit` | 6,087,264 / `d6a8016591db59585a0b82e7ea23ca29009c7e7a1053b03d360cd57d7c0990cd` | 137 / `a980a0c75a7ddc745004c3a5212a3682f2ae4f3d48c384730346debc08d10a6c` | 2,096 / `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` |
| `pigeon_wm162` | 5,966,400 / `abe594c2b09e234aef71816981304c152a46d5d9ff62fa61009c5863a81bbf31` | 137 / `f8408eda387a0abacf91d42794f404865f3e7d2e7e792f9eff84938bbc5b62ca` | 2,096 / `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` |
| `pigeon_wm169` | 6,015,040 / `510368dc636c13978cb1ec1abe783b3b7f77a13c9eb91efbb2d9fd0ce52d9a3a` | 137 / `1ee35a66f8805ec286e14257d703ec4e95785a0129c03116473976be7cdfe83c` | 2,096 / `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` |
| `pigeon_wm169_unit` | 6,105,184 / `ddd96ef7305c23049a54b2c5b18de554ca425904118187511e07c64c274e03c9` | 147 / `9e09e9481e476d141d61b187536d40e877072c1a9ee53a2e847c966d1aef222d` | 2,096 / `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` |
| `pigeon_wm170` | 6,015,104 / `d95d54f46fc31fe41193f73187b11c45f1812719f394006356e01533550d3788` | 137 / `2c1bad3ff811a4a5f1fe1eb1ff0ba995e52d873606179ad1ccff7a7fd9ec4425` | 2,096 / `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` |
| `pigeon_wm260` | 5,966,400 / `bbd22f40ea78c5a88fc6d9a3bd323fced4928612ab121aa5e55cb828ff72cd3b` | 137 / `44ee80349df455bf597e66178874e7d6e3268dfe33b467b3bcfd5a7fc357f0d3` | 2,096 / `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` |
| `pigeon_wm2605` | 5,966,400 / `7f3ddd53193a859eb010e23eed98a3ffed64a908a416b766a08cfb7677509646` | 139 / `85ab9e19e4c92a5d3c6218e722b16c555ac34b79e1158bee293585b7ae2567c3` | 2,096 / `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` |
| `pigeon_wm261` | 5,966,400 / `2a191b52e9f863e5ce93adf69e39f07b564508bc89bbff86ef3a0202d91ffdf6` | 137 / `3b5d9579ecb0bf8aba8ca4639a52da1d5fc3c1c9d82613559aaf79dcba43124f` | 2,096 / `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` |
| `pigeon_za530` | 6,318,496 / `d5aea357e352af87da298e0863c7c4fdcde3c54eec59e448ec42a4fc927de77b` | 137 / `31145d8ed14c217687e36e4d98ebdeeb2218c26bfb27fce6808504f29f6e0a65` | 2,096 / `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` |
| `pigeon_za530_lite` | *(absent)* | 137 / `e90fa94685164d2eca91d4b425560965e756d886e35673971fdc168d0816035e` | 2,096 / `0933de823222f771ee12fd2a6219f09962381ea7066fb9eaf145f9ef708162ec` |

`cp_info.txt` release targets (all contain `ftp://10.97.68.53/pigeon/release_candidate/zv900/<path>`): `pigeon_universal` → `glass_for_wm169` (2022-07-25 22:49:15); `wa140` → `glass_for_wa140` (2023-11-30 16:56:08); `wa233` → `glass_for_wa233` (2023-11-30 21:43:26); `wa520` → `glass_for_wa520` (2024-05-06 14:53:54); `wm150_unit` → `glass_for_wm150` (2022-11-23 21:44:50); `wm162` → `glass_for_wm162` (2023-04-10 19:24:24); `wm169` → `glass_for_wm169` (2023-03-06 11:44:07); `wm169_unit` → `glass_for_wm169_unit` (2024-08-19 12:27:29); `wm170` → `glass_for_wm170` (2023-05-15 17:02:43); `wm260` → `glass_for_wm260` (2023-04-10 18:58:35); `wm2605` → `glass_for_wm2605` (2023-04-10 19:07:11); `wm261` → `glass_for_wm261` (2023-04-10 19:15:47); `za530` → `glass_for_za530` (2025-02-12 19:55:21); `za530_lite` → `glass_for_wa520` (2023-01-06 22:21:07). **No `pigeon_wa020`/`glass_for_wa020` entry.**

### 3.2 Default `/vendor/modem_firmware/pigeon/` files (complete)

| File | Size (B) | SHA-256 | Notes |
|---|---:|---|---|
| `amt.bin` | 131,120 | `ea36ce5d40d1de6a824e221bdb81cbf620ce666e60109da60de503b4c5300019` | matches offline 01.15 slot-2 |
| `bootarea.img` | 188,416 | `fd40bf1184e5a8e916307600bbfd15e9aa399662ea5230919cf05d6398ae8acf` | matches offline |
| `cp.img` | 6,318,496 | `d5aea357e352af87da298e0863c7c4fdcde3c54eec59e448ec42a4fc927de77b` | mode 0600, mtime 2027-01-02 20:51; byte-identical to `pigeon_za530/cp.img`; **absent in offline package** (runtime copy) |
| `info.img` | 544 | `e2d0828af9a6cfc8d7d9306497be825a4444e4700dc8ed14d23ade8f31383fb7` | matches offline |
| `normal.img` | 25,369,888 | `dd8ca0449f0a87cffb3216cfaaba4b6c206a9bf21bdbb3690e5c64deb2dcd2d9` | matches offline |
| `rf_nvram.bin` | 114,736 | `882bead19403aaac6481f6e8ee17f835d2f2efd72b3e617348dd16724baab8c5` | matches offline |
| `rta7_nvram_r2.bin` | 2,096 | `0933de823222f771ee12fd2a6219f09962381ea7066fb9eaf145f9ef708162ec` | mode 0600, mtime 2027-01-02 20:51; byte-identical to `pigeon_za530_lite/rta7_nvram_r2.bin`; **absent in offline package** (runtime copy) |

Offline `/home/lenny/.opendji-safe/zv900/plaintext/01.15.0000/extracted/slot2/vendor/modem_firmware/pigeon/` contains only `amt.bin`, `bootarea.img`, `info.img`, `normal.img`, `rf_nvram.bin`; its SHA-256 values match the device exactly. This confirms `cp.img` and `rta7_nvram_r2.bin` in the default `pigeon/` directory are populated at radio setup from the selected variant (`pigeon_za530` CP + `pigeon_za530_lite` NVRAM).

### 3.3 `/cali/sdr/` NVRAM and state

- `/cali/sdr/pigeon_current_type` = **`za530_lite`** (10 B, `7a 61 35 33 30 5f 6c 69 74 65`, no newline; mtime 2027-01-02 20:51).
- `/cali/sdr/` directories: `nvram`, `nvram_wa520`, `nvram_wm150_unit`, `nvram_wm169`, `nvram_wm169_unit`, `nvram_wm260`, `nvram_za530_lite`. **No `nvram_wa020`, no `nvram_za530`.** `nvram_wa520` was created 2027-01-02 12:31 (prior session state).

| Path | Size (B) | SHA-256 | Notes |
|---|---:|---|---|
| `/cali/sdr/nvram/rta7_nvram_r2.bin` | 2,096 | `c920d96135a0ed52fb791c475f7e4098e801a44e68b5c68cca863c0d494038cf` | mtime 2027-01-02 20:54; equals `nvram_za530_lite` current file |
| `/cali/sdr/nvram/rta7_nvram_r2_bak.bin` | 2,096 | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` | equals `pigeon_za530` vendor NVRAM |
| `/cali/sdr/nvram/rf_nvram.bin` | 114,736 | `5731691ef7184ec1dd4e6889c35076c74ec22c38517787e9d04dae2074ec852d` | device-calibrated; differs from vendor `rf_nvram.bin` |
| `/cali/sdr/nvram/rf_nvram_bak.bin` | 114,736 | `93d1454aaee48e0bd0c5c257fff1690b3ccbf72b0531443bacc878abdb46cbe3` | |
| `/cali/sdr/nvram/amt.bin` | 131,120 | `558958d8508f8643760ec8b8b4ccf33dbd4acd66029d59497761dc281d038595` | differs from vendor `amt.bin` |
| `/cali/sdr/nvram/amt_bak.bin` | 131,120 | `ea36ce5d40d1de6a824e221bdb81cbf620ce666e60109da60de503b4c5300019` | equals `pigeon/amt.bin` |
| `/cali/sdr/nvram_za530_lite/rta7_nvram_r2.bin` | 2,096 | `c920d96135a0ed52fb791c475f7e4098e801a44e68b5c68cca863c0d494038cf` | equals active `nvram/rta7_nvram_r2.bin` |
| `/cali/sdr/nvram_wa520/rta7_nvram_r2.bin` | 2,096 | `bc00004bc5016d2228e4aa18f501bbae774ca093f7f758aed9551f7c6cd74ad5` | pre-existing dir (mtime 2027-01-02 12:32) |
| `/cali/sdr/nvram_wm150_unit/rta7_nvram_r2.bin` | 2,096 | `0b928a9139a4ae7e1e7589eb3f5329faceb5fe5b43530f1210ccb028c2e17e9f` | |
| `/cali/sdr/nvram_wm169/rta7_nvram_r2.bin` | 2,096 | `64dce721483a65eef92adf51e454f70bef9809c001b6b29e3f4885b13a86d5c8` | |
| `/cali/sdr/nvram_wm169_unit/rta7_nvram_r2.bin` | 2,096 | `878d14f626bed457bb88f7a87a70205b922f9478f55d9ee6b0429215cf1b5562` | |
| `/cali/sdr/nvram_wm260/rta7_nvram_r2.bin` | 2,096 | `6931543be27b472e47b0fc08affb28b1b39d15aba098999490295c20e59c852d` | |

---

## 4. Current USB/Pigeon state and passive logs (LIVE)

### 4.1 Pigeon USB / boot state

- USB sysfs: `/sys/bus/usb/devices/2-1` → `idVendor=2ca3`, `idProduct=5002`, `product=pigeon`, `speed=5000`. The Pigeon die is up.
- `dmesg` (10,145 lines / 1,166,986 B captured) shows repeated `sa_bootctrl` radio initialisation in the current boot. Latest sequence at kernel uptime ~30628–30635 s:
  - `Capture USB device uevent, pid: 0040`, `brload bootarea image success`, `Capture USB device uevent, pid: d00d`
  - fastboot flash sequence: `modem-pub_key /vendor/modem_firmware/pigeon/bootarea.img`, `modem-share_info /vendor/modem_firmware/pigeon/info.img`, `modem-rta7_nvram /cali/sdr/nvram/rta7_nvram_r2.bin`, `modem-rf_nvram /cali/sdr/nvram/rf_nvram.bin`, `modem-amt /cali/sdr/nvram/amt.bin`, `modem-package /vendor/modem_firmware/pigeon/cp.img`, `modem-normal /vendor/modem_firmware/pigeon/normal.img` — all reported `success`, then `reopen device monitor`
  - new `usb 2-1: New SuperSpeed USB device … idVendor=2ca3, idProduct=5002`, `Product: pigeon`, `SerialNumber: pigeon`
- Earlier radio re-init sequences in the same boot appear at uptime ~29524/30141/30236–30249/30417–30434/30628–30635. `dji_sdrs_agent` logs `release P1/S1 reset pin` and `heartbeat monitor parse configuration fail: -1015`; `sdr ready to peer` appears after init. **These re-inits were observed in existing logs; this session issued no radio/reset/reboot commands.** The last re-init preceded the first baseline adb command by roughly a minute, and SD/AP log files kept being written while reading.
- No `wa020` / `neo2` string appears in the captured `dmesg`.

### 4.2 Neo 2 / pairing baseline in current logs

- **Android `logcat -d`**: 6,818 lines / 748,118 B captured. Keyword counts: `wa020=0`, `neo2=0`, `pigeon=0`, `sdrs=0`, `multi_type=0`, `support_type=0`, `drone_type=0`, `sdr_id=0`, `za530=0`, `sa_bootctrl=0`, `firmware_nvram=0`; the 3 `pair` hits are false matches in `vold` `Repair Policy` lines. `dji_sdrs_agent`/Pigeon messages do not go to the Android log buffer.
- **`/blackbox/sdrs_log/ap_log/AP67.log` and `AP68.log`** (current files; `latest` = `68 / 99`): no `wa020`, `neo2`, `0x9e` or `drone_name` matches. They do show:
  - `get_curr_multi_type() line 170: sdr_role_mode: get_curr_multi_type=0x71`
  - `hg_hdvt_sdr_role_mode_push() line 337: sdr_role_mode: curr_multi_type = 0x71`
  - `AP send to CP drone_type:1 result:0`, `CP report drone_type result:1`
  - recurring `hg_event_rc_pairing() line 1451: sdr_debug: ask pairing status cp_state=7,pairing_state=6`
  - `hg_hdvt_sdr_role_mode_push() line 318: [UPGRADE][FAIL]:sdr_role_mode: device detect timeout, set to abnormal` (at 20:57:56 device clock)
  - `not support dmi local cmd 0x89 / 0xcd / 0xe2 / 0xb2 / 0xbd`, `sdr_code_rate: 0.000000Mpbs`, `sdr vt signal strength level 0 report , result 0`.
  - Search over `AP60.log`–`AP68.log` for `wa020|neo ?2|neo2|0x9e|drone_name` returned no hits. `AP66.log` repeats `get_curr_multi_type=0x71` / `curr_multi_type = 0x71`.
- **Other SDR log dirs**: `ap_log/latest` = `68 / 99`, `dsp0_log/latest` = `72 / 99`, `dsp1_log/latest` = `4 / 99`, `rta7_log/latest` = `71 / 99` (active `dji_CPARM_71.log` updated 2027-01-02 21:00 device clock; tail keyword search for `multiple|support|drone|sdr_id|pair|bind|wa020|neo|za530|role|type` returned no hits), `dji_sdrs_agent/latest` = `47`, `serial_log/latest` = `58 / 99` (active `UART57.log`/`UART58.log`, 39–48 KB, updated 2027-01-02 20:49–20:55). UART57/58 are Pigeon-side kernel/serial logs showing `dji_hdvt_gnd` initialising `ttyS1`/`ttyS2` and normal radio boot; keyword search found no `wa020`/`neo2`/`0x9e`/drone identity entries. Log directories are hundreds of MB; only recent/small files and keyword searches were read, not hashed wholesale.
- **`/data/us_uav.db`** (16,384 B, SHA-256 `ff854cd6a907e84efe6c7c6a83ad682fd6804786911cfe4295086b7b5c3beee3`, mtime 2027-01-02 13:21): SQLite `user_settings_kv` has `uav_current_product_type = 113` (`0x71` = `za530_lite`).
- **`/data/us.db`** (16,384 B, SHA-256 `148eb5d812f17ed98a38e2d829aa7400caf0408d0c7847b1a4e2b4941bc3f569`, mtime 2027-01-02 20:54): SQLite `user_settings_kv` holds language/guidance/RC/OSD settings (`rc_mode=2`, `geo_country_code=28`, `external_fc_type=1`, etc.); no WA020/Neo 2 entries.
- **`/data/ms_setting.json`**: `current_work_mode=1`, `lv_current_device_type=7`, `current_stream_source_type=1`; no drone type identity.

**Baseline interpretation (LIVE + STATIC):** the G2 currently has no Neo 2/`wa020` visibility path: `dji.json` has no `wa020` support entry, there is no `pigeon_wa020` firmware directory and no `nvram_wa020`, and runtime selection is consistently `za530_lite` (`0x71`/113). Existing logs only show the current `za530_lite` session polling pairing status and hitting a device-detect timeout; no WA020 identity or pairing attempt is present in the captured logs. Whether a powered Neo 2 was physically nearby is not known from a passive read-only baseline; no pairing/radio action was triggered by this session.

---

## 5. Recovery / restore prerequisites and backup list (no device writes)

### 5.1 Official recovery path (per workplan + `zv900-firmware-matrix.md`)

- **Documented G2 recovery:** official **DJI Assistant 2 (Consumer Drones Series) V2.1.42** in the `win-assistant` Windows VM, flashing a verified cached/public G2 package. The bench unit previously recovered this way from slot-1 `10.00.79.45` to `01.12.0000`/`10.00.81.84` after slot-2 `crash_counter=3`; USB mode `2ca3:0020` was reached by removing `/data/enable_uvc`. That Assistant path is the only approved recovery approach here; **no raw flash, raw partition write, bootloader/eMMC write, or manual slot/env write is allowed**.
- **Matching current package:** formal `01.15.0000` / `10.00.81.98` public package is locally available and SHA-256 verified in the matrix: package size 232,560,640 B, SHA-256 `BDA9720FC46210D1925986ACC6609E882636F8794E121B53ADB4EACA33D51ED5`; all 15 public packages have package-level `antirollback=0`/`enforce=0`, but device-level RPMB is the gate and a downgrade is **not proven allowed**. Recovery should use the current `01.15.0000` package first unless a downgrade is explicitly validated.
- **Current slot health (read-only):** slot 1 active/bootable/successful `1/1/1`, slot 2 inactive `0/1/1`, `boot.mode=none`, `force_ota=no`, `crash_counter=0`, `bootrom_change_num=0`, no `slot_switched`/`firmware.antirollback`. This is a healthy A/B state, but does not replace a verified Assistant 2 recovery rehearsal before any mutation.
- **Pre-mutation prerequisites (G3):** take host-side hash/backup of the files below (read-only), confirm Assistant 2 recovery availability, and keep `/data/enable_uvc` + `su` + Tinkerglass/ODJI state restoration in mind. No device backup or partition dump was written by this session.

### 5.2 Files W3/W5 would change and current baseline hashes

| Target (would change / be added) | Current state / SHA-256 | Restore note |
|---|---|---|
| `/system/etc/dji.json` | 183,969 B, `ef9344d69b425727ef95817f23b784e8b5ee7e6000189dabd4cea446c1391c31` (MD5 `6732fd211b2476b661be22dde8e963dd`) | Stock copy is identical to offline `01.15` slot-2 extraction; prefer overlay/LD_PRELOAD hook over writing `/system`; `/system` is read-only dm-0 |
| `/vendor/modem_firmware/pigeon/cp.img` | 6,318,496 B, `d5aea357e352af87da298e0863c7c4fdcde3c54eec59e448ec42a4fc927de77b` (runtime copy of `pigeon_za530/cp.img`) | `/vendor` (mmcblk0p15) is read-only; runtime-populated; restore by stock variant selection/Assistant reflash |
| `/vendor/modem_firmware/pigeon/rta7_nvram_r2.bin` | 2,096 B, `0933de823222f771ee12fd2a6219f09962381ea7066fb9eaf145f9ef708162ec` (runtime copy of `pigeon_za530_lite`) | same |
| `/vendor/modem_firmware/pigeon/{amt,bootarea,info.img,normal.img,rf_nvram}.bin/img` | Hashes in §3.2 | Match offline `01.15` slot-2 tree; `/vendor` read-only |
| `/vendor/modem_firmware/pigeon_za530/*` | `cp.img d5aea357…`, `cp_info.txt 31145d8e…`, `rta7 8126b822…` | Stock variant source for `za530_pro`/`za530_lite`; do not overwrite without backup |
| `/vendor/modem_firmware/pigeon_za530_lite/*` | `cp_info.txt e90fa946…`, `rta7 0933de82…` | Stock variant source; no `cp.img` |
| **New:** `/vendor/modem_firmware/pigeon_wa020/{cp.img,cp_info.txt,rta7_nvram_r2.bin}` | absent in `/vendor/modem_firmware/` and offline package | W3 candidate; requires read-only mount/overlay or signed image path, backup/revert plan |
| `/cali/sdr/nvram/rta7_nvram_r2.bin` (+ `_bak`) | `c920d961…` / `8126b822…` | Current active NVRAM backed up in-place by stock `_bak`; restore stock pair before/after W5 |
| `/cali/sdr/nvram/rf_nvram.bin` (+ `_bak`), `amt.bin` (+ `_bak`) | See §3.3 | Device-specific calibration; preserve byte-exact hashes |
| `/cali/sdr/nvram_za530_lite/rta7_nvram_r2.bin` | `c920d961…` | Active variant NVRAM; matches `/cali/sdr/nvram/rta7_nvram_r2.bin` |
| **New:** `/cali/sdr/nvram_wa020/rta7_nvram_r2.bin` | absent (no `nvram_wa020`) | W3/W5 candidate NVRAM directory; do not create until owner-gated W5 with backup |
| `/cali/sdr/pigeon_current_type` | 10 B, content `za530_lite` (no newline); content SHA-256 `bebb3daf3a7baacd1a197589bea0fdcf50a594a7e44b1bd5c55b71cf746be02c` | Stock current selection; save exact 10 bytes before any change |
| `/data/us_uav.db` | 16,384 B, `ff854cd6a907e84efe6c7c6a83ad682fd6804786911cfe4295086b7b5c3beee3`; `uav_current_product_type=113` | User DB; save read-only copy/hash; changes if UI/product type is switched |
| `/data/us.db` | 16,384 B, `148eb5d812f17ed98a38e2d829aa7400caf0408d0c7847b1a4e2b4941bc3f569` | User settings; hash preserved |
| `/data/ms_setting.json` | 182 B, settings JSON (`lv_current_device_type=7`) | Save copy if UI settings change |
| `/system/bin/dji_sdrs_agent`, `dji_glasses`, `dji_sys`, `dji_wlm`, `/system/lib64/libwlm.so` | Hashes in §1.4 | Host-side selection/hook analysis; if a host hook/overlay is used, keep stock copies/hashes for revert (prefer no `/system` write) |
| `/data/enable_uvc` | 0 B, mtime 2026-12-24 02:16 | Bench root/ADB marker; removing it is what restores stock USB `2ca3:0020` on this unit (stock recovery step); preserve/restore intentionally per bench policy |
| `/data/tinkerglass/*`, `/data/local/tmp/*`, `/data/dji/g2sd_autoboot.log` | Current Tinkerglass `v0.5.0-dev-ba173cd1-d32e7e6c`; ODJI SD boot log 2026-12-31/2027-01-02 | Bench mod state outside WA020 scope; document for clean-stock recovery |
| `/blackbox/sdrs_log/*` | Active AP/DSP logs (hundreds of MB; `ap_log` latest 68, `dsp0` 72) | Evidence only; not committed; avoid pulling huge trees unless needed |

**Not backed up:** no raw eMMC/boot/RPMB/env/SD images were dumped, and no files were pulled from device to the repo. `us_uav.db`/`us.db` were read via `adb exec-out cat` into host `/tmp/opencode/wa020-baseline-raw/` only for SQLite key inspection and are not committed.

---

## 6. Access limitations / caveats

- **Device is not pristine stock:** `userdebug`/`test-keys` build `39158` (`01.15.0000`), SELinux runtime `Permissive`, root ADB (`su`), Tinkerglass `v0.5.0-dev-ba173cd1-d32e7e6c`, ODJI SD boot (`/data/dji/g2sd_autoboot.log`), `/data/enable_uvc`, prior bench files in `/data/local/tmp`, and `/cali/sdr/nvram_wa520` from earlier work. All findings describe this bench unit's current state.
- **Clock skew:** device clock is about +1 h ahead of host UTC (host 19:55–19:58 UTC vs device 20:56–20:59 GMT on 2027-01-02). Log timestamps quoted from device are device-clock.
- **SELinux/props:** `getprop` shows `ro.boot.selinux=enforcing` and `ro.boot.veritymode=enforcing`, while `getenforce` returns `Permissive`; treat runtime SELinux as Permissive for this baseline, not stock Enforcing.
- **Read limitations:** `/vendor/etc/dji.json` absent; `dji_hdvt_gnd` not on AP binaries (Pigeon rootfs component, not pulled in this session); `/storage/self` not visible; `sm` absent; toybox `stat -c` syntax unsupported (used `ls -ln`). `/cali` and `/data/dji` are root-only and readable because the shell is root; without root these baseline files would not be accessible.
- **Log coverage:** Android `logcat -d` has no sdrs/Pigeon entries (the agent logs to `/blackbox/sdrs_log`). Only recent/small SDR logs and keyword searches were inspected; huge historical log files (AP53 52 MB, dsp0/dsp1 hundreds of MB) were not exhaustively grepped or hashed. `rta7_log` latest real file is stale (2026-12-31 23:05), so RTA7 CP logs from the latest radio init were not available.
- **Observed radio/agent churn:** `dmesg` shows several `sa_bootctrl` radio re-initialisations in this boot and `/blackbox/dji_sdrs_agent`/AP logs were updating during the session. No command from this session caused them; baseline is a snapshot of a live bench unit.
- **No mutation:** no device writes, setprop, remount, reboot, pairing, RF, flash, eMMC/bootloader access, or backup that writes to the device was performed. No vendor binaries or private serial/key values are committed in this report.

---

## 7. Exact read-only commands used

`D="adb -s 987654321ABCDEF"`; host raw capture directory `/tmp/opencode/wa020-baseline-raw/` (not committed). All commands below are read-only; `grep`/`head`/`tail`/`python3` on the host operated only on captured text or host temp copies.

```sh
# device/list check
adb devices -l

# identity, root, SELinux, build, props, cmdline
$D shell id
$D shell getenforce
$D shell uname -a
$D shell uptime
$D shell date
for p in ro.product.device ro.product.name ro.product.model ro.product.brand ro.product.manufacturer \
  ro.product.cpu.abi ro.build.display.id ro.build.version.incremental ro.build.version.release \
  ro.build.version.sdk ro.build.type ro.build.tags ro.build.fingerprint ro.build.date ro.build.date.utc \
  ro.boot.init_rc ro.boot.slot_suffix ro.boot.slot ro.boot.verifiedbootstate ro.boot.flash.locked \
  ro.boot.veritymode ro.boot.mode ro.boot.hardware ro.boot.product.hardware ro.secure ro.debuggable \
  ro.adb.secure ro.dji.build.version persist.sys.usb.config sys.usb.config sys.usb.state \
  ro.boot.console ro.boot.serialno ro.serialno ro.boot.bootloader ro.boot.baseband; do
  printf '%s=' "$p"; $D shell getprop "$p"
done
$D shell cat /proc/cmdline
$D shell getprop > /tmp/opencode/wa020-baseline-raw/getprop-full.txt

# mounts, partitions, storage
$D shell mount
$D shell df
$D shell ls -la /storage /mnt /sdcard /data
$D shell cat /proc/partitions
$D shell ls -la /dev/block/by-name
$D shell ls -la /mnt/media_rw/sdcard0 /mnt/media_rw/emulated
$D shell ls -laR /data/dji /data/tinkerglass
$D shell ls -la /blackbox /blackbox/sdrs_log /blackbox/sdrs_log/ap_log /blackbox/sdrs_log/rta7_log /blackbox/sdrs_log/dsp0_log /blackbox/sdrs_log/dsp1_log /blackbox/sdrs_log/dsp2_log /blackbox/sdrs_log/serial_log

# dji.json
$D shell ls -l /system/etc/dji.json /vendor/etc/dji.json
$D shell sha256sum /system/etc/dji.json
$D shell md5sum /system/etc/dji.json
$D shell cat /system/etc/dji.json > host capture
# host: python3 json parse of captured dji.json for multi_type_compatibility/support_type/nvram_files/bootctrl

# modem_firmware and NVRAM inventory/hashes
$D shell ls -la /vendor/modem_firmware/
$D shell 'for d in /vendor/modem_firmware/pigeon*; do echo "--- $d"; ls -la "$d"; done'
$D shell ls -laR /cali/sdr
$D shell 'sha256sum /vendor/modem_firmware/pigeon*/cp.img'
$D shell 'sha256sum /vendor/modem_firmware/pigeon*/cp_info.txt'
$D shell 'sha256sum /vendor/modem_firmware/pigeon*/rta7_nvram_r2.bin'
$D shell 'sha256sum /vendor/modem_firmware/pigeon/*'
$D shell 'for d in /vendor/modem_firmware/pigeon*; do [ -f "$d/cp_info.txt" ] && { echo "--- $d/cp_info.txt"; cat "$d/cp_info.txt"; }; done'
$D shell 'sha256sum /cali/sdr/nvram/* /cali/sdr/nvram_*/*'
$D shell 'cat /cali/sdr/pigeon_current_type'
$D shell 'od -An -tx1 -c /cali/sdr/pigeon_current_type'
$D shell 'ls -ln /vendor/modem_firmware/pigeon /vendor/modem_firmware/pigeon_za530 /vendor/modem_firmware/pigeon_za530_lite /cali/sdr/nvram /cali/sdr/nvram_za530_lite'
$D shell 'ls -lnd /cali/sdr/*'

# host-side stock comparison (offline, read-only)
sha256sum /home/lenny/.opendji-safe/zv900/plaintext/01.15.0000/extracted/slot2/system/etc/dji.json \
  /home/lenny/.opendji-safe/zv900/plaintext/01.15.0000/extracted/slot2/vendor/modem_firmware/pigeon/* \
  /home/lenny/.opendji-safe/zv900/plaintext/01.15.0000/extracted/slot2/vendor/modem_firmware/pigeon_za530/* \
  /home/lenny/.opendji-safe/zv900/plaintext/01.15.0000/extracted/slot2/vendor/modem_firmware/pigeon_za530_lite/*

# slots/env read-only
$D shell 'which unrd'
$D shell 'for k in boot.mode force_ota crash_counter bootrom_change_num firmware.antirollback slot_switched \
  slot_1.status_active slot_1.status_bootable slot_1.status_successful \
  slot_2.status_active slot_2.status_bootable slot_2.status_successful startup_counter; do
  printf "%s=" "$k"; unrd -g "$k"; echo; done'

# host binaries / root markers
$D shell 'ls -ln /system/bin/dji_sdrs_agent /system/bin/dji_hdvt_gnd /system/bin/dji_glasses /system/bin/dji_sys \
  /system/bin/dji_wlm /system/lib64/libwlm.so /system/xbin/su /system/bin/su /data/enable_uvc'
$D shell 'sha256sum /system/bin/dji_sdrs_agent /system/bin/dji_glasses /system/bin/dji_sys /system/bin/dji_wlm /system/lib64/libwlm.so'
$D shell 'which dji_hdvt_gnd; ls /system/bin /system/xbin /vendor/bin | grep -iE "hdvt|sdrs|pigeon"'

# process/USB/dmesg
$D shell 'ps -A 2>/dev/null || ps'
$D shell 'for d in /sys/bus/usb/devices/*; do v=$(cat $d/idVendor 2>/dev/null); p=$(cat $d/idProduct 2>/dev/null); [ "$v" = "2ca3" ] && echo "$d $v $p $(cat $d/product 2>/dev/null) $(cat $d/speed 2>/dev/null)"; done'
$D shell 'dmesg 2>&1 | tail -250' > host
$D shell 'dmesg 2>/dev/null' > /tmp/opencode/wa020-baseline-raw/dmesg-full.txt
# host: grep -iE 'pigeon|modem|sa_bootctrl|bootctrl|wa020|neo|pair|sdr' dmesg-full.txt

# logcat and SDR logs (read-only)
$D shell 'logcat -d -v threadtime 2>/dev/null' > /tmp/opencode/wa020-baseline-raw/logcat-full.txt
# host: grep -iE 'wa020|neo ?2|neo2|pigeon|sdrs|multi_type|support_type|drone_type|sdr_id|za530|pair|bind|sa_bootctrl|sa_switch|firmware_nvram|nvram_fold|no support|not support|unsupport' logcat-full.txt
$D shell 'for f in /blackbox/sdrs_log/ap_log/AP66.log /blackbox/sdrs_log/ap_log/AP67.log /blackbox/sdrs_log/ap_log/AP68.log; do echo "--- $f"; tail -c 300000 "$f" | grep -aiE "multi_type|support_type|drone_type|sdr_id|wa020|neo|za530|wm169|pair|bind|not support|no support|firmware_fold|nvram" | tail -60; done'
$D shell 'grep -aiE "wa020|neo ?2|neo2|0x9e|drone_name" /blackbox/sdrs_log/ap_log/AP6[0-8].log | head -60'
$D shell 'grep -aiE "multi_type|drone_type|sdr_id|support_type|drone_name|0x71" /blackbox/sdrs_log/ap_log/AP66.log | head -80'
$D shell 'grep -aiE "wa020|neo ?2|neo2|drone_type|sdr_id|multi_type|support_type|0x9e|124|za530|wm169|no support|not support" /blackbox/sdrs_log/ap_log/AP67.log | grep -av "not support dmi local cmd" | head -100'
$D shell 'grep -aiE "wa020|neo ?2|neo2|drone_type|sdr_id|multi_type|support_type|0x9e|124|za530|wm169|no support|not support" /blackbox/sdrs_log/ap_log/AP68.log | grep -av "not support dmi local cmd" | head -100'
$D shell 'for f in /blackbox/sdrs_log/ap_log/latest /blackbox/sdrs_log/dsp0_log/latest /blackbox/sdrs_log/dsp1_log/latest /blackbox/dji_sdrs_agent/latest; do echo "--- $f"; cat "$f"; echo; done'
$D shell 'for f in /blackbox/sdrs_log/serial_log/UART57.log /blackbox/sdrs_log/serial_log/UART58.log; do echo "--- $f"; grep -aiE "wa020|neo ?2|neo2|0x9e|drone|sdr_id|multi_type|support_type|za530|wm169|pair|bind|not support|error|fail" "$f" | tail -40; done'
$D shell 'cat /data/dji/g2_boot_silence.log /data/dji/g2sd_autoboot.log /data/dji/time_record /data/dji/duss_shell.conf /data/ms_setting.json'

# user DB read-only copy to host temp + SQLite inspection
$D shell 'ls -ln /data/us_uav.db /data/us.db; sha256sum /data/us_uav.db /data/us.db'
$D exec-out cat /data/us_uav.db > /tmp/opencode/wa020-baseline-raw/us_uav.db
$D exec-out cat /data/us.db > /tmp/opencode/wa020-baseline-raw/us.db
# host: python3 sqlite3 read of copied DB tables/rows
```

*Report prepared for track T4 commit on branch `research/wa020-g2-baseline`; no device state was changed.*
