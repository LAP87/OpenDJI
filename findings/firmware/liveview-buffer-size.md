# Liveview MDC `buffer_size` across N3 firmware (`01.00.0112`–`01.00.1300`)

**Status: ⚠️ static binary evidence for all 10 N3 builds, one logged N3 `01.00.0900`
observation quoted in tinkerglass commit `402af3fe`, no live N3 receiver test yet.**
G3/G2 checked as cross-reference (G3 static + live YUV-channel log; G2 static only).

Question: what value does the Goggles N3 media server register for the liveview media
data channel's `mdc_channel_attr_t.buffer_size`, for every N3 firmware version — and
does the N3 `456` in tinkerglass commit `402af3fe` apply to the other N3 builds too?

**Short answer:** **yes — all ten N3 builds (`0112`–`1300`) register `buffer_size = 456`
for the encoded liveview channel `zv900_app_liveview_chn`**, whose sender is
`OMX.dji.iv_renderer.avc.mdc_sender`. The sender value is fixed by the component name,
not by any firmware JSON setting, and the relevant binary code and `.rodata` are
identical across all ten N3 builds. The N3 `liveview_clean` channels use
`OMX.dji.iv_renderer.yuv.mdc_sender` and register **816**, so leaving
`liveview_clean` at 816 is correct. `dcam.mdc_sender` registers **856**.

---

## 1. What the number is — and what it is not

This write-up is about the `buffer_size` field in the sender's MDC channel registration
(`mdc_channel_attr_t`, passed to `mdc_sender_configure_channel`), as logged by
`OMXMdcSenderSink::updateChlCfg`:

```text
OMXMdcSenderSink: [GraphN] updateChlCfg:381 **periodic:10,buf_type:1,
    buf_size:<VALUE>,buf_size2:16384,max_buf_cnt:4,async_rcv:1
```

It is **not**:

- the 512 KiB ring buffer in our `app-liveview-tap` / Screen Cast code (`APPLV_RING_SIZE`);
- the YUV frame framebuffer or encoded H.264/HEVC bitrate buffer;
- `libOmxVC8000Enc`'s `0x1fa400` / 2,073,600-byte buffer;
- `portDef.bufferCount` (6 in `app_liveview_pipe.json`);
- `mdc_channel_attr_t.buffer_size2` (16,384 in the sender defaults, or `3,317,760` in
  `OMXMdcSource`—different object/side);
- the `"type": 0` in the pipeline URL. That is the **channel type** attribute, not the
  component/allocator type. The URL's `type` is copied into the channel-attr `type`
  field; the sender's component name selects the allocator and therefore `buffer_size`.

`buffer_size` is the value the **sender** registers for the channel. A receiver's
registration field of the same name is what tinkerglass's `liveview` block matches.

---

## 2. How `libOmxMdcSenderSink.so` computes `buffer_size`

Decompilation and disassembly of the N3 `01.00.0900` library
(`artifacts/zv300-0900/root/lib64/libOmxMdcSenderSink.so`,
`artifacts/zv300-0900/decomp-rest/libOmxMdcSenderSink.so.c`) show two paths that agree:

### 2.1 Constructor: component name selects the allocator and the default

In `dji::MdcSenderSink::MdcSenderSink(char const*)` at `0x10a1e0` (decomp lines 487–506,
612–622), the component name is compared with `strncmp`:

| Component name | Allocator type (`this+0x3a4`) | Allocator | `buffer_size` set by constructor | `buffer_size2` |
|---|---:|---|---:|---:|
| `OMX.dji.iv_renderer.yuv.mdc_sender` | 0 | `FrameAllocator` | **816** (`0x330`) | 16,384 |
| `OMX.dji.iv_renderer.avc.mdc_sender` | 1 | `StreamAllocator` | **456** (`0x1c8`) | 16,384 |
| `OMX.dji.iv_renderer.hevc.mdc_sender` | 1 | `StreamAllocator` | **456** (`0x1c8`) | 16,384 |
| `OMX.dji.iv_renderer.dcam.mdc_sender` | 2 | `MtContainerAllocator` | **856** (`0x358`) | 16,384 |

