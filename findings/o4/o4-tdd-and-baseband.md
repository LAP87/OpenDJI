# O4 TDD protocol, baseband tables and cross-device Sparrow2 matrix

[O4 research](README.md) · [O4 Air Unit hardware](o4-air-unit-hardware.md) · [SDR 2 hardware](sdr2-dt501-hardware.md) · [Video-link measurements](o4-link-phy.md) · [Sparrow2 firmware map](../sdr/sparrow2-firmware-map.md)

Clean-room protocol and baseband reference derived from static analysis of decrypted G3 (`zv902`), N3 (`zv300`) and O4 Air Unit (`za530`) Sparrow2 firmware and live hardware clock/pin measurements (**STATIC** unless marked **LIVE**).

---

## 1. O4 TDD frame numerology and `MIN_TA` guards

L1C schedules O4 TDD modes on the **`122.88 MHz`** master baseband clock (**LIVE**: `1 ms = 122,880` ticks, `8.138 ns/tick`, `1.21986 m/tick` RTT).

- **Supported periods:** `0.5, 1.0, 2.0, 2.5, 4.0, 5.0, 6.0, 10.0 ms`
- **Subcarrier spacing (SCS):** `15 kHz` = `8,768/9,856` ticks; `30 kHz` = `4,384/5,472` ticks
- **Fixed TX advance:** `-3,348` ticks (`-27.25 µs`)
- **Turnaround & pre-slot:** `MIN_TA = (DL_end - UL_preslot_start) + 2458` (`20.00 µs` turnaround + `5,280`-tick pre-slot `type=9`)
- **OTA TA step:** 5-bit differential (`bit 0` coarse `×16` vs fine `×1`, `bits[4:1]` signed 4-bit)
- **Uncompensated 1 ms RACH:** `16,152 / 16,384 / 12,166` ticks

| TDD mode | Period | DL window (ticks) | UL / pre-slot (ticks) | Net `DL→UL` guard | `MIN_TA` clamp (distance eq.) |
|---|---:|---|---|---:|---|
| **Mode 0** (RC) | `1.0 ms` | master `[ta+0]` | `role==0` / `mode==0` | `166.67 µs` | `+20,480` ticks (`24.98 km`) |
| **Mode 1** (Low-Lat) | `1.0 ms` | `0..75,808` | `91,142..114,278` / `85,862` | `10,054` (`81.82 µs`) | `-7,596` ticks (`9.27 km`) |
| **Mode 2** (Std O4) | `2.5 ms` | `0..216,224` | `246,950..296,390` / `241,670` | `25,446` (`207.08 µs`) | `-22,988` ticks (`28.04 km`) |
| **Mode 4** (Ext GP) | `5.0 ms` | `0..466,368` | `505,926..603,654` / `500,582` | `34,214` (`278.43 µs`) | `-31,756` (`38.74 km`) / `-33,587` (`40.97 km`) |
| **Mode 8** (UL-Heavy) | `5.0 ms` | `0..216,224` | `282,022..603,590` / `276,742` | `60,518` (`492.50 µs`) | `-33,587` global 2026 floor (`40.97 km`) |

---

## 2. Bandwidth (`E_DJI_BW`), frequency bands, modulation and RRM tables

### `E_DJI_BW` (active subcarriers; **STATIC** from `g3_cp` asserts and `CalFftSize`)

This answers the open `60/80 MHz` question in [the O4 attack plan](../root-and-security/o4-airunit-attack-plan.md): `E_DJI_BW` defines codes `7` (`60 MHz`), `8` (`80 MHz`), and `9` (`100 MHz`).

| Val | Name | Nominal BW | Active SCs (15 kHz) | Active SCs (30 kHz) |
|---:|---|---:|---:|---:|
| `0` | `BW_0P7M` | `0.7 MHz` | `36` | `18` |
| `1` | `BW_1P4M` | `1.4 MHz` | `72` | `36` |
| `2` | `BW_3M` | `3 MHz` | `144` | `72` |
| `3` | `BW_5M` | `5 MHz` | `288` | `144` |
| `4` | `BW_10M` | `10 MHz` | `600` | `300` |
| `5` | `BW_20M` | `20 MHz` | `1200` | `600` |
| `6` | `BW_40M` | `40 MHz` | `2400` | `1200` |
| **`7`** | **`BW_60M`** | **`60 MHz`** | **`3584`** | **`1792`** |
| **`8`** | **`BW_80M`** | **`80 MHz`** | **`4736`** | **`2368`** |
| `9` | `BW_100M` | `100 MHz` | `6000` | `3000` |

### 8-band `ch → MHz` mapping (fallback `2442 MHz`)

