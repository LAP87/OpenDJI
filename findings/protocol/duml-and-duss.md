# DUML v1, DUSS Routing, `duss_event_shell` & USB Composition

Reference protocol architecture for DJI Goggles N3 (`ZV300`) and Goggles 3 (`ZV902`), derived from live captures and `libduml_frwk.so` / `dji.json`.

---

## 1. DUML v1 Framing & Multiprotocol Demux ✅

Validated against live N3/G3 replies and unit-tested in [`tools/duml/duml/frame.py`](../../tools/duml/duml/frame.py):

```text
[0]      0x55                  Sync byte
[1..2]   length (u16 LE)       byte1 | ((byte2 & 0x03) << 8) — full frame len (incl. sync + CRC16)
                               byte2 bits 2..7 = version nibble (V1 = 0x04)
[3]      crc8                  over bytes[0:3] (seed 0x77, reflected poly 0x8c)
[4]      sender   (pack-id)    8-bit packed address
[5]      receiver (pack-id)    8-bit packed address
[6..7]   seq      (u16 LE)     sequence number
[8]      cmd_type (1 byte!)    0x40=REQ_ACK, 0xC0=RSP, 0x42=NO_ACK, 0xC2=NO_ACK_RSP, 0x00=PUSH
[9]      cmd_set
[10]     cmd_id
[11..]   payload               optional; if (cmd_type & 0x0f) == 3, XOR-encrypted with seq
[..]     crc16    (u16 LE)    over all preceding bytes (seed 0x3692, reflected poly 0x8408)
```

- **Max frame length:** `1023 B` (V1 cap).
- **Multiprotocol byte-stream demux (`libduml_frwk.so`):** The stream parser accepts `0x55` (DUML v1), `0x5a` (Apple MFi **iAP2**, 9 B header + `Iap2_CalChecksum`), `AA 55` (**CAN** frames via `mb_can_channel_recv`), and `0xff` (escape).

---

## 2. DUSS Addressing & `mb_route_table` ✅

From `logiid2packid()` (`libduml_frwk.so @ 0x1069d0`) and `dji.json`:
- **`host-id` (`logiid`, 16-bit):** `(machine << 8) | service_index` (e.g., `0x1c05`).
- **`pack-id` (8-bit DUML address):** `((index & 7) << 5) | (machine & 0x1f)`
- **Inverse:** `host_id = ((packid >> 5) & 7) | ((packid & 0x1f) << 8)`
- **DUSS event struct (`0x14 B` header):** `msg_id = (cmd_set << 16) | cmd_id` (`+0x00`), `machine` (`+0x04`), `host` (`+0x06`), `attr` (`+0x08`), `seq` (`+0x0c`), `msg_len` (`+0x10`), `payload` (`+0x14`). Internal MB packets add a `0x18 B` header with magic `0xdead1221`.

### Service Map (N3 `ZV300`)

| Service | Machine | Index | `host-id` | `pack-id` | Live `00/01` Reply |
|---|---|---:|---|---|---|
| `glass_service` (`dji_glasses`) | `0x1c` | 0 | `0x1c00` | `0x1c` | `WM150 GL` |
| `system_service` (`dji_sys`) | `0x1c` | 1 | `0x1c01` | `0x3c` | `zv300 gl Ver.02` |
| `amt_service` (`dji_amt`) | `0x1c` | 2 | `0x1c02` | `0x5c` | `e0` |
| `upgrade_agent` (`dji_agent`) | `0x1c` | 3 | `0x1c03` | `0x7c` | Silent |
| `sec_service` (`dji_sec`) | `0x1c` | 4 | `0x1c04` | `0x9c` | Zeros |
| `upgrade_service` (`dji_upgrade`) | `0x1c` | 5 | `0x1c05` | `0xbc` | `zv300 gl Ver.02` |
| `hdvt_gnd` (Sparrow2 die) | `0x0e` | 0 | `0x0e00` | `0x0e` | `zv300_gls rc Ver` |
| `gfsk_agent` (`dji_gfsk_agent`) | `0x0e` | 3 | `0x0e03` | `0x6e` | `00/01` |
| `sdrs_agent` (`dji_sdrs_agent`) | `0x0e` | 4 | `0x0e04` | `0x8e` | Full param table (`06/76,79`, `03/*`) |
| `wlm` (`dji_wlm`) | `0x0e` | 7 | `0x0e07` | `0xee` | Uses `0x51xx` |

