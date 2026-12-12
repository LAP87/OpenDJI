# Sparse RX: sample timing, aligned snapshots and decimation

Offline only, 2026-12-12. Reproduce with `bash sdr/build.sh`. Scratch files
default to a private subdirectory of `sdr/.build`; `ODJI_BUILD_TMP` selects
another parent. No goggles or transmitter required.

## Corrected TEST20

At 15.36 MSPS the test supplies 61,440 complex samples, then omits 875,520
(4 ms on, 57 ms off). 14 windows span a static synthetic PAL chart at 30 dB
input SNR. This is a controlled schedule, not a measured DMA timestamp trace.
`iq + 2 * off` indexes I and Q correctly. Reset skips a sequence number;
the predictive feed declares each known gap after the first push. The old
test advanced by half the intended buffer offset and did not signal breaks.

| Feed | Rows seen / 288 | Fixed-crop luma PSNR |
|---|---:|---:|
| Reset on each break | 38 | 4.77 dB |
| Predict phase, reacquire H-sync | 242 | 13.32 dB |
| Continuous | 288 | 35.69 dB |
| Contiguous 4 ms chunks including remainder | 288 | 35.69 dB |

`image` uses the same unshifted inner crop in all modes, with unseen rows
black. `covered-only` excludes holes and optimizes a global row shift;
the ±1 diagnostic also permits a separate shift for each row. Neither is
full-image quality. The chart is accumulated over time, not a single frame.
Both sparse runs reported zero completed fields. No FPS or motion-quality
gain follows from this result. At exactly 60 ms cadence successive windows
can repeatedly cover the same PAL rows.

The estimator advances by processed plus missing samples, modulo 312.5
PAL or 262.5 NTSC lines, and locates the first complete H edge after restart.
Keep the daemon on the existing reset policy until capture timestamps or a
producer sample counter can distinguish missing samples from USB latency.
Half a PAL line is only 32 µs. Test timestamp jitter, moving sources and NTSC
before using prediction for live video.

See [RX timing replay](rx-timing.md) for the producer/host timing audit,
synthetic jitter and clock-error tests, row ages and proposed bench checks.

## Experimental alignment, command 20

Explicit `s2_usb3_ctl align <file> <bytes_hex> <signed_offset_samples> [ant_hex] [lane]`
only. Requires matching hook and control tool, post-filter bw4 at 15.36 MSPS.
Example for a later bench: `s2_usb3_ctl align shot.iq 0x78000 30720 0x04 0`.
This requests 4 ms starting 2 ms after a broad pulse on lane 0.
The hook freezes a circular snapshot, walks it oldest-first and computes
adjacent-sample FM phase. It slices **after** detection; it does not re-arm
DMA in response to a past edge. A full snapshot has 245,760 pairs (16 ms).
Signal time and processing time are separate: even at 4 MSPS a full scan
would cost ~61 ms before USB. This is a diagnostic, not a streaming path.

Status 0 returns exactly the requested IQ bytes, including a possible split
over ring wrap. Status 1 (no broad pulse), 2 (empty snapshot) and 3 (invalid
request or slice outside snapshot) return no payload. Check exit status before
using the file. The first 250 µs are acquisition time. A broad pulse is a
candidate, not proof of field parity. Compare repeated windows against a
known row marker and count misses, stale frames and elapsed time separately.
Synthetic phase tests aligned three distinct starts per standard to PAL row 8
and NTSC row 11. The paired-IQ test covers wrap, empty signal and both signs
of offset. Live noise, lane layout and the actual sample clock remain untested.

## What the dump configuration establishes

The [existing register analysis](rxdfe-and-iq-streaming.md) identifies
the post-filter and raw taps (`0x00103100` and `0x00123100`, differing in
bit 17). L1C `0x15600..0x156ac` maps the tap onto descriptor bit 4;
`0x47670..0x476c0` is a bandwidth/rate table. Neither establishes an
independent decimation ratio or active-line selector. In particular bit 8
also appears in clock/reset handling. The draft mask `0x00133f01` allowed
bits 9–11 despite its comment and excluded bit 14. No speculative register
sweep is enabled here.

For a later comparison, hold antenna, bandwidth, chart and sample format
fixed. Log actual filled bytes, elapsed acquisition time, wrap and H-edge
spacing, not requested length divided by total USB time. A true 2:1 rate
change should halve samples per line (PAL 983.04 → 491.52) while preserving
the line period. Check aliasing, valid row coverage and PSNR on the same
chart before calling that a throughput win. Short fills alone are not evidence.
