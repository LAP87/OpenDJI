# Goggles 2 (`ZV900` `01.15.0000`) Pigeon variant selection and WA020 host analysis

[Receiver research](README.md) · [Pigeon ZV900 architecture](pigeon-zv900-architecture.md) · [Pigeon O3 vs O4 firmware](pigeon-o3-vs-o4-firmware.md) · [G3 WA020 binding context](../o4/o4plus-avata360-g3-binding.md) · [WA020 port workplan](../../docs/pigeon-wa020-port-workplan.md)

**Date:** 2027-01-02  
**Scope:** Offline W2 analysis for the Goggles 2 (`ZV900` `01.15.0000` / `10.00.81.98` / build `39158`) Pigeon radio variant selection, host service selection/whitelist, NVRAM resolution and exact proposed `pigeon_wa020` layout. No hardware, ADB, RF, pairing or flash operations were performed.  
**Evidence labels:** `STATIC` = local binary/container analysis; `HYPOTHESIS` = proposed/not yet bench-verified; prior live facts are cited as `LIVE` from existing findings.

---

## 1. Conclusions

1. **Pigeon `cp.img` variants (G2 `01.15.0000`, `STATIC`)**
   - Every inspected `cp.img` is `IM*H v2 PRAK/TBIE`, 8 chunks, same load addresses: `RTOS @ 0x10020000`, `M0IM @ 0x0fffc000`, `X164 @ 0x12804000`, `X450 @ 0x12a04000`, `X451 @ 0x12c04000`, `SHRI @ 0xfffc2000`, `PHYS @ 0x0bbd6000`, `RFNV @ 0x0bb66000`.
   - Across all 13 cp-bearing G2 variants, `M0IM` (6,112 B), `SHRI` (56 B) and `RFNV` (65,536 B) are **byte-identical**; `RTOS`, `X164`, `X450`, `X451` and `PHYS` are per-variant builds.
   - `pigeon_za530` vs `pigeon_wa520`: `X450` and `X451` are byte-identical except **2 bytes each** (`X450 0xdfeb8..0xdfeb9`, `X451 0x733ac..0x733ad`: `67 5f` vs `46 53`); `RTOS` differs by 1,336 B size and build date (`Feb 12 2025` vs `May  6 2024`); `X164` differs by 416 B size; `PHYS` differs in revision, peer list and capability records.
   - `pigeon_za530_lite/` contains **no `cp.img`** — only `cp_info.txt` and `rta7_nvram_r2.bin`. Its `cp_info.txt` is stale informational metadata pointing at `glass_for_wa520 ... 20230106222107`; no host binary parses `cp_info.txt`. The lite variant is an NVRAM alias: `dji.json` sends it to `pigeon_za530/cp.img` plus `pigeon_za530_lite/rta7_nvram_r2.bin`.
   - The lite NVRAM differs from stock `pigeon_za530`/`wa520`/`wm169_unit` NVRAM in exactly 3 bytes: file offset `0x16f` `0x00 -> 0x01` and CRC-16 at `0x81e..0x81f` `0x5b42 -> 0xbfd3` (LE). Both CRCs verify with the host's DJI CRC-16 algorithm.

2. **Host selection is dynamic in `dji_sdrs_agent`, but UI/application code has a hardcoded whitelist (`STATIC`)**
   - `/system/bin/dji_sdrs_agent` (`a06f8cd7…`, 342,024 B) parses `/system/etc/dji.json` at init with `cJSON_Parse`, reads `sdrs_agent_service.configuration.multi_type_compatibility.multi_type_list.support_type[]` dynamically, and has **no hardcoded aircraft whitelist** for selection. The runtime table capacity is **16 entries** (`cmp w22,#0x11` / error `support_type table larger %d>%d` with max 16); G2 `01.15.0000` uses **14**, leaving 2 free slots.
   - Each entry parses `drone_type` (`u16`), `sdr_id` (`u16`), `drone_name` (string), `firmware_fold` (string), optional `firmware_nvram` (string; empty if absent) and `nvram_fold` (string). Lookup/switch/`sdr_id <-> drone_type` conversion all scan this dynamic table (`sa_convert_sdr_id_2_drone_type` / `sa_convert_drone_type_2_sdr_id`, `sa_event_multi_type_get_fw_info` serializes 66-byte records from it).
   - `sa_switch_multi_firmware` (service init calls it automatically at `0x1c184`) resolves:
     - firmware: `/vendor/modem_firmware/<firmware_fold>/cp.img` (plus `normal.img` only if `switch_ap_mask != 0`; G2 has `switch_ap_mask: 0`).
     - vendor NVRAM: `/vendor/modem_firmware/<firmware_nvram if non-empty else firmware_fold>/rta7_nvram_r2.bin`.
     - calibration NVRAM cache: `/cali/sdr/<nvram_fold>/rta7_nvram_r2.bin` (checked; copied from vendor and CRC-verified if missing/corrupt).
     - active targets: `/vendor/modem_firmware/pigeon/cp.img` and `/cali/sdr/nvram/rta7_nvram_r2.bin` (G2 static `/vendor/modem_firmware/pigeon/` ships **no** `cp.img`/`rta7_nvram_r2.bin`; they are populated by the agent at service start / switch).
     - current type marker: `/cali/sdr/pigeon_current_type`, written with the entry's `drone_name` string (`sa_update_multi_drone_type`).
   - **UI/application whitelist:** `libapp_util.so`, `dji_glasses`, `libew_gls.so`, `/system/etc/glass.json` and `libwlm.so` have static switch tables/classes only for the known 14 model set (`wm170`, `wm260`, `wm162`, `wm169`, `wm169_unit`, `wm150_unit`, `universal`, `wm2605`, `wm261`, `wa233`, `wa140`, `wa520`, `za530_pro`, `za530_lite`). `drone_type = 124` (`wa020`) is out of range: `libapp_util.so` returns `drone_type_unknown` / `wm169_features` / EW type `6`; `dji_glasses` has an unsupported switch default; `libew_gls.so` has no `UavWa020UAV` class; `glass.json` has no `wa020_features`.
   - Therefore a dedicated `drone_type=124` entry **is accepted by `dji_sdrs_agent`** (slot 15 of 16), but G2 UI cannot display/select it without an alias or a reversible host hook. For a zero-host-hook first bench, alias the existing `drone_type=113` (`za530_lite`) entry to the new `pigeon_wa020` folder; G2 UI already knows 113.

3. **Pigeon CP selection fields (`STATIC`)**
   - `pigeon_za530/cp_RTOS.bin` has a 35-entry `u16` SDR-ID table at VA `0x102f7338` (file `0x2d7338`), ending at `0xbe01`; `g_sdr_id_tbl` length getter `0x102228bc` returns `35`. **WA020 `sdr_id 0x009e` is absent.**
   - `sdr_id_to_internal_type` (`0x10222e3c`) maps `0xbc01 -> 141 (0x8d)` and `0xbe01 -> 140 (0x8c)`; `is_za530_pro` (`0x101e2504`) tests `0xbc01`, `is_za530_lite` (`0x101e2534`) tests `0xbe01`.
   - The NVRAM flag getter (`0x102217d4`) reads payload offset `0x14f` (= file offset `0x16f` in `rta7_nvram_r2.bin`). Peer filter #1 (`0x101af350..0x101af3e8`) accepts `0xbc01` when flag=0 and `0xbe01` when flag=1; peer filter #2 (`0x102256c0..`) re-checks those plus internal type `140/141` and flag.
   - `cp_PHYS.bin` encodes local/peer IDs and capability records: `+0x12` revision, `+0x14` magic `0x51555555`, `+0x18` peer count, `+0x1c` peer entries, `+0x24` end magic `0x52555555`, and 40-byte capability records at `+0x800` and `+0x1000`. `za530` has two peers (`0xbc01`, `0xbe01`); `wa520` one (`0x8801`); `wm169_unit` one (`0x2828`).
   - Pigeon `cp_RTOS` has **no** `pigeon_current_type` / `wa020` string and no `0x009e` entry in its SDR-ID table; current type persistence is host-side only (`/cali/sdr/pigeon_current_type`). Pigeon behavior is selected by the loaded `cp.img` build plus the NVRAM flag byte.