The other channel-attribute defaults come from `.rodata`:

- `0x105160`: `buffer_size = 816`, `buffer_size2 = 16384`
- `0x105170`: `channel_id = 0`, `priority = 2`
- `0x105178`: `periodic = 10`, `buffer_type = 1`
- `max_buffer_count = 4`, `async_receive = 1`

For allocator types 1 and 2 the constructor overwrites `buffer_size` (and the staging
copy at `+0x380`) with `0x1c8` (456) or `0x358` (856), respectively. Type 0 keeps the
816 default.

### 2.2 `updateChlCfg` has no `buffer_size` JSON key

In `dji::MdcSenderSink::updateChlCfg(std::string const&)` at `0x10b830` (decomp lines
1682–2760), the JSON parser reads:

`type`, `name`, `device`, `channel_id`, `priority`, `periodic`, `buffer_type`,
`buffer_size2`, `max_buffer_count`, `async_receive`, `container_enable`,
`pcd_original_lla_enable`, `ned_pos_info_enable`, `dfb_format_check`.

**There is no `buffer_size` key.** A strings scan of the library finds only
`buffer_size2` and the log format's `buf_size`. The only place the code writes
`buffer_size` from a table is keyed by the component/allocator type, at
`0x1076d8` = `{816, 456, 856}` (decomp lines 2324–2325), and the final config publish
copies the constructor default from `+0x380` into the live attribute at `+0x2b8`
(decomp line 2681). Both paths therefore yield the same per-component value.

Consequence: **any `OMX.dji.iv_renderer.avc.mdc_sender` instance on N3 registers
`buffer_size = 456`, regardless of the JSON config and regardless of firmware
version.**

### 2.3 Which N3 channel is the liveview stream?

`/system/etc/app_liveview_pipe.json` is identical in all ten N3 builds (2,248 bytes,
SHA-256 `750b1287…de174e`). Its sink node is:

```json
{
  "name": "OMX.dji.iv_renderer.avc.mdc_sender",
  "role": "sink",
  "parameter": {
    "url": "{\"channel_id\":1,\"device\":\"local_mdc\",\"name\":\"zv900_app_liveview_chn\",\"type\":0}"
  }
}
```

The N3's `recorder_cfg.json` `RecordStreamSink` also names
`"Name": "OMX.dji.iv_renderer.avc.mdc_sender"` (N3 has
`implement_in_rec_module=true`; G3 uses `app_liveview_pipe.json` /
`app_vst_liveview_pipe.json` with the same sink component). Whichever N3 path starts
the encoded channel, the sender component is the AVC sender → **456**.

The other N3 MDC channels are different senders:

| N3 channel | Sender component in config | `buffer_size` |
|---|---|---:|
| `zv900_app_liveview_chn` (encoded liveview, phone share) | `OMX.dji.iv_renderer.avc.mdc_sender` (`app_liveview_pipe.json` / `recorder_cfg.json` `RecStreamSink`) | **456** |
| `zv900_liveview_lcdc_chn` (LCDC writeback) | `OMX.dji.iv_renderer.yuv.mdc_sender` (`lcdcwb_pipe.json`; URL set at runtime) | **816** |
| `zv900_liveview_pigeon_chn`, `secondary_liveview_chn` | `OMX.dji.iv_renderer.yuv.mdc_sender` (`latency_first_lvpipe.json`, `secondary_liveview_pipe.json`) | **816** |
| `dcam` container sender | `OMX.dji.iv_renderer.dcam.mdc_sender` | **856** |

---

## 3. N3 firmware matrix (`01.00.0112`–`01.00.1300`)

