# O4 DroneID — Packets, PHY and Raster

The O4 DroneID broadcast: what is public about its packets, its physical layer and its
frequency schedule. This is **not** the O4 video link (see [`o4-link-phy.md`](o4-link-phy.md))
and **not** DJI Remote ID.

Sources: `luyii-code-1/dji-ocusync-droneid-research` (2026-10-30) plus its cited public
protocol reference and discussion threads. ⚠️ mixed: some items are locally reproduced by
that project, some are public spec, some are unreproduced third-party claims. Grades below
follow the source's own labels.

---

## 1. Packet chain

Two logical packet types carry the O4 DroneID session:

| Packet | ASCII marker | Role |
|---|---|---|
| `AA` | `CRYP` | carries the AES-128 session key `K`, wrapped with SM2 |
| `87` | `INFP` | AES-128-CTR encrypted telemetry |

Same-session `CRYP` and `INFP` packets share a **4-byte session identifier** (`hashcode`).
A session refresh or aircraft restart changes it.

```text
aircraft:
  K       = random AES-128 session key
  key_id  = SHA-256(K)[0:4]
  CRYP    = SM2_Encrypt(Q, K) → C1 || C3 || C2     (Q = recipient public key)
  INFP    = AES-128-CTR(K, nonce8 || 0x00*8, telemetry)

receiver with d (the private scalar matching Q):
  S = d·C1 → SM3 KDF → check C3 → K
  check SHA-256(K)[0:4] == key_id
  decrypt same-session INFP
```

**Status:** packet roles and the SM2/AES model are public-confirmed; a complete reference
decryptor exists **if** the recipient private scalar is supplied. No public reproducible
dongle-free decoder exists.

### 1.1 `CRYP` packet layout

Offsets used by the reference tool (`src/o4_packet_tool.py`):

| Offset | Field |
|---|---|
| `0` | declared length − 3 |
| `1` | message type |
| `2..5` | `CRYP` |
| `6..9` | `hashcode` (4 bytes) |
| `10..73` | `C1` = 64-byte EC point (`x` 32 B, `y` 32 B) |
| `74..105` | `C3` (32 B) |
| `106..121` | `C2` (16 B, the wrapped session key) |
| `122..129` | dynamic field |
| `130..131` | tail length, LE |
| `132..163` | tail |
| last 2 | DJI CRC-16, LE |

`C1` is validated as a point on the SM2 curve before use.

### 1.2 `INFP` packet layout

| Offset | Field |
|---|---|
| `0..1` | `87 10` |
| `2..5` | `INFP` |
| `6..9` | `hashcode` |
| `10..17` | nonce (8 B) |
| `18..19` | ciphertext length, LE |
| `20..` | AES-128-CTR ciphertext |
| last 2 | DJI CRC-16, LE |

IV = `nonce8 || 0x00 × 8`.

### 1.3 Decrypted telemetry fields

Offsets into the `INFP` plaintext. Coordinates are signed 32-bit radians scaled to degrees;
this is the same convention as other DJI telemetry we have seen.

| Offset | Type | Meaning |
|---|---|---|
| `1` | u8 | version |
| `2` | u16 | sequence number |
| `4` | u16 | state flags |
| `6..21` | ASCII | serial number (NUL-padded) |
| `22` | i32 | longitude (rad) |
| `26` | i32 | latitude (rad) |
| `30` | i16 | altitude |
| `32` | i16 | height, ÷10 |
| `34` / `36` / `38` | i16 | x / y / z |
| `40` | i16 | yaw, ÷100 |
| `42` | u64 | GPS time, ms |
| `50` | i32 | pilot latitude (rad) |
| `54` | i32 | pilot longitude (rad) |
| `58` | i32 | home longitude (rad) |
| `62` | i32 | home latitude (rad) |
| `66` | u8 | product type |
| `67` | u8 | UUID length |
| `68..` | ASCII | UUID |

Machine-readable copy: [`data/o4-droneid-telemetry.csv`](data/o4-droneid-telemetry.csv).

## 2. PHY — two different waveforms in the wild

Do **not** merge these. They are different shells and must be identified per capture from
raw IQ.

### 2.1 Legacy 9-symbol shell (classic O2-like)

Locally reproduced by the source project on classic O2 captures and on some O4 captures:

| Parameter | Value |
|---|---|
| Sample rate | 15.36 MS/s |
| FFT | 1024 |
| Subcarrier spacing | 15 kHz |
| Active carriers | 600 (DC excluded) |
| Symbols | 9 |
| CP | 72 normal / 80 long |
| ZC roots | 600 and 147 |
| Data symbols | 6 × QPSK |
| Soft bits | 7200 |
| FEC | LTE Turbo, K=1408, D=1412 |
| Transport | 176 bytes |
| Validation | CRC24A + DJI CRC16 |

### 2.2 v3 8-symbol shell (public spec, 2026-10-22)

| Parameter | Value |
|---|---|
| Sample rate | 15.36 MS/s |
| FFT | 1024 |
| Occupied bins | 600 |
| Symbols | 8 (6 QPSK data + 2 ZC reference) |
| ZC roots | 600 at symbol 2, 147 at symbol 4 |
| Samples per burst | 8784 |
| Transport | 173-byte logical block + CRC24A |

The project's scanner is still the 9-symbol baseline; it has **not** implemented a v3
follower. Treat any claim that "O4 uses N symbols" as firmware- and capture-specific until
the raw IQ says otherwise.