4. **Runtime/codec/RC fields (`STATIC`)**
   - Pairing/radio-state strings are present in all three builds (`local_id … uav_id … sub_id`, states `idle`, `pair`, `connected`, `loss`, `erra7`, `errdsp`, `search`, `rach`, `glass`, `[pair]: pair done and success !`, `mu fsm … paired_cnt`, `dji_mu_clear_peer_info`). Addresses differ by build but the feature set is shared; no WA020-specific pairing state exists.
   - Video/codec glue is shared: `p1_app_dp_in_zv900.c`, `wl_codec_vdec`/`venc`/`menc`, H.264 decoder strings; the newer `za530`/`wa520` RTOS adds `wl_codec_vdec_alp_sei_skip_PM430` (absent in `wm169_unit`). The Pigeon `decode_cap` byte writer (`0xFFFC1100 + 0x9b = 0xFFFC119B`) is at `0x1023a3c8` with four callers (`0x100b1af0`, `0x100b1ce0`, `0x100b55b4`, `0x100b5794`), matching the previously documented `0x6d` off-by-one bug.
   - Pigeon `dji_hdvt_gnd` (inside `normal.img`, not host `/system/bin`) still has the media-capability whitelist `cmp r6,#0x42` / `cmp r6,#0x44` at `0x1366a` / `0x1366e` (code region `0x1348c..0x13800` byte-identical in 01.12/01.14/01.15); `drone_type 124` is not in it. Host E3T `libapp_util.so` continues to send `0x08/0x41` H.265 on SDR connect per [pigeon-o3-vs-o4-firmware.md](pigeon-o3-vs-o4-firmware.md).
   - **GFSK/RC:** no `GFSK`/`ELRS`/`nRF`/`0x0102`/`0x0605` strings exist in any Pigeon `cp.img` chunk (all 3 variants). The Pigeon RTOS does contain its own SDR RC paths (`fw_0E00_p1_sdr_rc_report_2`, `ThreadFcrTx: set sbus mode`, `hlc_state goto rc_r_gnd out of sync`, `pMsg->st_l1c_hlc_rc_in_sync_ind…`), and X164 has RRC/RC-cal/pair-id strings; these are shared across variants. The N3/G3 `1403`/nRF52810 GFSK path is not present here.

5. **W3 recommendation**
   - Start with **Candidate C** (stock CP, selection-only test): overlay `dji.json` with the **`za530_lite` alias** pointing `firmware_fold/firmware_nvram` to `pigeon_wa020` and `nvram_fold` to `nvram_wa020`; place stock `pigeon_za530/cp.img` + stock `pigeon_za530_lite/rta7_nvram_r2.bin` + informational `cp_info.txt` in `/vendor/modem_firmware/pigeon_wa020/` (or an overlay of it). Pre-seed `/cali/sdr/pigeon_current_type` with `za530_lite` (or set `multi_type_default` in the overlay) so service init auto-selects the folder. This avoids all UI/host-binary patches and preserves the stock PRAK-signed CP image.
   - Expected result: host switch/NVRAM pipeline and Pigeon boot with the selected CP can be validated; a full Neo 2 link is **unlikely** because Pigeon `za530` has no `0x009e` SDR table/peer entry and no WA020 CP/PHY behavior.
   - If W1/T2 concludes a selection-layer CP patch is worthwhile, W3 minimal patch targets are only the Pigeon identity/selection sites listed in §5.4 (sdr_id table / `sdr_id_to_internal_type` / peer filters / `PHYS` peer record); keep X164/X450/X451/M0IM/RFNV/SHRI untouched until W1 PHY/DSP evidence requires otherwise. Mark `PHYS` band/antenna flags `HYPOTHESIS`. A patched `cp.img` loses its PRAK signature and requires omitting `modem-pub_key` from the boot chain (or volatile LK bringup).

---

## 2. Local sources and reproduction

**Plaintext roots (read-only):**

- G2 host slot2: `/home/lenny/.opendji-safe/zv900/plaintext/01.15.0000/extracted/slot2/`
- Pigeon Linux rootfs (inside `normal.img`): `/home/lenny/.opendji-safe/zv900/plaintext/01.15.0000/extracted/pigeon/slot2/pigeon/normal_LRFS.rootfs/` (same as `/tmp/opencode/wt-wa020-t3/normal_0115/normal_LRFS.rootfs/` produced by `pigeon_unpack.py --extract-cpio`)
- o-gs key table used only via tooling: `/home/lenny/Projekt/raven-work/dji-firmware-tools` (`TBIE-2020-02`; key not embedded)

**Commands used (offline):**

```sh
cd /tmp/opencode/wt-wa020-pigeon
python3 tools/pigeon/pigeon_unpack.py list \
  /home/lenny/.opendji-safe/zv900/plaintext/01.15.0000/extracted/slot2/vendor/modem_firmware/pigeon_za530/cp.img
python3 tools/pigeon/pigeon_unpack.py extract \
  <slot2>/vendor/modem_firmware/pigeon_za530/cp.img \
  --ogs-path /home/lenny/Projekt/raven-work/dji-firmware-tools \
  --key-name TBIE-2020-02 --out /tmp/opencode/wt-wa020-t3/pigeon_za530
# same for pigeon_wa520, pigeon_wm169_unit and all cp-bearing variants
python3 tools/pigeon/pigeon_unpack.py extract \
  <slot2>/vendor/modem_firmware/pigeon/normal.img \
  --ogs-path /home/lenny/Projekt/raven-work/dji-firmware-tools \
  --key-name TBIE-2020-02 --out /tmp/opencode/wt-wa020-t3/normal_0115 --extract-cpio
sha256sum <slot2>/vendor/modem_firmware/pigeon_*/{cp.img,cp_info.txt,rta7_nvram_r2.bin}
arm-none-eabi-objdump -D -b binary -m arm --adjust-vma=0x10020000 ...
aarch64-linux-gnu-objdump -d <slot2>/system/bin/dji_sdrs_agent > /tmp/opencode/wt-wa020-t3/dji_sdrs_agent.dis
aarch64-linux-gnu-objdump -d <slot2>/system/lib64/libapp_util.so > /tmp/opencode/wt-wa020-t3/libapp_util.dis
arm-none-eabi-objdump -d <rootfs>/system/bin/dji_hdvt_gnd > /tmp/opencode/wt-wa020-t3/dji_hdvt_gnd.dis
```

**Host file hashes/sizes (`STATIC`):**

