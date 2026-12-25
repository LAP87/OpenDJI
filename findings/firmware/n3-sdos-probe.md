# N3 SD-OS Phase 4.1 read-only probe and preflight gates

[Firmware findings](README.md) · [N3 SD-card OS](n3-sd-card-os.md) · [Module build chain](../root-and-security/kernel-module-build-chain.md)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`, fw `01.00.0900`, build `29024`, kernel `5.4.123-rt59-g9f5c230d0af7-ab29024` |
| Date | 2026-12-22 |
| Method | Host-only real-header module build against stock N3 `0900` `kheaders.ko`; offline image/kallsyms/export/FDT checks; read-only ADB preflight on the connected stock unit (no `insmod`, no `kexec -e`, no `reboot`, no partition writes) |
| Evidence | **REPLAY/STATIC** host build and baseline; **LIVE** stock read-only safety gates, one-shot probe module load, passive `mmcblk0` write kprobe, ramoops/pstore binding and persistence across kexec, and controlled one-shot SD-OS `kexec -e` with stock rollback; raw VOP/LCDC quiesce writes and a fresh panic-record test remain **HYPOTHESIS** |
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
  The passive `n3_blk_trace` module adds 7 more host tests (58 total).
- Read-only live preflight (`--backup`, `--payload`, `--live`) reported
  **39 passed, 0 failed, 2 warnings**: stock Enforcing slot 2 with empty
  `init_rc`, `kexec_loaded=0`/`kexec_crash_loaded=1`/`kexec_load_disabled=0`,
  `/vendor` `ro` on `mmcblk0p16` with 14 entries, `boot0`/`boot1` `force_ro=1`,
  `unrd` baseline (`crash_counter=0`, `wipe_counter=0`,
  `bootrom_change_num=0`, `lk_log_num=0`, slots 1/2 baseline), all four SD
  partitions present and unmounted, the 26-target backup complete, and the
  local payload hashes/manifest/tuning-save witness verified.
- Live follow-up (**LIVE**, stock N3 `0900`/29024): `n3_ro_probe.ko` loaded once
  as `dji_services` under Enforcing from the `system_file`-labelled ext4
  carrier, logged `kprobe=dji_save_tuning resolved=0xffffffc01082bc08 match=1`
  and `sdhci_dji_ops_c8=0xffffffc01082bc08 state=ARMED_MATCH`, reported LCDC
  active with all 8 clocks enabled (`pix_clk` 148.5 MHz), MCTF2 suspended with
  its 5 clocks disabled, `dmac0_ch_en=0x0000000c`, `dmac1_ch_en=0x00000004` and
  `ddr_trace_ctrl=0x00000006` (bit 2 active), and refused to stay loaded
  (`Operation Canceled`, not in `/proc/modules`). The passive
  `n3_blk_trace.ko` resident test captured 127 `mmcblk0` write/flush/discard
  events with PID/comm/LBA in `/proc/n3_blk_trace` and unloaded cleanly.
  Ramoops found an existing buffer and registered `console-ramoops-0`; the
  controlled one-shot `kexec -e` booted the SD OS with eMMC absent
  (`f9300000.dwmmc0` and `mmcblk1` absent, SD card only as `mmcblk0` on
  `f9304000.dwsd0`), and returning to stock via `busybox reboot -f` came back
  Enforcing slot 2 with `crash_counter=0`, slots baseline and `/vendor` `ro`
  14 entries.

**2026-12-25 static follow-up (no device):** `n3_sdos_preflight.py` now also
accepts `--payload DIR --card-root DIR` together to compare the staged host
`Image` SHA-256 and `payload.sha256` map against the card's `.n3-boot` payload
(fail on drift); host tests cover matching, drifted-image, manifest-diff and
missing-image cases in `tools/kernel/test_n3_sdos_preflight.py`. This gates
the observed `499e8c61…` card vs `c84c71cb…` staged-payload mismatch before a
controlled boot. Cold-boot stress, kill/cancel, card-absent/restore, residual
eMMC write deltas and BackgroundRecord/DVR live checks remain open.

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

## Live probe load (2026-12-22, stock N3 Enforcing)

Built host artifacts: `n3_ro_probe.ko` SHA-256
`edd8917e64f3ef3f3410023e3cf23ce7d162285ccdbb95bccf1aeecf2447be14` (14,256 B);
the 4 MiB ext4 carrier `n3_ro_probe.img` SHA-256
`ae89fd846b548e3a83ccae74fac9a664f3b9f54204e21cb157fc663d97c6373e`
(label `n3_selinux`, `/n3_ro_probe.ko` label
`u:object_r:system_file:s0`). It was mapped read-only through the existing
PR #92 dmslice route and `insmod` ran in `dji_services` under stock Enforcing
(pre/post SELinux `Enforcing`; no `/vendor` residue; slice zeroed and dmslice
removed afterwards; TCP 4444 closed).

Captured `dmesg` (**LIVE**):

```text
n3_ro_probe: init target="N3 e3t_zv300 fw 01.00.0900 build 29024" baseline=5.4.123-rt59-g9f5c230d0af7-ab29024 ... read_only=1
n3_ro_probe: baseline ramoops_probe=0xffffffc010334cf4 selinux_state=0xffffffc011780708 _text=0xffffffc010080000 _etext=0xffffffc010a30000
n3_ro_probe: kprobe=dji_save_tuning resolved=0xffffffc01082bc08 expected=0xffffffc01082bc08 match=1
n3_ro_probe: sdhci_dji_ops_c8=0xffffffc01082bc08 expected=0xffffffc01082bc08 state=ARMED_MATCH
n3_ro_probe: device=lcdc phys=0xf3480000 pm_runtime_active=1 driver_bound=1 power_domains_dt=1
n3_ro_probe: device=mctf2 phys=0xf3800000 pm_runtime_active=0 driver_bound=1 power_domains_dt=1
n3_ro_probe: clock=lcdc/pix_clk enabled=1 rate=148500000
n3_ro_probe: clock=lcdc/core_clk enabled=1 rate=350400000
n3_ro_probe: clock=lcdc/cfg_clk enabled=1 rate=87600000
n3_ro_probe: clock=lcdc/noc_clk enabled=1 rate=350400000
n3_ro_probe: clock=lcdc/noc_axi_clk enabled=1 rate=350400000
n3_ro_probe: clock=lcdc/noc_cfg_clk enabled=1 rate=87600000
n3_ro_probe: clock=lcdc/vo2ddr_aclk enabled=1 rate=350400000
n3_ro_probe: clock=lcdc/mem_clk enabled=1 rate=350400000
n3_ro_probe: clock=mctf/mctf_noc_mctf_axi_clk enabled=0 rate=700800000
n3_ro_probe: clock=mctf/mctf_noc_mctf_wrap_axi_clk enabled=0 rate=700800000
n3_ro_probe: clock=mctf/mctf_noc_mctf_cfg_clk enabled=0 rate=350400000
n3_ro_probe: clock=mctf/mctf_noc_mctf_wrap_cfg_clk enabled=0 rate=350400000
n3_ro_probe: clock=mctf/mctf_top_hclk enabled=0 rate=350400000
n3_ro_probe: mmio=dmac0_ch_en phys=0xf8110000 offset=0x18 value=0x0000000c mask=0x0000000c bits=0x0000000c
n3_ro_probe: mmio=dmac1_ch_en phys=0xf8111000 offset=0x18 value=0x00000004 mask=0x00000004 bits=0x00000004
n3_ro_probe: mmio=ddr_trace_ctrl phys=0xf5f0f000 offset=0x0 value=0x00000006 mask=0x00000004 bits=0x00000004
n3_ro_probe: done read_only=1
```

`insmod` returned the expected `Operation Canceled`; `/proc/modules` showed no
`n3_ro_probe`. The read-only module therefore closes blocker #1's live check
for `sdhci_dji_ops+0xC8` and gives live blocker #4 display/DMA/MCTF clock state.
`ddr_trace_ctrl` bit 2 is **active** on stock (`0x6`), so the quiesce path must
stop `sys_perf_log` and re-check bit 2 (as `stock_transition.sh` requires); no
quiesce writes were attempted.

## Live passive block kprobe (2026-12-22, stock N3 Enforcing)

[`n3_blk_trace.c`](../../tools/kernel/n3_blk_trace.c) is a resident GPL v2
kprobe on the exported `blk_mq_start_request` entry; it filters `mmcblk0`
whole-disk/partition requests, drops reads, and stores bounded write events
(PID, comm, op, partition, sector, bytes, `cmd_flags`, jiffies) in a 256-entry
ring printed by `/proc/n3_blk_trace`. It uses a raw spinlock in the probe
handler (PREEMPT_RT safe, no sleeping lock), never modifies requests and never
opens block devices. Host tests:
[`test_n3_blk_trace.py`](../../tools/kernel/test_n3_blk_trace.py) (source
policy, symvers policy, real N3 `0900` build/ELF, export-license check);
symvers: [`n3_blk_trace_symvers.txt`](../../tools/kernel/n3_blk_trace_symvers.txt).

Live run (**LIVE**): module 8,880 B SHA-256
`4d3a7edf0d5ff3c6372c889b84843aa8097133bdf32335829f9cf5db98dc1f85`,
carrier image `deecb8256103384f432eac32251cba615c8d57705197c665842f648786173924`,
loaded as `dji_services` under Enforcing (`insmod_rc=0`,
`n3_blk_trace 45056 0 - Live ... (O)`). A 64 KiB test file write plus `sync`
on `/data/local/tmp` (userdata `mmcblk0p22`; `mmcblk0p21` is blackbox) produced
127 ring events; e.g.:

```text
pid=10504 comm=kworker/0:2H op=1 part=21 sector=11303960 bytes=65536 cmd_flags=0x00000001 jiffies=4295316937
pid=10504 comm=kworker/0:2H op=1 part=22 sector=13224584 bytes=32768 cmd_flags=0x00000801 jiffies=4295316958
pid=10504 comm=kworker/0:2H op=1 part=22 sector=12681216 bytes=4096 cmd_flags=0x00000001 ...
```

`/sys/class/block/mmcblk0/stat` before/after showed writes completed
`139,932 -> 140,036` (+104) and sectors written `9,741,536 -> 9,745,952`
(+4,416 = 2,160 KiB) over the test window, including `sync` flush/background
writes; the ring separates them by PID/comm/op/LBA. `rmmod_rc=0` unloaded the
module (`n3_blk_trace_not_loaded`), `/proc/n3_blk_trace` disappeared, and the
test file/carrier/slice/dmslice were cleaned. Event `op` values seen included
1 (write), 2 (flush), 3 (discard); read requests were filtered out.

## Ramoops/pstore binding and persistence (2026-12-22)

Read-only `dji_services` capture (**LIVE**) on stock `0900`:

- `dmesg`: `ramoops: found existing buffer, size 16476, start 16476`;
  `found existing empty buffer`; `pstore: Registered ramoops as persistent
  store backend`; `ramoops: using 0x100000@0x3b900000, ecc: 0`;
  `pstore: Invalid compression size for deflate: 0`; at 3.219 s
  `dji_crashdump.s move /sys/fs/pstore/console-ramoops-0 to
  /blackbox/system/pstore/console-ramoops-0`. `/sys/fs/pstore` was empty after
  the stock move. `/proc/iomem` shows `Crash kernel 01e00000-029fffff` (12 MiB);
  the reserved-memory DT node `pstore@3b900000` exists; `CONFIG_PSTORE_PMSG` is
  absent (`CONFIG_PSTORE_RAM`/`CONSOLE`/`DEFLATE_COMPRESS` present).
- On the SD-OS boot after controlled `kexec -e`, `dmesg` logged
  `ramoops: found existing buffer, size 83937, start 83937` and
  `/sys/fs/pstore/console-ramoops-0` was present (83,937 B, mode `0440
  system:log`), showing the ramoops buffer/record persisted across the kexec
  transition without writing to pstore. A fresh panic-record survival test was
  not forced here; an unintended Phase 4.2 input-probe panic later produced a
  61,906 B `console-ramoops-0` record that stock `dji_crashdump` moved to
  `/blackbox/system/pstore/console-ramoops-0` without a non-zero `crash_counter`
  ([N3 display/VSync/input/DVR](../mods-and-ui/n3-display-vsync-input-dvr.md#3-passive-input_handler-observer-live-with-one-fixed-crash)).

## Controlled one-shot kexec and stock rollback (2026-12-22)

Preconditions: preflight passed 39/0/2; card `.n3-boot` was mounted read-only as
`dji_services` (unmounted and mountpoint removed afterwards) and verified:
`DISABLED` marker present (0 B); `payload.sha256` 5/5 OK with Image
`499e8c61c4f39e73d4f3bad86fe5ef0fc029aee701cbaacf8066c0f69b951e62`, DTB
`0fb1ce83…`, rootfs `c86db7a0…`, bootargs `bf4978c2…`, root_uuid
`34fcf6db…`. The staged local payload `n3-card-update2` (Image `c84c71cb…`) is
newer than the card's `.n3-boot` Image; the card's `checksums.sha256` also lists
extra files (`sd-mount`, `n3_custom_os.so`, `odji_menu`, `runtime_selinux`) not
present in `.n3-boot` (they live in N3ROOT's data tree), so only the
`payload.sha256` core set was valid on the card. The boot used the existing
working `499e8c61…` card Image; no card writes were made.

Manual launcher `/dev/n3k/launch.sh` (SHA-256 `e1b6f794…`, staged from
`/data/local/tmp` as `dji_services`) logged `verified root=/dev/block/mmcblk1p2
payload=ok`, `stock clients stopped`, `kexec payload loaded`, `executing kexec
-e`. ADB re-enumerated as `N3SDADB` with SD-OS boot_id
`197433b2-6c81-4ff2-ad49-5f4bafeefe5c` (new), `ro.boot.init_rc=/sdsvc.x`,
`ro.boot.selinux=permissive`, `getenforce=Permissive`; `/proc/cmdline` matched
the card bootargs. eMMC was absent (`f9300000.dwmmc0` and `mmcblk1` missing;
only `mmcblk0` on `f9304000.dwsd0` SD card with p1–p4), root/data/cache/
blackbox/cali/factory_data were on `mmcblk0p2` (N3ROOT), `/vendor` on
`mmcblk0p4` `ro`, media `mmcblk0p3` exFAT at `/mnt/media_rw/emulated` with
`sdcard0` symlink; `kexec_loaded`/`kexec_crash_loaded` were 0/0. dmesg logged
`N3_DJI_SD ... SWITCH_ROOT ... system=ro vendor=ro data=sd cache=sd blackbox=sd
cali=sd factory_data=sd media=N3VIDEO emmc=absent`.

Rollback: from SD OS, `/system/bin/reboot -f` printed toybox usage (no
reboot); `/system/xbin/busybox reboot -f` disconnected ADB. The unit returned
to stock with the card inserted but did not autoboot (`.n3-boot/DISABLED` and
`/data/dji/n3sd_autoboot.off` guards held). ADB was off on stock; the DUML
blackbox handler answered `--probe` (`e8`) and `foo;sh /data/dji/boot-adb.sh`
brought root ADB back (one transport error as USB re-enumerated). Final stock
state: `e3t_zv300` build `29024` slot 2 Enforcing, empty `init_rc`, boot_id
`6a5a57bb-fe7f-42de-b375-0df2aa4560ef`, `kexec_loaded=0`/crash `1`, `unrd`
`crash_counter=0`/`wipe_counter=0`/`bootrom_change_num=0`/`lk_log_num=0`,
`slot_switched` absent, active slots 0/1, `/vendor` `ro` on `mmcblk0p16` with
14 entries, no dmslice/staged image/test file/`/dev/n3k`, `sdcard0` not mounted;
host route re-added, TCP 4444 refused; final preflight 39/0/2. The test log
`/data/dji/n3sd_boot.log` was removed.

## N3 1300 raw-card verification and one-shot SD-OS kexec/rollback (2026-12-25)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`, stock build `38448`, slot 2, Enforcing, root ADB `u:r:su:s0`; pre-kexec boot_id `cf7f3798-2d5c-4b2b-bf97-0c9b2cf9e77f`; final boot_id `6b0a00e8-8eae-4ddc-a6f5-0ff773d84c4e` |
| Method | **LIVE** read-only raw ext4 verification of on-card `.n3-boot` over root-ADB block reads (mount was denied), controlled `kexec -c -l`/`-u`/`-e` of the working card payload staged to `/data/local/odji/n3boot`, SD-OS boot inspection and `busybox reboot -f` rollback with DCS root recovery; no flash/card payload writes |
| Evidence | `/home/lenny/.opendji-safe/n3-live3-20261225/` (`24-sd-ext4-raw-root.txt`, `25-sd-card-raw-preflight.txt`, `sd-card-raw/`, `sd-os-kexec-01-preflight-loadonly.txt` through `sd-os-kexec-07-final-services.txt`, `26-sd-card-raw-post-kexec-verify.txt`) |

