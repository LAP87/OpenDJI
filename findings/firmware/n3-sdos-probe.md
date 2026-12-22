# N3 SD-OS Phase 4.1 read-only probe and preflight gates

[Firmware findings](README.md) · [N3 SD-card OS](n3-sd-card-os.md) · [Module build chain](../root-and-security/kernel-module-build-chain.md)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`, fw `01.00.0900`, build `29024`, kernel `5.4.123-rt59-g9f5c230d0af7-ab29024` |
| Date | 2026-12-22 |
| Method | Host-only real-header module build against stock N3 `0900` `kheaders.ko`; offline image/kallsyms/export/FDT checks; read-only ADB preflight on the connected stock unit (no `insmod`, no `kexec -e`, no `reboot`, no partition writes) |
| Evidence | **REPLAY/STATIC** host build and baseline; **LIVE** read-only stock state, backup, and payload hash gates; **HYPOTHESIS** live module load, kprobe/ioremap runtime behavior, pstore persistence and first controlled `kexec -e` |
| Tools | [`n3_probe_baseline.py`](../../tools/kernel/n3_probe_baseline.py), [`n3_ro_probe.c`](../../tools/kernel/n3_ro_probe.c), [`n3_probe_baseline.h`](../../tools/kernel/n3_probe_baseline.h), [`n3_probe_symvers.txt`](../../tools/kernel/n3_probe_symvers.txt), [`n3_sdos_preflight.py`](../../tools/kernel/n3_sdos_preflight.py), [`test_n3_ro_probe.py`](../../tools/kernel/test_n3_ro_probe.py), [`test_n3_sdos_preflight.py`](../../tools/kernel/test_n3_sdos_preflight.py) |

## Summary

- The blocker #1 target is confirmed in the stock N3 `0900` production
  image: `sdhci_dji_ops` is at `0xffffffc010b41228`, its `+0xC8` field is
  `0xffffffc01082bc08` = `dji_save_tuning`, and KASLR is not compiled in
  (`CONFIG_RANDOMIZE_BASE` absent; `_text` `0xffffffc010080000`,
  `_etext` `0xffffffc010a30000`). The field is non-zero in stock and zero in
  the SD-OS payload (`before=08bc8210c0ffffff`, `after=00000000`).
- `n3_ro_probe.c` is a one-shot GPL v2 read-only module built from real N3
  `0900` headers. It resolves `dji_save_tuning` with a transient GPL-only
  kprobe, unregisters the probe immediately, reads `sdhci_dji_ops+0xC8` with
  `probe_kernel_read`, reports the LCDC/MCTF2 clock gates through the kernel
  clock API and runtime-PM state, and reads only three whitelisted MMIO
  registers (`dmac0`/`dmac1` `CH_EN`, `ddr_trace` `trace_ctrl`) through a
  `0x1000`-byte `ioremap` window. Init always returns `-ECANCELED`, so the
  module never stays resident. No MMIO writes, clock/power-domain mutations or
  block/partition operations are present.
- Host verification passed: 51 `tools/kernel` tests with local artifacts (1
  optional kheaders skip), including the 12 probe tests and 7 preflight tests;
  the real-kheaders module build produced a 14,256-byte ELF with the exact
  `ab29024` vermagic, `GPL v2` license, `struct module` `0x380`, `.altinstructions`
  and all 21 undefined symbols resolved against the N3 `0900` export table.
- Read-only live preflight (`--backup`, `--payload`, `--live`) reported
  **39 passed, 0 failed, 2 warnings**: stock Enforcing slot 2 with empty
  `init_rc`, `kexec_loaded=0`/`kexec_crash_loaded=1`/`kexec_load_disabled=0`,
  `/vendor` `ro` on `mmcblk0p16` with 14 entries, `boot0`/`boot1` `force_ro=1`,
  `unrd` baseline (`crash_counter=0`, `wipe_counter=0`,
  `bootrom_change_num=0`, `lk_log_num=0`, slots 1/2 baseline), all four SD
  partitions present and unmounted, the 26-target backup complete, and the
  local payload hashes/manifest/tuning-save witness verified.

## Blocker #1 baseline and read-only module behavior

Baseline generated from the stock image (`f4d5fb70…`), `kheaders.ko`
(`e9bf5954…`) and stock FDT (`e5418dd2…`); the deterministic header and
symvers are committed at `tools/kernel/n3_probe_baseline.h`
(`ab2866e1…`) and `tools/kernel/n3_probe_symvers.txt` (`18eed00e…`).

| Symbol | Type | Address | Bearing |
|---|---|---|---|
| `sdhci_dji_ops` | `r` | `0xffffffc010b41228` | read-only ops table; not exported |
| `dji_save_tuning` | `t` | `0xffffffc01082bc08` | `+0xC8` value; not exported; cold tuning-save callback |
| `ramoops_probe` | `t` | `0xffffffc010334cf4` | logged for the later pstore/reboot check |
| `selinux_state` | `B` | `0xffffffc011780708` | logged baseline address |
| `__start_ro_after_init` / `__end_ro_after_init` | `R` | `0xffffffc010e03828` / `0xffffffc010e1b808` | read-only baseline bounds |

`n3_ro_probe.c` resolves `dji_save_tuning` by registering a no-op kprobe with
a `pre_handler` that always returns 0, reading `kp.addr`, and unregistering the
probe in the same init path. It proceeds to `sdhci_dji_ops+0xC8` only when the
resolved address matches the baseline exactly; a mismatch logs
`SKIPPED_ANCHOR_MISMATCH` rather than dereferencing an unexpected address.
The field read is checked and logged as `ARMED_MATCH`, `ALREADY_ZERO`,
`UNEXPECTED` or `READ_ERROR`. The only transient kernel-text modification is
the kprobe breakpoint patch/unpatch on the cold `dji_save_tuning` symbol; no
target function is called and no handler is run in the normal path.

## Blocker #4 read-only MMIO and clock-gating design

Stock FDT facts used for the probe (`fdt_sys.bin`, SHA-256 `e5418dd2…`):

- `dmac0@f8110000` and `dmac1@f8111000` are `snps,axi-dma` platform devices
  with `hclk` and reg bases `0xf8110000`/`0xf8111000` (`CH_EN` at `+0x18`).
- `ddr_trace@f5f0f000` is `dji,ddr-trace`, reg base `0xf5f0f000` with
  `trace_ctrl` at `+0x0` (bit 2 active); runtime PM is `unsupported` in stock,
  so `n3_ro_probe` reads it only when the platform device is bound, matching
  the stock transition script's unconditional ctrl read.
- `lcdc@f3480000` (`dji,lcdc`) has child `vop_lcdc0` with clocks `pix_clk`,
  `core_clk`, `cfg_clk`, `noc_clk`, `noc_axi_clk`, `noc_cfg_clk`,
  `vo2ddr_aclk`, `mem_clk`; its clock gates live in `vo_clk_gate0@f5e44000`
  (`dji,reg-shift = <0x2d4 0x2d8 0x2dc>`, bits `0x6`/`0x7`/`0xf`/`0x10` for
  main/sub AXI and pixel gates).
- `mctf2@f3800000` (`dji,mctf2`) has power domain `pd-id 0xa` and the five
  SD-OS guarded clocks `mctf_noc_mctf_axi_clk`, `mctf_noc_mctf_wrap_axi_clk`,
  `mctf_noc_mctf_cfg_clk`, `mctf_noc_mctf_wrap_cfg_clk`, `mctf_top_hclk`
  (clock gate node `f5e44000`, `dji,reg-shift = <0x2bc 0x2c0 0x2c4>`, bits
  `4`/`0x12`/`5`/`6`/`0x1b`). `VISUB` is `pd-id 0xa`, `MCTF` `0xb`,
  `VISUB_MCTFSUB_OTHER` `0xc`.

The module's fixed probe table is:

| Probe | Physical address | Offset / mask | Guard |
|---|---|---|---|
| `dmac0_ch_en` | `0xf8110000` (`0x1000`) | `+0x18`, mask `0xc` (mic DMA bits 2+3) | `pm_runtime_get_if_in_use` > 0, else `SKIPPED_GATED` |
| `dmac1_ch_en` | `0xf8111000` (`0x1000`) | `+0x18`, mask `0x4` (SDR UART bit 2) | `pm_runtime_get_if_in_use` > 0, else `SKIPPED_GATED` |
| `ddr_trace_ctrl` | `0xf5f0f000` (`0x1000`) | `+0x0`, mask `0x4` (trace active) | device bound, runtime PM unsupported |

Each window is mapped with `ioremap(phys, 0x1000)` (PROT_DEVICE_nGnRE), read
once with `readl`, and unmapped with `iounmap` before the runtime-PM reference
is dropped. The active reference is released with `pm_runtime_put_noidle`;
the module never calls a get-sync or any clock/power-domain enable operation.
For display and MCTF, it queries the existing clock handles with
`of_clk_get_by_name`, reads `__clk_is_enabled` and `clk_get_rate`, then calls
`clk_put`; it logs the platform device runtime-PM state and DT
`power-domains` presence. It does **not** read raw LCDC/VOP registers or gate
enable registers directly, because the repository has no validated safe VOP
register map; `__clk_is_enabled` reads the clock driver's status register
without writing it. This keeps the display/clock part read-only until live
values validate any future raw-register probe.

## Host build verification

```sh
python3 tools/kernel/n3_probe_baseline.py \
  --image ~/.opendji-safe/zv300/gap_run/plaintext/p3/production_kernel_Image.bin \
  --kheaders ~/Projekt/opendji-archive/artifacts/zv300-0900/root/lib/modules/kheaders.ko \
  --fdt ~/.opendji-safe/zv300/gap_run/plaintext/live_n3/fdt_sys.bin

