# `tools/pigeon/` — Pigeon (`ZV900` Goggles 2) `IM*H` Reader, Repacker & Analog Patcher

Offline parser/decryptor (`pigeon_unpack.py`), container repacker (`pigeon_repack.py`),
and reproducible receive-only analog SDR patcher (`pigeon_patch_analog.py`) for the
Goggles 2 **Pigeon** radio die firmware set (`/vendor/modem_firmware/pigeon/`).
None of these tools talk to a device, write flash, or embed a vendor key.

The full hardware/OS map is in
[`findings/sdr/pigeon-zv900-architecture.md`](../../findings/sdr/pigeon-zv900-architecture.md).

---

## What it reads

| Container | Chunks | What it is |
|---|---|---|
| `normal.img` | `TZOS`, `KERN`, `LRFS`, `LDTB` | Pigeon Linux: TrustZone OS, ARMv7 kernel, gzip/newc cpio rootfs, device tree |
| `cp.img` | `RTOS`, `M0IM`, `X164`, `X450`, `X451`, `SHRI`, `PHYS`, `RFNV` | SDR cores: P1 RTOS, Cortex-M0 image, three DSP images, shared info, PHY config, RF NVRAM |
| `info.img` | `SHRI` | `modem-share_info` |
| `bootarea.img` | `BLLK`, `BLFA` | 0x400 head blob + `IM*H` v2 LK container; auto-detected and decrypted like the other images |

`normal.img`, `cp.img` and `info.img` are `IM*H` v2, `auth_key=PRAK`,
`enc_key=TBIE`. Payloads are AES-128-CTR with a zero nonce and one continuous
counter across all chunks; each chunk is padded to 32 bytes. A per-chunk
counter reset corrupts every chunk after the first.

---

## Key provenance

The public o-gs `dji-firmware-tools` key table contains a `TBIE` key named
**`TBIE-2020-02`** that unwraps the per-image Pigeon `scram_key`. This tool
deliberately does **not** embed the key. Choose one:

```sh
# 1. Reuse the o-gs key table (recommended)
python3 tools/pigeon/pigeon_unpack.py extract normal.img \
  --ogs-path /path/to/dji-firmware-tools --key-name TBIE-2020-02 --out pigeon-out

# 2. Pass the 16-byte key directly (32 hex characters)
python3 tools/pigeon/pigeon_unpack.py extract normal.img \
  --key-hex <32-hex-chars> --out pigeon-out

# 3. Read it from the environment
PIGEON_TBIE_KEY=<32-hex-chars> python3 tools/pigeon/pigeon_unpack.py extract ...
```

The tool verifies the header `plain_cksum` after decryption. It matches all
three Pigeon images on the bench set (`normal.img 0x762f4fb3`,
`cp.img 0x8c8a192a`, `info.img 0x001674b4`).

---

## Commands

```sh
# Chunk map only; no key needed
python3 tools/pigeon/pigeon_unpack.py list normal.img
python3 tools/pigeon/pigeon_unpack.py list cp.img --json

# Decrypt and write each chunk
python3 tools/pigeon/pigeon_unpack.py extract normal.img \
  --ogs-path /path/to/dji-firmware-tools --key-name TBIE-2020-02 --out pigeon-out

# Also extract the LRFS gzip/newc cpio rootfs
python3 tools/pigeon/pigeon_unpack.py extract normal.img \
  --ogs-path /path/to/dji-firmware-tools --key-name TBIE-2020-02 \
  --out pigeon-out --extract-cpio

# The Pigeon LK: 0x400 head + IM*H; auto-detected, no extra flag
python3 tools/pigeon/pigeon_unpack.py list bootarea.img
python3 tools/pigeon/pigeon_unpack.py extract bootarea.img \
  --ogs-path /path/to/dji-firmware-tools --key-name TBIE-2020-02 \
  --out lk-out

# Synthetic round-trip test; no vendor data
python3 tools/pigeon/pigeon_unpack.py selftest

# Repack normal.img with volatile ADB enabled on Pigeon interface 6
python3 tools/pigeon/pigeon_repack.py normal.img -o normal_adb_plain.img \
  --ogs-path /path/to/dji-firmware-tools --patch-adb --plaintext

# Build all 3 volatile plaintext images (normal + cp with RTA7 hook + info)
python3 tools/pigeon/pigeon_patch_analog.py \
  --vendor-dir /path/to/pigeon-backup \
  --ogs-path /path/to/dji-firmware-tools \
  --hook-bin sdr/pigeon_rta7_hook.bin \
  --freq 5804 --out-dir /tmp/pigeon_analog_imgs

# Build a fixed-receive-gain copy of the stock rf_nvram.bin (read-only input;
# pass it to sdr/pigeon_bringup.py --rf-nvram or use g2_analog_start.sh --rf-gain)
python3 tools/pigeon/pigeon_rf_nvram_gain.py rf_nvram.bin rf_nvram_-50s.bin \
  --level -50 --edge -40 --edge-level -70
```