**Raw ext4 card gate.** On stock N3 `1300`/38448, `mount -t ext4 -o ro
/dev/block/mmcblk1p2 ...` was denied for both `dji_services` and `su`.
Root-ADB (`su:s0`) raw block reads from `/dev/block/mmcblk1p2` worked, so a
read-only ext4 parser (`adb exec-out dd`) materialized `.n3-boot` offline
without mounting or writing the card. It verified `DISABLED` (0 B),
`payload.sha256` 5/5 (`Image` 29,839,360 B SHA-256
`499e8c61c4f39e73d4f3bad86fe5ef0fc029aee701cbaacf8066c0f69b951e62`,
`retail-ram.dtb` `0fb1ce83…`, `rootfs.cpio.gz` `c86db7a0…`, `bootargs`
`bf4978c2…`, `root_uuid` `34fcf6db…`), and matching `manifest.json` /
`checksums.sha256`; the data-tree `runtime_selinux` files also matched their
listed hashes. `python3 tools/kernel/n3_sdos_preflight.py --card-root
<materialized-n3boot>` reported **3 passed, 0 failed, 0 warnings**
(`card_autoboot_disabled`, `card_payload_hashes`, `card_bootargs_initrc`). The
working `499e8c61…` payload was staged to `/data/local/odji/n3boot` from these
raw bytes; the newer host-staged payload (`c84c71cb…`) remains undeployed.

