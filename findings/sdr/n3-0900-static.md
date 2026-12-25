# N3 `0900` static derivation: search-hold, gain/DC, D-cache and pwr gaps

[SDR](README.md) · [N3 baseline](n3-sdr-baseline.md) · [D-cache](m7-dcache.md) · [Power tables](pwr-tables.md)

| Field | Value |
|---|---|
| Device / firmware | Goggles N3 `e3t_zv300`, fw `01.00.0900`, build `29024` (archived plaintext reference; no device attached in this pass) |
| date | 2026-12-25 |
| Method | **STATIC** disassembly/data comparison of archived N3 `0900` L1C2/L1C/AP plaintexts and vendor `pwr.bin` files; **HOST-TEST** header guards, simulated D-cache model and ARM Cortex-M7 cross-build; existing **LIVE** N3 `0900`/`1000`/`1300` evidence reused only where cited |
| Sources | N3 `0900` plaintext archive `/home/lenny/Projekt/opendji-archive/artifacts/sparrow2-plaintext/{l1c_seg1.bin,l1c_bllk.bin,ap_bllk.bin}` and `ap_data_20000000.bin`; N3 `0900` vendor tree `/home/lenny/Projekt/opendji-archive/artifacts/zv300-0900/root_vendor/modem_firmware/sparrow2/`; archived live N3 `0900` L1C DTCM dump `/home/lenny/Projekt/raven-work/l1c_dtcm_512k.bin` (provenance `/home/lenny/Projekt/raven-work/antenna-track/REPORT.md`); live N3 `1000`/`1300` radio dumps under `/home/lenny/.opendji-safe/n3-1000-live-20261223/ap-l1c-dump/` and `/home/lenny/.opendji-safe/n3-1300-live-20261225/`; previous live quiet-window/pwr data in [m7-dcache.md](m7-dcache.md) and [pwr-tables.md](pwr-tables.md) |
| Limitations | No adb, USB, RF, flash or hardware action was performed. N3 `0900` hold/gain/DC stock words and D-cache A/B are derived statically and remain fail-closed until an optional live check; DC stock-word confidence is explicitly limited below. |

## 1. Summary

- **N3 `0900` L1C2 search-hold, clamp and gain-table layout derived with high confidence** from the archived L1C2/L1C plaintexts and structural comparison with N3 `1000` (live-validated 2026-12-23) and G3 `1400`:
  - hold is **two non-contiguous 32-bit words** at `0x73029d70` and `0x73029de4`;
  - clamp call is at `0x73030650`;
  - gain-control base is `0x7127da2c` (stride `0x13c`, five records), directly confirmed by the archived live N3 `0900` L1C DTCM dump `l1c_dtcm_512k.bin`: all five word-A values are `0x0aec1900`, word B is `0x06121e2d` except record 3 `0x06121e28`.
- **DC layout derived but stock word remains guarded fail-closed:** the context table is at `0x731d1b24` (context stride `0x70`, record stride `0x1c`); the hook covers contexts 1–2 at `0x731d1ba8`. The stock word is expected `0x01000100` (`0x00000100` slow) by family analogy, but the default byte pattern is not proven from the `0900` plaintext; `gain_dc_apply()` checks all eight words before writing and returns `ODJI_ERR_UNSUPPORTED_LAYOUT` on a mismatch.
- **Implementation:** added explicit `TARGET_N3_0900` guards and dual-word hold handling in `sdr/search_hold_proto.h`/`sdr/s2_ap_hook.c`, a named `s2_ap_hook_n3_0900.bin` build target in `sdr/build.sh`, and host tests. Default `s2_ap_hook.bin` and the G3/N3 `1000` target binaries are byte-identical to the branch base; only the explicit `-DTARGET_N3_0900` image changes.
- **D-cache/MPU audit:** N3 `0900` AP's 12-entry stock MPU table at VA `0x46f00` is byte-identical to N3 `1000`/`1300` at `0x37570`; all enabled Normal regions are non-cacheable, R13 is free, stock AP does not write `CCR.DC` or contain cache-maintenance register literals, and the separate L1C core's cacheable write-through region over the quiet window is the known coherence caveat. The existing **LIVE** 2026-12-12 quiet-window probe on `0900` remains `CONFIRMED`; a live `0900` AP D-cache A/B was never run.
- **pwr audit:** N3 `0900` archived vendor tree confirms four payloads (default `02d8971c…`, A `00329298…`, B `b7032c1c…`, C `7f26df56…`) and the older `0900` L1C layout (bands 6–7 as 18-byte blocks, not `1000`/`1300` 32-byte records). The live N3 `1300` read closes family-level active-block/parser behavior, but the active block on a physical `0900` unit was never read and remains a live-only item; no `0900` reflash is recommended.

