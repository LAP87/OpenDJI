# O4 Gyro Telemetry ("GyroGate") and the `djmd` Track

What changed in O4 air-unit gyro hardware, how the false rotation appears in the embedded
attitude track, and how the public repair tools work. This is metadata forensics, not radio:
it matters to us because the same `djmd` track is what a Gyroflow-style pipeline consumes,
and because it shows a concrete firmware-initialisation defect on the air side.

Sources: `vadimbryl/o4fix`, `parhipov/DJIFix`, `steamvogue/djgyrofix`,
`shoeys-for-newey/o4-gyro-surgeon`, `sigsegv0x0b/gyrodoctor`, `jiri-fpv-zone/RockSteadyFix`.
⚠️ third-party, bench + flight measurements.

---

## 1. Hardware change

| Units | Gyro | Behaviour |
|---|---|---|
| O4 Air Unit Pro, 2025 production | MP66 (MPU-66xx family) | stable hard-mounted |
| O4 Air Unit Pro, from ~Feb 2026 | **ICM-40609-D** (marked `I469D`) | jerks and slow sway |
| O4 Air Unit / O4 Lite, since launch | ICM-40609-D | known to need soft mounts |

The fault follows the chip: swapping a 2025 camera onto the same airframe removes it, and
re-soldering an MP66 onto a 2026 board removes it. Betaflight blackbox gyro from the same
flight stabilises the same video cleanly.

## 2. The register

`INTF_CONFIG1` (`0x4D`):

| | ICM-40609-D | ICM-42688-P |
|---|---|---|
| Reset value | `0x91` (bits 7:6 = `10`) | `0x91` |
| Datasheet rule | bits 7:6 "must be set to `01` for normal device operation" | reserved/undocumented |
| ArduPilot / Betaflight | no write | writes `(v & 0x3F) \| 0x40`, disabling AFSR |

Proposed fix on the 40609: `INTF_CONFIG1 = (INTF_CONFIG1 & 0x3F) | 0x40`, turning `0x91`
into `0x51`.

Caveats from the source itself:

- DJI firmware is encrypted; what DJI actually writes could not be inspected.
- TDK does not say `EN_TEST_MODE` *is* AFSR. The identification is inferred from the
  identical register, bits and reset value on the 42688-P.

## 3. Bench reproduction

Static camera, propellers removed, motors spun from the Betaflight Motors tab:

| Measurement | Value |
|---|---|
| Attitude the camera recorded | 14.1° max, of which 11.84° is one false step |
| False step | 0.22 s (19.88–20.10 s), impulses up to 450 °/s on one axis |
| Real camera motion (from video) | 0.084° max |
| Fastest motor at the event | ~580–610 Hz |
| Recovery | exponential, τ = 12.1–12.8 s |

A second run at ~510 Hz showed no event. Rotating the same camera by hand at up to 700 °/s
without vibration stayed within 0.35°/frame of the blackbox. **The trigger is vibration, not
rotation, and it does not depend on the mount.**

## 4. Flight signature

From a 135 s public O4 Pro clip with an 8 kHz Betaflight blackbox:

| Property | Measurement |
|---|---|
| Shape | short bursts on exactly one gyro axis (axis purity 0.99) |
| Sizes | clusters at 0.65°, 1.3°, 2.0° |
| Per video frame | p99 1.75°, max 4.93° |
| Above 10 Hz | camera 5–14 °/s, FC 0.3–1.7 °/s, coherence 0.01–0.04 |

Load dependence:

| Peak load (0.5 s) | False impulses/s |
|---|---|
| < 2 g | 0.02 |
| 2–3 g | 0.9 |
| 3–4 g | 3.6 |
| 4–5 g | 11.8 |

Ruled out by the source: accelerometer tilt correction (impulse axes are random-like, not
horizontal-only), motor-tone aliasing (no `k·f_motor ± n·f_s` relation for 250–1100 Hz), and
mounting.

## 5. The `djmd` track

The camera does **not** store raw gyro. It stores a fused attitude:

| Property | Value |
|---|---|
| Sample entry | `djmd` |
| Rate | 1000 unique quaternions/s |
| Storage | each value written twice |
| Format | unit quaternions `[w, x, y, z]` |
| Bandwidth | −3 dB ≈ 143 Hz, −53 dB ≈ 185 Hz |
| Available | only with RockSteady **and** HorizonSteady off |
| Agreement with Gyroflow CLI | ~1e-3° |

Two consequences:

1. A one-frame spike cannot be removed by smoothing without smearing it onto neighbours,
   because the artifact is already a fused attitude, not a rate.
2. Footage shot with RockSteady on has only per-frame attitude — no 1 kHz track — so
   metadata repair tools have nothing to work on.

Lens constant used by the reference tool: focal length `1457.07 px` at `3840 px` width.

## 6. Repair approaches

| Tool | Method | Writes |
|---|---|---|
| `o4fix` | detect one-axis bursts, replace each with a straight line between clean rates, then rebuild quaternions | in-place copy of the MP4 |
| `DJIFix` | measure real rotation from the video (OpenCV, DJI lens model), repair telemetry against it | separate motion-data MP4 |
| `djgyrofix` | bounded, motion-preserving smoothing; `scan` / `fix --apply` / `revert` (byte-exact) | in-place, reversible |
| `o4-gyro-surgeon` | SLERP-bridge only user-specified pure-artifact windows, then smooth the rest; `twitchmap.py` verifies | byte-patched copy |
| `gyrodoctor` | Rust detect/attenuate/repair pipeline, lossless chunk merge, Android app | in-place telemetry writeback |
| `RockSteadyFix` | dense optical flow + rolling-shutter row split, for footage already shot with RockSteady on | re-render |

Measured outcomes, as reported:

| Clip | Before | After |
|---|---|---|
| Bench, false step | 11.8° | ≤ 0.3° |
| Flight vs blackbox, p99 / max | 1.75° / 4.93° | 0.45° / 1.81° |
| Second airframe, p99 / max | 0.30° / 4.11° | 0.19° / 0.69° |
| RockSteady-on clip, jumps > 4 px | 169 frames | 16 frames |

All sources agree it is a **workaround**: sustained false rates and some slow wobble remain,
and nothing recovers motion the gyro never measured.

## 7. What this is worth to OpenDJI

- It is a documented, reproducible **air-side firmware defect** with a specific register
  hypothesis — useful if we ever get a shell on `za5305` and can read the sensor init path.
- It fixes the layout of the `djmd` track (1 kHz, duplicated, `[w,x,y,z]`), which is the
  format any telemetry tooling must parse.
- It is a caution for any future "decode the air unit's own telemetry" work: the fused
  attitude is not raw IMU, and the fused output can be wrong on its own.

## 8. Open questions

- Does DJI write `0x4D` on the 40609 at all? Needs a decrypted init path or a bus capture.
- Is the defect present on `za530` (non-Pro) with the same chip since launch, and if so why
  is it reported mostly on Pro?
- Can the `djmd` track be read over USB/DUML from a rooted unit, or is it only in the file?