All paths below are local extraction evidence from the archive trees. `0112`–`1000`
come from the public plaintext OTA trees described in
[`zv300-firmware-matrix.md`](zv300-firmware-matrix.md); `1100` and `1300` come from the
on-device `dji_fw_verify` plaintext extraction of 2026-12-24 under
`.opendji-safe/zv300/plaintext/01.00.{1100,1300}/extracted/slot2/system`
(plaintext OTA MD5s `db2407541af51501c5704a9d31290174` for `1100` and
`c98c86efdfee4925e632cef4846cabaa` for `1300`, matching their `zv300.cfg.sig`
`md5_unsign` values; see the companion `OpenDJI-n3-1100-1300` worktree finding
`zv300-1100-1300-plaintext.md`).

### 3.1 File identities

`libOmxMdcSenderSink.so` is 108,824 bytes in every build. There are two file hashes,
but their `.text` and `.rodata` sections are byte-identical:

- `.text` SHA-256 (both file hashes): `4398c0bc7f9bd05e401273a41a760d5cb6f135153d2b14afc79fb8f9f3f42b8d`
- `.rodata` SHA-256 (both file hashes): `77274087eccbf1696947132cac6ab5b7cc21fd6f5c4788ee5c9febb73b4804e2`
- constructor and `updateChlCfg` disassembly are identical between the two hashes.

| N3 version | `libOmxMdcSenderSink.so` SHA-256 | `app_liveview_pipe.json` SHA-256 |
|---|---|---|
| `01.00.0112` | `c84428e5cede35c099cf8e92adcebfd15c6ace6f6fa786f2fcf3937310dfc4dd` | `750b12872eb24a244522286be5a7e10b2f2702deba093e190c100387b1de174e` |
| `01.00.0200` | `c84428e5cede35c099cf8e92adcebfd15c6ace6f6fa786f2fcf3937310dfc4dd` | `750b12872eb24a244522286be5a7e10b2f2702deba093e190c100387b1de174e` |
| `01.00.0300` | `c84428e5cede35c099cf8e92adcebfd15c6ace6f6fa786f2fcf3937310dfc4dd` | `750b12872eb24a244522286be5a7e10b2f2702deba093e190c100387b1de174e` |
| `01.00.0400` | `c84428e5cede35c099cf8e92adcebfd15c6ace6f6fa786f2fcf3937310dfc4dd` | `750b12872eb24a244522286be5a7e10b2f2702deba093e190c100387b1de174e` |
| `01.00.0500` | `c84428e5cede35c099cf8e92adcebfd15c6ace6f6fa786f2fcf3937310dfc4dd` | `750b12872eb24a244522286be5a7e10b2f2702deba093e190c100387b1de174e` |
| `01.00.0600` | `c84428e5cede35c099cf8e92adcebfd15c6ace6f6fa786f2fcf3937310dfc4dd` | `750b12872eb24a244522286be5a7e10b2f2702deba093e190c100387b1de174e` |
| `01.00.0900` | `9b830437a63d95d356a8e26321975c79d55e3545b18321dc45aaed43f207295a` | `750b12872eb24a244522286be5a7e10b2f2702deba093e190c100387b1de174e` |
| `01.00.1000` | `9b830437a63d95d356a8e26321975c79d55e3545b18321dc45aaed43f207295a` | `750b12872eb24a244522286be5a7e10b2f2702deba093e190c100387b1de174e` |
| `01.00.1100` | `9b830437a63d95d356a8e26321975c79d55e3545b18321dc45aaed43f207295a` | `750b12872eb24a244522286be5a7e10b2f2702deba093e190c100387b1de174e` |
| `01.00.1300` | `9b830437a63d95d356a8e26321975c79d55e3545b18321dc45aaed43f207295a` | `750b12872eb24a244522286be5a7e10b2f2702deba093e190c100387b1de174e` |