**Load-only gate and SD-OS boot.** Stock preconditions: build `38448`, slot 2,
Enforcing, `init_rc` empty, `kexec_loaded=0`/`kexec_crash_loaded=1`/
`kexec_load_disabled=0`, crash region `01e00000-029fffff`, `/vendor` ro 29
entries, slot 2 active with EXT_CSD `PARTITION_CONFIG=0x50`, card partitions
unmounted, and `pwm1` absent. Via a temporary `dji_services` shell,
`kexec -c -l Image --dtb=retail-ram.dtb --initrd=rootfs.cpio.gz
--append="$(cat bootargs)" --mem-min=0x5000000 --mem-max=0x1dffffff` returned
rc 0 with `kexec_loaded` 0→1 and crash slot staying 1; `kexec -c -u` returned
1→0. After reloading, `kexec -c -e` returned no error and the unit entered the
SD OS in ~9 s as `N3SDADB` (transport 27), boot_id
`1118694d-4a70-42ed-82b8-be5be17fa038`, build `29024`, `Permissive`,
`init_rc=/sdsvc.x`, kernel `5.4.123-rt59-g9f5c230d0af7-ab29024`; `/proc/cmdline`
matched the card bootargs. eMMC was absent (only `mmcblk0` on `f9304000.dwsd0`
with p1–p4); `mmcblk0p2` mounted as `/` ro and `/data`, `/cache`, `/blackbox`,
`/cali`, `/factory_data` rw, `/vendor` p4 ro, media p3 exFAT on
`/mnt/media_rw/emulated`. `/sys/fs/pstore/console-ramoops-0` (47,472 B) was
preserved; `kexec_loaded`/`kexec_crash_loaded` were 0/0; `pwm1` was absent
(no buzzer); dmesg logged `N3_DJI_SD ... SWITCH_ROOT ... emmc=absent` and
`N3DM_FAILED` (recorded).