python3 tools/kernel/build_kernel_module.py \
  --kheaders ~/Projekt/opendji-archive/artifacts/zv300-0900/root/lib/modules/kheaders.ko \
  --source tools/kernel/n3_ro_probe.c --module-name n3_ro_probe \
  --symvers tools/kernel/n3_probe_symvers.txt --out <local>/n3_ro_probe.ko
```

Local replay result (**REPLAY**, host-only; artifact not committed):

- `n3_ro_probe.ko` 14,256 bytes, SHA-256 `edd8917e64f3ef3f3410023e3cf23ce7d162285ccdbb95bccf1aeecf2447be14`.
- `.modinfo` `license=GPL v2`, `name=n3_ro_probe`, vermagic
  `5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64`.
- `struct module` `0x380`, `.gnu.linkonce.this_module` relocations
  `init@0x188 -> init_module` and `exit@0x330 -> cleanup_module`, required
  `.plt`/`.init.plt`/`.text.ftrace_trampoline` NOBITS placeholders, and
  `.altinstructions`/`.altinstr_replacement` from the arm64 `readl` ALTERNATIVE
  macro (normal module loader handling).
- 21 undefined exports, all present in the N3 `0900` image export table:
  GPL-only `register_kprobe`, `unregister_kprobe`, `probe_kernel_read`,
  `pm_runtime_get_if_in_use`, `__clk_is_enabled`, `clk_get_rate`, `put_device`;
  non-GPL `printk`, `__ioremap`, `iounmap`, `of_find_compatible_node`,
  `of_get_child_by_name`, `of_find_property`, `of_find_device_by_node`,
  `of_clk_get_by_name`, `clk_put`, `arm64_const_caps_ready`, `cpu_hwcap_keys`,
  `cpu_hwcaps`, `__stack_chk_guard`, `__stack_chk_fail`. No `__versions` or
  module-signature section.

## Read-only live safety gates

Command run on 2026-12-22 against the connected stock N3 (root ADB `su:s0`,
stock Enforcing; only reads via ADB/`unrd`/sysfs, no device state changes):

```sh
python3 tools/kernel/n3_sdos_preflight.py \
  --backup ~/goggles-backup/n3-20261212-full \
  --payload ~/.hermes/cache/scratch/opencode/n3-card-update2 \
  --live
