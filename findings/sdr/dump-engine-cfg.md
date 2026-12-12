# The dump engine's cfg word: what it really selects, and a safe sweep plan

**Scope:** static analysis of the RXDFE dump engine (`0x50020000`) as programmed by
the stock L1C firmware, answering one question: **is there a decimation field, an
active-window field, or a lower-output-rate field that the AP hook does not use?**
No hardware was involved. Every claim below cites a file offset, a load address or
a live value already recorded in this repo.

Images used (plaintext, from `artifacts/sparrow2-plaintext/`):

| Image | Load address | Role |
|---|---|---|
| `l1c_bllk.bin` | `0x71000000` | L1C main image (PHY control, descriptor update) |
| `l1c_seg1.bin` | `0x73018000` | L1C2 overlay — **the only code that programs the dump engine** |

The base pointer lives in L1C DTCM at `0x20001ddc` (AP `0x71201ddc`) and holds
`0x50020000`. `l1c_bllk.bin` contains no reference to that word, so the engine is
configured exclusively by the L1C2 overlay — which is why the AP hook can drive it
without fighting stock code.

---

## 1. The complete register set the stock code touches

Two functions in the overlay write the engine. Addresses are `l1c_seg1.bin`
virtual addresses (file offset = address − `0x73018000`).

### 1.1 `0x7301e310` — arm (file `0x6310`)

```
7301e314  str  r1(=1),       [base + 0x08]
7301e316  lsls r1,#12
7301e318  str  r1(=0x1000),  [base + 0x14]
7301e31a  ldr  r0,=0x733c8610
7301e31c  str  r0,           [base + 0x18]
7301e31e  movw r4,#0x55aa
7301e322  str  r4,           [base + 0x20]
7301e324  ldr  r3,=0x4001e000
7301e326  str  r3,           [base + 0x48]
7301e328  movw r3,#0xffff
7301e32c  str  r3,           [base + 0x4c]
7301e32e  bl   0x7305a870        ; memset(0x731d7c00, 0x400)
7301e332  bl   0x7301ed48        ; zero 0x2002c7a4+4.. and 0x20001de8+4..
```

### 1.2 `0x7301e3b0` — program cfg / len / dst (file `0x63b0`)

```
7301e3c4  ldr  r1,[r2,#0x0c]  →  str [base + 0x28]     ; len
7301e3c8  ldr  r1,[r2,#0x08]  →  str [base + 0x2c]     ; destination
7301e3cc  ldrb r0,[r2,#1]  bfi r3,r0,#0,1              ; cfg bit 0
7301e3d2  ldrb r0,[r2,#2]  bfi r3,r0,#8,1              ; cfg bit 8
7301e3d8  ldrb r0,[r2,#3]  bfi r3,r0,#12,3             ; cfg bits 14:12
7301e3de  ldrb r0,[r2,#4]  bfi r3,r0,#16,2             ; cfg bits 17:16
7301e3e6  orr.w r1,r3,#0x100000                        ; cfg bit 20 forced
7301e3ea  str  r1,[base + 0x24]                        ; cfg
7301e3f0  str  r1(=0),[base + 0x5c]                    ; clear write pointer
7301e3f8  ldr/bic/str  [base + 0x30] bit0              ; deassert trigger
```

### 1.3 `0x7301e432` — the only two configurations stock ever uses (file `0x6432`)

```
if (arg == 0) { b1=1; b3=0; b4=3; dst=0x731ffc00; len=0x171400; }
else          { b1=0; b3=3; b4=0; dst=0x731d8000; len=0x1e8000; }
```

| | cfg | dst | len | bytes/sample |
|---|---|---|---|---|
| `arg != 0` | **`0x00103100`** | `0x731d8000` | `0x1e8000` | 8 |
| `arg == 0` | **`0x00130001`** | `0x731ffc00` | `0x171400` | 8 |

`0x00103100` is the value the AP hook uses for post-filter captures and
`0x00123100` is the value it uses for "raw ADC". **`0x00123100` is not a stock
value** — it is `0x00103100` with bits 17:16 changed from 0 to 2. It works (the
hook measured 61.44 MSPS), but it is a hybrid and should be treated as a probe,
not as documentation.

### 1.4 `0x7301e488` — the per-mode format words (file `0x6488`)

```
+0x0c = (b70&3)<<30 | (b69&3)<<20 | (b68&3)<<18 | (b6f&3)<<10
      | (b6b&0xff)<<4 | (b6a&0xf)
+0x10 = (b75&3)<<24 | (b74&3)<<22 | (b73&3)<<20 | (b72&3)<<18 | (b71&3)<<16
      | (b6e&3)<<10 | (b6c&3)<<6 | (b70>>2 & 3)
```

`bXX` are bytes of the block at `0x731b6850` (SHARERAM — the word the hook's
`CMD_PING` reads as "shminfo"). The mode selector `0x73052eb4` (file `0x3aeb4`)
writes those bytes per dump mode and then calls `0x7301e488`:

| Mode | `0x0c` | `0x10` | Notes |
|---|---|---|---|
| 0 | `0x00000000` | `0x00000000` | off |
| 1 | `0x00000cff` | `0x03f30c00` | live value recorded by `sdr/s2_iq_probe.py` |
| 2 | `0x000000ff` | `0x00300000` | live value recorded by `sdr/s2_iq_probe.py` |

The field layout (`0xf` at bits 3:0, `0xff` at 11:4, then 2-bit fields at 11:10,
17:16, 19:18, 21:20, 23:22, 25:24) reads like a 4-lane **enable bitmap plus a
per-lane format select**, and mode 1 enables everything. That is a hypothesis: no
symbol or log string names these fields. What is proven is the bit positions and
that the AP hook never writes them, so they hold whatever the stock overlay last
programmed.

### 1.5 The descriptor word `[desc + 0x9c]` (`l1c_bllk.bin` `0x15600`)

```
+0x9c bit 5      = dump enable
+0x9c bit 4      = tap (0 = raw ADC, 1 = post-decimation baseband)
+0x9c bits 3:2   = chains packed in the 8-byte beat (2*(n-1) for n <= 2,
                   else the chain index)
```

This is the second, independent "tap" control: the engine cfg's bits 17:16 and
this bit are both derived from the same decision in the stock flow. The AP hook
sets both (`cfg` and `L1C_RXDFE_DUMP_CTL` bit 8, which the L1C code maps onto
`+0x9c` bit 4).

---

## 2. Is there a decimation / window / rate field?

**No decimation field, and no start-window field.** The evidence:

1. **The engine has no stride, divider, start offset or sample-count register.**
   The block is a 32-word channel descriptor: enable, two format words, length,
   destination, trigger, reset, stop, and a write pointer. The only quantities
   the stock code varies between captures are `len` and `dst`. There is no
   register whose value is ever a fraction of the sample rate.
2. **The output rate is set upstream, by `bw`, not by the engine.** The L1C
   `bw_code → sample rate` table (`l1c_bllk.bin @ 0x47670`) gives 7.68 / 15.36 /
   30.72 / 61.44 MSPS for `bw = 3/4/5/6`, i.e. post-filter rate =
   `61.44 / 2^(6-bw)`. The engine just moves whatever the RXDFE produces.
3. **bits 14:12 cannot be a decimation ratio, because the raw/post ratio changes
   with `bw`.** Post-filter is 30.72 MSPS and raw is 61.44 MSPS at `bw=5`
   (ratio 2), but post-filter is 15.36 MSPS at `bw=4` (ratio 4). A fixed divider
   field cannot produce both, so the field selects a **tap point**, not a ratio.
4. **The mode words (`+0x0c`/`+0x10`) are per-lane enables/formats**, not a rate:
   mode 1 sets most 2-bit fields to 3 and the 4-bit field to `0xf`, mode 2 leaves
   them at 0 except bits 21:20. A rate control would not be spread over six
   independent 2-bit fields.

**What remains unknown** is the exact meaning of bits 14:12 (3 bits) and 17:16
(2 bits). The stock code only ever uses `14:12 ∈ {0,3}` and `17:16 ∈ {0,2,3}`.
`14:12 = 3` always accompanies the post-filter tap and `0` the raw tap, so the
most likely reading is "post-processing stage select" — but the hook's working
`0x00123100` (`14:12 = 3`, `17:16 = 2`) shows the two fields are *not* a single
2-state switch, and that a hybrid can be valid. That is exactly what a sweep is
for.

### Expected gain: none for throughput, possibly real for the M7 read budget

The analog loop is **USB/M7-bound, not A55-bound** (§11: `cpu_usb` 74–84 %,
`cpu_demod` 12–24 %, `in_mbps` 1.1–2.9 against the 15.36 MB/s the DFE produces).
A cfg field that lowered the *output* rate would not change the M7's per-sample
cost, because the M7 reads the ring, not the engine's output. What it *would* do
is tell us whether the engine can be made to emit fewer bytes per millisecond at
the same tap — the only lever that attacks the measured bottleneck (§15.1: the
uncached ring read plus loop overhead caps the loop at ~5 MB/s).

So: **expect 0 % frame-rate gain from the sweep itself; treat it as a capability
probe.** Anything that shows a decimated-but-valid stream is worth a follow-up
because it would cut the bytes the M7 must touch, which is the ceiling.

---

## 3. Safe sweep plan

### 3.1 Order of operations (never deviate)

1. `s2_usb3_ctl dumpregs` — record `+0x0c`, `+0x10`, `+0x14`, `+0x18`, `+0x48`,
   `+0x4c` **before** touching anything. These are the registers the hook does
   not program; if a candidate cfg wedges the engine, this is the state to
   restore.