**Rollback and final stock state.** From SD OS, `/system/xbin/busybox reboot -f`
returned stock; ADB was off, and the DCS tar fallback (`odji_sw3.tar`) restored
root ADB after ~75 s. Final stock state: build `38448`, slot 2, boot_id
`6b0a00e8-8eae-4ddc-a6f5-0ff773d84c4e`, Enforcing, `init_rc` empty,
`kexec_loaded=0`/crash 1/disabled 0, `/vendor` ro 29 entries (`build.prop`
`4169a1c4…`, `default.prop` `faf80fc5…`), radio `2ca3:1020` 5000M product C5,
slot 2 active with EXT_CSD `0x50`, `crash_counter=0`/`wipe_counter=0`/
`bootrom_change_num=0`/`lk_log_num=0`, `slot_switched` absent, 0 hooks, no
DCS/stage files, `pwm1` absent and mute loop alive. Post-rollback raw card
verification repeated `DISABLED` present and payload 5/5 unchanged. Because
SD-OS mounted N3ROOT `/data` rw, its data-tree logs/state may have been
updated by the boot; the boot payload itself did not drift. Active
`za530_lite` CP-NVRAM ended at md5 `6dfec10e4246339b959ffb2a8fd399b0`
(pulled as `cali_cp_nvram_final_za530.bin`; inactive `nvram_wa020` remains
`1b66394c…`). Cold-boot stress, kill/cancel and card-absent/restore gates
remain open, as does deploying or retiring the newer `c84c71cb…` payload.

