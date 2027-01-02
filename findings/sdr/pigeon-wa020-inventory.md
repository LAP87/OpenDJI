# Pigeon / Sparrow2 WA020 artifact inventory

**Date:** 2027-01-02  
**Status:** ✅ offline, read-only reproduction (W0) — hashes/sizes/metadata only; no vendor binaries, keys or device access  
**Sources (local safe artifacts, read-only):** G2 `ZV900` `01.15.0000` plaintext tree; G3 `ZV902` `01.00.1600` full tree; N3 `ZV300` `01.00.1300` / `01.00.1500` live trees.  
**Tool:** [`tools/pigeon/wa020_inventory.py`](../../tools/pigeon/wa020_inventory.py)  
**Full machine-readable output:** `/tmp/opencode/wa020-analysis/wa020_inventory.json` (1.4 MB, generated locally; not committed because it enumerates every local decrypted tree; contains hashes/metadata only).

## Reproduction

```sh
cd <OpenDJI worktree>
python3 tools/pigeon/wa020_inventory.py --out /tmp/opencode/wa020-analysis/wa020_inventory.json --pretty
# optional fail-on-missing: --strict
```

Default roots (overridable with `--root LABEL=PATH`): `g2_01.15.0000`, `g3_01.00.1600`, `n3_01.00.1300`, `n3_01.00.1500`; optional decrypted/plaintext roots (`--decrypted-root LABEL=PATH`, `--no-decrypted`): `/home/lenny/.opendji-safe/decrypted-all`, `g3-1600-full/radio-analysis/decrypted`, `zv300/plaintext/01.00.1500/radio/plaintext`, `n3-all-variants-20261225/plaintext`, `zv900/pigeon_variants`, `zv300/gap_run/plaintext/p5`. The script imports only the keyless `pigeon_unpack.parse_container` parser; it never decrypts, never opens USB/ADB and embeds no key.

Schema `pigeon-wa020-inventory-v1`: each root records `dji_json` (`multi_type_default`, `switch_ap_mask`, `firmware_path`, full `support_type`), Pigeon `vendor/modem_firmware/pigeon*` files with `cp_info.txt` text and IM*H container metadata, Sparrow2 `vendor/modem_firmware/sparrow2` root + all variant files with SDRH/IM*H metadata, optional plaintext-tree chunk hashes, and NVRAM/aux equality groups + byte-diff summaries.

## 1. `dji.json` support tables

| Root | Relative path | Size | SHA-256 | `multi_type_default` | `switch_ap_mask` | `support_type` count | `wa020` present |
|---|---|---:|---|---:|---:|---:|---|
| `g2_01.15.0000` | `system/etc/dji.json` | 183969 | `ef9344d69b425727ef95817f23b784e8b5ee7e6000189dabd4cea446c1391c31` | `wm169` | 0 | 14 | False |
| `g3_01.00.1600` | `system/etc/dji.json` | 218114 | `61132b7c2f35a86146bc2a3e0b7158446e7101d74bf6bf24abbfb4d463d7493a` | `wa520` | 0 | 9 | True |
| `n3_01.00.1300` | `system/etc/dji.json` | 215832 | `df9ae313726582b401532d4e1b389ef9726476c6dd056e8e733ac6ae388da3ee` | `wa521` | 0 | 6 | True |
| `n3_01.00.1500` | `system/etc/dji.json` | 215868 | `77339a2f79c07c02a56e7e8204a4b933edcf898eaf98d0041760d36b32c43403` | `wa521` | 0 | 6 | True |

### G2 `01.15.0000` `support_type` entries (14; no `wa020`, no `drone_type=124`, no `sdr_id=158`)

| `drone_name` | `drone_type` | `sdr_id` (dec / hex) | `firmware_fold` | `nvram_fold` |
|---|---:|---|---|---|
| `wm170` | 61 | 4608 / `0x1200` | `pigeon_wm170` | `nvram_wm170` |
| `wm260` | 68 | 7680 / `0x1e00` | `pigeon_wm260` | `nvram_wm260` |
| `wm162` | 73 | 11776 / `0x2e00` | `pigeon_wm162` | `nvram_wm162` |
| `wm169` | 75 | 10240 / `0x2800` | `pigeon_wm169` | `nvram_wm169` |
| `wm169_unit` | 80 | 10280 / `0x2828` | `pigeon_wm169_unit` | `nvram_wm169_unit` |
| `wm150_unit` | 253 | 1 / `0x1` | `pigeon_wm150_unit` | `nvram_wm150_unit` |
| `universal` | 254 | 65278 / `0xfefe` | `pigeon_universal` | `nvram_universal` |
| `wm2605` | 86 | 17920 / `0x4600` | `pigeon_wm2605` | `nvram_wm2605` |
| `wm261` | 84 | 16384 / `0x4000` | `pigeon_wm261` | `nvram_wm261` |
| `wa233` | 90 | 32769 / `0x8001` | `pigeon_wa233` | `nvram_wa233` |
| `wa140` | 93 | 34305 / `0x8601` | `pigeon_wa140` | `nvram_wa140` |
| `wa520` | 94 | 34817 / `0x8801` | `pigeon_wa520` | `nvram_wa520` |
| `za530_pro` | 114 | 48129 / `0xbc01` | `pigeon_za530` | `nvram_za530` |
| `za530_lite` | 113 | 48641 / `0xbe01` | `pigeon_za530` | `nvram_za530_lite` |

G2 `firmware_path`: `multi_default: /vendor/modem_firmware/pigeon/`, `multi_firware: /vendor/modem_firmware/`, `nvram_default: /cali/sdr/nvram/`, `nvram_firmware: /cali/sdr/`. The 15 Pigeon directories on disk include `pigeon` + 14 `pigeon_*`, matching the 14 `support_type` names (with `za530_pro`/`za530_lite` both pointing at `pigeon_za530`; `za530_lite` also has `firmware_nvram: pigeon_za530_lite`).

### G3 `01.00.1600` `support_type` entries (9)