`app_liveview_pipe.json` is 2,248 bytes in every row. It contains `bufferCount: 6` and
1920×1080 dimensions for source/encoder ports, and **no `buffer_size` key**.

### 3.2 Derived sender values

| N3 version | `zv900_app_liveview_chn` (`avc.mdc_sender`) | YUV senders (`yuv.mdc_sender`) | `dcam.mdc_sender` | Evidence |
|---|---:|---:|---:|---|
| `01.00.0112` | **456** | 816 | 856 | static binary |
| `01.00.0200` | **456** | 816 | 856 | static binary |
| `01.00.0300` | **456** | 816 | 856 | static binary |
| `01.00.0400` | **456** | 816 | 856 | static binary |
| `01.00.0500` | **456** | 816 | 856 | static binary |
| `01.00.0600` | **456** | 816 | 856 | static binary |
| `01.00.0900` | **456** | 816 | 856 | static binary **and logged** `456` per tinkerglass `402af3fe` |
| `01.00.1000` | **456** | 816 | 856 | static binary (same code as `0900`) |
| `01.00.1100` | **456** | 816 | 856 | static binary (on-device plaintext extraction, same hash as `0900`) |
| `01.00.1300` | **456** | 816 | 856 | static binary (on-device plaintext extraction, same hash as `0900`) |

**Evidence boundary:** the `01.00.0900` log observation is quoted by zoladkow's
tinkerglass commit `402af3fe` (“the media server of an N3 on 01.00.0900 logs 456 when it
registers this channel”); the raw log line is not present in this repository tree.
The static binary value is verified independently for all ten N3 builds here. No live
N3 **receiver** has opened `zv900_app_liveview_chn` with this value yet (commit
`402af3fe`: “no receiver has tried it yet”).

---

## 4. Resolving the G3 `816` vs `456` discrepancy

The tinkerglass G3 contract (`contract/device.json`) has:

```json
"liveview":       { "channel": "zv900_app_liveview_chn", "buffer_size": 816, ... },
"liveview_clean": { "channel": "liveview_wlvdec_chn",    "buffer_size": 816, ... }
```

The G3 binary has the same constructor logic and constants as N3:

- G3 `libOmxMdcSenderSink.so` (`01.00.1400`/`1600`, SHA-256
  `770ba5bd9d0a67e7ccf58f9606398deaf22c30a8a6158be90f0442fa26780c7a`,
  135,440 bytes): constructor at `0x6e20` sets `0x1c8` (456) for allocator type 1
  (`avc`/`hevc`) and `0x358` (856) for type 2 (`dcam`); `.rodata` table at
  `0x19eb0` is `{816, 456, 856}` and YUV default at `0x16f40` is 816 / 16384.
- G3 `app_liveview_pipe.json` and `app_vst_liveview_pipe.json` both use
  `OMX.dji.iv_renderer.avc.mdc_sender` for `zv900_app_liveview_chn`.
- Therefore the G3 encoded-channel **sender statically also resolves to 456**.

The `816` in the G3 logs comes from a different channel and a different component:

```text
12-11 12:13:35.103  OMXMdcSenderSink: [Graph11] updateChlCfg:271
  Data centre  channel config in json:
  {"channel_id":1,"device":"local_mdc","name":"zv900_liveview_lcdc_chn","type":0}
12-11 12:13:35.103  OMXMdcSenderSink: [Graph11] updateChlCfg:374
  type:0,name:zv900_liveview_lcdc_chn,dev:local_mdc,chnl_id:1,pri:2
12-11 12:13:35.103  OMXMdcSenderSink: [Graph11] updateChlCfg:381
  **periodic:10,buf_type:1,buf_size:816,buf_size2:16384,max_buf_cnt:4,async_rcv:1
```