```

Result: **39 passed, 0 failed, 2 warnings**.

| Gate | Result | Evidence |
|---|---|---|
| Backup kit | **PASS** | `safe_restore.py verify --complete`: all 26 targets present; `RESTORE.md` present; `metadata/unrd_keys.txt` 13 baseline keys match (`boot.mode=none`, slot 1/2, active slot 2, bootable/successful, `crash_counter=0`, `wipe_counter=0`, `bootrom_change_num=0`, `lk_log_num=0`) |
| Local SD-OS payload | **PASS** | `payload.sha256` 5/5 and `checksums.sha256` 17/17 files match; `Image` SHA-256 `c84c71cb5ad45b0cfcab91e47e76f28214ab66b34c9c80efb02808ebb3677c52`; manifest build `29024` and image hash match; payload-report `emmc_tuning_save_guard` witness `08bc8210… -> 00000000…` at `+0xC8` |
| Live stock identity | **PASS** | `device=e3t_zv300`, `build=29024`, `ro.boot.selinux=enforcing`, `ro.boot.slot_suffix=2`, `ro.boot.init_rc` empty |
| `kexec` state | **PASS** | `kexec_loaded=0`, `kexec_crash_loaded=1` (12 MiB crash slot loaded), `kexec_load_disabled=0`; no `-e`/`-p` was run |
| Vendor/boot partitions | **PASS** | `/dev/block/mmcblk0p16 /vendor ext4 ro,seclabel` (14 entries); `mmcblk0boot0`/`boot1` `force_ro=1` |
| Slot/counters (`unrd -g`, read-only) | **PASS** | `boot.mode=none`, `boot_partition1.slot=1`, `boot_partition2.slot=2`, slot 1 inactive/1/1, slot 2 active/1/1, `crash_counter=0`, `wipe_counter=0`, `bootrom_change_num=0`, `lk_log_num=0`, `slot_switched` absent (`unrd_get_length failed`) |
| SD card state (live) | **PASS** | `mmcblk1p1..p4` `PARTNAME`s `N3BOOT`/`N3ROOT`/`N3VIDEO`/`N3VENDOR`; no `mmcblk1` mounts in `/proc/mounts` |

Warnings and open checks:

- Payload bootargs request `androidboot.selinux=permissive`; this is scoped to
  the SD-OS boot and is called out in the preflight output rather than treated
  as a stock-state failure.
- `su:s0` under stock Enforcing cannot read `/proc/iomem` or `/sys/fs/pstore`;
  exact crash-region readback and ramoops/pstore persistence must be checked
  from `dji_services`/SD OS as part of the live Phase 4.1 run.
- The live card's `.n3-boot` payload hashes and `DISABLED` marker were not
  verified from the host in this pass because the card partitions are unmounted
  and no host card reader is attached; `n3_sdos_preflight.py --card-root` checks
  them when N3ROOT is mounted read-only or booted as SD OS. The local staged
  payload (`n3-card-update2`, Image `c84c71cb…`) is the newer line; the older
  2026-12-20 card Image was `499e8c61…`, so the on-card hash must be confirmed
  before the first Phase 4.1 `kexec -e`.
- The backup kit's `panic.img` (`080acf35…`) is older than the fresh live
  Phase 3 backup (`b12ae898…`); no restore is planned, but `safe_restore.py
  verify --live` must be checked if a restore is ever needed.

## Remaining Phase 4.1 live work

- Load `n3_ro_probe.ko` once as a short one-shot from a `system_file`-labelled
  ext4 carrier (the PR #92/`n3_selinux.py` route; no `/vendor` writes) or from
  the SD OS, capture `dmesg` lines, confirm `register_kprobe`/`unregister_kprobe`
  and `probe_kernel_read` on `sdhci_dji_ops+0xC8`, confirm the DMA/ddr_trace
  values and `SKIPPED_GATED` behavior, and verify no module remains loaded.
- Verify `ramoops`/pstore binding and record persistence across a controlled
  reboot; read the crash region from `dji_services` or the SD OS and keep the
  crash slot untouched.
- Build/test the passive block kprobe on `dwmmc0`/`mmc_blk_mq_issue_rq` (or the
  chosen MMC request boundary) for PID/LBA eMMC write measurement; tracefs and
  block tracepoints are absent (`CONFIG_KPROBES=1` only).
- Run the first controlled `kexec -e` to SD OS with the preflight gates
  recorded, `crash_counter`/`slot_switched` checked afterward, and the rollback
  plan (stock unchanged; power cycle returns stock; card `DISABLED` marker;
  never touch `system`/`boot0`/`boot1`/`env`/RPMB; `n3_selinux.py restore` if
  the permissive carrier was used).
