# `tools/kernel/` — offline kernel ABI and artifact checks

Offline-only, read-only host utilities for raw ARM64 kernel images and
`kheaders.ko`. They never call ADB, USB or device interfaces, and no firmware
images or keys are committed. Pass artifact paths explicitly; the tests read
the optional environment variables below and skip real-artifact cases when the
artifacts are absent.

| Helper | Purpose | Tests | Finding |
|---|---|---|---|
| [`kernel_exports.py`](kernel_exports.py) | Parse `__ksymtab`/`__ksymtab_gpl` (absolute-pointer and PREL32 layouts), extract `kheaders.ko` vermagic/config and emit deterministic normalized export matrices/comparisons | [`test_kernel_exports.py`](test_kernel_exports.py): `OPENDJI_SAFE_ROOT`, `OPENDJI_ARCHIVE_ARTIFACTS` | [Kernel export matrix](../../findings/root-and-security/kernel-export-matrix.md) |
| [`build_kernel_module.py`](build_kernel_module.py), [`minimal_module.c`](minimal_module.c) | Extract real headers from `kheaders.ko`, compile/link a minimal GPL v2 module with `clang --target=aarch64-linux-gnu` and `ld.lld`, verify `struct module`, sections and vermagic | [`test_build_kernel_module.py`](test_build_kernel_module.py): `OPENDJI_KHEADERS`, `OPENDJI_KHEADERS_N3_0900`, `_N3_1000`, `_N3_1100`, `_N3_1300`, `_G3_1400`, `_G3_1600` | [Kernel module build chain](../../findings/root-and-security/kernel-module-build-chain.md) |
| [`dji_config_matrix.py`](dji_config_matrix.py) | Read `kheaders.ko` configuration matrix and kallsyms/export presence for DJI kernel options | [`test_dji_config_matrix.py`](test_dji_config_matrix.py) | [DJI kernel subsystems](../../findings/root-and-security/dji-kernel-subsystems.md) |
| [`g3_storage_check.py`](g3_storage_check.py) | Read-only ext4 geometry/bitmap and 124 MiB slice inspection for G3 vendor images | [`test_g3_storage_check.py`](test_g3_storage_check.py) (`mke2fs` for one fixture test) | [G3 storage/init offline](../../findings/firmware/g3-storage-init-offline.md) |
| [`n3_probe_baseline.py`](n3_probe_baseline.py), [`n3_probe_baseline.h`](n3_probe_baseline.h), [`n3_probe_symvers.txt`](n3_probe_symvers.txt) | Verify the N3 `0900` image/kheaders/FDT baseline, prove `sdhci_dji_ops+0xC8 == dji_save_tuning`, emit the numeric header and Module.symvers-style export policy | [`test_n3_ro_probe.py`](test_n3_ro_probe.py) (`OPENDJI_SAFE_ROOT`, `OPENDJI_ARCHIVE_ARTIFACTS`) | [N3 SD-OS probe](../../findings/firmware/n3-sdos-probe.md) |
| [`n3_ro_probe.c`](n3_ro_probe.c) | One-shot GPL v2 read-only N3 SD-OS diagnostic module: transient kprobe lookup + `probe_kernel_read` on `sdhci_dji_ops+0xC8`, fixed runtime-PM-guarded DMAC/DDR-trace MMIO reads, LCDC/MCTF clock-gate inspection; no MMIO writes and no resident module | [`test_n3_ro_probe.py`](test_n3_ro_probe.py): source policy, committed baseline, real N3 `0900` kheaders build/ELF | [N3 SD-OS probe](../../findings/firmware/n3-sdos-probe.md) |
| [`n3_blk_trace.c`](n3_blk_trace.c), [`n3_blk_trace_symvers.txt`](n3_blk_trace_symvers.txt) | Passive GPL v2 `blk_mq_start_request` kprobe for PID/comm/op/LBA/bytes attribution of `mmcblk0` writes via a bounded ring and `/proc/n3_blk_trace`; raw spinlock (PREEMPT_RT safe), no request/block-device writes | [`test_n3_blk_trace.py`](test_n3_blk_trace.py): source policy, symvers, real N3 `0900` build/ELF and export-license checks | [N3 SD-OS probe](../../findings/firmware/n3-sdos-probe.md) |
| [`n3_vsync_probe.c`](n3_vsync_probe.c), [`n3_vsync_probe_symvers.txt`](n3_vsync_probe_symvers.txt) | Passive GPL v2 kprobes on the exported VOP VSync/TE-in/config IRQ handlers with monotonic nanosecond ring and `/proc/n3_vsync_probe`; no `dji_display_*` mutator or MMIO access | [`test_n3_vsync_probe.py`](test_n3_vsync_probe.py): source policy, symvers, export address/license check, real N3 `0900` build/ELF | [N3 display/VSync/input/DVR](../../findings/mods-and-ui/n3-display-vsync-input-dvr.md) |
| [`n3_input_probe.c`](n3_input_probe.c), [`n3_input_probe_symvers.txt`](n3_input_probe_symvers.txt) | Passive GPL v2 `input_handler` observer for `gpio_keys`/`omc_keys` EV_KEY events, with EV_KEY id_table, no filter/grab/inject and `/proc/n3_input_probe` | [`test_n3_input_probe.py`](test_n3_input_probe.py): source policy incl. id_table, symvers, export-license check, real N3 `0900` build/ELF | [N3 display/VSync/input/DVR](../../findings/mods-and-ui/n3-display-vsync-input-dvr.md) |
| [`n3_sdos_preflight.py`](n3_sdos_preflight.py) | Read-only preflight gates for N3 SD-OS `kexec`: backup verify/metadata, payload hashes/manifest/witness, optional card-root marker, optional read-only ADB stock state (`unrd`/slots/vendor/SD partitions) | [`test_n3_sdos_preflight.py`](test_n3_sdos_preflight.py) | [N3 SD-OS bring-up gates](../../docs/guides/n3-sdos-bringup-gates.md) |

