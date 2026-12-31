# N3 (ZV300) update by DJI Assistant 2: the USB exchange, measured

| | |
|---|---|
| **Model** | DJI Goggles N3 (`ZV300`), one unit |
| **Builds** | flashed to `01.00.0900` and, from there, to `01.00.1500` |
| **Date** | 2026-12-30 |
| **Surface** | USB interface 4, vendor bulk EP `0x04`/`0x85` (DUML) |
| **Method** | Host-side log of every USB transfer, taken by the bridge of the [Linux guide](../../docs/guides/dji-assistant-2-linux.md): time, direction, size, first 48 bytes and DUML headers |
| **Status** | ✅ live, two updates; not repeated on a second unit |

The logs are not published: they hold the unit's serial number. The verbs match the
[Integra upgrade walk](zv901-integra-upgrade-walk.md), which documents their payloads.

## Sequence

The host is `0x2A`, the update service `0xBC`, the command set `0x00`.

1. `0x83` with payload `04`: enter.
2. `0x84`: negotiate. Its size field is the sum of the three files.
3. FileTrans `0x2A` for each file: op 1 announce (size, name), op 4 data, op 3 MD5.
   The order is `zv300.cfg.sig`, the `2805` system module, the `1403` module.
4. `0x85` twice, 2 s apart: finish.
5. The goggles push `0x42` about once a second. They disconnect for the restart into the new
   slot, come back, and go on pushing `0x42` until the update is complete.

## Files and transfer

| | to `01.00.0900` | to `01.00.1500` |
|---|---|---|
| `zv300.cfg.sig` | 3,360 B | 3,360 B |
| `2805` module version | `10.00.59.41` | `10.00.69.07` |
| `2805` size | 222,053,376 B | 241,598,112 B |
| `2805` MD5, as announced by the host | `72222ff623eaeff4cd119d7d99f341f6` | `824f5ee6458b90e0ffdddf562dda15b1` |
| `1403` module (`48.00.07.47`) | 88,128 B, MD5 `7ff6a34511634358aff7604dec90db7c` | the same |
| Data chunks of the `2805` module (size / 980) | 226,586 | 246,529 |
| USB writes of 2,048 B that carry FileTrans | 110,298 | 119,980 |
| Upload, enter to first finish | 37 s | 43 s |
| Enter to 100 % | 121 s | 131 s |

- A data frame is 998 B: 980 B of data, a 5 B op and index, and 13 B of DUML framing. The
  host packs the frames back to back into 2,048 B writes, so frames cross write boundaries.
- `01.00.1500` is newer than the [firmware matrix](../firmware/zv300-firmware-matrix.md), which
  ends at `1300`. The unit reports build `41539` on it. The package itself was not archived
  or hashed here: the values above are what the host announced for the sealed module.

## Acknowledgement and recovery

The goggles do not acknowledge every chunk. They send about 350 to 400 `0x2A` replies per
update, with the index of the last chunk received. A longer reply names a gap: first
missing index and count.

One such gap occurred. The bridge's filter for upgrade commands took bytes inside the
firmware data for a DUML header and dropped one 2,048 B write. 135 ms later the goggles
reported 3 chunks missing from index 163,328. The host sent exactly those again, the MD5 step
passed and the update succeeded.

## Progress

`0x42` carries a stage and a percentage in its first two payload bytes. Both updates
showed the same course:

| Payload | When |
|---|---|
| `03 03` to `03 06` | after the finish, in steps |
| `03 2d` (45 %) | first value after the restart |
| `03 57` or `03 64` (87 %, 100 %) | about 8 to 9 s later |
| `04 01` | the update is complete |

The jump from 45 % to 100 % in the app is therefore the goggles' own count. `0x82` is not a
progress query: the host sends it once a second from connect to disconnect, and all 754
replies in the two logs begin with the same 37 bytes (the log's limit), starting with `ZV30`.

## Not observed

- `0x07` to `0x0B` as commands. The one match was the false one described above.
- FTP or RNDIS traffic was not captured; every byte of the three files went over USB bulk.