## 2. Search-hold and clamp (`STATIC`)

**Source:** N3 `0900` L1C2 plaintext `l1c_seg1.bin` (297,332 B, load base `0x73018000`, MD5 `5e064c895236a2e79f95c2d2af20f20e`).

| Item | Address | Stock word | Patch word | Meaning |
|---|---:|---:|---:|---|
| State-2 entry | `0x73029d70` | `0x0f01f1bb` | `0xe06fe070` | stock `cmp.w fp,#1`; patch encodes two `b 0x73029e54` halfwords |
| State-3 stub | `0x73029de4` | `0x20bae06d` | `0x20bae036` | stock `b 0x73029ec2; movs r0,#0xba`; patch `b 0x73029e54; movs r0,#0xba` |
| ANT clamp call | `0x73030650` | `0xf8c6f7fa` | `0xbf004608` | stock `bl 0x7302a7e0`; patch `mov r0,r1; nop` |

The per-slot worker starts at `0x73029b22`; its `tbb` at `0x73029c00` uses the 11-entry halfword table at `0x73029c04`, where case 2 resolves to `0x73029d70` and case 3 to `0x73029de4`. The keep-open block is `0x73029e54` (`bne` to `0x73029de6` writes `0xba`; the alternate path to `0x73029dd8` writes `0xbd`, then both continue at `0x73029de8`). The stock state-3 path at `0x73029ec2` writes closing code `0xbb` and resets the state. The clamp helper at `0x7302a7e0` clamps mode `5` values above `2`; `0xbf004608` returns its second argument unchanged.

Because the two hold branches are non-contiguous, both stock words must be valid and both patches are applied/restored together. The hook validates `(state-2, state-3, clamp)` and only reports `active=1` when all three are patched. During the wait/tune/gain re-hold paths both branch words are released to stock and re-patched together; the clamp remains managed by `hold_write_stock()`/`search_hold_apply()`.

## 3. Gain-control tables (`STATIC`)

- L1C BLLK (`l1c_bllk.bin`, 322,636 B, base `0x71000000`, MD5 `2f5b169dbbf84897a6404b5408d639ff`) accessor `0x7101c550` computes `literal + group * 0x1db0 + record * 0x76c`; its literal at `0x7101c56c` is `0x2007d8f4` (L1C local DTCM). AP view is `0x7127d8f4` (`+0x51200000`).
- L1C2 init at `0x73044110` (called from `0x73047906` and `0x730503bc`) zeroes `0x3b60` bytes at literal `0x73044510` = `0x2007d8f4` and fills the same `2 × 4 × 6` record shape, with per-record size `0x13c`. The eight bytes at `group + 0x138` decode to word A `0x0aec1900` and word B `0x06121e2d` (record `r3=3` gives `0x06121e28`), matching the live-validated N3 `1000` layout.
- Hook table base is block `+0x138` = local `0x2007da2c` = AP `0x7127da2c`; `ODJI_G3_GAIN_TABLE_COUNT=5`, stride `0x13c`. `gain_dc_apply()` reads every word A before writing and requires `0x0aec1900`; word B is captured and restored byte-for-byte while only its low gain byte is replaced.
- **Archived LIVE confirmation:** `/home/lenny/Projekt/raven-work/l1c_dtcm_512k.bin` is a live N3 `0900` L1C DTCM dump at AP base `0x71200000` (provenance in `/home/lenny/Projekt/raven-work/antenna-track/REPORT.md` §2.1, whose checks identify the N3 `0900` runtime addresses). At file offset `0x7da2c` the five records at stride `0x13c` read:
  - word A `0x0aec1900` and word B `0x06121e2d` for records 0, 1, 2, 4;
  - word A `0x0aec1900` and word B `0x06121e28` for record 3.
  This directly confirms the derived gain base/stride/count and stock words on `0900`. The dump does not include the SHARERAM DC context.