## Remaining Phase 4.1/4.2 work

- Raw LCDC/VOP register reads and any hardware-quiesce writes remain
  **HYPOTHESIS**: the live probe measured clock-gate state, DMA/ddr_trace
  registers and `ddr_trace_ctrl` bit 2 (`0x6`) without touching VOP registers;
  a quiesce sequence must stop display/camera/radio clients (and `sys_perf_log`
  for DDR trace bit 2), re-check the measured state, then be tested with
  watchdog/rollback before use.
- A fresh ramoops panic record survival test was observed indirectly after the
  Phase 4.2 input-probe crash (61,906 B record saved by kpanic and moved to
  `/blackbox/system/pstore/console-ramoops-0`; `crash_counter=0`); do not force
  further abnormal boots because repeated resets risk LK slot fallback.
- On-card `.n3-boot` payload/checksum drift: the card holds the working
  `499e8c61…` Image with matching core `payload.sha256`; on 2026-12-25 it was
  verified intact by raw ext4 read (pre/post kexec) despite mount denial, and
  the one-shot SD-OS kexec on stock 1300/38448 booted and rolled back cleanly
  (above). The newer `n3-card-update2` build (`c84c71cb…`) remains staged on
  the host only; decide whether to deploy it (card writes with backups) or
  keep `499e8c61…` for Phase 4.2 display/input/DVR work.
- Phase 4.2/4.3 remain: userspace display/input/PWM/DVR tests, read-only
  `dji_display_*`/input-handler probes, codec/ION ABI, OTG/VBUS and built-in USB
  driver tests.
