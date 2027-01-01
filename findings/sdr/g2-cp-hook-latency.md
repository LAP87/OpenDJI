# G2 Pigeon CP DMI hook path and the periodic RTA7 backlog

[Receiver research](README.md) · [Pigeon architecture](pigeon-zv900-architecture.md) · [G2 analog bench](g2-pigeon-analog-rx-and-display.md) · [G2 analog guide](../../docs/guides/g2-analog.md)

**Date:** 2027-01-01.
**Scope:** static reverse engineering of the validated Pigeon `wm169` CP
firmware (`10.00.81.84` container from the live `10.00.81.98` unit's
`pigeon_wm169/cp.img`) and Pigeon `normal.img` initramfs, plus host validation
of a launcher change. No live hardware was accessed in this worktree.
Existing live telemetry from the passing strips-8 session is quoted only as
previously recorded evidence.

**Labels:** **STATIC** = disassembly/decompilation and file inspection;
**HYPOTHESIS** = inferred cause or untested proposal; **HOST** = executed on
the development host (launcher tests, shell syntax, Python self-test).

**Method:** Ghidra 12.2 headless import of the stock ARM32 RTOS
(`ARM:LE:32:v7`, load base `0x10020000`) with targeted decompilation of the
task/queue/hook functions (`FUN_10078674`, `FUN_10078400`, `FUN_1018cf2c`,
`FUN_1018ccf0`, `FUN_10255460`, `FUN_10254a98`, `FUN_1019ad64`,
`FUN_10196628`, `FUN_101966d0`, `FUN_101a0978`, `FUN_101949a0`), plus
`arm-none-eabi-objdump` disassembly of the task/data tables, and inspection
of the decrypted live 39158 `normal.img` `LRFS`/`LDTB` chunks.

## Summary

- **STATIC:** the hook at `0x100786ac` runs inside CP task `DMI_10_TX`
  (task table entry `0x102602dc`, id `0x87`, fn `0x10078674`).  The stock
  priority word at `0x102602ec` is `0x00180004` (priority 24); the validated
  image patches it to `0x001e0004` (priority 30).  Lower numeric priority is
  higher priority on this RTOS (`Idle` is 255, `djios_sysd` is 1).
- **STATIC:** each set-1 AP frame (`CE FA ED FE ...`, including the 7-byte
  `0x2e` wake frame) travels CP `DMI_10_RX` (id `0x86`, prio 24) → HLC
  (id `0x6f`, prio 27) → `DMI_10_TX` (id `0x87`, prio 30).  HLC builds a
  2-byte reply message `[0x2e, 0]` and queues it to `DMI_10_TX`; the task
  dequeues it, calls the hook, and only then writes the 8-byte ACK
  `CE FA ED FE 02 40 2E 00` to ICC channel 27.  The ACK is therefore a
  completion signal for one budgeted hook call.
- **STATIC + recorded telemetry:** wake credits bound only the AP's own wake
  frames.  `DMI_10_TX` also receives messages from other CP senders; every
  dequeued message invokes the hook.  Up to 4 queued wake-ACK messages can
  therefore run ahead of a paused AP for ~48 ms (4 × 8 halves), and stock
  DMI traffic adds more.  Task message queues are unbounded linked lists
  (limited only by the shared pool); there is no AP-read-index backpressure
  in the hook mailbox.
- **STATIC:** the 128-slot × 46,080 B ring is 192 ms deep, the hook writes
  `mb[8]` once per copied half, and the sender skips ahead only above 100
  halves.  The clean runs show `bk_max` 80–87, `ovr=0`, `gap_ms=0`,
  `to=0`, so ring wrap/overflow and hook wait timeouts are not the cause.
  CP scheduler starvation would reduce `mb[8]` (underrun), not grow
  `mb[8] - rd`.
- **HYPOTHESIS (strongly supported by STATIC and recorded timing):** the
  periodic ~70–84-half backlog every ~5.07 s is AP0 Linux CPU contention
  from the stock **`console_hb`** init service.  Pigeon's device tree has
  **one CPU** (`cpu@0` only), and `init.rc` starts
  `/system/bin/console_hb.sh`, whose infinite loop sleeps 5 s and then forks
  about 13 `toybox`/`busybox` processes (`date`, five `cat`, two `sort`, two
  `xargs`, two `awk`, `expr`) and writes two lines to `/dev/console`.
  Recorded high-backlog windows repeat every **5.0757 ms median**
  (5.0528–5.0820 s, 11 intervals; one missed window), matching a 5 s sleep
  plus ~75 ms script runtime.  When AP0's sender loses the single core for
  ~75–100 ms, RTA7 keeps copying at real time and fills the ring; when the
  sender resumes, its catch-up burst fills the host 1 MiB phase ring (68 ms
  at 15.36 MB/s), producing `ring_ms_max` ≈ 68 ms.
