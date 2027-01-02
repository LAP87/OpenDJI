# Pigeon WA020 port — W1 Sparrow2 `wa020` vs `za530_lite` delta and Gate G1

**Date:** 2027-01-02  
**Status:** offline static analysis complete (W0–W1); no hardware, ADB, RF, flash or pairing operation performed.  
**Scope:** determine what `WA020` (Neo 2) changes in Sparrow2 versus the O4 Air Unit `za530_lite` baseline, and whether G2 Pigeon `pigeon_za530` can be minimally patched or needs a new Pigeon radio implementation.  
**Evidence labels:** `STATIC` = read-only analysis of local artifacts; `LIVE` = prior live-captured artifact/log (not a new hardware test here); `HYPOTHESIS` = inferred, unverified.

**Companion inventory:** [`pigeon-wa020-inventory.md`](pigeon-wa020-inventory.md) and tool [`tools/pigeon/wa020_inventory.py`](../../tools/pigeon/wa020_inventory.py) contain all container/file hashes, sizes, chunks, `cp_info.txt`, `dji.json` `support_type`, and NVRAM comparisons.

### Inputs and provenance used for W1

- **G3 `01.00.1600` (raw + decrypted):** `/home/lenny/.opendji-safe/g3-1600-full/full/vendor/modem_firmware/sparrow2/` and `/home/lenny/.opendji-safe/g3-1600-full/radio-analysis/decrypted/{wa020,za530_lite}/` (G3 1600 `plain_cksum` verified 60/60 containers; 7/7 chunks for both variants; `wa020` container plaintexts equal `decrypted-all/zv902-wa020` per `zv902-1600-radio.md`).
- **N3 `01.00.1500` (raw + live plaintext):** `/home/lenny/.opendji-safe/zv300/live-1500-20261231/vendor/modem_firmware/sparrow2/` and `/home/lenny/.opendji-safe/zv300/plaintext/01.00.1500/radio/plaintext/{wa020,za530_lite}/`; all 7 chunks per variant have local `extract.json` size/SHA-256 entries that re-verify exactly and match the container `plain_cksum`.
- **N3 `01.00.1300` (raw + live AP/L1C plaintext):** `/home/lenny/.opendji-safe/zv300/live-1300-20270101/vendor/modem_firmware/sparrow2/` and `/home/lenny/.opendji-safe/n3-all-variants-20261225/plaintext/{wa020,za530_lite}/` (AP + L1C BLLK + L1C2; live-dumped and checksum-verified in that record; `wa020` equals `n3_0900_p5`/N3 0900 P5 plaintext byte-for-byte). N3 1300 `cp`/`dsp` plaintext is **not present** in the verified local plaintext sets, so CP/DSP behaviour below is compared on G3 1600 and N3 1500; N3 1300 container hashes still establish identity/size differences.
- **N3 `01.00.0900` P5 and `decrypted-all`:** N3 P5 plaintext (`zv300/gap_run/plaintext/p5/{wa020,...}`) and P5 Ghidra indexes (`zv300/gap_run/index/p5_radio*`) used only for supplementary function-level comparison. **Caveat (`STATIC`):** `decrypted-all/{n3arch-wa020,n3arch-za530_lite,fw1000-wa020,fw1000-za530_lite}` files are high-entropy (≈ 7.999 bit/B, zero fraction 0.004) and fail checksum expectations; they were not used as plaintext.
- **Pigeon (`G2 01.15.0000`):** `/home/lenny/.opendji-safe/zv900/plaintext/01.15.0000/extracted/slot2/vendor/modem_firmware/pigeon*` and `/home/lenny/.opendji-safe/zv900/pigeon_variants/` (14 variant decrypted chunk sets; no device access here).
- **Build lineage (`STATIC`, AP build strings):** G3 1600 `wa020` `2025-11-03`/`2025-11-27`; N3 1300 `wa020` `2026-01-06`/`2026-01-09`; N3 1500 `wa020` `2026-04-29`/`2026-11-25`; G3 1600 `za530_lite` `2025-11-28`/`2026-04-01`; N3 1500 `za530_lite` `2025-11-28`/`2026-11-26`. All `wa020` builds remain the same architecture family; dates are not ID evidence.

---

## 1. Gate G1 — verdict

**G1 verdict: `GO (CONDITIONAL)` for a bounded offline Pigeon patch (`Candidate A2`-style, with W2/W3 verification); `NO-GO` for an unchanged-identity / ID-only Pigeon patch (`Candidate C` and any patch that retains G2 peer ID `0x1cc0`); `NO-GO` for any hardware step until W2/W3 gates and owner approval.**

What W1 establishes (all `STATIC` unless noted):

