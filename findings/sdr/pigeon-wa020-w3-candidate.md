# Pigeon WA020 port — W3 offline Candidate A2/C investigation

[Receiver research](README.md) · [Pigeon ZV900 architecture](pigeon-zv900-architecture.md) · [WA020 port workplan](../../docs/pigeon-wa020-port-workplan.md) · T2 delta/G1 (`findings/sdr/pigeon-wa020-delta.md`) · T3 selection (`findings/sdr/pigeon-wa020-selection.md`) · T4 G2 baseline (`findings/sdr/pigeon-wa020-g2-baseline.md`)

**Date:** 2027-01-02  
**Scope:** Bounded offline W3 investigation for the Goggles 2 (`ZV900` `01.15.0000` / build `39158`) Pigeon -> `WA020` (Neo 2) port. All work here is file analysis/repacking on local artifacts; no ADB, hardware, RF, pairing, flash, or device writes were performed. Candidate binaries were generated only under `/tmp/opencode/wa020-analysis/w3/` and are not committed to the repository.  
**Evidence labels:** `STATIC` = read-only local binary/container analysis; `LIVE (prior)` = previously recorded live fact cited from local findings, not re-tested here; `HYPOTHESIS` = inferred, requires owner-gated W4/W5 bench evidence.

---

## 1. Outcome and gate status

1. **Candidate A2 (minimal evidence-based offline candidate): built and checksum-verified offline. Feasible to repack; NOT hardware-verified.**  
   It patches stock `pigeon_za530/cp.img` `RTOS` + `PHYS` to (a) accept WA020 `sdr_id 0x009e` in Pigeon's aircraft/peer selection path and (b) present `0xa8c1` (an N3 identity present in the WA020 CP2 allowlist) instead of stock G2 `0x1cc0`. The container repacks cleanly with `pigeon_repack.py`; `plain_cksum`, `encr_cksum`, `payload_digest`, chunk hashes, unchanged chunks and NVRAM CRC-16 were verified offline. The output has **no PRAK signature** and is only usable through the volatile Pigeon LK verify-mode-0 path (owner-gated W4/W5, omitting `modem-pub_key`), never through the signed stock flow/OTA.
2. **Candidate C (unmodified signed `pigeon_za530/cp.img` + lite NVRAM + `dji.json` selection): built; NO-GO for a Neo 2 link (`STATIC`), still useful as a selection/UI/host-pipeline control.**  
   Stock Pigeon announces local ID `0x1cc0`, which is absent from the WA020 CP2 peer allowlist (`0x8cc1/0xa8c1/0x8281/0x8481(/0x01c5)`); stock Pigeon also has no `0x009e` entry in `cp_PHYS`, `g_sdr_id_tbl`, `sdr_id_to_internal_type` or peer filters. Candidate C validates `dji_sdrs_agent` selection/copy/NVRAM/current-type and Pigeon boot, not Neo 2 pairing.
3. **Offline W3 checksum/repack gate: PASSED.** `tools/pigeon` unit tests: 11/11 passed (8 new synthetic tests + 3 existing). Candidate builds are deterministic (rebuild to a separate directory produced byte-identical manifests and binaries).
4. **Hardware gates W4/W5 (owner approval, backup/recovery, volatile LK mode-0 test, PHY/capability, pairing, RC path): NOT PASSED / BLOCKED / OWNER-GATED.** No statement here claims a Neo 2 link works from static analysis.

---

## 2. Stock inputs and provenance (`STATIC`)

Read-only inputs used (local safe artifact tree; no vendor binaries committed):