- **HOST fix implemented:** `sdr/g2_analog_start.sh` and
  `sdr/g2_live_suite.py` stop the `console_hb` service and any running
  `console_hb.sh` process on Pigeon before starting the sender (using the
bracket-trick pattern `[c]onsole_hb.sh` so the remote shell command itself is
not killed).  Live A/B confirmation is recorded below.  This is
  volatile runtime state only; no firmware, partition, `/system` or `/vendor`
  write is made.  Launcher tests pass.

## Sources and identifiers

| Item | Value |
|---|---|
| Validated stock CP RTOS | `/tmp/opencode/live_39158_vendor/cp_wm169.img` → `RTOS` plaintext SHA-256 `e2d7f538d639a2a667f490616d52036946791af5c778d174137a93109864223c` (3,633,668 B) |
| Volatile patched CP image | `/tmp/opencode/pigeon_final_imgs/cp_analog_plain.img` SHA-256 `f00d02db0fa51455662a44c3a4e50a5b96ade3a083e68fdd3d5a2bc619e6cab7` |
| Live 39158 `normal.img` `LRFS`/`LDTB` | `LRFS` plaintext SHA-256 `94c8f2c9…` (gzip cpio), `LDTB` `5e9a6395…`; DTB has one `cpu@0`, no second CPU node |
| `console_hb.sh` | SHA-256 `c8843e04489455daaccfab135a113bbb7e8017ba48df5a013414f82c9bef7db5`; `init.rc` line 204 `start console_hb`, service at line 281 |
| Hook binary | `sdr/pigeon_rta7_hook.bin` 3,426 B, limit 0x1000 enforced by `pigeon_patch_analog.py`; unchanged by this work |

## CP DMI task and ACK path (STATIC)

The RTOS task table is at `0x10260090`, stride `0x1c`:
`{id, name_ptr, stack, fn, priority_word, 0, 0}`.  The priority byte is bits
`[23:16]` of the priority word (flags in the low bits).  `Idle` has priority
255 and `djios_sysd` priority 1, so a smaller number is more urgent.

| Task | Table VA | Id | fn | Stock prio | Patched |
|---|---|---:|---|---:|---:|
| `DMI_10_RX` | `0x102602c0` | `0x86` | `0x10078400` | 24 | 24 |
| `DMI_10_TX` | `0x102602dc` | `0x87` | `0x10078674` | 24 (`0x00180004`) | 30 (`0x001e0004` at `0x102602ec`) |
| `HLC` | `0x10260250` | `0x6f` | `0x101949a0` | 27 | 27 |
| `DMI_10_RX` helper | — | — | reads ICC ch 26 via `0x10122470` | — | — |

### Frame ingress and reply

1. **`DMI_10_RX` (0x10078400)** initializes ICC channel 26 and reads hdvt
   frames (`CE FA ED FE` + u16 at byte 4 + byte 6 id + payload) with
   `0x10122470`.  It allocates `len + 72` bytes from the shared pool
   (`0x10254e94(1, len+72, 0x2002)`), stores `len` at `msg+28`, the header
   fields at `msg+32`/`msg+36` and the payload at `msg+72`.  If the byte at
   `0x10401d68` returned by `0x100747fc` is 0, it sends the message to task
   id `0x6f` (HLC) with `0x1018ccf0(&msg, 0x6f)`; if 1 it frees it.
2. **HLC (0x101949a0)** dequeues the message with `0x1018cf2c`; message type
   `0x2005` (from `DMI_10_RX`) reaches `0x101a0978` (set/id dispatcher).
   The wake frame has header byte 5 = `0x40` (bits 6..7 = 1), payload byte
   `0x2e`.  The `0x2e` case is the log-only `SET_ANALOG_MODE` stub; after
   dispatch, because the set field is 1, HLC calls
   `0x1019ad64(0x2e, 0)`.
3. **HLC reply builder `0x1019ad64`** allocates a 2-byte payload message
   (`0x10196628`), fills `[0x2e, 0]`, and `0x101966d0` stores `msg[+36]=1`
   and sends it to task id `0x87` (`DMI_10_TX`) via `0x10210fbc` →
   `0x1018ccf0`.
