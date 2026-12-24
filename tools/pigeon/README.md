# `pigeon_unpack.py` / `pigeon_repack.py` — Pigeon (`ZV900` Goggles 2) `IM*H` tools

Read-only offline parser/decryptor, plus a strict offline repacker, for the
Goggles 2 **Pigeon** radio die firmware set
(`/vendor/modem_firmware/pigeon/`). Neither tool talks to a device, writes
flash, or embeds a vendor key.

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
```

Output files are named `<image>_<chunk>.bin`, e.g. `normal_KERN.bin`,
`cp_X164.bin`, `bootarea_BLLK.bin`. The rootfs is written to
`normal_LRFS.rootfs/`. For `bootarea.img` the tool reports `base=0x400` and
extracts the LK `BLLK`/`BLFA` chunks (load `0xFAB80000`/`0xFABAE000`).

---

## Repacking (`pigeon_repack.py`)

Rebuilds a valid `IM*H` v2 container from a stock one: it recomputes
`plain_cksum`, `encr_cksum` and `payload_digest`, re-encrypts with the single
continuous AES-128-CTR stream, and can patch `LRFS` losslessly (in-stream `newc`
cpio rewrite that preserves every other entry's mode, uid/gid, symlink and
device node).

```sh
# Identity round-trip (must reproduce stock plain/encr checksums)
python3 tools/pigeon/pigeon_repack.py normal.img -o normal_repacked.img \
  --ogs-path /path/to/dji-firmware-tools --key-name TBIE-2020-02

# Patch setup_usb.sh so the ADB branch is taken, then emit an
# unencrypted/unsigned container for Pigeon LK verify mode 0
python3 tools/pigeon/pigeon_repack.py normal.img -o normal_adb_plain.img \
  --ogs-path /path/to/dji-firmware-tools --key-name TBIE-2020-02 \
  --patch-adb --plaintext

# Replace a whole chunk
python3 tools/pigeon/pigeon_repack.py normal.img -o out.img \
  --key-hex <32-hex-chars> --replace LRFS=/tmp/lrfs.bin
```

| Flag | Effect |
|---|---|
| `--patch-adb` | forces the `adb` branch in `system/bin/setup_usb.sh` inside `LRFS` |
| `--plaintext` | `auth_alg=0`, `enc_alg=0` — the form Pigeon LK mode 0 accepts |
| `--replace CHUNK=PATH` | replaces a named chunk wholesale |
| `--unsigned` | clears the `auth_alg` upper 16 bits (`0x26`) |
| `--keep-sig` | keeps the original RSA bytes (identity tests only) |

`--plaintext` output is only useful with the **volatile** LK path: load it with
[`sdr/pigeon_bringup.py`](../../sdr/pigeon_bringup.py), which deliberately omits
`modem-pub_key` so LK stays in checksum-only mode. The images are staged
through LK and the stock agent re-flashes every `modem-*` partition from
`/vendor` at boot, so a power cycle restores stock. Never use these outputs with DJI Assistant or any
flash/upgrade path.

Verified against the stock bench image (offline, 2026-12-13): identity repack
with `--keep-sig` is **byte-identical** to the 25,368,768 B `normal.img`, and the
`--patch-adb --plaintext` build changes exactly **one** cpio entry
(`system/bin/setup_usb.sh`) out of 335 while `TZOS`/`KERN`/`LDTB` remain
byte-identical to the decrypted stock chunks.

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
stream, the per-chunk `plain_cksum`, the keyless `list` path, the lossless
`newc` cpio patch (untouched entries keep their exact metadata) and a repack
identity/override round-trip. They never touch a device or a vendor image.

---

## Safety

Both tools are offline. They never open `/dev/bus/usb`, never call
`brload`/`fastboot`, and never write to the goggles. The live Pigeon paths
(ADB enable, `SDR_AP_CMD_SDR_DEBUG_*`, modified `normal.img`) are described in
the findings document and are separate, explicit bench operations; the volatile
loader is [`sdr/pigeon_bringup.py`](../../sdr/pigeon_bringup.py).
