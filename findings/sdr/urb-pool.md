# Depth-N host USB reads: the ordered URB pool, and what it should buy

**Status:** offline implementation + host-only tests. **Nothing here is measured on
hardware yet.** Every throughput number is tagged `[measured]` (with the document it
came from), `[their measurement]`, or `[estimate]` (with its basis). The code is real
and the ordering/refill/fallback properties are proven by `sdr/test_usb_bulk.c`; the
MB/s table is a prediction.

**Scope:** the host side of the Sparrow2 `usb0bulk10` bulk-IN pipe (`2ca3:1020`,
interface 10, EP `0x8b`). The device-side class pool is *not* touched here. The point
of this work is to remove the host as the serialiser, so that the next measurement
tells us whether the remaining wall is the device.

Companion documents: [`m7-usb-throughput.md`](m7-usb-throughput.md) (the 25 MB/s
wall and the two models), [`tinkerglass-iq-transport.md`](tinkerglass-iq-transport.md)
(the 94 MB/s third-party result and the 47 µs + 9.2 ns/B fit).

---

## 0. TL;DR

* The old path is one `USBDEVFS_BULK` ioctl per 64 KiB. At 25.5 MB/s that is
  **2.45 ms per transfer** `[measured]`; the pipe is idle ~95 % of the time.
* The new path posts **K bulk-IN URBs of S bytes** (`USBDEVFS_SUBMITURB`), reaps
  them as they complete (`USBDEVFS_REAPURBNDELAY`, the non-blocking form of
  `REAPURB`), and **reassembles the stream by submission sequence number**. It
  refills before consuming, falls back to the synchronous `USBDEVFS_BULK` path when
  the kernel or device refuses async URBs, and never writes a byte past a gap.
* Defaults are **S = 8 KiB, K = 8**; `bench-async` accepts any `S × K` up to
  64 KiB × 128. The pool has one extra buffer so a freed buffer is re-posted before
  the consumer touches its completion.
* The prediction is not "94 MB/s from depth alone". It depends on which device
  node size our image has:
  * **stock 2 KiB pool** → depth-N saturates at **~31 MB/s**; the host queue is
    necessary but the pool is the cap.
  * **widened 32 KiB pool** → depth-N reaches **~94 MB/s at 32 KiB** and
    **~67 MB/s at 8 KiB**; the host queue is the whole win at 8 KiB.
  * At depth 1 the prediction is **4–27 MB/s** depending on chunk and pool; the
    existing 64 KiB number (25.5–27.5) is consistent with both pool sizes, which
    is why the 8 KiB rows are the discriminator.

---

## 1. What was built

| File | What it is |
|---|---|
| `sdr/usb_bulk.h` / `sdr/usb_bulk.c` | Freestanding ordered depth-N bulk-IN state machine + driver. No libc, no kernel headers. |
| `sdr/test_usb_bulk.c` | Host-only fake device: FIFO/LIFO/random completions, short URBs, a failed URB, submit refusal, refill trace. 98 checks. |
| `sdr/s2_usb3_ctl.c` | The usbfs backend (`submit`/`reap`/`cancel`/`write`/`sync_read`), the `bench-async` subcommand, and the ordered `streamraw ... async [chunk] [depth]` path. |
| `sdr/build.sh` | Cross-compiles `s2_usb3_ctl.c usb_bulk.c`; runs the new host test. |
| `.github/workflows/test.yml` | Adds `usb_bulk.c test_usb_bulk.c` to the SDR host suite. |

The daemon is untouched. The new path is opt-in through the bench tool and the
`async` argument of `streamraw`; both default to the old synchronous behaviour.

### 1.1 The old `streamraw ... async` was wrong

The previous async block wrote **each reaped URB immediately**, in reap order, and
then resubmitted it. usbfs does not promise reap order, so a completion for URB 5
arriving before URB 4 wrote the stream out of order. That is silent data corruption
for I/Q. The new path replaces it: completions are stored under their sequence
number and only the oldest outstanding sequence is handed to the writer.

---

## 2. The design