4. **`DMI_10_TX` (0x10078674)** dequeues the reply with `0x1018cf2c`, calls
   the hook at `0x100786ac` (patched `bl 0x10230c00`), then tail-calls the
   original `0x100747fc` (`ldrb` at `0x10401d68`), and if non-zero builds the
   6-byte `0xfeedface` header plus payload and writes them to ICC channel 27
   (`0x10122314`, free-space check `0x1012229c`).  For this reply the header
   is `CE FA ED FE 02 40 2E` followed by status `00`: the observed ACK.
   The message is freed with `0x10253b30`.

### Queueing, credits and run-ahead

- **STATIC:** message send `0x10255460` and receive `0x10254a98` /
  `0x1018cf2c` use per-task queues reached through the global receiver table
  at `0x10a79af4` (indexed by task id) with linked-list nodes allocated from
  pool `0x10254e94`.  There is no depth limit; only pool memory bounds a
  sender that outpaces a task.  This matches the earlier live `p_out_sig`
  assertion when a priority-24 hook starved channel tasks, and why lowering
  `DMI_10_TX` to priority 30 fixed the crash.
- **STATIC:** the ACK is written only after the hook returns, so one ACK is
  one completed budgeted hook call (8 halves = 12 ms at 15.36 MSPS).  With
  `credits=4` the AP can have at most 4 own wake frames in flight, so at
  most 4 wake-ACK hook calls can be queued/running ahead (~32 halves, 48 ms)
  after the AP stops feeding credits.
- **STATIC:** the hook runs on **every** message dequeued by `DMI_10_TX`,
  before `0x100747fc` filtering and without checking the message payload or
  sender.  Other CP subsystems also send to task `0x87`: many
  `0x10210fbc(..., 0x87)` calls exist in the image (for example around
  `0x101d1788`, `0x101d1ca8`, `0x101d28fc`, `0x101d2ad0`, `0x101d3334`,
  `0x101d3894`, `0x101e308c`), and the recorded sender diagnostic logs
  contain non-`0x2e` 8-byte frames (`b8lo=0xfeedface`, `b8hi=0x00b1c002`,
  `0x0086c002`, `0x0071b2c002`) plus larger frames alongside the 137 wake
  ACKs per 2.5 s window.  `mb[0]` hook ticks increase ~210 per 2.5 s window,
  matching wake ACKs plus that stock traffic.  Credits therefore do not
  gate total hook invocations, only the AP-generated ones.
- **STATIC:** the hook's stream loop is still rate-limited by the two RXDFE
  half head words (`s[0]` / `s[HALF_WORDS]`): each copied half needs a fresh
  head change (~1.5 ms).  Extra DMI messages can keep calls back-to-back but
  cannot make the hook outrun real time.  They do allow the hook to keep
  capturing for ~48 ms (own credits) plus stock-message runway after the AP
  sender stops draining.
- **STATIC:** the ring has 128 slots × 46,080 B (192 ms); `mb[8]` is the
  write sequence; the AP sender skips ahead only if `mb[8] - rd > 100`.
  The hook never reads an AP consumer index and has no ring-full check.
  Clean runs had `to=0` (no hook wait timeouts), `gap_ms=0`, `ovr=0` and
  `bk_max` 80–87 (< 100), so neither timeout nor ring wrap/overflow nor a
  CP task stall explains the periodic spike.  A CP stall would stop
  incrementing `mb[8]`; the sender would drain and `bk` would fall, and the
  missing source halves would appear as a gap (the residual 1.5 ms deletions
  in `gap_dev_1p5ms` are consistent with short inter-call/gap losses, not
  with a fill).

## Why the backlog repeats every ~5.07 s (HYPOTHESIS)

Pigeon Linux is **single-core**: the live 39158 `LDTB` has only `cpu@0` in
`/cpus` (STATIC).  Stock `init.rc` runs `start console_hb` unconditionally
on boot, and `console_hb.sh` is an infinite loop:

```sh
while [ true ]; do
    sleep 5
    date=$(busybox date); echo ${date} > /dev/console
    # five cat reads of .../f0a71000.omc/temp0..4
    # sort -r | xargs | busybox awk; sort | xargs | busybox awk; expr
    echo "temp" "max:" ${max} "min:" ${min} "diff:" ${diff} > /dev/console
done
```