`cp_analog_plain.img` also restores the RXDFE IQ-ring section descriptor in
`cp_RTOS.bin` (`RTOS[0x23c4ec]`) from stock `0x00020033` (Normal Non-cacheable)
to `0x00014c32` (Normal Write-Back Cacheable).  Without it RTA7 copies are
roughly 6–10× slower; the builder verifies the descriptor value and fails
loudly on an unexpected word.

Both `cp_RTOS.bin` and `cp_X164.bin` offsets are validated for the `wm169`
(10.00.81.84) and `za530` (10.00.81.98/39158) layouts; `pigeon_patch_analog.py`
auto-detects each layout, rejects mixed RTOS/X164 layouts, and guards the
stock bytes.  The default wm169-linked hook binary is relocated for the za530
`0x10244a7c` cave when needed.  See
[`findings/sdr/g2-za530-cp-layout.md`](../../findings/sdr/g2-za530-cp-layout.md)
and [`findings/sdr/g2-za530-x164.md`](../../findings/sdr/g2-za530-x164.md) for
the za530 offset tables; live RF validation of the za530 container remains
pending.

Output files are named `<image>_<chunk>.bin`, e.g. `normal_KERN.bin`,
`cp_X164.bin`, `bootarea_BLLK.bin`. The rootfs is written to
`normal_LRFS.rootfs/`. For `bootarea.img` the tool reports `base=0x400` and
extracts the LK `BLLK`/`BLFA` chunks (load `0xFAB80000`/`0xFABAE000`).

---

## Requirements

- Python 3.10+
- One AES backend: `cryptography` (preferred) or `pycryptodome`.

The `list` command has no crypto dependency. `selftest` and the unit tests skip
if neither backend is installed.

## G2 display latency timing model

`g2_latency_sim.py` is a host-only timing model (not an optical measurement) for
the G2 phase-I8/strip display path.  It combines NTSC/PAL line arrival,
rolling-strip readiness, ARGB scale cost, the VIDEO0 vsync latch guard and
panel scanout, and reports full-frame vs strips-4/6/8 latency across all vsync
phases.  The default panel period is the nominal 100.079 Hz (`9992 µs`); the
2026-12-27 live session measured `16685 µs` (~59.94 Hz) after stock OMX video
timing (`simple_panel_refresh_diff_vfp vfp:48`), modelled with
`--panel-period-us 16685`:

```sh
python3 tools/pigeon/g2_latency_sim.py --self-test
python3 tools/pigeon/g2_latency_sim.py --pipeline-us 2500 --full-scale-us 4000
python3 tools/pigeon/g2_latency_sim.py --panel-period-us 16685 --pipeline-us 2500 --full-scale-us 4000
```


## CEVA-X DSP tooling (`ceva/`)

`ceva/` contains host-only, clean-room G2 record-container helpers, decoder
coverage comparison, a HaloOS-rules scheduler/simulator PoC and two tiny
reference-simulated kernel artifacts. They never touch a device, flash or RF.
See [`ceva/README.md`](ceva/README.md) and
[`findings/dsp/g2-pigeon-tracks.md`](../../findings/dsp/g2-pigeon-tracks.md).

## Tests

```sh
python3 -m unittest discover -s tools/pigeon -p 'test_*.py' -v
```

The tests build synthetic `IM*H` v2 containers and cover the continuous CTR
stream, the per-chunk `plain_cksum`, the keyless `list` path, launcher
transport/flag propagation and the latency-model invariants.  They never
touch a device or a vendor image.

---

## Safety

This is an offline reader. It never opens `/dev/bus/usb`, never calls
`brload`/`fastboot`, and never writes to the goggles. The live Pigeon paths
(ADB enable, `SDR_AP_CMD_SDR_DEBUG_*`, modified `normal.img`) are described in
the findings document and are separate, explicit bench operations.
