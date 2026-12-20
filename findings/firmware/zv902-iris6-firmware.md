# G3 Iris6 `.fw` static format analysis (2026-12-20)

**Evidence:** STATIC (offline analysis of the 13 Pixelworks Iris6 display firmware
files in `fw-1400zv902/root_vendor/firmware/iris/` and the G3 `fw-1400`
userspace binaries `root/bin/iriscfg` and `root/lib64/libpwirispq.so`; no device
access). Local reproductions (`parse_iris_fw.py`, `inspect_binaries.py`,
`iris_summary.json`, `binary_constants.json`) are preserved at
`/home/lenny/.opendji-safe/g3-iris6-2026-12-20/`.

## 1. Result summary and inventory

The 13 files (639,324 B, **10 unique SHA-256**, not 8: `p11_*` and `p26_*` are
byte-identical for all three ccf files) use two related, fully parsable formats:

- **9 OCP packet-stream files** (`iris6.fw`, `iris6_ccf1/2.fw`, four each of
  `p11`/`p12`/`p26 *_ccf1b/2b.fw`): 317 packets total, all parse byte-exact to
  EOF.
- **4 `ccf3` raw-block files** (`iris6_ccf3.fw`, `p11`/`p12`/`p26
  *_ccf3b.fw`): 7 × 114-byte (57 × u16) blocks each, no header/checksum.

| File | Size (B) | SHA-256 (prefix) | Format | Packets/blocks |
|---|---:|---|---|---:|
| `iris6.fw` | 57,284 | `a5a14e1fc1f9…` | OCP packets | 89 |
| `iris6_ccf1.fw` | 141,568 | `6c571357c3c7…` | OCP packets | 49 |
| `iris6_ccf2.fw` | 3,144 | `c7196b58d1e3…` | OCP packets | 8 |
| `iris6_ccf3.fw` | 798 | `b9632d5a851f…` | ccf3 raw blocks | 7 |
| `p11_iris6_ccf1b.fw` / `p26_iris6_ccf1b.fw` | 141,568 | `2c3328904409…` | OCP packets | 49 |
| `p11_iris6_ccf2b.fw` / `p26_iris6_ccf2b.fw` | 3,144 | `2f67c4ec82d2…` | OCP packets | 8 |
| `p11_iris6_ccf3b.fw` / `p26_iris6_ccf3b.fw` | 798 | `85833ca56484…` | ccf3 raw blocks | 7 |
| `p12_iris6_ccf1b.fw` | 141,568 | `94eec020a37d…` | OCP packets | 49 |
| `p12_iris6_ccf2b.fw` | 3,144 | `9df3a8f60d79…` | OCP packets | 8 |
| `p12_iris6_ccf3b.fw` | 798 | `b9f00f13c91b…` | ccf3 raw blocks | 7 |

Full hashes/metadata: [`data/zv902-iris6-files.csv`](data/zv902-iris6-files.csv);
per-packet rows: [`data/zv902-iris6-packets.csv`](data/zv902-iris6-packets.csv);
per-block rows: [`data/zv902-iris6-ccf3-blocks.csv`](data/zv902-iris6-ccf3-blocks.csv).

## 2. Proven `.fw` container format

### OCP packet stream (32-byte little-endian header + payload)

| Offset | Field | Meaning |
|---:|---|---|
| 0x00 | magic u32 | `0x29` |
| 0x04 | last_flag u32 | `1` = last packet of a sequence/group, `0` = more follow (matches `iriscfg` `ocp_header._4_4_`) |
| 0x08 | reserved u32 | always `0` |
| 0x0c | type u32 | packet type (`0x80`, `0x82`, `0x84`–`0x86`, `0x89`, `0x8c` in `iris6.fw`; `0x81` ccf1; `0x83` ccf2) |
| 0x10 | opt_index u32 | option/variant selector (ccf1 0..5, ccf2 0..6, `iris6.fw` 43 distinct values) |
| 0x14 | length_words u32 | words including slot+addr header; `payload_bytes = (length_words-2)*4`; total packet = `32+payload_bytes` |
| 0x18 | ocp_slot u32 | target slot (e.g. ccf1 `0x0300000c`, ccf2 `0`, miscinfo `0x55555555`) |
| 0x1c | lut_addr/base u32 | target LUT/register base (ccf1 `0x8b64…`, ccf2 `0xf1480200`, miscinfo `0xaaaaaaaa`) |
| 0x20 | payload | `(length_words-2)*4` bytes |

### `0x8c` misc-info tail (all 9 OCP files end with it)