The adjacent log line names the sink as `29:OMX.dji.iv_renderer.yuv.mdc_sender`, i.e.
the **YUV LCDC writeback** sender (channel `zv900_liveview_lcdc_chn`) → 816. The same
line appears on 2026-12-23 (`Graph18`, `65:OMX.dji.iv_renderer.yuv.mdc_sender`) in
`.opendji-safe/g3-sdos-live-20261223/vst/logcat_exit.txt`. The `OMXMdcSource` line
with `buf_size:816, buf_size2:3317760` is the receiver/source side of the same YUV
channel, not the AVC sender.

So there is no contradiction in the libraries:

- `OMX.dji.iv_renderer.yuv.mdc_sender` → **816** (the G3 logs above; also N3
  `liveview_clean` channels);
- `OMX.dji.iv_renderer.avc.mdc_sender` → **456** (N3 and G3 encoded liveview);
- `OMX.dji.iv_renderer.dcam.mdc_sender` → **856**.

**Open point for tinkerglass:** G3 Screen Cast has been validated on hardware with
`liveview.buffer_size: 816` (`docs/safety.md`), yet the G3 encoded sender is statically
456. Either the MDC receiver registration does not actually enforce `buffer_size`
equality, or the G3 runtime sender differs from the static path (no G3
`zv900_app_liveview_chn` sender log line is in the local logs; only the YUV LCDC log
is). The N3 override to 456 in `402af3fe` matches the sender on both N3 and G3; keeping
`liveview_clean` at 816 matches the YUV sender. A short G3 log capture of
`OMXMdcSenderSink ... zv900_app_liveview_chn` during Screen Cast would settle whether
the comment “a receiver's registration has to equal the sender's” is exact.

---

## 5. G2 (`ZV900`) and G3 (`ZV902`) cross-check

### 5.1 G3 builds available locally

| G3 version | `libOmxMdcSenderSink.so` bytes | SHA-256 | `app_liveview_pipe.json` SHA-256 | `avc`/`hevc` static | `yuv` static | `dcam` static |
|---|---:|---|---|---:|---:|---:|
| `01.00.0029` | 135,432 | `5c441c83005fcb4a1892546b1df1aa68b5b1a44fd21528a9b774d85556e7eacf` | `750b1287…de174e` | 456 | 816 | — |
| `01.00.0100` | 135,432 | `5c441c83005fcb4a1892546b1df1aa68b5b1a44fd21528a9b774d85556e7eacf` | `750b1287…de174e` | 456 | 816 | — |
| `01.00.0200` | 135,424 | `86aaaa192a3865e6162fce59f676fa9a9a14d101a7a8b0baa048484bfaaedb62` | `750b1287…de174e` | 456 | 816 | — |
| `01.00.0300` | 135,440 | `4f7537f0b3840dddd685a63bf71155ca58246e963fe344a83bf265a06c7ce7cd` | `750b1287…de174e` | 456 | 816 | 856 |
| `01.00.0900` | 135,432 | `eb4add8ef1121845fe2c542cad3d9fb0fd15df812cb86f0a7db323a6501d568c` | `750b1287…de174e` | 456 | 816 | 856 |
| `01.00.1000` | 135,432 | `eb4add8ef1121845fe2c542cad3d9fb0fd15df812cb86f0a7db323a6501d568c` | `750b1287…de174e` | 456 | 816 | 856 |
| `01.00.1300` | 135,440 | `770ba5bd9d0a67e7ccf58f9606398deaf22c30a8a6158be90f0442fa26780c7a` | `750b1287…de174e` | 456 | 816 | 856 |
| `01.00.1400` | 135,440 | `770ba5bd9d0a67e7ccf58f9606398deaf22c30a8a6158be90f0442fa26780c7a` | `750b1287…de174e` | 456 | 816 | 856 |
| `01.00.1600` | 135,440 | `770ba5bd9d0a67e7ccf58f9606398deaf22c30a8a6158be90f0442fa26780c7a` | `b57779d2ac6323dd985af72bb4a0401965b161fdb607b057eb1d5e30a0d5619c` | 456 | 816 | 856 |

