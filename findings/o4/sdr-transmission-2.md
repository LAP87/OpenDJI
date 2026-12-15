# SDR Transmission 2 (`DST-2501`)

The **DJI SDR Transmission 2** link: how a host controls a camera through it, the DUML
command set that works, and what the product is (and is not) relative to an O4 air unit.

Source: `cherrywalter/osmo4p-sdr2-rc-bridge` (2026-12-11), an ESP32-S3 bridge that presents
itself to the SDR 2 receiver as an Android phone and drives an Osmo Pocket 4 Pro gimbal over
the link. ⚠️ third-party live, **on a Pocket 4 Pro — not on an O4 air unit**.

---

## 1. What the product is

| Item | Value |
|---|---|
| Product | DJI SDR Transmission 2, TX + RX pair |
| FCC ID | `2ANDR-DST2501` |
| RF contract vs O4 | adds 2.4 GHz, two DFS bands and four antenna ports on top of the O4 air-unit silicon |
| Relation to O4 | same SoC/board family; **not** the same RF contract |

The FCC cross-check matters: the "SDR Transmission 2 is an O4 air unit inside" claim is
about the SoC/board, not the radio. Do not use DST-2 RF tables as O4 truth; use the O4
filings (`SS3-DF3L290424`, `SS3-DF3P290424`) for that.

## 2. Topology

```text
camera ──USB-C── SDR2 TX ))) DJI link ((( SDR2 RX ──HDMI── monitor
                                        └──USB-C (lower port)── bridge (ESP32-S3)
                                                                  └──SBUS── RC receiver
```

- The camera talks to the TX over USB-C; the picture and the control channel share the link.
- The bridge plugs into the RX's **lower** USB-C port and is powered from it.
- No Wi-Fi or Bluetooth to the camera is used. The bridge only presents itself as an
  Android phone to the RX.

## 3. USB path (AOA)

The bridge enumerates as an Android Open Accessory device, which is how the RX expects a
phone.

| Stage | ID / request |
|---|---|
| Phone mode | `18d1:4ee1` |
| Accessory mode | `18d1:2d00` |
| AOA version query | control `0xC0`, request `51` (returns 2) |
| AOA strings | control `0x40`, request `52`, index 0–5 |
| AOA start | control `0x40`, request `53` |
| Bulk IN/OUT | accessory endpoints after `set_configuration()` |

String slots are: manufacturer, model, description, version, URI, serial.

This is the same AOA pattern we use on the goggles' PC-mode path
([`../protocol/otg-host-and-field-control.md`](../protocol/otg-host-and-field-control.md)),
which is why the bridge can be prototyped with our host-side tooling.

## 4. DUML over the link

Frames are ordinary DUML v1. `tools/parse_raw.py` recovers them from a raw capture that
wraps them in an outer record:

```text
outer:  55 CC | channel u16 | length u32 LE | payload
channel 0x57 0x49 = DUML control
channel 0x57 0x4A = video + audio
```

Inside, the DUML frame is the usual `55 | len | ver | crc8 | src | dst | seq | flags | set |
id | payload | crc16`, with CRC-8 seed `0x77` / poly `0x8C` and CRC-16 seed `0x3692` /
poly `0x8408` — the same pair as our lexicon.

### 4.1 Receivers

| Constant | pack-id | Target |
|---|---|---|
| `kRxCamera` | `0x01` | camera |
| `kRxGimbal` | `0x04` | gimbal (`(0 << 5) \| 4`) |
| `kRxGimbalInit` | `0x03` | gimbal init type |
| `kRxWifi` | `0x07` | Wi-Fi / pairing service |
| `kRxLiveViewPocket` | `0x08` | live view |
| `kRx1C` | `0x1C` | `0x1C` service |
| `kRxDm368Presence` | `0x28` | DM368 presence |
| `kRxDm368DeviceInfo` | `0x48` | DM368 device info |
| `kRxSession` | `0xF0` | session |

`0x28` and `0x48` are the same two pack-ids the O4 air router uses for presence and device
info (attack plan §3), which follows from `packid = ((index & 7) << 5) | (machine & 0x1f)`.

### 4.2 Command set

