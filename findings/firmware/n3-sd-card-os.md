# N3 SD-card OS (eMMC replacement): second-sight port assessment

**Date:** 2026-12-18 · **Scope:** Goggles N3 `e3t_zv300`, fw `01.00.0900`, build `29024`;
comparison with [`earlynerd/second-sight`](https://github.com/earlynerd/second-sight)
(G3 `zv902`, builds 35808/38460, commit `1501b41`). Read-only analysis; no SD card,
partition or boot configuration was changed.

## What second-sight does on G3

A clean-room SD-card OS that boots beside stock via `kexec` instead of replacing the
internal eMMC:

- Reconstructs the production kernel from the stock machine: a warm kernel dump from
  `/dev/mem`, plus a one-shot pre-`free_initmem()` capture of the 576 KiB `.init`
  region. The `normal.img` container itself is PRAK/TBIE-encrypted and not decryptable
  with public keys.
- Patches the reconstructed kernel for a cold `kexec` boot (page tables, BSS,
  `ro_after_init`/data resets, GIC/OPTEE/camera/power-domain/ramoops shims, SD-root
  shutdown remount, eMMC tuning-save guard), and patches the stock FDT to disable
  `dwmmc0@f9300000` and set the SD boot arguments.
- Partitions the card into `NATARTOS` (FAT32), `G3ROOT` (ext4), `G3VIDEO` (exFAT) and
  `G3VENDOR` (ext4 with the stock vendor UUID), and clones stock `/system`, `/vendor`,
  `/init`, `/cali` and `/factory_data` onto it. `stock_transition.sh` quiesces the
  camera/mic/SDR/display, then `kexec -e` enters the SD OS with eMMC absent.
- Card-present auto-boot replaces `/vendor/lib64/gps.default.so` with a verified
  proxy plus a Stage-2 worker under `/vendor/g3_sd_boot/`; a Back-button press or
  `/data/.g3_sd_boot_disabled` keeps stock. Stock G3 setup also flips SELinux
  permissive and uses `/dev/mem` for the capture helper, worker and MMIO checks.

## What the N3 provides (live, build 29024)

| Item | N3 result | Bearing on second-sight |
|---|---|---|
| `/dev/mem` | Opens; System-RAM reads return `EPERM` (`devmem limit`) from `su:s0` and `dji_services` | G3 extraction/worker path cannot be reused; no permissive toggle on N3 |
| `/dev/fmem` | Read-only physical-memory device (`crw------- root root`, `u:object_r:device:s0`); readable from `su:s0` (SELinux policy allows `dji_domain`/`dji_services`); maps System RAM `00000000-3b9fffff` (954 MiB); writes return `EINVAL` | **Working read-only route** for the warm kernel and early capture helper |
| `/proc/kcore` | Absent; `/proc/iomem`, `/proc/kallsyms`, `/proc/version` denied to `su:s0` (P3 read them in `dji_services`) | Use `/dev/fmem`; profile values are not needed at runtime |
| Production kernel | Read via `/dev/fmem` at physical `0x80000`, `image_size=0x1c75000` = 29,839,360 B; banner `Linux version 5.4.123-rt59-g9f5c230d0af7-ab29024 ... #4 SMP PREEMPT_RT Wed Mar 25 12:27:08 CST 2026` | Same kernel lineage as G3 (`g9f5c230d0af7`, `5.4.123-rt59`), new build 29024 |
| Kernel kallsyms | Base `0xffffffc010080000`, table at image offset `0xB40A00`, 85,855 symbols; decoded System.map SHA-256 `adfbb5e1dc8c14811e173497d509df00925da861b902110762d5c82dca747fbe`; `_text` offset `0`, `_sinittext` `0xE30000`, `_einittext` `0xE66A40` (`_sinittext` length `0x36A40`) | N3 profile constants can be derived; `/proc/iomem` shows code `0x80000-0xEAFFFF`, reserved init gap `0xEB0000-0xF3FFFF` (0x90000), data `0xF40000-0x1CF4FFF` |
| `.init` in warm dump | The warm dump is not a pre-free capture; the init pages are freed after `start_dji_system.sh` runs `cat /proc/deferred_initcalls` | A pre-free capture helper is still required (`INIT_PHYS_START=0xEB0000`, `INIT_SIZE=0x90000`) |
| FDT `/sys/firmware/fdt` | 165,929 B, raw SHA-256 `e5418dd2be3f920213d1381a81cb84f2ce8ec035913dbbecb5e495607bc9560a`; normalized SHA-256 `8137703042079e0bb8c2a0ca9f960a8ebe724eaa4fda33f152c837d18b1156c4`; 1,151 nodes | Storage, `/chosen`, memory, pstore/ramoops, VISUB/MCTF IDs and clock gates all satisfy `build_sd_dtb` checks; only node count (G3 pins 1,220) and profile hash differ |
| SELinux policy | `dji_domain` has `capability sys_boot`; `su` does not. `dji_services`, `start_dji_system` and `su` can read/write `device`/`kmem_device` char files | `kexec_load`/`kexec -e` are permitted from `dji_services` by policy (not executed yet); `su` cannot reboot/kexec; no permissive toggle is needed for the syscall itself |
| `kexec` | `/system/bin/kexec` present; `/sys/kernel/kexec_loaded=0`, `/sys/kernel/kexec_crash_loaded=1`, `kexec_load_disabled=0` | Crash-kernel loading is live; normal `kexec` remains to be bench-tested |
| Stock files | `/init` `1b34d3d4…`, `/init.rc` `7d5271d5…`, `/init.devtmpfs.rc`/`/init.environ.rc`/`/logo` match G3 hashes; `/vendor/build.prop` `0a3d7e1a…`, `fstab.e3t` `8b16b7fa…`, `product_config.sh` `ec8321c6…`, `dji.json` `8f284849…`, `media_storage_conf.json` matches G3 `4c43620b…`, `spi-slave-nrf52810-rx.ko` `00bfc2e6…`; `/system/etc/init` has 29 files (G3 19) | Need a new `BuildProfile` and N3 `initramfs.py` service/property/module lists; G3 `/vendor/firmware/iris` set is absent on N3 |
| `/vendor` | Stock vendor UUID `57f8f4bc-abf4-655f-bf67-946fc0f9f25b` (same as G3); only flat files in `/vendor` root can be created; `su` can remount, `dji_services` writes; no `mkdir` in `/vendor` | G3 layout (`/vendor/lib64/gps.default.stock.so`, `/vendor/g3_sd_boot/`, `/vendor/lib64/g3_initcap/`) is not allowed; adapt to flat `/vendor/*` plus backup under `/data` |
| SD storage | Removable card on `f9304000.dwsd0` (`mmcblk1`, 59.5 GiB present, one partition); eMMC on `f9300000.dwmmc0` | FDT already has the storage nodes second-sight expects |

## Port delta and blockers

**Reusable with a new N3 profile/constants:** FDT build (node count/profile hash
parameterisation), stock extraction hashes, SD partitioning layout, rootfs clone and
`kexec` command shape. N3 `/dev/fmem` replaces G3's `/dev/mem` for the warm dump; the
SELinux permissive requirement in `extract.py` is unnecessary for `/dev/fmem` reads.

**Needs N3-specific work or bench checks, not drop-in:**

1. **Kernel patcher profile.** The G3 `kernel_build.py` hardcodes padding offsets
   (`ENTRY_GIC_OFFSET`, `SD_SHUTDOWN_OFFSET`, `VISUB_HOLD_OFFSET`, `MCTF_CLK_OFFSET`,
   `RAMOOPS_PANIC_OFFSET`, `FIRST_FAULT_OFFSET`, `CAMERA_GUARD_OFFSET`,
   `OPTEE_DRAIN_OFFSET`), the `mc` symbol address, `start_kernel+0x34`, and the
   `gls_panel_platform_shutdown` symbol. On N3 those pad regions are not empty at the
   G3 offsets, `start_kernel+0x34` differs, `gls_panel_platform_shutdown` is absent,
   and `sdhci_dji_ops+0xC8` is not zero. Of the 1,254 `cold_state_rules.json` entries,
   1,231 reference symbols present in the N3 map (14 unique symbols missing, including
   panel/driver statics); several instruction witnesses do match
   (`ramoops_probe+0x100`, `panic`, `vtx_core_online_get+0x18`,
   `pd_property_parse+0x68`, `optee_*`). The N3 kernel is the same base commit but
   needs re-derived offsets/patches, not a copy of the G3 constants.
2. **Pre-free `.init` capture.** G3 loads a temporary `gps.default.so` proxy inside
   `dji_sys` to run the capture worker before `free_initmem()`. On N3 the same timing
   chain exists (`start_dji_system.sh` removes `/data/remote_cache`;
   `dji_e3t_platform_config.sh` runs `cat /proc/deferred_initcalls &`), and a boot-time
   `dji_services` hook can read `/dev/fmem`, but the worker must be flat `/vendor`
   compatible and the `/dev/fmem` read from `dji_sys`/`dji_services` and the capture
   window are untested. The `upgrade_test` trigger runs later than
   `deferred_initcalls` and is not a safe capture trigger by itself.
3. **Stock auto-boot/install under N3 policy.** N3 cannot create directories in
   `/vendor` or write `/vendor/lib64/` new files, and `/vendor/lib64/gps.default.so`
   is a stock file. A port can follow `analog-n3`/tinkerglass PR #228 (flat
   `/vendor/b.so` + MD5-gated `DT_SONAME`→`DT_NEEDED` patch, backup in `/data`) or a
   non-stock carrier such as `upgrade_test` + flat `/vendor/*.rc`; the G3 proxy path
   is not usable as-is.