| File | Size | SHA-256 |
|---|---:|---|
| `/system/bin/dji_sdrs_agent` | 342,024 | `a06f8cd7fcb91199f87c8da7bf0c978b0e292d2689b7f93b492bc0449e96ac28` |
| `/system/bin/dji_glasses` | 271,160 | `caef81b2656708dbf7f801e81934cbc5954af8e7cebf35eec9fdf35ff1f22db4` |
| `/system/lib64/libapp_util.so` | 2,518,104 | `d95f25c66ed1455ca90a348747974d0b93765d1b3acc1b3f6d0847ab96ab0020` |
| `/system/lib64/libew_gls.so` | 68,174,600 | `633a688c921531e3b3e38f5cd2aba4bc9279a8bfacf9d40962d00013541e2d55` |
| `/system/lib64/libwlm.so` | 334,144 | `8ab86a9c4e8e1faa84fb16f05e807c109655dc8f34d4211591f5e5e9838aafc9` |
| `/system/etc/dji.json` | 183,969 | `ef9344d69b425727ef95817f23b784e8b5ee7e6000189dabd4cea446c1391c31` |
| `/system/etc/glass.json` | 4,798 | `d6721d70aa474a74cdc2018038925eca6fbbe2a5cabcbdff597e19fe0886b33f` |
| Pigeon `dji_hdvt_gnd` (in `normal.img`) | 373,656 | `e88d8c250de7aba7ae18a1846344186c171e1abfcf2171b475f36a72c6cfb920` |
| Pigeon `normal.img` (`01.15`) | 25,369,888 | `dd8ca0449f0a87cffb3216cfaaba4b6c206a9bf21bdbb3690e5c64deb2dcd2d9` |
| Pigeon `info.img` / `bootarea.img` | 544 / 188,416 | `e2d0828a…` / `fd40bf11…` |

---

## 3. Pigeon `cp.img` variant comparison (`STATIC`)

### 3.1 Container headers and chunk hashes

`pigeon_unpack.py list` (`IM*H v2 auth=PRAK enc=TBIE`, header 448, sig 256):

- `pigeon_za530/cp.img`: 6,318,496 B, `plain_cksum=0xb3a5d529`, `encr_cksum=0xf79912da`, SHA-256 `d5aea357e352af87da298e0863c7c4fdcde3c54eec59e448ec42a4fc927de77b`
- `pigeon_wa520/cp.img`: 6,316,736 B, `plain_cksum=0x556847dc`, `encr_cksum=0xe533f357`, SHA-256 `46ce46afde167c3c37fad08d29c3a06f7413004c89edc14805424c17b472b7b0`
- `pigeon_wm169_unit/cp.img`: 6,105,184 B, `plain_cksum=0x8c8c5f0b`, `encr_cksum=0x8e82e1c7`, SHA-256 `ddd96ef7305c23049a54b2c5b18de554ca425904118187511e07c64c274e03c9`

| Chunk | Load VA | `pigeon_za530` size / SHA-256 | `pigeon_wa520` size / SHA-256 | `pigeon_wm169_unit` size / SHA-256 | Dependency |
|---|---:|---|---|---|---|
| `RTOS` | `0x10020000` | 3,819,304 B `d0af8ce845ad9761ef5654957532026e471b66a5c4905f5c3ddbd1c1c1daf51b` | 3,817,968 B `a6398c8ffdb46cc73e0e222fe5ac75b0e468b2ea0263632cd7c835f320341cf6` | 3,634,792 B `5793416750487648257cecea2f26a2eba2916399484c5159bd6b8eb2a2f5abfd` | **variant-specific** (za530 vs wa520 +1,336 B; `Feb 12 2025` `19:45:02` vs `May  6 2024` `14:44:`; 10 / 7 unique printable strings vs wa520) |
| `M0IM` | `0x0fffc000` | 6,112 B `fae19f3ccedec42abec16c1e070851d5b68c2c62eddf95659993fed4c06d929b` | identical | identical | **shared across all 13 cp-bearing variants** |
| `X164` | `0x12804000` | 1,007,584 B `cc95d2969dffae0912ee1b23213463e69e1c86a953ce3be173092ee22ce603e7` | 1,007,168 B `bc08997d9f34c70e5910a6f1a3c5b0352493cee43eda0fa1794d976cc5796e66` | 996,768 B `a29f0280a567c93d7cfc21f88a9b22b4c0252e6f3cca3bc935ade302c533a7f6` | **variant-specific** (za530 vs wa520 87,592 differing bytes within min length; build tags `19:50:43` vs `14:49:36`, `Feb 12 2025` vs `May  6 2024`; same core strings incl. `RC CAL FAIL`, `pair id config error`, RRC strings) |
| `X450` | `0x12a04000` | 928,704 B `c3fc524e1e3dd39e563d4ec9f1d3c8c69dff62c040f578a0ad9a0d9d5b70ee2d` | 928,704 B `8368d4201e7f5097399d108a9b447887c494acc855dc5ca8b53cbb041c6db2e4` | 915,456 B `ed55ab231fb60d102b1002363791f4bb958a53d7fbb0c65e7cee7fe6481b8802` | **variant-specific**; za530 vs wa520 differ in **2 bytes only** at `0xdfeb8..0xdfeb9` (`67 5f` vs `46 53`) |
| `X451` | `0x12c04000` | 482,272 B `96f6606093998a66bdd849d687a2c143a888feffadf4a80a89c6a85a4219519c` | 482,272 B `9fffe53a8b7f34db03bbd7b032e1acfdd4a8b1f9ffc0dbf5698cfe07a5affb35` | 477,536 B `f072c4ec614668df9a55780166d01b42a1ecf5b6fb2cd31c97012240766f35d1` | **variant-specific**; za530 vs wa520 differ in **2 bytes only** at `0x733ac..0x733ad` (`67 5f` vs `46 53`) |
| `SHRI` | `0xfffc2000` | 56 B `abfe06630d8b61835cffc1653eb051f11b21cbd0e4b010a284a914f822716abc` | identical | identical | **shared across all 13** |
| `PHYS` | `0x0bbd6000` | 8,192 B `3f918e2c7deb57d628e5536c5ada0d37b7c19e86b7e8f1414b5602b34f0923c1` | 8,192 B `7621c0ed28e8c3937a3df1053d7cfed4bb65edbbb4f113ea273e40153e6b5ddd` | 8,192 B `eb2fed91e5ee7d5319e2ab417cd69bdcd9b6af2fceff220241c2d88e70bdb3dc` | **variant-specific** |
| `RFNV` | `0x0bb66000` | 65,536 B `bc75b12498a3c85f57eba9c1bd7d676a151055411d94659ae87abf559c6d2b14` | identical | identical | **shared across all 13** |

`pigeon_za530/cp.img` chunk offsets/sizes (`pigeon_unpack.py list`): `RTOS 0x00000000/0x3a4728`, `M0IM 0x003a4740/0x17e0`, `X164 0x003a5f20/0xf5fe0`, `X450 0x0049bf00/0xe2bc0`, `X451 0x0057eac0/0x75be0`, `SHRI 0x005f46a0/0x38`, `PHYS 0x005f46e0/0x2000`, `RFNV 0x005f66e0/0x10000`. `wa520` offsets shift with smaller `RTOS`: `RTOS 0/0x3a41f0`, `M0IM 0x3a4200`, `X164 0x3a59e0`, `X450 0x49b820`, `X451 0x57e3e0`, `SHRI 0x5f3fc0`, `PHYS 0x5f4000`, `RFNV 0x5f6000` (same 8 chunk load VAs).

All 13 cp-bearing variants (including `wa140`, `wa233`, `wm150_unit`, `wm162`, `wm169`, `wm170`, `wm260`, `wm2605`, `wm261`, `universal`) were decrypted and hashed; `M0IM`, `SHRI`, `RFNV` hashes were identical in every variant. `pigeon_wm169` and `pigeon_universal` also share the same `PHYS` hash (`d1d0ad22…`), while their `RTOS`/`X164`/`X450`/`X451` differ.

