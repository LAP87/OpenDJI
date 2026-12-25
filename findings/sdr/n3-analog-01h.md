# N3-01H · synthetic DMA-boundary fields and analog delivery groundwork

[Receiver research](README.md) · [N3 bench](n3-bench.md) · [Analog cadence](n3-analog-cadence.md) · [POC backlog](poc-backlog.md)

| Field | Value |
|---|---|
| Date | 2026-12-25 |
| Repository | `OpenDJI-n3-1300-reground` @ `859692b`, worktree branch `research/n3-analog-01h` |
| Method | Host C testbench (GCC 16.2.1) and offline AArch64 QEMU scalar/parallel daemon; synthetic signed FM-S8 phase. No device, adb, USB, RF, optical hardware, live VTX or hardware writes. |
| Evidence | **REPLAY** synthetic 60-field NTSC fixture; **STATIC** decoder/daemon/trace interfaces; **HYPOTHESIS** live instrumentation and hardware rigs below |
| Limits | Synthetic phase bytes only. QEMU checks functional parity, not N3 processing speed. No live RF, per-field delivery, panel or optical result is claimed. |

## N3-01H result: the three missing fields are explained

The N3-01F/G observation was 59 published NTSC fields for continuous synthetic
input and 56 when the same bytes were marked discontinuous at every
1,572,864-sample (`0x180000`) command boundary, with zero field-ID errors.
The three missing fields are **boundary-truncated tails rejected by the
existing qualification rule**, not lost field IDs and not a phase or row-count
corruption. The unknown-gap control remains at **56**; no phase is carried
without source-continuity evidence.

The fixture (`--ap8-fixture`) is SHA-256
`0cc7f3412b2e1cf2f2443afd504f968d695d05fd584101c40353ce14e0494cd5`,
15,375,360 samples = 60 NTSC field periods (`60 x 256,256`), 60 V-syncs.
Host and QEMU scalar/parallel results agree:

| Input handling | V-syncs | Qualified/published | Rejected short | Rejected empty | Unknown gaps | Staged dropped | QEMU canvas hash |
|---|---:|---:|---:|---:|---:|---:|---:|
| 16 KiB slices, contiguous sequence | 60 | 59 | 0 | 1 | 0 | 0 | `3181742927056550983` |
| Buffered, contiguous sequence | 60 | 59 | 0 | 1 | 0 | 0 | `3181742927056550983` |
| 16 KiB slices, unknown gap at every 1,572,864 samples | 60 | 56 | 3 | 1 | 9 | 0 | `677258092622396724` |

**Exact mechanism (STATIC):**

1. Each AP8 command declares a restart with no missing-sample count
   (`begin_ap8_window()` increments the sequence and `fm_cvbs_set_gap()` is
   not called). The next push enters `fm_cvbs_gap()` with `missing == 0`,
   which calls `fm_cvbs_reset_line()`: coverage is discarded, the row is
   unplaced, `cur_line` resets to 0 and the H-sync flywheel re-locks. No
   phase is carried.
2. Lines from the restart to the next V-sync are staged and placed backwards
   from that V-sync. At V-sync the existing rule
   `cur_line > 100 && rows_last_field > 0` decides publication. It is
   unchanged; the new counters only name its outcome through
   `odji_field_qualify()` (`ok`, `short`, `empty`).
3. The 9 command boundaries each cut one field. Six cuts had more than 100
   lines and were already published with held rows; three cuts had at most
   100 lines (but at least one row), so those three fields were rejected as
   `short`. Together with the initial empty V-sync they account for all
   60 V-syncs: `56 ok + 3 short + 1 empty = 60`.

The nine boundary-truncated fields on the 60-field fixture (all parity 1;
each row partition `rows + interpolated + held + blank = 240`):