G3 `01.00.1600` `app_liveview_pipe.json` differs from `1400` only in `bitRate`
(10 → 20 Mbps); the sink component, channel URL and buffer fields are unchanged.
The full hash of the common `app_liveview_pipe.json` is
`750b12872eb24a244522286be5a7e10b2f2702deba093e190c100387b1de174e`.

### 5.2 G2 builds (`01.01`–`01.15`), static only

All 15 public G2 rootfs trees contain a 135,424-byte `libOmxMdcSenderSink.so` with a
different channel-attribute layout and different defaults:

| G2 group | `libOmxMdcSenderSink.so` SHA-256 | YUV/Frame default | AVC/HEVC stream override |
|---|---|---:|---:|
| `01.01` | `779285203d24db078829bb758832fdd0c1a1bbb68440c833669ac037a063e435` | 536 (`0x218`) | 200 (`0xc8`) |
| `01.02`–`01.03` | `a9dcf28ecc191f06f77561b7505e4d0ebb31f2f499de14b71cc3a247f0c90c1c` | 536 | 200 |
| `01.04`–`01.05` | `4c9f2a7614de6cda380773884d76443388e576887e655e294099997ab2460f21` | 536 | 200 |
| `01.06`–`01.10` | `2e35a3c9dbf36ca404b53d52c0c91a1478492a38c4d670590ab4d790b02e3d16` | 536 | 200 |
| `01.11`–`01.15` | `0cb51a4c14852479d9d18157b207e172c2b2c1f282802bab200feebbf2fa9491` | 536 | 200 |

G2 has no `dcam.mdc_sender` name in the library; its `zv90x_app_liveview_pipe.json`
sink is still `OMX.dji.iv_renderer.avc.mdc_sender` (the URL/channel is set outside the
JSON). No G2 live sender log exists in the local artifacts, so these are static only.
See [`g2-display-and-liveview.md`](../mods-and-ui/g2-display-and-liveview.md).

---

## 6. Reproducible method

1. **Hash the rootfs files** for each version:

   ```bash
   sha256sum "$ROOT/lib64/libOmxMdcSenderSink.so" \
             "$ROOT/etc/app_liveview_pipe.json"
   stat -c '%s %n' "$ROOT/lib64/libOmxMdcSenderSink.so" \
                   "$ROOT/etc/app_liveview_pipe.json"
   ```

2. **Locate the constructor and constants**:

   ```bash
   readelf -sW "$ROOT/lib64/libOmxMdcSenderSink.so" \
     | grep -E '_ZN3dji13MdcSenderSink(C1|C2|12updateChlCfg)'
   # N3 0900: constructor 0x10a1e0, updateChlCfg 0x10b830
   aarch64-linux-gnu-objdump -d "$ROOT/lib64/libOmxMdcSenderSink.so" \
     | sed -n '/<_ZN3dji13MdcSenderSinkC1EPKc.*>:/,/^$/p' \
     | grep -E '#0x1c8|#0x358|#0x330|#696|#896'
   ```

   Expected N3 constructor result: `mov w8, #0x1c8` (456) for the AVC/HEVC branch,
   `mov w8, #0x358` (856) for DCAM, and stores to `[x19, #696]` / `[x19, #896]`.
   The YUV branch keeps the `.rodata` default 816 (`0x330`).

3. **Verify the JSON parser does not carry `buffer_size`**:

   ```bash
   strings -tx "$ROOT/lib64/libOmxMdcSenderSink.so" \
     | grep -E 'buffer_size|buffer_size2|buf_size|updateChlCfg'
   ```

   Only `buffer_size2` and the log format `buf_size` appear; no `buffer_size` JSON
   key. In the decompiled `updateChlCfg`, the table at `0x1076d8` / `0x19eb0` is
   `{816, 456, 856}` for allocator types 0/1/2, and the final publish copies the
   constructor default into the live `buffer_size`.

