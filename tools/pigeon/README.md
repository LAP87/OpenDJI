# `tools/pigeon/` — Pigeon (`ZV900` Goggles 2) `IM*H` Reader, Repacker & Analog Patcher

Offline parser/decryptor (`pigeon_unpack.py`), container repacker (`pigeon_repack.py`),
and reproducible analog SDR patcher (`pigeon_patch_analog.py`) for the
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
```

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

## Tests

```sh
python3 -m unittest discover -s tools/pigeon -p 'test_*.py' -v
```

The tests build synthetic `IM*H` v2 containers and cover the continuous CTR
stream, the per-chunk `plain_cksum`, and the keyless `list` path. They never
touch a device or a vendor image.

---

## WA020 inventory

`wa020_inventory.py` is a separate keyless, offline host inventory for the
Neo 2 (`WA020`) porting study. It hashes Pigeon/Sparrow2 vendor files, parses
IM*H metadata and `cp_info.txt`, records `dji.json` `support_type` entries and
NVRAM/aux equality groups, and emits deterministic JSON:

```sh
python3 tools/pigeon/wa020_inventory.py \
  --out /tmp/opencode/wa020-analysis/wa020_inventory.json --pretty
```

Reports: [`findings/sdr/pigeon-wa020-inventory.md`](../../findings/sdr/pigeon-wa020-inventory.md)
and [`findings/sdr/pigeon-wa020-delta.md`](../../findings/sdr/pigeon-wa020-delta.md).

## WA020 offline candidate builder

`pigeon_patch_wa020.py` builds the bounded offline W3 Pigeon -> `WA020` (Neo 2)
candidates from stock G2 `01.15.0000` `pigeon_za530`/`pigeon_za530_lite` files
and verifies the resulting `IM*H` v2 containers, checksums, chunk hashes and
NVRAM CRC-16. It refuses unexpected stock hashes/bytes so it cannot silently
patch another build, and never embeds a key or opens a device.

```sh
python3 tools/pigeon/pigeon_patch_wa020.py \
  --vendor-dir <slot2>/vendor/modem_firmware \
  --out-dir /tmp/opencode/wa020-analysis/w3 \
  --ogs-path /path/to/dji-firmware-tools --key-name TBIE-2020-02 \
  --candidate all --dji-json <slot2>/system/etc/dji.json
```

`--candidate a2` is the primary candidate (`0x009e` mapping + `0xa8c1` local
identity); `a1` is the diagnostic control without the identity change; `c` is
the unmodified signed stock CP selection/UI control (no key needed). Outputs
are plaintext/unsigned (`LK` mode-0 volatile bring-up only), an encrypted
unsigned inspection copy, NVRAM, `cp_info.txt`, manifests and optional
`dji.json` overlay/diff files. Candidate binaries stay under the output
directory outside the repository.

Report: [`findings/sdr/pigeon-wa020-w3-candidate.md`](../../findings/sdr/pigeon-wa020-w3-candidate.md).

---

## Safety

This is an offline reader. It never opens `/dev/bus/usb`, never calls
`brload`/`fastboot`, and never writes to the goggles. The live Pigeon paths
(ADB enable, `SDR_AP_CMD_SDR_DEBUG_*`, modified `normal.img`) are described in
the findings document and are separate, explicit bench operations.