| `cmd_set` | `cmd_id` | Receiver | Payload | Function |
|---|---|---|---|---|
| `0x00` | `0x2B` | `0xF0` | `04 00` | session wake |
| `0x00` | `0x2B` | `0xF0` | `01 01` | session keepalive |
| `0x07` | `0x45` | `0x07` | string, string | set pairing identifier + PIN |
| `0x07` | `0x46` | `0x07` | `00` | pairing approval ack |
| `0x07` | `0x07` | `0x07` | — | get Wi-Fi SSID |
| `0x07` | `0x0E` | `0x07` | — | get Wi-Fi password |
| `0x53` | `0x10` | `0x1C` | `00 00 00 00` | `wake5310` |
| `0x00` | `0x81` | `0x48` | 62-byte `\0APP…` block | app device info |
| `0x00` | `0x88` | `0x28` | `17 00 46 23 7C 41 50 50 …` | app presence |
| `0x03` | `0xDA` | `0x03` | `05 FF FF FF FF` | gimbal init |
| `0x09` | `0xA8` | `0x08` | `00 04 02 …` | live-view enable |
| `0x04` | `0x01` | `0x04` | 10 B, two u16 axes | gimbal stick (notify, no ack) |
| `0x04` | `0x14` | `0x04` | yaw i16, pitch i16, `04`, time | timed move by angle |
| `0x04` | `0x4C` | `0x04` | `FE 08` | recenter |
| `0x04` | `0x4C` | `0x04` | `FE 09` | flip 180° |
| `0x04` | `0x4C` | `0x04` | `02 08` | Follow / Tilt-Lock family |
| `0x04` | `0x4C` | `0x04` | `01 08` | FPV |
| `0x04` | `0x4C` | `0x04` | `00 08` | direction lock |
| `0x04` | `0x50` | `0x04` | `00 04 01 <lock>` | set tilt lock |
| `0x04` | `0x50` | `0x04` | `00 05 01 <speed>` | set gimbal speed (0 fast … 2 slow) |
| `0x04` | `0x50` | `0x04` | `01 04 05` | get tilt-lock + speed |
| `0x02` | `0xB8` | `0x01` | `01 <0x47+speed> <in> 00` | zoom rate, speed 1–7 |
| `0x02` | `0xB8` | `0x01` | `FF 00 00 00` | zoom stop |
| `0x02` | `0xB8` | `0x01` | `0A 4E <lens u16>` | zoom to lens position (`217` = 1×, `651` = 3×) |
| `0x02` | `0x02` | `0x01` | `00` / `01` | record stop / start |
| `0x02` | `0xA6` | `0x01` | id + 4 × float32 | ActiveTrack start |
| `0x02` | `0xA6` | `0x01` | 21 × `00` | ActiveTrack stop |
| `0x02` | `0xA5` | `0x01` | `00` | ActiveTrack state query |
| `0x02` | `0x80` | `0x01` | ≥ 31 B | record/track state notification |
| `0x02` | `0x89` | `0x01` | ≥ 23 B | gimbal telemetry notification |

Machine-readable copy: [`data/sdr2-duml-commands.csv`](data/sdr2-duml-commands.csv).

### 4.3 Gimbal stick encoding

| Constant | Value |
|---|---|
| Centre | `1024` |
| Travel | `550` |
| Min | `474` |
| Max | `1574` |

Out-of-range values are **dropped** by the camera, not clamped — clamp on the host before
sending. Axis 0 is tilt (up = max), axis 1 is pan (right = max).

### 4.4 UDP transport wrapper

The link also carries a UDP wrapper used by the phone app:

```text
u16le 0x8000 | total_len
u16le session
u16le seq
u8    packet type
u8    XOR of the previous 7 bytes
```

Packet types: `0x00` handshake, `0x01` telemetry, `0x02` video, `0x03` acked data,
`0x04` ack, `0x05` command.

## 5. Observed behaviour and limits

| Item | Observation |
|---|---|
| Gimbal command pacing | stick stream 25–100 Hz; everything else queued |
| Telemetry latency | angle, zoom and record state arrive ~5 s late (video backlog); controls are not delayed |
| Direction lock | camera disables "Lock Camera Direction" while an SDR 2 is connected, even without the bridge |
| ActiveTrack | start needs a box (centre + size, 0–1); query returns `00 01 00 00` tracking, `00 00 00 00` idle |
| Record | two commands, not a toggle; state is reported in `02/80` |
| Zoom | rejected in D-Log2; jump-to-lens passes through intermediate values |
| First camera report | can take up to ~3 minutes after plug-in; reason unknown |
| Fast movement | angle commands (`04/14`) reach ~360 °/s; stick commands cannot |

## 6. What transfers to O4, and what does not

**Transfers:**

- DUML framing, AOA enumeration, the session/wake/keepalive pattern, and the
  `0x02/0x80`-style notification channels.
- The pack-id math and the `0x28`/`0x48` presence/device-info addresses.
- The raw-capture outer framing (`55 CC`, channel `0x5749` / `0x574A`) as a way to record a
  link.

**Does not transfer:**

- Gimbal/camera command IDs are Pocket-class commands. An O4 air unit does not have a
  gimbal and its camera control lives elsewhere.
- The 5 s telemetry lag and the direction-lock restriction are product behaviour of the
  SDR 2 + Pocket combination.
- The RF contract: DST-2501 adds 2.4 GHz, DFS and four antenna ports; O4 does not have them.

## 7. Open questions

- Does the RX expose the same DUML surface when the far end is an O4 air unit instead of a
  Pocket?
- Is `0x04/0x14` (timed angle move) accepted by an air-unit camera?
- Can the AOA path be used to reach the O4 air unit's `19/31` blackbox handler through the
  link, bypassing the USB-C setup port?