| Boundary byte | Next V-sync | Boundary lines | Lines | Rows | Interp | Held | Blank | Staged | Placed | Result |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 1,572,864 | 8 | 37 | 226 | 223 | 0 | 17 | 0 | 226 | 223 | ok (published, incomplete) |
| 3,145,728 | 14 | 73 | 190 | 187 | 0 | 53 | 0 | 190 | 187 | ok (published, incomplete) |
| 4,718,592 | 20 | 109 | 154 | 151 | 0 | 89 | 0 | 154 | 151 | ok (published, incomplete) |
| 6,291,456 | 26 | 145 | 118 | 115 | 0 | 125 | 0 | 118 | 115 | ok (published, incomplete) |
| 7,864,320 | 32 | 181 | 82 | 78 | 0 | 161 | 1 | 82 | 79 | **short (missing field)** |
| 9,437,184 | 38 | 218 | 45 | 42 | 0 | 198 | 0 | 45 | 42 | **short (missing field)** |
| 11,010,048 | 44 | 254 | 9 | 6 | 0 | 234 | 0 | 9 | 6 | **short (missing field)** |
| 12,582,912 | 51 | 27 | 236 | 232 | 0 | 7 | 1 | 236 | 233 | ok (published, incomplete) |
| 14,155,776 | 57 | 64 | 199 | 196 | 0 | 44 | 0 | 199 | 196 | ok (published, incomplete) |

The three rejected fields are V-syncs 32, 38 and 44:

- V-sync 32 at sample 7,944,147: 82 lines, 78 rows, 0 interpolated,
  161 held, 1 blank; 82 staged lines, 79 mapped into active rows.
- V-sync 38 at sample 9,481,683: 45 lines, 42 rows, 198 held; 45 staged,
  42 mapped.
- V-sync 44 at sample 11,019,219: 9 lines, 6 rows, 234 held; 9 staged,
  6 mapped.

None of these has interpolated rows (the top-hole repair limit is 40 rows).
The six accepted boundary fields are not full pictures either: they carry
held rows from the previous field. This distinction matters for the
per-field delivery and panel acceptance items below: a decoder field ID or
canvas publish is not proof that every row came from fresh source samples.

### Host/QEMU verification added

- `sdr/test_fm_cvbs.c --n3-windows` (**REPLAY**, host): continuous vs
  unknown-gap fixture comparison; exact assertions on the three rejected row
  partitions above; boundary-position and gap-count variants; and 24
  known-gap/unknown-gap cases varying cut line (20, 160, 230) and gap size
  (976, 16,384, 61,440, 180,000 samples). In the sweep every case recovered
  to at least 30 dB (measured 99.00-100.42 dB against the uninterrupted
  decode), with color and H-sync locked; known gaps carried phase
  (`gaps_known=1`, `gap_lines=21..247`) while unknown gaps never did
  (`gaps_unknown=1`, `gap_lines=0`).
- Boundary variants on 24 fields:

  | Command bytes | Boundaries | Fields | Short | Empty | Unknown gaps | Staged dropped |
  |---:|---:|---:|---:|---:|---:|---:|
  | 1,572,864 | 3 | 23 | 0 | 1 | 3 | 0 |
  | 1,310,720 | 4 | 23 | 0 | 1 | 4 | 0 |
  | 1,114,112 | 5 | 21 | 2 | 1 | 5 | 0 |
  | 131,072 | 46 | 6 | 16 | 2 | 46 | 2,948 |

  The 131,072-sample shorter-than-field windows exercise staged-line drops
  before a V-sync can place them.
- `sdr/test_n3_ap8.sh` (QEMU **REPLAY**): existing scalar/parallel
  continuous and windowed publication checks plus the new trace mode
  (`--trace-ap8-windows`) on the fixture. Scalar and parallel trace lines
  are identical; each has 10 `BOUNDARY` lines, 60 `FIELD` lines
  (56 `ok`, 3 `short`, 1 `empty`), 0 ID errors, and the summary counters
  `fields_short=3 fields_empty=1 gaps_unknown=9 gaps_known=0 gaps_reset=0
  stage_dropped=0` (continuous: `fields_short=0 fields_empty=1
  gaps_unknown=0 ...`). Noisy and PAL checks remain green (`9` fields).
