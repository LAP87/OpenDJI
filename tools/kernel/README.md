# `tools/kernel/` — offline kernel ABI and artifact checks

Offline-only, read-only host utilities for raw ARM64 kernel images and
`kheaders.ko`. They never call ADB, USB or device interfaces, and no firmware
images or keys are committed. Pass artifact paths explicitly; the tests read
the optional environment variables below and skip real-artifact cases when the
artifacts are absent.

| Helper | Purpose | Tests | Finding |
|---|---|---|---|
| [`kernel_exports.py`](kernel_exports.py) | Parse `__ksymtab`/`__ksymtab_gpl` (absolute-pointer and PREL32 layouts), extract `kheaders.ko` vermagic/config and emit deterministic normalized export matrices/comparisons | [`test_kernel_exports.py`](test_kernel_exports.py): `OPENDJI_SAFE_ROOT`, `OPENDJI_ARCHIVE_ARTIFACTS` | [Kernel export matrix](../../findings/root-and-security/kernel-export-matrix.md) |
| [`build_kernel_module.py`](build_kernel_module.py), [`minimal_module.c`](minimal_module.c) | Extract real headers from `kheaders.ko`, compile/link a minimal GPL v2 module with `clang --target=aarch64-linux-gnu` and `ld.lld`, verify `struct module`, sections and vermagic | [`test_build_kernel_module.py`](test_build_kernel_module.py): `OPENDJI_KHEADERS`, `OPENDJI_KHEADERS_N3_0900`, `_N3_1000`, `_G3_1400`, `_G3_1600` | [Kernel module build chain](../../findings/root-and-security/kernel-module-build-chain.md) |
| [`dji_config_matrix.py`](dji_config_matrix.py) | Read `kheaders.ko` configuration matrix and kallsyms/export presence for DJI kernel options | [`test_dji_config_matrix.py`](test_dji_config_matrix.py) | [DJI kernel subsystems](../../findings/root-and-security/dji-kernel-subsystems.md) |
| [`g3_storage_check.py`](g3_storage_check.py) | Read-only ext4 geometry/bitmap and 124 MiB slice inspection for G3 vendor images | [`test_g3_storage_check.py`](test_g3_storage_check.py) (`mke2fs` for one fixture test) | [G3 storage/init offline](../../findings/firmware/g3-storage-init-offline.md) |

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
