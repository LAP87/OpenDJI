# Porting `WA020` (DJI Neo 2) to Goggles 2 (`ZV900` / Pigeon) — Offline Feasibility, Static Delta & Prototype

**Date:** 2027-01-02  
**Status:** **STATIC** offline reverse engineering + **REPLAY** synthetic/container verification (Gates G0–G2 passed offline) + **LIVE** W4 read-only baseline & passive stock G2 vs Neo 2 RF capture; **HYPOTHESIS** for unverified air-side capability/pairing behavior under `0xa8c1`; **W5 volatile LK bringup remains owner-gated and untested**.  
**Workplan:** [`docs/pigeon-wa020-port-workplan.md`](../../docs/pigeon-wa020-port-workplan.md)

| Evidence label | Scope in this report |
|---|---|
| **STATIC** | Byte-exact inventory, container parsing/decryption (`TBIE-2020-02`), ARMv7 / Thumb-2 / AArch64 disassembly, decompressed Sparrow2 `cp_CP2` tables, Pigeon `cp_PHYS` layout, and G2 `01.15.0000` host binaries/JSON |
| **REPLAY** | Reproducible offline candidate generation (`tools/pigeon/pigeon_patch_wa020.py`), round-trip `IM*H` v2 checksum/SHA-256/decrypt verification, `rta7_nvram_r2.bin` CRC-16 reproduction, and 11 synthetic unit tests |
| **LIVE** | W4 read-only baseline on Goggles 2 (`e3t_zv900`, `01.15.0000` / `39158`) + passive stock G2 (`za530_lite`) vs stock Neo 2 (`WA020`) OTA pairing capture (proving bidirectional O4 PHY/DSP exchange and exact failure chain); plus prior bench references from [`pigeon-zv900-architecture.md`](pigeon-zv900-architecture.md) and [`pigeon-o3-vs-o4-firmware.md`](pigeon-o3-vs-o4-firmware.md) |
| **HYPOTHESIS** | Runtime Neo 2 behavior when paired with a peer advertising `0xa8c1` (Goggles N3): `blk1..blk3` capability clamping, `enh_pair` fallback, `cp_PHYS` tri-band tuning, and `dji.json` bootctrl overlay |

---

## 0. Executive Summary & Gate G1 Verdict

**Gate G1 Verdict: `CONDITIONAL GO` (W0–W3 completed offline; W4 read-only live baseline + passive RF capture completed 2027-01-02; W5 volatile LK bringup requires separate explicit owner approval).**