| `drone_name` | `drone_type` | `sdr_id` (dec / hex) | `firmware_fold` | `nvram_fold` | Notes |
|---|---:|---|---|---|---|
| `wa520` | 94 | 34817 / `0x8801` | `wa520` | `nvram_wa520` |  |
| `wa233` | 90 | 32769 / `0x8001` | `wa233` | `nvram_wa233` |  |
| `wa140` | 93 | 34305 / `0x8601` | `wa140` | `nvram_wa140` |  |
| `wm1695` | 80 | 10280 / `0x2828` | `wm1695` | `nvram_wm1695` |  |
| `wa521` | 104 | 42497 / `0xa601` | `wa521` | `nvram_wa521` |  |
| `za530_lite` | 113 | 48641 / `0xbe01` | `za530_lite` | `nvram_za530_lite` |  |
| `za530_pro` | 114 | 48129 / `0xbc01` | `za530_pro` | `nvram_za530_pro` |  |
| `wa020` | 124 | 158 / `0x9e` | `wa020` | `nvram_wa020` | **Neo 2 / WA020 target entry** |
| `wa530` | 127 | 159 / `0x9f` | `wa530` | `nvram_wa530` | `universal: false` |

N3 `01.00.1300` and `01.00.1500` both have six `support_type` entries (`wa521`, `wa520`, `za530_lite`, `za530_pro`, `wa020`, `wa530`) with the same `wa020` entry `{drone_type: 124, sdr_id: 158, drone_name: "wa020", firmware_fold: "wa020", nvram_fold: "nvram_wa020"}`. Their `dji.json` SHA-256 differs only by build metadata: N3 1300 `df9ae313726582b401532d4e1b389ef9726476c6dd056e8e733ac6ae388da3ee`, N3 1500 `77339a2f79c07c02a56e7e8204a4b933edcf898eaf98d0041760d36b32c43403`.

## 2. Pigeon (`G2 01.15.0000`) inventory

Root directory `/vendor/modem_firmware/pigeon/`:

| File | Size | SHA-256 | Container metadata |
|---|---:|---|---|
| `amt.bin` | 131120 | `ea36ce5d40d1de6a824e221bdb81cbf620ce666e60109da60de503b4c5300019` | SDRH section `0x9` @ `0xb53a000` payload=131072 (data blob, not IM*H) |
| `bootarea.img` | 188416 | `fd40bf1184e5a8e916307600bbfd15e9aa399662ea5230919cf05d6398ae8acf` | IM*H v2 TBLD auth=PRAK enc=TBIE; base=`0x400` `BLLK` 154076 @ `0xfab80000`, `BLFA` 128 @ `0xfabae000`; `plain_cksum=0x49ac235d` |
| `info.img` | 544 | `e2d0828af9a6cfc8d7d9306497be825a4444e4700dc8ed14d23ade8f31383fb7` | IM*H v2 TKRN auth=PRAK enc=TBIE; `SHRI` 56 @ `0xfffc2000`; `plain_cksum=0x001674b4` |
| `normal.img` | 25369888 | `dd8ca0449f0a87cffb3216cfaaba4b6c206a9bf21bdbb3690e5c64deb2dcd2d9` | IM*H v2 TKRN auth=PRAK enc=TBIE; `TZOS` 334688 @ `0x1f600000`, `KERN` 5795168 @ `0x5000000`, `LRFS` 19207101 @ `0x6000000`, `LDTB` 32340 @ `0x4000000`; `plain_cksum=0x04400f22` |
| `rf_nvram.bin` | 114736 | `882bead19403aaac6481f6e8ee17f835d2f2efd72b3e617348dd16724baab8c5` | SDRH data blob (not IM*H); no `cp_nvram.bin`/`rta7_nvram_r2.bin` in this base dir |

### Pigeon variant directories (`pigeon_*`)

All 13 variant `cp.img` files (of 14 `pigeon_*` directories) are IM*H v2 `TKRN`/`PRAK`/`TBIE` with the same 8-chunk map (`RTOS` @ `0x10020000`, `M0IM` @ `0x0fffc000`, `X164` @ `0x12804000`, `X450` @ `0x12a04000`, `X451` @ `0x12c04000`, `SHRI` @ `0xfffc2000`, `PHYS` @ `0x0bbd6000`, `RFNV` @ `0x0bb66000`). `pigeon_za530_lite/` has **no `cp.img`**.

| Variant dir | `cp.img` size | `cp.img` SHA-256 | `plain_cksum` | `cp_info.txt` SHA-256 | `rta7_nvram_r2.bin` SHA-256 | RTOS / X164 / X450 / X451 sizes |
|---|---:|---|---|---|---|---|
| `pigeon_universal` | 6000224 | `e0b6051388fbdb13983bc1a00b7b56198112d857390bf9428a86e0878ce9098b` | `0x4840d0de` | `8061457357fb8ada79615debee4398b2af95c9441ce358f8eec5858c3987f668` | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` | 3636980 / 981152 / 824320 / 477152 |
| `pigeon_wa140` | 6226464 | `5fb5bf53f3c6833c792e6f9b2bfa23caab1242cdbc00cce0107be798336f8a75` | `0x3a8e1416` | `c1a16c592862aefa934bbcb119172077968eeb963b71d8ae6fe88fe2aec96149` | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` | 3725860 / 1009024 / 928672 / 482272 |
| `pigeon_wa233` | 6218624 | `51826f29cf572218feaf5d0570bb344d5eb3192710f3676d4fd22e23ef7b7d11` | `0x8706221b` | `cea68feee5fc24fb6ac7ef8f821b7db64d046a0ed279ffa1041b8cb248441982` | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` | 3721124 / 1005920 / 928672 / 482272 |
| `pigeon_wa520` | 6316736 | `46ce46afde167c3c37fad08d29c3a06f7413004c89edc14805424c17b472b7b0` | `0x556847dc` | `bc62c8169c232615b6e564c4cd232170a7a158d081a850aafac96bd4a4b96981` | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` | 3817968 / 1007168 / 928704 / 482272 |
| `pigeon_wm150_unit` | 6087264 | `d6a8016591db59585a0b82e7ea23ca29009c7e7a1053b03d360cd57d7c0990cd` | `0xe349078f` | `a980a0c75a7ddc745004c3a5212a3682f2ae4f3d48c384730346debc08d10a6c` | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` | 3712468 / 986560 / 828096 / 479520 |
| `pigeon_wm162` | 5966400 | `abe594c2b09e234aef71816981304c152a46d5d9ff62fa61009c5863a81bbf31` | `0x64949730` | `f8408eda387a0abacf91d42794f404865f3e7d2e7e792f9eff84938bbc5b62ca` | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` | 3609860 / 971744 / 827136 / 477024 |
| `pigeon_wm169` | 6015040 | `510368dc636c13978cb1ec1abe783b3b7f77a13c9eb91efbb2d9fd0ce52d9a3a` | `0x8c8a192a` | `1ee35a66f8805ec286e14257d703ec4e95785a0129c03116473976be7cdfe83c` | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` | 3633668 / 995808 / 827584 / 477344 |
| `pigeon_wm169_unit` | 6105184 | `ddd96ef7305c23049a54b2c5b18de554ca425904118187511e07c64c274e03c9` | `0x8c8c5f0b` | `9e09e9481e476d141d61b187536d40e877072c1a9ee53a2e847c966d1aef222d` | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` | 3634792 / 996768 / 915456 / 477536 |
| `pigeon_wm170` | 6015104 | `d95d54f46fc31fe41193f73187b11c45f1812719f394006356e01533550d3788` | `0xa21d0dcb` | `2c1bad3ff811a4a5f1fe1eb1ff0ba995e52d873606179ad1ccff7a7fd9ec4425` | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` | 3633740 / 995808 / 827584 / 477344 |
| `pigeon_wm260` | 5966400 | `bbd22f40ea78c5a88fc6d9a3bd323fced4928612ab121aa5e55cb828ff72cd3b` | `0x81d0f30d` | `44ee80349df455bf597e66178874e7d6e3268dfe33b467b3bcfd5a7fc357f0d3` | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` | 3609860 / 971744 / 827136 / 477024 |
| `pigeon_wm2605` | 5966400 | `7f3ddd53193a859eb010e23eed98a3ffed64a908a416b766a08cfb7677509646` | `0x7ed5ef10` | `85ab9e19e4c92a5d3c6218e722b16c555ac34b79e1158bee293585b7ae2567c3` | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` | 3609860 / 971744 / 827136 / 477024 |
| `pigeon_wm261` | 5966400 | `2a191b52e9f863e5ce93adf69e39f07b564508bc89bbff86ef3a0202d91ffdf6` | `0x7bf8eb19` | `3b5d9579ecb0bf8aba8ca4639a52da1d5fc3c1c9d82613559aaf79dcba43124f` | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` | 3609860 / 971744 / 827136 / 477024 |
| `pigeon_za530` | 6318496 | `d5aea357e352af87da298e0863c7c4fdcde3c54eec59e448ec42a4fc927de77b` | `0xb3a5d529` | `31145d8ed14c217687e36e4d98ebdeeb2218c26bfb27fce6808504f29f6e0a65` | `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c` | 3819304 / 1007584 / 928704 / 482272 |
| `pigeon_za530_lite` | — | — (no `cp.img`) | — | `e90fa94685164d2eca91d4b425560965e756d886e35673971fdc168d0816035e` | `0933de823222f771ee12fd2a6219f09962381ea7066fb9eaf145f9ef708162ec` | — |