Live mailboxes on `/proc/net/unix`: `@/duss/mb/0x0`, `0x1c00`–`0x1c07`, `0x1d02`, `0x1f00`, `0x500`, `0xe03`, `0xe04`, `0xe07`, `0x1704`.

---

## 3. `duss_event_shell` (`00/89` → `00/8a`) & `dji_mb_ctrl` ✅

`duss_event_create_dynamic_cmd_tbl` (`libduml_frwk.so @ 0x29dd40`) exposes `00/89` (`duss_event_shell @ 0x2a2570`) directly over USB DUML from PC (`0x2a`) on AP hosts (`0xbc -> 0x1c05`, `0x3c -> 0x1c01`, `0x8e -> 0x0e04`). Asynchronous output arrives as `00/8a` push frames:
- **Subcommands:** `dump`, `stat --show|--reset`, `capture`, `log`, `ping`, `route_control`, and `msg_send host_id=<hex> cmd_set=<hex> cmd_id=<hex> [data=<hex>]`.
- **Why local `dji_mb_ctrl` returns `-1002` / flock errors:** `dji_mb_ctrl` requires `/tmp/dji_mb_ctrl_0x<logiid>.flock` (denied in `su:s0`) and a valid route key `-g` in `dji.json` (`-1007` = no route, `-1002` = timeout).
- **`duss_event_log_control` (`0x2a90e0`):** `subcmd 0/8` sets global log level, `1/2` steps debug level across 140 modules (`0x8c` = ALL), `3/4` sets/reads per-module level.

---

## 4. USB Composition (`setup_usb.sh`) & AOA / GUI `0x53`

- **External USB `2ca3:0020` (N3 & G3 stock PC mode):** `IF0` RNDIS control, `IF1` RNDIS data (`192.168.60.2`), `IF2` Mass Storage, **`IF4` vendor-bulk (`ff/43/01`, `EP 0x04` OUT / `0x85` IN — the DUML pipe)**.
- **`setup_usb.sh` branching:** Controlled by kernel cmdline (`mp_state=production`, `secure_debug=0`) and `/data/wifi_factory` — `persist.sys.usb.config` is a factory default (`prop.default`), not the runtime carrier.
- **AOA & GUI `0x53` (2026-11-04/05):** `cmd_set 0x53` exposes the 52-node GUI accessibility tree (`0x53/00` root read), and action requests return `0x00`, but state changes are ignored in unprivileged PC/AOA mode.


---

## 8. ZV901 (Integra) live route-table dump ✅

Live session on a rooted Integra `01.11.0000` (2026-12-24, own unit,
read-only): `duss_event_shell` reachable over USB IF4 as on N3/G3.
`00/89` payload `dump` (raw ASCII, no length byte) to host `0x3C`
(`dji_sys`) → ack `[00 00]+"dump started"` → route table streamed on
`00/8a`, ack `0x00`, same seq, 8 chunks / 5,804 B → 91 rows, 44 enabled,
machines `0x03 0x04 0x06 0x08 0x09 0x0a 0x0b 0x0c 0x0d 0x0e 0x0f 0x11
0x17 0x19 0x1c 0x1d 0x1e`. Same table format as the N3/G3 dumps
(`enabled | machine:index | key | counter | bytes` per row).

Enabled routes (the `dis` rows and the `0x1c00/0x1c01` absence are part
of the data — `dji_sys`'s own client view does not list its own
`0x1c00/0x1c01` pair):