4. **`stock_transition.sh` hardware checks.** It uses `/system/xbin/busybox devmem`
   (via `/dev/mem`) to read DMA/display registers before `kexec`. N3 `/dev/mem` reads
   are `EPERM`; whether `/dev/fmem` exposes the relevant MMIO registers is untested,
   so the quiesce checks need an N3 path or replacement. N3 display/camera/radio node
   names and service properties also differ from G3 and need validation.
5. **kexec on stock Enforcing.** Policy allows `dji_services` `sys_boot` and
   `kexec_load_disabled=0`, so `kexec_load`/`kexec -e` from a `dji_services` boot hook
   looks permitted; G3's permissive flip (which N3 cannot do) must not be carried over
   blindly. This has not been exercised on hardware.
6. **SD OS initramfs.** `initramfs.py` builds a G3 `sdsvc.x` from G3's 19 init files,
   service/property names, module list and `product_config.sh` property sequence.
   N3 has 29 init files, extra services/properties (`upgrade_test`, `dji_upgrade`,
   `dji_sec`, `dji_amt`, `init.e3t.usb`, etc.) and no `/vendor/firmware/iris` path;
   the SD OS init and fstab generation need an N3 variant and hardware validation.

## Suggested next bench checks (no flash writes)

1. Read `/dev/fmem` from a `dji_services` shell (e.g. via `19/31`) at the kernel
   header and check whether it reaches the same System RAM as `su:s0`.
2. Test a read-only `kexec -l` from a `dji_services` shell with a known image/DTB in
   RAM only after a full backup/guard review; never run `kexec -e` until the SD OS
   kernel/initramfs checks pass.
3. Prototype the early capture helper as a flat `/vendor` binary triggered by the
   `DT_SONAME`→`DT_NEEDED` hook, reading `/dev/fmem` physical `0xEB0000..0xF3FFFF`
   before `free_initmem()` and writing to `/blackbox` or `/data`, then restore stock.
4. Diff the N3 `stock_transition.sh` hardware reads against `/dev/fmem`/sysfs before
   porting the handoff.

No vendor binaries, keys or decrypted firmware are included in this repository;
the production kernel and rootfs files referenced above were kept in local scratch
only.