1. **No new Sparrow2 PHY/DSP generation is present in `wa020` relative to `za530_lite`.** The 8-band/96-byte L1C frequency table is byte-identical across G3 1600 and N3 1500 `wa020`/`za530_lite` (`SHA-256 fb0c43e565ad0687a116fa216353357267f0e3453b239fd0c55f97a9a8f0d9c4`), the 64-byte L1C bandwidth anchor table is byte-identical (`SHA-256 8421690d91683a2f2e111e559746e4d9dd58db76ba4091366163c6b2836add2e`), the TXDFE/RXDFE/CORE_CTL/L1C_INTC base register families are present in both, and the CEVA-X DSP record containers both have 66 records (45 type-1 / 20 type-2) with the **same 1,312-byte loader** (`SHA-256 35eb2ce4190da3bb9ac44a7721106aeafa234e6dc8d0da6f57e501cbbf1b6bf3`) at `0x73340000`; 86.6% of aligned 16-byte blocks in the DSP payload are byte-identical. Pigeon `pigeon_za530` already implements the O4 Lite/Pro side (`pigeon_za530/cp.img` supports aircraft IDs `0xbc01`/`0xbe01`); W1 finds no PHY blocker requiring a new Pigeon radio implementation.
2. **WA020 is nevertheless not a one-byte ID change.** AP/CP/CP2/L1C/L1C2/DSP/IPC/SCP/pwr differ at build/profile level; in particular:
   - CP2 is a different overlay generation and load address: G3/N3 `wa020` CP2 is `23,660`/`23,804` B at `0x73078000`; `za530_lite` CP2 is `56,924`/`56,936` B at `0x733ca000`. The compressed CP2 RW table differs in size, target ID and peer allowlist.
   - WA020 air-side CP has a **hard peer allowlist that excludes Goggles 2 (`0x1cc0`) and Integra (`0x44c4`)**. Decoded `wa020` CP2 target ID is `0x009e`; G3 1600 allowlist = `0x8cc1, 0xa8c1, 0x8281, 0x8481, 0x01c5`; N3 1500 allowlist = `0x8cc1, 0xa8c1, 0x8281, 0x8481`; `0x1cc0` and `0x44c4` do not occur anywhere in the decompressed `wa020` table. The CP enforcement routine (`0x70006c18` in G3 1600; `0x70006c30` in N3 1500) rejects a peer not in the list. By contrast, `za530_lite` CP allowlist contains `0x1cc0, 0xe170, 0x44c4`.
   - Pigeon `pigeon_za530/cp_PHYS.bin` stores local ID `0x1cc0` at offset `0x00` (all 14 decoded Pigeon chunk trees — base + 13 variants — have low 16 bits `0x1cc0`) and lists supported aircraft IDs `[0xbc01, 0xbe01]` at `+0x1c` (count 2 at `+0x18`); it does not list `0x009e` and decoded Pigeon chunks contain no literal `wa020`/`neo2` strings.
3. **Therefore:** adding only a `dji.json` row or only adding `0x009e` to Pigeon while still announcing G2 identity `0x1cc0` is statically predicted to fail the `wa020` CP peer check. A viable bounded patch must additionally present an allowed peer identity (e.g. `0xa8c1` N3 or `0x8cc1` G3, per W2/W3 candidate design) and add the `0x009e` aircraft support/mapping path. Whether Pigeon's RTOS can be patched to do that cleanly, and whether Neo 2 requires `enh_pair`/extra `blk1..blk3` modes when the peer is `0xa8c1`/`0x8cc1` (`HYPOTHESIS`), is exactly what W2 must resolve before any hardware step.

**Stop conditions for the conditional Go:** (a) W2 finds Pigeon `pigeon_za530` cannot present an allowed `wa020` peer ID or lacks the required pairing/role/capability path; (b) offline/live evidence later shows WA020 requires a `blk1..blk3` PHY mode or `enh_pair`/certify behaviour not implemented by Pigeon `za530`; then Candidate A is `NO-GO` and Candidate B scope must be estimated (potential new Pigeon CP/DSP work). W1 alone does **not** justify hardware: props-off owner-gated W4/W5 remain required.

---

## 2. Chunk-by-chunk comparison — G3 `01.00.1600` (`wa020` vs `za530_lite`)

All hashes below are SHA-256 of the verified plaintext chunks (`radio-analysis/decrypted/{wa020,za530_lite}`); container hashes and `plain_cksum`s are in the inventory. Byte-diff % is over the common length; string Jaccard uses 4+ printable-byte sets.