| Input | Size (B) | SHA-256 |
|---|---:|---|
| G2 `01.15.0000` slot2 `system/etc/dji.json` | 183,969 | `ef9344d69b425727ef95817f23b784e8b5ee7e6000189dabd4cea446c1391c31` |
| `vendor/modem_firmware/pigeon_za530/cp.img` | 6,318,496 | `d5aea357e352af87da298e0863c7c4fdcde3c54eec59e448ec42a4fc927de77b` |
| `pigeon_za530/rta7_nvram_r2.bin` (flag `0x16f=0`, CRC `0x5b42`) | 2,096 | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` |
| `pigeon_za530_lite/rta7_nvram_r2.bin` (flag `0x16f=1`, CRC `0xbfd3`) | 2,096 | `0933de823222f771ee12fd2a6219f09962381ea7066fb9eaf145f9ef708162ec` |
| `pigeon/bootarea.img` (`IM*H` v2 LK, base `0x400`) | 188,416 | `fd40bf1184e5a8e916307600bbfd15e9aa399662ea5230919cf05d6398ae8acf` |
| `bootarea.img` decrypted `BLLK` chunk (`0xFAB80000`) | 154,076 | `dfb7397402efb01170b506d5460a02ff56d434ec6b187443125bd2a5570a5f6a` |

Stock `pigeon_za530/cp.img` (`pigeon_unpack.py list --json` + independent header parse): `IM*H` v2, `header_size=448` (192 B header + 8 × 32 B chunk table), `signature_size=256`, `payload_size=6,317,792`, `auth_alg=2`, `auth_key=PRAK`, `enc_key=TBIE`, `type=TKRN`, `name=cp`, `chunk_num=8`, `plain_cksum=0xb3a5d529`, `encr_cksum=0xf79912da`, `payload_digest=ef9fe36ae5a028a50b4d65a3fa977ef8ecdd64f57301086ff98cd4fffb91d26f`.

Stock chunk map (`pigeon_unpack.py extract` and independent hashes; all match):

| Chunk | Offset | Size (B) | Load VA | SHA-256 |
|---|---:|---:|---:|---|
| `RTOS` | `0x0` | 3,819,304 (`0x3a4728`) | `0x10020000` | `d0af8ce845ad9761ef5654957532026e471b66a5c4905f5c3ddbd1c1c1daf51b` |
| `M0IM` | `0x3a4740` | 6,112 | `0x0fffc000` | `fae19f3ccedec42abec16c1e070851d5b68c2c62eddf95659993fed4c06d929b` |
| `X164` | `0x3a5f20` | 1,007,584 | `0x12804000` | `cc95d2969dffae0912ee1b23213463e69e1c86a953ce3be173092ee22ce603e7` |
| `X450` | `0x49bf00` | 928,704 | `0x12a04000` | `c3fc524e1e3dd39e563d4ec9f1d3c8c69dff62c040f578a0ad9a0d9d5b70ee2d` |
| `X451` | `0x57eac0` | 482,272 | `0x12c04000` | `96f6606093998a66bdd849d687a2c143a888feffadf4a80a89c6a85a4219519c` |
| `SHRI` | `0x5f46a0` | 56 | `0xfffc2000` | `abfe06630d8b61835cffc1653eb051f11b21cbd0e4b010a284a914f822716abc` |
| `PHYS` | `0x5f46e0` | 8,192 (`0x2000`) | `0x0bbd6000` | `3f918e2c7deb57d628e5536c5ada0d37b7c19e86b7e8f1414b5602b34f0923c1` |
| `RFNV` | `0x5f66e0` | 65,536 | `0x0bb66000` | `bc75b12498a3c85f57eba9c1bd7d676a151055411d94659ae87abf559c6d2b14` |

WA020/Sparrow2 comparison evidence is inherited from T2 (`findings/sdr/pigeon-wa020-delta.md` and `pigeon-wa020-inventory.md`, separate W0–W1 research branch) and independently rechecked for the key allowlist/table values below:

- G3 `1600` `wa020` `cp_BLLK.bin` `sdr_id` table at file offset `0x6c3e8` (52 × u16): indices 0..34 match Pigeon stock table; index 33 `0xbc01`, 34 `0xbe01`, **50 `0x009e`**, 51 `0x009f`; extension entries 35..51 are `ac01 b840 c241 008b c801 c401 c681 ca01 cc01 ce81 00bc a200 012e 012f 00c7 009e 009f` (little-endian u16 values).
- G3 `1600` `wa020` decompressed CP2 RW table (`7,236 B`, SHA-256 `34fe351019eb7e47d77355fd0a6bd711d0c77541ec2b7e134cb1b181065e89e8`): target `0x009e` at `0x193e`; peer allowlist at `0x1ab6` = `[0x8cc1, 0xa8c1, 0x8281, 0x8481, 0x01c5]`; **no `0x1cc0` or `0x44c4`**; N3 `0xa8c1` record at `0x17c4` has `w1=0x023a0000`, `w2=0x00002082`, band mask `0x0b1b`, populated `blk1`; G3 `0x8cc1` record at `0xd84` has `w2=0x00004084`. G3 lite allowlist at `0x1300` = `[0x8cc1, 0x1cc0, 0xe170, 0xa8c1, 0x44c4]`; G2 `0x1cc0` record at `0x160` has `w1=0x020a0000`, `w2=0x00002082`, band `0x0b1b`.
- N3 `1500` `wa020` CP2 table (T2): target `0x009e` at `0x1a52`, allowlist `[0x8cc1, 0xa8c1, 0x8281, 0x8481]` at `0x1a54`; N3 `0xa8c1` is allowed and its `w2=0x00002082` matches the G2 `0x1cc0` record, whereas G3 `0x8cc1` differs. **Chosen peer identity for Candidate A2: `0xa8c1`** (in both WA020 allowlists, already in Pigeon `g_sdr_id_tbl` at index 26, and closest static capability profile to G2 lite).

---

## 3. `cp.img` structure, PRAK signature and repack feasibility (`STATIC` + `LIVE (prior)`)

### 3.1 Container verification behavior

- `tools/pigeon/pigeon_unpack.py` decrypts the AES-128-CTR stream (`TBIE-2020-02` unwraps the per-file `scram_key`), verifies `plain_cksum = sum32(each chunk plaintext, zero-padded per chunk)` (`0xb3a5d529` on stock), and the header SHA-256 `payload_digest`.
- `tools/pigeon/pigeon_repack.py`:
  - decrypts and verifies the stock container with the TBIE key;
  - rebuilds the continuous 32-byte-padded chunk stream with optional chunk overrides;
  - recomputes `plain_cksum` (+0x98), `encr_cksum` (+0x6c = two's complement sum32 of header+chunk table+payload), `payload_digest` (+0xa0 = SHA-256 of encrypted payload), total/payload sizes and chunk table;
  - **zeroes the 256-byte signature region by default and does not verify or regenerate PRAK**;
  - `--plaintext`/`plaintext=True` clears `auth_alg` (u32 at +0x24) to 0 and writes the payload unencrypted (`auth_key=PRAK`, `enc_key=TBIE` fourccs remain); encrypted output keeps `auth_alg=2`/TBIE.
- **Signature check:** using public o-gs `dji-firmware-tools/dji_imah_fwsig.py -u -k PRAK-2020-01 -vv` on stock `pigeon_za530/cp.img`:
  - `Image file head signature verification passed.`
  - `Encrypted data checksum 0xF79912DA matches.`
  - (The o-gs chunk-decrypt path reported a different plaintext checksum; `pigeon_unpack.py` is the verified plaintext reader used here and matches `plain_cksum 0xb3a5d529`.)
  - On the modified unsigned Candidate A2 encrypted container: `Warning: Image file head signature verification caused cryptographic exception: Incorrect signature` / `Error: Image file head signature verification failed.` (`exit=10`).
  - PRAK is RSA-2048 PSS over the SHA-256 digest of the 192-byte header + chunk table (including `plain_cksum`, `chunk_num`, chunk offsets/sizes and `payload_digest`). Any payload/header/chunk-table change invalidates it; a valid signature cannot be forged without the DJI PRAK private key.

### 3.2 LK gate on G2 `01.15`

`bootarea.img` (01.15 hash above) contains `BLLK` loaded at `0xFAB80000`; Thumb disassembly at `boot_verify_init` `0xFAB87C38` selects verification by the runtime mode global:

| Runtime mode | Flags passed to verifier (`[sp]`) | Key setup before verify |
|---:|---:|---|
| `0` | `0x214` (`mov.w r3,#0x214` at `0xFAB87F58`) | none (`0xFAB87F54..FAB87F6C`) |
| `2` | `0x613` (`movw r3,#0x613` at `0xFAB87F28`) | two key-load/derive calls (`0xFAB87EE8..FAB87F24`) |
| `1` | `0x713` (`movw r3,#0x713` at `0xFAB87FD0`) | two key-load/derive calls (`0xFAB87F94..FAB87FC6`) |