`cp_info.txt` contents (full text):

```text
pigeon_universal: bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_wm169/pigeon_release_candidate_zv900_glass_for_wm169_20220725224915
pigeon_wa140: bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_wa140/pigeon_release_candidate_zv900_glass_for_wa140_20231130165608
pigeon_wa233: bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_wa233/pigeon_release_candidate_zv900_glass_for_wa233_20231130214326
pigeon_wa520: bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_wa520/pigeon_release_candidate_zv900_glass_for_wa520_20240506145354
pigeon_wm150_unit: bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_wm150/pigeon_release_candidate_zv900_glass_for_wm150_20221123214450
pigeon_wm162: bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_wm162/pigeon_release_candidate_zv900_glass_for_wm162_20230410192424
pigeon_wm169: bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_wm169/pigeon_release_candidate_zv900_glass_for_wm169_20230306114407
pigeon_wm169_unit: bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_wm169_unit/pigeon_release_candidate_zv900_glass_for_wm169_unit_20240819122729
pigeon_wm170: bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_wm170/pigeon_release_candidate_zv900_glass_for_wm170_20230515170243
pigeon_wm260: bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_wm260/pigeon_release_candidate_zv900_glass_for_wm260_20230410185835
pigeon_wm2605: bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_wm2605/pigeon_release_candidate_zv900_glass_for_wm2605_20230410190711
pigeon_wm261: bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_wm261/pigeon_release_candidate_zv900_glass_for_wm261_20230410191547
pigeon_za530: bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_za530/pigeon_release_candidate_zv900_glass_for_za530_20250212195521
pigeon_za530_lite: bin infor:ftp://10.97.68.53/pigeon/release_candidate/zv900/glass_for_wa520/pigeon_release_candidate_zv900_glass_for_wa520_20230106222107
```

NVRAM/auxiliary facts (`rta7_nvram_r2.bin`, 2,096 B): 13 variant dirs + `pigeon_universal` share SHA-256 `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c`; `pigeon_za530_lite` is unique at `0933de823222f771ee12fd2a6219f09962381ea7066fb9eaf145f9ef708162ec`. Byte diff `pigeon_za530` vs `pigeon_za530_lite`: `0x16f` `00→01`, `0x81e` `42→d3`, `0x81f` `5b→bf` (3 bytes); `pigeon_za530` == `pigeon_wa520` byte-for-byte. The base `pigeon/rf_nvram.bin` is 114,736 B (`882bead1…baab8c5`) — a different file from Sparrow2's 10,336 B `rf_nvram.bin`; the G2 per-variant NVRAM selector is `rta7_nvram_r2.bin`.

## 3. Sparrow2 (`G3 1600`, `N3 1300`, `N3 1500`) inventory

Root `/vendor/modem_firmware/sparrow2/` files (including root/default image set):