`sh`/`date`/`cat`/`sort`/`xargs`/`expr` are toybox/busybox applets; each
iteration performs ~13 fork/exec operations and two console writes.  On the
single core this preempts `pigeon_iq_tx` (and its USB writer) long enough to
stop draining the RTA7 ring while the CP hook keeps writing at the fixed
1.5 ms half cadence.  The ring fills to ~70–84 halves (~105–126 ms); when
the sender resumes, it drains the burst into USB, the E3T converter writes
it faster than the demodulator consumes, and the 1 MiB phase ring reaches
its capacity (1 MiB / 15.36 MB/s = 68.27 ms), which is `ring_ms_max ≈ 68`.

Recorded evidence agreeing with this (quoted, not re-measured here):

- In the diagnostic sender log `/tmp/opencode/g2-live-20261231/diag/hlc60_sender.log`,
  the high-`bk` windows (`bk` 69–76) recur at **5.0528–5.0820 s** intervals
  (median 5.0757 s over 11 intervals; one 7.576 s missed window).  A 5 s
  `sleep` plus ~75 ms script runtime has this period.  The 2.5 s telemetry
  window aliases the event into alternating high/low windows.
- High-`bk` windows show max inter-half gaps of 20–27 ms versus 12–14 ms in
  low windows, and max hook-wait deltas of 11–16 k versus 7–8 k iteration
  counts; `usb_wait_ms` is ~0 in the clean run, `ovr=0`, `gap_ms=0`,
  `to=0`.  This is AP-side scheduling/descheduling rather than USB wait or
  CP wake timeout.
- `credits=4`, `credits=32`, and `credits=8` logs all show the same
  alternating high/low pattern, so the periodic fill is not caused by the
  wake-credit target.  `credits=1` drastically starved throughput (43
  fields/s), so credits must not be reduced to 1.
- Other Pigeon init scripts with loops are not 5 s workloads (`tombstone_agent.sh`
  is 60 s; `start_dji_system.sh` sleeps 5 s once at boot; `setup_usb.sh`
  loops only during USB setup).  `console_hb` is the only always-running
  5 s script.

## Change made (HOST)

`console_hb` is a log-only heartbeat; stopping it changes no radio, USB or
display state and writes no persistent files.  At analog session start both
launchers now run on Pigeon:

```sh
setprop ctl.stop console_hb 2>/dev/null || true
busybox pkill -f console_hb.sh 2>/dev/null || true
```

- `sdr/g2_analog_start.sh`: new `PIGEON_QUIET` prefix prepended to the Pigeon
  sender launch command (before `PHASE_STOP_HDVT`).  This applies to phase
  and raw sessions and is a runtime-only change.
- `sdr/g2_live_suite.py`: `Bench.start_sender` includes the same stop before
  launching `/tmp/pigeon_iq_tx`.
- `tools/pigeon/test_g2_launcher.py`: the launcher tests assert both the
  phase-i8 wake-credit sender command and the numeric-chunk sender command
  contain the `console_hb` stop.

**HOST verification executed in this worktree:**

- `bash -n sdr/g2_analog_start.sh` — OK.
- `python3 sdr/g2_live_suite.py --self-test` — OK.
- `python3 -m unittest tools.pigeon.test_g2_launcher -v` — 14/14 OK.
- `python3 -m unittest discover -s tools/pigeon -p 'test_*.py'` — 41 OK.
- `sh sdr/build.sh` — RC 0; hook binary still 3,426 B, all host/QEMU tests
  pass.  No C or hook binary change; `sdr/pigeon_rta7_hook.bin` remains
  3,426 B (`<= 0x1000`) and the patcher's size/zero-fill guards are untouched.
- `python3 .github/scripts/check_docs.py` and
  `python3 .github/scripts/flow_index.py` — OK (172 Markdown files, 50 flows).

## 2027-01-01 live A/B confirmation (LIVE)

After the static analysis above, a fresh volatile `pigeon_wm169` DMI-30
bringup on the G2 (`10.00.81.98`/`39158`, strips-8 + `g2-video0-inplace`)
was run with the launcher/live-suite fix.  The original `pkill -f
console_hb.sh` command matched the remote shell's own command line and killed
it before starting the sender; the committed pattern uses the bracket trick
`busybox pkill -f '[c]onsole_hb.sh'`, which stops the script without matching
itself.  `ps` on Pigeon then showed no `console_hb` process.