| Band | Range | Channel IDs | Formula (MHz) |
|---:|---|---|---|
| `0` | 2.4 GHz | `1001..1083` | `ch + 1399` |
| `1` | 5.1 GHz | `2084..2183` | `ch + 3066` |
| `2` | 5.2 GHz | `2184..2283` | `ch + 3066` |
| `3` | 5.5 GHz | `2284..2538` | `ch + 3186` |
| `4` | 5.8 GHz | `2539..2688` | `ch + 3186` |
| `5` | 5.9 GHz | `2689..2738` | `ch + 3186` |
| `6` | Sub-GHz | `30..580` | `ch + 478` |
| `7` | 1.4 GHz | `590..990` | `ch + 816` |

- **`E_ISM_BAND`:** `0` = 2.4 GHz, `1` = 5.1 GHz, `2` = `E_ISM_BAND5` (5.8 GHz).
- **Modulation (`CalModuBits`):** `0` = BPSK (1 b), `1` = QPSK (2), `2` = 16-QAM (4), `3` = 64-QAM (6), `4` = 256-QAM (8), `5` = 1024-QAM (10), `6` = 4096-QAM (12).
- **MCS limits:** Dir 0 (UL/ctrl) `0..13`, Dir 1 (DL/video) `0..28`, AMT `0x608` `0..10`; `1` or `2` CCs (`u8_cc_num`).
- **IPSD spectrum grid (`157` bins, `MAX_FREQ_SCAN_NUM = 30`):** `0..40` 2.4G `2 MHz`, `41..50` 5.15G `10 MHz`, `51..60` 5.25G `10 MHz`, `61..86` 5.47G `10 MHz`, `87..148` 5.725G `2 MHz`, `149..156` 5.85G `10 MHz`.
- **Antenna adjust:** up to `12` ports (`0..11`), even (`0x55`, chain 0) vs odd (`0xaa`, chain 1), `<= 2` active per chain group.
- **MAC/RRM/AES constants:** `MAX_LINK_NUM = 2`, `MAX_RC_NUM = 2`, `E_PEER_SLOT_NUM = 15`, `MAX_END_POINT_NUM = 5`, `MAX_PEER_EP_NUM = 4`, `MAX_RELAY_NODE_NUM = 1`, `E_SECURE_AES`: `0 = AES_128`, `1 = AES_256`, `2 = AES_256_KEY_128`.

---

## 3. CP TDD mode-selection policies and `CP2` capability table

- **2024 CP:** distance-gated (`> 8 km` Mode 2 → 4 with 1 peer, `< 5 km` 4 → 2; Mode 8 `< 5 km` / `>= 10 km`).
- **2026 CP 4-policy dispatcher** (`get_policy`: G3 `0x6029c`, AU `0x60304`, `ubfx r0, r0, #0x19, #3`; slot 0 = Mode 0/RC, slot 1 = O4 video):
  - **Policy `0`:** fixed Mode 2 (`28.04 km`), connects.
  - **Policy `1`:** starts Mode 2, switches to Mode 4 (`38.74/40.97 km`) when `peer_count < 2 && work_mode != 1` (no distance gate), connects.
  - **Policy `2`:** fixed Mode 4 from 0 m — **does not connect** (O4 search/handshake requires Mode 2).
  - **Policy `3` (stock):** switches Mode 2 → Mode 4 when `bw <= 6` and 100 ms throughput **`< 5,920` (~5.9 Mbps)** for 10 ticks (+ 10 s cooldown `0x2710`).
- **`CP2` capability table device IDs** (`0x733d7454` AU `0x994→0x1534 B`, `0x733d74c8` G3 `0x97c→0x1584 B`, ARM LZ77 compressed):
  - `zv902` (G3): `0x8cc1` / `0x18cc1`
  - `zv300` (N3): `0xa8c1` / `0x1a8c1`
  - `za530_pro` (O4 Pro): `0xbc01` / `0x1bc01`
  - `za530_lite` (O4 Lite): `0xbe01` / `0x1be01`
  - RC: `0xe170` / `0x1cc0`; fallback: `0xffffffff`

---

## 4. USB multiplexer, liveview framing and DA telemetry

