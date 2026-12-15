# ESP32-C5 test VTX (`rfprobe` paint)

A cheap, known signal source for the analog receive path: an ESP32-C5 running
`esp-sdr-zephyr`'s `rfprobe` app paints a test image into whatever receiver is tuned to
the same LO. It is **not** a CVBS transmitter — it emits a wideband, unmodulated-ish
paint pattern, which makes it useful as a positive control for "the receiver sees energy"
and as a negative control for "the receiver sees a video field".

Status: ✅ live run (G3, 5865 MHz) · ⚠️ host script and original page are not in the tree.
This page reconstructs the method from the retained `tools/esp-c5-vtx/__pycache__`
docstring and the live notes in [`../FINDINGS_LOG.md`](../FINDINGS_LOG.md).

---

## 1. Hardware and firmware

| Item | Value |
|---|---|
| Board | Seeed XIAO ESP32-C5 (also runs on other ESP32-C5 boards) |
| App | `esp-sdr-zephyr` `tests/bench/rfprobe` (bench build, not a release app) |
| Flash | app image at `0x2000` |
| Host link | USB-Serial-JTAG, `115200` baud |
| Default LO | `5865 MHz` |

The board must run the bench `rfprobe` app; a release image does not expose the `probe`
shell commands.

## 2. Paint method

`probe tx paint` plays **one image row at a time, bottom row first**. Each set pixel is a
tone, so the receiver must be tuned to the same LO. A waterfall that scrolls downward then
shows the image upright. Stop with `probe tx stop`.

Row encoding is `row_hex`: the MSB is the leftmost pixel, as `probe tx paint row` expects.

## 3. Host script

`tools/esp-c5-vtx/esp_c5_paint.py` drives the board over the serial shell. Only its
compiled docstring survives locally; the recovered interface is:

```text
python3 tools/esp-c5-vtx/esp_c5_paint.py --port /dev/ttyACM0 --freq 5865
python3 tools/esp-c5-vtx/esp_c5_paint.py --port /dev/ttyACM0 --freq 5865 --seconds 20
python3 tools/esp-c5-vtx/esp_c5_paint.py --port /dev/ttyACM0 --freq 5865 \
        --pattern bars --width 128 --height 64
```

| Option | Default | Meaning |
|---|---|---|
| `--port` | `/dev/ttyACM0` | USB-Serial-JTAG port |
| `--baud` | `115200` | shell baud |
| `--freq` | `5865` | LO in MHz |
| `--pattern` | `bars` | `bars` (8 vertical bars, 1-px border, centre line) or `checker` |
| `--width` / `--height` | `128` / `64` | image size |
| `--row-ms` | — | time per row |
| `--amp` | — | paint amplitude |
| `--rate` | — | sample/row rate |
| `--n` | `320` | samples per row |
| `--scale` | — | image scale |
| `--gap` | — | gap between rows |
| `--row-wait` | `0.08` | host wait per row, seconds |

The script sends `probe tx stop` on exit (Ctrl-C included). `pyserial` is required.

## 4. Live observations

| Run | Result |
|---|---|
| G3, `5865 MHz` | test image received on the G3 SDR at `-42 dBm` |
| G3, `R5 5806 MHz` | `-65 dBm` wideband (~20 MHz) signal, **no FM-CVBS field**; the analog daemon stayed in spectrum/waterfall |
| N3/G3 analog runs | whenever the board was powered, `5865` carried a wideband noise source that the PAL flywheel could false-lock onto — treat it as an interferer during CVBS tests |

The signal is wideband and has no sync structure. That is the point: it separates
"receiver sees RF energy" from "receiver demodulates a video field", which the analog
intake tests need to distinguish.

## 5. Rebuild note

The `.py` and this page were lost; `tools/esp-c5-vtx/` now contains only
`__pycache__/esp_c5_paint.cpython-314.pyc`. The recovered docstring gives the full CLI and
the row-order rule, so the script can be rebuilt from it, but **do not treat the surviving
`.pyc` as a runnable tool** — Python 3.14 bytecode is not portable across interpreter
versions and the source of truth is gone.

## 6. Related

- [`analog-intake-chroma-snr.md`](analog-intake-chroma-snr.md) — uses this source as the
  "energy but no CVBS" control.
- [`analog-fm-cvbs-and-ui.md`](analog-fm-cvbs-and-ui.md) — live N3/G3 CVBS runs.
- [`../FINDINGS_LOG.md`](../FINDINGS_LOG.md) — the D32-R2 discriminator run that recorded
  the `-65 dBm` wideband observation.