| `host-id` | machine | index | Enabled | Known role |
|---|---|---|---|---|
| `0x0305` | `0x03` | `0x05` | yes | — |
| `0x0306` | `0x03` | `0x06` | yes | — |
| `0x0401` | `0x04` | `0x01` | yes | — |
| `0x0402` | `0x04` | `0x02` | yes | — |
| `0x0403` | `0x04` | `0x03` | yes | — |
| `0x0605` | `0x06` | `0x05` | yes | — |
| `0x0801` | `0x08` | `0x01` | yes | — |
| `0x0802` | `0x08` | `0x02` | yes | — |
| `0x0803` | `0x08` | `0x03` | yes | — |
| `0x0804` | `0x08` | `0x04` | yes | — |
| `0x0806` | `0x08` | `0x06` | yes | — |
| `0x0807` | `0x08` | `0x07` | yes | — |
| `0x0901` | `0x09` | `0x01` | yes | — |
| `0x0905` | `0x09` | `0x05` | yes | — |
| `0x0907` | `0x09` | `0x07` | yes | — |
| `0x0a01` | `0x0a` | `0x01` | yes | — |
| `0x0a02` | `0x0a` | `0x02` | yes | — |
| `0x0a03` | `0x0a` | `0x03` | yes | — |
| `0x0b01` | `0x0b` | `0x01` | no | — |
| `0x0c01` | `0x0c` | `0x01` | yes | — |
| `0x0c02` | `0x0c` | `0x02` | yes | — |
| `0x0c03` | `0x0c` | `0x03` | yes | — |
| `0x0d01` | `0x0d` | `0x01` | yes | — |
| `0x0d05` | `0x0d` | `0x05` | yes | — |
| `0x0e01` | `0x0e` | `0x01` | yes | — |
| `0x0e02` | `0x0e` | `0x02` | yes | — |
| `0x0e04` | `0x0e` | `0x04` | yes | `sdrs_agent` host (per N3/G3 map) |
| `0x0e06` | `0x0e` | `0x06` | yes | — |
| `0x0e07` | `0x0e` | `0x07` | yes | `wlm` host (per N3/G3 map) |
| `0x0f01` | `0x0f` | `0x01` | yes | — |
| `0x0f02` | `0x0f` | `0x02` | yes | — |
| `0x0f03` | `0x0f` | `0x03` | yes | — |
| `0x1103` | `0x11` | `0x03` | yes | — |
| `0x1704` | `0x17` | `0x04` | yes | mb-bus abstract socket set |
| `0x1902` | `0x19` | `0x02` | yes | mb-bus abstract socket set |
| `0x1c02` | `0x1c` | `0x02` | yes | — |
| `0x1c03` | `0x1c` | `0x03` | yes | CPLD `com_prama1` target |
| `0x1c04` | `0x1c` | `0x04` | yes | — |
| `0x1c05` | `0x1c` | `0x05` | yes | upgrade center (`dji_upgrade`, `0xBC`) |
| `0x1c06` | `0x1c` | `0x06` | yes | — |
| `0x1c07` | `0x1c` | `0x07` | yes | — |
| `0x1c42` | `0x1c` | `0x42` | yes | — |
| `0x1d02` | `0x1d` | `0x02` | yes | mb-bus abstract socket set |
| `0x1d07` | `0x1d` | `0x07` | yes | — |
| `0x1e07` | `0x1e` | `0x07` | yes | mb-bus abstract socket set |

Cross-check vs the unit's `/system/etc/upgrade.json` (pulled read-only):
`0x1c05` (upgrade center), `0x1c03` (CPLD `com_prama1` target), and the
peer set `0x0200`/`0x0a01` (app/pc, wire-side, not mb-bus rows) match;
`0x1c01` (version provider) is absent from this host's table — the
eagle `get_version` wait that keys the walk's module-stage timeout
queries `0x1c01` over `duss_event_send_sync`, so the version-provider
route lives on other clients' tables, not on `dji_sys`'s own view (a
cross-host `dump` comparison point).

The two N3/G3 quirks carry over: bare `ping`/`stat` return usage, and
`route_control` only enables/disables existing rows. `dump` remains the
read-back verb. Raw capture kept off-repo (frame metadata, may contain
device-specific data).