## 4. DC-correction context (`STATIC` layout, guarded stock value)

- L1C2 literal `0x731d1b24` appears at `0x730197a0`, `0x7301d238`, `0x7301ec10` and `0x73051cc4`. `FUN_73019666` indexes 4 antenna records at `base + context * 0x70 + antenna * 0x1c`, writes record flags and sets record byte `+0x14 = 1`.
- `FUN_7301ea70` copies source fields `+0x18..+0x1b` into destination record bytes `+0x14..+0x17` across three contexts (destination base literal at `0x7301ec10` = `0x731d1b24`). `FUN_73019a06` toggles record byte `+0x14` between `0` and `1`.
- Hook DC words therefore start at context 1 record 0 `+0x14`: `0x731d1b24 + 0x70 + 0x14 = 0x731d1ba8`, stride `0x1c`, count `8` (contexts 1–2), matching the N3 `1000` relation `0x7120e4d4 = context_base 0x7120e450 + 0x84`.
- **Confidence limit:** the stock word `0x01000100` / slow `0x00000100` is the N3 `1000`/G3 family value, but the static `0900` source struct default for fields `+0x18..+0x1b` was not located. The guard is intentionally fail-closed: all eight `0900` words are read and checked for `0x01000100` or `0x00000100` before any gain/DC write; a mismatch returns `ODJI_ERR_UNSUPPORTED_LAYOUT` without writing. A live read of `0x731d1ba8` (8 words, stride `0x1c`) is the first check needed if this target is ever used live.

## 5. Implementation and verification

- `sdr/search_hold_proto.h` adds `ODJI_G3_HOLD_TWO_WORDS`, the `0900` constants, and `odji_hold_words_valid3()` / `odji_hold_is_active3()` / `odji_hold_branch_patched3()`. The old two-argument compatibility helpers fail closed for the dual-word layout so a caller cannot validate only one branch word.
- `sdr/s2_ap_hook.c` reads, validates, patches, releases and restores both `0900` branch words together; the default unqualified build and other target layouts remain single-word.
- `sdr/build.sh` adds `s2_ap_hook_n3_0900.bin` via `-DTARGET_N3_0900`; the historical `s2_ap_hook.bin` default is untouched. `test_search_hold.c` runs for default, `TARGET_N3_1000` and `TARGET_N3_0900`.
- **HOST-TEST results (2026-12-25):** `test_search_hold.c` ALL PASS for default/G3, `TARGET_N3_1000` and `TARGET_N3_0900`; `test_m7_cache.c` ALL PASS; `pwr_tables.py selftest` OK.
- **ARM cross-build (same toolchain):**
  - default `s2_ap_hook.bin`: 9,121 B, SHA-256 `7b6e90e5ffebca1c123cd5db04d11c8678d982f231b78ecd84a7cc728b8f1a4c`, **byte-identical** to the unmodified branch base;
  - `TARGET_N3_1000`: 9,185 B, SHA-256 `a211d8f2f307b6d6a68898768c1a0f21c01399bebc17b4fc05e6ecfc46e29f02`, **byte-identical** to base;
  - `TARGET_G3_1400`: 9,177 B, **byte-identical** to base; `TARGET_G3_WM1695`: 9,109 B, **byte-identical** to base;
  - `TARGET_N3_0900`: 9,253 B, SHA-256 `13b0c591aadae67c169493dcec4bee1665dfc966324d4ccccb5b91046e95b22d`, entry `0x00051000`, `arm-none-eabi-nm -u` empty;
  - `ODJI_M7_DCACHE=1 -DTARGET_N3_0900`: 10,112 B, SHA-256 `557878c2b720e89310d8c51e8c90a5056b6c088a5263cdd3fb7ba35110a90c4c`, `arm-none-eabi-nm -u` empty.