- Existing `--n3-sync` recovery is unchanged: 40/40 known and unknown gaps
  recover by the sixth V-edge, worst PSNR 65.41 dB NTSC / 68.00 dB PAL.

**Reproduce without hardware:**

```sh
cd sdr
gcc -O3 -Wall -Wextra -DODJI_FM_CVBS_TEST fm_cvbs_demod.c rx_diversity.c test_fm_cvbs.c -lm -o /tmp/n3-cvbs
/tmp/n3-cvbs --n3-windows
gcc -O2 -Wall -Wextra test_field_trace.c -o /tmp/test-field-trace && /tmp/test-field-trace
bash test_n3_ap8.sh

gcc -O3 -DODJI_FM_CVBS_TEST fm_cvbs_demod.c rx_diversity.c test_fm_cvbs.c -lm -o /tmp/gen
/tmp/gen --ap8-fixture > /tmp/ntsc.s8
qemu-aarch64 ./s2_sdr_daemon --verify-ap8-windows < /tmp/ntsc.s8
qemu-aarch64 ./s2_sdr_daemon --trace-ap8-windows < /tmp/ntsc.s8
```

## Diagnostics and shared trace contract

The decoder rule and placement behavior are unchanged. The additions are
observability plus a host-tested record contract:

- [`sdr/fm_cvbs_demod.c`](../../sdr/fm_cvbs_demod.c) /
  [`fm_cvbs_demod.h`](../../sdr/fm_cvbs_demod.h): counters
  `fields_qualified`, `fields_rejected_short`, `fields_rejected_empty`,
  `gaps_unknown`, `gaps_known`, `gaps_known_reset`, `staged_dropped_lines`;
  last-field snapshots `last_field_reason`, `last_field_lines`,
  `last_field_parity`, `last_field_staged`, `last_field_staged_placed`.
  `last_field_staged`/`placed` distinguish offered staged lines from lines
  that landed in active rows.
- [`sdr/field_trace.h`](../../sdr/field_trace.h): shared qualification enum
  and `odji_field_trace_t` per-field record for the remaining live delivery
  work: field/source IDs, epoch, V-sync sequence/sample/time, decode-complete
  and publish timestamps, height, lines, actual/interpolated/held/blank rows,
  staged/placed counts, parity, color, qualification reason and drop reason,
  plus a freestanding 20-column CSV formatter. [`sdr/test_field_trace.c`](../../sdr/test_field_trace.c)
  checks the qualification boundaries (100/101 lines), row-partition
  validation, NTSC/PAL fixtures, the N3-01H rejected record, CSV header/line
  shape and bounded truncation.
- [`sdr/s2_sdr_daemon.c`](../../sdr/s2_sdr_daemon.c): `analog.status` reports
  the same decoder counters/snapshots; `bench-ap8` reports the summary
  counters; `--trace-ap8-windows` prints `BOUNDARY` and per-V-sync `FIELD`
  lines with qualification reason and row/staging counts. `--help` lists the
  new offline mode. The menu does not read the new diagnostic status keys;
  `docs/flow-index.json` records them as write-only fields.
- [`sdr/test_n3_ap8.sh`](../../sdr/test_n3_ap8.sh), [`sdr/build.sh`](../../sdr/build.sh)
  and [`.github/workflows/test.yml`](../../.github/workflows/test.yml) run
  `--n3-windows` and `test_field_trace`; the QEMU script asserts the exact
  fixture trace.

## What is now static/host complete for analog

- **N3-01H (REPLAY/STATIC):** the 59-vs-56 discrepancy is explained field by
  field and reproducible; the unknown-gap control stays at 56 and never
  carries phase. Known-gap phase carry and the 40-case recovery suite remain
  green.
- **Per-field qualification/row accounting (HOST):** ok/short/empty
  classification, row partition and staged-line drop counters are tested,
  including exact rejected field counts and boundary variants.
