# Kernel module build chain from kheaders.ko

[Boot and recovery research](README.md) · [Runtime permissive surface](runtime-permissive-surface.md)

| Field | Value |
|---|---|
| Device / firmware | N3 `ZV300` (`0900`, `1000`); G3 `ZV902` (`1400`, `1600`) |
| Date | 2026-12-22 (offline/host); 2026-12-23/24 (G3 `1600`/`1400` probe/toggle load updates) |
| Method | Host-only offline extraction, compilation and ELF verification of the recorded `kheaders.ko` artifacts; live N3 `0900` no-op load/unload is cited from [n3_selinux hardening](n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22), and the G3 `1600`/`1400` probe/one-shot load evidence from [Phase 6 §7/§9/§10](phase6-offline-targets.md) |
| Evidence | **REPLAY/STATIC** host build from recorded firmware artifacts; **LIVE** N3 `0900` GPL v2 no-op load/unload (2026-12-22), G3 `1600` GPL v2 `opendji_probe.ko` load/unload (2026-12-23, [Phase 6 §7](phase6-offline-targets.md)), G3 `1600` one-shot toggle module load (2026-12-24, [Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24)) and G3 `1400` one-shot toggle module load (2026-12-24, [Phase 6 §10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)) |
| Tools | Python 3.14.9 stdlib; clang 23.1.7 (`--target=aarch64-linux-gnu`); ld.lld 23.1.7; llvm-readelf and GNU readelf 2.47 |

## Summary

- `tools/kernel/build_kernel_module.py` extracts the XZ-compressed tar archive
  embedded in `kheaders.ko`, builds a minimal GPL v2 module against the real
  extracted `include/linux/module.h` and `struct module`, and verifies the ELF
  with `llvm-readelf`/`readelf` (or the selected readelf tool).
- All four target header archives compiled and verified on the host. The
  compiler-derived `struct module` is `0x380` bytes with `name` at `0x18`,
  `init` at `0x188` and `exit` at `0x330` on every target; this matches the
  target `kheaders.ko` `.gnu.linkonce.this_module` size/relocations and the
  stock modules in the same trees.
- Each built module has the exact target vermagic in `.modinfo`, the arm64
  loader placeholder sections `.plt`, `.init.plt` and `.text.ftrace_trampoline`
  as `NOBITS`/`WA`/size 1/alignment 1, and zero undefined symbols. No target
  kernel source tree, `Module.symvers` or device is required for the default
  no-op fixture.