## 6. D-cache / MPU static audit

**Evidence:** **STATIC** from the archived N3 `0900` AP plaintext `ap_bllk.bin` (330,212 B, load base `0x400`, MD5 `2bf735095bc32df537dc399576adc7be`) and comparison with the live N3 `1000` AP plaintext (`316,716 B`, MD5 `7496ace034dd2190b26c8501306b7697`) plus existing notes in [m7-dcache.md](m7-dcache.md).

- The 192-byte, 12-entry stock AP MPU table at VA `0x46f00` (file offset `0x46b00`) is byte-identical to the N3 `1000`/`1300` table at VA `0x37570` (file offset `0x37170`). Decoding it gives 9 Normal non-cacheable regions, 2 Device regions and 1 Strongly-ordered region; all entries use R0..R11, R13 is free, and no stock region overlaps the quiet window `0x73340000..0x733bffff`. The existing hook R12 map `0x73000000..0x733fffff` has RASR `0x1308002b` (Normal non-cacheable). The exact plan for the quiet window is 1 MiB at `0x73300000`, SRD `0xc3`, RASR `0x130bc327`.
- The `0900` AP plaintext contains no cache-maintenance register literals (`0xe000ef50/58/5c/60/64/68/6c/70/74`); its single `0xe000ed14` literal is used as the MPU register-window base (`RNR/RBAR/RASR` at `+0x84/+0x88/+0x8c`), not as a `CCR.DC` write. Stock AP therefore leaves D-cache off.
- The separate L1C core runs its own D-cache with a cacheable write-through region over the quiet window; this is a coherence caveat covered by the quiet-window probe, not an AP MPU region conflict. See [m7-dcache.md](m7-dcache.md) for the N3 1000/1300 audit note and the quiet-window method.
- **LIVE** N3 `0900` quiet-window probe (2026-12-12, 30 samples at 100 ms) already returned `CONFIRMED`: quiet `0x73340000..0x733bffff` 0 changed bytes, `HARQRAM0` positive control 9,918,554 changed bytes across 29 pairs.
- **Still open (hardware):** no live N3 `0900` AP MPU/CCR readback or cached/uncached `demods8` A/B has been run. `ODJI_M7_DCACHE=0` is the default. A live `1300` run can validate the shared AP table and cache mechanism, but cannot establish the `0900` L1C/timing behavior; an exact `0900` live check remains optional.

## 7. pwr static gaps (`STATIC` + existing LIVE context)

- **Payload inventory (STATIC, archived `zv300-0900` vendor tree):** all seven paths are 123,248 B (`0x1e170`) and contain the 15 × 8,192 B `SDRH` blocks, load `0x73000000`. The four payload MD5s are:
  - default `02d8971c39a7bc55fab013272c79fed1` (top-level `pwr.bin`; table 0 MD5 `9ef60b856db9f31e76f347e7804aca17`);
  - A `00329298b325e19d5d820b1c877c1616` (`wa020`, `wa521`, `wa530`; table 0 `c0554a1367095f1e27d4cb80fda192de`);
  - B `b7032c1cb51d33a820e0c5bc1e9b2142` (`wa520`; table 0 `438a5847b107fa90aef0054304ec58ac`);
  - C `7f26df5654b963fa43202a4cd6151a1e` (`za530_lite`, `za530_pro`; table 0 `1e99d6b65e9183c7f4a59e3c577ecb68`).