| Root | File | Size | SHA-256 | Container / notes |
|---|---|---:|---|---|
| `g3_01.00.1600` | `amt.bin` | 428128 | `4eb9af2c8bfed30e7ebccfe398649d488bf88a4a134220db052fc8b254db4639` | SDRH section `0x21` @ `0x73005000` payload=428032 |
| `g3_01.00.1600` | `ap.img` | 317344 | `58b074006d34cfe9f5a0d86f7972df9c4f6783adee333b2c9172d6f61011cea6` | `BLLK` 316716 @ `0x400`; `plain_cksum=0xbc2e9631` |
| `g3_01.00.1600` | `bootarea.img` | 131072 | `8c5e2f92422048608d252144e904bd78b983310b84f25603c0ad90fcc5c5a52f` | `BLLK` 87088 @ `0x61100000`, `BLFA` 128 @ `0x57000`; `plain_cksum=0xddaf6766` |
| `g3_01.00.1600` | `cp.img` | 509312 | `2b223dfd407beda9a4139cb07e8621373d51950c5ecea242f018911cb97e9e0b` | `BLLK` 451728 @ `0x70000000`, `CP2` 56900 @ `0x733ca000`; `plain_cksum=0xfec70f3c` |
| `g3_01.00.1600` | `cp_nvram.bin` | 1120 | `04993c92ed3cc537bfa85856b765b85285c3da59858757a1e6aa94428039fdc9` | SDRH section `0x1d` @ `0x61000800` payload=1024 |
| `g3_01.00.1600` | `dsp.img` | 255648 | `aa2d3781522eb835da6811bd644336a9396488f45b0b89761bb9f586c0301a56` | `BLLK` 255040 @ `0x73200000`; `plain_cksum=0x5d266451` |
| `g3_01.00.1600` | `ipc.bin` | 608 | `48062f16d7ca416c9c3b3364d9da5955ee8f2d73bf8b133e7de474281f4b57e5` | SDRH section `0x1e` @ `0x61000000` payload=512 |
| `g3_01.00.1600` | `l1c.img` | 644736 | `05563b6cd1182ba8de79f97278272a103858119b9c2238e80c63940b12bc8cc6` | `BLLK` 313984 @ `0x71000000`, `L1C2` 330104 @ `0x73018000`; `plain_cksum=0x4e891ef0` |
| `g3_01.00.1600` | `pwr.bin` | 123248 | `e23b9980a5d4d701f27af627fd0d0f70ada996b2a3be92fef27b938fbe357a7b` | SDRH section `0x22` @ `0x73000000` payload=122880 |
| `g3_01.00.1600` | `rf_nvram.bin` | 10336 | `c9e59a112d25eec6e965bc53bc5dfc3c37bbfd9f846ffaf36311679a8e0788d7` | SDRH section `0x20` @ `0x73002800` payload=10240 |
| `g3_01.00.1600` | `scp.img` | 46816 | `0d657898803c000be759d0dd84d4c01bb9e3d3cfa3500a09168e4df65e20ee29` | `BLM0` 46188 @ `0x62000000`; `plain_cksum=0x590559b3` |
| `g3_01.00.1600` | `share_info.bin` | 80 | `15b4f6d6b296a86d11fd906db0e6147a093d20349a5708b46affc785b020400f` | SDRH section `0x6` @ `0x0` payload=32 |
| `n3_01.00.1300` | `amt.bin` | 428128 | `4eb9af2c8bfed30e7ebccfe398649d488bf88a4a134220db052fc8b254db4639` | SDRH section `0x21` @ `0x73005000` payload=428032 |
| `n3_01.00.1300` | `ap.img` | 298688 | `dc9e1c6c3686ef2d7b6e265b850bf9ab595fd3eeffb29b45139d796f42e6fc14` | `BLLK` 298064 @ `0x400`; `plain_cksum=0xeb5baf6e` |
| `n3_01.00.1300` | `bootarea.img` | 131072 | `8dcc1fafa28b359350559bc32c9294991e9a499f144162127721203ba3bc99a2` | `BLLK` 87088 @ `0x61100000`, `BLFA` 128 @ `0x57000`; `plain_cksum=0xf3834f77` |
| `n3_01.00.1300` | `cp.img` | 411200 | `125deccaf5c4c4cc35a105ed3135b7a919d14c8220c5ae74f019a5ea36cd443a` | `BLLK` 410588 @ `0x70000000`; `plain_cksum=0x2f925b74` |
| `n3_01.00.1300` | `cp_nvram.bin` | 1120 | `04993c92ed3cc537bfa85856b765b85285c3da59858757a1e6aa94428039fdc9` | SDRH section `0x1d` @ `0x61000800` payload=1024 |
| `n3_01.00.1300` | `dsp.img` | 358784 | `c7927017d4230192b09fcb0aa237274df40d230a54208f3c2b3dc7de3c76b9e6` | `BLLK` 358176 @ `0x73200000`; `plain_cksum=0x91a51066` |
| `n3_01.00.1300` | `ipc.bin` | 864 | `525f185084fd6e53bc115e650c1bf48f29c50a31ca07fd2009dcffa08af3fba9` | SDRH section `0x1e` @ `0x61000000` payload=768 |
| `n3_01.00.1300` | `l1c.img` | 547616 | `e5f451736ffc4cdf3a9c5eecdba62b64accc14f3443ab69c26b49bd2db75fb9d` | `BLLK` 323372 @ `0x71000000`, `L1C2` 223560 @ `0x73190000`; `plain_cksum=0xe690f0fe` |
| `n3_01.00.1300` | `pwr.bin` | 123248 | `a657584eed2c7ad693d21bf6ceda716e158a7fcd649a90a3827f0b4a44b8a6e4` | SDRH section `0x22` @ `0x73000000` payload=122880 |
| `n3_01.00.1300` | `rf_nvram.bin` | 10336 | `c9e59a112d25eec6e965bc53bc5dfc3c37bbfd9f846ffaf36311679a8e0788d7` | SDRH section `0x20` @ `0x73002800` payload=10240 |
| `n3_01.00.1300` | `scp.img` | 46816 | `63d9f159dc7afbe71edb73fe8e9ac46bdd69fd3cf4429279210bbfba37de0069` | `BLM0` 46188 @ `0x62000000`; `plain_cksum=0x590559b3` |
| `n3_01.00.1300` | `share_info.bin` | 80 | `15b4f6d6b296a86d11fd906db0e6147a093d20349a5708b46affc785b020400f` | SDRH section `0x6` @ `0x0` payload=32 |
| `n3_01.00.1500` | `amt.bin` | 428128 | `4eb9af2c8bfed30e7ebccfe398649d488bf88a4a134220db052fc8b254db4639` | SDRH section `0x21` @ `0x73005000` payload=428032 |
| `n3_01.00.1500` | `ap.img` | 315328 | `debf9d09e027fed109bc0c465e06588a667ccf2dc0c36e6bf6c7957eb75b92ba` | `BLLK` 314716 @ `0x400`; `plain_cksum=0xad44a5ab` |
| `n3_01.00.1500` | `bootarea.img` | 131072 | `86859ca71110cdf9457d02cd87810a0a3cd2f9a33fc232aad2ad25674e97db22` | `BLLK` 87088 @ `0x61100000`, `BLFA` 128 @ `0x57000`; `plain_cksum=0xd97fdea1` |
| `n3_01.00.1500` | `cp.img` | 472928 | `de05529250e8ea01194c3c7a42f1c902c6196912bba99c31a20baa8ffe0d106a` | `BLLK` 448480 @ `0x70000000`, `CP2` 23804 @ `0x73078000`; `plain_cksum=0x0ca0cace` |
| `n3_01.00.1500` | `cp_nvram.bin` | 1120 | `04993c92ed3cc537bfa85856b765b85285c3da59858757a1e6aa94428039fdc9` | SDRH section `0x1d` @ `0x61000800` payload=1024 |
| `n3_01.00.1500` | `dsp.img` | 255456 | `5139e80fed6111fe02fb25cc1c677ba3288653c9a0dd955655f822472140c5c4` | `BLLK` 254848 @ `0x73200000`; `plain_cksum=0x80622053` |
| `n3_01.00.1500` | `ipc.bin` | 608 | `0db397dbf8c80a1ab535c352688f5e5f8aa3bec5934567250f9f93e56d70b76b` | SDRH section `0x1e` @ `0x61000000` payload=512 |
| `n3_01.00.1500` | `l1c.img` | 641856 | `e1eb8664b5625752cb3260e451c604c206a0990a9895b29236244f4e406e1a0a` | `BLLK` 310512 @ `0x71000000`, `L1C2` 330688 @ `0x73018000`; `plain_cksum=0xe0530aa8` |
| `n3_01.00.1500` | `pwr.bin` | 123248 | `2be41d2eca2013fc099d65d667a6188d3fa7ec88d751452a3d51bf23357f1fb3` | SDRH section `0x22` @ `0x73000000` payload=122880 |
| `n3_01.00.1500` | `rf_nvram.bin` | 10336 | `c9e59a112d25eec6e965bc53bc5dfc3c37bbfd9f846ffaf36311679a8e0788d7` | SDRH section `0x20` @ `0x73002800` payload=10240 |
| `n3_01.00.1500` | `scp.img` | 46816 | `7f7e47269a4f63355475ebfd208c7f6aba10a9daab7af1a20d3e833852105fe4` | `BLM0` 46188 @ `0x62000000`; `plain_cksum=0x590559b3` |
| `n3_01.00.1500` | `share_info.bin` | 80 | `15b4f6d6b296a86d11fd906db0e6147a093d20349a5708b46affc785b020400f` | SDRH section `0x6` @ `0x0` payload=32 |