### 3.2 `PHYS` layout observed (`STATIC`)

`cp_PHYS.bin` (`0x0bbd6000`, 8,192 B) is read by `cp_RTOS` `read_cp_phys` (`0x101a59c0`) and callers (e.g. `0x1019c46c`: `r4==0 -> +0x1000`, `r4==1 -> +0x800`, `r4>1 -> +0x1800`, 40 B / 52 B records):

| Field (offset) | `pigeon_za530` | `pigeon_wa520` | `pigeon_wm169_unit` |
|---|---|---|---|
| `+0x00` local id/header | `c0 1c 00 00` | `c0 1c 00 00` | `c0 1c 00 00` |
| `+0x04` | `24 03 0f 09` | `24 03 0f 09` | `24 03 0f 09` |
| `+0x12` u16 revision | `0x0051` | `0x004f` | `0x0044` |
| `+0x14` start magic | `0x51555555` | `0x51555555` | `0x51555555` |
| `+0x18` peer count | `2` | `1` | `1` |
| `+0x1c` peer raw records | `01 bc 00 00 01 be 00 00` (`0xbc01`, `0xbe01`) | `01 88 00 00` (`0x8801`) | `28 28 00 00` (`0x2828`) |
| `+0x24` end magic | `0x52555555` | `0x52555555` | `0x52555555` |
| `+0x800` / `+0x1000` 40 B records | peers `0xbc01`/`0xbe01`, byte `+0x1f=0x22` | peer `0x8801`, byte `+0x1f=0x32`, `+0x14=0x0f` | peer `0x2828`, byte `+0x1f=0x22` |

`PHYS` is the per-variant local/peer/capability table; `za530` is the only G2 Pigeon PHYS among the inspected variants with two peers (`pro` and `lite`). None contains `0x009e`.

---

## 4. `pigeon_za530_lite`, `cp_info.txt` and NVRAM resolution (`STATIC`)

### 4.1 Why `pigeon_za530_lite/cp_info.txt` points at `glass_for_wa520`

- `/vendor/modem_firmware/pigeon_za530_lite/` contains only:
  - `cp_info.txt` 137 B SHA-256 `e90fa94685164d2eca91d4b425560965e756d886e35673971fdc168d0816035e`, text:
    `bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_wa520/pigeon_release_candidate_zv900_glass_for_wa520_20230106222107`
  - `rta7_nvram_r2.bin` 2,096 B SHA-256 `0933de823222f771ee12fd2a6219f09962381ea7066fb9eaf145f9ef708162ec`
  - **no `cp.img`, no `normal.img`**.
- The same stale `glass_for_wa520 ... 20230106222107` line appears in `pigeon_za530_lite` from its first appearance (`01.11.0000`) through `01.15.0000`; the real `pigeon_wa520/cp_info.txt` in `01.15` points at `...20240506145354`. `cp_info.txt` is build provenance copied from an older WA520 candidate; `strings`/grep find **zero** `cp_info.txt` references in `dji_sdrs_agent`, `dji_glasses`, `libapp_util.so`, `libwlm.so` (the few `cp_info` hits in other host binaries are unrelated netd/liblte strings). It is **not parsed** by the selection path.
- `pigeon_za530_lite` has no CP because it is deliberately a **NVRAM alias**: `dji.json` entry `drone_type=113` (`za530_lite`) uses `firmware_fold: "pigeon_za530"` (same `cp.img` as O4 Pro/lite) and `firmware_nvram: "pigeon_za530_lite"` to select the lite NVRAM.

### 4.2 NVRAM file differences and CRC verification

`pigeon_za530`, `pigeon_wa520`, `pigeon_wm169_unit`, `pigeon_wa140`, `pigeon_wa233`, `pigeon_wm169` all have identical `rta7_nvram_r2.bin` (2,096 B, SHA-256 `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c`). `pigeon_za530_lite/rta7_nvram_r2.bin` differs in exactly 3 bytes:

| Offset | `pigeon_za530` | `pigeon_za530_lite` |
|---:|---|---|
| `0x16f` | `0x00` | `0x01` |
| `0x81e..0x81f` (LE CRC-16) | `42 5b` (`0x5b42`) | `d3 bf` (`0xbfd3`) |

**CRC (`STATIC`, verified both files):** `sa_check_nvram_file` (`0x20598`) reads the whole file, calls `duss_util_crc16_verify(buf+0x20, size-0x30, 0x3692)`; for a 2,096 B (`0x830`) file this processes `0x20..0x81d` (length `0x800-2 = 0x7fe`) with initial state `0x3692` and compares the last two bytes of that payload (`0x81e..0x81f`) in LE. `duss_util_crc16_calc`/`verify` in `libduml_util.so` at `0x1d1d8`/`0x1d264` use the reflected table at VA `0x5f15c` (file offset `0x5e15c`, `0x1189` for index 1; poly `0x1021`; the bit-reversed equivalent initialization is `0x496c`). Both files validate exactly with either form.

The byte `0x16f` is read by `cp_RTOS` `0x102217d4` (`ldrb r0,[r0,#0x14f]` from the NVRAM payload, i.e. file `0x20+0x14f = 0x16f`). Flag `0` selects the `za530_pro` branch (`0xbc01`), flag `1` selects the `za530_lite` branch (`0xbe01`); see §3.2/§5.1.

### 4.3 Exact host NVRAM path resolution (`dji_sdrs_agent`)

`dji.json` `multi_type_compatibility.firmware_path` (G2 `01.15`):
`multi_default=/vendor/modem_firmware/pigeon/`, `nvram_default=/cali/sdr/nvram/`, `multi_firware=/vendor/modem_firmware/`, `nvram_firmware=/cali/sdr/`.

Disassembly (`STATIC`) maps config offsets `[+1048]` = `multi_default`, `[+1056]` = `nvram_default`, `[+1064]` = `multi_firware`, `[+1072]` = `nvram_firmware`. For a support entry `{firmware_fold, firmware_nvram?, nvram_fold}`:

1. `sa_check_pigeon_firmware`:
   - `/vendor/modem_firmware/<firmware_fold>/cp.img` (and `normal.img` only when `switch_ap_mask != 0`; G2 is 0).
   - `/vendor/modem_firmware/<firmware_nvram if non-empty else firmware_fold>/rta7_nvram_r2.bin` via `sa_check_nvram_file` (CRC check).
2. `sa_check_nvram_integrity` (`0x1f474`):
   - checks `/cali/sdr/<nvram_fold>/rta7_nvram_r2.bin` (`%s%s/%s` = `nvram_firmware` + `nvram_fold` + `rta7_nvram_r2.bin`);
   - if missing or CRC-invalid, copies from the vendor NVRAM path above (`sa_mulit_type_copy_file`) and verifies CRC again;
   - creates parent directories as needed.