| Component | `wa020` size / SHA-256 | `za530_lite` size / SHA-256 | Byte diff | Structural / functional delta |
|---|---|---:|---|---|
| `ap_BLLK` | 314,600 `866ca62636b2ec4d077c79cc5113e53ab486ec9cf83614e41b5253d59600fe9a` | 316,716 `ab20dcb230d807cea388d50f9c8298a62c6f1cd7b162530cc9840c368c2b0f4f` | 93.0% | String sets 3,678 vs 3,664, Jaccard 0.904; P5 N3 Ghidra mnemonic/operand-normalized function matches 838/1,538 (`STATIC`). Both include `[enh_pair]` (3 hits), `hg gfsk` (29 vs 30), `clear pair info` (2), `0x0102` (1), `sdr change role` (4), `BOOT_INFO` (1); `wa020`-only `s13:0x…` (1), `force set pair ui_idx` (1), full register-context dump strings; `lite`-only `MSG_FILTER` (8 vs 1), `fly_status` (2), relayed-device log strings. `[enh_pair]` log prefix is `HDVT` in `wa020` vs `CP_IF` in `lite`. No literal `wa020`/`WA020`/`neo2` strings in either. Host-facing AP is not used by G2 Pigeon (`switch_ap_mask: 0` in G2 `dji.json`). |
| `cp_BLLK` | 448,368 `f0aeae5e3de2dcc002f82a9cabbf4b8327820d668e1142f8f3ee8045ea6ef8b9` | 451,740 `72e0d738e6e51dcfc5aa78949e6f28e42a4fdcb275d0a6105be9a5946947dd94` | 97.0% | String sets 3,117 vs 3,206, Jaccard 0.467; P5 normalized function matches 956/2,521 (`STATIC`). Same CP base load `0x70000000`; `wa020` CP2 load `0x73078000` vs `lite` `0x733ca000`. `sdr_id` table (52 × u16) starts at file offset `0x6c3e8` in G3 `wa020` (N3 1500 `0x6c458`, lite `0x6d768`): index 0 `0x1cc0`, index 33 `0xbc01`, index 34 `0xbe01`, **index 50 `0x009e`**, index 51 `0x009f`. `sdr_id`→internal value helper at G3 `0x10c8c` / N3 1500 `0x10d24` / G3 lite `0x111de`: `0x009e → 0x8c (140)`, same as `0xbe01`/`0x009f`; `0x2828 → 0x7c (124)` (not Neo 2; do not confuse with `dji.json` `drone_type=124`). No hardcoded `movw #0x009e` branch; only `cmp r0,#0x9e` at those helper sites. CP2/peer allowlist described below. |
| `cp_CP2` | 23,660 `5afc771f38d38cc3c1444a5334f0a16e2f252a4f3160d775f6c51f10fd023c90` | 56,924 `df3265a2b825437047bb6bf191900ed71003874f5ba3c6ff89d632fa5400d3ef` | 97.0% | Different overlay generation/slot: `wa020` @ `0x73078000`, `lite` @ `0x733ca000`. `wa020` decompressed CP2 RW table (7,236 B, `SHA-256 34fe3510…e89e8`, produced by the CP `__decompress1` routine at `0x7000047c` from compressed source offset `0x4db4`, output base `0x7307cdb4`): target UAV ID `0x009e` at offset `0x193e`; capability record at `0x1478` has `w1=0x01350000`, `w2=0x00002042`, band mask `0x0b1b` at `+0x68`, and `blk0=708003000c1000000c4000009907c030`. `lite` decompressed table (5,428 B, `SHA-256 1dd7f86b…70f850`): contains record `0x1cc0` at `0x160` (`w1=0x020a0000`, `w2=0x00002082`, band `0x0b1b`, `blk0=7080030004100000044000009907c030`, `blk1`/`blk2` all zero), record `0xbe01` at `0xc68` (`w1=0x01050000`, `w2=0x00001041`, band `0x0a1a`), plus N3/G3/RC records; it contains G2/G3/N3/Integra/RC IDs in its allowlist, unlike `wa020`. `wa020` CP2 strings include `product_sn` (only `wa020`; lite CP2 lacks it), `fw_0900_sdr_uav_report_s2`, `fw_0E00_p1_sdr_rc_report_s2`, `model_num`, `devcie_name`; lite CP2 is larger and includes `hlc_amt.c`, `hlc_drtk.c`, `rrm_antenna_adjust.c`, `rrm_test_api.c`, `local_cmd.c` strings that are in lite CP2 (same names also appear in CP BLLK for both). |
| `dsp_BLLK` | 254,368 `64a215cfd3f70d317d144b34ac5e5f6852a160153cf8f66883a1aa16f550cc2e` | 255,040 `4b73af7013116029b399acc9f0abfa9e82b418a52070bf673a0e5f29dd5cc074` | 70.1% | Both CEVA-X record containers: 66 records, 45 type-1 / 20 type-2, 2/5 segments; main code 177,856 vs 178,560 B; identical 1,312 B loader (`35eb2ce4…`) at `0x73340000`; 86.6% of aligned 16-byte blocks common; string Jaccard 0.933 (mostly dates/one log string). No new DSP ISA/build generation. |
| `l1c_BLLK` | 308,600 `1328fa2e5d18999a0fe602de4c0e93f37c1c70bca8af01acd177795b578c6eba` | 313,984 `90d29dfcdc984132099c2e3b7a05ad0957e9dc1cb7b22d0f44112724ddf6addc` | 90.5% | 8-entry band table (12-byte records, 96 B) at `0x45b5c` (`wa020`) / `0x47054` (`lite`) is **byte-identical**, SHA-256 `fb0c43e565ad0687a116fa216353357267f0e3453b239fd0c55f97a9a8f0d9c4` (exact 96-byte table listed below). 64-byte BW anchor table at `0x472c8`/`0x48730` byte-identical (`SHA-256 8421690d91683a2f2e111e559746e4d9dd58db76ba4091366163c6b2836add2e`). Same TXDFE (`0x52080000`/`0x52081000`), RXDFE `0x50020000`, CORE_CTL `0x50013000`, L1C_INTC `0x5200c000` literal sets; only non-date string diff `[DumpCfg] … dp_set` vs `… tx_dp_set` debug format. Normalized function matches 566/963. |
| `l1c_L1C2` | 316,364 `f06ea57e8f51849793c67d3ae5117f440e34f5d38c095ad551fb96f25eaf7a2d` | 330,104 `d2430b1f330adc756efaad908660cfe3eda8893c98df3698fa37a5425a82d33e` | 96.8% | Same L1C2 load `0x73018000` and same O4 PHY generation; no `L1C3` (both have only L1C2; `L1C3` is introduced by G3 `wa530`/`wa030`/`universal`, not `wa020`). Normalized function matches 621/1,017; string Jaccard 0.428 (debug format/build differences). |
| `scp_BLM0` | 57,552 `9968c90b5cada88e46392d51332f4d81b0951242287a88e064a19cccc131167b` | 46,188 `9362ef18682cffc65ff14dc9b95fcd96e2589d18eb4da514508c6f7f9da43c9f` | 93.1% | Sparrow2 SoC power-management core (Cortex-M0 class), not Pigeon M0IM/RTOS. G3 1600 `wa020` carries the 57,552 B build (`9968c90b…`) shared with G3 `universal`/`wa030`/`wa520`/`wa521`/`wa530`; G3 `lite` carries 46,188 B (`9362ef18…`). N3 1300/1500 `wa020` carry 46,188 B (`9362ef18…`), identical to N3 `za530_lite`/G3 `za530_lite`; N3 1500 all variants except `wa520` share that 46,188 B payload. **Relevant N3 base is 46,188 B `9362ef18…`**; G3 `wa020`'s 57,552 B is an older G3 SCP variant, not a WA020-specific difference. |