Run the offline test suite:

```sh
python3 tools/kernel/kernel_exports.py --self-test
python3 -m unittest discover -s tools/kernel -p 'test_*.py' -v
```

Real-artifact tests are opt-in. For example, to run the export tests against
local archives:

```sh
OPENDJI_SAFE_ROOT=~/.opendji-safe \
OPENDJI_ARCHIVE_ARTIFACTS=opendji-archive/artifacts \
python3 -m unittest tools/kernel/test_kernel_exports.py -v
```

The module build-chain tests also need `clang`, `ld.lld` and `readelf` or
`llvm-readelf`. This directory remains host-only; the built GPL v2 no-op was
separately live-loaded/unloaded on N3 `0900` Enforcing (2026-12-22, see
[n3_selinux hardening](../../findings/root-and-security/n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22)),
while G3 loading and device-side symbol resolution remain untested.

The N3 probe baseline can be regenerated and the module built offline (no
device or network access):

```sh
python3 tools/kernel/n3_probe_baseline.py \
  --image <stock-N3-0900-Image> --kheaders <N3-0900-kheaders.ko> \
  --fdt <stock-N3-0900-fdt_sys.bin>
python3 tools/kernel/build_kernel_module.py \
  --kheaders <N3-0900-kheaders.ko> --source tools/kernel/n3_ro_probe.c \
  --module-name n3_ro_probe --symvers tools/kernel/n3_probe_symvers.txt \
  --out <local>/n3_ro_probe.ko
```

`n3_sdos_preflight.py` is the only helper here with an opt-in read-only ADB
path (`--live`); it never writes the device, runs `kexec`/`reboot`, loads a
module or mounts a card partition. Live loads of `n3_ro_probe.ko` and
`n3_blk_trace.ko`, the ramoops/pstore check and the controlled one-shot SD-OS
`kexec -e`/stock rollback are recorded in
[N3 SD-OS probe](../../findings/firmware/n3-sdos-probe.md).

The passive block kprobe builds and resolves against its own N3 `0900` export
policy:

```sh
python3 tools/kernel/build_kernel_module.py \
  --kheaders <N3-0900-kheaders.ko> --source tools/kernel/n3_blk_trace.c \
  --module-name n3_blk_trace --symvers tools/kernel/n3_blk_trace_symvers.txt \
  --out <local>/n3_blk_trace.ko
```

The passive Phase 5 USB/SPI/GPIO/VSync observer uses its own N3 `0900` export
policy (GPL v2, 9 required probes + 5 best-effort module-local SPI probes, no
target calls or hardware writes):

```sh
python3 tools/kernel/build_kernel_module.py \
  --kheaders <N3-0900-kheaders.ko> --source tools/kernel/n3_usb_spi_trace.c \
  --module-name n3_usb_spi_trace --symvers tools/kernel/n3_usb_spi_trace_symvers.txt \
  --out <local>/n3_usb_spi_trace.ko
python3 -m unittest tools/kernel/test_n3_usb_spi_trace.py -v
```

Live load/read/unload results are recorded in the
[N3 SDR baseline](../../findings/sdr/n3-sdr-baseline.md).