Selected variant directories (requested `wa020`, `za530_lite`, `za530_pro`, `wa520`; every other variant is in the JSON). Core IM*H containers:

| Root / variant | File | Size | SHA-256 | Chunks (id:size@load) and `plain_cksum` |
|---|---|---:|---|---|
| `g3_01.00.1600` / `wa020` | `ap.img` | 315232 | `b7fae0fbbfcb9992928fa4b96cadb7dfd7271aff05507c8bf8d93482a0cbf362` | `BLLK`:314600@`0x400`; `0xeb6033aa` |
| `g3_01.00.1600` / `wa020` | `cp.img` | 472704 | `795afaacccacf762f859ab7b108eaefefe55bd433babc9c32b03783fbeb6bd23` | `BLLK`:448368@`0x70000000`, `CP2`:23660@`0x73078000`; `0x76a90dc4` |
| `g3_01.00.1600` / `wa020` | `dsp.img` | 254976 | `1e70c2f348b36befee56fb3b57107ba8eb01abbed42a621123b9446066617ee4` | `BLLK`:254368@`0x73200000`; `0x819a6253` |
| `g3_01.00.1600` / `wa020` | `l1c.img` | 625632 | `01f6fc88c810c767edd940296c605b204533b611a326f324c66c4cb062bb63e2` | `BLLK`:308600@`0x71000000`, `L1C2`:316364@`0x73018000`; `0xf0922c05` |
| `g3_01.00.1600` / `wa020` | `scp.img` | 58176 | `8fe792cc15398199d45a361678fed1b1c76a339fc79a934e55470cef71aff157` | `BLM0`:57552@`0x62000000`; `0x2a63fc02` |
| `g3_01.00.1600` / `za530_lite` | `ap.img` | 317344 | `499e998e3620daefbdb1c959192eb1c5103f4ca58f117e70f4284d8ef96ba1d6` | `BLLK`:316716@`0x400`; `0xc529992d` |
| `g3_01.00.1600` / `za530_lite` | `cp.img` | 509312 | `a51b5095dea68ff9bb134d8a94a90c4e4a351e928c9dec9681082dfc05834f83` | `BLLK`:451740@`0x70000000`, `CP2`:56924@`0x733ca000`; `0x0eaee08c` |
| `g3_01.00.1600` / `za530_lite` | `dsp.img` | 255648 | `196be2753f95eee9b1437ea5c395ea52cca35ac1f043b5cfc22ade3d0dba764c` | `BLLK`:255040@`0x73200000`; `0x5d26644f` |
| `g3_01.00.1600` / `za530_lite` | `l1c.img` | 644736 | `a8a8a2e369b0cc9bad8fd8eb86a4492d68e33c154f703a746f5c7b4900a9f324` | `BLLK`:313984@`0x71000000`, `L1C2`:330104@`0x73018000`; `0x47831be8` |
| `g3_01.00.1600` / `za530_lite` | `scp.img` | 46816 | `3c6ed317fc318ee9ae913756278d8d706b83210388ccb2330cd4612d4f3b018e` | `BLM0`:46188@`0x62000000`; `0x590559b3` |
| `g3_01.00.1600` / `za530_pro` | `ap.img` | 317344 | `58b074006d34cfe9f5a0d86f7972df9c4f6783adee333b2c9172d6f61011cea6` | `BLLK`:316716@`0x400`; `0xbc2e9631` |
| `g3_01.00.1600` / `za530_pro` | `cp.img` | 509312 | `2b223dfd407beda9a4139cb07e8621373d51950c5ecea242f018911cb97e9e0b` | `BLLK`:451728@`0x70000000`, `CP2`:56900@`0x733ca000`; `0xfec70f3c` |
| `g3_01.00.1600` / `za530_pro` | `dsp.img` | 255648 | `aa2d3781522eb835da6811bd644336a9396488f45b0b89761bb9f586c0301a56` | `BLLK`:255040@`0x73200000`; `0x5d266451` |
| `g3_01.00.1600` / `za530_pro` | `l1c.img` | 644736 | `05563b6cd1182ba8de79f97278272a103858119b9c2238e80c63940b12bc8cc6` | `BLLK`:313984@`0x71000000`, `L1C2`:330104@`0x73018000`; `0x4e891ef0` |
| `g3_01.00.1600` / `za530_pro` | `scp.img` | 46816 | `0d657898803c000be759d0dd84d4c01bb9e3d3cfa3500a09168e4df65e20ee29` | `BLM0`:46188@`0x62000000`; `0x590559b3` |
| `g3_01.00.1600` / `wa520` | `ap.img` | 265792 | `385aea2e021629d46bdeb166c3f46ec3063b3503676e9e2a7f9085db78a0dbad` | `BLLK`:265164@`0x400`; `0x97e878ca` |
| `g3_01.00.1600` / `wa520` | `cp.img` | 442336 | `25af2c8a828a48b20520ce50d3db74166dc9c0f6cd2ac51752da87bf67a13235` | `BLLK`:441720@`0x70000000`; `0x0a0859af` |
| `g3_01.00.1600` / `wa520` | `dsp.img` | 358432 | `04c6b8207edf7efadc4c643564b8eb12ddaae5b830a6f72ff35d4c2bea4f2a64` | `BLLK`:357824@`0x73200000`; `0x450dfccb` |
| `g3_01.00.1600` / `wa520` | `l1c.img` | 542304 | `79e2ef25fda7809f2e344b377c8d99468bcfb0292e631d65b1f548f84e162aee` | `BLLK`:319208@`0x71000000`, `L1C2`:222416@`0x73190000`; `0x88dc0350` |
| `g3_01.00.1600` / `wa520` | `scp.img` | 58176 | `5b749135536362111ec208b56ea51ffb7f83737bc2cfe34570fa120aed063670` | `BLM0`:57552@`0x62000000`; `0x2a63fc02` |
| `n3_01.00.1300` / `wa020` | `ap.img` | 315264 | `5badc96dde60df3fb474b5ff9672153c322a466b897ac10dcce818eda159af71` | `BLLK`:314636@`0x400`; `0x386b376f` |
| `n3_01.00.1300` / `wa020` | `cp.img` | 472704 | `37e55eb2c0883816eb736f695a2336a1ce310828c79f335ee999c9082bae6a99` | `BLLK`:448368@`0x70000000`, `CP2`:23660@`0x73078000`; `0x6e48f02f` |
| `n3_01.00.1300` / `wa020` | `dsp.img` | 254976 | `1b68ecdcaf6842a9167029db9988c330c0be0f6def1c2f0762c5f90b91b4fdaa` | `BLLK`:254368@`0x73200000`; `0x819a627b` |
| `n3_01.00.1300` / `wa020` | `l1c.img` | 628032 | `e35a9b3820b9862ac7e85e0f9a782494757110d6a7e16cbea58c49f7e72a1a5a` | `BLLK`:309120@`0x71000000`, `L1C2`:318248@`0x73018000`; `0x041c6941` |
| `n3_01.00.1300` / `wa020` | `scp.img` | 46816 | `d62a800f97f0f4a50362475c69dd6147e26a22dcd9b7551eb465e05eb44fbb0e` | `BLM0`:46188@`0x62000000`; `0x590559b3` |
| `n3_01.00.1300` / `za530_lite` | `ap.img` | 317344 | `07bc1df5e1db837c1e7f12ac73a4d3270712a3927be58e1cea39e71ea8e00287` | `BLLK`:316716@`0x400`; `0x97e58c22` |
| `n3_01.00.1300` / `za530_lite` | `cp.img` | 509312 | `09ff28e01ca9c96427ab3f9e8b9ba4c4eb6c74689ce146bb8a69911645195685` | `BLLK`:451740@`0x70000000`, `CP2`:56924@`0x733ca000`; `0x0cace086` |
| `n3_01.00.1300` / `za530_lite` | `dsp.img` | 255648 | `ba7bb392a3e24f4fc1b3a60f2419d07e86df024ac8fca9a29075d50847ce780e` | `BLLK`:255040@`0x73200000`; `0x5d26644e` |
| `n3_01.00.1300` / `za530_lite` | `l1c.img` | 647072 | `a5e5e343843be22cf24da04813be9031a5808770d421c0212a237f0b5b66b06d` | `BLLK`:314476@`0x71000000`, `L1C2`:331920@`0x73018000`; `0x9f52c600` |
| `n3_01.00.1300` / `za530_lite` | `scp.img` | 46816 | `2b671280fde56bfa669fcec0be1d121b825222233530955a6723fa5449ec6e59` | `BLM0`:46188@`0x62000000`; `0x590559b3` |
| `n3_01.00.1300` / `za530_pro` | `ap.img` | 317344 | `7a4a45e51f897c8d9a68a75fb637353cc7b39997655035a43b2cb8fb9737a328` | `BLLK`:316716@`0x400`; `0x8fec842c` |
| `n3_01.00.1300` / `za530_pro` | `cp.img` | 509312 | `6c5c76f39da9d9f1d949ef282b20532a6cb851582668edb7894fa2a655ce6616` | `BLLK`:451728@`0x70000000`, `CP2`:56900@`0x733ca000`; `0xf8c70f40` |
| `n3_01.00.1300` / `za530_pro` | `dsp.img` | 255648 | `b6edd7d16cadf624a49eb740025733325d43af5bdba3c7999db601f900330e64` | `BLLK`:255040@`0x73200000`; `0x5d266450` |
| `n3_01.00.1300` / `za530_pro` | `l1c.img` | 647072 | `2f54af8660b6d1cd68899bc6c6e963b061103d99c19908fb4985fd52812a6405` | `BLLK`:314476@`0x71000000`, `L1C2`:331920@`0x73018000`; `0x9956c9fe` |
| `n3_01.00.1300` / `za530_pro` | `scp.img` | 46816 | `4033146be182a820415d64d49f328cfa6fe2469fd46506b3501cf7ace7304389` | `BLM0`:46188@`0x62000000`; `0x590559b3` |
| `n3_01.00.1300` / `wa520` | `ap.img` | 310816 | `3b969f0dfb2a25837e832c65d8bf965c6c517c7b8ff74c12be706395030fcb98` | `BLLK`:310204@`0x400`; `0xffc96990` |
| `n3_01.00.1300` / `wa520` | `cp.img` | 427936 | `ec7adb616f8c11e01309eadf2a39467d08652ec7b7db043160e1575ac6f4cc91` | `BLLK`:421836@`0x70000000`, `CP2`:5436@`0x73078000`; `0xc3260f52` |
| `n3_01.00.1300` / `wa520` | `dsp.img` | 359616 | `36a81784afa93d9b9c39640bcc8c8620e0e95181048f86424fd651009c970a48` | `BLLK`:359008@`0x73200000`; `0xa0bb90a7` |
| `n3_01.00.1300` / `wa520` | `l1c.img` | 592064 | `62ec77f28522e9553d2c66518ca639bb20bd1f48d41801b651190f047ff7a22a` | `BLLK`:322000@`0x71000000`, `L1C2`:269408@`0x73190000`; `0xf73e9936` |
| `n3_01.00.1300` / `wa520` | `scp.img` | 58176 | `1942718cbe07a35e129788e3839ea6d68b3e166be77cf47aa42ae393f9030a3d` | `BLM0`:57552@`0x62000000`; `0x2a63fc02` |
| `n3_01.00.1500` / `wa020` | `ap.img` | 315328 | `debf9d09e027fed109bc0c465e06588a667ccf2dc0c36e6bf6c7957eb75b92ba` | `BLLK`:314716@`0x400`; `0xad44a5ab` |
| `n3_01.00.1500` / `wa020` | `cp.img` | 472928 | `de05529250e8ea01194c3c7a42f1c902c6196912bba99c31a20baa8ffe0d106a` | `BLLK`:448480@`0x70000000`, `CP2`:23804@`0x73078000`; `0x0ca0cace` |
| `n3_01.00.1500` / `wa020` | `dsp.img` | 255456 | `5139e80fed6111fe02fb25cc1c677ba3288653c9a0dd955655f822472140c5c4` | `BLLK`:254848@`0x73200000`; `0x80622053` |
| `n3_01.00.1500` / `wa020` | `l1c.img` | 641856 | `e1eb8664b5625752cb3260e451c604c206a0990a9895b29236244f4e406e1a0a` | `BLLK`:310512@`0x71000000`, `L1C2`:330688@`0x73018000`; `0xe0530aa8` |
| `n3_01.00.1500` / `wa020` | `scp.img` | 46816 | `7f7e47269a4f63355475ebfd208c7f6aba10a9daab7af1a20d3e833852105fe4` | `BLM0`:46188@`0x62000000`; `0x590559b3` |
| `n3_01.00.1500` / `za530_lite` | `ap.img` | 317344 | `ca9c04ee047a776deb01ea4ae980dceca71912420f446cac01a525a14b0eb7ef` | `BLLK`:316716@`0x400`; `0x99e8982e` |
| `n3_01.00.1500` / `za530_lite` | `cp.img` | 509376 | `6b86ced4f83675e5981d2d93750f0f0089f645c8fd0309dad00a1969e8cdadfd` | `BLLK`:451760@`0x70000000`, `CP2`:56936@`0x733ca000`; `0xf3fb5572` |
| `n3_01.00.1500` / `za530_lite` | `dsp.img` | 255648 | `0321341ab5a5b5a4b866a934e110e240c07cc67910be0824cfac1c0ea95d11b9` | `BLLK`:255040@`0x73200000`; `0x5d266456` |
| `n3_01.00.1500` / `za530_lite` | `l1c.img` | 647072 | `5572bb8def814eba0a70937979b3ea2205eb70dc0b2b36785c5e451e9d9d82c2` | `BLLK`:314476@`0x71000000`, `L1C2`:331920@`0x73018000`; `0x9e5becfe` |
| `n3_01.00.1500` / `za530_lite` | `scp.img` | 46816 | `5b6a47cd204a4e8d2a6d2a912d54878c1c0682484eab4226f823275963e268e8` | `BLM0`:46188@`0x62000000`; `0x590559b3` |
| `n3_01.00.1500` / `za530_pro` | `ap.img` | 317344 | `000d4cc9e52141ccdb75c16a1221e2797a35cc799d77aaa1dacc1625623f5f7f` | `BLLK`:316716@`0x400`; `0x99ed9734` |
| `n3_01.00.1500` / `za530_pro` | `cp.img` | 509440 | `b26a3db19be885e7c69160c4329f18dc8468b457cc5087635ae6b102887921b5` | `BLLK`:451744@`0x70000000`, `CP2`:57036@`0x733ca000`; `0x88178974` |
| `n3_01.00.1500` / `za530_pro` | `dsp.img` | 255648 | `ea0c71fe41b59754686227e5a93192437d90008600ab24ae87d7482271cc1d69` | `BLLK`:255040@`0x73200000`; `0x5d266458` |
| `n3_01.00.1500` / `za530_pro` | `l1c.img` | 647072 | `717644fa79b067de3056b90483091379a66c23ed46f33b71d0a6719f7c249a89` | `BLLK`:314476@`0x71000000`, `L1C2`:331920@`0x73018000`; `0x9a5ef001` |
| `n3_01.00.1500` / `za530_pro` | `scp.img` | 46816 | `616027ba7679a32c7a52732d184631a5b466507a9930910e822210872952226c` | `BLM0`:46188@`0x62000000`; `0x590559b3` |
| `n3_01.00.1500` / `wa520` | `ap.img` | 310816 | `87fea41f6f60cc03fa845cd8419ef6a937c6183c5ed0c4a11822920755076dda` | `BLLK`:310204@`0x400`; `0xffc96990` |
| `n3_01.00.1500` / `wa520` | `cp.img` | 427936 | `ae88496d465bb5d0c736460f023f0ea66919604990766446624aa8538c4183fd` | `BLLK`:421836@`0x70000000`, `CP2`:5436@`0x73078000`; `0xc3260f52` |
| `n3_01.00.1500` / `wa520` | `dsp.img` | 359616 | `0ea0b2c1c46868d92467b2982ba62e4b55e6225f940c2897ddd43d39efd3b695` | `BLLK`:359008@`0x73200000`; `0xa0bb90a7` |
| `n3_01.00.1500` / `wa520` | `l1c.img` | 592064 | `3929aca6caba432bd5148873f20617c15fb6acd701b4fd9e34cbec2a43618cdf` | `BLLK`:322000@`0x71000000`, `L1C2`:269408@`0x73190000`; `0xf73e9936` |
| `n3_01.00.1500` / `wa520` | `scp.img` | 58176 | `f5e52d4c6a5a8324f7a3d0243a18ad241b7c4a1e95730b081706ce74cf23211a` | `BLM0`:57552@`0x62000000`; `0x2a63fc02` |