Stock host flow (`dji.json` `bootctrl.fastboot`, repeated on each boot in the T4 baseline logs) flashes `modem-pub_key` (`bootarea.img`) first, which initialises the verifier and loads the PRAK pubkey; modified `cp.img` then fails RSA verification. Omitting `modem-pub_key` leaves LK in mode 0 (`0x214`, checksum-only, plaintext permitted): **LIVE (prior)** verified with repacked plaintext images on Pigeon `10.00.81.84` (`sdr/pigeon_bringup.py` explicitly forbids `modem-pub_key`, `efuse`, bootloader partitions, and restores by power-cycle/agent reflash). The 01.15 build must re-verify this path in owner-gated W5; W3 performed no hardware tests.

**Repack verdict:** offline repack/validation is feasible; modified `cp.img` is unsigned and deployable only via volatile LK mode-0 with `modem-pub_key` omitted (or an owner-approved bootctrl overlay). `cp_wa020_*_tbie_unsigned.img` is generated for offline round-trip inspection only (encrypted payload + zero signature; keyless LK mode-0 has empty key slots and stock flow fails RSA).

---

## 4. Exact Pigeon binary patch points (`STATIC`)

Pigeon `cp.img` has **no Sparrow2 `CP2`/`L1C2` chunk**: Pigeon is the ground/glass Pigeon RTOS; the WA020 CP2 allowlist lives on the Neo 2 air side. Pigeon's equivalent aircraft/peer allowlist and identity logic is compiled into `cp_RTOS` and `cp_PHYS`; NVRAM only carries the pro/lite flag at payload+`0x14f` / file `0x16f` (read by `0x102217d4`), not an allowlist.

### 4.1 (a) Pigeon peer/aircraft ID filter and allowlist

| Location (VA / file offset) | Stock behavior (`STATIC`) | Candidate A2 change |
|---|---|---|
| `g_sdr_id_tbl` `0x102f7338` / `0x2d7338` | 35 × u16, ends `0xbc01, 0xbe01`; **no `0x009e`**; contains `0x8cc1` (idx 7), `0xa8c1` (idx 26) | Relocate to appended `0x103c4730` / RTOS `0x3a4730`, 52 entries = stock 35 + Sparrow2 WA020 entries 35..51 (`0x009e` at **index 50**, `0x009f` at 51); old table bytes left in place |
| `get_sdr_id_tbl_len` `0x102228bc` / `0x2028bc` | `mov r0,#35` (`23 00 a0 e3`) | `mov r0,#52` (`34 00 a0 e3`) |
| table pointer literal `0x102230d4` / `0x2030d4` | `0x102f7338` (`38 73 2f 10`) | `0x103c4730` (`30 47 3c 10`) |
| `sdr_id_to_idx` `0x102228c4`; `sdr_id_to_internal_type` `0x10222e3c` | `sdr_id_to_idx` returns index; used at `0x10225504` and packed into a CP message field (low byte index, high byte from PHYS header bits 16..31 & 0x1f). `sdr_id_to_internal_type(0x009e)` falls through to `0xff`; branch at `0x10222f40` calls `is_za530_lite` wrapper `0x101e25b4`, maps `0xbe01 -> 140 (0x8c)` | With 52-entry table index of `0x009e=50` matches Sparrow2 WA020 layout. Patch `is_za530_lite` (`0x101e2534..0x101e2560`) to accept **both `0xbe01` and `0x009e`**: replace bytes at `0x101e2538..0x101e255f` with `012e0be3 020051e1 0200000a 9e2000e3 020051e1 0200001a 0100a0e3 1eff2fe1 0000a0e1 0000a0e3` (`movw r2,#0xbe01; cmp r1,r2; beq ret1; movw r2,#0x9e; cmp r1,r2; bne ret0; mov r0,#1; bx lr; nop; mov r0,#0`; final `bx lr` at `0x101e2560` untouched). `0x009e` now maps to internal type `140 (0x8c)` while `0xbe01` still does |
| peer filter #1 `0x101af38c..0x101af3e8` (inside `0x101af0xx`) | Requires `is_zv900` family (`0x101e35a0`) and `r8==1`; flag=0 expects raw peer `0xbc01`; flag=1 expects `0xbe01` (movw at `0x101af3b8`); else reject | Patch `0x101af3b8` (`011e0be3` → `9e1000e3`: `movw r1,#0x009e`). **WA020-only side effect:** the flag=1 branch no longer matches `0xbe01`; stock rollback/Candidate C use the unmodified signed CP |
| peer filter #2 `0x102256c0..0x10225788` | Calls `sdr_id_to_internal_type`; accepts internal types `1,2,8,124 (0x7c),11`; type `140 (0x8c)` requires NVRAM flag=1; type `141 (0x8d)` requires flag=0 | No code patch needed: with `is_za530_lite` accepting `0x009e`, type `140` + lite flag=1 accepts `0x009e` |
| band/profile selector `0x102385c0..0x10238678` (`0x102385ec`) | If product id `0x4e43` and `r6 == 0xbc01` or `0xbe01` selects table `0x1023945c`; default `0x10239460` | Patch `0x102385ec` (`010e0be3` → `9e0000e3`: `movw r0,#0x009e`) so WA020 uses the same band/profile table as O4 lite/pro. **WA020-only side effect:** `0xbe01` no longer takes this branch in the candidate CP |
| Pigeon `rf_nvram.bin`/NVRAM | No allowlist/config field for peer ID; Pigeon `cp_PHYS` peer list and `sdr_id` table are compiled data | NVRAM change only sets lite flag (`0x16f=1`) and recomputes CRC-16 (`0xbfd3`), byte-identical to stock `pigeon_za530_lite/rta7_nvram_r2.bin` |

