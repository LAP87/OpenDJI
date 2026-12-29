# ZV901 (Goggles Integra) Firmware Package Matrix

| | |
|---|---|
| **Model** | DJI Goggles Integra (`ZV901`, E3T SoC) |
| **Date** | 2026-12 |
| **Method** | live rooted unit (fw `01.11.0000`) + offline `IM*H` header parse; read-only |
| **Status** | ⚠ live data point + 2 cache headers; full download-catalog pass pending |

Related: [`zv900-firmware-matrix.md`](zv900-firmware-matrix.md) (the template
and the sibling platform), [`../protocol/zv901-integra-upgrade-walk.md`](../protocol/zv901-integra-upgrade-walk.md)
(wire method on this unit).

## Live unit identity (fw 01.11.0000)

| Field | Value |
|---|---|
| Android build | `e3t_zv901-userdebug 9 PD1A.180720.031 39158 test-keys` |
| Incremental | `39158` (SDK 28, security patch `2018-09-05`, build date `2026-11-02`) |
| `ro.boot.hw_version` | `01.02.01.06` |
| cfg-declared formal | `01.11.0000` (`release from 2026/12/17`, `enforce_time 2026-12-17T07:36:29Z`) |
| Upgradeable modules | `2803` CPLD `22.10.10.00` (146,560 B); `2805` `ZV901_E3T` (upgrade center) |
| Stock cfg | `zv901.cfg.sig`, 3,200 B `IM*H` v2 `CNFG` (224 B hdr + 384 B RSA-3072 sig + XML@608) — **not extractable from the downloadable packages** (2805 module is `UFIE`-sealed there) |

Module-file MD5s live in the cfg (not repeated here); the stock cfg itself is
build-specific — a wrong-version cfg fails verify on the device.

## Module containers observed on the live unit

| Container | Where | Shape | Notes |
|---|---|---|---|
| `zv901.cfg.sig` | `/blackbox/upgrade/part_a|b/` | `IM*H` v2, auth `PRAK`, 3,200 B | XML config, plaintext inside the signature envelope |
| 2803 CPLD payload | Assistant `.cache` | `IM*H` v2, auth `PRAK`, enc: none (plaintext payload), 146,560 B | md5 `fde3c10e970fb190493c91733ef69ffd` matches the cfg row `md5` |
| 2805 AP payload | Assistant `.cache` | `IM*H` v2, auth `PRAK`/`UFIE`, 229,301,696 B | `auth_alg 0x40003`; offline decrypt closed — all published `PRAK`/`UFIE` keys fail checksum (efuse-derived content key) |

## Pigeon modem images (`/vendor/modem_firmware/pigeon/`, live unit)

Same container family as G2: `IM*H` v2, `auth_key=PRAK`, `enc_key=TBIE`,
all chunks AES-encrypted. Chunk maps parse with
`tools/pigeon/pigeon_unpack.py list` **without any key** (structure level).

### `normal.img` (25,365,472 B)

| Chunk | Size (B) | Load address | Encrypted |
|---|---:|---|---|
| `TZOS` | 334688 | `0x1f600000` | yes |
| `KERN` | 5795168 | `0x05000000` | yes |
| `LRFS` | 19202685 | `0x06000000` | yes |
| `LDTB` | 32340 | `0x04000000` | yes |

### `cp.img` (6,015,040 B)

| Chunk | Size (B) | Load address | Encrypted |
|---|---:|---|---|
| `RTOS` | 3633668 | `0x10020000` | yes |
| `M0IM` | 6112 | `0x0fffc000` | yes |
| `X164` | 995808 | `0x12804000` | yes |
| `X450` | 827584 | `0x12a04000` | yes |
| `X451` | 477344 | `0x12c04000` | yes |
| `SHRI` | 56 | `0xfffc2000` | yes |
| `PHYS` | 8192 | `0x0bbd6000` | yes |
| `RFNV` | 65536 | `0x0bb66000` | yes |

### `bootarea.img` (188,416 B; IM*H at base 0x400, `TBLD` bootloader container)

| Chunk | Size (B) | Load address | Encrypted |
|---|---:|---|---|
| `BLLK` | 154320 | `0xfab80000` | yes |
| `BLFA` | 128 | `0xfabae000` | yes |

### `info.img` (544 B; single `SHRI` chunk)

### Non-IM*H members

- **`amt.bin` (131,120 B) is not an `IM*H` container** — magic `SDRH`
  (two concatenated header copies, LE32 fields). A separate container
  family on ZV901; not yet decoded. The N3/G3 `SDRH` data layout,
  including the `pwr.bin` tables, is handled by
  [`sdr/pwr_tables.py`](../../sdr/pwr_tables.py) and
  [power tables](../sdr/pwr-tables.md); the ZV901 `amt.bin` payload has
  not been matched to that schema yet.
- `rf_nvram.bin` / `rta7_nvram_r2.bin` — runtime NVRAM blobs.

### TBIE content key (open)

The G2/ZV900 pigeon set decrypts with the public `TBIE-2020-02` key. On this
ZV901 set, the header-level structure validates but the plaintext checksum
does not match under any of the six published TBIE keys (see also
[OpenDJI issue #82](https://github.com/LAP87/OpenDJI/issues/82)): the
per-image `scram_key` unwraps to a different content key, i.e. a
ZV901-generation TBIE. On-device `dji_fw_verify` verifies the cfg (PRAK
verify oracle works) but does not produce the 2805 module plaintext: the
module key policy is TA-held and efuse-derived on this generation.

## Differences from ZV900 (Goggles 2)

| Area | ZV901 | ZV900 |
|---|---|---|
| CPLD generation | `2803` v`22.10.10.00` | `2803` v`34.08.30.02` |
| cfg shape | 3,200 B `IM*H` v2 `CNFG`, XML@608 — same shape | same |
| Module rows | 2 (`2803`, `2805`) | 2 (`2803`, `2805`) |
| 2805 module key | `UFIE`, efuse-derived (published keys fail) | `UFIE`, public-key decryptable via on-device oracle |
| Pigeon | `PRAK`/`TBIE`, public keys fail plaintext cksum | `PRAK`/`TBIE`, `TBIE-2020-02` works |
| Android base | 9 (`PD1A.180720.031`, incremental `39158`) | 9 per build (see ZV900 matrix) |

The live test unit also carried `/blackbox/halo/*` (HaloOS persistence),
a unit-local overlay rather than a stock ZV901/ZV900 platform delta, so
it is excluded from the comparison above.

## Download catalog

Pending: full `zv901*.bin` package listing (size/SHA-256/module header
dates) in the `zv900-firmware-matrix.md` style. The two local Assistant
caches above are the first data points.
