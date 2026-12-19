# `pwr.bin` TX power tables — format, variants, re-point (POC 2.3)

**Status: 📄 offline half done (format, variant diff, write cost); ⏳ no hardware step run.**
Everything in §1–§3 is measured from the files with
[`sdr/pwr_tables.py`](../../sdr/pwr_tables.py); §5 is the static search for the loading
reference; §6 lists what the bench still has to answer.

Input set: the N3 `01.00.0900` stock vendor tree (7 files — the default `pwr.bin` plus
`wa020`, `wa520`, `wa521`, `wa530`, `za530_lite`, `za530_pro`). Every number below is
reproducible with:

```sh
python3 sdr/pwr_tables.py info     .../sparrow2/pwr.bin .../sparrow2/*/pwr.bin
python3 sdr/pwr_tables.py variants .../sparrow2/pwr.bin .../sparrow2/*/pwr.bin
python3 sdr/pwr_tables.py diff     .../sparrow2/pwr.bin .../sparrow2/wa020/pwr.bin
```

---

## 1. Container format (measured, 123,248 B per file)

`pwr.bin` is an `SDRH` container, not a bare blob:

```
0x000  "SDRH"          u32 0x000000fe   u32 0          u32 123248 (= file length)
0x010  "SDRH"          u32 0x22         u32 0x73000000 u32 0x1e000 (= 15 * 8192)
0x020  u32 0x0103cc55  u32 0x15         u32 0xffffffef u32 0x140
0x034  15 x record[20]:  crc-or-marker u24 = 0x014a42 | seq u8 (1..15)
                         load address u32 = 0x73000000 | offset u32 = k*0x2000 | len u32 = 0x2000
0x160  15 x 8192 signed int8 tables (-100 = 0x9c = disabled sentinel)
+0x1e000  trailer: u16 0x0687, "SDRH", 10 pad bytes
```

- **15 tables × 8192 int8**, load address `0x73000000 + k*0x2000` — confirmed from the
  container's own records and from every record's `0x2000` length.
- `0x014a42` is identical on all fifteen records of a variant **whose tables all
  differ**, so it is a record marker, not a per-table checksum. No checksum is verified
  by the tool.
- The record block (`0x020..0x160`) is **byte-identical across all seven files**
  (`md5 b7260ac6b2bd…`), so the variant identity is entirely in the table bytes.
- `0x15` at `0x024` is not the table count (15); it is recorded verbatim and not decoded.

## 2. Per-table content (default `pwr.bin`, md5 `02d8971c39a7bc55fab013272c79fed1`)

| Table | Address | Enabled range | Distinct | Step | Sentinel |
|---|---|---|---|---|---|
| 0 | `0x73000000` | 0..62 | 29 | 1 | 30.0 % |
| 1 | `0x73002000` | 0..43 | 4 | 1 | 31.2 % |
| 2 | `0x73004000` | 0..43 | 4 | 1 | 31.2 % |
| 3 | `0x73006000` | 0..43 | 4 | 1 | 31.2 % |
| 4 | `0x73008000` | 0..43 | 5 | 1 | 31.3 % |
| 5 | `0x7300a000` | 0..43 | 4 | 1 | 31.2 % |
| 6 | `0x7300c000` | 0..62 | 29 | 1 | 30.0 % |
| 7 | `0x7300e000` | 0..43 | 4 | 1 | 31.2 % |
| 8 | `0x73010000` | 0..60 | 16 | 1 | 32.8 % |
| 9 | `0x73012000` | 0..37 | 3 | 1 | 35.1 % |
| 10 | `0x73014000` | 0..62 | 29 | 1 | 30.0 % |
| 11 | `0x73016000` | 0..0 | 1 | — | 4.0 % |
| 12 | `0x73018000` | 0..0 | 1 | — | 4.0 % |
| 13 | `0x7301a000` | 0..0 | 1 | — | 4.0 % |
| 14 | `0x7301c000` | **-121**..6 | 3 | 1 | 4.0 % |

Findings that matter for a re-point:

1. **The sentinel is `-100` (0x9c) and it is dense** — roughly 30 % of every table in
   `0..10`, 4 % in `11..14`. Tables 11–13 are effectively all-`-100` with a single
   enabled value `0`.