Auxiliary files (`cp_nvram.bin`, `rf_nvram.bin`, `share_info.bin`, `ipc.bin`, `pwr.bin`) — equality groups across all roots/variants:

| File(s) | Size | SHA-256 | Scope |
|---|---:|---|---|
| `cp_nvram.bin` | 1,120 | `04993c92ed3cc537bfa85856b765b85285c3da59858757a1e6aa94428039fdc9` | **all** G3 1600 + N3 1300 + N3 1500 root/variant dirs (including `wa020`/`za530_lite`) are byte-identical |
| `rf_nvram.bin` | 10,336 | `c9e59a112d25eec6e965bc53bc5dfc3c37bbfd9f846ffaf36311679a8e0788d7` | **all** G3 1600 + N3 1300 + N3 1500 root/variant dirs (including `wa020`/`za530_lite`) are byte-identical |
| `share_info.bin` | 80 | `15b4f6d6b296a86d11fd906db0e6147a093d20349a5708b46affc785b020400f` | **all** G3 1600 + N3 1300 + N3 1500 root/variant dirs are byte-identical |
| `ipc.bin` (wa020) | 608 | `0db397dbf8c80a1ab535c352688f5e5f8aa3bec5934567250f9f93e56d70b76b` | G3 1600/N3 1300/N3 1500 `wa020`; also N3 1500 root/default. Payload 512 B at offset `0x50` |
| `ipc.bin` (za530_lite/za530_pro) | 608 | `48062f16d7ca416c9c3b3364d9da5955ee8f2d73bf8b133e7de474281f4b57e5` | G3 1600/N3 1300/N3 1500 `za530_lite`/`za530_pro`, root on G3 1600 and N3 1300 |
| `pwr.bin` G3 1600 wa020 | 123,248 | `014516e6facce88857e86a20d4a5fb2288e847e7d831ba41e53d499ad14f6bc0` | G3 1600 `wa020` = `universal`/`wa030`/`wa530` (5-block/regulatory Group A) |
| `pwr.bin` G3 1600 za530_lite | 123,248 | `e23b9980a5d4d701f27af627fd0d0f70ada996b2a3be92fef27b938fbe357a7b` | G3 1600 `za530_lite` = `za530_pro` = root = `wa521` (Group D) |
| `pwr.bin` N3 1300 wa020/za530_lite | 123,248 | `a3b6ba7e91adc143af59c09aa09551a81829afac86600bc10feb503121da5688` | N3 1300 all variants except `wa520` (including `wa020`, `za530_lite`, `za530_pro`) |
| `pwr.bin` N3 1500 wa020/za530_lite | 123,248 | `2be41d2eca2013fc099d65d667a6188d3fa7ec88d751452a3d51bf23357f1fb3` | N3 1500 `wa020` = `za530_lite` = `za530_pro` = `wa030` = `wa530` = root/default |