### 2.1 G3 `wa020` vs `za530_lite` exact band and bandwidth tables (`STATIC`)

The 8-entry band table is 96 bytes at `0x45b5c` (`wa020`) and `0x47054` (`lite`); both have SHA-256 `fb0c43e565ad0687a116fa216353357267f0e3453b239fd0c55f97a9a8f0d9c4` and begin:

```text
e903 b004 f4a02400 e8030000   1001..1200, base 2,400,500 kHz, step 1,000 kHz
1008 8708 10474e00 e8030000   2064..2183, base 5,130,000 kHz, step 1,000 kHz
8808 eb08 d01b5000 e8030000   2184..2283, base 5,250,000 kHz, step 1,000 kHz
ec08 ea09 30775300 e8030000   2284..2538, base 5,470,000 kHz, step 1,000 kHz
eb09 800a 3c5d5700 e8030000   2539..2688, base 5,725,500 kHz, step 1,000 kHz
810a b30a 2ca75900 e8030000   2689..2739, base 5,875,500 kHz, step 1,000 kHz
1e00 4402 20830c00 c8000000   30..580, base 820,000 kHz, step 200 kHz
4e02 de03 c05c1500 c8000000   590..990, base 1,400,000 kHz, step 200 kHz
```

The 64-byte bandwidth/DFE anchor at `0x472c8`/`0x48730` is likewise identical (`01020300010203000000000007000400…`, SHA-256 `8421690d91683a2f2e111e559746e4d9dd58db76ba4091366163c6b2836add2e`). N3 1500 `wa020`/`lite` place the same 96-byte band table at `0x4629c`/`0x47400` with the same hashes. This supports the `STATIC` claim that WA020 does not add a new frequency plan or L1C PHY generation relative to `za530_lite`.

### 2.2 N3 `1500` and N3 `1300` chunk comparison (`STATIC`)

N3 1500 verified live plaintext (`extract.json` sizes/hashes match):