- **`BULKMT_V2` (`usb0bulk4`, 20 B header):** `{u32 rsv0, u32 ch_id, u32 hdr_len=0x14, u32 payload_len<=0x2fec (12,268 B), u32 rsv1}`, 200 ms send timeout.
- **Dump channel (12 B header):** `{u32 rsv, u32 msg_type (0x0101=data), u32 body_len<=0x2008 (8,200 B)}`, `+0x0c chunk_seq`.
- **O4 liveview `6D` slice header (`usb0video3` `EP 0x84`, 15 B):** `+0x00 = 0x6d` (also `0x4d`/`0x5d`), `+0x01` flags (`bit 0` is_iframe, `[7:6]` link_use), `+0x02 u32 frm_idx`, `+0x06 [19:0] payload_len (1..0x80000)`, `+0x0b` packed (`bit 0` eof, `[5:1]` slice_idx, `bit 7` slice_end, `bit 8` last_in_slice, `[15:9]` pkt_idx).
- **AP↔CP `0xFEEDFACE` local-cmd header (`IPC ch 11`):** `len = u16@+4 & 0xfff`, `type = bits[13:12]`, `cmd = u16@+6`, `route = (buf[5]&0x3f)>>4`, max `0x421 B`.
- **DA outer frame (`usb0bulk7` `EP 0x88` IN, `~140 KB/s`):** `55 cc 'K' 'W' <u32 len-8>` wrapping `{u16 magic, u16 len, u32 seq, ...}`:
  - `0x64f5` (CP, `0x14 B` header, type `0xe0b`)
  - `0x64f6` / `0x64f7` (L1C, `0x18 B` header; `0xb480` text / `0xb490` binary; 64 opcodes, no raw IQ)
  - `0x64f8` (DSP, `48 B`: RSSI/CSI reports with signed `i32` dBm-scaled metrics)

---

## 5. Cross-device Sparrow2 (`C5`) hardware matrix

| Feature | Goggles 3 (`zv902`) | Goggles N3 (`zv300`) | O4 Air Unit (`za530_lite`) | SDR 2 RX (`eagle4_dt501`) |
|---|---|---|---|---|
| Host platform | `e3t_zv902` | `e3t_zv300` | `e3t_za530` | `eagle4_dt501` |
| Observed fw / build | `01.00.1600` (`38460`) | `01.00.0900..1300` (`29024..32056`) | `01.00.0400` (`29696`) | `01.03.06.03` (`35728`) |
| Host RAM / active slot | — | 954 MiB | 1 GiB / slot 1 (A/B identical) | 2 GiB / slot 2 (A/B differ) |
| LK build | `P68JD_LOCAL` / `PAJ6T_LOCAL` | `P68JD_LOCAL` | `P4DKF_LOCAL` (`SPARROW2_ZA530_TEST`) | `P8J7L_LOCAL` (`SPARROW2_DT501`) |
| LK UART & RX | `/dev/ttyS1` (**interactive**) | `/dev/ttyS1` (**interactive**) | `/dev/ttyS5` (**output-only**) | `/dev/ttyS3` (**interactive**) |
| Reset / power / aux pin | `gpio0` / `sys=96`, `fem=99` | `gpio0` / `sys=96`, `fem=99` | `gpio1` / `sys=89`, `fem=2` | `gpio84` / `rf=6`, `usb_sw=113 (0)` |
| BootROM / LK USB (bus) | `2ca3:0040` / `18d1:d00d` (`1-1`) | `2ca3:0040` / `18d1:d00d` (`1-1`) | `2ca3:0040` / `2ca3:d00d` (`1-1`) | `2ca3:0040` / `18d1:d00d` (`1-1`, `-B 1`) |
| Booted AP USB | `2ca3:1020` (`2-1`) | `2ca3:1020` (`2-1`) | `2ca3:1020` (off on USB tether) | `2ca3:1020` (`2-1`) |
| `IM*H` flags / product ID | `0x00810000` | `0x00810000` | `0x00b10000` (`f32=0x1000000`) | `TBIE`, per-unit KEK |
| Stock host USB | `2ca3:0020` | `2ca3:0020` | `2ca3:0020` (`rndis,mass_storage,bulk,acm`) | `2ca3:0020` / UVC `2ca3:0023` |
| DUML `network:0` / `blackbox` | `0x1B` / `0x5D` | `0x1B` / `0x5D` | `0x07` / `0x1D` | air-side / `0x1D` |
| `07/64` personality switch | Present | Absent | Absent (`07/60..6F` silent) | Absent |
| `19/31` `dji_blackbox` | Filtered on `38460` | Closed in `1000+` | Unfiltered on `29696` (`src=0x0A`) | `e8` pre-activation (`sel_services`) |
| ADB activation | `07/64` → `acm,adb` | `19/31` → `boot-adb.sh` (`0900`) | `service.adb.root=1` + `sys.usb.config` (`rndis,mass_storage,bulk,acm,adb`) | Stock UVC touchscreen mode → `2ca3:0023` (`uvc,uac1,adb`) |
| SELinux & `/dev/mem` | Available on tested builds (`0x17b6648`) | `EPERM` (use `/dev/fmem`) | Available (`CONFIG_KALLSYMS_ALL=n`, `selinux_state` phys `0x11c5998`) | `STRICT_DEVMEM` (reserved RAM blocked; `sig_enforce=Y`) |