Exact per-variant hashes for `za530_pro`/`wa520` aux files and all other variants are in the generated JSON; the `pwr.bin` / `ipc.bin` rows above cover the compared pairs used in W1.

## 4. NVRAM / container-format differences (W0 item 3)

| Pair | File sizes | Equal? | Diff |
|---|---|---|---|
| Pigeon G2 za530 vs za530_lite rta7_nvram_r2 | 2096 / 2096 | no | 3 bytes differ; first offsets `0x16f, 0x81e, 0x81f`; SHA-256 `8126b8224a28aa1d…` vs `0933de823222f771…` |
| Pigeon G2 za530 vs wa520 rta7_nvram_r2 | 2096 / 2096 | yes | identical SHA-256 `8126b8224a28aa1d…` |
| G3 1600 wa020 vs za530_lite cp_nvram.bin | 1120 / 1120 | yes | identical SHA-256 `04993c92ed3cc537…` |
| G3 1600 wa020 vs za530_lite share_info.bin | 80 / 80 | yes | identical SHA-256 `15b4f6d6b296a86d…` |
| G3 1600 wa020 vs za530_lite ipc.bin | 608 / 608 | no | 5 bytes differ; first offsets `0xbf, 0xc0, 0xc4, 0x24e, 0x24f`; SHA-256 `0db397dbf8c80a1a…` vs `48062f16d7ca416c…` |