| Component | `wa020` size / SHA-256 | `za530_lite` size / SHA-256 | Note |
|---|---|---:|---|
| `ap_BLLK` | 314,716 `7a6a6d46a5b156f9efe62e248463ca2af2c571c0ed433d468c021644e37c790d` | 316,716 `7085f7d16803cba9139b1a87725aba1b00808e90ab97efa79d29073cc96b9136` | 95.3% byte diff; same AP delta pattern as G3 1600 (build dates differ; `s13`/`enh_pair`/GFSK strings same pattern) |
| `cp_BLLK` | 448,480 `a634e03a114616d580321f363931e6d31c4bf34db98770bc46b98db30d14c9ba` | 451,760 `0db502d2d1b04943d834ae3a2a359ecd1cd0f9e601ec79635d919dac17af4dbf` | 97.0% byte diff; CP2 decode target/allowlist below |
| `cp_CP2` | 23,804 `21fe8f4e4177aef3bfe178ef3e3dced357f9e473a2892ea5a11e28c24ec44df6` | 56,936 `bf75b213d15b0dd9fa093bb59dfb2c944398d7765ba5c96fa168f5fa248d0e53` | loads `0x73078000` vs `0x733ca000`; decompressed wa020 table 7,504 B (`SHA-256 e43576c9…73cd65`) vs lite 5,428 B (`37398835…501834`) |
| `dsp_BLLK` | 254,848 `ec4513852892577a86971c859dbca77db711194410170b666844db1b874074a6` | 255,040 `7bcbe40f747972d67ee1c7cc8cd5e819edd7e8c4ff9813673402463bfdfb4cd3` | 69.7% byte diff; same CEVA record family |
| `l1c_BLLK` | 310,512 `7f0a5700f7ca0fb3239e2a6ce0c2b9d402a0c5f38c426eeef7e81477bd4cf4a0` | 314,476 `8bc0d005343e6e7e8b86c79e6e3b9271ed3c0206609c0137bfe43e3c8976e2ee` | 90.5%; band table identical |
| `l1c_L1C2` | 330,688 `cd157ec7bc8b0632bbdeb0d06662e4b96c42204ef278815800482c7c3415b3b0` | 331,920 `56e8592231ad38cb142be375a33e70630cd2688042f478ced082937201d9a9fb` | 96.7%; no L1C3 |
| `scp_BLM0` | 46,188 `9362ef18682cffc65ff14dc9b95fcd96e2589d18eb4da514508c6f7f9da43c9f` | 46,188 `9362ef18682cffc65ff14dc9b95fcd96e2589d18eb4da514508c6f7f9da43c9f` | **byte-identical** |

N3 1300 live dumps (AP/L1C only): `wa020` `ap_BLLK` 314,636 `b359a79bf64df96f81bde7620cc50d5aedbe4956f45a7eb05ef40aa7e445cfd8`, `l1c_BLLK` 309,120 `81d526940d3ab8f3aa7ee506a225e6a8eaebf0c1cdb7ba73a955381c5d0521b8`, `l1c_L1C2` 318,248 `b948d2ec1db69a1d4be27eacb04f7baba1f72d45eadce00934dabf76054fd8dd` (byte-identical to P5 N3 0900 `wa020`); `za530_lite` `ap_BLLK` 316,716 `5c136590fbb41ea1dc41562d2dec46754cc8ae4bb9939080af885dad5bc8fa4c`, `l1c_BLLK` 314,476 `3000f15ce785c69c50ae7c8d93e15f06b042fe6b0d3e04dd58ad5734f224f92d`, `l1c_L1C2` 331,920 `56e8592231ad38cb142be375a33e70630cd2688042f478ced082937201d9a9fb`. N3 1300 containers: `wa020` `ap.img` 315,264 `5badc96d…af71`, `cp.img` 472,704 `37e55eb2…6a99`, `dsp.img` 254,976 `1b68ecdc…fdaa`, `l1c.img` 628,032 `e35a9b38…1a5a`, `scp.img` 46,816 `d62a800f…bb0e`; `za530_lite` `ap.img` 317,344 `07bc1df5…0287`, `cp.img` 509,312 `09ff28e0…5685`, `dsp.img` 255,648 `ba7bb392…780e`, `l1c.img` 647,072 `a5e5e343…b06d`, `scp.img` 46,816 `2b671280…6e59`. Full 64-hex hashes and chunk metadata are in the inventory.

---

## 3. CP2 compressed RW table, allowlist and capability records (`STATIC`)

The CP `__decompress1` routine (`wa020/cp_BLLK.bin` file offset `0x47c`, VA `0x7000047c`, Thumb) is a keyless LZ-style decoder (token low 2 bits literal count, high nibble match count, 6/14-bit back-reference). Reimplementing it in Python reproduces the previously saved decoded tables byte-for-byte and gives these independently verified tables:

| Build | Compressed source (CP2 file offset → RAM) | Output | Output SHA-256 | Target UAV ID (offset) | Peer allowlist |
|---|---|---:|---|---|---|
| G3 1600 `wa020` | `0x4db4` (`0x7307cdb4`) | 7,236 B | `34fe351019eb7e47d77355fd0a6bd711d0c77541ec2b7e134cb1b181065e89e8` | `0x009e` @ `0x193e` | `0x8cc1, 0xa8c1, 0x8281, 0x8481, 0x01c5` @ `0x1ab6`; combo rows 5 × 4 u16 @ `0x1ac0` |
| N3 1500 `wa020` | `0x4db4` | 7,504 B | `e43576c9c857735b5258c7b0d151ac27798e6b9c7187a886a6c1c0fcf873cd65` | `0x009e` @ `0x1a52` | `0x8cc1, 0xa8c1, 0x8281, 0x8481` @ `0x1a54`; combo rows 4 × 4 u16 @ `0x1bd2` |
| G3 1600 `za530_lite` | `0xd4c8` (`0x733d74c8`) | 5,428 B | `1dd7f86b3cec4143bfeadb8761a542b8eec4caf1ee2cda889728f105d570f850` | `0xbe01` @ `0x11ea` (also `0x1cc0` at `0x160`) | `0x8cc1, 0x1cc0, 0xe170, 0xa8c1, 0x44c4` @ `0x1300` |
| N3 1500 `za530_lite` | `0xd4d8` | 5,428 B | `3739883519c1861fb38763f17e4b0cc02ee72cea41d063da2a4f004cb2501834` | — | includes `0x1cc0`/`0x44c4` like G3 lite (contains `1cc0` at `0x160`; allowlist sequence at `0x1328`) |

**Enforcement in `wa020/cp_BLLK.bin` (`STATIC`):**

- Function `0x70006c18(uav_id, peer_id)` (G3 1600): loads literal `0x7307e6f0` and compares `u16 [literal+2]` (= decompressed `0x193e`) with `uav_id`, then loads literal `0x7307e86a` (= decompressed `0x1ab6`) and loops 5 u16 entries comparing to `peer_id`; returns `1` only on match, else `0`. Its literal addresses prove the decompressed table base is `0x7307cdb4`. Callers: `0x7001bf70`, `0x7001c250`, `0x7002edee` (LRRC/pairing code; callers return error codes `3`/`1` on failure).
- Function `0x70006b74(peer_count, ids[4])` reads combo rows at literal `0x7307e874` (= decompressed `0x1ac0`) and checks up to 4 peer IDs against the allowed 5-row table; caller `0x7002ec34`.
- N3 1500 `wa020` corresponding function `0x70006c30` checks `uav_id == 0x009e` and loops 4 entries at `+0x4` from literal `0x7307e804` (= decompressed `0x1a54`); its mapping helper `0x10d24` is byte-identical to G3 `0x10c8c` (`0x009e→140`).
- The decompressed `wa020` G3 table contains **no** occurrence of `0x1cc0` or `0x44c4` (u16 or u32 search), while the `za530_lite` table contains record `0x1cc0` and allowlist entries `0x1cc0`/`0x44c4`. Thus the peer restriction is a genuine WA020-vs-O4-Lite delta, not a tooling artefact.

**Capability fields (relative to record start S, verified in decoded tables):**

| Build / record | S offset | `sdr_id` at S | `w1` at S+4 | `w2` at S+8 | band mask S+0x68 | `blk0` S+0x94 | `blk1` S+0xb4 |
|---|---:|---:|---|---|---|---|---|
| G3 1600 `wa020` Neo 2 | `0x1478` | `0x009e` | `0x01350000` | `0x00002042` | `0x0b1b` | `708003000c1000000c4000009907c030` | `f08007002840000028400000a5eb6159` |
| G3 1600 `wa020` G3 | `0xd84` | `0x8cc1` | `0x023a0000` | `0x00004084` | `0x0b1b` | `708003000c1000000c4000009907c030` | `f08007002840000028400000a5eb6159` |
| G3 1600 `wa020` N3 | `0x17c4` | `0xa8c1` | `0x023a0000` | `0x00002082` | `0x0b1b` | `708003000c1000000c4000009907c030` | `f08007002840000028400000a5eb6159` |
| G3 1600 `za530_lite` G2 | `0x160` | `0x1cc0` | `0x020a0000` | `0x00002082` | `0x0b1b` | `7080030004100000044000009907c030` | `00000000000000000000000000000000` |
| G3 1600 `za530_lite` O4 Lite | `0xc68` | `0xbe01` | `0x01050000` | `0x00001041` | `0x0a1a` | `708003000c1000000c4000009907c030` | `f08007002c4000002c400000a5eb6159` |

`STATIC` observation: `wa020`'s `0xa8c1` (N3) and `0x8cc1` (G3) records carry populated `blk1` whereas the `za530_lite` `0x1cc0` (G2) record leaves `blk1`/`blk2` zero. If G2 presents an N3/G3 identity to Neo 2, Neo 2 may expect those populated blocks or negotiate capabilities dynamically (`HYPOTHESIS`; verify in W2/live). `wa020` `0xbe01` is not present in its table; only allowed peers + target `0x009e` and combos are stored.