- **L1C consumer difference (STATIC):** the `0900` `l1c_bllk.bin` has one `0x73000000` literal at VA `0x7102951e` (file `0x29718`) and the older layout: bands 0–5 use the same 10-row offsets/strides, but bands 6–7 are 18-byte range blocks at `0x1cd4`/`0x1d52` (7 rows × 3 × 6-byte records). N3 `1000`/`1300` use 7 rows × 32 packed `u32` records at `0x1cd4`/`0x2054`, spanning into `0x73002000..0x730023d3`. Do not reuse `1000`/`1300` sub-GHz offsets on `0900`.
- **Active-block selection:** the `0900` AP plaintext contains the `cp request change power table, index: %d` and `load pwr info device_type:(%d) result: %d` strings plus the `eirp_pwr` strings, consistent with the shared selection path documented from N3 `1000`/`1300` in [pwr-tables.md](pwr-tables.md). The selection/loader offsets in that page were anchored on `1000`/`1300` (which are identical); they were not re-anchored for `0900` in this pass.
- **Existing LIVE family evidence:** on N3 `1300`, the active block is index 0 at `0x73000000`, matches stock table 0 of payload A `00329298…` (the same bytes as `0900` Group A), and was read/backed up/restored with `w32batch`; `share_info[13]` live value is `01`. Only the active block at `0x73000000` is safe to experiment on; `0x73002800`, `0x73005000` and `0x73018000` are overlapped by `rf_nvram`, `amt` and L1C2 at runtime.
- **Not closable offline:** which payload/index the physical `0900` unit actually loads (a read-only `read 0x73000000 0x1e000` plus MD5 comparison to the four `0900` payloads and `share_info[13]` check requires a `0900` boot). No RF/PA/TX test was performed on any build.

## 8. Offline-complete items vs hardware-needed list

**Closed offline in this pass:**

1. `0900` L1C2 dual-word search-hold, clamp and state-machine patch constants (with guarded dual-word implementation).
2. `0900` gain-table base/stride/count and stock words (confirmed by the archived live `0900` L1C DTCM dump) plus word-A guard and byte-preserving word-B handling.
3. `0900` DC context layout/base and fail-closed stock-word guard; documented confidence limit.
4. `0900` AP MPU/table/D-cache static audit and quiet-window evidence cross-check; existing `M7C_TARGET_N3_0900` target verified by host model.
5. `0900` pwr payload inventory/assignments and older L1C sub-GHz layout; parser/container round-trip selftest.
6. Gap-matrix decision unchanged: **no N3 `0900` reflash is needed** for the current coverage goals; `1000`/`1300` share radio plaintext and cover the family-level SDR/root/metrics goals. Reflash only for an explicit `0900` release requirement or a `0900`-only regression.

**Hardware-needed (only if `0900` target validation is explicitly requested):**

1. **Read-only stock-state check:** boot stock `0900` with the guarded `s2_ap_hook_n3_0900.bin` staged and `ping`; `r32 0x73029d70`, `r32 0x73029de4`, `r32 0x73030650` must equal `0x0f01f1bb`, `0x20bae06d`, `0xf8c6f7fa`; read five gain word A words at `0x7127da2c` stride `0x13c` (expect `0x0aec1900`) and eight DC words at `0x731d1ba8` stride `0x1c` (expect `0x01000100` per guard). If any mismatch appears, do not write; update only from that readback.
2. **Guarded hold/gain/restore:** `hold status` (`active=0`), `hold on` (`active=1`, both branch words patched), held scan, `hold off` (exact stock words), `gain 44 slowdc` / `gain stock` with checked restore. Verify `s2_usb3_ctl hold` reports the state-2 branch word; read `0x73029de4`/`0x731d1ba8` separately to confirm the second branch and DC words.
3. **D-cache A/B:** build with `-DODJI_M7_DCACHE=1 -DTARGET_N3_0900`; preflight `CCR`/`MPU_TYPE`/`MPU_CTRL` and the 16-region table; repeat `quiet_window_probe.py` (30 samples); run three interleaved uncached/cached `demods8` pairs; require `CCR.DC` clear and R13 RASR=0 after each run, and abort on `0xe0000005` or endpoint drop. This is optional for the `1300` goal and should not trigger a `0900` reflash by itself.
4. **pwr optional read:** `read 0x73000000 0x1e000` (never above `0x1e000`) and compare MD5 with the four `0900` payloads; no RF/TX without a separate approved plan.

No device/hardware action, flash, RF transmission or reflash was performed.