3. `sa_copy_fw_to_pigeon_default`: copies `/vendor/modem_firmware/<firmware_fold>/cp.img` -> `/vendor/modem_firmware/pigeon/cp.img` (MD5 logged/checked).
4. `sa_copy_nvram_to_cali_default`: copies `/cali/sdr/<nvram_fold>/rta7_nvram_r2.bin` -> `/cali/sdr/nvram/rta7_nvram_r2.bin`.
5. `sa_update_multi_drone_type` (`0x1dd5c`): writes `drone_name` to `/cali/sdr/pigeon_current_type`.
6. `sa_multi_type_init` (`0x1a960`) reads `/cali/sdr/pigeon_current_type` (built as `nvram_firmware` + literal `pigeon_current_type` at `0x37c81`); compares against `drone_name` strings in `support_type`; if missing writes `multi_type_default` (`wm169`) and uses that; then **calls `sa_switch_multi_firmware` and `sa_update_multi_drone_type` automatically at `0x1c184`/`0x1c1a0`** when `status != 0` (a failure here aborts init, so stage files/current marker before restarting the agent). The stock `/vendor/modem_firmware/pigeon/` tree contains no `cp.img`/`rta7_nvram_r2.bin`; the agent creates them at service start/switch (it remounts `/vendor` rw around the copy and ro after). The Pigeon rootfs `/system/etc/dji.json` has no `multi_type` section; the host `/system/etc/dji.json` is the selector.

For `pigeon_za530_lite` specifically:
- CP source = `/vendor/modem_firmware/pigeon_za530/cp.img`;
- vendor NVRAM source = `/vendor/modem_firmware/pigeon_za530_lite/rta7_nvram_r2.bin`;
- cali cache = `/cali/sdr/nvram_za530_lite/rta7_nvram_r2.bin`;
- active = `/vendor/modem_firmware/pigeon/cp.img` + `/cali/sdr/nvram/rta7_nvram_r2.bin`;
- current marker = `/cali/sdr/pigeon_current_type` containing `za530_lite`.

---

## 5. Pigeon runtime mapping (`STATIC`)

### 5.1 Product/drone_type/sdr_id selection sites in `pigeon_za530/cp_RTOS.bin`

| VA / file offset | Symbol/role | Observed behavior |
|---|---|---|
| `0x102228bc` / `0x2028bc` | `get_sdr_id_tbl_len` | `mov r0,#35`; 35 entries |
| `0x102f7338` / `0x2d7338` | `g_sdr_id_tbl` (35 × `u16`, xref literal at `0x102230d4` / `0x2030d4`) | `0x1cc0, 0x8001, …, 0xbc01, 0xbe01`; **`0x009e` absent** |
| `0x102228c4` / `0x2028c4` | `sdr_id_to_idx` | loops 0..len-1 over table |
| `0x10222910` / `0x202910` | `idx_to_sdr_id` | returns `0xfefe` out of range |
| `0x101e2504` / `0x1c2504` | `is_za530_pro` | matches `r0 == 0xbc01` (`mvn r2,#0xbc00`) |
| `0x101e2534` / `0x1c2534` | `is_za530_lite` | matches `r0 == 0xbe01` (`mvn r2,#0xbe00`) |
| `0x10222e3c` / `0x202e3c` | `sdr_id_to_internal_type` | maps `0xbc01 -> 141 (0x8d)` at `0x10222f38`, `0xbe01 -> 140 (0x8c)` at `0x10222f50`; `0x2828 -> 124` at `0x10222ed0`; fallback `0xff`; **no `0x009e`** |
| `0x102217d4` / `0x2017d4` | NVRAM flag getter (`payload+0x14f`, file `0x16f`) | returns flag byte; setter at `0x102217ec` |
| `0x101af350..0x101af3e8` | peer filter #1 (`is_zv900 && flag`) | flag 0 -> expects `0xbc01`; flag 1 -> expects `0xbe01` |
| `0x102256c0..0x10225788` | peer filter #2 | accepts internal type `0x7c` unconditionally; internal type `0x8c` requires flag=1; internal type `0x8d` requires flag=0 (also accepts types 1/2/8 earlier in the function) |
| `0x101a59c0` | `read_cp_phys` (`0x0bbd6000` + offsets) | reads 40 B records from `+0x800`/`+0x1000` (see §3.2) |

No host `drone_type`/`drone_name` lookup string or `wa020` string exists in Pigeon `cp_RTOS`; the 35-entry SDR-ID table and peer filters have no `0x009e` entry, and variant selection is via CP binary identity + `PHYS` + NVRAM flag.

### 5.2 Pairing/radio state

Present in all three RTOS builds:
- `0x101d9a1c` (`za530`) `local_id %d remote_id[0] %d remote_id[2] %d uav_id %d sub_id %d`
- `0x101d9a5c..0x101d9aac` state strings `idle`, `pair`, `connected`, `loss`, `erra7`, `errdsp`, `search`, `rach`, `glass`
- `0x101da1d4` `[pair]: pair done and success !`, `0x1021773c` `mu fsm[%d]=%d, paired_cnt=%d, main fsm=%d,…`, `0x10219b0c` `e_pair_state < E_MAX_PAIR_STATE_NUM`, `0x1021f518` `dji_mu_clear_peer_info`
- `0x101b12b8` `[0x%x] rcv peer_req from gnd[%d]=%x, band_support=%d`, `0x101b1cfc` `[0x%x] gnd=%x, peer to connect`, `0x101b2794` `[0x%x] state=%d, uav peer to connect`

`wa520` has the same strings at shifted addresses (e.g. `local_id` `0x101d9848`, `[pair]` `0x101da000`); `wm169_unit` also contains them (`0x101cc52c`, `0x101ccce4`). No WA020-specific pairing/radio state was found. Shared boot status `uav_or_gnd` at `0xFFFC1130` is set from the image's ground role (architecture doc); no `wa020` override in `cp_RTOS`.

### 5.3 Video/codec and GFSK/RC fields

- Video glue path `p1_app_dp_in_zv900.c` (`0x1008a4fb` in `za530`, same string in `wa520`/`wm169_unit`) is shared; `wl_codec_vdec`/`venc`/`menc`, H.264 decode strings are shared.
- `wl_codec_vdec_alp_sei_skip_PM430` at `0x102fe994` (`za530`) / `0x102fe454` (`wa520`) is **absent** in `wm169_unit` — an O4-era build feature, not a WA020 field.
- `decode_cap` byte writer at `0x1023a3c8` (`ldr r1,=0xfffc1100; strb r0,[r1,#0x9b]`, i.e. `0xFFFC119B`) and callers `0x100b1af0`, `0x100b1ce0`, `0x100b55b4`, `0x100b5794`; prior finding's `0x6d` off-by-one still applies. Pigeon `dji_hdvt_gnd` `media_cap_notify_decode` compares `drone_type` to `#0x42` and `#0x44` at `0x1366a`/`0x1366e` (and `#0x44` at `0x13898`); no `124`/WA020 path. Host E3T `libapp_util.so` sends DUSS `0x08/0x41` with hardcoded `0x02` (H.265) on SDR connect per [pigeon-o3-vs-o4-firmware.md](pigeon-o3-vs-o4-firmware.md).
- RC/SDR fields shared: `fw_0E00_p1_sdr_rc_report_2` (`0x101a3d4c`), `ThreadFcrTx: set sbus mode = %d` (`0x100f76fc`), `hlc_state goto rc_r_gnd out of sync` (`0x101a5430`), `pMsg->st_l1c_hlc_rc_in_sync_ind.u8_master_slave_flag == 1` (`0x1019fbf8`); X164 has `RC CAL FAIL`, `pair id config error`, `Warning: Last UL RRC not finish!`, `mu rrc …`.
- **No `GFSK` / `ELRS` / `nRF` / `0x0102` / `0x0605` / `S13` strings** in `cp_RTOS`, `cp_M0IM`, `cp_X164`, `cp_X450` or `cp_X451` for any of the three variants. `M0IM` (shared 6,112 B) contains generic UART/SPI/PWM/watchdog/vsync/MPU6500 code only (`test_uart`, `MPU6500 chipid`, `Enter SPI IRQ`, etc.). The G3/N3 `1403`/nRF52810 GFSK path is separate from G2 Pigeon.