Type `0x8c`, `length_words=10` (32-byte payload), slot `0x55555555`, addr
`0xaaaaaaaa`; constants confirmed in `iriscfg` (`miscinfo_type=0x8c`,
`miscinfo_slot`, `miscinfo_base`, `miscinfo_packet_size`). Payload bytes
`0x18..0x1f` decoded as: `pcs_ver` u8 (`0x35` everywhere), year high/low BCD
(`0x20`+`0x21`/`0x22`), month (`0x01`..`0x05`), day BCD, `calibration_status`
u8, `panel_nits` big-endian u16. Decoded tails: `iris6.fw` = 2021-04-09,
cal=1, 540 nits; `iris6_ccf1/2.fw` = 2022-01-28, cal=2, 596 nits; `p11_ccf2b`
= 2022-05-25, 587 nits; `p12_ccf1b/2b` = 2022-04-22, 654 nits. This matches
live kernel `IRIS_LOG` values in the FreeFPV dmesg (`pcs_ver=00000035`,
`date=20220128`, `calibration_status=2`, `panel_nits=0254`). Bytes `0x00..0x17`
are zero in ccf files; `iris6.fw` carries a nonzero 24-byte blob
(`494c3e4e…9a000000`), consistent with kernel log fields for panel SN /
Change_ID (exact split unproven).

### CCF1 (`0x81`), CCF2 (`0x83`) and CCF3 (raw blocks)

- **ccf1**: 48 packets + miscinfo; `type=0x81`, `length_words=0x2db`, payload
  2916 B (729 u32), slot `0x0300000c`; 6 option groups × 8 packets, last_flag
  `0`×7 then `1`; LUT base addresses `[0x8b64, 0x96c8, 0xa22c, 0x28000, 0x28b64,
  0x296c8]` (`+0x3000` per packet) match `iriscfg` `calibratePanelV4` formula and
  `DAT_00106d00` table. Payload words are packed 10-bit RGB LUT coordinates
  (`R | G<<10 | B<<20`), 8×729 = 18³.
- **ccf2**: 7 packets + miscinfo; `type=0x83`, `length_words=0x68`, payload
  408 B (204 u16), slot 0, addr `0xf1480200`, opt 0 default + opts 1..6 from
  `inParm1..6.txt`; 12-bit gamma shorts.
- **ccf3**: 7 raw 114-byte blocks (57 u16) per file, no header/checksum; block 0
  matches `iriscfg` `crstk_init` repeated 6× + `0x09c4,0x1964,0x2af8` (`p11`/`p26`
  ends `0x2710`); kernel dmesg confirms `p11_iris6_ccf3b.fw has no checksum`.
  Current `iriscfg` code would append a 32-byte SHA-256 digest (830 B), but
  shipped files are 798 B and accepted by the kernel without checksum.

## 3. `iris6.fw` packet structure

89 OCP packets ending in the `0x8c` misc-info tail at `0xdf84`. Type counts:
`0x80` 22, `0x82` 3, `0x84` 12, `0x85` 27, `0x86` 23, `0x89` 1, `0x8c` 1;
option indices cover `0x00..0x04`, `0x10..0x12`, `0x18..0x1a`, `0x20`, `0x21`,
`0x30`, `0x31`, `0x40..0x44`, `0x50`, `0x60..0x63`, `0x70..0x73`, `0x80..0x84`,
`0xc1..0xc4`, `0xf1..0xf4`. `last_flag` cleanly separates single vs multi-packet
command groups (e.g. type `0x85` opt 0 = 10 packets, opt 1 = 1). Kernel dmesg
logs `iris_send_lut()` with `SDR2HDR_LUT`/`CM_LUT` indices looking like these
options, but exact type/opt→kernel-call mapping is a hypothesis because the
`pxlw-iris` kernel driver binary is not present in the extracted root trees.

## 4. Binary and variant evidence

- **`iriscfg`** generates `p25_iris6_ccf1b/2b/3b.fw` (and equivalent ccf
  streams) from `/vendor/etc/inparm/pxlw_iris6.mcf`, `inParm1..6.txt` and
  `LUT%d.txt`; packet constants, LUT base formula and misc-info writer match the
  on-disk files (recorded in local `binary_constants.json`). It contains no
  `iris6.fw` string, so `iris6.fw` is a separate static base firmware.
- **`libpwirispq.so`** contains PQ/color math only; no file I/O or `.fw`/`ccf`
  loader strings. `irisdbgc`/`irisdbgd` are I3C debug tools.
- **Variant differences:** `p11_*` == `p26_*` byte-for-byte; `p11` vs `p12`
  ccf1b payloads are identical, differing only in 3 misc-info tail bytes
  (month/day/nits: 2022-01-28 596 nits vs 2022-04-22 654 nits).
- **Limits/hypotheses:** exact `iris6.fw` type→LUT-call mapping, 18³ LUT logical
  layout, panel-SKU mapping and kernel parser internals remain open; checksum
  absence in ccf3 is proven from size + kernel log, generator-version difference
  is a hypothesis.