1. **O4 PHY/DSP/L1C compatibility is confirmed (`STATIC` + `LIVE`).** Sparrow2 `wa020` (Nov 27 2025) belongs to the same O4 baseband generation as `za530_lite` (Apr 1 2026), which already links with Goggles 2 `pigeon_za530`. It is **not** O4+ (`wa530`, Sep 2026, which introduces `l1c_L1C3.bin` and a diverged DSP). No new Pigeon CEVA DSP (`X164`/`X450`/`X451`) implementation is required. **W4 `LIVE` confirmation:** stock G2 (`za530_lite`, `local=0x1cc0`) and stock Neo 2 (`WA020`) exchanged Stage-1 O4 pairing frames bidirectionally over the air in 11–14 ms across three consecutive attempts (`CPARM 0x1023`/`0x8071` → Neo 2 OTA msg `0x32` → `CPARM 0x1884` carrying `peer_sdr_id=0x009e`).
2. **Stock Neo 2 air-side CP explicitly rejects Goggles 2 (`0x1cc0`) (`STATIC`).** Decompressing `wa020/cp_CP2.bin` reveals a 5-peer allowlist (`[0x8cc1 (G3), 0xa8c1 (N3), 0x8281 (RC 2), 0x8481 (RC-N2), 0x01c5 (RC-N3)]`) enforced by `wa020/cp_BLLK.bin` (`0x6c18`, `0x6b74`). Neither `0x1cc0` (G2) nor `0x44c4` (Integra) is permitted. Patching Pigeon to present local `sdr_id = 0xa8c1` (Goggles N3, matching G2's 2-antenna class `0x2082`) satisfies the static allowlist (`Candidate A2`), leaving `blk1..blk3` capability negotiation and `enh_pair` fallback as live-only unknowns (**HYPOTHESIS**).
3. **Six exact minimal patch sites in `pigeon_za530` (`cp_RTOS` + `cp_PHYS`) suffice (`STATIC`).** Extending `g_sdr_id_tbl` from 35 to 52 entries (`[50] = 0x009e`) fits cleanly into the unused `0x3b8d8`-byte (~244 KiB) DDR gap between `cp_RTOS` end (`0x103c4728`) and `.data` (`0x10400000`).
4. **Two host/boot gates must be respected in W4/W5 (`STATIC`):**
   - **Bootloader RSA-2048 signature gate:** Stock `dji.json` `bootctrl` and `modem_ddr_load.sh` flash `modem-pub_key` before `modem-package` (`cp.img`), activating `PRAK` signature checks in Pigeon LK (`boot_verify_init` `0xFAB87C38`). Modified `cp.img` images require volatile LK mode-0 bringup (`--plaintext`, omitting `modem-pub_key`) or a verified `dji.json` bootctrl overlay.
   - **G2 host UI whitelist:** `dji_sdrs_agent` reads `dji.json` dynamically (max 16 `support_type` entries; 14 used, 2 free slots, no hardcoded `drone_type` whitelist), whereas `/system/lib64/libapp_util.so` (switch range `61..114`, `253..254`), `/system/etc/glass.json`, and `/system/lib64/libew_gls.so` (compiled `Uav*UAV` classes) do not know `drone_type = 124`. Aliasing `za530_lite` (`drone_type = 113`) in `dji.json` avoids modifying `/system/lib64/` for initial bench testing.

---

## 1. Corpus & Inventory (W0 — `STATIC`)

Generated reproducibly with [`tools/pigeon/wa020_inventory.py`](../../tools/pigeon/wa020_inventory.py) against local firmware corpora (no vendor binaries or keys are stored in the repository):

- **Goggles 2 (`ZV900`):** firmware `01.15.0000` / `10.00.81.98` / build `39158` (`e3t_zv900`, slot 2 plaintext).
- **Goggles 3 (`ZV902`):** firmware `01.00.1600` / build `38460` (`wa020`, `za530_lite`, `za530_pro`, `wa520`, `wa521`, `wa530`) + verified plaintext decrypted chunks (`plain_cksum` OK).
- **Goggles N3 (`ZV300`):** firmware `01.00.1300` (`38448`) and `01.00.1500` raw containers.

> **Corpus hygiene warning (`STATIC`):** Earlier extracted trees labeled `n3arch-wa020` and `fw1000-wa020` in local storage have Shannon entropy `8.000` (efuse-keyed N3 ciphertext, not plaintext). All disassembly and byte comparisons in this report use verified G3 `01.00.1600` plaintexts (`plain_cksum` verified) and freshly TBIE-decrypted G2 `01.15.0000` Pigeon chunks (`TBIE-2020-02`, `plain_cksum` verified).

### 1.1 G2 `01.15.0000` `support_type` Table (`dji.json`, 14 of 16 slots)

`sdrs_agent_service.configuration.multi_type_compatibility.multi_type_list.support_type` contains 14 entries (`multi_type_default: "wm169"`, `switch_ap_mask: 0`). The O4 entries relevant to `WA020` are:

| Slot | `drone_type` | `sdr_id` | `drone_name` | `firmware_fold` | `nvram_fold` | `firmware_nvram` |
|---:|---:|---:|---|---|---|---|
| 11 | `94` | `34817` (`0x8801`) | `wa520` | `pigeon_wa520` | `nvram_wa520` | — |
| 12 | `114` | `48129` (`0xbc01`) | `za530_pro` | `pigeon_za530` | `nvram_za530` | — |
| 13 | `113` | `48641` (`0xbe01`) | `za530_lite` | `pigeon_za530` | `nvram_za530_lite` | `pigeon_za530_lite` |

G3 `01.00.1600` and N3 `01.00.1300`/`01.00.1500` register `WA020` as:

```json
{"drone_type": 124, "sdr_id": 158, "drone_name": "wa020",
 "firmware_fold": "wa020", "nvram_fold": "nvram_wa020"}
```

---

## 2. Sparrow2 `wa020` vs `za530_lite` Static Delta (W1 — `STATIC`)

### 2.1 Chunk-by-Chunk Summary (G3 `01.00.1600` verified plaintexts)

| Component | `wa020` (Nov 27 2025) | `za530_lite` (Apr 1 2026) | Delta Summary (`STATIC`) | Pigeon Impact |
|---|---:|---:|---|---|
| `ap_BLLK.bin` | 314,600 B (`866ca62636b2ec4d…`) | 316,716 B (`ab20dcb230d807ce…`) | 91.1% string Jaccard; 15/15 `.c` modules shared; older Nov 2025 build (`HDVT` vs `CP_IF` log tag on `[enh_pair]`; GFSK `0x0102`/SSFN glue is Sparrow2-only) | None (`switch_ap_mask: 0`; Pigeon runs Linux `normal.img`) |
| `cp_BLLK.bin` | 448,368 B (`f0aeae5e3de2dcc0…`) | 451,740 B (`72e0d738e6e51dcf…`) | 62 shared `.c` modules; `0x10cc8` maps `0x009e` (Neo 2) and `0x009f` (Avata 360) to internal type **`140` (`0x8c`)** — identical to `0xbe01` (`za530_lite`). Zero hardcoded `movw #0x009e` branches. | **High:** add `0x009e` + internal type `140` + peer filters in Pigeon `cp_RTOS` |
| `cp_CP2.bin` | 23,660 B (`5afc771f38d38cc3…`) | 56,924 B (`df3265a2b825…`) | Decompressed RW table (ARM `__decompress1`): 7,236 B @ `0x7307cdb4` vs 5,428 B @ `0x733d74c8`. Holds capability structs and peer allowlist (`wa020` omits `0x1cc0`). | **Critical:** drives Candidate A2 local-ID spoof (`0xa8c1`) |
| `dsp_BLLK.bin` | 254,368 B (`64a215cfd3f70d31…`) | 255,040 B (`7d2e69901d2ea85a…`) | **86.2% 8B-shingle Jaccard**, **76.2% 16B-line Jaccard**, **96.0% string Jaccard** (1 non-noise string diff `"address err!"`), **100% byte-identical 1,312 B loader** @ `0x73340000`. (Contrast `wa020` vs O4+ `wa530`: 30.6% 16B-line Jaccard, different loader.) | None — same O4 DSP generation |
| `l1c_BLLK.bin` | 308,600 B (`1328fa2e5d18999a…`) | 313,984 B (`2d3026e0a155d77c…`) | **100% identical 9-entry band table** (`0x45b5c` vs `0x47054`); identical `122.88 MHz` / `30 kHz` / `20/40/60 MHz` numerology. | None (2.4 GHz band bit in `cp_PHYS` optional) |
| `l1c_L1C2.bin` | 316,364 B (`f06ea57e8f518497…`) | 330,104 B (`d2430b1f330adc75…`) | Same O4 L1C2 generation; **no `l1c_L1C3.bin`** (unlike O4+ `wa530`, which adds 26,772 B `l1c_L1C3.bin`). | None |
| `scp_BLM0.bin` | 57,552 B (`9968c90b5cada88e…`) | 46,188 B (`9362ef18682cffc6…`) | Host-SoC Cortex-M0 power management (G3 `wa020` shares identical SCP with `wa520`/`wa521`/`wa530`; N3 `wa020` uses 46,188 B matching N3 `za530_lite`). | None |
| `cp_nvram.bin` | 1,120 B (`04993c92ed3cc537…`) | 1,120 B (`04993c92ed3cc537…`) | **100% byte-identical.** | None |
| `rf_nvram.bin` | 10,336 B (`c9e59a112d25eec6…`) | 10,336 B (`c9e59a112d25eec6…`) | **100% byte-identical.** | None |
| `share_info.bin` | 80 B (`15b4f6d6b296a86d…`) | 80 B (`15b4f6d6b296a86d…`) | **100% byte-identical.** | None |
| `ipc.bin` | 608 B (`0db397dbf8c80a1a…`) | 608 B (`48062f16d7ca416c…`) | 3 payload bytes + 2-byte CRC differ (`+0xbf..0xc0: 04 00` vs `01 80`, `+0xc4: 00` vs `20`). Payload matches `wa520` (Avata 2) and `wa521` (Neo 1) byte-for-byte (Sparrow2 internal AP↔CP IPC channels, non-OTA). | None |
| `pwr.bin` | 123,248 B (`014516e6facce888…`) | 123,248 B (`e23b9980a5d4d701…`) | On **N3 `1300` and N3 `1500`**, `wa020/pwr.bin` and `za530_lite/pwr.bin` are **100% byte-identical** (`a3b6ba7e…` / `2be41d2e…`). G3 `1600` differs primarily in `-100` (`0x9c`) vs `0x00` disabled-band fill + minor block-8 deltas. | Low (Pigeon uses `cp_RFNV` + CN table) |

### 2.2 Air-Side Allowlist, Capability Records & Pairing Risks

1. **Neo 2 allowlist (`wa020` `cp2_rw` `0x1ab6..0x1ae7`, enforced by `cp_BLLK` `0x6c18` and `0x6b74`) (`STATIC`):**
   - Target UAV ID (`rw+0x193e`): `0x009e`.
   - Allowed peers (`rw+0x1ab6`): `0x8cc1` (G3), `0xa8c1` (N3), `0x8281` (RC 2), `0x8481` (RC-N2), `0x01c5` (RC-N3).
   - Callers `0x1bf70`, `0x1c250`, `0x2edee` reject unlisted peer IDs (return `3`/`1`); `0x2ec34` enforces combo rows (`rw+0x1ac0`). **`0x1cc0` (G2) is completely absent** (as in Neo 1 `wa521` `0x1cf0`).
2. **Capability records (`cp2_rw`, stride `0x160`) (`STATIC` + `HYPOTHESIS`):**
   - `wa020` (`0x009e`): `w1 = 0x01350000`, `w2 = 0x00002042` (1T2R, matching Neo 1 `wa521`), band mask `+0x68 = 0x0b1b` (2.4+5.1+5.8 GHz, whereas `za530_lite` is 5.1+5.8 only `0x0a1a`), **`blk0` (`+0x94`) byte-identical** to `za530_lite` (`70800300 0c100000 0c400000 9907c030`).
   - `za530_lite`'s G2 (`0x1cc0`) record populates only `blk0` + `rf0` (`blk1..blk3` and `rf1` are all zero), whereas `wa020`'s N3 (`0xa8c1`, 2-ant `0x2082`) record populates `blk0..blk3` and `rf0..rf1`.
   - `wa020/cp_BLLK` `0x45948` updates the 244-byte capability body (`+0x60..+0x154`) dynamically. **HYPOTHESIS:** It remains unverified offline whether spoofing `0xa8c1` causes stock Neo 2 to request a `blk1..blk3` PHY mode unsupported by Pigeon CEVA, or whether OTA capability exchange keeps Neo 2 inside Pigeon-supported O4 modes.
3. **Pairing (`enh_pair` / `hlc_certify` / `hmac`) (`STATIC` + `HYPOTHESIS`):**
   - Both `wa020` and `za530_lite` compile `hlc_certify.c`, `hmac.c`, `aes.c`, and AP `[enh_pair]`; Pigeon `pigeon_za530/cp_RTOS.bin` compiles `dji_aes.c` (`AES-256`/`AES-128`) and has zero `enh_pair`/`hmac`/`certify` strings yet pairs with `za530_lite`. **HYPOTHESIS:** Whether stock Neo 2 enforces `enh_pair` strictly when peer = `0xa8c1` requires live bench testing.

---

## 3. Goggles 2 Pigeon & Host Selection Analysis (W2 — `STATIC`)

### 3.1 Pigeon `cp.img` Delta (`pigeon_za530` vs `pigeon_wa520` / `pigeon_wm169_unit`)

| Chunk | Load VA | `pigeon_za530` (Feb 12 2025) | `pigeon_wa520` (May 6 2024) | Notes (`STATIC`) |
|---|---:|---:|---:|---|
| `RTOS` | `0x10020000` | 3,819,304 B (`d0af8ce845ad9761…`) | 3,817,968 B (`a6398c8ffdb46cc7…`) | 1,336 B delta; 4,230/4,237 strings shared |
| `M0IM` | `0x0fffc000` | 6,112 B (`fae19f3ccedec42a…`) | **Identical** | Shared across all G2 Pigeon variants |
| `X164` | `0x12804000` | 1,007,584 B (`cc95d2969dffae09…`) | 1,007,168 B (`bc08997d9f34c70e…`) | 416 B delta; 96.21% 8B-shingle Jaccard |
| `X450` | `0x12a04000` | 928,704 B (`c3fc524e1e3dd39e…`) | 928,704 B (`8368d4201e7f5097…`) | **Only 2 bytes differ** (`0xdfeb8..9`: build tag) |
| `X451` | `0x12c04000` | 482,272 B (`96f6606093998a66…`) | 482,272 B (`9fffe53a8b7f34db…`) | **Only 2 bytes differ** (`0x733ac..d`: build tag) |
| `SHRI` | `0xfffc2000` | 56 B (`abfe06630d8b6183…`) | **Identical** | Shared |
| `PHYS` | `0x0bbd6000` | 8,192 B (`3f918e2c7deb57d6…`) | 8,192 B (`7621c0ed28e8c393…`) | Local ID, peer list (`0x51555555..0x52555555`), 40 B records @ `+0x0800`/`+0x1000` |
| `RFNV` | `0x0bb66000` | 65,536 B (`bc75b12498a3c85f…`) | **Identical** | Shared |

### 3.2 `rta7_nvram_r2.bin` CRC-16 & `pigeon_za530_lite` Alias (`STATIC`)
- `pigeon_za530_lite/` has no `cp.img`; `cp_info.txt` is informational only (never opened by `dji_sdrs_agent`).
- `rta7_nvram_r2.bin` (2,096 B) is identical (`8126b8224a28aa1d…`) across `pigeon_za530`, `pigeon_wa520`, `pigeon_wa140`, `pigeon_wa233`, and `pigeon_wm169_unit`. Only `pigeon_za530_lite/rta7_nvram_r2.bin` (`0933de823222f771…`) differs by 3 bytes: offset `0x16f` (`0x00 -> 0x01`, read by `cp_RTOS` `0x102217d4` at payload offset `+0x14f`) and little-endian CRC-16 at `0x81e..0x81f` (`0x5b42 -> 0xbfd3`).
- Verified CRC-16 algorithm: `poly = 0x1021`, `init = 0x496c`, `refin = True`, `refout = True`, `xorout = 0x0000`, LE, over bytes `[0x20:0x81e]`. Recomputing from stock `pigeon_za530` with `0x16f = 1` reproduces `pigeon_za530_lite/rta7_nvram_r2.bin` byte-for-byte.

### 3.3 Exact `cp_RTOS.bin` + `cp_PHYS.bin` Patch Sites (`pigeon_za530`, VA Base `0x10020000`)

The `cp_RTOS` scatter table (`0x103037e0..0x1030381f`) places ROM/text at `0x10020000..0x103c4728`, decompressed `.data` at `0x10400000..0x1087ba04`, and `.bss` at `0x1087ba04..0x11231310`, leaving **`0x3b8d8` bytes (~244 KiB) of unused DDR** after `0x103c4728`.

| VA (File Offset) | Symbol / Role | Stock (`pigeon_za530`) | Patched (`wa020` / `0x009e`) |
|---|---|---|---|
| `0x103c4730` (`0x3a4730`) | Appended `g_sdr_id_tbl[52]` | *(unused gap)* | `[0..34]` from `pigeon_za530` + `[35..51]` from Sparrow2 `wa020` (`[50] = 0x009e`, `[51] = 0x009f`) |
| `0x102228bc` (`0x2028bc`) | `get_sdr_id_tbl_len` | `mov r0, #35` (`e3a00023`) | `mov r0, #52` (`e3a00034`) |
| `0x102230d4` (`0x2030d4`) | Sole literal pointer to `g_sdr_id_tbl` | `0x102f7338` | `0x103c4730` |
| `0x101e2538` (`0x1c2538`) | `is_za530_lite` (called by `sdr_id_to_internal_type` `0x10222e3c`) | `mvn r2,#0xbe00; add r2,r2,r1; cmp r2,#0` | `cmp r1, #0x9e; nop; nop` -> maps `0x009e` to internal type `140` (`0x8c`), automatically satisfying Peer Filter #2 (`0x10225720`, `nvram_14f == 1`) |
| `0x101af3b8` (`0x18f3b8`) | Peer Filter #1 (`nvram_14f == 1` branch) | `movw r1, #0xbe01` (`e30b1e01`) | `movw r1, #0x009e` (`e300109e`) |
| `0x102385ec` (`0x2185ec`) | CN (`0x4e43`) country-code band/power table | `movw r0, #0xbe01` (`e30b0e01`) | `movw r0, #0x009e` (`e300009e`) |
| `0x101e388c` (`0x1c388c`) | `get_local_sdr_id` (only 2 callers: `0x1019cad8`, `0x101ddb20`) | `movw r4, #0x1cc0` (`e3014cc0`) | **A1:** unchanged (`0x1cc0`). **A2:** `movw r4, #0xa8c1` (`e30a48c1`, Goggles N3) |

In `cp_PHYS.bin` (`0x0bbd6000`, read via `0x101a59c0` from 7 callers), slot 1 (`+0x20`, `+0x0828`, `+0x1028`) replaces peer `0x0000be01` with `0x0000009e` (and updates `local_id` `0x1cc0 -> 0xa8c1` for Candidate A2). An optional `--phys-profile wa520_triband` (**HYPOTHESIS**) copies the 32-byte tri-band (2.4+5.1+5.8 GHz) record body from `pigeon_wa520`.

### 3.4 Host Firmware Selection, Whitelist & Boot Signature Gate (`STATIC`)

1. **`/system/bin/dji_sdrs_agent` (`sa_multi_type.c`):** Dynamically parses `dji.json` `support_type[]` (`0x1b1d0..0x1b3c0`) up to **16 entries** (`cmp w22, #0x11` at `0x1ae68`, leaving **2 free slots**). `sa_get_type_string_by_drone_type` (`0x1dd5c`) has no hardcoded whitelist. `sa_switch_multi_firmware` verifies `cp.img` + `rta7_nvram_r2.bin` (CRC-16), copies to `/vendor/modem_firmware/pigeon/cp.img` and `/cali/sdr/nvram/rta7_nvram_r2.bin`, updates `pigeon_current_type`, and resets Pigeon.
2. **Hardcoded UI/App whitelist:**
   - `/system/lib64/libapp_util.so`: `droneIdToName` (`0x1a492c`), `productToFeatureTag` (`0x1a37d4`), `ProductManager::changeNativeTypeIntoEwType` (`0x1aaabc`), and `changeNativeTypeIntoMediaBinderType` (`0x1ab25c`) switch only over `61..114` plus `253..254` (`113 -> za530_lite / EW 16`, `114 -> za530_pro / EW 17`, `104 -> wa521 / EW 15`). `drone_type = 124` falls through to `drone_type_unknown` / `wm169_features` / EW type `6`.
   - `/system/etc/glass.json`: lacks `wa020_features`.
   - `/system/lib64/libew_gls.so` (68.17 MB): compiles static `Uav<Model>UAV` classes (`Wa140`, `Wa233`, `Wa520`, `Wm150`, `Wm162`, `Wm169`, `Wm169unit`, `Wm170`, `Wm260`, `Wm2605`, `Wm261`, `Za530`, `Za5305`); no `UavWa020UAV` (or `UavWa521UAV`).
3. **Reversible `dji.json` paths:**
   - **Alias option (zero `/system/lib64` edits, recommended for W4/W5 bench):** Point existing `za530_lite` (`drone_type = 113`) in a bind-mounted `dji.json` to `firmware_fold: "pigeon_wa020"`, `nvram_fold: "nvram_wa020"`, `firmware_nvram: "pigeon_wa020"`.
   - **Dedicated slot-15 option:** Append `drone_type: 124, sdr_id: 158, drone_name: "wa020"`; switch via DUSS `0x06/0x81` or an `LD_PRELOAD` shim mapping `124 -> 113` in `libapp_util.so`.
4. **Bootloader RSA-2048 signature gate:** Both `dji.json` `bootctrl.image.fastboot` and `/system/bin/modem_ddr_load.sh` flash `modem-pub_key` (`bootarea.img`) before `modem-package` (`cp.img`), activating `PRAK` verification in Pigeon LK. Initial bench testing must use **volatile LK mode-0 bringup** (`cp_plain.img`, omitting `modem-pub_key`, zero persistent writes) as proven in [`pigeon-zv900-architecture.md`](pigeon-zv900-architecture.md#2b-live-volatile-lk-bringup-2026-12-12).

---

## 4. Offline Prototype & Verification (W3 / Gate G2 — `REPLAY`)

Implemented in [`tools/pigeon/pigeon_patch_wa020.py`](../../tools/pigeon/pigeon_patch_wa020.py) with synthetic tests in [`tools/pigeon/test_pigeon_patch_wa020.py`](../../tools/pigeon/test_pigeon_patch_wa020.py). Four offline candidates were built outside the repo from stock G2 `01.15.0000` `pigeon_za530` (`cp.img` SHA-256 `d5aea357e352af87…`):

| Candidate | Local `sdr_id` | Peer `sdr_id` | `cp_PHYS` Profile | `cp_plain.img` (Size / SHA-256 prefix) | `cp_tbie.img` (SHA-256 prefix) | Bench Role |
|---|---|---|---|---|---|---|
| `candidate_a1` | `0x1cc0` (G2) | `0x009e` | `za530_lite` | 6,318,592 B (`09795be3235c85aa`) | `c0299fe3103720df` | Diagnostic control (tests predicted Neo 2 rejection of `0x1cc0`) |
| `candidate_a2` | `0xa8c1` (N3) | `0x009e` | `za530_lite` | 6,318,592 B (`fefd96a4c3527c8d`) | `9c68ebf874c3f8af` | Primary candidate (satisfies Neo 2 allowlist, conservative `cp_PHYS`) |
| `candidate_a2_triband` | `0xa8c1` (N3) | `0x009e` | `wa520_triband` (**HYPOTHESIS**) | 6,318,592 B (`e7280e3e8aba7d4e`) | `68bae99939168a21` | Secondary candidate (adds 2.4+5.1+5.8 GHz `cp_PHYS` body from `pigeon_wa520`) |
| `candidate_c` | `0x1cc0` | stock | stock | stock `cp.img` 6,318,496 B (`d5aea357e352af87`) | — | Unmodified signed stock baseline |

**Offline verification passed (Gate G2):**
- `python3 -m unittest discover -s tools/pigeon -p 'test_*.py' -v`: **11/11 tests PASS**.
- Generated `rta7_nvram_r2.bin` (`flag_16f = 1`, CRC `0xbfd3` LE, SHA-256 `0933de823222f771…`): **byte-exact match** to stock `pigeon_za530_lite/rta7_nvram_r2.bin`.
- Every `cp_plain.img`: `auth_alg = 0`, `plain_cksum`, `encr_cksum`, and SHA-256 `payload_digest` verified.
- Every `cp_tbie.img`: round-trip decrypted via `pigeon_unpack.py extract` (`plain_cksum` OK); all 6 untouched chunks (`M0IM`, `X164`, `X450`, `X451`, `SHRI`, `RFNV`) match stock byte-for-byte; every patched ARMv7 instruction verified with `arm-none-eabi-objdump`.

---

## 5. W4 Read-Only Live Baseline & Passive Stock G2 vs Neo 2 Capture (`LIVE`)

Executed 2027-01-02 under strict read-only W4 owner approval on Goggles 2 (`e3t_zv900`, `01.15.0000` / build `39158`, `slot_suffix=1`, `boot_id=aced27a1-64c0-45e0-a0e8-c32b8550db93`, `/system` and `/vendor` mounted `ro`, `pigeon_current_type=za530_lite`, `us_uav.db` `uav_current_product_type=113`, Pigeon USB `2ca3:5002` at 5000 Mbps) against powered-on stock DJI Neo 2 (`WA020`, props off / motors secured). Zero agent writes to `/vendor`, `/system`, `/cali`, bootloader, or eMMC; full SHA-256 baseline backups and official DJI Assistant 2 recovery packages (`01.12.0000`, `01.15.0000`) verified off-repo.

### 5.1 Live Over-the-Air Failure Chain (`LIVE`)

1. **Idle Neo 2 / G2 not pairing (Stage 1):** G2 scans only 5.8 GHz (`nf=0x09f6`, 5736 MHz) looking for its saved O4 Air Unit (`0x38a80113`); 0 OTA pairing frames (`0x1884` / `0x1897` = 0). With G2 pairing active alone for 54 s (`16:57:33–16:58:27`) while Neo 2 was not yet pairing, 0 replies were received. *(Bench note: TinkerGlass `v0.5.0-dev` `core.display console_key=1` intercepts G2's physical Link button between the lenses; disabling `console_key` allowed stock `dji_glasses` to receive `key code enum:0x00000051`.)*
2. **Both G2 (`za530_lite`) and stock Neo 2 in pairing mode (Stage 2b — 3 identical consecutive attempts at `16:59:04`, `16:59:06`, `16:59:31`):**
   - **G2 TX (`dji_CPARM_57.log`):** `dji_hdvt_gnd` triggers CP pairing (`cp_state=1, pairing_state=5`); `cp_RTOS` transmits `send_freq_peer_msg` (`id=0x1023` + `id=0x8071`, `local_sdr_id=0x1cc0`, `dev_id=0x38680113`) at `ts=0x5181`, `0x5b48`, `0xbf0a`.
   - **Neo 2 OTA reply 11–14 ticks (~11–14 ms) later (`dji_CPARM_57.log`):** Stock Neo 2 decoded G2's O4 pairing probe and transmitted OTA message **`0x32`** (`id=0x1045` `32 00 02 00` → `cp_RTOS` switch case `0x32` at `0x101bd8b8` → `0x101bdb90` → `0x101b1b14` → `log_id 0x1884` at `ts=0x518f`, `0x5b53`, `0xbf17`):
     `01 00 01 00 13 01 68 38 9e 00 00 00` (`status=1`, `has_sdr_id=1`, echoed G2 `dev_id=0x38680113`, **`peer_sdr_id=0x009e` = `WA020`**), followed by `0x1050` + `0x2097`. Zero hits occurred on `0x1897` (Peer Filter #1), because Neo 2 immediately answered with mismatch/fw-change message `0x32` rather than advancing to a normal link handshake.
   - **Pigeon AP → Host (`AP54.log`):** `cp_RTOS` (`0x101b11a0` → `0x101a6450` DMI `0x7c`) signals pair finish (`state 1`); `dji_hdvt_gnd` logs `[PAIR][KEY_STEP]:cp pair finished, state 1`, `sdrs pairing finish result 1`, and `hg_fw_change_req_push to 0x0e 04 ok,sdr_id=0x009e,peer_host=0x1c00`.
   - **Host rejection (`system.log`):** `dji_sdrs_agent` (`0x0e04`) logs `[multi_type]:sa_convert_sdr_id_2_drone_type invalid sdr_id:0x009e` → `send pair_err_code to 0x1c 00,code=0xf0,target_type=0x0000,result=0`; `dji_glasses` (`0x1c00`) logs `handlePairingFailure(): RemoteControlManager: NOT_SUPPORT, cancel pairing 0` + UI capsule `err_code 0006000c` and sends `SDR_AP_CMD_PEER_CANCEL` back to Pigeon within 3–4 ms.
3. **`dji_hdvt_gnd` DMI `0x7a` runtime hint (`STATIC` + `LIVE`):** Confirmed in `AP53.log`, `dji_CPARM_57.log` (`log_id 0x1119: 01 00 01 00 01 00`), and `dji_hdvt_gnd` `0x14346`: Pigeon AP sends DMI `0x7a` (`drone_type = 1`) to `cp_RTOS` only when `curr_multi_type == 0x71` (`113`, `za530_lite`; `0x72` sends `0`; other values skip DMI `0x7a`). Keeping `pigeon_current_type = za530_lite` during W5 volatile LK bringup preserves this init state.
4. **Post-W4 integrity:** `boot_id` unchanged (0 reboots); `/system` and `/vendor` remain `ro`; `cp.img`, `dji.json`, and `us_uav.db` SHA-256 unchanged. (Stock `dji_sdrs_agent` itself synced `/cali/sdr/nvram/rta7_nvram_r2.bin` to `/cali/sdr/nvram_za530_lite/rta7_nvram_r2.bin` during pairing; pre-pairing copy preserved in backup.)

---

## 6. Owner-Gated W5 Volatile Bringup Plan & Rollback (Untested)

**Not executed — requires separate explicit owner approval after W4.**
1. Load `candidate_a1` (`local=0x1cc0`, `peer=0x009e`) first as a diagnostic control via **volatile LK mode-0 bringup** (`cp_plain.img`, omitting `modem-pub_key`, zero eMMC/flash/OTP writes) to confirm whether stock Neo 2 still replies with OTA msg `0x32` (`status=1`) to `0x1cc0`.
2. Next load `candidate_a2` (`local=0xa8c1` Goggles N3, `peer=0x009e`) via volatile LK mode-0 bringup to test whether Neo 2 accepts `0xa8c1` past msg `0x32` into full pairing, capability negotiation (`blk1..blk3`), `enh_pair`, and video link-up; test `candidate_a2_triband` only if `candidate_a2` fails on band selection.
3. Safety & rollback: physical battery disconnect ready, props off, zero flight, zero persistent writes. A power cycle or `dji_sdrs_agent` restart restores stock signed Pigeon immediately; verify stock Pigeon + O4/O3 link after each attempt.
4. Keep RF link/video validation strictly decoupled from RC/Manual control (`odji-fpv-rc3-spoofer` `neo2_g2`); do not assume Sparrow2 `0x0e00` HIGH_TRA applies to Pigeon.
