# G2 (ZV900) residual Ghidra failures — recovery and closed coverage

**Date:** 2026-12-18 (final pass) · **Evidence:** STATIC (offline Ghidra 12.2
with targeted decompiler bugfix guards, radare2 6.2.2 + r2ghidra, GNU
objdump, manual disassembly)
**Scope:** the 14 empty-hash functions in the 2026-12-18 closure index
(`zv900-0105-plus.csv.gz`, 840 programs / 749,833 rows / 527,673 named).

## Result

- **All 14 of 14 empty hashes were recovered to real non-empty
  Ghidra-normalized body hashes** and are now in the index (empty-hash count
  **14 → 3 → 0**). Recovered rows also replace truncated sizes where the
  original project had only a partial function body (notably
  `sqlite3VdbeExec` 1,244 → 55,152 addresses).
- The last three functions were recovered with a patched Ghidra 12.2
  decompiler build containing targeted decompiler bugfix guards in the bench tree
  (`scripts/ghidra_decompiler_ruleaction.patch`,
  `ghidra_decompiler_opbehavior.patch`): an out-of-range constant
  LOAD/STORE guard for the two busybox ARM `swi` wrappers, and an
  `INT64_MIN / -1` host-idiv guard plus full-body disassembly with three
  `JumpTable.BasicOverride`s for `sqlite3VdbeExec`. The original Ghidra
  binary was not modified; the same patched build produces those three rows,
  and all other 749,830 rows remain the official-build hashes.
- Alternative r2/r2ghidra/manual analysis is retained for every recovered
  function under the bench tree.

