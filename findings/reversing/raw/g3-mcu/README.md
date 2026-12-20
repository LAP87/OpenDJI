# G3 raw ARM Thumb MCU firmware indexes (2026-12-20)

**Evidence:** STATIC (offline Ghidra 12.2 headless raw ARM Thumb imports of the
G3 `fw-1400` vendor firmware blobs; no device access).

This directory publishes function indexes for the three standalone raw ARM Thumb
MCU firmwares in the G3 `fw-1400` vendor tree that were previously only
classified by magic/strings. All three are identical across the eight G3
releases.

| Binary | Source in `fw-1400zv902/root_vendor` | Size (B) | SHA-256 | Load base | Rows | Failures | Empty hashes |
|---|---|---:|---|---:|---:|---:|---:|
| `gnssmodem.bin` | `connectivity/firmware/gnssmodem.bin` | 594,725 | `93554a5f666fd4cef39b703cea18d4bde843b493400fc1579030d04d00bdea75` | `0x50000` | 644 | 0 | 0 |
| `wcnmodem.bin` | `connectivity/firmware/wcnmodem.bin` | 947,120 | `d5f3dc9310e7d22fff95796819669c55ed62d9389676cffb6ec3607d338e7231` | `0x100000` | 4,064 | 0 | 0 |
| `zv902_1403_v48.00.00.84_20260114.pro.fw_1403.bin` | top-level vendor blob | 67,652 | `3369063f0166760120cfff5c7000ef895edd7be8a5b7873c3b034386fbd55bdc` | `0x1000` | 346 | 0 | 0 |
| **Total** | | | | | **5,054** | **0** | **0** |

- `index.csv.gz` — one row per function: `binary,addr,addr_hex,size,hash,name`
  with 64-hex normalized-body SHA-256 hashes (comments/whitespace stripped;
  `ExportIndexRetry.java` / `ResidualRetry.java` convention).
- `manifest.json` — source/input paths and SHA-256, bases, layout, fallback
  profile counts and spot checks (reset vectors, IRQ handlers, startup thunks;
  all body rehashes match).
- `summary.json` — per-binary and total counts.

Notes:

- `gnssmodem.bin` was imported through a two-segment mapped image
  (file `[0,0x2a900)` → VA `[0x50000,0x7a900)`, file `[0x88000,0x91325)` →
  `[0x88000,0x91325)`); `wcnmodem.bin` is contiguous at `0x100000`.
- The GFSK `1403` linked base is **`0x1000`**, not `0` (the `.ini` `address=0`
  is signer chunk metadata): reset vector `0x1215` maps to file `0x214` reset
  stub, NMI/default handlers map to file `0x21c..0x22e` loops, IRQ vectors
  resolve to prologues, and literal `0x116ac` at file `0x10520` points to
  `AES-128-ECB` at file `0x106ac`.
- Full per-binary `index.csv`/`decomp.c`, listings and Ghidra logs are preserved
  outside the repository at
  `/home/lenny/.opendji-safe/g3-gap-2026-12-20/mcu-raw/` (QA `OVERALL=PASS`;
  fallbacks: GNSS 1 `stackvars_off`, WCN 4 = 3 `maxbaddata` + 1 `stackvars_off`,
  GFSK 0). Rebuild scripts and `commands.txt` are in that directory.
- The CP LK full-body export (all 414 functions) is in
  `../g3-maskrom/decompiled/`; see
  [`../../../firmware/zv902-decompilation-closeout.md`](../../../firmware/zv902-decompilation-closeout.md).