2. **Table 14 is not a plain power ramp**: its default file holds a value below the
   sentinel (`-121`), and the per-variant values of that table span `-121..120`
   (`wa020`: `-91..0`, `wa520`: `-71..106`, `za530_lite`: `0..120`). Treating every
   table as "higher = more power" is **not** supported by the data.
3. **Duplicate identities inside one file**: tables 1, 2, 3, 5, 7 are byte-identical;
   11, 12, 13 are byte-identical; 6 and 10 are byte-identical (0 and 6 too, in the
   default file). So a "15 tables" bank carries far fewer than 15 distinct programs.
4. Steps of 1 are the rule in the enabled range; the values are small integers, i.e. an
   index into something, not a dBm figure (no table reaches 100 and the sentinel is
   `-100`, so the scale is unbounded above by the data alone).

## 3. Which tables differ between variants (measured)

Whole-file md5 over the local 7-file set gives **4 groups**:

| Group | Files | md5 |
|---|---|---|
| default | `pwr.bin` | `02d8971c39a7bc55fab013272c79fed1` |
| A | `wa020`, `wa521`, `wa530` | `00329298b325e19d5d820b1c877c1616` |
| B | `wa520` | `b7032c1cb51d33a820e0c5bc1e9b2142` |
| C | `za530_lite`, `za530_pro` | `7f26df5654b963fa43202a4cd6151a1e` |

Per-table md5 across those four groups:

| Tables | Distinct | Note |
|---|---|---|
| 0, 14 | 4 | every group has its own bytes |
| 6, 8, 10 | 3 | `wa520` and C share one set, A has its own |
| 1, 2, 3, 4, 5, 7, 9, 11, 12, 13 | 2 | default vs **all** non-default variants |

So the whole variant difference is carried by **5 tables** (`0`, `6`, `8`, `10`, `14`),
plus the default file differing from every variant in all 15. Byte-level share for
default → `wa020`: table 0 34.2 %, tables 6/10 18.2 %, table 8 14.6 %, the rest 9.9 %
each — i.e. the variants look like the same values shifted rather than a different
program (the 9.9 % is one sentinel-value boundary crossing over the same layout).

**Reconciliation with §6 of [`sparrow2-firmware-map.md`](sparrow2-firmware-map.md)** —
that section reports *5 groups across 9 module variants* (`wa020 = wa530`,
`wa140 = wa233`, `wa520`, `wa521 = za530_lite = za530_pro`, `wm1695`) for **G3 `1400`**.
That variant set is not present in the local N3 `0900` tree (`wa140`, `wa233`, `wm1695`
are absent, and `wa521` groups with `wa020`/`wa530` here rather than with the `za530`
pair). Both are measured statements about different trees; §6 now says so instead of
presenting the G3 grouping as universal.

## 4. What a re-point to `0x73000000 + k*0x2000` requires

Established from code and files:

1. **The destination is already writable from the AP.** The hook maps
   `0x73000000..0x733fffff` RW through MPU `R12` (`sdr/s2_ap_hook.c`,
   `map_shareram_mpu_r12()`), which is the same window the I/Q rings use. The bank
   occupies `0x73000000..0x7301dfff`, so it does **not** overlap the one-shot capture
   ring (`0x731d8000`), the streaming ring (`0x73340000`) or `shminfo` (`0x731b6850`).
2. **A whole table is 32 `CMD_W32_BATCH` requests.** 8192 B = 2048 words; the command
   clamps to 64 `(addr, value)` pairs per request (`sdr/s2_ap_hook.c`), so 2048/64 = **32
   requests per table, 480 for the full bank** (122,880 B of writes).
   `python3 sdr/pwr_tables.py plan <pwr.bin> --table K` prints those requests verbatim.
3. **The write half needs no new hook command** — `CMD_W32_BATCH` is unfiltered. What the
   hook cannot do today is make the TX path *use* the new bytes (§5).
4. **A "lowest step" table is a bench choice, not a decoded semantic.** `--all-min` and
   `lowest` collapse every enabled entry to that table's own minimum and keep the
   sentinel. Whether a lower number is less power is **not** established (§2.2/§2.4), so
   a run using it proves only "the bytes changed", not "power went down".

**⏳ EJ KÖRT:** writing a custom table into a live die, and observing whether CP or the TX
path picks it up. Nothing in this document was applied to hardware.

## 5. Static search for the loading reference (2026-12-19)

### 5.1 Where the plaintext was and was not