Key conclusions stated only from hashes above:
- G2 `pigeon_za530_lite` is **not** a complete radio image directory: no `cp.img`; its `cp_info.txt` points at `glass_for_wa520` (2023-01-06), and its only binary is a 2,096 B `rta7_nvram_r2.bin` differing in 3 bytes from `pigeon_za530` (`0933de82…` vs `8126b822…`).
- G2 `pigeon_za530`/`pigeon_wa520`/`pigeon_wm169_unit` all carry 8-chunk Pigeon CP containers at identical load addresses; their RTOS/X164/X450/X451 sizes differ (see table). `pigeon_za530` and `pigeon_wa520` have the same 2,096 B `rta7_nvram_r2.bin` hash `8126b822…`.
- Sparrow2 `cp_nvram.bin` (1,120 B, `04993c92…`) and `rf_nvram.bin` (10,336 B, `c9e59a11…`) are identical across all G3/N3 variants including `wa020` and `za530_lite`; they are different sizes/formats from G2 `rta7_nvram_r2.bin` (2,096 B) and G2 base `rf_nvram.bin` (114,736 B), so they cannot be copied between platforms.
- W0 container metadata was verified by `pigeon_unpack.parse_container` for all IM*H files (header version, chunk table, `plain_cksum`); SDRH files are parsed keylessly for section/module header only. No vendor payloads are embedded in this report.

## 5. Decrypted/plaintext trees recorded by the script

The script also inventories (for W1 reproducibility) the local plaintext trees with size/SHA-256 and chunk `.ini` metadata: `g3_1600_radio_decrypted` (7 chunks × 12 variants), `n3_1500_radio_plaintext` (7 chunks × 9 variants), `n3_1300_live_plaintext` (AP/L1C × 8 variants), `pigeon_decrypted` (14 variants × 8 chunks), `n3_0900_p5_plaintext` (7 chunks × 6 variants), and the broad `decrypted-all` tree (all releases/variants). **Caveat:** `decrypted-all/{n3arch-*,fw1000-*}` plaintext-named files tested here are high-entropy (entropy ≈ 7.999) / not verified plaintext and were not used for W1; W1 uses the checksum-verified G3 1600, N3 1500, and N3 1300 live-dump trees listed in `pigeon-wa020-delta.md`.

Offline verification run: `python3 tools/pigeon/wa020_inventory.py --out /tmp/opencode/wa020-analysis/t2/wa020_inventory_final.json --pretty` completed in ~1.3 s with exit 0; `python3 -m py_compile tools/pigeon/wa020_inventory.py` OK; no network/device access.