## 3. Frequency raster and hopping

### 3.1 v3 schedule (public spec)

| Item | Value |
|---|---|
| Centres (MHz) | 2414.5, 2429.5, 2444.5, 5756.5, 5776.5, 5796.5, 5816.5 |
| Excluded | 2459.5 |
| Period | 640 ms per publication |
| Counter | 8-bit `c` |
| Index | `r = (c + 255) % 256`, `i = (r + 6) % 7` |
| Frequency order | `[2429.5, 2444.5, 5756.5, 5776.5, 5796.5, 5816.5, 2414.5][i]` |
| Supercycle | 256 × 640 ms = 163.84 s |

Attributed as reproduced on Air 3S, Avata 2, Neo, Neo 2 and Mavic 3 Thermal; not yet
independently reproduced from raw IQ by the source project.

### 3.2 Historical presets (do not merge)

| Preset | 2.4 GHz | 5.8 GHz | Spacing | Grade |
|---|---|---|---|---|
| `baseline` | 2444.5, 2429.5, 2414.5, 2459.5, 2399.5 | 5756.5, 5776.5, 5796.5, 5816.5 | 15 MHz | code default + reported |
| `issue2` | 2414.5, 2429.5, 2444.5, 2459.5 | 5756.5, 5776.5, 5796.5, 5816.5 | 20 MHz | third-party report |
| `paper2022` | 2399.5 … 2459.5 | 5741.5 … 5831.5 | 15 MHz | published table (2022) |

The 2022 paper's prose mentions 2474.5 MHz but its table repeats 2459.5; the prose value is
a manual-only candidate, not a confirmed channel. The 15 vs 20 MHz spacing difference is a
real source disagreement, not firmware evolution — only matched captures can resolve it.

### 3.3 Hopping behaviour by generation

| Airframe | Report | Limit |
|---|---|---|
| Mavic 2 | 13 bursts per frequency, ~640 ms apart, 32 slots, ~266 s sequence | third-party, not O4 |
| Mini 2 | 640 ms, 13 packets/slot, sequence unchanged by reboot in that test | third-party |
| v3 / O4 | 7 explicit centres, 640 ms, 163.84 s supercycle | public spec |

A follower cannot identify an aircraft from hopping phase alone; session association needs
CRC-valid `CRYP`/`INFP` pairing.

## 4. Transmission triggers

Observed by the source project on **Mini 5 Pro**:

- `CRYP` starts after a valid GNSS position.
- `INFP` starts when the operator starts/takes off.
- `CRYP` and same-session `INFP` share the 4-byte hash.

DragonSDR product documentation states O4 DroneID is only present while motors spin, and
that power-on alone activates the OcuSync control link. Treat both as model/firmware-scoped
observations, not universal rules.

## 5. Measured RF signature (independent bench)

A separate passive-monitoring project (`juanmicl/tacet`) measured the O4 **video** link, which is
useful as an energy signature even though it is not DroneID:

| Metric | Value (5196 MHz, bench, 11.8 s) |
|---|---|
| Matched SNR, occupied bins | +25.7 dB (p25 +24.0, p75 +27.3) |
| Occupied fraction of window | 100% |
| Spectral flatness | 0.891 |
| Occupied BW (99%, window-limited) | ≥ 1.95 MHz; contiguous hot block ~6 MHz |
| Duty while present | 100% (continuous) |
| Channel agility | 5230 → 5194–5202 → 5196 MHz within ~12 min |

Headline for detection: O4 is an easy **energy** target; the difficulty is band coverage
(agile channel inside 5.17–5.25 GHz), not sensitivity. Bench only, not a range claim.

## 6. Crypto status — what not to claim

| Claim | Status |
|---|---|
| Protocol + reference decryptor given the SM2 private scalar | public-confirmed |
| Long-term AeroScope SM2 private scalar extracted | **open / not publicly verified** |
| Dongle used as a CRYP decryption oracle | public demonstration transcript; code and command protocol not released |
| Session-key predictability ("route 2") | privately evaluated; no public implementation or dataset |
| Remote ID `root_key → CMAC → RIDkey` as the DroneID KDF | **rejected** — Remote ID is a separate channel |
| Plaintext DroneID at O4 startup | disputed, not reproduced |
| "All O4/O4+ identical" | attributed third-party statement; per-model captures still needed |

This matters for us: nothing here changes the fact that a dongle-free O4 DroneID decode is
not publicly reproducible today.

## 7. Open items

- Which O4 captures use the 8-symbol vs 9-symbol shell, per model and firmware.
- Root 147's exact role in the current waveform.
- Whether 5.2 GHz appears in any regional/firmware variant.
- Cross-model validation of the encrypted Inspire 3 (O3) observation.
- A public, reproducible v3 follower with raw-IQ evidence.

## 8. Reference code in the source tree

| File | Role |
|---|---|
| `src/o4_packet_tool.py` | `CRYP` inspection, `INFP` decryption with a known key |
| `src/o2_droneid_decode.py` | classic O2 PHY/FEC reference decoder |
| `src/droneid_hackrf_scanner.py` | sequential dwell scanner (`baseline` / `issue2` / `paper2022`) |
| `tools/remove_turbo_soft.c` | TurboFEC adapter |

The scanner is a dwell scanner, **not** a counter-phase follower; `--dwell 0.80` is a capture
window, not synchronisation to the 640 ms clock.