2. `s2_usb3_ctl iq <out> 0x000f0000 0x00103100 0x08` — baseline: 8 ms,
   single antenna, stock cfg. Record `bytes`, `rms`, and whether the host demod
   still locks (`analog_offline host16 ...`, `hsync`/`cvbs`).
3. One candidate per command. After each: `ping` (must answer), then the same
   8 ms capture, then `dumpregs` again.
4. Any of these means **stop and re-bring-up** (`sdr/s2_ap_bringup.py`):
   `ping` fails, `dumpregs` shows `+0x5c` frozen at 0, `iq` returns `len=0`,
   or `+0x24` reads back a different value than was written.

`bw=3` already demonstrated that a bad DFE state needs a full bring-up (§11,
§15.2). Treat every cfg change with the same suspicion.

### 3.2 The candidates, in increasing risk

| # | cfg | Bits changed vs stock | Expected effect | Risk |
|---:|---|---|---|---|
| 0 | `0x00103100` | — | baseline post-filter, 8 B/sample | none |
| 1 | `0x00130001` | stock **raw** config | 61.44 MSPS, 2× the bytes | low — it is a stock value |
| 2 | `0x00123100` | `17:16 = 2` | raw ADC (hook's hybrid) | low — live-verified already |
| 3 | `0x00102100` | `14:12 = 2` | post-processing stage 2? | medium |
| 4 | `0x00101100` | `14:12 = 1` | stage 1? | medium |
| 5 | `0x00100100` | `14:12 = 0` with post tap | post-filter without stage select | medium |
| 6 | `0x00113100` | `17:16 = 1` | third tap value | medium |
| 7 | `0x00133100` | `17:16 = 3` | stock raw's tap with post's stage | medium |
| 8 | `0x00103900` | `11:8` bit 11 set | outside the known fields — **must be refused** | — |

The hook refuses anything outside `bit0 | bit8 | 14:12 | 17:16 | bit20`
(`dump_cfg_is_sane()`), so candidates 8+ are rejected with `0xe0000005` rather
than written. Sweeping `14:12` over `0..7` and `17:16` over `0..3` is 32 points;
run 0–7 first and only continue if every one returns a coherent stream.

### 3.3 How to tell a decimated-but-valid stream from a broken one

A cfg that halves the rate but keeps the tap produces a stream that is still
8 bytes per sample — the engine always packs 8 bytes per beat — so **byte rate is
not the discriminator**. Use these four, in order:

1. **Byte rate** `bytes/ms`. Expected at `bw=4`, 1 antenna: 122.88 B/ms
   (15.36 MSPS). At `bw=5`: 245.76 B/ms. Anything else means the engine changed
   its packing, not its rate.
2. **RMS of the captured words** (`s2_usb3_ctl iq` prints the first 8 words; the
   daemon's `antsurvey` prints RMS). A dead or zero-padded stream shows
   `rms ≈ 0` or a constant.
3. **Decode the known test signal.** PAL VTX → `set-standard pal`, capture 8 ms,
   `analog_offline host16 <file> <ppm> 15360000 0`, and read `hsync`/`cvbs` from
   the daemon. A valid but decimated stream keeps the 15,625 Hz line rate only if
   the *time base* is unchanged; if the line rate comes out halved, the engine
   decimated and the host must be told the new rate (`--fs`).
4. **Spectral check** (`sdr/iq_inspect.py`): the PAL chroma carrier must stay at
   4.43 MHz. If it moved to 2.2 MHz, the stream was decimated by 2 — that is a
   real decimation and a real finding.

A stream that is *decimated but aliased* (chroma folded) looks fine in RMS and
byte rate and fails only check 4. Do not skip it.

### 3.4 Recovery

* Engine wedged, `ping` still answers: `s2_usb3_ctl restore`, then re-tune, then
  `dumpregs`; if `+0x5c` still does not move, restart the daemon.
* `ping` fails: `python3 sdr/s2_ap_bringup.py` (≈45 s). The hook is volatile; a
  bad image resets the radio to stock, which is the safe state.
* Never leave a candidate cfg in place across a mode change. The daemon resets
  `g_dump_cfg` to `0x00103100` in `restore_digital_mode()` for this reason.

---

## 4. What is not in this tree

A bench-only hook implementation (`CMD_DUMP_CFG` 19 with magic `0x0D1B00CF` and
`CMD_DUMP_REGS` 21, a daemon `dump-cfg` switch, and `s2_usb3_ctl dumpregs`) was
written while this analysis was made, but it is **not merged**: the conclusion
below is that the sweep buys no frame rate, so the code would be dead weight in
the hook. The existing `iq <out> <len> <cfg> <ant> <sfc>` path already lets a
bench run pass any candidate cfg by hand, and `ping`/`r32` already read the
engine block.

If the sweep is ever run, the candidates and the recovery rules in §3 stand.