### 4.2 (b) WA020 / `0x009e` / `drone_type 124` identity and capability path

**Pigeon local identity source (`0x101e37c4`):** this function reads the local product type and returns the local SDR identity through a chain of product detectors; G2 family helper `0x101e35a0` matches `0x1cc0, 0x1cc4, 0x1cc8, 0x1cd0, 0x1cd4, 0x1cd8, 0x1cdc, 0x27f4`, then `0x101e388c` executes `movw r4,#0x1cc0` (`c0 4c 01 e3`). Patch to `movw r4,#0xa8c1` (`c1 48 0a e3`).

Propagation (`STATIC` code-flow, live unverified):
- `0x1019cacc` builds a 32-bit local/pair ID from `get_local_sdr_id()` (low 16) and `PHYS[0:4] >> 16` (high 16); called at `0x1019cc7c` (`0x1019cc0c`, stores at `[r8+4]`, logs and compares with PHYS header at `0x1019d010`) and `0x101e9de4` (`uxth` → `0x101e4d88` stores into context field `+6`).
- The context field getter `0x101e4d78` is called by CP message builders at `0x101ae71c`, `0x101b035c` (message field `+8`), `0x101b069c` (`+12`), `0x101b0730` (`+0x17`) and `0x101b0ab8` (`+12`), so `0xa8c1` replaces `0x1cc0` in those identity fields. `get_local_sdr_id` also feeds `0x101ddb20` (message type `0xb8` + local id).
- Pigeon RTOS contains two existing ID checks that special-case `0x8cc1`/`0xa8c1`: `0x101e6eb0` (reads a u16 at global `0x10876380 + 0x424 + 0xe`, returns true if `0x8cc1` or `0xa8c1`; called from `0x101df6ac` and `0x1022fd78`) and `0x101aeb04`/`0x101aeb6c` (0x8cc1/e170 checks). The source of the field read by `0x101e6eb0` was not statically tied to `get_local_sdr_id`; watch this path in W5 (`HYPOTHESIS`).

