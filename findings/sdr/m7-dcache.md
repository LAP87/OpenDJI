# D-cache for the M7 phase packer: mechanism, ring placement, bench plan

> **2026-12-21 status update:** The G3 1600 Sparrow2 plaintexts are decrypted and
> indexed (see [`../firmware/zv902-1600-radio.md`](../firmware/zv902-1600-radio.md)).
> The live probe on G3 `01.00.1600` made the quiet window eligible for `wm1695` and the
> shared `za530_pro`/1600 layout; `TARGET_G3_1400` remains excluded. The new 1600 variants
> `universal`/`wa030`/`wa530` follow the same compile-time 1600 ring/D-cache policy
> (`ODJI_RING_QUIET=0` when D-cache is off, `M7C_TARGET_G3_1600` when on); their packed
> scan/NF, search-hold and gain/DC layouts are live-validated, and their own live
> quiet-window probes returned `CONFIRMED` on 2026-12-20 (quiet window 0 changed bytes;
> `HARQRAM0` positive control moving; §2.3.1). The hooks now fit the 8 KiB slot in both
> modes (`7141/7137/7141` B default, `8120/8116/8120` B with `ODJI_M7_DCACHE=1`), so
> `build.sh` accepts both builds. Live D-cache validation found and fixed a CCSIDR
> off-by-one in whole-cache maintenance (`m7c_all` skipped the last set/way; §2.3.1);
> `wa030` passed a full pre-fix cached/uncached run, and on 2026-12-23 all three fixed
> `ODJI_M7_DCACHE=1` hooks were live-validated (bringup/tune/scan/bw/hold/gain/restore plus
> three paired uncached/cached `demods8` runs; cached ~4.5–5.0 vs uncached ~3.9–4.3 MB/s;
> CCR.DC clear, RNR13 RASR=0, restore `scan_bw=0x000403fc`).
> `ODJI_M7_DCACHE=1` remains off by default.
> **2026-12-23 N3 `1000` quiet-window probe:** `quiet_window_probe.py --adb ... --samples 30 --interval-ms 100` returned `CONFIRMED` on stock N3 `1000`/32056 (quiet `0x73340000..0x733bffff` 0 changed bytes; `harqram0` positive control moving; old `0x731d8000` negative control moving too). `TARGET_N3_1000` now uses the quiet ring by default. At that time its D-cache window was still refused because the stock cacheable MPU layout was not audited; the 2026-12-25 static audit below adds `M7C_TARGET_N3_1000_1300` and host tests. Live quiet-ring `demods8`/`streamraw`/`stream` checks are in [n3-sdr-baseline §11](n3-sdr-baseline.md#11-n3-1000-follow-up-quiet-ring-holdgaindc-pool-widen-ap8-and-cadence-2026-12-23). **2026-12-25 N3 `1300` probe:** same `CONFIRMED` verdict (quiet 0 changed bytes; `harqram0` 10,289,666 changed bytes/29 pairs; `shareram` 901,968/19); the shared N3 1000/1300 hook keeps the quiet ring default; **N3 `1300` live `ODJI_M7_DCACHE=1` preflight/A-B validation completed 2026-12-25** (§2.6; see [§13](n3-sdr-baseline.md#13-n3-1300-sdr-parity-daemon-ab-poolgate-cadence-and-privileged-metrics-live-2026-12-25)).
> **2026-12-25 N3 `1300` privileged metrics:** `dji_services` under Enforcing can read `sched_rt_runtime_us=950000`/`sched_rt_period_us=1000000`, `/proc/interrupts`, rtmon/offcpu_trace state and xHCI debugfs (`HCCPARAMS1.MaxPSASize=0xf`) without runtime permissive; see [§13](n3-sdr-baseline.md#13-n3-1300-sdr-parity-daemon-ab-poolgate-cadence-and-privileged-metrics-live-2026-12-25).
> **2026-12-25 N3 1000/1300 AP MPU audit:** N3 `1000`/`1300` AP plaintexts are identical, and the 12-entry stock AP MPU table at VA `0x37570` is byte-identical to N3 `0900` (`0x46f00`): enabled stock Normal regions are non-cacheable, stock AP leaves R13 free and does not write `CCR.DC`; the separate L1C core runs its own D-cache with a cacheable write-through region over the quiet window (coherence caveat). The earlier `119adba` CCSIDR `+1` fix and T11 last-set/last-way test were missing from this branch and were restored on 2026-12-25 (host model passes). Dedicated `M7C_TARGET_N3_1000_1300`, the checked-in AP-table fixture (`sdr/n3_ap_mpu_audit.py`) and T12 host-model coverage are now in this branch: `TARGET_N3_1000` maps to it only under `-DODJI_M7_DCACHE=1`, default `ODJI_M7_DCACHE=0` is unchanged, and G3 1400 stays refused. Live MPU/CCR preflight, quiet re-probe and gated A/B completed on N3 `1300` on 2026-12-25 (§2.6) and on N3 `1000` on 2026-12-25 (§2.7); the daemon bit-25 route and long soak were exercised separately (§2.8). See [N3 remaining coverage tracks](../firmware/n3-remaining-tracks.md) §5.
> Historical statements below that "G3 images are encrypted / cannot be analysed" refer to
> the pre-decryption state.

Port of the Tinkerglass D-cache technique into our AP hook, done offline: no hardware, no
adb, no network.  Everything below is either **read from source/images we have**
(`[static]`), **measured earlier on our own hardware** (`[measured]`, with the memo it
came from), **measured by them** (`[theirs]`), or **inferred** (`[inference]`).

Analysed tree: this worktree, rebased onto `origin/main` `841563d` (the first version of
this memo sat on `028f98b`; the brief named `1dc9a8b`, which is an ancestor of `841563d`).

Their code is read from the local checkouts `~/Projekt/Tinkerglass-PR125` and
`~/Projekt/Tinkerglass-upstream` (`mods/analog/hook/hook.c`).  Nothing is
copied; the technique is re-implemented in our own code.

---

## 0. The short version

1. **The ring is moved and the mechanism is ported.**  The streaming ring now lives in the
   quiet 512 KiB at `0x73340000` (`-DODJI_RING_QUIET=0` restores the old base), and that
   is **on by default** because the old placement overlapped stock's live I/Q DMA.  The
   D-cache itself is still **default-off**: `sdr/m7_cache.h` maps the same window
   write-back cacheable in MPU R13, invalidates, enables `CCR.DC`, maintains by set/way,
   and cleans + disables + drops the region on exit.  `run_iq_demod_s8` uses it when the
   hook is built `-DODJI_M7_DCACHE=1` **and** the command sets bit 25 of its `a3` word.
   With both switches off the built `s2_ap_hook.bin` / `s2_ap_hook_g3.bin` are
   **byte-identical** to `841563d` (`dd55b18…` / `951121b…`).
2. **The ring could not be cached where it was.**  The old 1.875 MiB ring at
   `0x731d8000` crossed three of stock's named SHARERAM buffers and two live stock I/Q
   blocks.  Caching it as-is reproduces exactly the artefacts the third party reported.
3. **The ring-placement answer is better than expected on N3 0900 and empty on G3 1400.**
   On N3 the stock AP's own partition table plus two independent code paths bound the
   stock I/Q pool to `0x73200000..0x7333ffff`; the 512 KiB at
   `0x73340000..0x733bffff` is addressed by nothing we can find.  On G3 1400 we have no
   plaintext M7 image at all, so the ring stays where it is and **the cache must not be
   enabled there**; the code refuses at run time.
4. **The window is 4 subframes, which is 4 ms at `bw=4`, not 2 ms.**  One subframe is
   122,880 B = 15,360 sample pairs × 8 B, and at `bw=4` two lanes deliver
   **122,880 B/ms**, so 4 subframes = 491,520 B = **4.000 ms** (2.000 ms at `bw=5`,
   245,760 B/ms).  The earlier version of this memo quoted the `bw=5` rate against `bw=4`.
   Four is the largest whole-subframe ring that still leaves a 32 KiB frame buffer inside
   the 512 KiB window.
5. **The model test proves the sequence, not the hardware.** Ten checks on a simulated
   8 KiB 4-way cache + 16-region MPU, including the window's exact first and last byte and
   the ring arithmetic; it has teeth (deliberate mutations each make it fail).  It cannot
   tell you anything about AXI behaviour, timing, or what the radio's own tasks do while
   `CCR.DC` is on.
6. **The window is quiet at run time — measured on the N3 (2026-12-12).**
   `sdr/quiet_window_probe.py` sampled the window, stock's `HARQRAM0` (positive control)
   and the old ring bottom (negative control) through `CMD_READ_MEM`: **0** changed bytes
   in the quiet window, **9,918,554** in `HARQRAM0` across 29 of 30 sample pairs, **0** in
   the negative control.  Verdict: `CONFIRMED`, the 512 KiB at `0x73340000` is safe.  The
   probe needs no new firmware, writes nothing, and its verdict logic is covered by a
   `--selftest` that CI runs.  Details in §2.3.

---

## 1. What was implemented

| File | What |
|---|---|
| `sdr/m7_cache.h` | Header-only, no libc, no hardware dependency: MPU region planner (power-of-two region + sub-region disable mask), RASR encoder, `m7c_on` / `m7c_off`, whole-cache maintenance by set/way, span clean/invalidate, the target/range gate, and the two cacheability interlocks (overlap, and core-wide). |
| `sdr/s2_ap_hook.c` | One ring-placement block (`ODJI_RING_QUIET`, default 1) that every streaming consumer uses; `#include "m7_cache.h"` under `ODJI_M7_DCACHE`; a `struct m7_cache_hw` over `REG32` + `cpsid i`; `run_iq_demod_s8` takes the cached path when `a3` bit 25 is set; `CMD_RESTORE_DIGITAL` calls `m7c_off` as a safety net. Compile-time checks tie the ring + frame buffer to the window `m7_cache.h` allows. |
| `sdr/test_m7_cache.c` | Host test T1–T12: simulated memory, cache, MPU, DMA master; exact window boundaries, ring arithmetic, CCSIDR last-set/way maintenance, and the exact 12-entry N3 1000/1300 AP MPU table (all non-cacheable, `m7c_on`/mapping/restore/rejections). |
| `sdr/n3_ap_mpu_audit.py` | Offline static audit fixture/selftest for the N3 1000/1300 12-entry AP MPU table: byte-identical to N3 0900, all non-cacheable, R13 free, exact quiet-window plan; optional local AP plaintext byte/literal checks (`--n3-1000-ap`, `--n3-1300-ap`, `--n3-0900-ap`). |
| `sdr/quiet_window_probe.py` | Bench probe: samples the window, stock's `HARQRAM0` (positive control) and the old ring bottom (negative control) through `CMD_READ_MEM`. `--selftest` covers the verdict logic. |
| `sdr/build.sh` | Runs both host tests and the AP MPU fixture selftest. |
| `sdr/s2_usb3_ctl.c` | `demods8 … --dcache` sets `a3` bit 25 and reports a refusal instead of a short read. |
| `.github/workflows/test.yml` | Runs the probe selftest in CI. |

### 1.1 The two switches

```c
#ifndef ODJI_RING_QUIET   /* ring placement: default ON, it is a correctness fix */
#define ODJI_RING_QUIET 1
#endif
#ifndef ODJI_M7_DCACHE    /* the cache itself: default OFF */
#define ODJI_M7_DCACHE 0
#endif
```

* Both off (`-DODJI_RING_QUIET=0`, cache off): `sha256sum s2_ap_hook.bin` is
  `dd55b187…f2fe6e` and `s2_ap_hook_g3.bin` is `951121bf…c3d5128d`, i.e. byte-identical
  to `841563d`.  Verified by building the base hook from `git show 841563d:sdr/…`.
* Ring move on, cache off (the default build): N3 image changes (the ring constants are
  in it); the G3 images stay byte-identical because `ODJI_RING_QUIET` is forced to 0 on
  both G3 targets — the window is unverified there.
* Cache on: current tree builds (2026-12-25, same toolchain) are N3 `1000`/`1300`
  default `9,185` B (sha256 `a211d8f2…`, byte-identical to 859692b) and
  `-DODJI_M7_DCACHE=1` `10,044` B (sha256 `e4f2b707…`); N3 `0900` default/cache
  `9,121`/`9,980` B; G3 `1400` `9,177`/`9,632` B; `wm1695` `9,109`/`9,972` B.
  Entry is still `0x00051000`, the N3 hook fits the 24 KiB ITCM slot
  (`0x51000..0x56fff`), and `arm-none-eabi-nm -u` is empty on all four targets
  (libgcc-free). The G3 `1600` new-variant hooks recorded in the 2026-12-21/23
  notes below are `7141/7137/7141` B default and `8120/8116/8120` B with
  `ODJI_M7_DCACHE=1` (`universal`/`wa030`/`wa530`) on their branch history.
* Even with the cache switch on, the old path is what an unmodified host gets: the cached
  path needs bit 25 of `a3`, which only `demods8 --dcache` sets.

### 1.2 The sequence

`m7c_on` (all under `cpsid i`):

1. `m7c_range_ok(target, base, len)` — the window must lie inside a range our own static
   analysis found free of stock references, and must be expressible exactly (§1.3).
2. `m7c_overlap_cacheable(base, len)` — walk all 16 MPU regions; if any enabled region
   other than R13 is Normal-cacheable **and overlaps the window**, refuse with
   `M7C_ERR_OVERLAP`.  This is the hazard the task names: that memory would be cached
   behind the back of whatever DMA owns it.  A region with sub-regions disabled is
   treated as fully overlapping (conservative).
3. `m7c_stock_cacheable()` — walk all 16 MPU regions; if **any** enabled region other than
   R13 is Normal-cacheable (`TEX∈{0,1}` and `C=1`), refuse with
   `M7C_ERR_STOCK_CACHEABLE`.  `CCR.DC` is a core-wide switch: a cacheable stock region
   anywhere would start allocating lines for memory stock hands to a DMA, which stock has
   no reason to clean.  Returns the region number so the hook can log it
   (`[ODJI-AP] dcache rc=-4 s=5 o=...`, shortened for the 8 KiB hook budget).
4. `RNR=13`, `RBAR = region_base | VALID | 13`, `RASR = XN|AP=3|TEX=001|C=1|B=1|SRD|SIZE|EN`,
   `dsb; isb`.
5. If `CCR.DC` is clear: **invalidate the whole cache by set/way (`DCISW`), then set
   `CCR.DC`**, `dsb; isb`.  Invalidate *before* enable because the contents of a disabled
   D-cache are architecturally undefined — a stale valid line must not be able to answer a
   read of memory the DMA has overwritten.

`m7c_off` (also under `cpsid i`): **clean+invalidate the whole cache (`DCCISW`) while still
enabled**, clear `CCR.DC`, `dsb; isb`, then `RASR[13]=0` and `RNR=12`.  Cleaning before
disabling means no dirty line can be stranded in a cache that is about to stop being
coherent.

Per frame, while the cache is on: `m7c_invalidate_all` (invalidate only — this core never
writes the ring, so there is nothing to write back) immediately before the ring reads, and
`m7c_clean_span` on the frame buffer immediately before `usb_send_all`.

Whole-cache maintenance reads `CCSIDR` at run time (sets = `[27:13]`, ways = `[12:3]`), so
it is 256 register writes on this part (64 sets × 4 ways, 8 KiB, 32-byte lines) and does
not hard-code the geometry.

### 1.3 Why the window is a planned region, not their constant

Their region is

```c
REG32(MPU_RBAR) = 0x73200000u | 0x10u | 13u;
REG32(MPU_RASR) = on ? 0x130b8729u : 0u;
```

`0x130b8729` decodes to 2 MiB at `0x73200000` with **SRD = 0x87**, i.e. sub-regions 0, 1, 2
and 7 disabled, so the cacheable span is `0x73260000..0x7337ffff`.  Their ring is
`0x732f0000..0x733a4000` (`PK_RING_BASE`, 6 × 122,880 B) and their frame buffer is
`0x733a4000..0x733b4000` (`PK_OUT_CACHED`).  So on their own branch **the last 144 KiB of
the ring and the whole frame buffer are outside the cached region**, despite the comment
that says the frame buffer is "inside R13".  Their quoted 12.4 cycles/sample at `bw=4`
was therefore measured with 80 % of the ring cached and the output buffer uncached.

That is a live inconsistency in their tree, not something to copy.  Our planner instead
derives the region from the window:

```
window 0x73340000..0x733bffff (512 KiB)
  -> region 0x73300000, 1 MiB, SRD = 0xc3  (sub-regions 0,1,6,7 off)
  -> RASR 0x130bc327
```

Every enabled sub-region is inside the quiet window and every stock structure below
(`0x73300000..0x7333ffff`) and above (`0x733c0000..0x733fffff`) falls through to the
non-cacheable R12.  Over-coverage is the thing that kills a cached ring, so the plan is
exact or `m7c_on` refuses.

---

## 2. Ring placement: the actual question

### 2.1 Method

Three independent sources, all offline:

1. **The stock AP's own SHARERAM partition table**, found in the AP DTCM dump
   `opendji-archive/artifacts/sparrow2-plaintext/ap_data_20000000.bin` at `0x20001470`.
   Entries are 24 bytes `{name[8], base, size, attr, pad}`.
2. **Constants that code actually loads from a literal pool** in the plaintext N3 0900
   images (`ap_bllk.bin`, `l1c_bllk.bin`, `cp_bllk.bin`, `dsp_bllk.bin`).  A plain byte
   scan produces many false positives (ASCII `"s2:…"`, and values that straddle two
   Thumb instructions), so the scan was inverted: decode every `LDR Rd,[pc,#imm]`, read the
   word it points at, keep the ones inside `0x73000000..0x733fffff`.  The scanner is
   `sdr/tools/shareram_refs.py` (`pool` mode; `bytes` mode is the raw scan).
3. **The code around the interesting constants**, disassembled with
   `arm-none-eabi-objdump -b binary -marm -M force-thumb`.

### 2.2 N3 0900 — established

**The stock AP thinks the whole 4 MiB aperture is partitioned into named buffers** `[static]`:

| name | base | size | note |
|---|---|---|---|
| `CPIOT` | `0x73000000` | `0x80000` | 512 KiB; `0x73080000..0x730fffff` is not in the table |
| `SHARERAM` | `0x73100000` | `0x100000` | contains `shminfo` at `0x731b6850` |
| `HARQRAM0` | `0x73200000` | `0x100000` | 1 MiB |
| `HARQRAM1` | `0x73300000` | `0x100000` | 1 MiB |

**Stock's I/Q pool is `0x73200000..0x7333ffff`** — two independent bounds agree:

* L1C programs **four descriptors 122,880 B apart** (`add r3, r2, r3, lsl #13` with
  `r3 = 15*i`, then `lsr #2` to store a word address) from `base` = `0x73200000` or the
  alternate `0x73280000` (`l1c_bllk` `0x712168d0` and `0x71216c78`; the loop is at
  `0x71216942`).  Four descriptors at that stride span `0x78000`, so the two blocks are
  `0x73200000..0x73277fff` and `0x73280000..0x732f7fff` — exactly the range the third
  party measured stock writing with their capture stopped, and exactly doubled at 20 MHz
  (`8 × 245,760 B` → `0x73200000..0x732effff`), which is what they measured too.
* L1C walks a **32-byte-entry list at `0x73200000`** and compares the entry field against
  **`0x73340000`** as the end (`l1c_bllk` `0x7121b330..0x7121b36c`), and the AP has a
  bounded copy `memcpy` into `[0x73200000, 0x73340000)` that logs
  `"ERROR:im read %u-%u error"` (`ap_bllk` `0x30a34`, bounds check at `0x30a44..0x30a48`).
  Two different cores, same upper bound.

**What else is inside the aperture** `[static]`, by loaded constant:
`0x73002800/0x73005000/0x7307f400` (both cores), `0x73100000`, `0x73112100`,
`0x73140000`, `0x7319xxxx`–`0x731bxxxx` (L1C mailbox/shared structs, `0x731b6850` ×22),
`0x731d0000..0x731d7fff` (L1C's own structures, ~20 pointers, ending just below our ring
base), `0x733c6000`/`0x733c9610` (CP), `0x733e0000..0x733f4800` (DSP).

**Therefore, on N3 0900:**

* `0x731d8000..0x733b8000` — the ring we used to ship — is **not** a stock buffer.  It
  is an arbitrary 1.875 MiB window that starts 160 KiB below `HARQRAM0`, runs through all
  of `HARQRAM0`, and ends 736 KiB into `HARQRAM1`.  The first 160 KiB is inside
  `SHARERAM`, the next 1 MiB is `HARQRAM0` (stock's live I/Q pool), and the last 736 KiB
  is the bottom of `HARQRAM1` — whose first 256 KiB is stock's `im read` target and whose
  top 256 KiB holds CP's `0x733c6000` and the DSP's buffers.
* The only 512 KiB in the aperture that **no stock image addresses** is
  `0x73340000..0x733bffff`: above the `im read` bound and the L1C list terminator
  (`0x73340000`), below CP's `0x733c6000`, far below the DSP's `0x733e0000`.
* `0x731d8000` is where the **dump engine** is expected to write (`shminfo` at
  `0x731b6850` holds `{1, 0x731d8000, 0x1e8000, …}`), so the *dump* destination is
  stock's own choice — but the two `HARQRAM0` blocks are written by a different engine
  and keep running whether or not we are capturing.

**What moved, and what did not.**  The placement block in `sdr/s2_ap_hook.c` now owns one
base and one ring length, and every streaming consumer derives from it:

| Consumer | Command | Ring before | Ring now | Why |
|---|---|---|---|---|
| `run_iq_demod_s8` | `CMD_IQ_DEMOD_S8` | 16 subframes (16 ms) | 4 subframes + 32 KiB frame buffer | the packer's discriminator needs whole subframes; this is the path the cache is for |
| `run_iq_stream_i8` | `CMD_IQ_STREAM_I8` | 16 subframes | 4 subframes | same DMA, same stock overlap |
| `run_iq_stream_raw` | `CMD_IQ_STREAM_RAW` | 1.5 MiB (12.8 subframes) | 4 subframes | zero-copy needs 64-byte slices; 0x78000 is one |
| `run_iq_capture` | `CMD_IQ_CAPTURE`, `ALIGN`, `ARM_ONLY`, tune probe | 1.95 MiB (16 ms) | **unchanged at `0x731d8000`** | the analog decoder wants 16 ms and no 1.9 MiB window in the aperture is quiet |

The one-shot snapshot path is the remaining overlap, and it is the path the default
`HOST_I16` analog route uses.  Moving it would cut the decoder's window from 16 ms to
4 ms, which is a decode regression, not a correctness fix; so it stays, and the bench
probe measures whether stock is actually writing through it.

### 2.3 N3 0900 — measured 2026-12-12

The probe ran on the N3 with the AP hook loaded (`za530_lite`,
`POST-SDRS_AGENT USB 3.0 PING OK`), 30 samples at 100 ms:

| Region | Bytes | Changed | Sample pairs |
|---|---:|---:|---:|
| `0x73340000..0x733bffff` (quiet window) | 524,288 | **0** | 0 |
| `0x73200000..0x73277fff` (`HARQRAM0`, positive control) | 491,520 | **9,918,554** | 29 |
| `0x731d8000..0x731fffff` (old ring bottom, negative control) | 131,072 | 0 | 0 |

**CONFIRMED**: the quiet window held while stock's `HARQRAM0` kept moving.  Two
questions closed at once — the 512 KiB at `0x73340000` is safe to use as the ring /
cache window, and stock's two live I/Q blocks are written continuously while the hook
runs.  (The positive control also means the default 16 ms `CMD_IQ_CAPTURE` path, which
still lives in `HARQRAM0`, is exposed to those writes; that is the next thing to
measure, not this probe.)

Still not established:

* **Whether the dump engine tolerates a non-`shminfo` base.**  We program `+0x2c`
  ourselves already (`0x731d8000`), so re-pointing it is the same register write, but no
  capture has ever been taken at `0x73340000`.
* **What a 4-subframe ring costs the packer.**  Their measurement says a non-integral ring
  costs ~5 % and a glitch per lap; we stay integral.  But the loop's lap guard keeps only
  `ring_len / 4` of fresh data when the reader falls behind, so a 4-subframe ring gives
  1 ms of contiguous phase per iteration instead of 4 ms on the old 16-subframe ring.
  With the cache on (≈15.36 MB/s of phase) the reader keeps up and the duty recovers;
  uncached it drops more often.  That trade is measurable in step 2, not offline.

### 2.3.1 G3 1600 `universal`/`wa030`/`wa530` — measured 2026-12-20

Probe run on the G3 in SD-OS root ADB with each new-variant hook staged at
`/data/local/odji`, after `s2_ap_bringup.py` and with no daemon running,
`s2_usb3_ctl` read via `quiet_window_probe.py --adb G3SDADB --tool
/data/local/odji/s2_usb3_ctl --samples 30 --interval-ms 100`:

| Variant | Quiet `0x73340000..0x733bffff` changed | `HARQRAM0` changed / pairs | Old-ring negative control | Verdict |
|---|---:|---:|---:|---|
| `universal` | **0** | 11,686,964 / 29 | 0 | **CONFIRMED** |
| `wa030` | **0** | 11,592,470 / 29 | 0 | **CONFIRMED** |
| `wa530` | **0** | 11,329,697 / 29 | 0 | **CONFIRMED** |

All three have the same `M7C_TARGET_G3_1600` window policy as `wm1695`. The
quiet-window question is cleared.

**Size fix (2026-12-20/21).** The three new 1600 hooks now build in both modes
within the 8 KiB copy from `0x51000` (wa030 AP rodata starts at `0x53000`):
default `7141/7137/7141` B and `ODJI_M7_DCACHE=1` `8120/8116/8120` B
(`universal`/`wa030`/`wa530`, GCC 16.2 `-Os -flto`). The reductions were:
outlining the shared RXDFE dump-engine stop/arm/L1C-start sequences used by
capture/stream/demod, shortening the hook log strings, and omitting the
bench-only `CMD_IQ_CAPTURE_ALIGN` command (and its `fm_sync_detect`/`iq_wrap`
helpers) on the three new 1600 targets via `ODJI_TARGET_G3_1600_NEW`; packed
scan, tune/scan/bw, hold/gain/DC, IQ capture/stream/demod, dump, ping and the
D-cache path all remain. `build.sh` enforces <=8192 B in both modes.

**Live D-cache run on G3 build 38460, 2026-12-20 (pre-fix binary unless noted).**
Each variant was staged from `/data/local/odji` with
`s2_ap_bringup.py --product e3t_zv902 --variant <name>` (D-cache hook, sizes
were `8104/8100/8104` before the CCSIDR fix):

* `wa030`: bringup/ping, `tune 0a3b` (`lock_ms=140`), `bw 4`, `scan 0a3b`,
  `hold status/on/off`, `gain 44 slowdc` / `gain stock` (`status=0`),
  `restore` (`scan_bw=0x000403fc`), `iq` dump (262144 B, 21.18 MB/s),
  `stream` (131072 B, 7.92 MB/s), `streamraw` (131072 B, 14.74 MB/s) and
  `demods8` uncached/cached pairs all completed. Three `demods8 0x40000
  0x04 0 --dcache` runs returned 262144 B phase each and no `0xe0000005` at
  `4.93/4.60/4.82` MB/s vs uncached `4.41/4.32/4.30` MB/s. After the runs
  `r32 0xe000ed14` = `0x00040200` (CCR.DC clear), RNR=13 RASR = 0, and
  `ping` reported `dump_dst=0x73340000`.
* `universal`: bringup/ping, tune/bw/scan, hold/gain/restore, IQ dump,
  stream, streamraw and uncached `demods8` (4.44 MB/s) all succeeded; the
  first `demods8 --dcache` dropped the AP/USB endpoint (`bulk IN rc=-108`).
  Root cause found offline: `m7c_all` used the raw CCSIDR NumSets and
  Associativity fields, which ARMv7-M encodes minus one, so it maintained
  only 63 sets × 3 ways and left the last set and last way stale/dirty.
  `m7_cache.h` now adds one and `test_m7_cache.c` T11 plants a stale and a
  dirty line in the last set/way to cover both invalidate and clean.
* `wa530`: bringup/ping and hold status/on/off worked, but `tune 0a3b` timed
  out (`cur_nf=0`, `lock_ms=800`), `scan` got `nsamp=0`, and `gain 44 slowdc`
  returned `0xe0000005` (stock-table validation failed); subsequent stream
  commands timed out and the hook endpoint disappeared. Shortly afterwards the
  G3 itself dropped off SD-OS ADB into the stock USB composite without
  `G3SDADB` (no further live commands were issued; N3 was never touched).

**Fixed-binary live re-run on G3 build 38460, 2026-12-23.** All three fixed
`ODJI_M7_DCACHE=1` hooks (`8120/8116/8120` B, with the corrected CCSIDR
maintenance) were staged from `/data/local/odji` and exercised end-to-end:
bringup/ping, `tune 0a3b`, `bw 4`, `scan 0a3b`, `hold status/on/off`,
`gain 44 slowdc`/`gain stock`, `restore`, `iq`, `stream`, `streamraw`, and
three uncached/cached `demods8 0x40000 0x04 0` pairs each. Every `demods8`
returned 262144 B. Cached vs uncached phase rates: `universal` `4.98/4.51/4.68`
vs `4.28/3.89/4.13` MB/s; `wa030` `4.66/4.72/4.90` vs `4.23/4.30/4.18` MB/s;
`wa530` `4.68/4.70/4.68` vs `4.26/4.35/4.07` MB/s. After each variant
`r32 0xe000ed14` = `0x00040200` (CCR.DC clear), RNR=13 RASR = 0, and `ping`
reported `dump_dst=0x73340000`; final restore returned `scan_bw=0x000403fc`
and no daemon remained. `wa030`/`wa530` `gain` returned `status=0`; `universal`
had one transient `0xe0000005` on its first combined gain call and then passed
on the diagnostic and two repeat runs (DC readback `01000100`/`01000001` ->
`00000100` -> restored). Because each live `demods8` captures fresh RF noise,
cached/uncached files are not expected to be bit-identical. Evidence:
`/home/lenny/.opendji-safe/g3-1600-live/dcache-20261223/` (+ `dcache-diag*`).
A separate clean `universal` rerun on 2026-12-23 completed all 26 commands on
attempt 1 with no retries and no `0xe0000005` (evidence
`/home/lenny/.opendji-safe/g3-1600-live/dcache-universal-clean-20261223/`);
its three pairs measured 4.20/4.27/4.46 MB/s uncached vs 4.62/4.66/4.28 MB/s
cached (mean 4.31 vs 4.52 MB/s; pair 3 was noise-limited).
`ODJI_M7_DCACHE=1` stays off by default.

### 2.4 G3 1400 — nothing established

The G3 M7 images in the archive (`opendji-archive/artifacts/g3-1400/sparrow2/{ap,l1c,cp,dsp}.img`,
also under `zv300-0900/…`, `sdr-research/sparrow2-fw/…`) are all the DJI container
`"IM*H" … PRAK/TBIE`, i.e. **encrypted**; they are decrypted in the boot chain on-device
(`sdr/s2_ap_bringup.py` stages `ap.img` "decrypted @ 0x400" via the device).  There is no
plaintext G3 L1C/CP/DSP anywhere in the archive.

So for G3 1400 the only facts are the live-verified symbol addresses
(`findings/root-and-security/g3-root-and-comparison.md` §2): `L1C_DUMP_BASE_PTR`
`0x71202780`, `L1C_RXDFE_DUMP_CTL` `0x71203634`, `IQ_DUMP_DST` `0x731d8000`, MPU `R12`
with `n_used=12`.  The layout differs from N3 (different offsets), so **the N3 block
addresses must not be assumed**, and the G3 1600 numbers in
`tinkerglass-4ant-20mhz.md` are another unit and another firmware.

**Conclusion for G3 1400: do not enable, and do not move the ring.**  `ODJI_RING_QUIET` is
forced to 0 on `TARGET_G3_1400` (a hard override, not a default), so the G3 1400 image stays
on the old ring.  `m7c_range_ok` returns `M7C_ERR_RANGE` for every window on
`M7C_TARGET_G3_1400`, so the hook answers `0xe0000005` and leaves the uncached path in
place.  That is deliberate: the safe answer without a plaintext image is "no"; G3 1600 is
eligible per §2.3.1.

### 2.5 N3 1000/1300 — static AP MPU audit and target policy (STATIC, 2026-12-25)

**Evidence (STATIC; no live cache run).** N3 1000 (build 32056) and N3 1300
(build 38448) live LK dumps contain byte-identical 316,716-byte AP plaintexts
(MD5 `7496ace034dd2190b26c8501306b7697`). Their 12-entry stock AP MPU table at VA
`0x37570` (file offset `0x37170`; AP load base `0x400`) is byte-identical to the
N3 0900 table at VA `0x46f00` (file offset `0x46b00`). The table-init loop at AP
VA `0x28508` (file `0x28108`) walks 16-byte entries
`{u8 region, pad[3], u32 base, u32 size_bits, u32 rasr_attrs}`, writes
`RBAR = (base & ~31) | VALID | region` and `RASR = size_bits | rasr_attrs`, then
enables `MPU_CTRL`. The N3 1000/1300 AP plaintext has no D-cache maintenance
register literal; its single `0xe000ed14` literal is used as the register-window base for
`RNR`/`RBAR`/`RASR` (`+0x84`/`+0x88`/`+0x8c`), not as a `CCR` write. Stock uses
R0..R11, R13 is free, and no stock region overlaps the quiet window (R11's
recorded base is the window end `0x733c0000`).

| Region | Base | Size | RASR | Type |
|---|---|---|---|---|
| R0 | `0x00000000` | 1 MiB | `0x06080027` | Normal non-cacheable, AP=6 RO, XN=0 |
| R1 | `0x20000000` | 1 MiB | `0x13080027` | Normal non-cacheable, RW XN |
| R2 | `0x40000000` | 512 MiB | `0x13010039` | Device shareable, RW XN |
| R3 | `0x52000000` | 128 KiB | `0x13010021` | Device shareable, RW XN |
| R4 | `0x61000000` | 2 MiB | `0x13080029` | Normal non-cacheable, RW XN |
| R5 | `0x70200000` | 1 MiB | `0x13080027` | Normal non-cacheable, RW XN |
| R6 | `0x71200000` | 1 MiB | `0x13080027` | Normal non-cacheable, RW XN |
| R7 | `0x72000000` | 512 KiB | `0x13080025` | Normal non-cacheable, RW XN |
| R8 | `0x733ec000` | 16 KiB | `0x1308001b` | Normal non-cacheable, RW XN |
| R9 | `0xe0000000` | 1 MiB | `0x13000027` | Strongly ordered, RW XN |
| R10 | `0x73000000` | 512 KiB | `0x13080025` | Normal non-cacheable, RW XN |
| R11 | `0x733c0000` | 512 KiB | `0x13080025` | Normal non-cacheable, RW XN |

(9 Normal non-cacheable / 2 Device / 1 Strongly ordered; every enabled region has
`cacheable=0` under the `m7c_rasr_cacheable()` rule. R11's 512 KiB SIZE field with
base `0x733c0000` is not naturally aligned; it is non-cacheable either way and
cannot make the window cacheable. Live preflight reads the actual RBAR/RASR.)
There is no N3 1000/1300 DTCM dump, so the live preflight in §4.1 is still
mandatory; the static table is the basis for the target policy, not a substitute
for reading the unit.

**Separate L1C core (record, not an AP-cache blocker).** N3 1000/1300 L1C init at
`0x710416e4` sets R0..R9, clears R10, enables MPU and then enables L1C D-cache
(`CCR.DC` write at `0x710417d4`). L1C R5 maps `0x73000000..0x733fffff` 4 MiB Normal
write-through cacheable (`RASR=0x0306002b`), with R7/R8/R9 overrides below it; the
quiet window is inside that stock-cacheable L1C region while L1C D-cache is on.
N3 0900 has the same layout except R8 SRD disables its top 32 KiB sub-region
(`0x03038023` vs `0x03030023`). The hook toggles only AP cache, so this is a
coherence caveat (covered by the quiet-window probe), not a direct conflict; N3
0900 was validated in that state.

**Target policy, build and host tests.** `sdr/m7_cache.h` defines dedicated
`M7C_TARGET_N3_1000_1300`, which accepts the same quiet window/plan as
`M7C_TARGET_N3_0900` (`0x73340000..0x733bffff`; 1 MiB region at `0x73300000`,
SRD `0xc3`, RASR `0x130bc327`). `sdr/s2_ap_hook.c` maps `TARGET_N3_1000` (shared
by N3 1000/1300) to it only under `ODJI_M7_DCACHE=1`; `M7C_TARGET_G3_1400` stays
refused and N3 0900 behavior is unchanged. `ODJI_M7_DCACHE=0` stays the default and
the N3 1000/1300 default hook binary is unchanged in bytes and behavior (`9,185` B,
sha256 `a211d8f2…`). The `ODJI_M7_DCACHE=1` N3 1000 hook is `10,044` B (sha256
`e4f2b707…`), entry at `0x00051000`, well inside the 24 KiB ITCM slot
(`0x51000..0x56fff`), and `arm-none-eabi-nm -u` is empty. The cached path still
requires `a3` bit 25, so an unmodified host runs the uncached path even in the
D-cache build.

`sdr/n3_ap_mpu_audit.py --selftest` checks the checked-in exact 12-entry raw table
fixture, byte-identical equality with the N3 0900 fixture, all enabled regions
non-cacheable, R0..R11 only, R13 free, exact quiet-window plan, and the R12 hook
mapping; optional `--n3-1000-ap`, `--n3-1300-ap`, `--n3-0900-ap` verify local
plaintext files at file offsets `0x37170`/`0x46b00` and the absence of cache
maintenance register literals. `sdr/test_m7_cache.c` T4 covers the new target gate
and T12 loads the exact 12-entry table into the model: `m7c_stock_cacheable()==0`,
`m7c_overlap_cacheable()==0`, `m7c_on()` OK with exact R13 mapping and CCR.DC set,
R0..R12 unchanged while cached, `m7c_off()` restores CCR/RNR/RASR/regions, and
G3 1400/old-ring/misaligned/out-of-window rejections refuse without touching
state.

### 2.6 N3 1300 live preflight, quiet probe and A/B (LIVE, 2026-12-25)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`, build `38448`, slot 2, Enforcing, root ADB `u:r:su:s0`, boot_id `9545f76b-364e-44f5-8868-89c9bd4b8945` |
| Method | **LIVE** strict volatile bring-up with the `ODJI_M7_DCACHE=1` hook, full read-only AP MPU/CCR preflight, 30-sample quiet probe, smoke, 8 interleaved 256 KiB pairs, 3 x 1.5 MiB pairs, phase-stream corruption analysis, register/table re-check, stock radio restore and stage cleanup; fresh double-verified minimal backup (`env`, `boot0`, `boot1`, `panic`) in `backup/` |
| Evidence | `/home/lenny/.opendji-safe/n3-reground-20261225/dcache-live-20261225/` (`02b-build-artifacts.txt`, `04-bringup-1300-dcache.log`, `06-mpu-table-live.txt`, `07-quiet-probe.json`, `08-smoke.txt`, `09-ab-8pairs.log`/`.json`, `10-corruption-analysis.*`, `11-long-1536k.txt`, `11b-long-repeat-pairs.txt`, `12-post-mpu-table.txt`, `13-pre-cleanup.txt`, `14-cleanup-radio.log`, `15-final-device-readonly.txt`, captured phase files under `ab/`) |

**Build and bring-up.** `ODJI_M7_DCACHE=1 sh sdr/build.sh` produced
`s2_ap_hook_n3_1000.bin` **10,044 B**, SHA-256
`e4f2b707e8fbc88eb4d2b48df9db0eeab0d09047bc3aedbe85ac50a9cae4f2b1`, entry
`0x00051000`, no undefined symbols. A strict bring-up with `--stage-dir
/data/local/odji` and the verified 1300 `za530_lite` image set (`ap.img` 317,344 B
md5 `fd48d154…`, `l1c.img` 647,072 B md5 `1d3c9e2b…`) installed the hook, expanded
Band 4, logged `[ODJI-AP] omc_hook ret=0` / `usb0bulk10 OPEN OK`, enumerated
`2-1 2ca3:1020` 5000M, and returned pre/post-service `PONG`.

**Active radio-variant anomaly and CP-NVRAM side effect (recorded, not hidden).**
At session start the unit's active root radio set was **`wa020`**, not
`za530_lite`: `/cali/sdr/nvram/pigeon_current_type` read `wa020`,
`/vendor/modem_firmware/sparrow2/ap.img` was 315,264 B md5 `fc61e678…` hardlinked
to `wa020/ap.img`, `l1c.img` 628,032 B md5 `fd4d4f47…`, and active
`cp_nvram.bin` md5 `b1cc545f…` was hardlinked to `nvram_wa020/cp_nvram.bin`
(mtime 17:19). Earlier 16:41 evidence had the root linked to `za530_lite`; this
change predates this D-cache session and was not made by the D-cache harness. The
verified `za530_lite` 1300 image set was still present under
`/vendor/modem_firmware/sparrow2/za530_lite/`; the session staged that variant
with a one-off host copy of `s2_ap_bringup.py` that also staged
`/cali/sdr/nvram/nvram_za530_lite/cp_nvram.bin` (md5 `9f9ce196…`) instead of the
active type's CP NVRAM (no `/vendor` or `/cali` write was issued by the harness).
`pigeon_current_type` remained `wa020`; when stock `dji.sdrs_agent_service=1`
started it logged `save cp-nvram info result: 0` and the active hardlinked
`/cali/sdr/nvram/cp_nvram.bin`/`nvram_wa020/cp_nvram.bin` changed from md5
`b1cc545fbb9b3087817af38476f08f98` to `1b66394ca10c27ff8c807bfdc34e2ecb` at
21:24:57. The pre-session bytes were not captured by the minimal backup and are
not recoverable from local files; a 12 Dec 2026 full `cali.img` backup holds an
older wa020 CP-NVRAM image (md5 `2bba7a71045a6a7349fd1306a0f45d7c`). This is a
live variant-mismatch hazard: starting the stock service with another staged
radio set writes that radio's CP NVRAM over the active type's file. The
operator subsequently switched the UI target back to **O4 Air Unit**, which
re-linked `/vendor/modem_firmware/sparrow2/ap.img` and `l1c.img` to
`za530_lite` (`pigeon_current_type=za530_lite`, root AP md5 `fd48d154…`, L1C
md5 `1d3c9e2b…`) and made active `/cali/sdr/nvram/cp_nvram.bin` hardlink to
`nvram_za530_lite/cp_nvram.bin`; the altered `nvram_wa020` copy remains inactive.
Evidence: `16-post-target-switch-readonly.txt` and `final-readonly.txt` in the
same directory. A restore of the old `wa020` bytes still belongs to the
operator if that target is used again.

**Read-only MPU/CCR preflight.** `CCR=0x00040200` (DC bit 16 clear),
`MPU_TYPE=0x00001000` (16 regions), `MPU_CTRL=0x00000001`, `MPU_RNR=0x0c`,
`CCSIDR=0xf007e019` (64 sets x 4 ways). The live 16-region table matched the
static §2.5 audit exactly: R0..R11 bases/RASR identical, R12
`0x73000000`/`0x1308002b` non-cacheable, R13..R15 `RASR=0`, and RNR was restored
to `0x0c`. A full repeat after all runs was identical.

**Quiet probe and smoke.** `quiet_window_probe.py --adb 987654321ABCDEF
--samples 30 --interval-ms 100` with `ODJI_STAGE_DIR=/data/local/odji` returned
**`CONFIRMED`**: quiet `0x73340000..0x733bffff` had **0 changed bytes / 0 pairs**
while `harqram0` moved 10,202,129 bytes/29 pairs and `shareram` moved 1,091,856
bytes/23 pairs. Smoke: uncached `demods8 0x40000 0x04 0 -` returned 262,144 B in
58.9 ms (4.24 MB/s); cached `demods8 0x40000 0x04 0 - --dcache` returned
262,144 B in 60.6 ms (4.12 MB/s); both were followed by `ping` PONG, `restore`
`status=0`/`scan_bw=0x00040a00`, `CCR=0x00040200`, R13 `RASR=0` and RNR `0x0c`.

**Interleaved 256 KiB A/B (`0x40000`, `ant=0x04`, `word=0`, `bw=4`).** All 16
runs returned exactly 262,144 B and completed without `0xe0000005`, `bulk IN
-108`, refusal or endpoint drop; each run ended with `ping` PONG, `restore`
`status=0`/`scan_bw=0x00040a00`, `CCR=0x00040200`, R13 `RASR=0`, RNR `0x0c`.

| Pair | Uncached MB/s | Cached `--dcache` MB/s |
|---:|---:|---:|
| 0 | 3.91 | 4.80 |
| 1 | 3.75 | 4.32 |
| 2 | 3.45 | 4.40 |
| 3 | 3.94 | 4.92 |
| 4 | 4.18 | 4.69 |
| 5 | 3.35 | 4.70 |
| 6 | 4.00 | 4.59 |
| 7 | 3.63 | 4.46 |

Median **3.83 → 4.64 MB/s** (+0.81 MB/s, +21%), ranges 3.35–4.18 and
4.32–4.92 MB/s. Three further 1.5 MiB pairs returned 1,572,864 B every time:
uncached/cached **4.32/4.93**, **4.20/4.68** and **4.24/4.93 MB/s** (all with
clean `ping`/`restore`/CCR/R13/RNR checks).

**Corruption checks and transient note.** Every short phase file (16 files,
262,144 B) had 8,192/8,192 distinct 32-byte blocks and every 1.5 MiB file (6
files) had 49,152/49,152 distinct blocks; no block-repetition collapse. Short-file
raw autocorrelation at the ring lag 61,440 and frame-buffer lag 32,768 was
|r|≤0.0073 and |r|≤0.0056. Two of the three 1.5 MiB cached runs had raw lag
spikes ≤0.0026 and first-difference |r|≤0.0009. The first cached 1.5 MiB file
(`long_c.bin`) showed a raw low-frequency phase-bias transient (chunk means
excursion; raw r=0.0368 at 61,440 and 0.0408 at 32,768) but its first-difference
ACF was 0.0012/0.0004, all 32-byte blocks were unique, and two repeat cached
captures were clean; it is recorded as a non-reproduced slow DC bias, not
sample-level periodic corruption. The daemon bit-25 route and 30-minute soak
were subsequently validated on N3 `1300` in §2.8.

**Cleanup and final state.** `odji_analog_start.sh --stop` restored stock
`2ca3:1020` 5000M product C5 (`dji.sdrs_agent_service=1`,
`dji.sdrs_agent_service_startup=1`, `init.svc.dji_sdrs_agent=running`);
`/data/local/odji` was removed. Stock UI was never stopped, relaunched or
interacted with (`dji.glasses_service=1`, `init.svc.dji_glasses=running`);
PWM buzzer stayed `enable=0`/`duty_cycle=0` throughout (no UI/audio action and
no beep heard by the operator). `/system`/`/vendor` remained `ro`, `/vendor`
still had 29 entries and unchanged `build.prop`/`default.prop` hashes; boot_id,
slot 2, Enforcing and stock radio were unchanged; no hooks, TCP 4444 listener,
adb forward or stage files remained. The only persistent side effect recorded is
the CP-NVRAM change above. `ODJI_M7_DCACHE` remains off by default. The same
gated test was subsequently run on the N3 `1000` slot; see §2.7.

### 2.7 N3 1000 live D-cache A/B and slot round trip (LIVE, 2026-12-25)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`, build `32056`, slot 1, Enforcing, root ADB `u:r:su:s0`, boot_id `bccdcbc8-2547-4aa9-97c6-5916908ccf2b` |
| Method | **LIVE** slot 1 activation/return with verified backups, strict volatile `ODJI_M7_DCACHE=1` bring-up, full 16-region AP MPU/CCR preflight, 30-sample quiet probe, smoke, 8 interleaved 256 KiB pairs, 3 x 1.5 MiB pairs, phase-stream corruption analysis, post-run MPU/CCR re-check, stock radio restore and stage cleanup |
| Evidence | `/home/lenny/.opendji-safe/n3-live3-20261225/slot-switch-1000/`, `slot-switch-back-1300-01.txt`, `dcache-1000/` (`00-bringup.log`, `01-live-run.txt`, `ab-summary.json`, `quiet-probe.json`, `corruption-analysis.json`, `02-final-health.txt`, `03-cleanup-radio.log`, `04-final-state-1000.txt`, `ab/`), plus `sd-card-raw/` and `sd-os-kexec-*` for §16 of [n3-sdr-baseline](n3-sdr-baseline.md#16-n3-1000-slot-round-trip-live-d-cache-and-1300-sd-os-kexec-live-2026-12-25) |

**Slot switch to `1000`.** Pre-boot backups (`env` `5dfbda19…`, `boot0`
`5c423178…`, `boot1` `ee3a51f8…`, `panic` `b1dcfe03…`) matched the live
partitions. Via a temporary `dji_services` shell (`sys_perf` transport), the
existing slot-switch commands set `slot_1.active/bootable/successful=1/1/1`,
`slot_2.active=0`, `boot.mode=none`, counters 0, `slot_switched` absent and
EXT_CSD `PARTITION_CONFIG=0x48` (Boot Partition 1). Reboot did not bring ADB
back within 160 s although USB `2ca3:0020` was present; the verified DCS tar
fallback (`odji_sw1.tar`, `b.sh` with a unique lock) returned root ADB on build
`32056`, slot 1, boot_id `bccdcbc8-2547-4aa9-97c6-5916908ccf2b`. Slot 1 state:
`e3t_zv300` build `32056`, `pigeon_current_type=za530_lite`, root AP 317,344 B
md5 `9c06b4b14ab9c16457282adfa83f15cf`, L1C 647,072 B md5
`ceb95f5db98fdb40628295b1e0ab5659`, `/vendor` ro 14 entries, `build.prop`
`57552aca…` / `default.prop` `f2512b5c…`, hooks cleaned, `pwm1` absent and mute
loop alive. Active CP-NVRAM changed again on the stock 1000 service start
(recorded as `bc2e5e83…`, from the prior 1300 `fb363ef9…`; the original
pre-D-cache `9f9ce196…` was not restored). The later return to 1300/SD-OS
left active `za530_lite` CP-NVRAM at `6dfec10e…` (pulled copy
`cali_cp_nvram_final_za530.bin` in the evidence root); inactive `nvram_wa020`
remains `1b66394c…`.

**Build and bring-up.** The strict `s2_ap_bringup.py --stage-dir /data/local/odji`
run selected profile `e3t_zv300_1000` with the same 10,044 B D-cache hook
(SHA-256 `e4f2b707e8fbc88eb4d2b48df9db0eeab0d09047bc3aedbe85ac50a9cae4f2b1`);
pre-patch `0x89c` read `0004b990 00022d91`, all 12 stock images were staged,
hook placed at `0x51000`, L1C Band 4 expanded, and the log recorded
`[ODJI-AP] omc_hook ret=0`, `usb0bulk10 OPEN OK`, radio `2ca3:1020` at 5000M,
and pre/post `dji.sdrs_agent_service` PONG.

**Read-only MPU/CCR preflight.** Before and after all runs: `CCR=0x00040200`,
`MPU_TYPE=0x00001000`, `MPU_CTRL=0x00000001`, `MPU_RNR=0x0c`,
`CCSIDR=0xf007e019`. The full 16-region table matched §2.5 exactly (R0..R11
stock bases/RASR, R12 `0x73000000`/`0x1308002b`, R13..R15 `RASR=0`), and RNR
was restored to `0x0c` after reading R13–R15.

**Quiet probe and smoke.** `quiet_window_probe.py --samples 30 --interval-ms
100` with `ODJI_STAGE_DIR=/data/local/odji` returned **`CONFIRMED`**: quiet
`0x73340000..0x733bffff` had 0 changed bytes/0 pairs, while `harqram0` moved
10,293,417 bytes/29 pairs and `shareram` 949,440 bytes/20 pairs. Smoke
uncached `demods8 0x40000 0x04 0 -` returned 262,144 B in 68.1 ms (3.66 MB/s);
cached `--dcache` 262,144 B in 53.2 ms (4.69 MB/s), each followed by `ping`
PONG, `restore` `status=0`/`scan_bw=0x00040a00`, `CCR=0x00040200`, R13
`RASR=0` and RNR `0x0c`.

**Interleaved 256 KiB A/B (`bw=4`, `ant=0x04`, `word=0`).** Every run returned
exactly 262,144 B with no refusal, `0xe0000005` or bulk `-108`; all 16 ended
with clean `ping`/`restore`/CCR/R13/RNR checks.

| Pair | Uncached MB/s | Cached `--dcache` MB/s |
|---:|---:|---:|
| 0 | 4.29 | 4.55 |
| 1 | 3.94 | 4.18 |
| 2 | 3.90 | 4.72 |
| 3 | 3.80 | 4.66 |
| 4 | 3.96 | 4.18 |
| 5 | 3.64 | 4.54 |
| 6 | 3.69 | 4.42 |
| 7 | 4.25 | 4.81 |

Median **3.92 → 4.545 MB/s** (+16%), ranges 3.64–4.29 and 4.18–4.81 MB/s.
Three 1.5 MiB pairs returned 1,572,864 B each: uncached/cached **4.18/4.51**,
**4.27/4.60** and **4.11/4.57 MB/s**.

**Corruption checks.** All 16 short files had 8,192/8,192 distinct 32-byte
blocks and all six long files 49,152/49,152. Raw lag autocorrelation at
61,440/32,768 was up to 0.048 (slow bias present in both cached and uncached
long runs, matching the 1300 note), while first-difference lag correlation was
≤0.0070 for short and ≤0.0034 for long; no block repetition or sample-level
periodic corruption. The daemon bit-25 route and 30-minute soak are covered by §2.8.

**Cleanup and return to 1300.** `odji_analog_start.sh --stop` restored stock
`2ca3:1020` 5000M product C5 on slot 1 (`dji.sdrs_agent_service=1`,
`dji.glasses_service=1`, `/vendor` ro 14 entries, 0 hooks, `pwm1` absent, mute
loop alive). The unit was then switched back to slot 2 via the same guarded
`slot_switch_commands('2')` path (readback `slot_2.active=1`, EXT_CSD
`PARTITION_CONFIG=0x50`, Boot Partition 2) and rebooted; ADB again required the
DCS tar fallback (`odji_sw2.tar`). Stock build `38448` returned on slot 2
(boot_id `cf7f3798-2d5c-4b2b-bf97-0c9b2cf9e77f`) with radio `za530_lite`, root
AP `fd48d154…`, L1C `1d3c9e2b…`, `/vendor` ro 29 entries and hashes
`4169a1c4…`/`faf80fc5…`; hooks and DCS files were cleaned. The final SD-OS
kexec/rollback test and final post-test state are in §16 of
[n3-sdr-baseline](n3-sdr-baseline.md#16-n3-1000-slot-round-trip-live-d-cache-and-1300-sd-os-kexec-live-2026-12-25).

### 2.8 N3 1300 daemon bit-25 route and 30-minute AP8 soak (LIVE, 2026-12-25/26)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`, build `38448`, slot 2, Enforcing, root ADB `u:r:su:s0`, boot_id `6b0a00e8-8eae-4ddc-a6f5-0ff773d84c4e` |
| Method | **LIVE** strict volatile D-cache hook bring-up, short uncached-vs-cached AP8 daemon arms, continuous 30-minute cached AP8 daemon soak with periodic status/OMC/mute sampling, post-run ping/restore/register health and stock radio restore; no device reboot and no UI/audio interaction |
| Evidence | `/home/lenny/.opendji-safe/n3-live4-20261225/` (`03-bringup-1300-dcache-live4.log`, `04-dcache-smoke.txt`, `05-daemon-ap8-short/`, `06-daemon-ap8-soak30/`, `15-post-soak-state.txt`, `18-final-cleanup-state.txt`) |

**Daemon wiring.** `sdr/s2_sdr_daemon.c` now sends the a3 bit-25 flag on the
non-progressive AP8 `read_ap8_window` route for N3 and G3 whenever built with
`ODJI_M7_DCACHE=1`; a hook refusal (`0xe0000005`) retries once without bit 25,
clears `g_m7c_flag` and increments `m7_dcache_fallbacks`. `analog.status`
reports `m7_dcache=1/0` and `m7_dcache_fallbacks` only in a D-cache build; the
default build leaves `g_m7c_flag=0` and is unchanged. `ODJI_PROFILE=1
ODJI_M7_DCACHE=1 sh sdr/build.sh` built `s2_sdr_daemon` 323,448 B SHA-256
`b0f0de3cd7905501fafdf001f0de72b49062939d6f373b7ce13a2e18458bcccf`; the
profile default daemon was 319,240 B SHA-256
`07e77df170c7f32d7aec11291d8604658e7cf423cc5f7b028eabb244c08776b5`. The
progressive `receive_ap8` path was left unchanged (a short exploratory run did
not complete in 10 s and is not counted as evidence). Host `test_n3_ap8.sh`
and `test_n3_sdr_contract.py` pass; flow index records for the two new status
keys were added (`flow_index.py --write` 203 records).

**Strict bring-up and short AP8 arms.** The 10,044 B D-cache hook
(`e4f2b707…`) came up on the stock `1300`/`za530_lite` set (`omc_hook ret=0`,
`usb0bulk10 OPEN OK`, `2ca3:1020` 5000M, pre/post PONG), pre-smoke
`CCR=0x00040200`; `demods8` smoke was 4.03 MB/s uncached and 4.35 MB/s cached.
Two 15 s AP8 daemon arms (`--route ap8 --ant rx0 --target n3 --canvas-shm`,
`band 4 ch 5 5800 MHz`) were compared with the same D-cache hook:

| Arm (15 s) | frames | in_mbps | loop_ms | signal_db | ap8_commands | ap8_published | m7_dcache / fallbacks | stall |
|---|---:|---:|---:|---:|---:|---:|---|---:|
| uncached daemon (`g_m7c_flag=0`) | 22 | 3.3 | 474 | -73 | 23 | 0 | not emitted | 0 |
| cached daemon (`ODJI_M7_DCACHE=1`) | 26 | 3.5 | 437 | -71 | 32 | 0 | 1 / 0 | 0 |

Both arms had daemon log `online`, post `ping` PONG, `pwm1` absent and mute
loop alive. These short arms are a single pair, not an interleaved benchmark.

**30-minute AP8 soak.** The cached daemon ran continuously on the same hook
from 23:44:23 to 00:14:23 (final `uptime_s=1798`, 59 sampled status/OMC points):
final `frames=3707`, `in_mbps` median **3.6** (samples 3.5–3.6 after startup),
`loop_ms` median **433** (one 696 ms transient, no stall), `signal_db=-74`,
`temp_valid=1`, `temp_c=72`, `ap8_commands=3730`, `ap8_published=46`,
`fields=47`, `fields_qualified=47`, `fields_short=18`, `fields_empty=12`,
`free_wraps=14890`, `stall=0`, `m7_dcache=1` in every sample and
`m7_dcache_fallbacks=0` in every sample. `omc-v1` sampled SoC median
**69.333–71.75 °C** (median 71.25 °C) and `voltage1` **325–411 mV**, and every
sample reported `pwm1_absent` and `mute_loop_alive`. Post-soak `ping` returned
PONG (`dump_dst=0x73340000`), `restore` returned `status=0`/
`scan_bw=0x00040a00`, `CCR=0x00040200`, `RNR=0x0c` and R13 `RASR=0`. Cleanup
stopped the daemon and restored stock `2ca3:1020` 5000M C5 (no daemon, `pwm1`
absent, mute loop alive). A final read-only M7 query read `real_soc=54%`,
`voltage=6982 mV`, `temperature=31.0 °C`, `flags_raw=2`; final OMC median was
`71.0 °C`, `voltage1=381 mV` (key release 1713 mV, diopter 1226/961 mV), and
active `za530_lite` CP-NVRAM was refreshed again by stock service starts to md5
`8fc140d6293077eb6e774b53488f3984` (pulled as
`cali_cp_nvram_final_live4_8fc140d6.bin`; inactive `wa020` remains
`1b66394c…`). Evidence: `05-daemon-ap8-short/` and `06-daemon-ap8-soak30/`.
N3 `1000` daemon route/soak and the 30-minute default-enable decision remain
open; `ODJI_M7_DCACHE` stays off by default.

---

## 3. Why caching the old ring would have corrupted the picture

With the cache on and the region covering `0x73200000`, stock keeps writing that memory
through its own non-cacheable mapping while our core holds lines for it.  Two failures:

1. **Stale reads.**  A line filled before stock's write keeps answering with the old data
   until it is invalidated.  In the packer that is not noise: it is *valid I/Q from an
   earlier millisecond*, so the phase stream stays plausible and the picture freezes or
   tears in 32-byte steps.  This is exactly the third party's "16 times too loud, torn
   lines every 4 ms, gain pulled down".
2. **No writeback hazard for the ring** (we never write it) **but one for the frame
   buffer**: a dirty line in a window stock also writes would be evicted over stock's
   fresh data.  Our frame buffer lives in the quiet window, so this cannot happen by
   construction — but it is why the window and the frame buffer must be planned together
   rather than "somewhere in the ring".

The per-frame `DCISW` bounds failure 1 to one frame; it does not remove it, because the
invalidate happens before the read and stock can write between them.

---

## 4. Bench plan

Prerequisite: a hook built with `-DODJI_M7_DCACHE=1` staged on the device, and the
existing bring-up.  All commands are offline-typed but require the unit; nothing here has
been run.

### Step 0 — baseline, and the refusal must be visible

```sh
s2_usb3_ctl ping                     # hook alive; after a capture dump_dst=0x73340000
s2_usb3_ctl demods8 0x40000 0x04 0   # 8 runs; record MB/s and signal_db
s2_usb3_ctl demods8 0x40000 0x04 0 --dcache   # expect 0xe0000005 if the window is refused
```

If step 0's last line prints `hook refused the D-cache window (0xe0000005)`, the gate is
working; if it prints a rate, the build is wrong.  `ping`'s `dump_dst` reads the engine's
`+0x2c`, so after any streaming command it reports the new base — a quick way to confirm
the image is the moved-ring one.

### Step 1 — is the window actually quiet? (no cache, this is the decisive one)

`sdr/quiet_window_probe.py` reads three windows through `CMD_READ_MEM`, repeated, and
compares consecutive samples.  It needs the bring-up and the daemon stopped (the daemon
owns the interface), and it writes nothing to the device:

```sh
# after the normal bring-up, with no daemon running (the bring-up leaves none)
python3 sdr/quiet_window_probe.py --adb --samples 30 --interval-ms 100
```

`--adb [serial]` runs the staged `s2_usb3_ctl` on the device (`$ODJI_STAGE_DIR`, default
`/data/local/tmp/odji`) and pulls each 512 KiB readout; without it the script expects
`s2_usb3_ctl` on this host (`--tool`, or `$ODJI_USB3_CTL`).

* `quiet` `0x73340000+0x80000` — must never change.
* `harqram0` `0x73200000+0x78000` — stock's two live I/Q blocks, the **positive control**.
* `shareram` `0x731d8000+0x20000` — the old ring bottom, a negative control.

Verdicts: `CONFIRMED` (exit 0) if the quiet window held while the control moved;
`REFUTED` (exit 2) if the quiet window changed — do not cache it and do not keep the ring
there; `INCONCLUSIVE` (exit 3) if the control was idle too, in which case run it again in
a mode that drives `HARQRAM0` (digital O4 search or a live capture) — a quiet window with
a dead control proves nothing.

Because each read is a full 512 KiB snapshot and the loop runs back-to-back, any write to
the window leaves a trace that the next sample sees.  A write that stores the same value
that was already there is the one case this cannot catch; that is what the checksums in
the corruption detectors are for.

### Step 2 — A/B the packer on one boot

```sh
# 8 runs each, interleaved so a thermal or channel drift cannot be mistaken for a gain
for i in 1 2 3 4 5 6 7 8; do
  s2_usb3_ctl demods8 0x80000 0x04 0          # uncached
  s2_usb3_ctl demods8 0x80000 0x04 0 --dcache # cached
done
```

* Current uncached `ap8` is **2.8–3.0 MB/s** with the real discriminator and **4.3–4.9
  MB/s** with it stubbed out (`[measured]`, `analog-intake-chroma-snr.md` §15.1).
* Their cost with the ring cached is **12.4 core cycles/sample** at `bw=4` on a 620 MHz
  core (`[theirs]`), i.e. the read path stops being the wall.
* **Expected: 8–12 MB/s**, i.e. 2.7–4×, with 15.36 MB/s as the ceiling if the SDIV in
  `odji_fm_s8_phase` is also replaced.  `[inference]` — it assumes a 32-byte line fill
  replaces four uncached word reads and that the discriminator then dominates.  If it
  lands at 5–6 MB/s the cache is working but the discriminator is the wall; if it lands at
  ~3 MB/s the cache is not being used at all (check `cpu_usb` in `analog.status`, and
  check that the hook is the DC build).
* Also record `cpu_usb` / `loop_ms`: if `cpu_usb` falls but the rate does not rise, the
  USB path is now the limit and `ODJI_USB_XFER_CHUNK` / the frame buffer size matter.

### Step 3 — corruption detection

Do these on every run of step 2; each catches a different failure.

1. **Signal level.**  `signal_db` must stay at its normal value for the VTX (e.g. −68).
   A collapse to −110 means zeroed phase bytes (the classic stale/invalid line symptom).
2. **Ring-period autocorrelation.**  The ring is 491,520 B = 61,440 output samples at
   `bw=4`.  Take the phase stream and compute the correlation at lag 61,440: a spike means
   the stream contains a copy of data from one ring period ago, i.e. a stale line was
   served.  Do the same for the frame-buffer period (32 KiB) to catch a missed clean.
3. **32-byte block repetition.**  Count distinct 32-byte blocks in the phase stream.  A
   stale line repeats in 32-byte units, so the count drops sharply against the uncached
   run on the same signal.
4. **Sync counters.**  `hsync`/`vsync` must keep advancing at the same rate as the
   uncached run; a cache bug that freezes the ring shows as sync stopping while `frames`
   keeps growing.
5. **Stock health.**  `ping` after each run, then `restore`; watch for the failure modes we
   already know (`bulk IN -108`, hook unresponsive, radio reset, the goggles' own picture
   dropping).  Any of those means the cache broke stock, not just our stream, and the
   build is not shippable.
6. **Reversibility.**  After `restore`, `r32 0xe000ed14 1` must show `CCR.DC` clear and
   `r32 0xe000eda0 1` with `RNR=13` must read 0 (region dropped).  `r32 0xe000ed98 1`
   should read 12.

### Step 4 — only if steps 1–3 pass

Raise the payload (`demods8 0x180000 0x04 0 --dcache`) for a longer run, then try the
daemon route (`s2_sdr_daemon --analog <freq>` with the a3 bit plumbed) and a 30-minute
soak.  Only then consider making the switch the default, and only for the target whose
step 1 passed.

### 4.1 N3 1000/1300 gated live preflight and A/B (N3 1300 and 1000 RUN 2026-12-25)

This is the hardware plan for the new `M7C_TARGET_N3_1000_1300` policy. It was
executed on N3 `1300` on 2026-12-25 with the results in §2.6 and on N3 `1000`
with the results in §2.7; all earlier N3 1000/1300 live results in
[n3-sdr-baseline](n3-sdr-baseline.md) used the default D-cache-off hook. The
daemon bit-25 AP8 route and 30-minute soak were validated on N3 `1300` in §2.8;
N3 `1000` daemon/soak remain open hardware follow-ups.
Prerequisites: operator approval, fresh verified backups, stock Enforcing state,
`/data/local/odji` staging, no persistent writes, daemon stopped.

1. **Build/stage.** Build the N3 1000/1300 hook with `ODJI_M7_DCACHE=1` (record
   sha256/size; expected `10,044` B in the current GCC build, entry `0x51000`, below
   the 24 KiB ITCM slot). Stage with strict `s2_ap_bringup.py --stage-dir
   /data/local/odji` (`e3t_zv300_1000` or `e3t_zv300_1300` profile selected by the
   exact AP/L1C image md5s, no `--allow-size-mismatch`).
2. **Read-only MPU/CCR preflight.** `ping`; read `CCR` (`0xe000ed14`, require
   `0x00040200` with DC bit 16 clear), `MPU_TYPE` (`0xe000ed90`, DREGION=16),
   `MPU_CTRL` (`0xe000ed94`, ENABLE=1, record PRIVDEFENA), and the full 16-region
   `RBAR`/`RASR` table. There is no `CMD_MPU_REPORT` in this default-unchanged
   build; use approved `r32` plus minimal `w32` to `MPU_RNR` (`0xe000ed98`), which
   only selects a region, and restore the original RNR afterwards. Require R0..R11
   equal the decoded §2.5 table (bases and RASR values; R13 RASR=0), R12 equal to
   the hook's non-cacheable `0x73000000..0x733fffff` mapping (`RASR=0x1308002b`),
   and R14/R15 disabled. If the window overlaps any other cacheable region, stop.
3. **Quiet-window probe.** With the hook up and the daemon stopped, run
   `ODJI_STAGE_DIR=/data/local/odji python3 sdr/quiet_window_probe.py --adb ...
   --samples 30 --interval-ms 100` (on N3 1300 set `ODJI_STAGE_DIR` if
   `/data/local/tmp` is denied to `su`). Require `CONFIRMED`: 0 changed bytes in
   `0x73340000..0x733bffff` while `HARQRAM0` moved. Repeat after fresh bring-up and
   on each unit; do not rely on the 2026-12-23/25 probes alone. Avoid oversized
   `CMD_READ_MEM` on N3 1300 (`0x1e8000` previously reset the hook; the probe's
   `0x80000` path is validated).
4. **Short cached smoke.** Baseline uncached `demods8 0x40000 0x04 0 -` and cached
   `demods8 0x40000 0x04 0 - --dcache`; require exactly 262,144 B each, no
   `0xe0000005`, no `bulk IN -108`, and `ping` afterwards. Verify an unmodified
   host still runs the uncached path. A refusal logs `rc`/`stockR`/`ovlR` and is a
   stop.
5. **Interleaved A/B.** 8 pairs alternating uncached/cached at fixed `bw=4`,
   `ant=0x04`, 256 KiB; record MB/s, `signal_db` and stock health; then 1.5 MiB only
   if clean. Expected gain is modest (fixed G3 runs measure ~4.5–5.0 vs ~3.9–4.3
   MB/s; N3 quiet-ring uncached is 4.0–4.4 MB/s), not 2.7–4×. Acceptance: cached
   median faster with no correctness alarm; if equal, confirm the cache was active
   (no refusal, D-cache build and `--dcache`) before blaming USB.
6. **Corruption/restore checks.** Normal `signal_db`; autocorrelation at lag 61,440
   output samples (ring) and 32,768 (frame buffer) with no repeat spike; distinct
   32-byte blocks not collapsed; hsync/vsync advancing at the uncached rate;
   `ping`/`restore` after each run; `restore` returns `scan_bw=0x00040a00`; read back
   `CCR.DC=0`, R13 RASR=0, RNR=12 and unchanged stock R0..R12 regions (repeat the
   preflight table). Any refusal, endpoint drop, unresponsive hook, stock
   re-enumeration or corruption alarm is an immediate stop: power-cycle/re-bringup
   stock, clean the stage, and do not proceed to daemon/soak until understood.
7. **Cleanup.** Stop the daemon, run `odji_analog_start.sh --stop`, remove
   `/data/local/odji`, verify stock `2ca3:1020` 5000M C5,
   `dji.sdrs_agent_service=1`, boot_id/slot/Enforcing unchanged, and no
   hooks/listeners/staging. Only then scope the daemon bit-25 route and a longer
   soak (N3 `1300` non-progressive AP8 daemon route and 30-minute soak are in §2.8).

**What can still fail on silicon (not provable offline).** (a) The live MPU table
may differ from the static table because no N3 1000/1300 DTCM dump exists; the
runtime `m7c_stock_cacheable`/`m7c_overlap_cacheable` interlock then refuses
(`0xe0000005`) or preflight finds a mismatch. (b) The quiet probe is a 30-sample
survey and cannot see same-value writes or a writer that only runs in another
mode; a stock ISR/task touching the window sees cached memory while CCR.DC is on.
(c) DMA can overwrite a ring line between the per-frame invalidate and its fill if
the reader falls behind, and a missed frame-buffer clean or a task dying inside
the command leaves dirty/stale lines or CCR.DC on (no watchdog; host `restore` /
re-bringup is the recovery). (d) The separate L1C core runs its own D-cache with a
write-through cacheable mapping over the same window; its coherence with the AP
window is untested on N3 1000/1300, although N3 0900 was validated in that state.
(e) Real Cortex-M7 maintenance/timing and interrupt preemption can differ from the
8 KiB 4-way host model; the model proves the sequence only. (f) Any restore
failure or unexpected stock word leaves the unit exposed until power-cycle/re-
bringup.

---

## 5. Risks

Ordered by how badly they end.

1. **`CCR.DC` is core-wide, and the core also runs the radio's own tasks.**  Enabling it
   changes the memory system for every instruction between `m7c_on` and `m7c_off`, not just
   our loop.  The mitigation is the interlock in `m7c_on`: if any other enabled MPU region
   is Normal-cacheable, refuse.  That is checked against the *live* table, so it also
   catches a stock region we never saw.  It cannot catch a stock region that is
   non-cacheable per the MPU but whose device expects no caching anyway (it will not be
   cached, so fine), nor a stock ISR that touches our window.
2. **Interrupts.**  `cpsid i` covers the MPU write and the maintenance, not the whole
   command.  A stock ISR that runs during the command and touches `0x73340000..0x733bffff`
   would go through the cache and could read stale data.  Mitigated only by choosing a
   window no stock pointer addresses.
3. **A wrong window.**  If `HARQRAM1`'s middle 512 KiB is used by something we did not
   find, the failure is silent picture corruption, not a crash.  Step 1 of the bench plan
   is the guard, and it is cheap.
4. **Leaving the cache on.**  Every exit path calls `m7c_off` (`goto stop_s8` included) and
   `CMD_RESTORE_DIGITAL` calls it again defensively.  If the task dies inside the command
   the cache stays on with our region mapped — the same exposure as any interrupted
   command, but with a bigger blast radius than a stuck DMA.  The hook has no watchdog for
   this; `restore` from the host is the recovery.
5. **The 4 ms ring.**  4 subframes at `bw=4` with two lanes is 122,880 B/ms, i.e. 4.000 ms
   (2.000 ms at `bw=5`).  The ring only avoids a lap if the reader sustains ~15.36 MB/s of
   phase bytes; below that it laps and takes the counted skip.  Worse than the old
   16-subframe ring, the lap guard leaves only `ring_len/4` of fresh data, so each
   iteration gets 1 ms of contiguous phase instead of 4 ms.  With the cache on that is
   roughly real time and the duty recovers; uncached it drops more often than today.  If
   step 2 lands under 12 MB/s, the fix is one lane (`ant_mask 0x04` or `0x08`), which
   halves the DMA rate and doubles the ring to 8 ms at the cost of the second antenna.
   `bw=5` halves it to 2 ms and should not be attempted with this window.
6. **The frame buffer is 32 KiB, not 64 KiB**, because 4 subframes plus 32 KiB is exactly
   the 512 KiB window.  That halves the cached path's USB chunk versus the 64 KiB
   `g_stream_buf` the uncached path still uses; if step 2 shows the rate limited by USB,
   trade a subframe for buffer (3 + 96 KiB) and re-measure — that is a one-line change to
   `IQ_RING_SUBFRAMES`.
7. **Partial caching on a smaller window.**  The hook's compile-time checks tie the ring +
   frame buffer to the window `m7_cache.h` allows, so a mismatch is a build error, not a
   silent 80 %-cached ring (which is what the third-party branch ships).  A caller can
   still pass a smaller window to `m7c_on` directly; `m7c_plan` then covers it exactly, and
   the ring would not fit — a logic error, not a memory-safety one.
8. **We are using a buffer stock has a name for.**  `HARQRAM1` is stock's.  Nothing in the
   images addresses our slice, but "no constant" is not "no writer".  Step 1 is the guard.
9. **The 16 ms snapshot path still overlaps `HARQRAM0`.**  `CMD_IQ_CAPTURE` (the default
   `HOST_I16` analog route) cannot move into a 512 KiB window, so it still writes
   `0x731d8000..`.  Step 1's positive control measures exactly that region; if it moves,
   the default analog capture is being corrupted by stock and that is a bigger finding
   than the cache.

**Unsafe targets, stated plainly:** G3 1400 remains excluded (no plaintext image, so
`m7c_range_ok` refuses it).  The pre-decryption statement that G3 1600 was also excluded
is superseded by the decrypted plaintexts and the live quiet-window probes in §2.3.1;
the G3 1600 targets are eligible with `ODJI_M7_DCACHE=1` and the feature remains off by
default; the fixed-binary live run completed on 2026-12-23 (cached 4.5–5.0 vs
uncached 3.9–4.3 MB/s; CCR.DC clear and R13 RASR=0 afterwards).
N3 1000/1300 are eligible with `ODJI_M7_DCACHE=1` (`M7C_TARGET_N3_1000_1300`,
§2.5); **N3 1300 was live-validated on 2026-12-25** (§2.6: exact 16-region
preflight, quiet probe `CONFIRMED`, 8 interleaved 256 KiB pairs cached median
4.64 vs uncached 3.83 MB/s, three 1.5 MiB pairs 4.68–4.93 vs 4.20–4.32 MB/s,
clean restart/restore/CCR/R13 checks) with the CP-NVRAM variant-mismatch caveat
recorded there. N3 `1000` live D-cache passed in §2.7; the N3 `1300` daemon
bit-25 AP8 route and 30-minute soak passed in §2.8. N3 `1000` daemon route/soak
and the default-enable decision remain open; `ODJI_M7_DCACHE` remains off by
default. N3 0900 unchanged.

---

## 6. What remains unverifiable offline

* Whether the D-cache actually makes the packer faster, and by how much.  The pre-fix
  `wa030` live pairs measured `4.30–4.41` MB/s uncached vs `4.60–4.93` MB/s cached; the
  2026-12-23 fixed-binary G3 runs measured ~3.9–4.3 vs ~4.5–5.0 MB/s; N3 `1300` on
  2026-12-25 measured median 3.83 vs 4.64 MB/s (8 x 256 KiB pairs) and 4.20–4.32 vs
  4.68–4.93 MB/s (3 x 1.5 MiB pairs); the 30-minute AP8 daemon soak held a 3.6 MB/s
  median (`loop_ms` 433) with zero fallbacks/stalls (§2.8), while a longer N3 `1000`
  daemon comparison remains open.
* Whether `0x73340000..0x733bffff` is quiet at run time on every G3 target.  The G3 1600
  live probes returned `CONFIRMED` (§2.3.1); static absence of references remains the
  offline evidence, and `quiet_window_probe.py` is the per-unit guard.
* Whether the dump engine behaves identically with a base other than `0x731d8000`.  The
  register write is the same one we already do; no capture has been taken at the new base.
* Whether the 4-subframe ring costs the packer continuity in practice (risk 5).
* Whether `m7c_stock_cacheable` / `m7c_overlap_cacheable` trip on real N3/G3 MPU tables.
  N3 `1300` and N3 `1000` live readback on 2026-12-25 matched the static 12-entry AP
  table and hook R12 mapping exactly (§2.6–2.7); N3 `0900`/G3 still have only
  partial or static reads.  The preflight in §4.1 must read the live table on each unit and
  the hook logs the offending region on refusal.
* Whether the N3 1000/1300 AP D-cache window is coherent with the separate L1C core's
  write-through cacheable mapping over the same window, and whether a stock ISR or task
  touches the window during a command.  The 30-sample quiet probe is evidence of
  absence only (same-value writes are invisible).
* Whether the N3 1000/1300 cached packer is stable across a daemon route and long soak.
  N3 `1300` cached `demods8` runs passed the interleaved A/B and 1.5 MiB pairs in §2.6,
  N3 `1000` cached `demods8` passed §2.7, and the N3 `1300` cached AP8 daemon ran a
  continuous 30-minute soak with no stall/fallback in §2.8. One initial 1.5 MiB cached
  capture showed a slow DC-bias transient with a raw ACF excursion but zero
  first-difference correlation and two clean repeats; monitor for that on longer N3
  `1000`/daemon runs.
* Whether the model's MPU priority, sub-region and maintenance semantics match this
  particular Cortex-M7 implementation.  `test_m7_cache.c` proves the *sequence* is right
  against a model that encodes the ARMv7-M rules; it is not evidence about the silicon,
  and real timing/DMA/interrupt preemption can still expose a failure.
* Whether the G3 1400 layout has a similar quiet window.  Answering it needs a plaintext
  `l1c.img` for that firmware, which we do not have.

---

## 7. Sources

* Their code, local checkouts: `~/Projekt/Tinkerglass-PR125/mods/analog/hook/hook.c`
  (`pk_dcache_all` 487, `pk_cache_regions` 502, `pk_cache_on/off` 511/522,
  `PK_RING_BASE` 281, `PK_OUT_CACHED` 285, `pk_pack` 806) and
  `~/Projekt/Tinkerglass-upstream` (same constants).
* Our images: `opendji-archive/artifacts/sparrow2-plaintext/{ap_bllk,l1c_bllk,cp_bllk,dsp_bllk}.bin`
  (N3 0900, plaintext) and `ap_data_20000000.bin` (AP DTCM, the partition table at
  `0x20001470`).  N3 1000/1300 live AP plaintext dumps (316,716 B, MD5
  `7496ace034dd2190b26c8501306b7697`, table at VA `0x37570` / file `0x37170`).
  G3 1400 `g3-1400/sparrow2/*.img` are PRAK/TBIE-encrypted.
* Our measurements: `findings/sdr/analog-intake-chroma-snr.md` §15–15.2,
  `findings/sdr/rxdfe-and-iq-streaming.md` (MPU table, dump engine, `bw` table),
  `findings/sdr/tinkerglass-4ant-20mhz.md` (P2/P3), `findings/sdr/tinkerglass-iq-transport.md`.
* This branch: `sdr/m7_cache.h`, `sdr/test_m7_cache.c`, `sdr/n3_ap_mpu_audit.py`,
  `sdr/quiet_window_probe.py`, `sdr/tools/shareram_refs.py`, `sdr/s2_ap_hook.c`,
  `sdr/s2_usb3_ctl.c`, `sdr/build.sh`, `.github/workflows/test.yml`.
