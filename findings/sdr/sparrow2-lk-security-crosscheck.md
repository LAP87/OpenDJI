# Sparrow2 LK Security Cross-Check — o-gs PR #521 and G3 1300 Analysis

**Status:** ⚠️ third-party cross-check; local byte/host checks are ✅
**Scope:** G3 (`ZV902`) `01.00.1300` / `10.00.59.40` third-party baseline,
compared with our G3 `1400` and N3 `0900`/`1000` material. Source snapshot 2026-12-26.

This note records what was checked before the 40C3 talk (2026-12-28) while its
slides/recording did not yet exist. The talk's reference repo `fvantienen/dji_rev`
is unchanged since 2017, and `c0m0r1` had no DJI/talk repo published.

---

## 1. Sources checked

| Source | Snapshot | Contribution |
|---|---|---|
| `o-gs/dji-firmware-tools` PR **#521** (`Auster`) | opened 2026-12-24, **open / not merged** into master (`6b89ce2`) | per-product `PRAK` header-verification keys |
| `o-gs/dji-firmware-tools` PR **#522** (`Auster`) | opened 2026-12-24, **open** | development-image keys `tbie` / `rrak-3072` |
| [`old-Jerry/sparrow2-research`](https://github.com/old-Jerry/sparrow2-research) | `78ea307` (2026-12-24) | G3 1300 LK, container, eFuse/key-slot and SoC static analysis |
| [`lmdegreeds/DJI-WA151-LITOX1-FW-RESEARCH`](https://github.com/lmdegreeds/DJI-WA151-LITOX1-FW-RESEARCH) | `6dc5df5` (2026-12-18) | WA151 `eagle3_wa151` firmware corpus; source of the PR #521/#522 keys |

The `old-Jerry` tree states it is a clean-room docs/headers reference; no LICENSE
file was visible, so facts are used as leads only — no code, assets or vendor
binaries were copied.

---

## 2. PRAK verification keys (o-gs PR #521)

PR #521 adds six public auth keys:

| Key | Bits | Verified against |
|---|---:|---|
| `PRAK-ZV901` | 3072 | ZV901 V01.01.0000 |
| `PRAK-ZV902` | 3072 | ZV902 V01.00.0029 |
| `PRAK-ZV300` | 3072 | ZV300 V01.00.0112 |
| `PRAK-WA530` | 3072 | WA530 V01.00.0100 |
| `PRAK-WA151` | 3072 | WA151 V01.00.0500 |
| `PRAK-OSMO-2024` | 2048 | AC204/AC206/OQ101/OW001 |

- The PR explicitly adds **signature verification only**; no payload decryption
  key is included. Encrypted `UFIE` modules remain encrypted.
- PR test suite `tests/test_dji_imah_fwsig_prak1.py`: **16 passed** (host run on
  the PR head).
- Host verification against our local archive (`opendji-archive/artifacts`, all
  `.sig` files): **65/65** ZV902 + ZV300 modules verify — `PRAK-ZV902` **32/32**
  (through `01.00.1400`) and `PRAK-ZV300` **33/33** (through `01.00.1300`).
  The remaining **57** `.sig` files do not match these keys: ZV900 G2 (45),
  WA020 (7), `g2-unpack` ZV900 (3), za530 air unit (2).
- Consequence for us: signature verification of our G3/N3 packages is now
  possible without guessing (e.g. checking official modules or a repack's
  signature status). It does **not** open `UFIE` `1100`/`1300` system modules,
  Pigeon `TBIE`, or the bootarea inner layer.
- PR #522's `tbie`/`rrak-3072` are lowercase development-image identifiers in
  the WA151 Trusted OS image; production headers use uppercase `TBIE`/`PRAK`,
  so this is not a retail decryption key.

---

## 3. Independent G3 1300 LK analysis (`old-Jerry/sparrow2-research`)

| Finding | Our prior position | Cross-check / local re-check |
|---|---|---|
| `IM*H` v2 `payload_digest` (+0xa0) | `sparrow2-container-encryption.md` §1 said "decrypted output must match `plain_cksum` and SHA-256 `payload_digest`" | **Corrected:** digest is SHA-256 of the **encrypted payload** bytes; `plain_cksum` is the plaintext check. All **981/981** local containers match SHA-256(ciphertext payload); `tools/pigeon/pigeon_unpack.py` now verifies it before decryption. |
| Key-slot registries | note said RAM table stride `0x340`; maskrom note said "20 entries" | **Two registries, 8 slots each:** RSA/public at `0x61116808`, stride `0x340`, total `0x1a00`; symmetric at `0x61118208`, stride `0x40`, total `0x200` (`FUN_6110b284` loop bounds in our own decomp confirm 8+8; "20 entries" typo fixed). `"no key slot"` (`0x6110b35c`) is registration finding no free slot, not a lookup miss. |
| eFuse root/hash path | `keymgr_get_rom*` reads eFuse/OTP at `0x48043004/08/18` | **Extended:** protected-state root/hash = 8 eFuse groups `0..7` (32 B) and groups `8..11` (16 B); an alternate branch uses constants embedded in LK (`+141f2/+141e2`). Mode selection reads `0x4804003c` bit 25 + bits `16..18`: TBB maps `0`→mode1, `1/3`→mode2, `7`→mode0 (`bit25=0` also mode0). |
| KDF / key-derivation labels | not in our container note | **New leads:** `SEC ROOT KEYV1`, `FLASH STORE KEY`, `SEC ENH`, `SEC ROOT RPMB CLEAR KEY`; `DJI-SAAK` uses eFuse groups `0x14..0x17` for 16 B intermediate material. These are key-material paths, not image signatures; RPMB strings alone do not prove RPMB access. |
| Cipher/hash hardware base | note called `0x11001080`/`0x11000000` the "engine base" | **Corrected:** real cipher/hash MMIO block is **`0x49318000`** (config `+0x1000/+0x101c`, key `+0x800`, IV `+0x1008`, digest `+0x1020..+0x103c`, input FIFO `+0x400`). `0x11000000`/`0x11001080` are engine-selector IDs mapped by `FUN_6110ab08` to mode 0/2. Literal `0x49318000` is present at LK `+0xabc4/+0xabd4/+0xac34/+0xac80/+0xaccc` in our N3 0900 `lk_bllk.bin` too (identical offsets in N3 1000). |
| Antirollback hook in radio LK | update-engine doc covers TEE/RPMB separately | In G3 1300 LK, `0x61103a10` and `0x61103a14` are both `00 20 70 47` (`movs r0,#0; bx lr`) — constant success, no version compare. Same bytes at the same offsets in our N3 0900 and N3 1000 LKs. Scoped to the radio LK; it does not mean the AP updater/TEE anti-rollback is disabled. |
| Digest hash tap | not established | Still **unresolved**: whether the hardware digest samples ciphertext input or plaintext output. Header digest matching ciphertext is consistent with input tap, but register semantics are not documented in our material. |

Additional third-party leads (not adopted here, not re-verified on our images):
G3 `1300`↔`1600` symbol matrix, GIC-400 at `0x50081000`/`0x50082000`, on-chip AFE
`0x48058000` with `122.88 MHz` baseband clock, and CEVA-XC DSP details. Those belong
to the `findings/sdr` / `findings/dsp` hardware maps and should be re-derived
before promotion.

---

## 4. Transfer to the N3 (`ZV300`) side

**Short answer: yes for the LK/container security findings and silicon-level
facts; no for version-specific symbol addresses without an N3 anchor.**

Local N3 LK check (2026-12-26):

| Image | Size | SHA-256 | Build marker |
|---|---:|---|---|
| N3 0900 `lk_bllk.bin` (`sparrow2-plaintext/`, `za530_lite` LK) | 87,088 | `559f3d88…4903692` | `SPARROW2_ZV300_TEST`, `P3P46_LOCAL`, `Mar 25 2026 12:13:50` |
| N3 1000 `lk_1000_bllk.bin` (live LK preflight) | 87,088 | `2c05acf7…167d2e61` | `SPARROW2_ZV300_TEST`, `P68JF_LOCAL`, `Jun 9 2026 03:30:17` |

The two N3 LKs differ in **15 bytes only** (`0xedc3..0xede1`), all in the
build-id/date strings. All old-Jerry security ranges and literals are
byte-identical between the two N3 LKs: eFuse helpers `0x2d00..0x2f00`, AES
helpers `0xab00..0xb100`, key status `0xad00..0xad40`, key-slot functions
`0xb280..0xb600`, KDF functions `0x600..0xb00`, KDF strings `0xd100..0xd940`,
antirollback block `0x3a00..0x3a30` (same `00 20 70 47` at `0x3a10/0x3a14`),
literals `0x49318000`, `0x4804003c`, `0x48043000/08/18`, `0x61116808`,
`0x61118208`, and `"no key slot"` at `+0x14188`.

Direct N3 0900 ↔ G3 comparison (`/home/lenny/opendji-ghidra/g3-lk.bin`,
87,232 B; `g3-lk.bin` vs N3 0900 = **1,254 differing bytes**, +144 B tail,
matching the earlier parity note): eFuse helpers, AES helpers, key status and
KDF strings are byte-identical; the old-Jerry entry points (`b284`, `b2e4`,
`b334`, `b35c`, `b39c`, `b454`, `b4ac`) and the `00 20 70 47` antirollback
bytes are identical. Only 16 literal-pool bytes in the key-slot block
(`0xb43c..0xb4a4`), 2 bytes in KDF (`0x610`) and 2 bytes in the antirollback
block (`0x3a0c`) differ — build-specific address literals, not logic. So the
old-Jerry LK security semantics apply to both N3 0900/1000 and G3; only those
literal addresses vary by build.

| old-Jerry area | Applies to N3? | Caveat |
|---|---|---|
| `payload_digest` / `plain_cksum` container rules | **Yes, universal** | All local N3+G3 containers (981) match ciphertext digest; N3 `TBIE` generation tags differ from G3, key tags still per-generation. |
| LK key slots, eFuse root/hash, mode select, KDF labels, `DJI-SAAK`, cipher block `0x49318000`, antirollback stub | **Yes, same logic/offsets** | Verified directly in N3 0900 and N3 1000 LKs (byte-identical between them); G3 shares the entry points/strings/stub bytes with only build-specific literal differences (16+2+2 bytes). Slot BSS contents / active mode still not in any dump. |
| PRAK per-product keys (PR #521) | **Yes** | `PRAK-ZV300` verifies 33/33 local ZV300 `.sig` files; signature only, no `UFIE`. |
| SoC hardware map (memory map, IPCM, GIC-400, AFE `0x48058000`, `122.88 MHz`, RFIC/FEM, DSP ISA) | **Mostly yes, same Sparrow2 die** | Re-check board/firmware enablement: N3 keeps `RXDFE0/1` idle while G3 clocks all four; N3 has its own calibration/NVRAM. |
| G3 `1300↔1600` symbol matrix, L1C/AP/DSP absolute addresses, `CP2`/`L1C2` placement | **No, not blindly** | N3 firmware relocates DTCM and symbols: e.g. N3 0900 `omc_init 0x28781` vs G3 `0xa625`, `L1C_DUMP_BASE_PTR 0x71201ddc` vs `0x71202780`, `RXDFE_DUMP_CTL 0x71202e64` vs `0x71203634`; N3 1000 is G3-1400-lineage with its own anchors (`L1C_DUMP_BASE_PTR 0x712020e8`, `RXDFE_DUMP_CTL 0x71202f9c`, `RF_CUR_NF 0x7124888c`). Use N3-specific files and live dumps. |
| N3 1300 package | **Same LK security core; package `UFIE` closed** | `PRAK-ZV300` signature now verifiable (PR #521), but decryption still needs the on-device `dji_fw_verify` oracle; radio images are `TBIE` with N3 generation key. |

---

## 5. Limits

- `old-Jerry` baseline is G3 `01.00.1300` (`10.00.59.40`); our live G3 is `1400`
  and N3 is `0900`/`1000`/`1300`. The N3 LK lineage is byte-identical across
  0900/1000 in these security regions; G3 shares the logic/entry points with
  only build-specific literal differences. Other symbol addresses shift between
  builds and must use N3 anchors.
- Key-slot BSS contents and the active boot mode were absent from their dump;
  actual slot occupancy and which mode a retail device selects remain open.
- `old-Jerry` is third-party static analysis; its claims are not independent
  hardware evidence for our units. No talk slides/recording were available on
  2026-12-26.
- The 40C3 talk's own O4 PHY / encrypted-DroneID material is still pending;
  this note covers only the repos checked before it.

## 6. Related documents

- [`sparrow2-container-encryption.md`](sparrow2-container-encryption.md) — container scheme, corrected digest and engine-base notes
- [`sparrow2-maskrom-and-bootrom.md`](sparrow2-maskrom-and-bootrom.md) — eFuse / keymgr path
- [`../root-and-security/crypto-and-containers.md`](../root-and-security/crypto-and-containers.md) — PRAK keys and UFIE status
- [`../root-and-security/o4-airunit-attack-plan.md`](../root-and-security/o4-airunit-attack-plan.md) — air-side `UFIE` still closed