### 5.4 Minimal W3 selection-layer patch inventory (only if W1 requires it)

For a Candidate A/minimal patch based on stock `pigeon_za530` (`STATIC` sites verified above; exact patch bytes are W3 work):
1. Add `0x009e` to the Pigeon `sdr_id` table (35-entry table at `0x102f7338`; either extend length/data or repoint the sole literal at `0x102230d4`; note `sdr_id_to_idx`/`idx_to_sdr_id` cap by table length).
2. Make `sdr_id_to_internal_type` (`0x10222e3c`) return a valid internal type for `0x009e` (currently `0xff`), and adjust `is_za530_lite` (`0x101e2534`) / peer filter #1 (`0x101af3b8`) / filter #2 (`0x10225704`) to accept `0x009e` instead of only `0xbc01`/`0xbe01` when the lite flag (`0x16f=1`) is set.
3. Update `cp_PHYS.bin` peer list (`+0x18/+0x1c`) and the 40-byte capability records (`+0x800`, `+0x1000`) to advertise `0x009e` as a peer. Antenna/band bitfields (`+0x14`, `+0x1f`, etc.) are **`HYPOTHESIS`** until W1/T2 or bench evidence; do not copy values blindly.
4. Use the lite NVRAM (`pigeon_za530_lite/rta7_nvram_r2.bin`, flag `0x16f=1`, CRC `0xbfd3`) or a repacked NVRAM with recomputed CRC-16; keep `PRAK` re-encryption/`plain_cksum` verification via `tools/pigeon`.
5. Leave `M0IM`/`SHRI`/`RFNV` unchanged (shared), and leave `X164`/`X450`/`X451` and codec/RC logic unchanged unless W1 identifies a concrete PHY/DSP requirement.

---

## 6. G2 `01.15.0000` host selection and whitelist analysis (`STATIC`)

### 6.1 `dji_sdrs_agent` — dynamic `dji.json` parser, no aircraft whitelist

- `strings`/disassembly contain `/system/etc/dji.json`, `cJSON_Parse`, `cJSON_GetObjectItem`, `cJSON_GetArrayItem`, `cJSON_GetArraySize`, `cJSON_Delete`; `sa_multi_type_init` (`0x1a960`) parses the JSON at service start. No other host binary embeds the multi-type parsing loop.
- `sa_get_multi_type_info_from_json` reads:
  - `firmware_path.{multi_default,nvram_default,multi_firware,nvram_firmware}` into config `+1048/+1056/+1064/+1072`;
  - `multi_type_list.multi_type_default` (string); `support_type` array; `status` (nonzero enables); `switch_ap_mask` (byte; G2=0).
- `support_type` capacity check: at `0x1ae68` `cmp w22,#0x11`; count > 16 takes error branch and logs `support_type table larger %d>%d` with max `0x10`; 14 current entries leave **2 free slots**.
- Parse loop (`0x1b1e8..0x1b3a8`) requires numeric `drone_type`/`sdr_id`, string `drone_name`, string `firmware_fold`, optional string `firmware_nvram` (NULL -> empty at runtime), string `nvram_fold`. Runtime table at BSS `0x626b4`, stride `0x84` (132 B), count at `0x626b0`; layout: `+0x00` u16 `drone_type`, `+0x02` u16 `sdr_id`, `+0x04` `drone_name[32]`, `+0x24` `firmware_fold[32]`, `+0x44` `firmware_nvram[32]`, `+0x64` `nvram_fold[32]`.
- Dynamic lookups verified:
  - `sa_update_multi_drone_type` (`0x1dd5c`; logs under `sa_get_type_string_by_drone_type`) scans `drone_type` and resolves `drone_name` for the current-type file;
  - `sa_event_multi_type_get_fw_info` serializes each runtime table entry as 66-byte (`0x42`) records (`0x1faec..0x1fc28` loop) and responds; no fixed switch;
  - `sa_convert_drone_type_2_sdr_id` and `sa_convert_sdr_id_2_drone_type` (table-scan loops at `0x1faf0..0x1fb08` and `0x1fd40..0x1fd58`) scan the same table; no hardcoded IDs.
- `sa_switch_multi_firmware` (0x1c420) runs steps: `sa_check_pigeon_firmware` -> `sa_firmware_md5_capture` -> `sa_check_nvram_integrity` -> `sa_copy_fw_to_pigeon_default` -> `sa_copy_nvram_to_cali_default` (exact paths in §4.3). It runs `mount -o remount,rw/ro` around the vendor copy and copies the selected `cp.img` over `/vendor/modem_firmware/pigeon/cp.img`; it verifies NVRAM CRC and CP MD5 but does **not** verify PRAK signature (signature enforcement is in Pigeon LK/bootctrl when `modem-pub_key` is flashed).
- DUSS side: `sa_event_multi_type_switch_fw` log `recv switch cmd(0x0681)`; `sa_event_multi_type_req` `0x0676`; current type and support list are reported dynamically.
- Init auto-switch: after reading/validating `/cali/sdr/pigeon_current_type` (or default `wm169`), `sa_multi_type_init` at `0x1c184` calls `sa_switch_multi_firmware(current_type)` and `sa_update_multi_drone_type(current_type)`; `clr_factory_dat_zv900.sh` removes `/cali/sdr/pigeon_current_type` to reset factory default.

**Conclusion:** `dji.json` is read dynamically at service init; there is **no hardcoded `drone_type`/`sdr_id` whitelist inside `dji_sdrs_agent`** for selection. A new entry works at the agent layer as long as `support_type` count <=16 and files/CRC/paths resolve.

### 6.2 Application/UI stack — hardcoded model whitelist

- **`/system/lib64/libapp_util.so`** (symbols present, AArch64, static switch tables):
  - `productToFeatureTag(DJI_DRONE_TYPE)` (`0x1a37d4`) handles only `61,68,73,80,84,86,90,93,94,104,113,114` (+ `253` special); default returns `wm169_features` (`0x21dafb`). `124` -> `wm169_features`.
  - `droneIdToName` (`0x1a492c`) handles the same range and special `253/254`; `124` falls to `drone_type_unknown` (`0x21deef`).
  - `ProductManager::changeNativeTypeIntoEwType` (`0x1aaabc`): `113 -> 16`, `114 -> 17`, `104 -> 15`, `94 -> 13`, `93 -> 14`, etc.; default `6`. `124 -> 6`.
  - `ProductManager::changeNativeTypeIntoMediaBinderType` (`0x1ab25c`): same range; default `6`. `124 -> 6`.
  - `configNewDroneType` (`0x1aab5c`) / `configNewDroneTypeWithRelay` (`0x1abc8c`) use the same native-type set; no WA020 name/feature.