- **Per-field trace contract (HOST):** shared record/CSV structure and
  fixtures are tested; this is the host-testable basis for the live
  field-deadline trace, but live timestamping and source-counter wiring are
  still hardware work.
- **Existing offline DVR/decoder surfaces (HOST):** DVR helpers/e2e,
  synthetic decode/fixture dumps, AP8 scalar/parallel equivalence and the
  QEMU publication checks remain green.

Not complete without hardware: live per-field delivery/deadlines, unique
presented fields on the panel, simultaneous four-lane operation, 1403/SPI
correlation, pack telemetry, codec ABI/BackgroundRecord and glass-to-glass
latency. No live or panel result is implied by the host tests.

## Hardware and rig requirements for the remaining items

All rows are **HYPOTHESIS** bench plans until executed; they require owned
hardware and explicit approval. Do not write RF, panel, charger/battery,
codec or storage state speculatively. Restore stock and verify `2ca3:1020`
after any volatile session.

| Item | Required hardware/rig and exact steps | Existing evidence/limits |
|---|---|---|
| **Field-deadline drops / per-field delivery with analog VTX** | Exclusive N3 `1000`/`1300` session; beep-mute first (e.g. [`buzzer-mute`](../../mods/mods/buzzer-mute/README.md) or zero-beep launcher); volatile strict bring-up with [`s2_ap_bringup.py`](../../sdr/s2_ap_bringup.py) (no speculative radio writes); moving-counter 5.8 GHz analog VTX + camera source (e.g. F4 5800/5806) and host adb; `ODJI_PROFILE=1` daemon, compare `host16` widened/unwidened, `host8`, `ap8`; record source counter, `sdr-view.log`, `analog.status` and (after wiring the new record into the live loop) per-field trace with one monotonic clock, temperature and CPUfreq. 5-10 min moving-source run per condition; one unique published field per source field, zero unexplained misses in a clean run; report p50/p95/p99 lag, longest gap, recovery and throttling. Revert pool widen before stop/restore. | Existing **LIVE** loops are transport/rate only; **REPLAY** paced trace had 212/1,799 missed deadlines and 107.60 ms worst lag. No N3 live per-field VTX trace yet. |
| **Moving-video panel acceptance** | Moving-counter VTX + optical counter/high-speed camera or photodiode at the panel with a common clock (or a validated scanout-ID trace); stock/N3 optical rig and approval; run `sdr-view` cadence log (`seen/duplicates/skipped/repush/failed/max_age`) alongside optical source/panel capture; passive [`n3_vsync_probe`](../../tools/kernel/n3_vsync_probe.c) if kernel carrier cleanup is approved. 30 min/condition after warm-up; count unique presented fields, source gaps, repeats, unexplained misses, longest freeze, p50/p95/p99 latency, temperature/throttling; zero unexplained misses in clean run. No active panel/plane writes without rollback; no `test_disp pushframe` without plane-occupancy check (and it writes `/data/lastframe*.bin`). | **LIVE**: 60.0001 Hz VSync, 17 µs stdev and ~15.51 ms VSYNC->CFG on N3 0900; **EXTERNAL** renderer fps is not unique-field proof; decoder ID alone does not prove presentation ([cadence](n3-analog-cadence.md), [display/VSync](../mods-and-ui/n3-display-vsync-input-dvr.md)). |
| **N3-02 simultaneous independent 4 lanes** | Four-lane test needs simultaneous per-lane counters/timestamps, verified IQ8x4 layout, fixed source and selective shielding/attenuation of each physical antenna; compare best single, pair `0x0c` and all four on identical samples; record rate/layout/counters/gaps and check independent response, coherence, delay and noise. Reconcile the external four-chain report first; no radio-side change without approval/volatile restore. | **EXTERNAL** N3 0900 four RXDFE counters; local archived windows and live surveys show only pair `0x0c` with lanes 0/1 zero; offline pair/quad comparisons are synthetic only ([n3-bench](n3-bench.md)). |
| **`1403` GFSK SPI vs ~507 ms L1C2 cycle** | Same-run passive [`n3_usb_spi_trace`](../../tools/kernel/n3_usb_spi_trace.c) (read-only GPL kprobe loaded briefly as `dji_services` on approved carrier/SD-OS, cleanup verified) plus daemon `gate-scan` and `slot-watch` (AP-bus L1C DTCM `0x7124c3a0`/`0x7120006c`/`0x712070a0`). External 2.4 GHz analyzer/spectrum capture with goggles power-off control; if a blink test is approved, toggle GPIO99 only with the analyzer watching (never GPIO96, which drops `2ca3:1020` and needs bring-up). No 1403 writes/DTM unless separately approved. Null result is acceptable; N3 `1300` `gate-scan` median already 518 ms. | **LIVE** passive N3 trace saw nRF52810 SPI-slave ~200 Hz, not 1403; no SPI/507 ms correlation claimed yet. **EXTERNAL** 2460/2472 MHz emission attribution unproven ([radio control](radio-control-and-telemetry.md#5-gfsk-module-1403-zv300_gfsk-v48000747), [receive cycle](analog-receive-cycle.md)). |
| **Battery-pack telemetry + cross-state thermal/voltage** | Read-only probe of `dji_charger` via DUML/IPC (use [`duml-probe`](../../mods/mods/duml-probe/README.md)/[`duss-probe`](../../mods/mods/duss-probe/README.md) or approved `sys_perf` shell; no battery/charger writes), plus `/sys/bus/platform/drivers/omc-v1/f8046000.omc/{start,temp0..4,voltage0..11}`, `/sys/kernel/debug/ddr_temp_monitor/` and CPUfreq `scaling_cur_freq`. Sample idle, analog and digital matched states for >=10 min each with raw units/timestamps; identify pack source/units/age/missing-data behavior; preserve `temp_valid=0`/`unknown`; map `voltage0..11` rails. | **LIVE** SoC `omc-v1` temp wired (60-61 C analog), DDR MR4 separate; `dji_charger` holds no I2C/sysfs battery fds; no pack telemetry cross-state dataset; `sys_perf` shell may need approval ([radio control](radio-control-and-telemetry.md#temperature-and-battery-provenance), [coverage roadmap](../firmware/n3-coverage-roadmap.md)). |
| **DVR raw codec ABI, BackgroundRecord, analog DVR** | Approved bench `/tmp` tmpfs: preloaded ioctl logger on `e3t_h264_testenc` to verify the inferred `0x24`/`0x108` struct offsets and ION `GET_PA`; `BackgroundRecord` live landing on stock vs SD-OS with block-sector deltas (stock always writes eMMC `p24`; prefer SD-OS, explicit eMMC-wear approval); `RecordStreamSink` side effects; integrated analog DVR from demod tap to microSD with counters/gaps/repeats/DAR and host ffmpeg/frame-counter check; 10-min soak sustained storage/no throttle. | **LIVE** NormalRecord synthetic VIDEO0 to microSD; `e3t_h264_testenc` PAL/NTSC hardware encode 10/10; **STATIC** ABI map/BackgroundRecord EMMC path; **HOST** DVR helpers/e2e; no daemon DVR integration ([DVR design](analog-dvr-design.md), [media storage](../firmware/n3-dvr-media-storage.md)). |
| **Display/link latency with external source** | Optical/high-speed camera or photodiode at source and panel with common clock; compare `sdr-view` overlay path and `pc-display` OMX tunnel (TCP 5572 over RNDIS); passive `n3_vsync_probe` baseline if approved; report p50/p95/p99 and jitter for both paths. Needs optical source and approval; no active panel timing/plane writes without rollback; no `test_disp pushframe` without plane-occupancy check. | **LIVE** panel VSync/offset, `sdr-view` 2x blit and `pc-display` digital 1080p60 OMX tunnel; no N3 analog glass-to-glass latency ([display path](../digital-video/display-path.md), [display/VSync](../mods-and-ui/n3-display-vsync-input-dvr.md)). |