- On N3 `0900`/29024 (2026-12-22) the built GPL v2 no-op loaded and unloaded
  cleanly as `dji_services` under stock Enforcing from a `system_file`-labelled
  ext4 image mapped via `dmslice` (`/proc/modules` `Live`, then clean `rmmod`);
  loading the same file from tmpfs or `/data/local/odji` was denied
  `module_load` with `permissive=0`. On G3 `1600` the real-header GPL v2
  `opendji_probe.ko` loaded/unloaded from a `system_file`-labelled ext4 carrier
  under stock Enforcing on 2026-12-23 ([Phase 6 §7](phase6-offline-targets.md)),
  and the target `ab38460` one-shot modules loaded on 2026-12-24 ([Phase 6
  §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24));
  the target `ab32055` one-shot modules loaded on stock slot-2 G3 `1400` on
  2026-12-24 ([Phase 6 §10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).
  Non-trivial symbol/API use remains untested.

## Extracted headers and target facts

`kheaders.ko` is an ELF64 AArch64 relocatable object; the XZ stream begins with
`\xfd7zXZ\x00` at file offset `0xfc` in `.rodata` and ends at the end of that
section (no trailing bytes):

| Target | Build | `.rodata` XZ bytes | Tar entries | Extracted files | Escaping symlink |
|---|---:|---:|---:|---:|---|
| N3 `0900` | 29024 | 3,757,520 | 8,878 | 7,427 | 1 skipped |
| N3 `1000` | 32056 | 3,757,172 | 8,878 | 7,427 | 1 skipped |
| G3 `1400` | 32055 | 3,758,408 | 8,879 | 7,429 | 1 skipped |
| G3 `1600` | 38460 | 3,758,664 | 8,879 | 7,429 | 1 skipped |

The archive unpacks to 36,024,320 bytes in each case. The skipped entry is the
same in all four archives:
`./include/perf_trace/perf_trace_kernel.h` is a symlink to
`../../../../hardware/dji/common/perf_trace/kernel/inc/perf_trace_kernel.h`,
which escapes the archive root and is not materialised by the extractor. The
other symlink, `include/dt-bindings/input/linux-event-codes.h`, points inside
the archive and extracts normally. The archive contains no `Module.symvers`,
`.config`, `auto.conf` or `scripts/` directory.

Key header SHA-256 values (**STATIC/REPLAY**, extracted from the four
`kheaders.ko` files):

| Header | N3 `0900` | N3 `1000` | G3 `1400` | G3 `1600` |
|---|---|---|---|---|
| `include/linux/module.h` | `19c13f5f…` | `19c13f5f…` | `19c13f5f…` | `19c13f5f…` |
| `include/linux/vermagic.h` | `851f8208…` | `851f8208…` | `851f8208…` | `851f8208…` |
| `arch/arm64/include/asm/module.h` | `55218e04…` | `55218e04…` | `55218e04…` | `55218e04…` |
| `include/generated/autoconf.h` | `67e1eb21…` | `67e1eb21…` | `1f9b97ae…` | `1f9b97ae…` |
| `include/generated/utsrelease.h` | `bb18b8fc…` | `c058a5a4…` | `199ca8e9…` | `693dbd61…` |

Full `include/linux/module.h` digest for all four:
`19c13f5fd89b738b9a6bbafb8aebdae7aa1cc869739189844daeedd22013ee7b`.
`include/linux/vermagic.h` is
`851f8208c195a353878c9243614ce087d8cfc63008eca72ccedec74fb7adcd34`;
`arch/arm64/include/asm/module.h` is
`55218e043d983b8c4da28f20a914a8d7677557660fbff45794a2d7d862dc0be0`.
The embedded config defines `CONFIG_MODULES=1`, `CONFIG_MODULE_UNLOAD=1`,
`CONFIG_SMP=1`, `CONFIG_PREEMPT_RT=1`, `CONFIG_ARM64_MODULE_PLTS=1`,
`CONFIG_MODULES_TREE_LOOKUP=1` and `CONFIG_STACKPROTECTOR_STRONG=1`; it does
not define `CONFIG_MODVERSIONS`, `CONFIG_MODULE_SIG` or
`CONFIG_MODULE_SIG_FORCE` on any of the four builds.

`include/generated/compile.h` records the target kernel compiler as
`real-aarch64-linux-android-gcc (GCC) 4.9.x 20150123 (prerelease)` with GNU ld
2.27; the new build chain uses clang 23 instead and still reproduces the target
ELF layout for these headers.

## Real `struct module` layout

A layout probe is compiled with the same target flags and real extracted
`include/linux/module.h`; symbol sizes in the probe object encode
`sizeof`, `__alignof__` and `__builtin_offsetof` values. Results are identical
on N3 `0900`, N3 `1000`, G3 `1400` and G3 `1600` (**REPLAY**):

| Field | Offset / value |
|---|---|
| `sizeof(struct module)` | `0x380` (896) |
| alignment | `64` |
| `state` | `0x0` |
| `list` | `0x8` |
| `name` (56 bytes) | `0x18` |
| `init` | `0x188` |
| `core_layout` | `0x1c0` |
| `init_layout` | `0x210` |
| `arch` | `0x260` |
| `exit` | `0x330` |

Independent target checks agree (**STATIC**):

| Artifact | `.gnu.linkonce.this_module` | `init` reloc | `exit` reloc | Name offset |
|---|---|---|---|---|
| N3 `0900`, `1000`, G3 `1400`, `1600` `kheaders.ko` | `PROGBITS`, `WA`, size `0x380`, align 64 | `0x188` → `init_module` | `0x330` → `cleanup_module` | `0x18` |
| N3 `0900` `leds-pwm.ko`, N3 `1000` `leds-pwm.ko` | `PROGBITS`, `WA`, size `0x380`, align 64 | `0x188` | `0x330` | `0x18` |
| G3 `1400` `as7341.ko`, G3 `1600` `as7341.ko` | `PROGBITS`, `WA`, size `0x380`, align 64 | `0x188` | `0x330` | `0x18` |

Stock modules in the same trees also carry `.note.Linux`, `.modinfo` with
build-specific vermagic, and the three `NOBITS`/`WA`/size 1/alignment 1
placeholder sections; none of the inspected stock modules has a `__versions`
or module-signature section.

## Build chain

Implementation: [build_kernel_module.py](../../tools/kernel/build_kernel_module.py),
fixture [minimal_module.c](../../tools/kernel/minimal_module.c), tests
[test_build_kernel_module.py](../../tools/kernel/test_build_kernel_module.py).

1. **Extract** the `.rodata` section containing the XZ magic with Python
   `lzma`/`tarfile`; reject traversal paths and escaping symlinks; verify the
   required headers exist and `include/linux/module.h` defines
   `struct module`.
2. **Generate kbuild-modpost equivalent `.mod.c`** using the extracted real
   headers:
   - `BUILD_SALT` from `include/linux/build-salt.h` (creates `.note.Linux`);
   - `MODULE_INFO(vermagic, VERMAGIC_STRING)` from
     `include/linux/vermagic.h` + `include/generated/utsrelease.h` +
     `include/generated/autoconf.h`;
   - `MODULE_INFO(name, KBUILD_MODNAME)`;
   - `__visible struct module __this_module __section(.gnu.linkonce.this_module)`
     with `.name`, `.init = init_module`, `.exit = cleanup_module` (under
     `CONFIG_MODULE_UNLOAD`) and `.arch = MODULE_ARCH_INIT`;
   - `MODULE_INFO(depends, "")`.
3. **Compile the fixture** (real includes, no handcrafted struct):

   ```c
   #include <linux/module.h>
   #include <linux/init.h>
   static int __used noinline opendji_probe_helper(void) { return 0; }
   static int __init opendji_probe_init(void) { return opendji_probe_helper(); }
   static void __exit opendji_probe_exit(void) { }
   module_init(opendji_probe_init);
   module_exit(opendji_probe_exit);
   MODULE_LICENSE("GPL v2");
   ```

4. **Exact clang invocation** used for the fixture, wrapper and layout probe
   (paths abbreviated; `clang -print-resource-dir` supplied the builtin
   `include` directory):

   ```sh
   clang --target=aarch64-linux-gnu -nostdinc \
     -isystem <clang-resource>/include \
     -D__KERNEL__ -DMODULE \
     -DKBUILD_MODNAME="opendji_probe" -DKBUILD_BASENAME="opendji_probe" \
     -include <headers>/include/linux/kconfig.h \
     -I<headers>/arch/arm64/include \
     -I<headers>/arch/arm64/include/generated \
     -I<headers>/include \
     -I<headers>/arch/arm64/include/uapi \
     -I<headers>/arch/arm64/include/generated/uapi \
     -I<headers>/include/uapi \
     -I<headers>/include/generated/uapi \
     -std=gnu89 -O2 -fno-strict-aliasing -fno-common -fno-builtin \
     -fshort-wchar -fno-PIE -fno-pic -mgeneral-regs-only -ffixed-x18 \
     -mstrict-align -mcmodel=small -mno-outline-atomics \
     -fstack-protector-strong -fno-asynchronous-unwind-tables \
     -fno-unwind-tables -fno-addrsig -Wno-pointer-sign \
     -c <source.c> -o <source.o>
   ```

   The include path order mirrors the kernel build: arch headers, arch
   generated headers, kernel headers, arch uapi, arch generated uapi, kernel
   uapi, generated uapi, with `include/linux/kconfig.h` force-included.

5. **Link** the fixture object and `.mod.o` as a relocatable module with
   `ld.lld -r -T <arm64_module.lds>`:

   ```ld
   SECTIONS {
       .plt (NOLOAD) : { BYTE(0) }
       .init.plt (NOLOAD) : { BYTE(0) }
       .text.ftrace_trampoline (NOLOAD) : { BYTE(0) }
   }
   ```

   lld creates the three placeholder sections, but emits `.plt` with
   alignment 16 and only `SHF_ALLOC`. The script rewrites those three section
   headers in place to match stock target modules: `SHT_NOBITS`,
   `SHF_ALLOC|SHF_WRITE`, size 1, alignment 1. This avoids depending on
   `llvm-objcopy`/GNU `objcopy`.

## Verification

Command:

```sh
python3 tools/kernel/build_kernel_module.py \
  --kheaders <target>/lib/modules/kheaders.ko \
  --out <out>/<target>.ko
```

`--vermagic <string>` may be supplied as an explicit assertion; if omitted the
script derives the expected string from `kheaders.ko` `.modinfo` and also
compiles the real `vermagic.h` expression. A mismatch between `--vermagic`,
the target `.modinfo` and the built `.modinfo` fails the run.

| Target | Build | Asserted / built `.modinfo` vermagic | Build result |
|---|---:|---|---|
| N3 `0900` | 29024 | `5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64` | pass |
| N3 `1000` | 32056 | `5.4.123-rt59-g9f5c230d0af7-ab32056 SMP preempt_rt mod_unload aarch64` | pass |
| G3 `1400` | 32055 | `5.4.123-rt59-g9f5c230d0af7-ab32055 SMP preempt_rt mod_unload aarch64` | pass |
| G3 `1600` | 38460 | `5.4.123-rt59-g4d0cc6697013-ab38460 SMP preempt_rt mod_unload aarch64` | pass |

Representative N3 `0900` ELF verification (the same checks passed on all four
targets; the N3 `0900` run was also verified with GNU `readelf` 2.47):

```text
$ llvm-readelf -h out-n3-0900.ko
  Class:                             ELF64
  Data:                              2's complement, little endian
  Type:                              REL (Relocatable file)
  Machine:                           AArch64
  Flags:                             0x0

$ llvm-readelf -S -W out-n3-0900.ko | grep ...
  [ 1] .plt              NOBITS   ... 000001 00  WA  0   0  1
  [ 2] .init.plt         NOBITS   ... 000001 00  WA  0   0  1
  [ 3] .text.ftrace_trampoline NOBITS ... 000001 00 WA 0 0 1
  [ 4] .text             PROGBITS ... 000008 00  AX  0   0  4
  [ 5] .init.text        PROGBITS ... 000008 00  AX  0   0  4
  [ 6] .exit.text        PROGBITS ... 000004 00  AX  0   0  4
  [ 7] .modinfo          PROGBITS ... 0000be 00   A  0   0  1
  [ 9] .note.Linux       NOTE     ... 000018 00   A  0   0  4
  [10] .gnu.linkonce.this_module PROGBITS ... 000380 00 WA 0 0 64
  [11] .rela.gnu.linkonce.this_module RELA ... 000030 18 I 13 10 8

$ llvm-readelf -p .modinfo out-n3-0900.ko
  [     0] license=GPL v2
  [     f] author=OpenDJI
  [    1e] description=Minimal kheaders module build-chain probe
  [    54] vermagic=5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64
  [    a2] name=opendji_probe
  [    b5] depends=

$ llvm-readelf -r out-n3-0900.ko
Relocation section '.rela.gnu.linkonce.this_module' contains 2 entries:
0000000000000188  ... R_AARCH64_ABS64 ... init_module + 0
0000000000000330  ... R_AARCH64_ABS64 ... cleanup_module + 0

$ llvm-readelf -s -W out-n3-0900.ko | grep ...
  29: 0000000000000000   896 OBJECT  GLOBAL DEFAULT    10 __this_module
  (no non-null UND symbols)
```

The script also asserts that `.gnu.linkonce.this_module` is `PROGBITS`/`WA`
with size `0x380`, alignment 64, contains the module name at `0x18`, and that
`__this_module` is a defined `OBJECT` of size `0x380`; it checks `readelf`
header, section, relocation, `.modinfo` and symbol output against the internal
ELF view.

Host tests:

```sh
OPENDJI_KHEADERS_N3_0900=<path> \
OPENDJI_KHEADERS_N3_1000=<path> \
OPENDJI_KHEADERS_G3_1400=<path> \
OPENDJI_KHEADERS_G3_1600=<path> \
python3 -m unittest discover -s tools/kernel -p 'test_build_kernel_module.py' -v
```

Result: `Ran 7 tests ... OK` with all four real targets configured: one real
build test (four sub-tests), synthetic end-to-end build, escaping-symlink
handling, vermagic mismatch, missing XZ magic, missing file and
undefined-symbol policy tests. Without the artifact environment variables the
real test is skipped and the six synthetic/negative tests pass; the synthetic
test constructs a self-consistent `kheaders.ko` and header tree so the
extraction/build/readelf path is exercised in CI without vendor artifacts.

## Symbols, GPL licensing and Module.symvers

- The default fixture defines `init_module`, `cleanup_module`,
  `opendji_probe_helper` and `__this_module` and has **zero undefined
  symbols**. It calls no kernel function, so no export resolution or CRC is
  needed.
- `kheaders.ko` contains no `Module.symvers` and no `.config`; the embedded
  configs have no `CONFIG_MODVERSIONS` or `CONFIG_MODULE_SIG`. Stock target
  modules accordingly have no `__versions`/CRC section or signature section.
  kbuild's `modpost` normally resolves undefined symbols against a kernel's
  `Module.symvers`/vmlinux export table and emits `__versions` only when
  `CONFIG_MODVERSIONS=1`.
- The script reports undefined symbols. For a custom `--source` using kernel
  symbols, it requires either `--symvers <Module.symvers-style file>` (checking
  presence and rejecting a GPL-only `EXPORT_SYMBOL_GPL` export with a
  non-GPL-compatible license) or explicit `--allow-undefined`. The latter
  leaves resolution to the target loader; verify symbols against the target
  vmlinux `__ksymtab`/`__ksymtab_gpl` or a build `Module.symvers` before
  relying on them. GPL v2 is GPL-compatible; a module using namespaced exports
  must also declare `MODULE_IMPORT_NS(...)` (for example the existing helper's
  `VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver` for
  `kernel_write`).

## Relation to `n3_selinux_mod.c`

[n3_selinux_mod.c](../../tools/root/n3_selinux_mod.c) builds without kernel
headers using a handcrafted `struct module_blob`:

| Aspect | `n3_selinux_mod.c` freestanding blob | New kheaders chain |
|---|---|---|
| Layout source | Hardcoded N3 offsets (`0x380`, name `0x18`, init `0x188`, exit `0x330`) and `_Static_assert`s | Real extracted `include/linux/module.h`/config headers; layout probe compares against target `kheaders.ko` |
| `__this_module` | Handwritten blob in `.gnu.linkonce.this_module`, aligned 64 | Real `struct module __this_module` in `.gnu.linkonce.this_module`, aligned 64 |
| `.modinfo` | Handwritten `license=MIT`, `name`, `depends=`, `import_ns=VFS_internal…`, `vermagic=` macro | kbuild-style `.mod.c`: `license=GPL v2` from fixture, `name`, `depends=`, `vermagic=VERMAGIC_STRING` from generated headers, `BUILD_SALT` |
| Required sections | Inline asm `.section .plt/.init.plt/.text.ftrace_trampoline,"aw",@nobits` | arm64 module linker script placeholders normalised to the same stock `NOBITS/WA/size 1/align 1` metadata |
| Compile/link | Single clang object; freestanding flags, no link step | clang target compile + `ld.lld -r` of module object and `.mod.o` |
| Symbols | Calls six exported kernel file/credential functions; relies on `import_ns` for `kernel_write`; returns `-ECANCELED` from init | Default fixture calls nothing; zero undefined symbols; GPL v2 license; returns `0` from init (no-op, resident if loaded) |

The real-header build confirms the freestanding blob's N3 constants
(`0x380`/`0x18`/`0x188`/`0x330`) and required section metadata are not
N3-specific accidents: the same layout and sections reproduce from the N3
`0900`/`1000` and G3 `1400`/`1600` headers. The new chain is reusable for a
real module that calls kernel APIs, but such a module still needs symbol/GPL/
namespace verification and a live load test; the no-op fixture deliberately
does not exercise those paths. The Phase 4.1 read-only N3 probe
([`n3_ro_probe.c`](../../tools/kernel/n3_ro_probe.c),
[N3 SD-OS probe](../firmware/n3-sdos-probe.md)) now exercises custom-source
compilation with a generated `Module.symvers`-style policy: 21 undefined
exports (including GPL-only `register_kprobe`, `probe_kernel_read`,
`pm_runtime_get_if_in_use`, `__clk_is_enabled`, `clk_get_rate`, `put_device`)
resolve against the N3 `0900` export table and its ELF reports `GPL v2` and
the exact `ab29024` vermagic. Live load and runtime resolution remain untested.

## Reproducible vs live

**Reproducible offline (verified):** XZ extraction and safe tar extraction;
header hashes and config facts; real-header `struct module` layout; target
kheaders/stock module layout comparison; clang AArch64 compile; `ld.lld -r`
link with arm64 placeholder sections; `.modinfo` vermagic for all four builds;
ELF header/section/relocation/symbol checks with llvm-readelf/readelf; zero
undefined symbols for the GPL v2 fixture; synthetic CI fixture and negative
tests. Dependencies are Python 3 (stdlib), clang targeting
`aarch64-linux-gnu`, `ld.lld`, and `llvm-readelf` or `readelf`; no kernel
source tree, `Module.symvers`, objcopy, network or device is required.

**Live on N3 `0900` Enforcing (2026-12-22):** the built GPL v2 no-op module
loaded from a `system_file`-labelled ext4 image as `dji_services` (`/sys/module/`
and `/proc/modules` showed `Live`), then unloaded cleanly with `rmmod`; tmpfs
and `system_data_file` copies were refused `module_load`. See
[n3_selinux hardening §6.2](n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22).

**Not yet verified (live/HYPOTHESIS):** loading or unloading a built `.ko` on
G3; SELinux `module_load`/labelled-image transport for G3; persistent
functional modules; actual device APIs for custom modules; GPL-only symbol
resolution on hardware; kprobe-based symbol lookup; compatibility of
clang-generated code with the target's GCC 4.9-built kernel for non-trivial
code paths. The archive also lacks `Module.symvers`, `.config` and `scripts/`,
and the escaping `include/perf_trace/perf_trace_kernel.h` symlink is
intentionally skipped.