- **`/system/bin/dji_glasses`** (`271,160 B`): contains hardcoded product switch logs for `WM169, WA233, WA520, ZA530, ZA5305, WA521, WA140, WM169 unit, WM170, WM260, WM2605, WM261, WM162, WM150, UNIVERSAL` (`0x33e31..0x3411b`), `gs_get_product_type_value` reads database item `0x3a` (`user_settings_wrapper_get_item_UAV`) and maps via a switch table with range `0x3d..0x72` (`0x1f284 cmp #0x35`), and `gs_set_product_type_value` has an unsupported default (`gs_product: unsupported drone type(= %d)`). There is no `WA020`/`124` case.
- **`/system/etc/glass.json`**: `features` keys are exactly 14 names (`wm169_features`, `wa233_features`, `wa520_features`, `wa521_features`, `wa140_features`, `wm162_features`, `wm169_unit_features`, `za530_features`, `za5305_features`, `wm150_features`, `wm170_features`, `wm260_features`, `wm2605_features`, `wm261_features`); no `wa020_features`.
- **`/system/lib64/libew_gls.so`**: Embedded Wizard UAV classes include `UavWa140UAV`, `UavWa233UAV`, `UavWa520UAV`, `UavWm150UAV`, `UavWm162UAV`, `UavWm169UAV`, `UavWm169unitUAV`, `UavWm170UAV`, `UavWm2605UAV`, `UavWm260UAV`, `UavWm261UAV`, `UavZa5305UAV`, `UavZa530UAV` — **no `UavWa020UAV`**.
- **`/system/lib64/libwlm.so`**: product-name table has `ZA530_PR0`, `ZA530_LITE` (and other old names) but no `WA020`; `libwlm.so` has no `multi_type` selection logic.
- **`/system/etc/dji.json`** has no `wa020` string; `pigeon_za530_lite` is the only entry using the split `firmware_fold`/`firmware_nvram` form.

**Bottom line:** Adding a 15th `drone_type=124` entry is syntactically accepted by `dji_sdrs_agent`, but G2 UI/application code would treat 124 as unknown (`drone_type_unknown`, `wm169_features`, EW type 6, unsupported switch) unless a reversible host hook (`LD_PRELOAD`/patch of `libapp_util.so`/`dji_glasses`/`libew_gls.so`, or overlay table) is added. For a first bench, **aliasing the existing 113 entry** is the zero-host-hook path.

---

## 7. Proposed exact layout, `dji.json` entries and reversibility

### 7.1 Directory/file layout

```text
# Staged/overlay source (recommended; no persistent /system write):
/data/odji/wa020/
├── dji.json                              # modified copy of /system/etc/dji.json
└── pigeon_wa020/
    ├── cp.img                            # Candidate C: stock pigeon_za530/cp.img
    ├── cp_info.txt                       # informational only
    └── rta7_nvram_r2.bin                 # stock pigeon_za530_lite/rta7_nvram_r2.bin

# Runtime view expected by dji_sdrs_agent (stock paths or overlay):
/vendor/modem_firmware/pigeon_wa020/
├── cp.img                                # 6,318,496 B, SHA-256 d5aea357… (Candidate C)
├── cp_info.txt                           # 137 B (not parsed)
└── rta7_nvram_r2.bin                     # 2,096 B, SHA-256 0933de82…, flag 0x16f=1, CRC 0xbfd3

/cali/sdr/nvram_wa020/rta7_nvram_r2.bin   # auto-created/copied from vendor by sa_check_nvram_integrity
/cali/sdr/pigeon_current_type             # drone_name string (e.g. "za530_lite" or "wa020")
/vendor/modem_firmware/pigeon/cp.img      # active copy written by sa_copy_fw_to_pigeon_default
/cali/sdr/nvram/rta7_nvram_r2.bin         # active copy written by sa_copy_nvram_to_cali_default
```

Candidate C file choices (`STATIC` hashes verified):
- `cp.img`: copy of `/vendor/modem_firmware/pigeon_za530/cp.img` (`d5aea357e352af87da298e0863c7c4fdcde3c54eec59e448ec42a4fc927de77b`, 6,318,496 B). Unmodified PRAK-signed image; keeps the stock Pigeon `za530` RTOS/PHYS peers (`0xbc01`, `0xbe01`), no `0x009e`; expected to boot but unlikely to link Neo 2.
- `rta7_nvram_r2.bin`: copy of `/vendor/modem_firmware/pigeon_za530_lite/rta7_nvram_r2.bin` (`0933de82…`, flag `0x16f=1`, CRC `0xbfd3`) to match `za530_lite`/113 lite semantics and peer `0xbe01`. (Stock `pigeon_za530/rta7_nvram_r2.bin`, `8126b822…`, flag=0/CRC `0x5b42`, is the pro flag alternative.)
- `cp_info.txt`: copy stock `pigeon_za530/cp_info.txt` (`31145d8e…`, 137 B) or a new informational line; never parsed. Do not expect any code to read it.
- No `pigeon_wa020/normal.img` needed: `switch_ap_mask=0` keeps `/vendor/modem_firmware/pigeon/normal.img`.

### 7.2 Recommended zero-host-hook `dji.json` patch (Candidate C; alias 113)

This keeps `libapp_util.so`, `dji_glasses`, `libew_gls.so`, `glass.json` untouched and uses the stock UI `za530_lite` slot. Exact diff against G2 `01.15.0000` `/system/etc/dji.json` (lines 2140..2156):

```diff
--- a/system/etc/dji.json
+++ b/system/etc/dji.json
@@ -2154,3 +2154,3 @@
                         {"drone_type":  114, "sdr_id": 48129, "drone_name": "za530_pro", "firmware_fold": "pigeon_za530",      "nvram_fold": "nvram_za530"},
-                        {"drone_type":  113, "sdr_id": 48641, "drone_name": "za530_lite","firmware_fold": "pigeon_za530",      "nvram_fold": "nvram_za530_lite", "firmware_nvram": "pigeon_za530_lite"}
+                        {"drone_type":  113, "sdr_id": 48641, "drone_name": "za530_lite","firmware_fold": "pigeon_wa020",      "nvram_fold": "nvram_wa020", "firmware_nvram": "pigeon_wa020"}
                     ]
```

(For boot auto-selection without UI/DUSS, either pre-seed `/cali/sdr/pigeon_current_type` with `za530_lite` or change line 2140 `"multi_type_default": "wm169"` to `"za530_lite"` in the overlay.)

### 7.3 Dedicated 15th `drone_type=124` `dji.json` entry (agent-native, UI needs hook/alias later)

Canonical entry (fits slot 15/16; `firmware_nvram` is optional because it falls back to `firmware_fold`, but including it is explicit):

```json
{"drone_type": 124, "sdr_id": 158, "drone_name": "wa020",
 "firmware_fold": "pigeon_wa020", "nvram_fold": "nvram_wa020",
 "firmware_nvram": "pigeon_wa020"}
```

Exact diff snippet:

```diff
--- a/system/etc/dji.json
+++ b/system/etc/dji.json
@@ -2154,3 +2154,4 @@
                         {"drone_type":  114, "sdr_id": 48129, "drone_name": "za530_pro", "firmware_fold": "pigeon_za530",      "nvram_fold": "nvram_za530"},
-                        {"drone_type":  113, "sdr_id": 48641, "drone_name": "za530_lite","firmware_fold": "pigeon_za530",      "nvram_fold": "nvram_za530_lite", "firmware_nvram": "pigeon_za530_lite"}
+                        {"drone_type":  113, "sdr_id": 48641, "drone_name": "za530_lite","firmware_fold": "pigeon_za530",      "nvram_fold": "nvram_za530_lite", "firmware_nvram": "pigeon_za530_lite"},
+                        {"drone_type": 124, "sdr_id":   158, "drone_name": "wa020",    "firmware_fold": "pigeon_wa020",    "nvram_fold": "nvram_wa020", "firmware_nvram": "pigeon_wa020"}
                     ]
```

