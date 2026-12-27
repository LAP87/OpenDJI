# Tinkerglass analog: four antennas at 20 MHz

How the Tinkerglass analog mod receives **four antennas** and **20 MHz**, and what
OpenDJI would have to change to match it.  Read-only analysis: no hardware, no adb.

Analysed tree: `tinkerglass-org/tinkerglass`, branch `fork-MacieGx/feat/analog-20mhz-4ant`
@ `e7a8eb09` (71 commits over `be72e953`).  That branch targets **Goggles 3, fw
`01.00.1600` only** (`mods/analog/mod.json`), and its own safety table calls 20 MHz
*experimental, bench only* (`docs/safety.md:165`).  Everything below is their design as
written; where a claim is theirs and unverified on our side it is marked.

Their mod is a descendant of our work: `mods/analog/hook/hook.c:1-13` and
`mods/analog/view/iq_pack.h:1-24` carry our MIT headers and say so.  Nothing here is
copied into our tree; the techniques are described so they can be re-implemented.

> **See also:** the later CEVA-DSP combining experiment on N3 `01.00.0900`
> (PR #64, closed 2026-12-27, branch kept) is documented in
> [`../dsp/n3-ceva-analog-offload.md`](../dsp/n3-ceva-analog-offload.md). It runs the same
> four-antenna MRC math on the radio’s CEVA-X DSP with CPU fallback; it measured ~0.05 ms
> lower radio→USB latency and no pilot-visible quality/latency gain.

---

## 0. The short version

1. **They never read four chains at once.**  The DMA ring carries **one** chain per
   capture.  What "four antennas" buys is four *live receivers* whose power meters are
   read every millisecond, and a dump-mask rewrite mid-ring that switches which chain
   lands in the ring.  It is **selection**, not a sum: strongest non-clipping chain,
   changed at most every 3-5 ms, with a phase-continuity fix at the seam and a separate
   DC-offset estimate per chain (`antenna.h:2-5,31-71,73-85`, `hook.c:303-374`).
2. **20 MHz costs nothing on the wire.**  At `bw=5` the ring fills at 245.76 MB/s, but
   the M7 averages adjacent sample pairs (a `[1 1]` decimation 30.72 → 15.36 MSPS) and
   emits **one byte per sample**, so USB still carries exactly **15.36 MB/s** — the same
   as at 10 MHz (`hook.c:247-249,548-575`).  The cost is CPU (19.5 vs 12.4 core
   cycles/sample) and a ring that is only 4 ms deep instead of 8.
3. **They keep up by turning the D-cache on for the ring.**  Stock runs the M7 with the
   D-cache off, which caps any packer at ~4-8 MSPS on uncached SHARERAM.  They map the
   ring + frame buffer as write-back cacheable in an unused MPU region for the duration
   of the command, do cache maintenance by set/way (256 ops) instead of per line, and
   reach 15.36 MSPS at ~48 % of a 620 MHz core (`hook.c:250-264,388-436,599-624`).

---

## 1. Their stack vs ours

| Dimension | Tinkerglass `feat/analog-20mhz-4ant` | OpenDJI today | Evidence |
|---|---|---|---|
| RX chains in one DMA ring | **1** (`1u << chosen`); never more | 1 or 2 lanes (mask 1 or 2 bits) | `hook.c:347-358,370,482`; `sdr/analog_routes.c:285-290` |
| How antennas combine | per-ms **selection** of the strongest non-clipping chain, then per-frame phase join at the seam | fixed mask, or a one-shot probe capture to pick a lane (`auto`, `div`), or a 0/180° sign-aligned 2-lane sum (`combine`) | `antenna.h:31-85`; `sdr/s2_sdr_daemon.c:2443-2452`; `findings/sdr/antenna-paths-and-combos.md:22-36` |
| 4 chains at once? | **No** — 4 receivers *running*, 1 chain *sampled* | rejected in software; a 4-chain view is a sequence of captures | `hook.c:303-317`; `sdr/analog_routes.c:285-290` |
| Antenna switch mechanism | rewrite `RXDFE_DUMP_CTL[19:16]` mid-ring; takes effect at the **2nd subframe boundary** after the write | mask fixed for the whole command; a change needs a new capture | `hook.c:361-374`; `sdr/s2_ap_hook.c:551,984` |
| Switch latency / cadence | ≥ 2 subframes (2 ms), min 3-5 ms between changes | one whole capture window (≥ 4 ms + readout) | `hook.c:373`, `antenna.h:11` |
| Sample rate | `bw=4` 15.36 MSPS (default) / `bw=5` 30.72 MSPS (experimental) | same two codes; `bw=5` not usable on N3 | `radio.h:12`; `docs/safety.md:165`; `findings/sdr/rxdfe-and-iq-streaming.md:97-100` |
| DMA ring rate | 122.88 MB/s @10 MHz, **245.76 MB/s @20 MHz** | same (ring always moves 2 words/sample) | `hook.c:265-269`; `findings/sdr/rxdfe-and-iq-streaming.md:71-75` |
| M7 → USB wire rate | **15.36 MB/s** at both bandwidths (1 B/sample) | 122.88 MB/s raw (link-bound, drops) or 6.0-8.2 MB/s packed | `hook.c:247-249`; `findings/sdr/rxdfe-and-iq-streaming.md:12,101` |
| Packing | `PHASE8` (atan2 LUT in ITCM) or `IQ44`, shift chosen per frame from the peak | int8 discriminator **differences** computed on the AP | `iq_pack.h:10-20,195-209`; `sdr/s2_ap_hook.c:736-790` |
| AP cache | D-cache **on** for ring + frame buffer, MPU R13, by-set/way maintenance | cache off; uncached reads, 32-byte bursts | `hook.c:388-436,738-742` |
| Packer cost | 19.5 cycles/sample @20 MHz, 12.4 @10 MHz | ~4 MSPS latency-bound, 8.2 MB/s ceiling | `hook.c:513-515,601-603`; `sdr/s2_ap_hook.c:737-742,806-808` |
| Ring geometry | 983,040 B = **8 ms @10 MHz / 4 ms @20 MHz**, whole subframes only, in a "quiet" window `0x73280000..0x7337ffff` | 1.5-1.9 MB, arbitrary length, at `0x731d8000` | `hook.c:265-279`; `sdr/s2_ap_hook.c:819` |
| Capture continuity | ring never stopped; reader paced by the write pointer; overruns counted and signalled per frame | one-shot window: arm, fill, **stop**, then read out | `hook.c:457-489,829-954`; `sdr/s2_ap_hook.c:946-1045` |
| Window / duty cycle | continuous | 4 ms (G3) / 8 ms (N3) captured, then 39/77 ms of readout | `sdr/s2_sdr_daemon.c:701-711`; §3 |
| USB transport | 128 async URBs × 8 KiB, next request submitted before draining the current, 8 KiB frames | synchronous `USBDEVFS_BULK`, 64 KiB chunks, one command per loop | `radio.c:25-30,234-324,412-435`; `sdr/s2_sdr_daemon.c:410-428` |
| Lost-sample accounting | every frame carries `lost`; the decoder skips exactly that many samples | window boundaries; the AP8 route restarts the discriminator after a lap | `iq_pack.h:45-57`; `sdr/s2_ap_hook.c:718` |
| Firmware | G3 `01.00.1600` only | N3 `0900`, G3 `1400` (+ TX builds) | `mods/analog/mod.json`; `sdr/build.sh` |
| Maturity of 20 MHz | bench: 411 s unbroken, 0 lost samples; 2/12 gain changes cost 1-5 s; 3/11 starts retried | not working on N3 (3.04 MB/s, `bulk IN -108`) | `docs/safety.md:165`; `findings/sdr/rxdfe-and-iq-streaming.md:97-100` |

---

## 2. Evidence

### 2.1 The antenna path: one chain per capture, four receivers running

The ring gets **one** chain.  The host asks for "best" with a sentinel mask `0x0f`
(`radio.h:26`), and the hook turns that into a single bit before arming:

```c
/* hook.c:347-358 */
static uint32_t pk_antenna_start(void)
{
    ...
    g_pk_ant.sent = pk_antenna_best();
    return 1u << g_pk_ant.sent;
}
```

The ring arm writes that single-bit mask into the dump control word, so the DMA ring
holds one chain's `[I,Q]` in word 0 (`hook.c:457-489`, especially `482`).  The frame
header carries which chain the samples belong to — two bits, `IQP_FMT_ANT`
(`iq_pack.h:37,48`), set from `g_pk_ant.sent` (`hook.c:936`).

The four chains are *metered* every millisecond, from the RXDFE's own registers — a
millisecond tick counter and a 24-bit mean of I²+Q², at `0x520410b8`/`0x52041038` plus
`0x1000` per chain (`hook.c:66-68,321-332`).  A chain whose tick counter did not move is
"off" and scores zero, which is also how the hook notices that the firmware stopped two
of the four at `bw=5` (`hook.c:179-188,326,330`).

The decision itself is in `antenna.h:31-71` and is worth reading in full.  In our words:
each chain's power is compared against its own value one and two ms ago; over ~2 ms a
challenger must be 1.5 dB better, but a 6 dB collapse in one ms counts as a fade and the
predicted level two ms on is used instead (so a fast fade is chased, a slow one is not
thrashed).  A chain that has clipped — above a level learned from the frames, `ANT_FULL`
= 2 dB under full scale — counts as far less than any that has not, because close in the
four chains differ by many dB (`hook.c:317,334-344`, `antenna.h:14-15,30,57-58`).  A
minimum dwell of 5 ms (3 ms while fading is being followed) keeps the switching rate
bounded (`antenna.h:11-12,62-68`).

The switch is a **dump-control rewrite in the middle of a running ring**:

```c
/* hook.c:361-374 */
static void pk_antenna_watch(uint32_t wr, uint32_t sub, uint32_t len)
{
    const uint32_t k = wr / sub, in = wr % sub;
    if (k == g_pk_ant.sub || in < sub / 8u || in > sub * 5u / 8u) return;
    ...
    REG32(L1C_RXDFE_DUMP_CTL) = DUMP_CTL(1u << to);
    ...
    g_pk_ant.at = ((k + 2u) * sub) % len;
}
```

with `DUMP_CTL(mask) = 1 | (1<<8) | (mask<<16)` (`hook.c:319`).  Their measurement
(`hook.c:304-306`): a mask written inside a subframe takes effect, to the sample, at the
**second** boundary after it (2 of 24 were one subframe late).  Because of that 2-subframe
lead, the switch is only allowed when the reader is close enough behind the writer:

```c
/* hook.c:855-857 */
if (g_pk_ant.on && avail + 2u * g_pk_sub <= PK_RING_LEN)
    pk_antenna_watch(wr - PK_RING_BASE, g_pk_sub, PK_RING_LEN);
```

At 20 MHz `PK_RING_LEN` is only 4 subframes (`hook.c:265-269`), so this guard is what
limits antenna switching at 20 MHz — commit `f29e9d4a`, "no antenna change a whole ring
ahead at 20 MHz".  A switch is *deferred*, not dropped, when the reader is behind.

The seam is repaired on the host, per frame, from the phase bytes — not by summing.
`antenna.h:73-85` keeps, per join state, the last phase byte and the last phase step; when
a block arrives from a *different* chain than the previous one, and the stream was
unbroken, it computes one rotation that makes the new block start exactly where the old
one left off (continuing both phase and phase step) and adds it to every byte of the
block.  `view.c:413-417` calls it per 0.53 ms block, and `offset_remove(ph, n, ant, …)`
runs *per antenna* just before it (`view.c:415`, `offset.c:57`): each chain has its own
DC offset, learned separately, which is the other thing a switch would otherwise break.

**So: selection + phase-continuity join + per-chain DC offset.  Not a sum, not a
phase-aligned sum, and not four chains at once.**  PR #84's description ("weigh each
antenna by its signal, sample by sample", `Tinkerglass-MacieGx-PRs/84.json`) describes an
earlier design; the code on this branch does not do it, and PR #113's note about a
"four-antenna combiner" refers to that superseded path.

### 2.2 20 MHz: the wire rate does not change

`bw=5` is selected through the stream flags and costs one extra delay:

```c
/* hook.c:668-680 */
const uint32_t bw = (flags >> 8) & 15u;
if (bw == 4u || bw == 5u) {
    (void)set_bw_code(bw);
    if (bw == 5u) (void)code_swap(L1C_RX_COUNT, L1C_RX_COUNT_STOCK, L1C_RX_COUNT_ALL);
    else          (void)code_swap(L1C_RX_COUNT, L1C_RX_COUNT_ALL, L1C_RX_COUNT_STOCK);
    VTASK_DELAY(bw == 5u ? 60 : 20);
}
```

The ring then fills at twice the rate — 245,760 B per ms, measured 244.2 MB/s
(`hook.c:265-269`) — because the DMA still writes 8 B per sample and there are twice as
many samples.  The packer takes every second sample, averaging the pair first:

```c
/* hook.c:548-559 */
/* Stride 4 is bw=5's 30.72 Msps ... each phase is that of the mean of two
 * neighbouring samples, a [1 1] filter against what would fold into the band. */
static inline uint32_t pk_mean2(uint32_t a, uint32_t b) { shadd16 ... }
#define PK_BPH_MEAN(k) PK_BPH(pk_mean2(src[k], src[(k) + 2]), shift)
```

So the M7 reads 8 B per output sample (122.88 MB/s) and writes 1 B per output sample:
**15.36 MB/s at 15.36 MSPS, identical at 10 and 20 MHz** (`hook.c:247-249`,
`iq_pack.h:6-8`).  Their justification for the decimation is empirical: at -68..-74 dB,
20 MHz decimated gave less frame-to-frame grain than 10 MHz (luma/chroma 8.2/5.4 vs
13.7/12.8, sync 99.9 % vs 98 %) at a cost of 0.3 cycles/sample and 0.02-0.04 % ring
overruns (`hook.c:548-552`).

Costs, in numbers:

| Quantity | 10 MHz (`bw=4`) | 20 MHz (`bw=5`) | Source |
|---|---:|---:|---|
| DMA ring | 122.88 MB/s | 245.76 MB/s | `hook.c:265-269` |
| M7 reads from ring | 61.44 MB/s | 122.88 MB/s | derived from `hook.c:559-575` |
| M7 writes / USB | 15.36 MB/s | 15.36 MB/s | `hook.c:247-249` |
| Packer | 12.4 cyc/sample | 19.5 cyc/sample | `hook.c:513-515,601-603` |
| Core duty at 620 MHz | ~31 % | ~48 % | `hook.c:251` + the above |
| Ring depth | 8 ms | 4 ms | `hook.c:265-269,277` |

Our numbers for the same hardware, for comparison: 15.36 MSPS × 8 B = **122.88 MB/s**
ring, of which only 4 B/sample is real payload (the second word is the second lane or a
duplicate); measured USB **25.5-27.5 MB/s** (`findings/sdr/rxdfe-and-iq-streaming.md:5,12`);
AP-side packing ceiling **6.0-8.2 MB/s** uncached (`…:101`).

### 2.3 Transport: continuous ring, 8 KiB frames, 128 URBs

Hook side:

- ring 983,040 B, whole 1 ms subframes only, in a window they measured as quiet
  (`hook.c:270-279`); a non-integral ring (1.5 MiB) cost them 14.54 MSPS instead of
  15.36 with a pause and a gain transient at every lap (`hook.c:267-269`);
- one frame = `RADIO_FRAME` 8192 B = 16 B header + 8176 samples = 0.53 ms; "with half of
  it the goggles' cores are too busy to be on time" (`radio.h:11`);
- the frame is packed into a SHARERAM buffer (`0x73370000`, right after the ring) or into
  `.bss` (`hook.c:110-111,279,690-695`), cleaned from the cache if cached (`hook.c:946`),
  then handed to `DEV_WRITE` on `usb0bulk10` — one write per 8 KiB frame, the DWC3 DMAs
  from SHARERAM, no M7 copy of the payload (`hook.c:978-995`, `1018-1029`);
- reader pacing: 3/4-full overrun skip with the skip counted (`hook.c:844-854`), the
  2-subframe antenna guard, and a deliberate 1-tick sleep every 16 frames because a task
  that never sleeps makes the radio reset after ~5.4 s (`hook.c:883-891`).  The
  `PK_LATE`/`PK_SPINS` logic (`hook.c:892-909`) trades a fraction of a ms of latency for
  not missing the tick, so the stream stays aligned to the RTOS.

Host side (`radio.c`):

- 128 URBs × 8192 B = 1 MiB in flight = 68 ms of stream (`radio.c:27`, `radio.h:11`);
- `CHUNK` 64 frames = 512 KiB = 34 ms per request, and the **next request is submitted
  before the current one is drained** (`radio.c:28,314-324,412-424`) — that is what
  leaves no gap between chunks;
- a 128-frame ring for the decoder, and when it is full the frame is dropped and its
  sample count added to the *next* frame's `lost` (`radio.c:30,296-312`), so the decoder
  keeps its line timing through a host hiccup;
- reader thread at `SCHED_FIFO` 10 (`radio.c:437-440`).

At 15.36 MB/s on a link that measures 25-27 MB/s this leaves ~1.6× headroom, which is
why 20 MHz costs nothing on the wire.

### 2.4 The four-receiver patch

At `bw=5` the stock firmware computes a receiver count that comes out as **two**, so two
of the four RXDFE chains stop ticking.  The patch replaces one call with `mov r0, r1`
(return the second argument, "the number as configured") and is applied at run time to
SHARERAM, not to the firmware on disk:

```c
/* hook.c:72-76 */
#define L1C_RX_COUNT         0x7302f8a8u
#define L1C_RX_COUNT_STOCK   0xfe1ff7fbu  /* bl limit */
#define L1C_RX_COUNT_ALL     0xbf004608u  /* mov r0, r1; nop */
```

`code_swap()` only writes if the word still holds the known value, and the same call
reverts it at `bw=4` (`hook.c:162-168,674-675`).  The address is in the SHARERAM window
`0x73000000..0x733fffff` that both hooks already map RW via MPU R12
(`hook.c:115-123`, `sdr/s2_ap_hook.c:196-203`), so this needs no LK-time patch and no
ITCM write — unlike our Band-4 table patch (`sdr/s2_ap_bringup.py`).

Two consequences are visible in the code and matter for a port:

- `search_hold()` refuses to hold the search at `bw=5` until it has seen **three
  consecutive milliseconds with all four chains ticking**, and gives up after 8 requests
  ("held with two is better than the search's pauses") (`hook.c:173-193`);
- a `VTASK_DELAY(60)` after the swap instead of 20 (`hook.c:676`).

---

## 3. Gap: which of our limits do they share?

Our four stated limits, one at a time.

**(a) "at most two chains per 64-bit DMA word" — shared, and irrelevant to them.**
The limit is a property of the dump engine, not of their design: they never ask for more
than one chain, so a 2-lane ring is all they need.  Nothing in their code tests whether
the engine could pack 3 or 4 chains: the shipped path writes a single-bit mask
(`RADIO_ALL` → `1u << best`, `hook.c:347-358,370,482`; the `-a` option documents 1, 2, 4
or 8, `radio.h:27`).  Their answer to "four antennas" is to
time-multiplex one lane, which sidesteps the limit entirely rather than lifting it.
*Not determinable from the code* whether a 3- or 4-chain mask would work at all.

**(b) "captures 4-8 ms per window" — not shared; this is the structural difference.**
Our capture path arms the ring, fills a fixed length, **stops the dump**, then bulk-reads
a frozen snapshot (`sdr/s2_ap_hook.c:946-1045`); the window is 983,040 B on G3
(`sdr/s2_sdr_daemon.c:704-711`) = 4 ms at 2 lanes / 15.36 MSPS, and the readout at
~25 MB/s takes ~39 ms, so the receiver is sampled ~9 % of the time.  Theirs never stops
the ring: the reader follows the write pointer and the ring absorbs the jitter
(`hook.c:457-489,829-954`).  Their picture is continuous by construction; ours is
stitched.  They *do* share the consequence of a short ring: at 20 MHz the ring is 4 ms,
so a slow reader loses samples and the antenna switch has to be deferred (§2.1) — but
the failure mode is a counted skip, not a dead window.

**(c) "link-bound" — shared, and solved by compression rather than by bandwidth.**
They move 8× fewer bytes per sample (1 B instead of 8 B) plus 2× fewer samples at 20 MHz,
so the link sees 16× less than the ring at `bw=5`.  We do have the same idea on the AP8
route (1 byte/sample of phase *difference*, `sdr/s2_ap_hook.c:736-790`) but cap at
6.0-8.2 MB/s because the ring is uncached; they reach 15.36 MB/s with the D-cache on.
So the shared limit is real, and the difference is *implementation*, not architecture.

**(d) The uncached-AXI ceiling — not shared, and this is the single biggest delta.**
Our own comments put the uncached packer at ~4 MSPS with one read per sample and ~8.2 MB/s
with 32-byte bursts (`sdr/s2_ap_hook.c:737-742,806-808`); they measured 70 cycles/sample
for the first packer and got to 12.4-19.5 cycles/sample after moving the LUT to ITCM,
batching stores, prefetching and enabling the D-cache (`hook.c:250-264,511-546,599-624`).

---

## 4. Port candidates, ranked

Ranked by expected gain per unit of risk, with the dependency order.  "Gain" is against
our current stack; every number is either measured by them (their hardware, their
firmware) or by us (ours) — none is extrapolated without saying so.

### P1 — Absolute phase bytes from a LUT, demodulate on the host
**Where:** `sdr/s2_ap_hook.c` (`run_iq_demod_s8`, the packer at 736-790) + the host
consumer (`process_phase_frame` in `sdr/s2_sdr_daemon.c`).
**What:** emit the *angle* of each sample (a 1-byte lookup on the top bits of I and Q,
table in ITCM) instead of the phase *difference*.  The host subtracts consecutive bytes.
**Gain:** cheaper per sample on the M7 (one load, two bit-field extracts, one table load,
one store — their `iq_pack.h:16-20`), and it is the **prerequisite** for P4: a chain
switch corrupts a difference-based discriminator, but absolute phase can be re-based at
the seam.
**Risk:** low-medium.  Wire format change plus a host demod change; the demod's sync
logic must be re-checked against our existing `hsync`/`vsync` counters
(`sdr/s2_sdr_daemon.c:1087-1105`).  No stock-memory risk.
**Note:** our `iq_pack.h` does not exist in our tree (no history for it), so this has to
be written fresh from the description, not lifted.

### P2 — D-cache over the DMA ring for the duration of a packed command
**Where:** `sdr/s2_ap_hook.c` only (new MPU region + `SCB_CCR`/`DCISW`/`DCCISW` helpers),
used by `run_iq_demod_s8` and the int8 streamer.
**What:** map ring + frame buffer as write-back cacheable in an unused MPU region
(R13 is free; R12 is our SHARERAM window and takes lower priority), enable the D-cache
only inside the command, invalidate before enabling, clean + disable + drop the region at
exit.  Whole-cache maintenance by set/way, not per line.  Stock code keeps running on its
own non-cacheable regions and never sees it (`hook.c:250-264,388-436,599-624`).
**Gain:** the uncached ceiling is 6.0-8.2 MB/s (`findings/sdr/rxdfe-and-iq-streaming.md:101`);
they measure 15.36 MSPS at 19.5 cycles/sample.  Expect **~1.9×** more samples per second,
i.e. our AP8 route stops dropping roughly half the stream.  This is the change that turns
our 1.5 MB "102 ms of phase" window (`sdr/s2_sdr_daemon.c:2466-2471`) into something that
actually keeps up.
**Risk:** **high — the riskiest item here.**  The D-cache belongs to a core that also runs
the radio's own tasks; a wrong region, a missed clean, or leaving the cache on at exit can
corrupt stock state.  Their mitigation is exactly: one region, subregions off, on only
during the command, invalidate-then-enable, clean-then-disable.  Their ring placement
matters too — see P3.

### P3 — Move the ring to the quiet window, whole subframes only
**Where:** `sdr/s2_ap_hook.c` constants (`IQ_DUMP_DST`, `ring_len` at 819, 663, 515).
**What:** their measurement is that stock keeps writing I/Q-like data to
`0x73200000..0x73277fff` and from `0x733c0000` up *even with the capture stopped*, and
that `0x73280000..0x7337ffff` (8 subframes) is quiet (`hook.c:271-279`).  Our 1.5 MiB ring
at `0x731d8000` (`sdr/s2_ap_hook.c:819`) crosses exactly the first of those, which would
also poison a cached ring.  Ring length must be a whole number of 1 ms subframes:
their non-integral 1.5 MiB ring cost 5 % of the sample rate plus a visible glitch per lap
(`hook.c:267-269`).
**Gain:** removes a suspected source of artefacts in our long captures, and is a
precondition for P2 being safe.
**Risk:** low (constants), but **must be re-measured on N3** — their quiet window is a G3
`01.00.1600` observation, and our N3 layout differs (`0x71203634` vs `0x71202e64` for the
dump control).

### P4 — Antenna selection inside the hook (mask rewrite mid-ring)
**Where:** new picker in `sdr/s2_ap_hook.c`; a new role in `sdr/analog_routes.c`
(today masks with 3+ bits are rejected at 285-290); route/status plumbing in
`sdr/s2_sdr_daemon.c`.
**What:** poll the four `RXDFE_POWER`/`RXDFE_TICKS` pairs every ms, pick with the ratio +
clip + fade logic, rewrite `RXDFE_DUMP_CTL[19:16]` two subframes ahead, tag each frame
with the chain, join phase at the seam and keep a DC-offset estimate per chain.
**Gain:** the largest picture-quality win of the set.  Today `auto` picks once and `div`
needs a whole extra probe capture (`sdr/s2_sdr_daemon.c:2443-2452`); this makes the
receiver follow the strongest of four chains every 3-5 ms without ever stopping.
**Risk:** medium.  Depends on P1.  Needs the 2-subframe lead (so the switch guard of
`hook.c:855-857`), a per-chain DC offset on the host (`offset.c`'s role), and a live
check that a mid-ring mask change behaves the same on N3/G3-1400 as they measured on
G3-1600.

### P5 — Pipelined requests and many URBs on the host side
**Where:** the daemon's USB path (`sdr/s2_sdr_daemon.c:410-428`) — synchronous
`USBDEVFS_BULK`, 64 KiB chunks, one command per loop.
**What:** 128 async URBs of one frame each, and submit the next stream request before
draining the current one (`radio.c:234-324,412-435`).
**Gain:** removes the inter-window dead time; without it, even a fast AP leaves gaps
between requests.  Our own async prototype stalled at 256 KiB / 18.08 MB/s
(`findings/sdr/rxdfe-and-iq-streaming.md:14`) so this is not free.
**Risk:** medium — a substantial daemon refactor.  Lower priority if P2+P3 make one long
continuous stream possible.

### P6 — 20 MHz with the receiver-count patch
**Where:** `sdr/s2_ap_hook.c` (a `code_swap` on the `bw=5` path, plus the 2:1 `[1 1]`
decimation so the wire rate stays 15.36 MB/s); the daemon already accepts `bw=5`
(`sdr/s2_sdr_daemon.c` `CMD_SET_BW` / `CMD_SET_BW_EX`).
**Gain:** 2× RF bandwidth: their README says 10 MHz leaves "a faint echo" on the sharpest
OSD edges (`mods/analog/README.md:36`).  Bench numbers show it can be clean: 411 s
unbroken, 0 lost samples, 0 radio resets in 11 starts (`docs/safety.md:165`).
**Risk:** **highest.**  Their own caveats: 2 of 12 gain changes cost 1-5 s of picture
(0 of 6 at 10 MHz), 3 of 11 starts needed a retry, and before the fix the radio reset
5.4 s after *every* start (`docs/safety.md:165`).  Our N3 attempt failed outright
(3.04 MB/s, `bulk IN -108`, hook unresponsive until re-bringup —
`findings/sdr/rxdfe-and-iq-streaming.md:97-100`).  The patch address is a code word in
SHARERAM and is firmware-specific: ours targets N3 `0900` and G3 `1400`, theirs G3
`1600`.  **Recommendation: do P1-P4 first, then treat 20 MHz as a bench experiment
gated on firmware detection**, exactly as they do (their shipped flags are `bw=4`,
`radio.h:12`; the README's limits say "the receiver takes in 10 MHz").

### Not worth porting
- **The `L1C_RX_COUNT` swap itself** as a general feature: it is one word of a specific
  firmware image, and it is only meaningful with P6.
- **Their frame/pacing machinery for the panel** (`pace.h`, 2-242): that is a
  display-sync problem we solve differently and it is out of scope for the radio path.
- **Their gain-register writes**: already covered on our side
  (`findings/sdr/fast-gain-in-radio.md`, PR #125).

---

## 5. Unknowns

1. **Can the dump engine put 3 or 4 chains in the ring?**  Neither codebase answers it.
   We assert two lanes from the observed layout; they never try.  A 4-chain mask is
   untested on both sides, and our `analog_routes.c` rejects it before it reaches the
   hardware.
2. **What the patched call actually computes.**  `0x7302f8a8` is replaced by `mov r0, r1`,
   which is only correct if `r1` is the count; that is their reading of the L1C image, not
   something the mod's source proves.  Disassembling the L1C code around `0x7302f8xx`
   would settle it — not done here (no hardware, and the image is not in this tree).
3. **Whether `0x7302f8a8` exists with the same value on G3 `01.00.1400` or N3 `0900`.**
   The swap is guarded (`code_swap` no-ops if the word differs) so it fails safe, but
   whether 20 MHz works there is unknown.
4. **Their real USB headroom at 20 MHz.**  They publish picture continuity, not a bus
   rate.  The 25-27 MB/s figure is *ours*, measured on the same `usb0bulk10` interface;
   using it to conclude "1.6× headroom" is an inference, not their measurement.
5. **What `bw=5` does to the analog filter.**  The code only writes the bandwidth code
   (`set_bw_code`, `hook.c:195-207`); the RF filter width follows the firmware's own
   table and is not visible here.  Whether 20 MHz widens the analog filter or only the
   sample rate is not determinable from the mod.
6. **Whether the four receivers really share gain and clock at `bw=5`.**  `antenna.h:2-4`
   asserts it; at 20 MHz the count patch is new, and their own note mentions a second
   call site that also computes a count and is *not* patched (`hook.c:72-73`), so not
   every path that touches the receiver count at `bw=5` is covered.
7. **How much of a 2 ms seam our demod tolerates.**  Their join assumes the picture is
   unbroken across the switch; our AP8 path restarts its discriminator after a lap
   (`sdr/s2_ap_hook.c:718`) and we have no per-chain DC offset state, so the seam
   behaviour on our demod is unmeasured.

---

## 6. Sources

- `tinkerglass-org/tinkerglass` @ `fork-MacieGx/feat/analog-20mhz-4ant` (`e7a8eb09`):
  `mods/analog/hook/hook.c`, `mods/analog/view/{antenna.h,iq_pack.h,radio.c,radio.h,view.c,offset.c,pace.h}`,
  `mods/analog/README.md`, `mods/analog/mod.json`, `docs/safety.md`.
  Commits of interest: `2395c106` (all four antennas at 20 MHz), `b447c96a` (average
  sample pairs before decimating), `f29e9d4a` (no antenna change a whole ring ahead),
  `c9763eed` (keep the receive hook ahead of the ring), `857b6ac7` (count receiver pauses
  at the 20 MHz ring rate), `eda40c9f` (bench results).
- `Tinkerglass-MacieGx-PRs/{84,107,109,113,125}.json` — PR bodies; #84's "sample by
  sample" wording is superseded by the code on this branch, #113 and #125 confirm the
  four-receiver and per-frame gain designs.
- OpenDJI, this worktree: `sdr/s2_ap_hook.c`, `sdr/s2_sdr_daemon.c`, `sdr/analog_routes.c`,
  `findings/sdr/{rxdfe-and-iq-streaming.md,antenna-paths-and-combos.md,fast-gain-in-radio.md}`.

Licence note: `mods/analog/hook/hook.c` and `mods/analog/view/iq_pack.h` are MIT with an
OpenDJI attribution; `mods/analog/view/antenna.h`, `radio.c`, `offset.c`, `pace.h` are
AGPL-3.0-or-later.  The AGPL files' techniques are described here in our own words and
must be re-implemented, not copied, if adopted.
