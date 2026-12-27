# Goggles 2 (`ZV900`) Pigeon O3 vs O4 firmware, `0x08/0x41` and Goggles V2 comparison

[Receiver research](README.md) · [Pigeon ZV900 architecture](pigeon-zv900-architecture.md) · [Pigeon SDR command map](pigeon-sdr-command-map.md) · [O4 H.264 codec negotiation](../o4/o4-h264-codec-negotiation.md) · [O3 and O4 compatibility](../firmware/o3-compat-on-goggles.md)

**Scope:** Local static analysis of decrypted DJI Goggles 2 (`ZV900`, `e3t_zv900`) host and Pigeon firmware dumps (`01.12` / `10.00.81.84` / build `19109`, `01.13`, and `01.14` / `10.00.81.97`), live Goggles 2 ↔ O4 Air Unit (`ZA530_LITE` build `29696`) link logs (2026-12-27), and O4 Sparrow2 (`C5`) firmware from `ZA530_LITE` build `29696`. External FPV Goggles V2 (`01.07.0000`) observations contributed by `mactac` in [issue #103](https://github.com/LAP87/OpenDJI/issues/103) (2026-12-26..27) are clearly labeled **EXTERNAL** and remain unverified locally (no Goggles V2 on bench).

---

## 1. Multi-aircraft `cp.img` switching on Goggles 2 (`STATIC` + `LIVE`)

- In Goggles 2 `/system/etc/dji.json` (`multi_type_compatibility`), `"switch_ap_mask": 0`, so **`normal.img` (Pigeon ARMv7 Linux OS) is never swapped**. Switching aircraft mode swaps **only `cp.img` and `rta7_nvram_r2.bin`** from 14 per-aircraft subdirectories under `/vendor/modem_firmware/pigeon_*`.
- Note on earlier extraction provenance: the single `cp.img` documented in [Pigeon ZV900 architecture](pigeon-zv900-architecture.md) was pulled while the Goggles 2 was set to **DJI Avata (`pigeon_wm169`)** mode.
- Across all 14 variants, `cp_M0IM`, `cp_RFNV`, and `cp_SHRI` are byte-identical, whereas `cp_RTOS`, `cp_X164`, `cp_X450`, `cp_X451`, and `cp_PHYS` are per-aircraft builds.
- All 8 decrypted chunks load at the exact same physical addresses across variants: `RTOS @ 0x10020000`, `M0IM @ 0x0fffc000`, `X164 @ 0x12804000`, `X450 @ 0x12a04000`, `X451 @ 0x12c04000`, `SHRI @ 0xfffc2000`, `PHYS @ 0x0bbd6000`, `RFNV @ 0x0bb66000`.
- **O4 Pro vs O4 Lite:** Both **O4 Air Unit Pro** (`za530_pro`, `drone_type=114`, `sdr_id=0xbc01`) and **O4 Air Unit** (`za530_lite`, `drone_type=113`, `sdr_id=0xbe01`) share the **exact same `pigeon_za530/cp.img`**, differing only by a single flag byte at offset `0x16f` (`0x00` vs `0x01`, plus 2-byte CRC) in `rta7_nvram_r2.bin`.
- **O3 vs O4 size delta:** `pigeon_za530` is a substantially newer and larger RTOS + DSP build than `pigeon_wm169_unit` (~185 KB larger `RTOS`, ~11 KB larger `X164`, ~13 KB larger `X450`, ~5 KB larger `X451`). `cp_PHYS.bin` (`8,192 B`) differs by 76 bytes between `pigeon_wm169_unit` and `pigeon_za530`, including the 16-bit SDR/product ID at `+0x1c` (`0x2828` → `0xbc01`).

### Decrypted `cp.img` component matrix (`STATIC`, identical across G2 `01.12`, `01.13`, `01.14`)

| Mode (`folder`) | `drone_type` / `sdr_id` | CPA7 Ver (`cp_RTOS`) | RTA7 / X164 build date | Chunk | Size (B) | SHA-256 (decrypted) |
|---|---|---|---|---|---:|---|
| **Avata** (`pigeon_wm169`) | `75` / `0x2800` | `30.1.4.58` | `Mar  6 2023 11:36:49` / `11:41:06` | `RTOS`<br>`X164`<br>`X450`<br>`X451` | `3,633,668`<br>`995,808`<br>`827,584`<br>`477,344` | `e2d7f538d639a2a667f490616d52036946791af5c778d174137a93109864223c`<br>`b08e0adb0824a6b7a2529d589b741013ebe41305cbb26d6b61d368e2659dd628`<br>`d032e6cceba3b8125fd18a1e25ffc396bf759b6cd0f8cb4ab520bec722e90d6b`<br>`2af384be41e990920f8e61de86232766f09ea146b90de45592d984de2dee51f7` |
| **DJI FPV** (`pigeon_wm170`) | `61` / `0x1200` | `30.1.4.69` | `May 15 2023 16:55` / `16:59:30` | `RTOS`<br>`X164`<br>`X450`<br>`X451` | `3,633,740`<br>`995,808`<br>`827,584`<br>`477,344` | `ff0839b90102313cc1d0a0a2a1ceee79e44e5f4b377616286d0256543f8945e3`<br>`bc9b154d1844fea612c3ef9a160bdb43d69c71fb2d511e70cb3e6d2a61edacf1`<br>`86ae59817e5816872d4bbb7f31d70469b1d6b2180fdb3695c538bdf44fe8c4b2`<br>`3b4a4527d569279fe6973b164f71e5d7c9754f6ca4d7c48d8d51cc063950ad83` |
| **O3 Air Unit** (`pigeon_wm169_unit`) | `80` / `0x2828` | `30.1.4.62` | `Aug 19 2024 12:18` / `12:22:56` | `RTOS`<br>`X164`<br>`X450`<br>`X451` | `3,634,792`<br>`996,768`<br>`915,456`<br>`477,536` | `5793416750487648257cecea2f26a2eba2916399484c5159bd6b8eb2a2f5abfd`<br>`a29f0280a567c93d7cfc21f88a9b22b4c0252e6f3cca3bc935ade302c533a7f6`<br>`ed55ab231fb60d102b1002363791f4bb958a53d7fbb0c65e7cee7fe6481b8802`<br>`f072c4ec614668df9a55780166d01b42a1ecf5b6fb2cd31c97012240766f35d1` |
| **Avata 2** (`pigeon_wa520`) | `94` / `0x8801` | `30.1.41.96` | `May  6 2024 14:44` / `14:49:36` | `RTOS`<br>`X164`<br>`X450`<br>`X451` | `3,817,968`<br>`1,007,168`<br>`928,704`<br>`482,272` | `a6398c8ffdb46cc73e0e222fe5ac75b0e468b2ea0263632cd7c835f320341cf6`<br>`bc08997d9f34c70e5910a6f1a3c5b0352493cee43eda0fa1794d976cc5796e66`<br>`8368d4201e7f5097399d108a9b447887c494acc855dc5ca8b53cbb041c6db2e4`<br>`9fffe53a8b7f34db03bbd7b032e1acfdd4a8b1f9ffc0dbf5698cfe07a5affb35` |
| **O4 / O4 Pro** (`pigeon_za530`) | `114`/`0xbc01` (Pro)<br>`113`/`0xbe01` (Lite) | `30.1.55.42` | `Feb 12 2025 19:45:02` / `19:50:43` | `RTOS`<br>`X164`<br>`X450`<br>`X451` | `3,819,304`<br>`1,007,584`<br>`928,704`<br>`482,272` | `d0af8ce845ad9761ef5654957532026e471b66a5c4905f5c3ddbd1c1c1daf51b`<br>`cc95d2969dffae0912ee1b23213463e69e1c86a953ce3be173092ee22ce603e7`<br>`c3fc524e1e3dd39e563d4ec9f1d3c8c69dff62c040f578a0ad9a0d9d5b70ee2d`<br>`96f6606093998a66bdd849d687a2c143a888feffadf4a80a89c6a85a4219519c` |

Note: `dsp_version` (`0xFFFC1190..93`) is not stored in plain ASCII inside `cp_X164.bin` and has not been dumped live per mode yet.

---

## 2. DUSS `0x00080041` (`decode_capability`) senders on Goggles 2 vs V2

### Goggles 2 (`ZV900`, `STATIC` on `01.12`/`01.14` + `LIVE` on `01.12`)

Goggles 2 contains **two** distinct `0x08 / 0x41` senders:

1. **E3T host (`libapp_util.so` → `Dm368Manager`) — active in both O3 and O4 (`za530`) modes:**
   - `HdvtManager::modemStateChangeEvent()` unconditionally calls `Dm368Manager::getInstance()->startDecCapRpt()` when the SDR link transitions to connected (`state == 4`, no aircraft-mode gate).
   - `Dm368Manager::dm368SendDecodeCapabilitySync()` (`0x14694c` in `01.12`, `0x178608` in `01.14`) sends DUSS **`0x08 / 0x41`** to **`(15, 0)` (`0x0f00`)** with a 1-byte payload **hardcoded to `0x02`** (`mov w8, #2; strb w8, [sp, #0x4b8]`, not configurable; identical in `dm368SendDecodeCapabilityAsync`).
   - **LIVE (2026-12-27):** Confirmed on G2 `19109` linked to `ZA530_LITE` (`utilSendEventSync(): succeed to send v1 cmd sync, peer_host 0x0f00, msg_id 0x80041, msg_len 1, resp_len 3, resp_buf[0] 0`). G2 does not send `0x09 / 0xfd`.
2. **Pigeon die (`dji_hdvt_gnd` `0x1348c`, `hg_media_capability_task_loop` / `hg_notify_decode_alibity`) — skipped for O3 and O4:**
   - Binary code is identical between G2 `01.12` and `01.14` (only 33 bytes of build metadata differ).
   - Pigeon `/system/etc/dji.json` (`"media_capability_notify": {"enable_mask": 1}`) only enables thread startup; the payload is hardcoded to **`0x01`** (`H264`).
   - Polls `decode_cap` at **`0xFFFC119B`** (`topinfo_legacy_base + 0x9b`), but checks `drone_type` against a hardcoded 2-entry whitelist: `0x42` (`WM232`) → `(1, 0)` and `0x44` (`WM260`) → `(15, 0)` (+ `0x08 / 0x42` max 60 fps). All other aircraft — including Avata (`75`), O3 (`80`), O4 Lite (`113`), and O4 Pro (`114`) — log `media_cap_notify_decode unsupport drone:%d,ignore` and skip sending.

### Payload meaning (`STATIC`, shared `dji_media_server`)

In `dji_media_server` (`MediaServiceEventClient.cpp` → `_on_event_report_decode_ability`, `cmd_set=0x08, cmd_id=0x41`):

- `0x01` → `"H264"`
- `0x02` → `"H265"`
- `0xFF` → reset/force `"H265"` (`2`)
- Reply: 3 bytes `[0x00, prev_codec, prev_codec]` (or `0xd6` on invalid value).

On O4 Air Unit (`01.00.0400`), this handler is short-circuited to a no-op in `libWorkModeLiveview.so`; see [O4 H.264 codec negotiation](../o4/o4-h264-codec-negotiation.md).

### Goggles V2 comparison (`EXTERNAL`)

**EXTERNAL** (`mactac`, [issue #103](https://github.com/LAP87/OpenDJI/issues/103), 2026-12-26, live on FPV Goggles V2 `01.07.0000` in O3 Air Unit mode):

- V2's Pigeon `dji_hdvt_gnd` runs `hg_codec_capability_task_loop()` (`uav_dm368_send_decode_capability`), which sends DUSS `0x08 / 0x41` with payload `0x01` (`H264`) to `(15, 0)` immediately on O3 SDR connect (`WM169(75) (0x08 41) -(1)-> (15 0)`) and receives a successful response.

---

## 3. Off-by-one bug in `pigeon_za530/cp_RTOS.bin` at `0xFFFC119B` (`STATIC`)

In G2 `pigeon_za530/cp_RTOS.bin` (`01.12`/`01.14`, `CPA7 30.1.55.42`), the writer to `0xFFFC119B` (`decode_cap`) at `0x1023a3c8` (`ldr r1, =0xfffc1100; strb r0, [r1, #0x9b]`) has four callers: init (`0x100b1af0`, writes `0`), teardown (`0x100b1ce0`, writes `0`), and two RX-path sites (`0x100b55b4` writing `1`, `0x100b5794` writing `0`) gated on the frame classifier at `0x100b535c`:

- For legacy `0x4d` / `0x5d` video packets, `0x100b537c..0x100b539c` unconditionally sets `*out = 1` (`0xFFFC119B = 1`).
- For **`0x6d` packets** (used by O4), `0x100b53ac` skips the 16-byte header (`add r1, r1, #0x10`), verifies the 4-byte Annex-B start code `00 00 00 01` at `[r1, #0..#3]`, and then **erroneously reloads `[r1, #3]`** (guaranteed to be `0x01`) instead of `[r1, #4]` for every HEVC NAL header comparison (`0x40`, `0x26`, `0x28`, `0x02`, `0x4e`), and checks `[r1, #4] == 1` instead of `[r1, #5]`:

```asm
0x100b53d4: ldrb r0, [r1, #3]   ; start-code byte 3
0x100b53d8: cmp  r0, #1
0x100b53dc: bne  #0x100b543c
0x100b53e0: ldrb r0, [r1, #3]   ; bug: reloads [r1, #3] (== 1) instead of [r1, #4]
0x100b53e4: cmp  r0, #0x40      ; HEVC VPS
0x100b53e8: beq  #0x100b541c
0x100b53ec: ldrb r0, [r1, #3]
0x100b53f0: cmp  r0, #0x26      ; HEVC IDR_W_RADL (same bug for #0x28, #0x02, #0x4e)
...
0x100b541c: ldrb r0, [r1, #4]   ; bug: checks [r1, #4] == 1 instead of [r1, #5]
0x100b5420: cmp  r0, #1
0x100b5424: bne  #0x100b543c
0x100b5428: mov  r0, #1
0x100b542c: strb r0, [r2]
```

Consequence (`STATIC`): `*out` remains `0`, so `0xFFFC119B` cannot distinguish H.265 from H.264 on `0x6d`-framed O4 streams. Over-the-air codec verification must instead inspect the received Annex-B NALUs (e.g. G2 host `wl_parse_sps_nalu` / `VDEC_CODEC_*`). Live reading of `0xFFFC119B` during O4 reception was not performed on G2 due to the `su:s0` SELinux DUSS IPC boundary.

---

## 4. `SDR_AP_CMD_SEARCH_REQ` and `SDR_AP_CMD_SELECT_UAV_REQ` (`STATIC`)

Neither command carries a goggles product or model identifier; both are Audience / Watch mode commands:

- **`SDR_AP_CMD_SEARCH_REQ`** (AP→CP set `1`, id `0x3f`; host `HdvtManager::modemRequestWatchmodeScan` → DUSS `0x09 / 0xa5` → Pigeon `hg_hdvt_search_uib_request`): 2-byte payload `[u8 op_code, u8 param]`.
- **`SDR_AP_CMD_SELECT_UAV_REQ`** (AP→CP set `3`, id `0x40`; host `HdvtManager::modemSelectChannelRequest` → DUSS `0x09 / 0xa7` → Pigeon `hg_hdvt_select_channel_request`): 22-byte (`0x16`) payload `[u32le uav_ssid, u8 0x00, u8 0x01, u8 zero[16]]`.

Product/role identity is compiled into each per-aircraft CP image alongside `uav_or_gnd = 3` (`GLASS`) at `0xFFFC1130` (for example `zv900_glass_for_wm169_unit`, `zv900_glass_for_za530`).

---

## 5. Absence of a legacy `WM169` profile on O4 Air Unit (`STATIC` + `LIVE`)

No evidence of a legacy `WM169` / O3-compatible radio profile was found on `ZA530_LITE` (`01.00.0400`, build `29696`):

- **LIVE:** `/vendor/modem_firmware/sparrow2/` holds only a single Sparrow2 (`C5`) firmware set (`ap.img`, `cp.img`, `dsp.img`, `l1c.img`, `scp.img`, product ID `0xb10000`), with no multi-variant subdirectories.
- **STATIC:** The decrypted Sparrow2 `CP2` device/capability table (`0x733d7454`) lists only O4-generation IDs (`zv902` `0x8cc1`, `zv300` `0xa8c1`, `za530_pro` `0xbc01`, `za530_lite` `0xbe01`, RC `0xe170` / `0x1cc0`, plus `0xffffffff`), with no `wm169` entries across the decrypted images.
- **EXTERNAL / FCC (`SS3-DF3L290424`, `SS3-DF3P290424`) + STATIC:** O4 Air Unit / Pro transmit in 5.1 GHz (`5157–5245 MHz`) and 5.8 GHz (`5730.5–5844.5 MHz`) only (no 2.4 GHz), using O4 TDD Mode 2 (`2.5 ms` frame) on a `122.88 MHz` baseband clock (see [O4 TDD and baseband](../o4/o4-tdd-and-baseband.md)).

---

## 6. Goggles V2 external baseline and `pigeon_za530` portability risks

### External Goggles V2 (`01.07.0000`) baseline (`EXTERNAL`)

Reported by `mactac` in [issue #103](https://github.com/LAP87/OpenDJI/issues/103) (2026-12-26, O3 Air Unit mode, unverified locally):

- Hardware version: `09.03.02.00` (vs G2 bench Pigeon `androidboot.hw_version=14.03.07.00`)
- Product type: `wm169_air_unit_gls`
- Modem ARM: `26.01.00.47`; Modem DSP: `00.00.31.130`; RTA7 build `Dec 26 2022 20:09:37`; DSP build `Dec 26 2022 20:13:51`
- Recovery `cp.img`: `29,671,744 B` (five RTOS/DSP sets), SHA-256 `48532e160a6467bd0b5b83e174ffb3b00f64af52c14e8400f982599cfe4c6b89`
- One V2 firmware set matches G2 `pigeon_wm169`/`pigeon_wm170` DSP sizes exactly (`X164=995,808`, `X450=827,584`, `X451=477,344`) and differs in RTOS size by 72 bytes (matching G2's own 72-byte delta between `pigeon_wm170` `3,633,740 B` and `pigeon_wm169` `3,633,668 B`).

### Open risks for running G2 `pigeon_za530` on V2 P1 (`STATIC` / `HYPOTHESIS`)

Even assuming V2 memory layout, ICC interfaces, and board RF calibration are accommodated (note `pigeon_za530`'s `cp_RTOS.bin` is ~181 KB larger and `cp_X450.bin` ~99 KB larger than `pigeon_wm169`), four risks remain:

1. **RFIC / front-end and 5.1 GHz delta:** G2 (`14.03.07.00`) vs V2 (`09.03.02.00`) RFIC revision, FEM/PA/LNA/antenna-switch control, and 5.1 GHz (`5157–5245 MHz`) front-end filtering are unverified locally.
2. **P1 system role / video sink glue:** On G2, P1 acts as a slave modem (`p1_app_dp_in_zv900.c`) forwarding `0x6d`-framed video over `dmi_data_video` / `dmi_media_video` → USB 3.0 bulk to the E3T host. On V2, P1 is the standalone host driving local H.264 decode and display (G2 `cp_RTOS.bin` links shared `pigeon_lcdc_*`/`pigeon_dsi_*` drivers, but active data-plane glue targets `zv900` host handoff).
3. **`0x6d` slice framing and H.264 downgrade:** O4 video arrives in 16-byte `0x6d` slice headers (and `pigeon_za530` adds `wl_codec_vdec_alp_sei_skip_PM430` relative to `wm169`/`wm169_unit`), which V2's local video consumer must handle. The air-side H.264 prerequisite itself is now proven possible on stock O4 `01.00.0400` via 26-byte `0x09 / 0xfd` to `camera:0` (`0x01`) ([O4 H.264 codec negotiation](../o4/o4-h264-codec-negotiation.md)).
4. **CP image loading / signature enforcement:** V2's loader path must accept the repacked/cross-device `pigeon_za530` CP chunks.