**Strings/pairing note (`STATIC`):** `wa020` AP (G3/N3 1500) has `[enh_pair]` (3 occurrences) and `0x0102` (1), as does lite AP; `wa020` also has `s13:0x%8.8x`, `force set pair ui_idx`, and `hg gfsk` (29 hits) while lite has extra `MSG_FILTER`/`fly_status`/relay logs; both have `sdr change role` (4) and `clear pair info` (2). CP both include `hlc_certify.c` (1 each) and `hmac.c` (10 vs 14 refs) strings; Pigeon `cp_RTOS` has zero `[enh_pair]`/`hg gfsk`/`sdr change role` strings but has generic `pair`/`role`/`product_sn`/`model_num` strings. The `wa020` CP2 includes a `product_sn` field in its `fw_0900_sdr_uav_report_s2` structure; `za530_lite` CP2 does not have that string.

---

## 4. `ipc.bin`, `pwr.bin`, `scp.img`, NVRAM (`STATIC`)

- **`ipc.bin` (608 B):** G3/N3 `wa020` = `0db397db…f70b76b`, `za530_lite`/`za530_pro` = `48062f16…4b57e5`; the 5 differing bytes on all three roots are offsets `0xbf`, `0xc0`, `0xc4` in the 512 B SDRH payload (file offset `0x50` payload base) plus trailer u16 at `0x24e–0x24f` (`0x4572` vs `0xfbde`). Parsing 25 queue records (8-byte payload header + 25 × 20-byte records) shows only record index 5 differs: `wa020` `20 00 05 04 00 00 00 00 00 00 00 00 06 00 02 01 00 00 00 00` vs `lite` `20 00 05 01 80 00 00 00 20 00 00 00 06 00 02 01 00 00 00 00` (fields at record offsets 4/6/8). Semantic name unknown (`HYPOTHESIS`: queue geometry/buffer entry); this is internal Sparrow2 AP↔CP layout, not a Pigeon format.
- **`pwr.bin` (123,248 B):** G3 1600 `wa020` `014516e6…6bc0` (Group A with `universal`/`wa030`/`wa530`) vs `za530_lite` `e23b9980…7a7b` (Group D with root/`wa521`/`za530_pro`); `pwr_tables.py diff` shows all 15 8 KiB tables differ in sentinel placement/values. On **N3 1300** both are byte-identical `a3b6ba7e…5688`; on **N3 1500** both are `2be41d2e…f1fb3` (and match `wa030`/`wa530`/`wa530` etc). Thus the G3 1600 power-group difference is regulatory/profile selection, not a universal WA020-vs-lite hardware split; `pwr.bin` is a Sparrow2 SDRH data blob with no Pigeon equivalent (G2 uses Pigeon `RFNV`/RTOS power handling). No evidence here that Neo 2 requires a different TX-power group than Pigeon provides; regional RF compliance remains `HYPOTHESIS`/owner-gated.
- **`scp.img`:** G3 1600 `wa020` 57,552 B `9968c90b…167b` vs lite 46,188 B `9362ef18…43c9f`; N3 1300/1500 `wa020` and lite are both 46,188 B `9362ef18…43c9f` (N3 1300 container `plain_cksum 0x590559b3` matches that chunk). N3 base is the relevant WA020 base; SCP is host/radio power management and absent from Pigeon CP chunk set.
- **NVRAM:** G3/N3 `cp_nvram.bin` (1,120 B `04993c92…fdc9`), `rf_nvram.bin` (10,336 B `c9e59a11…78d7`), `share_info.bin` (80 B `15b4f6d6…400f`) are identical across all variants including `wa020`/`za530_lite`; see inventory §4. G2 Pigeon has different files: `rta7_nvram_r2.bin` 2,096 B (`pigeon_za530` `8126b822…ed7c`, `pigeon_za530_lite` `0933de82…62ec`, differing at 3 bytes `0x16f`, `0x81e`, `0x81f`; `pigeon_wa520` equals `pigeon_za530`) and base `rf_nvram.bin` 114,736 B (`882bead1…baab8c5`); Pigeon variant `cp.img` also carries 65,536 B `RFNV` chunk. No Sparrow2 NVRAM can be copied into Pigeon; Pigeon has no `cp_nvram.bin`/`wa020` NVRAM known.

---

## 5. Pigeon `pigeon_za530` / CEVA comparison and implications