| # | Program | Address | Name | Size | Status |
|---:|---|---|---|---:|---|
| 1 | `astronotify` | `0x0010d838` | `parse_type` | 30,392 | **recovered** (debug-stripped Ghidra) |
| 2 | `astronotify` | `0x0011d2f8` | `parse_expression` | 19,124 | **recovered** (debug-stripped Ghidra) |
| 3 | `libclang_rt.ubsan_standalone-aarch64-android.so` | `0x0012d458` | `parse_type` | 30,392 | **recovered** (debug-stripped Ghidra) |
| 4 | `libclang_rt.ubsan_standalone-aarch64-android.so` | `0x0013cf18` | `parse_expression` | 19,124 | **recovered** (debug-stripped Ghidra) |
| 5 | `pigeon_system__bin__simpleperf32` | `0x001afdb4` | `DecodeIITType` | 646 | **recovered** (Ghidra Thumb/TBH JumpTable override) |
| 6 | `sh` | `0x00111c78` | `expand` | 12,464 | **recovered** (Ghidra, mini-debug stripped, full body) |
| 7 | `v13472_sh` | `0x00111c78` | `expand` | 12,464 | **recovered** (Ghidra, mini-debug stripped, full body) |
| 8 | `pigeon_system__xbin__busybox` | `0x001228d0` | `FUN_001228d0` | 96 | **recovered** (patched Ghidra out-of-range LOAD guard) |
| 9 | `busybox` | `0x001292ec` | `FUN_001292ec` | 96 | **recovered** (same bytes as #8; same method) |
| 10 | `libsqlite.so` | `0x0003fccc` | `sqlite3VdbeExec` | 55,152 (was 1,244) | **recovered** (patched Ghidra SDIV guard, full body + 3 JumpTable overrides) |
| 11 | `pigeon_rtos_pigeon_wa140.bin` | `0x100af840` | `FUN_100af840` | 100 | **recovered** (Ghidra, redundant-branch NOP) |
| 12 | `pigeon_rtos_pigeon_wa233.bin` | `0x100af274` | `FUN_100af274` | 100 | **recovered** (same method) |
| 13 | `pigeon_rtos_pigeon_wa520.bin` | `0x100afaec` | `FUN_100afaec` | 100 | **recovered** (same method) |
| 14 | `pigeon_rtos_pigeon_za530.bin` | `0x100afaec` | `FUN_100afaec` | 100 | **recovered** (same method) |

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

### D. Pigeon RTOS variant 100-byte functions (4 functions)

All four functions are the same ARMv7 pattern at different addresses; Ghidra
returns deterministic `Low-level Error: Could not finish collapsing block
structure` in both the original projects and a fresh minimal raw project
(`rtos_fresh_wa140.log`). The function body contains a redundant
`cmp r5,#0` at `+0x4c` followed by `beq` at `+0x50`; both branches unconditionally
execute `r0 = r5; b epilogue`, so NOPing those two instructions is semantically
equivalent. Ghidra then decompiles the full function in fresh projects
(`scripts/RecoverRtos.java`, projects `/tmp/opencode/rtos_rec_*`) and produces
non-empty hashes:

| Program | Address | Size | Hash |
|---|---|---:|---|
| `pigeon_rtos_pigeon_wa140.bin` | `0x100af840` | 100 | `aec33402bb4d8e838a88bce9665b618a2271bd42c6c7aca576b35a0630471733` |
| `pigeon_rtos_pigeon_wa233.bin` | `0x100af274` | 100 | `1736636f61769d98b29413de00361e2e850dbfd4170a7cffeab710c3f75ed4f9` |
| `pigeon_rtos_pigeon_wa520.bin` | `0x100afaec` | 100 | `0cd236c8fe28e17f94fe56cf03c1f8405d8a256ea986ad2fb8eadae116d18c4d` |
| `pigeon_rtos_pigeon_za530.bin` | `0x100afaec` | 100 | `0cd236c8fe28e17f94fe56cf03c1f8405d8a256ea986ad2fb8eadae116d18c4d` |

The C bodies (`index/alt_ghidra/pigeon_rtos_pigeon_*.rtos.c`) retain the
semantics: load a global pointer literal, check a byte at `+0xc`, call two
sub-functions on fields and return the result of a third. Alternative r2 `pdc`
(`out/altdecomp/rtos_*.pdc.c`) and the objdump fallback
(`out/pigeon_rtos_retry_disassembly.txt`) are also preserved.

## Final recovered functions (patched Ghidra workarounds)

### E. `pigeon_system__xbin__busybox` `0x001228d0` and `busybox` `0x001292ec` (2 functions)

The two 96-byte functions are byte-identical (`04702de5…` ARM32; Pigeon file
offset `0x11a8d0`, active AP file offset `0x1212ec`, both in `.text`). The
original Ghidra decompiler fails with `Low-level Error: Trying to construct
memory range beyond end of address space: ram`. Root cause found by
instrumenting `AddrSpaceManager::constructWrappingAddress` and symbolizing the
stack: ARM SLEIGH models `swi #0` as `software_interrupt(tmp)` without
clobbering `r0`, so Ghidra propagates the `cmn r0,#0xe` / `beq` condition
(`r0 == 0xfffffff2`) back through `r3 = r0`, folds `r3 + 0xc` to address
`0xfffffffe` in `ram`, and `RuleLoadVarnode::applyOp` calls `newVarnode` with
that out-of-range constant address.

The unmodified function is recovered by patching Ghidra's
`RuleLoadVarnode::applyOp` and `RuleStoreVarnode::applyOp` to return 0 when the
constant address range exceeds the space maximum instead of constructing an
out-of-range varnode. The resulting C (305 characters, with
`*(undefined4 *)0xfffffffe = *(undefined4 *)0xfffffffe;` on the false branch)
is hashed with the standard normalizer via `RetrySingle.java` on the original
projects:

| Program | Hash | Evidence |
|---|---|---|
| `pigeon_system__xbin__busybox` | `d8f7afc688c2e9ff51f94dd74f7b2d41fce844c5d4053a5593e2a8b109a477bf` | `out/patched_busybox_pigeon.log` |
| `busybox` | `137d9e5a29fd5d813acb680c3aff5ec14f79b63aa168d720ff29fd6ee930c201` | `out/patched_busybox_active.log` |

The hashes differ only because the normalized C signature retains the symbol
name (`FUN_001228d0` vs `FUN_001292ec`); the 96 machine-code bytes are
identical. Independent r2 `pdc` (`out/altdecomp/{pigeon,active}_busybox_*.pdc.c`)
and objdump disassembly remain saved.

### F. `libsqlite.so` `0x0003fccc` `sqlite3VdbeExec` (1 function)

The `.gnu_debugdata` symbol is `sqlite3VdbeExec` at `0x3fccc`, size **55,152**
bytes. The original project had only 1,244 body addresses in 5 ranges because
Ghidra did not analyze the main VDBE dispatch switch (`br x8` at `0x3ff78`) and
two nested switches; decompilation also killed the native `decompile` child
with **SIGFPE** in `OpBehaviorIntSdiv::evaluateBinary` (host x86-64 `idiv` on
64-bit `INT64_MIN / -1`, with matching `OpBehaviorIntSrem` exposure).
`radare2 pdc` had produced a 19,561-line linear pseudo-C listing
(`out/altdecomp/libsqlite_3fccc.pdc.c`) as alternative evidence.

Recovery used the patched Ghidra build and `scripts/RecoverSqliteVdbe.java` in a
copy of the project (`/tmp/opencode/sqlite_work`):

1. `OpBehaviorIntSdiv` and `OpBehaviorIntSrem` handle 64-bit `INT64_MIN / -1`
   without host overflow, returning `INT_MIN` / `0` (AArch64 SDIV/SREM
   semantics).
2. Remove the truncated function, `clearListing` over the full symbol range
   `0x3fccc..0x4d43b`, seed the entry plus all switch targets, and disassemble
   linearly: **13,788 instructions, 55,152 addresses, 0 gaps**.
3. Attach `JumpTable.BasicOverride` at `0x3ff78` (167 entries read from
   `0x101738`), `0x43dfc` (4 entries at `0x1019d4`) and `0x48f4c` (4 entries at
   `0x1019e4`).
4. Ghidra decompiles the full function to 381,995 characters of C; hash:

`a4f555d6e8f23cf6f30108e2c7ffb5987261654f16645f75312bf19732706531`

The index size cell is updated from 1,244 to 55,152. Evidence:
`out/sqlite_recover.log`, `index/alt_ghidra/libsqlite.so.sqlite.c` (374 KiB) and
`index/alt_ghidra/libsqlite.so.sqlite.retry.csv`. The C retains 10
unreachable-block warning comments (removed by the normalizer).

### Patched Ghidra build provenance

The source tree `/opt/ghidra/Ghidra/Features/Decompiler/src/decompile/cpp` was
copied to `/tmp/opencode/decomp_src` and built with `make ghidra_opt`; the
binary was installed only in the bench copy `/tmp/opencode/ghidra_patched`.
Patch diffs are saved at `scripts/ghidra_decompiler_ruleaction.patch` and
`scripts/ghidra_decompiler_opbehavior.patch`. The guards only trigger on the
out-of-range constant LOAD/STORE and 64-bit signed overflow cases; they do not
touch normal function outputs.

## Coverage statement and explicit blocked limits

The published index now contains **0 documented empty hashes**: all 840
programs / 749,833 pullable code rows have non-empty Ghidra-normalized
decompiled-body hashes (527,673 named, 0 duplicates). Every one of the 14
previous failures has a recorded recovery method, and alternative r2/r2ghidra
or manual analysis remains in the bench tree.
Encrypted partitions `p7`–`p12` and the two `TA` containers remain opaque
(`PRAK`/`TBIE` sealed, no public key), and the CEVA-X DSP images have no
Ghidra processor (inventory only, see `../dsp/g2-ceva-x-images.md` and
`../firmware/zv900-device-images-and-partitions.md`).
