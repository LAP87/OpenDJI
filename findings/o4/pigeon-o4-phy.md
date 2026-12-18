# Pigeon X450/X451 — O4 Ground-RX PHY, First Offline Pass

**Status: STATIC (2026-12-17) — images decrypted and data-mined offline; no
disassembly or live run yet. Source: LIVE root ADB on the bench ZV900 (Goggles 2,
"zv900 gl" Ver.05, 2026-12-16), read-only `adb pull` of the unit's own
`/vendor/modem_firmware/pigeon/cp.img` (sha256 `bbe8d7d5a7dc6c3a…f21421`,
pulled over the rooted unit's ADB), decrypted with the public o-gs
`TBIE-2020-02` key via `tools/pigeon/pigeon_unpack.py extract`
(`plain_cksum 0x8c8a192a` verified). Nothing was written to the device.

## 1. Core roles (from build strings)

| Image | Core | Size | Role evidence |
|---|---|---:|---|
| `X450` | XC4500_0 (TCM `0x12a04000`) | 827,584 B | **Sync + channel estimation**: PDSCH/BCH/RACH/RAR sync state machines ("pdsch sync type error", "BCH Sync work best ant error !!!", "rach/rar bw idx error"), `RxChEst` with deadlines ("DL RxChEst runs longer than 1.2ms", "UL … 1ms"), UL carrier-aggregation combine ("AlgoRxCaCombFdPreProcUl", "UL CA rxdfe group param error"), sync gate "sync: do not support bw<=5Mhz" / "Not Support DL 5M Sync!" |
| `X451` | XC4500_1 (TCM `0x12c04000`) | 477,344 B | **MIMO demod companion**: "DdMimoMemAllocLookup: invalid bw ind", "R1 don't soupport MIMO!", `AlgoSc2RxPriTask`/`AlgoSc2RxSecTask` (primary/secondary pair), "SRC bandwith error!!!", "DL/UL RxDemod runs longer than 1ms", per-channel RS checks (Puxch, SyncRs, SrsRs) |
| `RTOS` | P1 RTOS | 3,633,668 B | Scheduler + stack: `RRC_ACCESS_MEMORY_REQ`, `P_DIAG_HLC_ACCESS_MEMORY_REQ (mode 0-read,1-write)` (a live memory-access protocol — future probe path), **Opus** 48 kHz custom-mode audio decoder, video decoder → LCDC display push, "Cmodel: %s FPAG:%s" (FPGA cmodel dev artifact) |
| `PHYS` | config | 8,192 B | Mostly zeros + small header (`c0 1c 00 00 …`); decode pending |
| `RFNV` | RF NVRAM copy | 65,536 B | Band/calibration tables; decode pending |

Per-channel error vocabulary across both DSP images: **PDSCH, BCH, RACH/RAR,
PUCCH (`Puxch`), SRS, RTK beacon** ("rtk beacon bw idx error" — RTK corrections
ride the link), DL and UL both present. The goggles' die therefore carries the
complete O4 modem pair — receive *and* the control uplink.

## 2. Numerology table cluster (X450 `0x58030`)

Six-entry ladders, each doubling — one entry per bandwidth class (the `bw idx`
the error strings refer to):

```
0x58030  FFT:     128   256   512   1024  2048  4096
0x5803c  scale:     1     2     4     8    16    32
0x58048  cp_a:      5    18    36    72   144   288
0x58054  cp_b:      9    18    36    72   144   288
0x58060  cp_c:      4    20    40    80   160   320
0x5806c  cp_d:     10    20    40    80   160   320
0x58078  Q15 sin/cos twiddles (32767, 0, 32609, 62324, …)
```

Reading: LTE-style frame with a doubling subcarrier-spacing ladder.
LTE's own 20 MHz tops out at FFT 2048; **the 4096 entry is beyond LTE** — with
30 kHz SCS it is the 40 MHz / 61.44 MSPS class our G3 L1C table already shows
(`bw_code 6`), and with a doubled SCS the same FFT covers 80 MHz. The O4 air
units' FCC filings (SS3-DF3L290424/-DF3P290424) promise 10/20/40/60/80 MHz on a
1 MHz grid; the 60/80 MHz modes are either the doubled-SCS class or the UL CA
combine path. CP families `144·2^k` (plus 160/320-first-symbol variants, the
`cp_c/cp_d` rows) match LTE normal-CP structure; `cp_a/cp_b` (5/9 at the
narrowest class) are the short-CP variants.

## 3. Where the bandwidth constants are *not*

No N_RB arrays (`6,15,25,50,75,100,…`) and no Hz/kHz rate constants
(1.92–122.88 MHz) appear in either DSP image or the RTOS: bandwidth is carried
as an **index**, resolved through tables like the cluster above (and likely
further tables per channel type — "prsch bw idx error", "ul bw idx error" all
validate the index, not a value). The actual `bw_idx → sample rate / FFT / SCS`
selection therefore runs through indexed table loads in XC4500 code, not
literals. Data-level mining alone will not produce the full map; a
disassembler is the next step.

## 4. Sparrow2 cross-validation (N3, 2026-12-17)

The same mining run against the **N3's** decrypted Sparrow2 DSP
(`dsp_bllk.bin`, 244,800 B, sha `b1b0892e…`, the archive copy verified
live 2026-12-15) hits the **same cluster at `0x2f774`** — one class wider
and one size finer:

```
0x2f774  FFT:  64 128 256 512 1024 2048 4096 8192   (8 entries)
0x2f784  scale: 1  1  2  4  8  16  32  64
0x2f794  cp_a:  3 | 5 18 36 72 144 288 576
0x2f7a4  cp_b:  5 | 9 18 36 72 144 288 576
0x2f7b4  cp_c:  4 | 4 20 40 80 160 320 640
0x2f7c4  cp_d: 10 | ...
```

Identical build vocabulary on both dies: "wrong ifft size",
"pdsch sync type error", "sync: do not support bw<=5Mhz",
"RTK BEACON SYNC STATUS ERR!", "AlgoSyncRtkBchRsSymbDet",
"Illegal subband bitmap config!". **The O4 modem algorithm library is one
codebase family shared by Sparrow2 (N3) and Pigeon (G2/ZV900)**; Sparrow2's
table extends to FFT 8192 (the 160 MHz-class entry) and keeps a 64-FFT
finest class. The leading `3/5/4/10` words ahead of each CP ladder are
per-class minimums/sentinels. This makes the N3 the better first target for
live table dumps: its session-root is already proven on this bench unit
(`19/31` blackbox path) and its DSP loads at the known `0x73200000`.

## 5. Next steps

1. **XC4500 ISA tooling** — a new decoder (the Sparrow2 CEVA-X decoder from
   [dsp/README](../dsp/README.md) is a different core). XC4500 is CEVA's
   comm-DSP family; start from the public ISA manual and the twiddle-table
   addressing patterns as ground truth.
2. **Live probe path** — the RTOS exposes `P_DIAG_HLC_ACCESS_MEMORY_REQ`
   (0-read/1-write) and `RRC_ACCESS_MEMORY_REQ`; combined with the known
   `dji_hdvt_gnd` `hdvt_sdr_debug_read/write` surface
   ([pigeon-zv900-architecture.md](../sdr/pigeon-zv900-architecture.md) §"SDR owning
   surface") this gives a read/write window into the running DSPs — dump the
   live bw tables at runtime instead of guessing from static images.
3. **PHYS/RFNV decode** — 8 KB + 64 KB config blobs, likely band plan and
   cal data; correlate against the FCC SS3 test-report band edges.
4. **40C3 cross-check** — the December 2026 congress talk "From Silicon to
   Spectrum" recovered the O4 PHY from the *air-unit* side (uplink, downlink,
   broadcast; validated against RF captures). Our tables are the *ground* side
   of the same protocol; when the talk's materials land, diff their numerology
   against `0x58030`.

## 6. Methods & provenance

- Pull: `adb pull /vendor/modem_firmware/pigeon/cp.img` (rooted ADB, read-only).
- Decrypt: `python3 tools/pigeon/pigeon_unpack.py extract cp.img --ogs-path
  <dji-firmware-tools> --key-name TBIE-2020-02` (public o-gs key table;
  `plain_cksum` match confirms correct decryption).
- Mining: `strings -n 4..6` + u16/u32 byte-pattern scans for classic LTE
  tables (N_RB, FFT, sample-rate ladders); the only structural hit was the
  FFT/CP cluster at `0x58030`.
- Working copies in `/tmp/zv900/pigeon-cp/` (not committed; re-derivable from
  the unit with the commands above).

## 7. Air-unit profile images (za530) — key status

The N3 rootfs carries per-air-unit modem profiles (vendor modem_firmware/sparrow2/za530_lite and za530_pro; archive copies checked 2026-12-18).

| Image | SHA-256 prefix | Status |
|---|---|---|
| za530_lite dsp.img | bcf07066 | Byte-identical to the N3 own live-verified dsp.img: the O4 Air Unit Lite runs the same demod binary as the N3 Sparrow2, so the numerology cluster at 0x2f774 covers both sides of the link |
| za530_pro dsp.img | fa5afb25 | Sealed: plain_cksum mismatch under all six public TBIE keys (2018-07, 2019-11, 2020-02, 2020-04, 2021-06, 2021-08) |
| za530_lite l1c.img (BLLK at 0x71000000, L1C2 at 0x73018000, 2 chunks) | — | Sealed under the same six keys |

The L1C2 layer, which would carry the 60 and 80 MHz bw codes promised by the FCC filings and missing from the goggle L1C table, sits inside the sealed set. This locally confirms the generation split (hardware-bound key slots on O4-era modules) and leaves live dumping over root ADB as the remaining path to the air-side bw tables.