### 2.1 The invariant

Each submission gets a monotonically increasing sequence number. Each buffer is in
one of four states:

```
FREE ──submit──► IN_FLIGHT ──reap──► DONE ──ready──► CONSUMED ──release──► FREE
```

The consumer may only see the buffer whose `seq == head_seq`; `head_seq` advances
only in `usb_bulk_release()`, after the bytes have been written. A completion for
sequence N+1 is therefore invisible until N has been consumed, no matter what order
the kernel reaps in. A failed URB sets a sticky error and `usb_bulk_ready()` returns
nothing, so nothing after the gap is ever written.

### 2.2 Refill before consume

The pool has `nbuf = depth + 1` buffers. At full depth there is one FREE buffer, so
after a reap the driver can submit the next sequence **before** writing the
completion it just reaped. The trace is:

```
REAP(seq N) → SUBMIT(seq N+K) → WRITE(seq N)
```

With `nbuf == depth` the same code works but must consume first:

```
REAP(seq N) → WRITE(seq N) → SUBMIT(seq N+K)
```

Both cases are tested (`test_in_order_refill_before_consume`,
`test_no_spare_buffer`). The extra buffer costs one chunk of memory and is what
keeps the pipe at depth while the consumer is doing I/O.

### 2.3 Short URBs

A bulk-IN URB may complete with fewer bytes than requested. The pipeline treats the
missing bytes as still owed by the device: it decrements `issued` by the shortfall,
so the deficit is requested again. The output stays contiguous because the device
stream is consumed in submission order; a short URB does not create a gap, it just
moves the next byte earlier. `test_short_urbs` and `test_short_out_of_order` check
the concatenation against one reference stream.

### 2.4 Fallback

Two cases:

1. **The first submit is refused.** Nothing was read; the driver reads the whole
   `total` through `sync_read` (the same `USBDEVFS_BULK` primitive as
   `bulk_read_exact`) and writes it through the same writer. `mode=sync`.
2. **A submit is refused mid-stream.** The driver stops submitting, drains the
   in-flight URBs in order, then sync-reads the remainder from `consumed`. No byte
   is lost or duplicated; `mode=fallback` and `fallback_bytes` say how much came
   from the fallback.

A *failed URB* (negative completion status) is different: the stream after it is
not trustworthy, so the driver cancels the remaining URBs and returns the error.
The bytes already written are a correct prefix; nothing after the gap is written.

### 2.5 usbfs backend details

* `USBDEVFS_SUBMITURB` per URB; `usercontext` carries the pool cookie, so a
  completion maps back to a buffer without trusting the returned pointer.
* `USBDEVFS_REAPURBNDELAY` rather than blocking `USBDEVFS_REAPURB`: async usbfs
  URBs have **no per-URB timeout**, and a stalled device would block the tool
  forever. The backend polls with a 5 s idle deadline (reset on every completion)
  and a 50 µs sleep. This is the same reap mechanism; only the wait is bounded.
* `USBDEVFS_DISCARDURB` on the error path, then reap the cancellations.
* The pool is 129 × 64 KiB = 8.06 MiB of static BSS, 4096-byte aligned, so the
  buffers are page-aligned and contiguous. The default run (8 KiB × 8) touches
  72 KiB of it.

---

## 3. Numbers

### 3.1 What is measured today

| Path | Rate | Source |
|---|---:|---|
| `CMD_READ_MEM` | 27.37 MB/s | `m7-usb-throughput.md` §1 `[measured]` |
| `CMD_BENCH_TX` (N3) | 25.60 MB/s | ibid. `[measured]` |
| `CMD_BENCH_TX` (G3) | 27.47 MB/s | ibid. `[measured]` |
| `CMD_IQ_STREAM_RAW` (G3) | 25.52 MB/s | ibid. `[measured]` |

64 KiB / 25.52 MB/s = **2.446 ms per host transfer** `[derived]`. The pipe is idle
~95 % of the time.

### 3.2 The third-party fit

Their two dated points on the stock class `[their measurement]`:

* 5 nodes × 2 KiB → **31 MB/s**, each node costing one transfer + one ZLP + one
  interrupt;
* the same writes at 32 KiB per node → **94 MB/s** with 8 KiB host frames;
* raw ring→pool copies reach **117 MB/s** (still under the ring's 122.88).

Fitting `T = a + b·S` to the two node sizes gives `a ≈ 47 µs` and `b ≈ 9.2 ns/B`,
asymptote ≈ 109 MB/s (`tinkerglass-iq-transport.md` §Q5). This is *their* fit on
*their* unit; whether our image has the same class pool is exactly what the bench
is for.

Node costs from the fit:

| Device node size | `T = 47 µs + 9.2 ns/B` | Serial rate |
|---:|---:|---:|
| 2 KiB | 65.8 µs | 31.1 MB/s |
| 8 KiB | 122.4 µs | 66.9 MB/s |
| 16 KiB | 197.7 µs | 82.9 MB/s |
| 32 KiB | 348.5 µs | 94.0 MB/s |
| 64 KiB | 649.9 µs | 100.8 MB/s |

### 3.3 Two decompositions of our 2.45 ms

Our measured 64 KiB transfer is 32 × 2 KiB nodes or 2 × 32 KiB nodes, depending on
the pool. Anchoring the fit to the measured 2.45 ms gives two different host gaps:

| Our pool | Device time for 64 KiB | Residual host gap |
|---|---:|---:|
| stock 2 KiB | 32 × 65.8 = 2.11 ms | **0.34 ms** |
| widened 32 KiB | 2 × 348.5 = 0.70 ms | **1.75 ms** |

Both reproduce the measured 25.5–27.5 MB/s, so the 64 KiB number cannot tell us
which pool we have. The 8 KiB rows can.

### 3.4 Predicted chunk × depth table

`[estimate]` — fit above, host gap from §3.3, depth-N means the host gap is
overlapped and the device is the serialiser. MB/s here is **10^6 B/s**; the tool's
`print_rate()` divides by 2^20, so its number is ~4.9 % lower (MiB/s). Compare like
with like.

| chunk | depth 1, stock 2 KiB pool | depth 1, widened 32 KiB pool | depth 128, stock pool | depth 128, widened pool |
|---:|---:|---:|---:|---:|
| 8 KiB | **13.5** | **4.4** | **31.1** | **66.9** |
| 16 KiB | 18.8 | 8.4 | 31.1 | 82.9 |
| 32 KiB | 23.5 | 15.6 | 31.1 | **94.0** |
| 64 KiB | 26.8 | 26.8 | 31.1 | **94.0** |

How to read it:

* **Stock pool, depth 128** is flat at 31.1 MB/s: the device does 2 KiB nodes and
  the host queue only removes the host gap. This is the "pool widening is the
  primary lever" world.
* **Widened pool, depth 128** is 66.9 at 8 KiB and 94.0 at 32 KiB: the host queue
  is the whole win, and 8 KiB frames are enough because the device node is large.
* **Depth 1, 8 KiB** is 13.5 (stock) vs 4.4 (widened). The old plan's "~3.3 MB/s
  if the 2.45 ms is a fixed depth-1 cost" is the extreme of the widened-pool case;
  the stock-pool case says most of the 2.45 ms is 32 device nodes, not host
  latency. A measured 13–14 MB/s therefore points at the pool, not at the host.

The 64 KiB column is the control: both worlds predict ~26.8 MB/s, which is what we
already measure.

---

## 4. Bench commands

Prerequisites: goggles booted, `s2_ap_bringup.py` done, **daemon stopped** (it owns
interface 10), root on the E3T, and the AP hook running. `bench-async` streams
`CMD_BENCH_TX` from a fixed region, so it does not need the DFE or a VTX.

### 4.1 First command (the discriminator)

```sh
./s2_usb3_ctl bench-async 0x731d8000 0x800000 8192 1
```

8 MiB from the uncached I/Q region, 8 KiB URBs, depth 1. Read the result against
§3.4:

| Result | Reading |
|---|---|
| ~3–5 MB/s | The 2.45 ms is a fixed per-host-URB cost; the host gap is real and large. |
| ~13–14 MB/s | Most of the 64 KiB cost is 32 × 2 KiB device nodes; the pool is the lever. |
| ~50–67 MB/s | Neither decomposition holds; the 64 KiB baseline is measuring something else (class-ring staircase, max-packet, …). |

### 4.2 The chunk × depth matrix

```sh
for c in 8192 16384 32768 65536; do
  for d in 1 8 32 128; do
    ./s2_usb3_ctl bench-async 0x731d8000 0x800000 "$c" "$d"
  done
done
```

16 runs × 8 MiB. At the current 25 MB/s a depth-1 run is ~0.34 s, so the whole
matrix is well under a minute plus command overhead. Each line prints:

```
BENCH_ASYNC src=0x731d8000 bytes=8388608/8388608 chunk=8192 depth=128 high_water=128 mode=async in ... ms (... MB/s)
```

* `high_water` must equal `depth`; if it does not, the kernel refused some submits
  and the run is not testing the intended depth.
* `mode=async` is the only mode that tests the pipeline. `mode=fallback` means the
  number is a mix of async and synchronous bytes; `mode=sync` means the first URB
  was refused and nothing was pipelined. Re-run at a lower depth/chunk and read
  `dmesg`.

### 4.3 Baseline and correctness controls

```sh
# the old synchronous path, same 8 MiB
./s2_usb3_ctl bench 0x800000 0x731d8000

# the same stream through both paths; must be byte-identical
./s2_usb3_ctl streamraw 0x800000 0x04 4 1 /tmp/sync.bin
./s2_usb3_ctl streamraw 0x800000 0x04 4 1 /tmp/async.bin async 8192 8
cmp /tmp/sync.bin /tmp/async.bin
```

`streamraw` needs the dump engine armed (VTX on), unlike `bench`. The `cmp` is the
end-to-end ordering check on hardware; the host test already proves the state
machine, but this catches a backend mistake (wrong cookie, wrong buffer pointer).

### 4.4 Fast-source control (only if depth barely helps)

`CMD_BENCH_TX` takes the source address, so no rebuild is needed:

```sh
./s2_usb3_ctl bench-async 0x61180000 0x18000 8192 8   # hook SRAM
./s2_usb3_ctl bench-async 0x731d8000 0x18000 8192 8   # uncached SHARERAM
```

If SRAM ≫ SHARERAM, the per-byte class copy is the wall (see
`m7-usb-throughput.md` §7 step 3); if both are the same, the wall is the class/DWC3
machinery, not the source.

---

## 5. What would falsify the hypothesis

The hypothesis is: **the 25 MB/s wall is the host's depth-1 round trip, so posting
K URBs removes it, and the device then runs at its node-limited rate.**

| Observation | What it falsifies | What to do |
|---|---|---|
| depth 128 at 8 KiB ≈ depth 1 at 8 KiB (no gain) | "The host is the serialiser." The device stalls despite posted buffers, or the class ring caps. | Stop host work; read the class pool and the `DEV_WRITE` loop. |
| depth 128 at 8 KiB ≈ 31 MB/s **and** 32 KiB ≈ 31 | "Depth alone is enough." The stock 2 KiB pool is the cap. | Widen the pool (`0x61021bb8` recipe in the tinkerglass doc), then repeat. |
| depth 128 at 8 KiB ≈ 67 **and** 32 KiB ≈ 94 | The host queue alone reproduces their result; the pool is already wide. | Ship the host path; re-rank pool widening to #2. |
| depth 1 at 8 KiB ≈ 3–4 | The 2.45 ms is a fixed per-host-URB cost; the device is not node-limited. | Depth is the whole fix; pool widening is secondary. |
| depth 1 at 8 KiB ≈ 13–14 | The 64 KiB baseline is mostly 32 device nodes; the host gap is small. | Pool widening is the primary lever; depth is still needed for the residual. |
| depth 1 at 8 KiB ≈ 50–67 | Neither decomposition: the 64 KiB number is measuring a staircase or a per-byte cost, not `a + b·S`. | Re-read the class ring; re-run the 64 KiB control. |
| `mode=fallback`/`sync` at high depth | The kernel or device refused async URBs; the number is not the pipeline. | Lower depth/chunk; check `high_water`; read `dmesg`. |
| async `streamraw` file differs from sync | The backend is wrong even though the state machine is right. | Stop; compare the first differing offset; check cookie/buffer mapping. |

The one result that would kill the whole direction is the first row: **no gain at
any depth**. That would mean the device is not waiting for the host, and the host
queue is not the missing 1.8 ms.

---

## 6. Risks

1. **Kernel / HCD URB limits.** 128 URBs × 32 KiB = 4 MiB; × 64 KiB = 8 MiB. The
   xHCI/DWC3 host ring, the endpoint queue length and the usbfs per-file limits can
   refuse a submit (`-ENOMEM`, `-EINVAL`, `-ENODEV`). The pipeline falls back, but a
   mid-stream refusal makes the run a mix (`mode=fallback`). `high_water` is the
   honest depth. Start at 8, then 32, then 128.
2. **usbfs memory accounting / pinned pages.** Each in-flight URB's buffer may be
   pinned or bounce-buffered depending on the kernel and IOMMU. `RLIMIT_MEMLOCK`,
   the usbfs memory cap, or a small `ulimit -l` can limit depth before the device
   does. The pool is static, page-aligned BSS (the best case); if submits fail at
   depth, lower it and read `dmesg` for `usbfs`/`xHCI` warnings.
3. **Device-side depth is still 1.** The host queue only helps if the device's
   blocking `DEV_WRITE` completes as soon as a host buffer is posted. If the class
   waits for a completion interrupt, or the 512-byte buffer (32 × 16-byte events,
   *if* that is the event ring) back-pressures a 128-URB queue, depth buys little.
   The 8 KiB depth sweep is the test; the first row of §5 is the failure mode.
4. **No per-URB timeout in usbfs async.** The tool polls `REAPURBNDELAY` with a 5 s
   idle deadline, so a stalled device fails the run instead of hanging forever, but
   a device that stops mid-stream can still wedge the endpoint until a fresh
   bring-up. Budget two bring-ups per session.
5. **Max packet (LIVE runtime descriptor is 1024).** The static firmware synthesis path advertises 512-byte bulk packets on
   a 5 Gbps link (`m7-usb-throughput.md` §2.2(e)). That is a separate ~2× lever and
   may cap the per-node rate; it is not changed here. If 32 KiB depth 128 lands
   well below 94, check the descriptor before blaming the pool.
6. **Fallback after a mid-stream refusal assumes the device stream continues.**
   If the device aborts the whole transfer when a host URB is refused, the sync
   fallback reads the wrong bytes. Treat `mode=fallback` numbers as invalid for the
   sweep; only `mode=async` is a measurement of the pipeline.
7. **The bench source is uncached SHARERAM.** `0x731d8000` is the same source as
   every earlier measurement, so the per-byte device cost includes the class
   memcpy. Use §4.4 to separate the source from the machinery.
8. **The tool prints MiB/s.** `print_rate()` divides by 2^20 while this document
   uses 10^6 B/s. The gap is ~4.9 %; do not compare a tool line to a table row
   without converting.

---

## 7. What is proven, and what is only predicted

**Proven by `sdr/test_usb_bulk.c` (host only, no device):**

* Out-of-order completions (LIFO and pseudo-random) still produce the reference
  stream byte-for-byte. The tests assert that the completions really were out of
  order, not just that the code survived.
* A short URB is topped up by re-requesting the deficit; the output stays
  contiguous and the total is exact.
* A failed URB stops the stream at the gap: the output is the correct prefix, no
  byte after the gap is written, and the remaining URBs are cancelled.
* With `nbuf == depth + 1`, a freed buffer is re-posted before the consumer writes
  its completion (refill-before-consume). With `nbuf == depth`, the driver consumes
  before refilling (the documented no-spare behaviour).
* A first-URB refusal falls back to synchronous reads for the whole stream; a
  mid-stream refusal drains the in-flight URBs and falls back for the remainder,
  with no loss or duplication.
* The state machine rejects a double reap and a double submit; the sticky error
  stops consumption.
* `s2_usb3_ctl.c usb_bulk.c` cross-compiles freestanding for aarch64 with
  `-Wall -Wextra`; `bash sdr/build.sh` and the SDR host suite pass.

**Only predicted (needs hardware):**

* That the kernel and device accept depth 8/32/128 and that the host queue raises
  throughput at all.
* Every MB/s number in §3.4. They are the third-party's 2 KiB/32 KiB fit anchored
  to our 64 KiB measurement, not our own device's curve.
* That our class pool is 5 × 2 KiB, that our node cost is 47 µs + 9.2 ns/B, and
  that our device's `DEV_WRITE` completes on a posted host buffer rather than on a
  reap.
* That the fallback semantics match the device's behaviour when a host URB is
  refused mid-stream.

---

## 8. Reproduce the offline work

```sh
cd sdr
gcc -O2 -Wall -Wextra usb_bulk.c test_usb_bulk.c -o /tmp/t_ub && /tmp/t_ub
# 98 checks, 0 failure(s)

# the freestanding aarch64 tool, same flags as build.sh
clang --target=aarch64-linux-gnu -mcpu=cortex-a53 -O2 -Wall -Wextra \
  -fno-stack-protector -nostdlib -nostdinc -fno-builtin -static \
  -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096 \
  -o /tmp/s2_usb3_ctl s2_usb3_ctl.c usb_bulk.c
```

`bash sdr/build.sh` builds the real `sdr/s2_usb3_ctl` and runs the test as part of
the normal suite. CI runs the same host test in `.github/workflows/test.yml`.

---

## 5. First hardware run: N3, 2026-12-12

Measured with `bench-async` on a Goggles N3 (`e3t_zv300`, build `29024`, modem
variant `za530_lite`), 8 MiB from `0x731d8000`, daemon stopped:

| Chunk | Depth | MB/s |
|---:|---:|---:|
| 8 KiB | 1 | 11.0 |
| 8 KiB | 8 | 29.5 |
| 8 KiB | 16 | 28.8 |
| 8 KiB | 32 | 32.6 |
| 16 KiB | 16 | 30.3 |
| 32 KiB | 8 | 30.4 |
| 32 KiB | 16 | 30.1 |
| 64 KiB | 1 | 8.9 |
| 64 KiB | 8 | 28.4 |

**Depth helps about 3× and then saturates at ~30 MB/s.** Chunk size stops
mattering once the host keeps buffers posted, so the earlier 25 MB/s was indeed
host-limited — but the ceiling it uncovers is on the device side, not the link.
This is a smaller gain than the third-party 94 MB/s figure, and it means the
next lever is how the AP writes to the endpoint, not how the host reads it.

Depth 1 at 8 KiB (11.0 MB/s) versus depth 1 at 64 KiB (8.9 MB/s) also rules out
the "32 × 2 KiB device nodes" reading of the old 2.45 ms per 64 KiB: a smaller
chunk is *faster* per byte at depth 1, which fits a fixed per-transfer cost plus
a per-byte term rather than node splitting.

Not measured: G3 (disconnected), the daemon's own loop through this path, and
whether a larger depth with a device-side change moves the ~30 MB/s ceiling.

---

## 6. The ceiling, found: one 2 KiB class element per DMA

The depth sweep above removes the host and leaves a flat ~30–32 MB/s. That is
**one 0x800-byte CherryUSB pool element per DMA transfer**: in the live N3
`0900` image the class stores `(0x800, 5)` twice at `0xa458..0xa462` and
`usbd_bulk_write` (`0xab80`) loops `n = min(elem->cap, remaining); memcpy;
queue` once per element, so a 64 KiB `DEV_WRITE` is 32 submissions on EP `0x8b`
with 32 completions, ZLPs and task wakeups. 2048 B / 32.6 MB/s = 62.8 µs per
element, against the third-party `47 µs + 9.2 ns/B` fit's 65.8 µs at 2 KiB
(31.1 MB/s) — the same mechanism, measured on two units.

The element size is plain RAM and all five elements are enumerable through
`mp+0x14`/`mp+0x18`, so it can be widened from our hook. That, the addresses,
the `CMD_USB_POOL` report/widen command (default off) and the bench plan are in
[`usbdev-bulk-pool.md`](usbdev-bulk-pool.md). Predicted: 8 KiB → 67, 16 KiB →
83, 32 KiB → 94 MB/s.

Two consequences for this document's table:

* The §3.4 "stock 2 KiB pool" column is the world we are in; the "widened 32 KiB
  pool" column is reachable from the hook, not from a stock-firmware change.
* The §4.1 first command still stands as the discriminator, but its expected
  rows collapse: at depth 8 the answer is 29.5 MB/s (stock pool), which is why
  the matrix has to be run again after a widen to see the new knee.

## Kernel-driver follow-up under runtime permissive

[Runtime permissive and host-driver scope](permissive-sdr-host.md) records what an E3T
host kernel module can change after the N3 runtime SELinux permissive path.

* **Not a throughput lever at the stock pool.** Depth-N usbfs already saturates the
  stock CherryUSB pool: **LIVE** N3 `0900` build `29024` reaches 28.4–32.6 MiB/s at
  depth ≥ 8 (§5 above), and G3 `1600` is flat ~24–29 MiB/s ([m7-usb-throughput.md](m7-usb-throughput.md) §12).
  Replacing usbfs with a kernel driver does not change that device-side ceiling; the
  measured throughput lever is the radio-side pool widening (`ODJI_USB_POOL_WIDEN=1`,
  `CMD_USB_POOL` id 19), unavailable in the default `can_widen=0` hook state.
  **LIVE N3 `0900` 2026-12-23:** pool-widen hook `can_widen=1`, `widen 16384` reached
  96.13–97.79 MB/s `bench-async` (8 MiB, depth 8) and `revert` restored `2048/5`. Pure
  memory-stream bench, not a live route; details in
  [n3-sdr-baseline §8](n3-sdr-baseline.md#8-live-n3-volatile-hook-bench-2026-12-23-approved).
* **Reap wait is bounded, not per-transfer busy polling.** **STATIC**
  [`sdr/s2_usb3_ctl.c`](../../sdr/s2_usb3_ctl.c): `async_reap` polls
  `USBDEVFS_REAPURBNDELAY` and sleeps 50 µs only when no completion is returned
  (`EAGAIN`/`EINTR`), with a 5 s idle deadline reset on each completion. During an
  active stream completions are reaped without that sleep.
* **"Leaked URB locks" was an instrument artifact.** **DISPROVEN** as a general usbfs
  defect: `sdr/m7usb/s2_usb_bench` breaks its reap loop without discarding outstanding
  URBs and wedges the endpoint ([m7-usb-throughput.md](m7-usb-throughput.md) §12).
  `s2_usb3_ctl`'s `async_cancel` calls `USBDEVFS_DISCARDURB` and reaps cancellations;
  **LIVE** G3 runs completed 16 `bench-async`, 4 `streamraw` and 2 `demods8` runs
  without a wedge.
* **Remaining driver-only gains are narrow and unverified.** A resident host driver
  could provide a coherent DMA ring + mmap to `s2_sdr_daemon`, cut per-URB ioctl/reap
  overhead and decouple completion from A55 decode spikes, and could enable Bulk
  Streams only if descriptors, the xHCI controller and host stack support them. All
  are **HYPOTHESIS**; needed kernel symbols may be GPL-only, a resident module needs
  matching vermagic and `CAP_SYS_MODULE`, and permissive is volatile until reboot.
  Benchmark usbfs async against any driver first; see
  [permissive-sdr-host.md](permissive-sdr-host.md) for the plan and caveats.