- The paths this task named — `/tmp/opencode/**/modem_firmware/sparrow2/l1c.img` and
  `~/goggles-backup` — hold **only encrypted images** or nothing at all:
  `l1c.img` starts `49 4d 2a 48` (`IM*H`) and `file` reports
  *DJI firmware update (auth PRAK, enc TBIE)*; `find ~/goggles-backup -iname '*l1c*'`
  returns nothing. So the named search space is **blocked**, by evidence, not by absence
  of effort.
- Plaintext images do exist elsewhere on this machine and were used instead:
  `l1c_bllk.bin` (md5 `2f5b169dbbf84897a6404b5408d639ff`, 322,636 B, base `0x71000000`),
  `cp_bllk.bin` (md5 `29698ed852d46d147feb100166dec962`, 431,892 B), `ap_bllk.bin`
  (md5 `2bf735095bc32df537dc399576adc7be`, 330,212 B) from the local archive's
  `sparrow2-plaintext` set.

### 5.2 L1C BLLK

- **Exactly one** literal reference to `0x73000000` in the whole image:
  `ldr r0,[pc,#0x1f8]` at **`0x7102951e`** (pool `0x71029718`). It sits inside a function
  whose only table dispatch is `cmp r7,#8` + `tbb [pc,r7]`, i.e. an **8-way** switch, so
  it cannot be a 15-entry table walk as written.
- **No `movw`/`movt` immediate anywhere materialises `0x0001e000`, `0x00002000`,
  `0x00001e00`, `0x7300` or `0x5208`.** (Scan decoded every MOVW/MOVT pair; self-checked
  against two known immediates in the TXDFE region.) The bank geometry is therefore not
  encoded as immediates in L1C, and no `lsl #13` (×8192) address computation exists.
- The TXDFE bases *are* literal-pool values (`0x52080000` ×4, `0x52081000` ×1), so the
  image does use literals for MMIO — the absence above is a real absence, not a scan
  artefact.

### 5.3 CP image

`cp_bllk.bin` contains **zero** word-aligned `0x73000000`, but CP is a **CEVA-X** core
(`XC4500`-class), not ARM: the local CEVA listing summary decodes `cp_X164` as
`x1622-16`/`x1622-32` instruction kinds, and `XC4500_PROOF.txt` reports the structural
proof. An ARM/Thumb literal scan is therefore **invalid** for CP — this is the concrete
blocker for "who loads the tables", not a missing file.

### 5.4 AP image

`ap_bllk.bin` has one word-aligned `0x73000000` at file offset `0x46ba4`, but **no Thumb
literal-load instruction references it** (scan of every `ldr Rt,[pc,#imm]` and `ldr.w`):
it is data, e.g. a descriptor table, not a loader.

### 5.5 Result

The L1C-side touch point is a single literal load at `0x7102951e`; the CP side cannot be
settled with the tooling here (CEVA-X). **⏳ The runtime half stays open**, and the bench
step that would settle it is POC 2.3's own: write a table, then check whether `+0x1c`
status or the reference receiver changes.

## 6. Tool

```sh
python3 sdr/pwr_tables.py selftest                      # CI, no stock tree needed
python3 sdr/pwr_tables.py info    <pwr.bin> ...         # tables, ranges, sentinels
python3 sdr/pwr_tables.py diff    <a> <b> [--table K]   # per-table bytes + md5
python3 sdr/pwr_tables.py variants <pwr.bin> ...        # md5 groups + per-table split
python3 sdr/pwr_tables.py plan    <pwr.bin> --table K [--from F | --all-min]
python3 sdr/pwr_tables.py lowest  <pwr.bin> --table K --out low.bin
python3 sdr/pwr_tables.py write   <pwr.bin> --table K --from low.bin --out custom.bin
```

`write` rebuilds a byte-compatible container (the selftest round-trips it), so a modified
bank can be handed to a bench that expects an `SDRH` file. None of this flashes anything:
the runbook is `CMD_W32_BATCH` into live SHARERAM (volatile), per
[`tx-path.md`](tx-path.md) §5.

## 7. Related

- [`tx-path.md`](tx-path.md) — the TX chain and POC 2.1's locked bring-up path.
- [`sparrow2-firmware-map.md`](sparrow2-firmware-map.md) §5–§6 — TXDFE functions, table format.
- [`poc-backlog.md`](poc-backlog.md) §2 — POC 2.3 state.