- **Sender backlog:** before the fix, clean runs showed `bk` alternating
  ~8 and ~70–84 halves (105–126 ms) every ~5 s and `ring_ms_max` ≈ 68 ms.
  With `console_hb` stopped, a 60 s strict gate (`/tmp/opencode/strip_strict60_consolehb2.json`)
  passed: canvas **59.93 fps**, published **59.951/s**, VIDEO0 strips
  **59.944 fields/s** over 60,974 ms, `anomalies=0`, `disp_frames=0`,
  `corrupt_frames=0`, `strip_missing=0`, `strip_incomplete=0`,
  `strip_repairs=16`, `strip_retries=0`, `gap_len_held=2→2`,
  `gap_stat.unverified=0→0`, `fuse=0→0`, sender `ovr_sum=0`, `to=0`,
  `bk_max=39` (down from 80–87; the last 20 two-second sender windows were
  `bk=7–14` except one 28, with `ovr=0` and `wake_err=0`).
- **Residual ring outliers:** a 20 s follow-up sample after the gate had
  `ring_ms_max` 9–14 ms in 18 of 20 seconds, one 26.9 ms and one 66.1 ms
  outlier; a 30 s sample before the gate had 4/30 seconds >25 ms (max
  61.9 ms) versus 9/30 (max 68.0 ms) in the earlier no-fix sample.  The
  periodic ~5 s 70–84-half alternation is gone; an occasional host ring or
  live-field outlier remains and is not explained by console_hb alone.
  On the live `za530` validation session a 30 s sample had 1/30 seconds
  >25 ms (max 36 ms), and a sender window showed `ovr=101`, `bk=105`,
  `usb_wait_ms=185`, `usb_wr_ms=622` with `to=0`/`wake_err=0` while
  `console_hb` was confirmed absent — i.e. the residual outlier is host/E3T
  USB backpressure long enough for the Pigeon USB writer ring to stall
  ~185 ms and drop a backlog of halves, not a Pigeon CPU pause.  Its host-side
  cause is still open (candidate: an occasional raw-demod/pixel-worker or
  xhci stall); no claim of sub-25 ms all-window latency until it is closed.
- **First consolehb-stopped gate attempt:** failed only on one live
  ambiguous field (`gap_stat.ambiguous` +1, `lines_hist` +3-line field +1,
  monitor `strip_incomplete=1`, mod `fields_incomplete +1`) with no sender
  overrun/timeout and no CPU backlog (`bk_max=33`, `ovr=0`, `to=0`); the
  retry above was clean.  This is a live source/demod ambiguity issue
  independent of the console_hb CPU pause.
- **Verification:** the merged `tools/pigeon` suite (46 tests), `sh
  sdr/build.sh`, launcher shell-python tests and `check_docs.py` pass.  The
  hook binary remains 3,426 B (`<= 0x1000`).

## Recommended follow-up (HYPOTHESIS)

1. **Residual non-console_hb outliers:** if a 66 ms ring outlier recurs,
   sample Pigeon `top` and E3T `raw_demod` scheduling at the event; look for
   another periodic Pigeon task or an E3T worker/pixel stall rather than
   console_hb (the 5.07 s high-`bk` alternation is gone).
2. **Keep sender USB backpressure credit gating:** do not feed new wake
   credits while the sender's USB writer ring is full.  Up to 4 outstanding
   credits can already queue 32 halves (48 ms) of hook calls while the AP is
   blocked; stopping additional credit writes bounds the sender-controlled
   part of the run-ahead.
3. **Optional CP hardening if USB/AP stalls still leave backlog:** add an
   opt-in mailbox field that lets the hook run stream work only for the
   wake-ACK message shape (`msg+28 == 2`, `msg[+72] == 0x2e`, `msg+36 == 1`)
   when the sender enables the gate; this prevents unrelated `DMI_10_TX`
   traffic from extending capture while the AP is paused.  Keep the default
   off so existing diagnostics that rely on any DMI message waking the hook
   keep working.  A consumer read-seq mailbox (AP publishes `rd`, hook caps
   `seq - rd`) is a second option, but dropping halves under backpressure
   would create real gap deletions; do not enable it without live testing.
4. **Queue-latency budget:** the normal baseline backlog of 8 halves
   (~12 ms) is the hook budget (8 halves per DMI call) plus sender idle
   batching (`idlenap`).  Reducing `budget`/`credits` can lower that floor,
   but `credits=1` already starved the stream; only test a budget 4/6 A/B
   with proportional credits and the full strict gate.

## Limits

- The live A/B above confirms the `console_hb` fix on this unit; the static
  causal model in the first half of this document was produced without live
  hardware access in its own worktree.
- Ghidra/disassembly gives firmware semantics, not measured CPU time on this
  unit; the ~75 ms/work estimate is derived from the recorded 5.0757 s
  period minus the 5 s sleep.
- Optical glass-to-glass latency remains unmeasured; this work addresses the
  periodic RTA7/host-phase backlog, not the panel/optical budget.