- `sa_switch_multi_firmware(124)` / `sa_update_multi_drone_type(124)` work at the agent layer (`drone_name` -> `/cali/sdr/pigeon_current_type` = `wa020`).
- `libapp_util.so`/`dji_glasses`/`libew_gls.so` will not display/select `124` as a known UAV; if a dedicated 124 UI is required, add a reversible `LD_PRELOAD` shim mapping `124 -> 113/16` (or patch the host table) plus optionally a `glass.json` `wa020_features` entry. Prefer the §7.2 alias for initial bench.

### 7.4 Reversible application / no signed OTA or `/system` write

All paths below are `STATIC` design; runtime feasibility on the G2 kernel/SELinux is **`HYPOTHESIS`**, to be verified in W4 before any change.

1. **Overlay `dji.json` (no `/system` write):**
   - Stage `/data/odji/wa020/dji.json`; bind-mount it over `/system/etc/dji.json` (`mount --bind /data/odji/wa020/dji.json /system/etc/dji.json`), or use an overlayfs on `/system/etc` with `/data/odji/wa020/upper`.
   - `dji_sdrs_agent` reads the JSON at service init (`sa_multi_type_init`), so restart `dji_sdrs_agent` after mounting; unmounting and restarting restores stock JSON. Do not use an OTA/update package.
2. **Vendor firmware/NVRAM tree (avoid persistent `/vendor` mutation):**
   - Preferred: overlayfs `lowerdir=/vendor/modem_firmware` + `upperdir=/data/odji/wa020/vendor_upper` + `workdir=/data/odji/wa020/vendor_work` mounted on `/vendor/modem_firmware`; place `pigeon_wa020/{cp.img,cp_info.txt,rta7_nvram_r2.bin}` in the upperdir. Agent writes to active `/vendor/modem_firmware/pigeon/cp.img` then copy-up into upperdir; lower stock remains untouched. Unmount + delete `/data/odji/wa020/vendor_upper` restores stock.
   - Alternative if overlayfs is unavailable: keep files under `/data` and use a reversible host hook (`LD_PRELOAD` shim for `dji_sdrs_agent` intercepting `open/openat/access/stat/mkdir` and path rewriting `/system/etc/dji.json`, `/vendor/modem_firmware/pigeon_wa020`, `/vendor/modem_firmware/pigeon/`, `/cali/sdr/` to `/data/odji/wa020/...`). This is **`HYPOTHESIS`**; service launch environment/SELinux must be validated in W4. If instead copying directly into `/vendor`, record hashes/backups of all touched `/vendor` files and restore byte-exact.
   - Note: `/vendor/modem_firmware/pigeon/cp.img` and `/cali/sdr/nvram/rta7_nvram_r2.bin` are generated/overwritten by the switch flow even on stock startup; include them in baseline/restore. The agent itself remounts `/vendor` rw then ro, and creates `/cali/sdr/nvram_wa020/` and `/cali/sdr/pigeon_current_type` (both removable).
3. **Calibration side effects:** `/cali/sdr/nvram_wa020/rta7_nvram_r2.bin` is created on first integrity check; `/cali/sdr/pigeon_current_type` is written with the entry's `drone_name`; cleanup is `rm -rf /cali/sdr/nvram_wa020 /cali/sdr/pigeon_current_type` plus restore `/cali/sdr/nvram/rta7_nvram_r2.bin` from backup. `clr_factory_dat_zv900.sh` already deletes `pigeon_current_type`.
4. **PRAK signature caveat:** Candidate C uses an unmodified stock `pigeon_za530/cp.img` (valid PRAK signature), preserving the stock bootctrl/pubkey path. Any W3 patched `cp.img` becomes unsigned relative to PRAK; the stock `dji.json` fastboot list flashes `modem-pub_key` (`/vendor/modem_firmware/pigeon/bootarea.img`) before `modem-package`, so a patched CP must be loaded via the volatile LK path omitting `modem-pub_key` (or an overlay omitting that fastboot entry), never via a signed OTA/`/system` write. See [pigeon-zv900-architecture.md](pigeon-zv900-architecture.md) §2c/§7.

---

## 8. Risks and open items

- **Selection vs functionality (`STATIC`):** `dji.json` alias/dedicated entry only makes the agent copy/select `pigeon_wa020/cp.img` + NVRAM and reset Pigeon. It cannot add `0x009e` to Pigeon `cp_RTOS`/`PHYS`; Candidate C is expected to boot as `za530_lite` behavior but likely not to link a Neo 2 (`sdr_id 0x009e` absent from the 35-entry table and peer filters). This is a selection-path test, not a proof of Neo 2 compatibility.
- **UI whitelist:** dedicated `drone_type=124` accepted by `dji_sdrs_agent` but unknown to `libapp_util.so`/`dji_glasses`/`libew_gls.so`/`glass.json`; requires alias (recommended) or reversible host shim (`LD_PRELOAD`/patch). `dji_glasses` also reads `us_uav.db`/`user_settings_wrapper_get_item_UAV` item `0x3a`; DB/UI state must be considered in W4.
- **PHYS/PHY compatibility:** `cp_PHYS` band/antenna capability bitfields (`+0x14`, `+0x1f`, etc.) between `za530`/`wa520`/future `wa020` are not decoded to full RF meaning; W1/T2 delta report remains the Go/No-Go owner for PHY/CP compatibility. Do not assume `X450`/`X451` 2-byte delta means full PHY equivalence.
- **Codec/RC:** Pigeon `dji_hdvt_gnd` whitelist (`0x42`/`0x44`) excludes `124`; host `0x08/0x41` H.265 path and Pigeon `0x6d` off-by-one remain prior known issues. No GFSK/ELRS/nRF path exists in Pigeon `cp.img`; G2 RC behavior for Neo 2 must be verified separately (air/RC path in W4/W5, not assumed from N3/G3).
- **Overlay feasibility:** Bind-mount/overlayfs/LD_PRELOAD behavior on G2 Android 9/SELinux and service restart path are not tested in this offline W2; W4 baseline must check `/proc/filesystems`, mount permissions, SELinux denial and stock recovery. No hardware was touched for this report.
- **Signature/boot risk:** Never flash `modem-pub_key` with a patched CP; retain stock backups and Assistant 2 recovery; no OTA/system writes in this design.

---

## 9. Evidence index (STATIC unless noted)

- `findings/sdr/pigeon-zv900-architecture.md` — Pigeon boot, `dji.json` bootctl, shared block, LK/signature gate (`LIVE` + `STATIC`).
- `findings/sdr/pigeon-o3-vs-o4-firmware.md` — earlier O3/O4 Pigeon variant table, `switch_ap_mask: 0`, `0x08/0x41` senders, decode_cap off-by-one (`STATIC` + `LIVE`).
- `findings/o4/o4plus-avata360-g3-binding.md` — G3 `drone_type 124` / `sdr_id 158` / `wa020` mapping and `uav_current_product_type` distinction (`STATIC` + public).
- Local `pigeon_za530`, `pigeon_wa520`, `pigeon_wm169_unit`, `pigeon_za530_lite` files under `/home/lenny/.opendji-safe/zv900/plaintext/01.15.0000/extracted/slot2/vendor/modem_firmware/` (hashes above).
- `dji_sdrs_agent`, `dji_glasses`, `libapp_util.so`, `libew_gls.so`, `libwlm.so`, `glass.json`, `dji.json` under the same slot2 root; Pigeon `dji_hdvt_gnd` from `extracted/pigeon/slot2/pigeon/normal_LRFS.rootfs/system/bin/`.