**`cp_PHYS` structure and patches (`STATIC`):**
- Header: `+0x00` u16 local ID `0x1cc0`; `+0x12` u16 revision `0x0051`; `+0x14` start magic `0x51555555`; `+0x18` u32 peer count `2`; `+0x1c` peer0 `0xbc01`; `+0x20` peer1 `0xbe01`; `+0x24` end magic `0x52555555`.
- Two 40-byte record tables at `+0x800` and `+0x1000` (2 records each): record local ID u16 at `+0x0`, peer ID u16 at `+0x4`; record 0 `0x800`/`0x1000` peer `0xbc01`; record 1 `0x828`/`0x1028` peer `0xbe01`. No records beyond `+0x104a` are populated in stock.
- Candidate A2 patches local ID `0x1cc0 -> 0xa8c1` at `0x0000, 0x0800, 0x0828, 0x1000, 0x1028`, and peer ID `0xbe01 -> 0x009e` at `0x0020, 0x082c, 0x102c`. Peer count remains 2 and peer0 `0xbc01` is retained. Patching both header and records keeps the RTOS check at `0x1019d010` consistent (it compares the PHYS header u32 with `0x1019cacc`'s combined value).
- `cp_RFNV.bin` offset `0xf0b8` contains a product-ID range table `0x1cc0,0x1cc4,0x1cc8,0x1ccc,0x1cd0,...`; left unchanged (not an identity field presented to the air unit).
- Capability bytes inside the 40-byte PHYS records (band/antenna/flag fields) are left at stock `pigeon_za530` values. Mapping these to WA020/Neo 2 expectations is **`HYPOTHESIS`**; see blockers.

**Pigeon variant comparison (`STATIC`):**
- All 14 decoded Pigeon `pigeon_variants/*/cp_PHYS.bin` trees (base + 13 cp-bearing variants) store local ID `0x1cc0` and none has `0x009e` in its peer list: `za530` peers `[0xbc01,0xbe01]`; `wa520` `[0x8801]`; `wm169_unit` `[0x2828]`; `wa140` `[0x8601]`; `wa233` `[0x8001]`; `wm169`/`universal` `[0x2800]`; older variants `[0x1]`, `[0x1200]`, `[0x11e00]`, `[0x21e00]`, `[0x61e00]`, etc. None can alias/accept `0x009e` without patch.
- Pigeon `za530`/`wa520`/`wm169_unit` RTOS `get_local_sdr_id` corresponding `movw #0x1cc0` sites: `0x101e388c` (file `0x1c388c`), `0x101e3618` (`0x1c3618`), `0x101d59c4` (`0x1b59c4`). Pigeon `M0IM` (6,112 B), `SHRI` (56 B), `RFNV` (65,536 B) are shared byte-identical across all Pigeon variants; `RTOS`, `X164`, `X450`, `X451`, `PHYS` are per-variant. Pigeon `cp.img` has no `CP2`/`L1C2`; Sparrow2 `CP2`/`L1C2` are not portable into Pigeon. Candidate A2 leaves `M0IM/SHRI/RFNV/X164/X450/X451` byte-identical to stock `pigeon_za530` (matching W1's same-O4-PHY conclusion).

### 4.3 (c) `pigeon_current_type` / `dji.json` selection (already solved by T3; used here)

- `dji_sdrs_agent` dynamically parses `/system/etc/dji.json`; `support_type` capacity 16 (14 used). `sa_switch_multi_firmware` copies `firmware_fold/cp.img` to `/vendor/modem_firmware/pigeon/cp.img`, resolves vendor NVRAM via `firmware_nvram` or fallback, checks `/cali/sdr/<nvram_fold>/rta7_nvram_r2.bin` CRC, and writes `/cali/sdr/pigeon_current_type`. Pigeon `cp_RTOS` has no `pigeon_current_type`/`wa020` string.
- Zero-host-hook first bench uses the existing `za530_lite` (`drone_type 113`) UI slot aliased to `pigeon_wa020` ([`dji_json_alias_za530_lite.json`] generated locally; diff below). Dedicated `drone_type 124` / `sdr_id 158` fits slot 15/16 at the agent but G2 UI (`libapp_util.so`, `dji_glasses`, `libew_gls.so`, `glass.json`) lacks a `wa020` case and needs an alias or reversible host shim (`HYPOTHESIS` for hook/SELinux feasibility; W4 check).
- Generated `dji.json` diffs (stock SHA-256 `ef9344d6…`; patched JSON validated with `json.loads`; alias `support_type=14`, dedicated `support_type=15`):
  - alias: replace the `drone_type 113` line's `firmware_fold`/`nvram_fold`/`firmware_nvram` with `pigeon_wa020`/`nvram_wa020`/`pigeon_wa020`.
  - dedicated: append `{"drone_type": 124, "sdr_id": 158, "drone_name": "wa020", "firmware_fold": "pigeon_wa020", "nvram_fold": "nvram_wa020", "firmware_nvram": "pigeon_wa020"}` after the `za530_lite` line (with comma).

---

## 5. Candidate A2 patch plan and offline build/verification

### 5.1 Minimal patch set

RTOS (`cp_RTOS.bin`, VA = file offset + `0x10020000`):

| VA | File offset | Old → new bytes | Purpose |
|---:|---:|---|---|
| `0x102228bc` | `0x2028bc` | `2300a0e3` → `3400a0e3` | `get_sdr_id_tbl_len` 35 → 52 |
| `0x102230d4` | `0x2030d4` | `38732f10` → `30473c10` | `g_sdr_id_tbl` pointer → `0x103c4730` |
| `0x101e2538..0x101e255f` | `0x1c2538..0x1c255f` | 40-byte function body → `012e0be3 020051e1 0200000a 9e2000e3 020051e1 0200001a 0100a0e3 1eff2fe1 0000a0e1 0000a0e3` | `is_za530_lite` accepts `0xbe01` **or** `0x009e` (maps `0x009e` to internal type 140) |
| `0x101af3b8` | `0x18f3b8` | `011e0be3` → `9e1000e3` (`movw r1,#0x009e`) | peer filter #1 lite branch accepts raw peer `0x009e` |
| `0x102385ec` | `0x2185ec` | `010e0be3` → `9e0000e3` (`movw r0,#0x009e`) | band/profile selector selects O4-lite table for `0x009e` |
| `0x101e388c` | `0x1c388c` | `c04c01e3` → `c1480ae3` (`movw r4,#0xa8c1`) | present `0xa8c1` local identity (WA020 allowlisted) |
| `0x103c4730` (new) | `0x3a4730` | 8 zero pad + 52 × u16 (stock 35 + 17 WA020 extension entries) + 8 zero tail; RTOS size `0x3a4728 -> 0x3a47a0` | 52-entry table with `0x009e` at index 50, `0x009f` at 51 |

PHYS (`cp_PHYS.bin`, VA = file offset + `0x0bbd6000`):

| Offset(s) | Old → new (u16 LE) | Purpose |
|---|---|---|
| `0x0000, 0x0800, 0x0828, 0x1000, 0x1028` | `c01c` (`0x1cc0`) → `c1a8` (`0xa8c1`) | local identity in header and two record tables (matches `get_local_sdr_id`) |
| `0x0020, 0x082c, 0x102c` | `01be` (`0xbe01`) → `9e00` (`0x009e`) | peer list second entry + record peer IDs; peer0 `0xbc01` retained |

NVRAM: `pigeon_za530/rta7_nvram_r2.bin` `0x16f 0x00 -> 0x01`; recompute CRC-16 (reflected poly `0x8408`, seed `0x3692`) over `[0x20:0x81e]` → stored LE at `0x81e..0x81f` = `d3 bf` (`0xbfd3`); output is byte-identical to stock `pigeon_za530_lite/rta7_nvram_r2.bin` (SHA-256 `0933de82…`).

Container: `pigeon_repack.py` repack with `chunk_overrides={"RTOS", "PHYS"}`, zero signature. Plain output: `auth_alg=0`, total size 6,318,592 B (+96 B vs stock), chunk offsets shift (`M0IM` at `0x3a47a0`); `M0IM/X164/X450/X451/SHRI/RFNV` unchanged byte-for-byte. Encrypted unsigned output (`auth_alg=2`, zero sig) is generated for offline inspection only.

### 5.2 Generated artifacts (all under `/tmp/opencode/wa020-analysis/w3/`; NOT committed)

Candidate A2 (primary; offline-only, unsigned, LK mode-0):

| Artifact | Size (B) | SHA-256 | Notes |
|---|---:|---|---|
| `candidate_a2/cp_wa020_a2_plain.img` | 6,318,592 | `d56698d22cfc935c033120c424c8fc8dbcce83ea537d09dc02e8fe77f460aec0` | deployable-to-bringup only via volatile LK mode 0; `plain_cksum=0x113ebc74`, `encr_cksum=0xa929425c`, `payload_digest=d06a1096df736369d7d0fb85153b7e4becc2ca9f5a735807b8955703244f2b9a`, `auth_alg=0`, zero signature |
| `candidate_a2/cp_wa020_a2_tbie_unsigned.img` | 6,318,592 | `b6a898e496ad43c850a08890e461d5507ef3b5e7dd63788eb017db6cbee54a7f` | inspection only; encrypted round-trip verified (`plain_cksum` same, `encr_cksum=0x048e7466`, `payload_digest=d02aba9c363d006425b9fae8f00c8b234d7663a47d23ec8af522c7749a2a2694`), zero signature; PRAK verification fails |
| `candidate_a2/cp_wa020_a2_tbie_unsigned.img` chunks | — | `RTOS 0c9639e5…2799fc`, `PHYS 2e7444e5…6fa18d` | other 6 chunks equal stock hashes above |
| `candidate_a2/rta7_nvram_r2.bin` | 2,096 | `0933de823222f771ee12fd2a6219f09962381ea7066fb9eaf145f9ef708162ec` | flag `0x16f=1`, CRC `0xbfd3`, equals stock lite NVRAM |
| `candidate_a2/cp_info.txt` | 136 | `c782d42cfad897876ba28b8ff96c21f3315fc8a36b70afb6d10679d435f63f07` | informational only; not parsed by host |
| `candidate_a2/manifest.json` | 9,906 | `b74f1acba18d0ed477800f0a8ac16155b027dc06b8befef6ed1f54f76d4e0cc2` | patch list, hashes, verification, signature gate |

Candidate A1 (diagnostic control: same `0x009e` mapping but keeps `0x1cc0` local ID; statically expected NO-GO at WA020 CP2; no hardware test):

| Artifact | Size (B) | SHA-256 |
|---|---:|---|
| `candidate_a1/cp_wa020_a1_plain.img` | 6,318,592 | `36f6d10d315f9150dcb5607d7a4099cb4cac2803b97be6349224dc2c6a57a794` (`plain_cksum=0x1133046e`, `encr_cksum=0x876562f7`, `auth_alg=0`) |
| `candidate_a1/cp_wa020_a1_tbie_unsigned.img` | 6,318,592 | `7bcbb07ccd0309f2f3577b3cec673eac192e34a6383f81e205d456d8a790cc32` (`encr_cksum=0x6ffa0a1b`) |
| `candidate_a1/rta7_nvram_r2.bin` | 2,096 | `0933de823222f771ee12fd2a6219f09962381ea7066fb9eaf145f9ef708162ec` |
| `candidate_a1/cp_info.txt` / `manifest.json` | 136 / 8,756 | `d38db26849f333ec95aa9db9959c17641e9c25656f3cd9d8bc0a91d66df441fd` / `ce8ad83b13c34d76806b16f56a438ae27afd93c26e8481ad537d3a0e89e182b1` |
| patched chunks | — | `RTOS 8627d7eb…dc94`, `PHYS 164b5717…d502` |

Candidate C (selection/UI control; stock signed CP):

| Artifact | Size (B) | SHA-256 | Notes |
|---|---:|---|---|
| `candidate_c/cp.img` | 6,318,496 | `d5aea357e352af87da298e0863c7c4fdcde3c54eec59e448ec42a4fc927de77b` | byte-identical stock `pigeon_za530/cp.img`; PRAK signed (`plain_cksum=0xb3a5d529`, `encr_cksum=0xf79912da`) |
| `candidate_c/rta7_nvram_r2.bin` | 2,096 | `0933de823222f771ee12fd2a6219f09962381ea7066fb9eaf145f9ef708162ec` | stock lite NVRAM, CRC verified |
| `candidate_c/cp_info.txt` / `manifest.json` | 136 / 1,568 | `42a9b49f6c98b7830af2ff589a3244534cc4f7b34871658792e1aa132c65204f` / `46def6a41d2ce01b0c5ec1bdf9da13c6465424773139b0f8e454f46c95e03242` | selection-only, NO-GO for link |

Selection overlays generated locally from stock `dji.json` (not committed):

| Artifact | Size (B) | SHA-256 |
|---|---:|---|
| `dji_json_alias_za530_lite.json` / `.diff` | — | `32b6eca874370403c8b80c8bb2202853209c0971959a2741b9bea23e23a7be00` / `0d0c2684c32e88438032924600721d4e514d93911a0b4ed001b0c3448a9fa941` |
| `dji_json_dedicated_slot15.json` / `.diff` | — | `bd475d1322c99f6ee9b7bcfc9daa084ca9d515c6f7ee6388eed1c24c3c1a2020` / `4073aaee984aa50f7b24c39eac515b670ee91d952aa009ae4bde59e5d0e0f05d` |
| `w3_build_summary.json` | — | `dd43b3077370fbe68da54e0b34ae11f68321f53d3f5c81f45cc7e5542ae0c621` |

Helper: [`tools/pigeon/pigeon_patch_wa020.py`](../../tools/pigeon/pigeon_patch_wa020.py) (offline builder; refuses mismatched stock hashes/bytes; no embedded key; no device access); synthetic tests in [`tools/pigeon/test_pigeon_wa020_candidate.py`](../../tools/pigeon/test_pigeon_wa020_candidate.py).

### 5.3 Verification performed (`STATIC`)

- `python3 -m unittest discover -s tools/pigeon -p 'test_*.py' -v`: **11/11 pass** (new tests cover movw encodings, A1/A2 RTOS/PHYS patches, rejection of unexpected stock bytes, NVRAM CRC/flag, dji.json alias/dedicated patches).
- Built A2/A1/C with `pigeon_patch_wa020.py`; rebuilt to a second output path: binaries and manifests **byte-identical** (deterministic).
- `pigeon_unpack.py list` confirms candidate plain/tbie: `IM*H v2`, header 448, sig 256, 8 chunks, `RTOS` `0x3a47a0`, unchanged chunk load addresses.
- Independent raw plaintext parse: `auth_alg=0`, 256-byte signature all zero, chunk payloads equal expected patched chunks; `plain_cksum`/`encr_cksum`/`payload_digest` match; six untouched chunks equal stock SHA-256; A2 PHYS diff is exactly 5 local-ID u16 + 3 peer-ID u16; RTOS diff matches table/patch list + 120-byte extension.
- `pigeon_unpack.py extract` on `cp_wa020_a2_tbie_unsigned.img` (TBIE-2020-02): all 8 chunks decrypt and `plain_cksum` verifies; RTOS/PHYS hashes equal plain candidate; other chunks equal stock.
- `arm-none-eabi-objdump` on extracted patched RTOS confirmed the disassembly of `0x101e2534` (accepts `0xbe01` and `0x9e`), `0x101af3b8` (`movw r1,#0x9e`), `0x102385ec` (`movw r0,#0x9e`), `0x101e388c` (`movw r4,#0xa8c1`), `0x102228bc` (`mov r0,#52`) and the relocated 52-entry table (`index 50 = 0x009e`).
- NVRAM recomputed CRC (`0xbfd3`) verified over `0x20..0x81d`; output byte-identical to stock lite NVRAM.
- dji.json alias/dedicated outputs parse as JSON; `support_type` counts 14/15; exact lines match T3's proposed diffs.
- PRAK signature evidence: stock `cp.img` head signature passes with public `PRAK-2020-01`; Candidate A2 unsigned encrypted container fails head signature (`Incorrect signature`). Stock Candidate C remains PRAK-signed.

Reproduction commands (offline):

```sh
cd <OpenDJI worktree>
python3 -m unittest discover -s tools/pigeon -p 'test_*.py' -v
python3 tools/pigeon/pigeon_patch_wa020.py \
  --vendor-dir <slot2>/vendor/modem_firmware \
  --out-dir /tmp/opencode/wa020-analysis/w3 \
  --ogs-path <dji-firmware-tools> --key-name TBIE-2020-02 \
  --candidate all --dji-json <slot2>/system/etc/dji.json
python3 tools/pigeon/pigeon_unpack.py list \
  /tmp/opencode/wa020-analysis/w3/candidate_a2/cp_wa020_a2_plain.img
python3 tools/pigeon/pigeon_unpack.py extract \
  /tmp/opencode/wa020-analysis/w3/candidate_a2/cp_wa020_a2_tbie_unsigned.img \
  --ogs-path <dji-firmware-tools> --key-name TBIE-2020-02 \
  --out /tmp/opencode/wa020-analysis/w3/verify_a2_tbie
python3 <dji-firmware-tools>/dji_imah_fwsig.py -u -k PRAK-2020-01 -v \
  -i <stock_cp_copy.sig> -m <stock_cp_prefix>
```

---

## 6. Candidate C status

- **Artifacts:** stock `pigeon_za530/cp.img` (`d5aea357…`, PRAK-signed) + stock `pigeon_za530_lite/rta7_nvram_r2.bin` (`0933de82…`, flag 1/CRC `0xbfd3`) + informational `cp_info.txt`; `dji.json` alias (or dedicated `124` entry with later UI hook).
- **Why NO-GO for link (`STATIC`):** stock Pigeon `cp_PHYS` local ID is `0x1cc0`, which is excluded by WA020 CP2 allowlist; stock `g_sdr_id_tbl` has no `0x009e`; `sdr_id_to_internal_type(0x009e)` returns `0xff`; peer filters only accept `0xbc01`/`0xbe01` by NVRAM flag; `cp_PHYS` peers are `[0xbc01,0xbe01]`. Even if the host selects `pigeon_wa020`, Pigeon does not advertise an allowed peer ID or recognize Neo 2's `0x009e`.
- **Still useful:** zero-host-hook, fully signed selection/UI/host-pipeline test: verifies `dji.json` overlay/copy, `pigeon_wa020` folder resolution (`cp.img`, `rta7_nvram_r2.bin`), NVRAM CRC/copy to `/cali/sdr/nvram_wa020/`, `/cali/sdr/pigeon_current_type`, Pigeon boot under the unmodified PRAK CP (stock bootctrl path), and expected G2 UI `za530_lite` slot. It does not risk the PRAK/unsigned path and gives the T4/T3 baseline for comparison.

---

## 7. Remaining blockers and gates

| Gate / blocker | Status / exact requirement |
|---|---|
| **W4 owner approval + backup** | Owner must explicitly authorize any hardware install. Verify G2 identity (`e3t_zv900`, `01.15.0000`/build `39158`), take read-only backups/hashes of `/system/etc/dji.json`, `/vendor/modem_firmware/pigeon*`, `/cali/sdr/*`, `pigeon_current_type`, `us_uav.db`, and confirm official Assistant 2 recovery (`01.15.0000` package SHA-256 `BDA9720FC46210D1925986ACC6609E882636F8794E121B53ADB4EACA33D51ED5`; recovery previously verified per T4). No eMMC/bootloader/OTP/RSA/RPMB writes. |
| **W5 volatile LK mode-0 bring-up** | Candidate A2 is unsigned; stock `dji.json` bootctrl flashes `modem-pub_key` first and will reject it. Must load via volatile LK path omitting `modem-pub_key` (owner-gated W5; prior LIVE verified on `10.00.81.84`, **not yet on `01.15`/`39158`**). `cp_wa020_a2_tbie_unsigned.img` is not for boot. Never flash `modem-pub_key` with a patched CP; rollback by power-cycle/agent stock reflash or restore. |
| **Signature / boot** | A2 patched CP has zero signature and fails PRAK verification (confirmed with public `PRAK-2020-01`); cannot be re-signed without DJI private key. No OTA/`/system` write. |
| **PHY / capability** | W1 found no new PHY/DSP generation (`wa020` vs `za530_lite` band/BW tables identical, same CEVA loader; Pigeon X164/X450/X451 left stock). But WA020 CP2's `0xa8c1` peer record has `w1=0x023a0000` / populated `blk1` vs G2 `0x1cc0` `w1=0x020a0000` / zero `blk1` (`w2=0x2082` and band `0x0b1b` match). Whether Neo 2 requires those N3 capability blocks, and whether Pigeon's unmodified PHYS capability bytes/antenna flags suffice, is **`HYPOTHESIS`**; no RF/PHY verification here. |
| **Pairing/identity behavior** | Static code flow shows `get_local_sdr_id` → context/+CP message builders (`0x1019cacc`, `0x101e9de4`, `0x101ae71c`, `0x101b035c/69c/730/ab8`), but whether the WA020 CP2 enforcement (`0x70006c18`/`0x70006c30`) reads exactly this field is inferred from IDs (`HYPOTHESIS`). `enh_pair`/`hlc_certify` behavior for N3 identity, and the `0x101e6eb0` `0x8cc1/0xa8c1` check, are unresolved; verify in W5 logs. `nvram_uncal` `gnd_id`/`uav_id` at `0xB52A004`/`0xB52A00C` were not proven to be written by these patches; check with `modem_info.sh pairid`/logs in W5. |
| **RC path** | No GFSK/ELRS/nRF/`1403` in Pigeon `cp.img`; G2 uses its own SDR RC paths (`fw_0E00_p1_sdr_rc_report_2`, `ThreadFcrTx: set sbus mode`, `hlc_state goto rc_r_gnd out of sync`). Neo 2 RC/air relay on G2 is unverified; `odji-fpv-rc3-spoofer` `neo2_g2` target is experimental/open and not claimed here. |
| **Host/UI** | Alias `113` avoids host hooks and keeps UI compatibility; dedicated `drone_type=124` is accepted by `dji_sdrs_agent` (slot 15/16) but unknown to `libapp_util.so`/`dji_glasses`/`libew_gls.so`/`glass.json` (needs reversible hook/alias). Pigeon `dji_hdvt_gnd` media-capability whitelist (`0x42`/`0x44`) excludes `124`; known `0xFFFC119B` `0x6d` off-by-one bug remains prior known issue. |
| **No link claim** | No Neo 2 hardware, pairing, RF, or flight test was performed in W3. Candidate A2 is a statically grounded, checksum-verified offline candidate only; W5 must establish whether Neo 2 detects/pairs/links. |

---

## 8. Restore / rollback plan (for future owner-gated W5)

1. **No persistent changes in the preferred path:** stop the host agent (`setprop dji.sdrs_agent_service 0` only as part of the approved W5 procedure), pulse `gpio0`, `brload bootarea.img`, fastboot the volatile `modem-*` staging images with `modem-package` = `/data/local/tmp/cp_wa020_a2_plain.img` and `modem-rta7_nvram` = staged `rta7_nvram_r2.bin`, **omitting `modem-pub_key`** (same deny-set as `sdr/pigeon_bringup.py`). Power-cycle or re-enable stock `dji_sdrs_agent` to restore stock Pigeon; stock agent re-flashes all seven `modem-*` from `/vendor`.
2. **If an overlay/bind-mount is used for selection:** unmount `/system/etc/dji.json` overlay and restore stock JSON (`ef9344d6…`, 183,969 B); remove staged/overlaid `/vendor/modem_firmware/pigeon_wa020` (or overlay upper dir), `/cali/sdr/nvram_wa020`, and restore `/cali/sdr/pigeon_current_type` exact bytes (`za530_lite`, 10 B, SHA-256 of content `bebb3daf3a7baacd1a197589bea0fdcf50a594a7e44b1bd5c55b71cf746be02c`); restore `/vendor/modem_firmware/pigeon/cp.img` (`d5aea357…`), `pigeon/rta7_nvram_r2.bin` (`0933de82…`), `/cali/sdr/nvram/rta7_nvram_r2.bin` (`c920d961…` active / `_bak` `8126b822…` per T4) from backups; preserve device-calibrated `rf_nvram.bin`/`amt.bin` hashes from T4.
3. **Emergency recovery:** official DJI Assistant 2 (Consumer Drones Series) V2.1.42 on Windows with cached `01.15.0000` package; no raw eMMC/bootloader/OTP/RPMB writes. Keep `/data/enable_uvc`/root/Tinkerglass state restoration per T4 baseline.
4. Stock files/hashes to verify before any W5 change: T4 baseline §5.2 lists `/system/etc/dji.json ef9344d6…`, `/vendor/modem_firmware/pigeon/cp.img d5aea357…`, `/vendor/modem_firmware/pigeon_za530/*`, `pigeon_za530_lite/*`, `/cali/sdr/*`, `pigeon_current_type`, `us_uav.db`, `us.db`, `ms_setting.json`. Candidate A2 binary artifacts stay outside the repo under `/tmp/opencode/wa020-analysis/w3/`.

---

## 9. Evidence index

- T2 WA020 inventory (`findings/sdr/pigeon-wa020-inventory.md`) and delta/G1 (`findings/sdr/pigeon-wa020-delta.md`, separate branch) — stock hashes, CP2 allowlist/enforcement `0x70006c18`/`0x70006c30`, `wa020` vs `za530_lite` band/PHY/DSP equality.
- T3 Pigeon selection (`findings/sdr/pigeon-wa020-selection.md`, separate branch) — dynamic `dji_sdrs_agent` selection/capacity 16, UI whitelist, exact `pigeon_wa020`/NVRAM layout, Pigeon RTOS sites, Candidate C alias.
- T4 G2 baseline (`findings/sdr/pigeon-wa020-g2-baseline.md`, separate branch) — live `01.15.0000`/`39158` hashes, current selection `za530_lite`/113, recovery package hash, files to back up.
- [Pigeon architecture](pigeon-zv900-architecture.md) — `IM*H` header/CTR/plain_cksum, LK mode-0 prior LIVE bring-up, `modem-pub_key` flow, `pigeon_repack.py`/`pigeon_bringup.py`.
- Local artifacts used read-only under `~/.opendji-safe/zv900/plaintext/01.15.0000/extracted/slot2/` (`dji.json`, `pigeon_za530/*`, `pigeon_za530_lite/*`, `pigeon/bootarea.img`), `~/.opendji-safe/zv900/pigeon_variants/` (14 variant PHYS/RTOS), and G3 1600/N3 1500 decrypted `wa020`/`za530_lite` CP/CP2 tables. No vendor binaries or keys are committed; generated candidate binaries remain under `/tmp/opencode/wa020-analysis/w3/`.