4. **Confirm the pipeline sink**:

   ```bash
   grep -n -B2 -A4 'mdc_sender' "$ROOT/etc/app_liveview_pipe.json"
   grep -n 'RecStreamSink' -A3 "$ROOT/etc/recorder_cfg.json"
   ```

   N3 sink is `OMX.dji.iv_renderer.avc.mdc_sender` with URL channel
   `zv900_app_liveview_chn`; `recorder_cfg.json` `RecStreamSink.Name` is the same
   component.

5. **Inspect the G3 log** for the channel name and adjacent node:

   ```bash
   grep -aE 'OMXMdcSenderSink.*updateChlCfg|OMXNode.*mdc_sender' \
     scratch-pigeon2/tail5.log \
     .opendji-safe/g3-sdos-live-20261223/vst/logcat_exit.txt
   ```

   The `buf_size:816` lines are `zv900_liveview_lcdc_chn` / `yuv.mdc_sender`, not
   `zv900_app_liveview_chn` / `avc.mdc_sender`.

6. **On-device plaintext provenance for N3 `1100`/`1300`:** both `2805` modules were
   decrypted with the stock N3 `dji_fw_verify` oracle; the extracted rootfs files are
   under `.opendji-safe/zv300/plaintext/01.00.{1100,1300}/extracted/slot2/system`.
   Their `libOmxMdcSenderSink.so` SHA-256 equals the `0900`/`1000` hash
   (`9b830437…295a`), and their `app_liveview_pipe.json` equals the common
   `750b1287…174e` hash.

---

## 7. Bottom line for tinkerglass

- Commit `402af3fe`'s N3 `liveview.buffer_size: 456` is **correct and applies to every
  N3 firmware `01.00.0112`–`01.00.1300`**: the AVC liveview sender is `456` on all
  ten builds, and its code/rodata is byte-identical across them.
- `liveview_clean` should stay **816** on N3: those channels are sent by
  `OMX.dji.iv_renderer.yuv.mdc_sender`, whose default is 816.
- No N3 receiver has been tested with 456 yet; on G3 Screen Cast has worked with the
  YUV-channel value 816 against a statically 456 AVC sender, so live validation on N3
  is the remaining step. A G3 log line of the `zv900_app_liveview_chn` sender would
  clarify whether MDC actually requires receiver/sender `buffer_size` equality.

---

## 8. Sources

- `findings/firmware/zv300-firmware-matrix.md` — N3 `0112`–`1300` package matrix.
- `findings/mods-and-ui/app-liveview-and-analog.md` — N3/G3 app-liveview pipelines.
- `findings/mods-and-ui/g2-display-and-liveview.md` — G2 media pipes and MDC stack.
- tinkerglass commit `402af3fe` (`contract/firmware.json`) — N3 `liveview.buffer_size = 456`
  and the N3 `01.00.0900` log observation.
- `opendji-archive/artifacts/zv300-0900/decomp-rest/libOmxMdcSenderSink.so.c` and
  `.../root/lib64/libOmxMdcSenderSink.so` — N3 `0900` decompilation and binary.
- `opendji-archive/artifacts/fw-{0112,0200,0300,0400,0500,0600,1000}/root/`,
  `.opendji-safe/zv300/plaintext/01.00.{1100,1300}/extracted/slot2/system/`,
  `opendji-archive/artifacts/fw-{0029,0100,0200,0300,0900,1000,1300,1400}zv902/root/`,
  `.opendji-safe/g3-1600-full/full/system/`, and
  `.opendji-safe/zv900/plaintext/01.{01..15}.0000/extracted/slot2/system/` — extracted
  trees/hashes.
- `scratch-pigeon2/tail5.log` (G3 live, 2026-12-11) and
  `.opendji-safe/g3-sdos-live-20261223/vst/logcat_exit.txt` (G3 live,
  2026-12-23) — G3 YUV-channel `buf_size:816` logs.