- **Architecture (`STATIC`):** G2 `pigeon_za530/cp.img` is 6,318,496 B (`d5aea357…e77b`), 8 chunks `RTOS` 3,819,304 @ `0x10020000`, `M0IM` 6,112, `X164` 1,007,584, `X450` 928,704, `X451` 482,272, `SHRI` 56, `PHYS` 8,192, `RFNV` 65,536. `pigeon_za530_lite/` has no `cp.img`; its `cp_info.txt` points to `glass_for_wa520` and only provides `rta7_nvram_r2.bin` 2,096 B (`0933de82…`). G2 `dji.json` maps only `za530_pro`/`za530_lite` to `pigeon_za530`; it has no `wa020` row.
- **`cp_PHYS` table (`STATIC`):** all 14 decoded Pigeon `cp_PHYS.bin` files (base + 13 variants) store local ID `0x1cc0` at offset `0x00` (some carry high bits in the same u32, low 16 bits still `0x1cc0`). `pigeon_za530` at `+0x18` has count `2`, `+0x1c` `0xbc01`, `+0x20` `0xbe01`; `pigeon_wa520` count 1 `0x8801`; `pigeon_wm169_unit` count 1 `0x2828`. No `0x009e`/`wa020`/`neo2` string or ID list entry exists in Pigeon chunks.
- **CEVA DSP (`STATIC`):** Pigeon `X164` 1,007,584 B (`cc95d296…603e7`), `X450` 928,704 B (`c3fc524e…ee2d`), `X451` 482,272 B (`96f66060…519c`) versus Sparrow2 `wa020` DSP 254,368 B (`64a215cf…cc2e`). All start with `{format=1, 0x1000}` and share CEVA-X NOP/padding words (`0x3ca03ca0`, `0xf8000000`, `0x9aa0`, `0xdaa0`), but top-100 32-bit word Jaccard is only `0.047` (`wa020` vs X164) versus `0.869` (`wa020` vs `lite`); existing [`sparrow2-dsp-vs-pigeon-ceva.md`](sparrow2-dsp-vs-pigeon-ceva.md) documents the same split (X164 0.042, X450 0.307, X451 0.22 vs `za530_lite`). Same ISA family, different implementation/generation; Pigeon's three DSP images cannot be replaced by the single Sparrow2 DSP and no DSP port is indicated for the same O4 generation.
- **High-level behavioral strings (`STATIC`):** Pigeon `cp_RTOS.bin` (`d0af8ce8…f51b`, 3,819,304 B) contains generic `pair`/`role`/`product_sn`/`model_num` strings and `SSFN` logging, but no `enh_pair`, `hg gfsk`, `sdr change role`, `0x0102`/`0x0605` strings; it is a separate P1 ARMv7 RTOS implementation, not a drop-in for Sparrow2 AP/CP/L1C. Its `cp_PHYS` local ID `0x1cc0` is exactly the ID excluded by WA020's CP2 allowlist (above), so presenting stock G2 identity to stock Neo 2 is statically rejected unless a Pigeon-side identity change is part of the patch.

---

## 6. W1 conclusions and remaining open items

1. `wa020` is the same O4 Sparrow2 PHY/DSP family as `za530_lite` (`STATIC`: identical band/BW tables, DFE register sets, DSP loader/record layout, 86.6% aligned block overlap, identical CP NVRAM/RF NVRAM, N3 SCP/pwr identical), with variant/profile/build deltas in AP pairing/role/GFSK logs, CP/CP2 layout, IPC record 5, and G3 power table.
2. `wa020` CP has a hard target+peer allowlist (`0x009e` target; peers `0x8cc1/0xa8c1/0x8281/0x8481(/0x01c5)`; no `0x1cc0`, no `0x44c4`), enforced by CP `0x70006c18`/`0x70006b74` (G3 1600) and `0x70006c30` (N3 1500). This is the primary static constraint on G2 Pigeon: stock G2 identity `0x1cc0` cannot be accepted by stock WA020 CP.
3. G2 Pigeon `pigeon_za530` is the existing G2 O4 implementation for `0xbc01/0xbe01` but lacks `0x009e` in `cp_PHYS`/RTOS tables; no new Pigeon radio/PHY implementation is indicated by W1, while an ID-only/unchanged-identity patch is statically insufficient.
4. **Open (`HYPOTHESIS`, W2/W3/live):** whether Pigeon RTOS can present an allowed peer ID (`0xa8c1`/`0x8cc1`) and add `0x009e` mapping without new Pigeon DSP/PHY work; whether Neo 2 accepts the populated `blk1..blk3` capability profile of an N3/G3 peer on Pigeon; whether `enh_pair`/`hlc_certify` is enforced for N3/G3 peer identity; whether G2 RC/GFSK path (no nRF 1403) works with Neo 2 separately from SDR pairing; and regulatory `pwr`/region handling on G2. None of these is resolved by W1, and no hardware test was performed.

**Reproduction commands used for W1:** `python3 tools/pigeon/wa020_inventory.py --out /tmp/opencode/wa020-analysis/t2/wa020_inventory_final.json --pretty`; custom Python diffs/string extractors over the verified plaintext trees; keyless CP2 decompression of the CP `__decompress1` stream at offsets listed in §3; `capstone`/`arm-none-eabi-objdump` spot disassembly; `python3 sdr/pwr_tables.py info|diff` on the `pwr.bin` files; Ghidra P5 index CSV comparison for normalized function hashes. All offline; no device/ADB/RF/keys written.
