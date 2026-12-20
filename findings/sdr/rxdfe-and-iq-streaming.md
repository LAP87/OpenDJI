# RXDFE Hardware Engine, Volatile AP Hook & USB 3.0 I/Q Streaming

**Confirmed live (retail Goggles N3 `e3t_zv300`, fw `01.00.0900` & Goggles 3 `e3t_zv902`, fw `01.00.1400`):**
1. **Volatile AP Cortex-M7 hook (`sdr/s2_ap_hook.c`):** Loaded into free AP ITCM `0x00051000` (`.bss` in former LK-SRAM `0x61180000`), adding MPU region `R12` (`0x73000000..0x733fffff` 4 MiB SHARERAM RW) and patching 1 word in `do_system_init` (N3 `0x00000890`: `0x00028781 -> 0x00051001`; G3 1400/1600 `za530_pro` `0x00000898`: `0x0000a625 -> 0x00051001` — the `{name_ptr,func_ptr}` row for `bsp_version_init`, historically labelled `STOCK_OMC_INIT`; the table's actual `omc_init` row is `0x89c`/`0x8a0 = 0x00022d91` and is NOT patched). Opens the unused CherryUSB **`usb0bulk10`** interface (`2ca3:1020` iface 10, `EP 0x0b` OUT / `0x8b` IN) **concurrently** with stock `dji_sdrs_agent` (`iface 4/7/8/9`) and the full L1C/CP/RFIC stack.
2. **USB 3.0 SuperSpeed throughput:** Up to **27.37 MB/s (`219 Mbps`)** (`CMD_READ_MEM`) and **25.60 MB/s** (`CMD_BENCH_TX`) on N3, and up to **27.47 MB/s** (`CMD_BENCH_TX`, 8 MiB in `291.2 ms`) on G3 over `usb0bulk10` via [`sdr/s2_usb3_ctl.c`](../../sdr/s2_usb3_ctl.c).
3. **Live 2×2 MIMO I/Q capture (`RXDFE2`/`RXDFE3` → Ch1 DMA → SHARERAM `0x731d8000`):**
   - `tap=1` (post-filter), 20 MHz (`bw=5`): **30.72 MSPS/antenna** (`245,760 B/ms` for `ANT2+ANT3`).
   - `tap=1` (post-filter), 10 MHz (`bw=4`): **15.36 MSPS/antenna** (`122,880 B/ms` for `ANT2+ANT3` — ideal for 8 MHz analog FPV video).
   - `tap=0` (raw ADC), 20 MHz: **61.44 MSPS/antenna** (`~491,520 B/ms`).
4. **Expanded Band 4 (5470.5–5969.5 MHz, 500 MHz continuous):** Volatile LK ITCM patch expands L1C Band 4 (`NF 0x08ec..0x0adf`), allowing `CMD_TUNE_5G` to lock onto any 0.5 MHz raster frequency across all 48 analog FPV channels (including Raceband R1–R8 `5658..5917 MHz` and Boscam E4–E8 `5645..5945 MHz`) in 90–165 ms.
5. **TXDFE and CP/TX-release writes:** `s2_ap_hook.c` write commands reach the mapped MMIO space, including `TXDFE` (`0x52080000..0x5209ffff`) and `CP/TX-release` (`0x50013150..0x5001315f`).
6. **Zero-copy `CMD_IQ_STREAM_RAW` (`cmd=13`, live-verified):** Feeds 64 KiB SHARERAM windows directly to CherryUSB DWC3 DMA without Cortex-M7 AXI copying, achieving **`25.52 MB/s`** live (`8 MiB` in `313.5 ms` over synchronous 64 KiB `USBDEVFS_BULK` on G3).

**Untested:** Live throughput scaling of `CMD_IQ_STREAM_RAW` (`cmd=13`) with pipelined async `USBDEVFS_SUBMITURB` (initial async attempt stopped at `256 KiB` / `18.08 MB/s` before sync `USBDEVFS_BULK` delivered `25.52 MB/s`); manual RX gain override via `g_link_ctx`. A full-field FM capture variant (candidate `cmd=16`; sync-aligned whole-field buffering before USB transfer, vs the per-sample phase streaming of `CMD_IQ_DEMOD_S8`, `cmd=15`) is scoped out until an on-device FPS/latency baseline exists for the live `fm_cvbs_demod` decode path (host reference: `25.02 dB` PSNR @ `242 fps`). Baseline method: `/proc/<pid>/stat` `utime+stime` delta over 10 s while the daemon is in analog mode (`frames` counts only `signal_db > -75` or `cvbs_ok` fields; `sdr-canvas.bin` = `921,664 B` = `640×360` ARGB + 64 B header, rewritten per loop). AP-hook command ids `1..15` are allocated in `s2_ap_hook.c`.

**Antenna-pickup trap (live, G3, 2026-12-08):** a VTX at `3 m` produced `rms=4819` on `ANT3` (`RXDFE3`, `mask 0x08`) vs `99` on `ANT2` (`antsurvey`), yet the daemon's `auto` antenna stayed on `ANT2` — every capture then demodulated `ANT2`'s WiFi bleed (`-87..-92 dBm`, torn B/W garbage) instead of the VTX. `ODJI_ANT=ant3` fixes it (`signal_db -40`, `link=1`, `hsync` locked). Steady scan hits at `-65 dBm` on exact WiFi channels (`5685`=`ch137`, `5853`≈`ch169`) are environment WiFi, not VTX — verify a channel with `antsurvey` per-chain RMS, not the scan hit list. A clean image needs ONE continuous capture (`s2_usb3_ctl iq <out> 0x1e8000 0x00103100 0x00000008` = `16.3 ms`, max SHARERAM window, ANT3 data lands in word 0); stitching captures seconds apart tears the picture (gap placement cannot bridge multi-second holes).

---

## 1. AP Cortex-M7 MPU Table (`0x00046f00`, `PRIVDEFENA=0`)

| Region | Base | Size | Permissions | Purpose |
|---|---|---|---|---|
| `R0` | `0x00000000` | 1 MiB | `AP=6` (**RO**), `XN=0` (RX) | AP ITCM (writes post-`bsp_init` trigger MemManageFault) |
| `R1` | `0x20000000` | 1 MiB | RW, XN | AP DTCM |
| `R2` | `0x40000000` | 512 MiB | RW, XN | Peripheral MMIO (`0x50020000`, `0x5204xxxx`, ...) |
| `R4` | `0x61000000` | 2 MiB | RW, XN | IPC + USBHEAP + 1 MiB free LK-SRAM (`0x61100000..0x611fffff`; hook `.bss` @ `0x61180000`) |
| `R5/R6/R7` | `0x70200000` / `0x71200000` / `0x72000000` | 1M / 1M / 512K | RW, XN | CP / L1C / DSP DTCM (directly reachable from AP) |
| **`R12` (added)** | **`0x73000000`** | **4 MiB** | **`RBAR=0x7300001c`, `RASR=0x1308002b` (RW, XN)** | Maps `shminfo` (`0x731b6850`) and I/Q DMA ring (`0x731d8000..0x733bffff`) |

---

## 2. RXDFE Hardware, Dump Engine (`0x50020000`) & L1C Tables

### Active Chains & Registers
- **Active N3 RX chains (`za530_lite`):** `RXDFE2` (`0x52043000`, `ANT2`) and `RXDFE3` (`0x52044000`, `ANT3`), ticking at `1000 Hz` (descriptor rings `0x71213680`/`0x71214a80`, 32 × 160 B). `RXDFE0/1` stay idle (`+0xb8 == 0`).
- **RXDFE/TXDFE DMA channel base:** `0x52081000 + ch * 0x3000` (stride `0x3000`, trigger `+0x64`; TXDFE range `0x52080000..0x5209ffff`).
- **Dump engine (`*(0x20001ddc)`, AP `0x71201ddc` → `0x50020000` Ch1):**
  - Clock/reset (`0x7301e358`): writes `0x40060` to `0x4000504c..0xb4` when `cfg` bit 8 = 0.
  - Release latched stop bit: `0x50020038 = 1 -> 0` (do **not** touch Ch0 `0x50013120/24`).
  - Configure Ch1: `+0x20 = 0x55aa`, `+0x24 = 0x00103100` (stock post-filter) or `0x00130001` (stock raw ADC, dst `0x731ffc00`, len `0x171400`), `+0x28 = len` ($\le \text{0x1e8000}$), `+0x2c = 0x731d8000`, `+0x5c = 0`, pulse `+0x30 = 1 -> 0`.
  - **Correction:** `0x00123100` is *not* a stock value. The stock L1C2 overlay only ever writes `0x00103100` and `0x00130001` (`dump-engine-cfg.md` §1); `0x00123100` is a hook hybrid (`14:12 = 3`, `17:16 = 2`) that happens to work. The cfg selects a tap point, not a rate — the rate lives in `bw` (`61.44/2^(6-bw)`), and the engine has no stride, divider, start-offset or sample-count register.
- **`RXDFE_DUMP_CTRL` (`0x71202e64`):** Disassembled from `l1c_bllk @ 0x15600..0x156ac`:
  - `+0x2e` → `[desc+0x9c]` bit 4 (`0` = raw ADC, `1` = post-decimation baseband)
  - `+0x2f` → `[desc+0x9c]` bit 5 (`0x20` = global dump enable)
  - `+0x30` → 4-bit `ant_mask` (`0x04` = `ANT2`, `0x08` = `ANT3`, `0x0c` = 2×2 MIMO)
  - Write `0x71202e6c = sf_count` (`0xffff` continuous) and `0x71202e64 = 1 | (tap << 8) | (ant_mask << 16)`.

### L1C `bw_code → Sample Rate` Table (`l1c_bllk.bin @ 0x47670..0x476c0`)

| `bw_code` | Samples / ms | Sample Rate | 1-Ant 16-bit I/Q | 2-Ant 16-bit I/Q | Use Case |
|---:|---:|---:|---:|---:|---|
| `0..2` | `0x0f00` (`3,840`) | `3.84 MSPS` | `15.36 MB/s` | `30.72 MB/s` | Narrowband (1.4–3 MHz) |
| **`3`** | `0x1e00` (`7,680`) | **`7.68 MSPS`** | **`30.72 MB/s`** | `61.44 MB/s` | **5 MHz BW — low-BW analog FPV (luma)** |
| **`4`** | `0x3c00` (`15,360`) | **`15.36 MSPS`** | **`61.44 MB/s`** | `122.88 MB/s` | **10 MHz BW — full color analog FPV (±7.68 MHz)** |
| `5` | `0x7800` (`30,720`) | `30.72 MSPS` | `122.88 MB/s` | `245.76 MB/s` | Stock O4 20 MHz |
| `6` | `0xf000` (`61,440`) | `61.44 MSPS` | `245.76 MB/s` | `491.52 MB/s` | 40 MHz / raw ADC (`tap=0`) |
| `7` | `0x1e000` (`122,880`) | `122.88 MSPS` | `491.52 MB/s` | — | 80 MHz |

### `g_link_ctx` (`0x20052a18`, AP `0x71252a18`, stride `0x4a80`)
- `+0x904` (`0x7125331c`): `bw_cfg` (`0x00040402` 10 MHz / `0x00050402` 20 MHz)
- `+0x90c` (`0x71253324`): `scan_freq_0`
- `+0x910` (`0x71253328`): `scan_freq_1`
- `+0x11..+0x18` / `+0x2f..+0x30` (written by `0x2c57e`/`0x2c5fc`): per-antenna gain/control bytes (candidate for manual AGC lock).

### AGC state table at `0x712861a4`+ (G3, live, 2026-12-08) — byte-sweep data INVALID
- The first byte-sweep at `0x712861b4`+ produced an rms correlation that is **void**: `s2_usb3_ctl r32` prints `0xADDR: VALUE` where `VALUE` has **no `0x` prefix**, so the sweep's `grep -oE '0x[0-9a-f]{8}'` parsed the **address**, not the value (fixed in `gain_sweep.sh` on `vibe/gap3-agc-gain`; value = last whitespace field).
- Live reads show the region is an **incrementing `u16` sequence** (`0x712861b8`=`00060005`, `0x712861bc`=`00080007` → 5,6,7,8 at even byte offsets) — L1C AGC state, **not** plain gain bytes. Sweep-induced rms jumps were AGC re-acquire transients, not gain control.
- Writes to `+0x14..+0x16` (now `0x082861b4`) **persist** (no self-heal over 16 s) but did **not** disturb lock: the daemon re-locked B8/ANT3 (`link=1`, `signal_db=-38`, `hsync=100`) with the trash in place.
- Honest path to manual gain/AGC lock: decompile L1C (plaintext images exist: `artifacts/sparrow2-plaintext/`, write sites `0x2c57e`/`0x2c5fc`) — `s2_usb3_ctl` also requires the **daemon stopped** (it owns the USB interface).

### Sample Format (`0x731d8000`)
Each sample pair is **8 bytes** (two complex little-endian `int16` words):
- Word 0 (`bytes 0..3`): `ANT2` (`RXDFE2`) `[I:s16, Q:s16]`
- Word 1 (`bytes 4..7`): `ANT3` (`RXDFE3`) `[I:s16, Q:s16]` (zero-padded when `ant_mask=0x04`)

---

## 3. Expanded Band 4 Tuning Map & Watchdog Rules

Stock Band 4 only covers `5725.5–5874.5 MHz` (`NF 0x09eb..0x0a80`). `s2_ap_bringup.py` patches L1C ITCM **during LK before boot**:
- `0x71047e30 = 0x00000000`, `0x71047e3c = 0x0adf08ec`, `0x71047e40 = 0x00537924` (`base_khz = 5470500`), `0x71047e48 = 0x00000000`
- `0x7104b054 = 0x00000888`, `0x7104b058 = 0x000008ec`, `0x7104b064 = 0x00000064`, `0x7104b068 = 0x000001f4`

Frequency formula: `f_MHz = 5470.5 + (nf - 0x08ec)` for `nf in [0x08ec, 0x0adf]` (`5470.5–5969.5 MHz`).

> **Critical runtime rules:**
> - **Never read/write `0x710xxxxx` (L1C ITCM) via AP hook at runtime** — causes AP hardfault and watchdog reset to stock. Only patch L1C ITCM from LK.
> - **Do not write out-of-band NF** (e.g. `0x09a8` without Band 4 expansion, or `0x040a`) into `g_link_ctx` scan slots — triggers an L1C assert and resets to stock.
> - **`CMD_SET_BW` restricts `bw` to `{4, 5}` (`10 MHz` / `20 MHz`):** Calling `CMD_SET_BW` with `bw=3` during idle scan triggered a subsequent Sparrow2 USB timeout/reset on G3; `CMD_RESTORE_DIGITAL` (`cmd=14`) safely restores stock scan slots for the compiled target (`0x7125331c..28` on N3, `0x71286ab0..c8` on G3).
> - **20 MHz follow-up (tinkerglass `feat/analog-20mhz-4ant`, G3 `01.00.1600`):** the O4 search
>   computes a receiver count that comes out as two at `bw=5`; replacing the call at
>   `0x7302f8a8` (`0xfe1ff7fb` → `0xbf004608`) keeps all four chains on. The ring is
>   `122,880 B` per 1 ms subframe at `bw=4` and twice that at `bw=5` (measured `122.1` and
>   `244.2 MB/s`), so an 8-subframe ring laps in `4 ms` at 20 MHz. The 20 MHz decoder path
>   averages sample pairs before taking every second and adds a one-sample click filter
>   (from OpenDJI PR #15). Not in OpenDJI's daemon yet; the receiver-count swap is a prototype and was kept out of the daemon.
> - **N3 `fw 0900` live 20 MHz check (2026-12-09):** `bw=5` + `iq` returned `1,966,080 B` in
>   `615.7 ms` (`3.04 MB/s`) and a following `streamraw` failed (`bulk IN -108`), leaving the
>   hook unresponsive until a re-bringup. 20 MHz is not stable on N3 with this hook; use
>   `bw=4` there.
> - **Bandwidth vs CPU streaming:** Optimized `CMD_IQ_STREAM_I8` (`64 KiB` bursts, `HOOK_RAM 256 KiB`) achieves `6.01 MB/s` (`decim=2`) and `8.23 MB/s` (`decim=1`, `4.12 MSPS` complex int8), capped by uncached Cortex-M7 AXI reads. `CMD_IQ_STREAM_RAW` (`cmd=13`) uses zero-copy DMA (`25–27 MB/s` bus class).

---

## 4. Goggles 3 (`e3t_zv902`, fw `01.00.1400`) Live Verification

- **Multi-target build (`-DTARGET_G3_1400`):** `sdr/build.sh` produces both `s2_ap_hook.bin` (N3 `0900`, `3,717 B`) and `s2_ap_hook_g3.bin` (G3 `1400`, `3,773 B`), auto-selected by `sdr/s2_ap_bringup.py`.
- **Verified G3 `RXDFE`, DMA packing & scan-cycle behavior (`wa521` + live VTX):**
  - **All 4 `RXDFE0..3` chains receive 5.8 GHz:** `RXDFE0..3` (`0x520410b8..40b8`) all tick at `1000 Hz` on G3, and capturing `ant=0x03` (`RXDFE0+1`) directly receives the live `5805 MHz` NTSC VTX (`rms ~ 1219/1252`, `15.5 kHz` H-sync `8.1x` over noise), confirming 4-chain 5.8 GHz hardware on G3 (`RXDFE2/3` work identically for 2×2 MIMO).
  - **`bw=4` DMA ZOH vs single-antenna packing:** With `ant=0x0c` (2 antennas) at `bw=4` (`15.36 MSPS`), the DMA engine shifts 64-bit pairs at `30.72 MHz` by holding each `15.36 MSPS` sample across 2 beats (`50%` zero-order hold duplicates). Using single-antenna `ant=0x04` (`ANT2`) or `ant=0x08` (`ANT3`) writes **true un-duplicated `15.36 MSPS` samples** in the `even` 32-bit words (`245,760` samples = `16.00 ms` per `0x001e0000` `CMD_IQ_CAPTURE`, vs `12.5 ms` ring laps if writing a `14.22 MB/s` `streamraw` file to tmpfs/eMMC).
  - **35 ms RFIC settle delay & O4 idle scan duty cycle:** `L1C_RF_CUR_NF` (`0x71248f7c`) updates ~15–30 ms before RFIC PLL/AGC unmutes; `tune_5g_sync()` waits `VTASK_DELAY(35)` post-lock for reliable first-shot `SCAN`/`TUNE`. In stock idle O4 search (`sdr state=6`), CP/L1C gates the 5.8 GHz receiver on a **~110 ms cycle** (`~51 ms` active 5.8 GHz / `~60 ms` off), observed in a `136.5 ms` `CMD_IQ_STREAM_I8` capture and handled cleanly by active-window retries in `s2_sdr_daemon`. Stock AGC stays steady across active `16 ms` FM-CVBS fields (`amp ~ 1554..1764`).
  - G3 L1C DTCM addresses: `L1C_DUMP_BASE_PTR=0x71202780` (`dump_id=0xc4670000`), `L1C_RXDFE_DUMP_CTL=0x71203634`, `L1C_RF_CUR_NF=0x71248f7c`, `g_link_ctx` stock scan slots `0x71286ab0..c8`.
  - G3 Band 4 expansion ITCM patch: `0x71047078=0`, `0x71047084=0x0adf08ec`, `0x71047088=0x00537924`, `0x71047090=0`, `0x710493f4=0x00000888`, `0x710493f8=0x000008ec`, `0x71049408=0x01f40000`, `0x7104940c=0x02270000` (halfword-aligned counts, preserving `band[6].count=0x0227`).
- **Measured G3 live performance:** USB 3.0 `bench` up to **`27.47 MB/s`**; `CMD_IQ_STREAM_RAW` **`25.52 MB/s`** (`8 MiB` in `313.5 ms`); R1/R4/R8 lock in **`92–163 ms`**; `RXDFE2/3` live I/Q capture at **`15.36 MSPS`** (`bw=4`, R8 `+36.5 dB` PSD over R1) and **`30.72 MSPS`** (`bw=5`); clean `<100 ms` restore to stock O4 hopping (`0x00050856` ↔ `0x00040a00`).
