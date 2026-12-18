# G2 (ZV900) residual Ghidra failures — recovery, alternative decompilation and proven limits

**Date:** 2026-12-18 (late pass) · **Evidence:** STATIC (offline Ghidra 12.2,
radare2 6.2.2 + r2ghidra, GNU objdump, manual disassembly)
**Scope:** the 14 empty-hash functions in the 2026-12-18 closure index
(`zv900-0105-plus.csv.gz`, 840 programs / 749,833 rows / 527,673 named).

## Result

- **7 of 14 empty hashes were recovered to real non-empty Ghidra-normalized
  body hashes** and are now in the index (empty-hash count **14 → 7**).
  Recovered rows also replace truncated sizes where the original project had
  only a partial function body.
- **The remaining 7 functions were each proven non-decompilable by Ghidra
  12.2 in this environment**, with the exact failure reproduced, and have
  independent alternative decompilation (r2ghidra / r2 `pdc`) or complete
  manual disassembly analysis under the bench `gap_run/out/altdecomp/` tree.
  They remain the explicit residual limit; their alternative outputs are not
  mixed into the Ghidra-normalized hash column.

| # | Program | Address | Name | Size | Status |
|---:|---|---|---|---:|---|
| 1 | `astronotify` | `0x0010d838` | `parse_type` | 30,392 | **recovered** (debug-stripped Ghidra) |
| 2 | `astronotify` | `0x0011d2f8` | `parse_expression` | 19,124 | **recovered** (debug-stripped Ghidra) |
| 3 | `libclang_rt.ubsan_standalone-aarch64-android.so` | `0x0012d458` | `parse_type` | 30,392 | **recovered** (debug-stripped Ghidra) |
| 4 | `libclang_rt.ubsan_standalone-aarch64-android.so` | `0x0013cf18` | `parse_expression` | 19,124 | **recovered** (debug-stripped Ghidra) |
| 5 | `pigeon_system__bin__simpleperf32` | `0x001afdb4` | `DecodeIITType` | 646 | **recovered** (Ghidra Thumb/TBH JumpTable override) |
| 6 | `sh` | `0x00111c78` | `expand` | 12,464 | **recovered** (Ghidra, mini-debug stripped, full body) |
| 7 | `v13472_sh` | `0x00111c78` | `expand` | 12,464 | **recovered** (Ghidra, mini-debug stripped, full body) |
| 8 | `pigeon_system__xbin__busybox` | `0x001228d0` | `FUN_001228d0` | 96 | **residual** (Ghidra low-level error; r2 pdc + manual) |
| 9 | `busybox` | `0x001292ec` | `FUN_001292ec` | 96 | **residual** (same bytes as #8; r2 pdc + manual) |
| 10 | `libsqlite.so` | `0x0003fccc` | `sqlite3VdbeExec` | 1,244 body (symbol 55,152) | **residual** (Ghidra native SIGFPE; r2 pdc full 19,561 lines) |
| 11 | `pigeon_rtos_pigeon_wa140.bin` | `0x100af840` | `FUN_100af840` | 100 | **residual** (Ghidra block-collapse error; r2 pdc + manual) |
| 12 | `pigeon_rtos_pigeon_wa233.bin` | `0x100af274` | `FUN_100af274` | 100 | **residual** (same; r2 pdc + manual) |
| 13 | `pigeon_rtos_pigeon_wa520.bin` | `0x100afaec` | `FUN_100afaec` | 100 | **residual** (same; r2 pdc + manual) |
| 14 | `pigeon_rtos_pigeon_za530.bin` | `0x100afaec` | `FUN_100afaec` | 100 | **residual** (same; r2 pdc + manual) |

## Recovered functions (evidence)

### A. `astronotify` and `libclang_rt.ubsan…` — DWARF-bearing binaries (4 functions)

The original Ghidra projects (`ap_full_b3`/`ap_full_b4`) fail with
`Exception while decompiling ...: Decompiler process died` (native `decompile`
exit 1) immediately, independent of timeout/payload/maxBadData. The `.text`
sections are byte-identical to `llvm-objcopy --strip-debug` copies (SHA-256 of
`.text`: `astronotify` `780b6edb…`, `ubsan` `b7e5399e…`). Re-importing the
debug-stripped copies into fresh Ghidra projects and decompiling the same
addresses succeeds:

| Program | Address | Size | Hash |
|---|---|---|---:|
| `astronotify` | `0x0010d838` | 30,392 | `26c449d40562015da482492db31889c4307eb268194a4cb1b192d4128cbd4aa7` |
| `astronotify` | `0x0011d2f8` | 19,124 | `2a8efd235a2e99a9a9d398c63aaf8b7d280834d7c2de977308db7e912e340909` |
| `libclang_rt.ubsan_standalone-aarch64-android.so` | `0x0012d458` | 30,392 | `a028055ebb25bfe942e3308f46568043d87107a5dc61fb0e8dbd45a531353210` |
| `libclang_rt.ubsan_standalone-aarch64-android.so` | `0x0013cf18` | 19,124 | `8159a6edfa070d40db77f26739741d8772a923dea2f6c0e17988e61f18608afb` |

The original Ghidra projects had truncated `parse_expression` to 244 bytes;
the stripped reanalysis produced the full 19,124-address body, so those size
cells were updated in the index. Bench logs: `alt_ghidra_{astro,ubsan}.log`,
`alt_ghidra_{astro,ubsan}_retry2.log`, CSVs under `index/alt_ghidra/`.
Independent r2ghidra (`bin.dbginfo=false`) outputs are also saved
(`out/altdecomp/{astronotify,ubsan}_parse_*.pdg.c`).

### B. `pigeon_system__bin__simpleperf32` `0x001afdb4` `DecodeIITType` (1 function)

`simpleperf32` is Thumb-2 (ELF entry odd; `.gnu_debugdata` symbol
`_ZL13DecodeIITType…` value `0x1afdb5`, size **720 bytes** = code + 74-byte
jump table). Ghidra originally cut the function at the `tbh [pc,r7]` at
`0x1afdd2` (body only 34 bytes) and the decompiler crashed following bogus
jump-table entries into another function (`0x1cbe7e/0x1cbe80`) or, when
clamped, emitted “Could not recover jumptable … Too many branches”.

Fix applied in a copy of the analyzed project (`scripts/FixSimpleperfDecode.java`
+ `scripts/OverrideJT.java`): re-create the function with body
`[0x1afdb4,0x1afdd5] ∪ [0x1afe20,0x1b0083]` (646 code addresses), seed all 37
switch targets, and attach a `JumpTable.BasicOverride` at `0x1afdd2` with the
37 cases read from the halfword table at `0x1afdd6`. Ghidra then decompiles the
full function (278 lines of C with a 37-case `switch`, “Switch is manually
overridden”), hash:

`f9f59cb087fcead17a65f513853429baab61a8a569bc6eea8d4689f2a368492f`

Evidence: `out/fix_simpleperf_decode.log`, `out/override_jt.log`,
`index/alt_ghidra/pigeon_system__bin__simpleperf32.override.max1024.c`.

### C. `sh` and `v13472_sh` `0x00111c78` `expand` (2 functions)

The original `sh` project fails with `Low-level Error: PTRSUB off of non
structured pointer type`; the failure persists on a debug-stripped copy with
the original mini-debug-driven analysis. Removing the `.gnu_debugdata`
section and creating the full function manually in a fresh `-noanalysis`
project (body `0x111c78..0x114d27`, 12,464 addresses, matching the
`.gnu_debugdata` symbol size 12,464 in the original) lets Ghidra decompile the
full 2,078-line body:

| Program | Hash | `.text` bytes |
|---|---|---|
| `sh` | `0bd63fd3d5db2b410e086325fbfe8f00be212c83654ee8364abe072890cc48ac` | active build |
| `v13472_sh` | `74290a1a1e7d4ff03f37e46b200904cd3c5e435b4c90df33f4cd355871fadbd3` | slot-1 build (8 differing bytes inside the range) |

Both decompilations carry a residual Ghidra warning at `0x001126b0`
(`Could not recover jumptable … Too many branches`) and type-propagation
warnings; the bodies are non-empty and hashed with the same normalizer.
Bench: `out/sh_nomini.log`, `out/sh_slot1_nomini.log`,
`index/alt_ghidra/sh_nomini.minimal.c`, `sh_slot1_nomini.minimal.c`.
Independent r2ghidra outputs (`sh_active_expand.pdg.c`,
`sh_slot1_expand.pdg.c`, 2,089 lines each) are also saved.

## Residual 7 — proven Ghidra limits and alternative analysis

### D. `pigeon_system__xbin__busybox` `0x001228d0` and `busybox` `0x001292ec` (2 functions)

The two 96-byte functions are byte-identical (`a4 70 2d e5 …` ARM32; Pigeon
file offset `0x11a8d0`, active AP file offset `0x1212ec`, both in `.text`).
Ghidra returns `Low-level Error: Trying to construct memory range beyond end
of address space: ram` immediately in the original projects, in a fresh
`-noanalysis` minimal project, and after patching the `swi #0` instruction to
an ARM NOP (so the failure is not just SVC pcode or project state).
Disassembly (`arm-none-eabi-objdump`, `ap_full_retry_disasm_busybox_001292ec.txt`)
and `r2 pdc` (`out/altdecomp/{pigeon,active}_busybox_*.pdc.c`) both show a
4-word syscall/errno wrapper: save `r7`, `r3=r0`, `r7=0x2b`, `svc #0`,
`cmn r0,#0x1000` error-range check, `-14`/`-1` special cases, four identical
`ldr r2,[r3+off]; str r2,[r3+off]` stores for `0..0xc`, and return via
`ldr r7,[sp],#4; bx lr`. No Ghidra-normalized hash is available; the r2
pseudo-C and disassembly are the analysis record.

### E. `libsqlite.so` `0x0003fccc` `sqlite3VdbeExec` (1 function)

The `.gnu_debugdata` symbol is `sqlite3VdbeExec` at `0x3fccc`, size **55,152**
bytes. Ghidra's project body is truncated to 1,244 addresses / 5 ranges
(`0x3fccc..0x3ff43`, `0x3ff60..0x3ff7b`, `0x4b1b0..0x4b1b7`, `0x4c8f8..0x4cb33`,
`0x4d438..0x4d43b`); decompilation crashes the native `decompile` child with
**SIGFPE** in `OpBehaviorIntSdiv::evaluateBinary` (`ActionConditionalConst`
constant propagation, x86-64 `idiv`); r2ghidra reproduces the same crash.
`radare2 pdc` succeeds on the full symbol extent and produced a 19,561-line
linear pseudo-C listing (`out/altdecomp/libsqlite_3fccc.pdc.c`; includes
`w8 / w9` divisions around `0x3fe70–0x3fe7a` and the VDBE opcode loop). The
Ghidra hash remains empty; the r2 pseudo-C and disassembly
(`out/ap_full_retry_disasm_libsqlite_0003fccc.txt`, 618,110 B) are the
analysis record.

### F. Pigeon RTOS variant 100-byte functions (4 functions)

All four functions are the same ARMv7 pattern at different addresses; Ghidra
returns deterministic `Low-level Error: Could not finish collapsing block
structure` in both the original projects and a fresh minimal raw project
(`rtos_fresh_wa140.log`). `r2 pdc` on all four (`out/altdecomp/rtos_*.pdc.c`)
and the objdump fallback (`out/pigeon_rtos_retry_disassembly.txt`) show:

```c
int fn(void) {
    void *g = *(void **)LITERAL;   /* LITERAL: wa140 0x100af834 -> 0x10f73874
                                      wa233 0x100af268 -> 0x10f73668
                                      wa520/za530 0x100afae0 -> 0x10fedd74 */
    if (*(uint8_t *)(g + 0xc) == 0) return 0;
    *(uint8_t *)(g + 0xc) = 0;
    sub_a(*(uint32_t *)(g + 0x30), g + 0x10);
    sub_a(*(uint32_t *)(g + 0x30), g + 0x20);
    return sub_b(*(uint32_t *)(g + 0x34));
}
```

Call targets: wa140 `0x100ced10`/`0x100ce428`; wa233 `0x100ce5c8`/`0x100cdce0`;
wa520/za530 `0x100cf2a0`/`0x100ce9b8`. No Ghidra hash is available; this
manual reconstruction plus the r2 pdc/objdump listings is the analysis record.

## Coverage statement and explicit blocked limits

The published index now contains **7 documented empty hashes** (busybox ×2,
libsqlite ×1, Pigeon RTOS ×4); all other pullable code rows have non-empty
Ghidra-normalized decompiled-body hashes. The 7 residual functions are not
silently omitted: they have reproducible Ghidra failure evidence, disassembly
and alternative r2/r2ghidra pseudo-C or manual reconstruction in the bench
tree; producing Ghidra hashes for them would require a different Ghidra
decompiler build/patch or a licensed toolchain, which is not available here.
Encrypted partitions `p7`–`p12` and the two `TA` containers remain opaque
(`PRAK`/`TBIE` sealed, no public key), and the CEVA-X DSP images have no
Ghidra processor (inventory only, see `../dsp/g2-ceva-x-images.md` and
`../firmware/zv900-device-images-and-partitions.md`).
