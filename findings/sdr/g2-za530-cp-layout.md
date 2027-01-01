# Goggles 2 Pigeon `za530` CP Container Layout (`10.00.81.98`)

**Status:** ✅ live-validated 2027-01-01 (see section 5; combined patched `za530` image booted and passed the 60 s strips-8 strict gate) + static + host-verified
**Scope:** offline reverse engineering of the active `10.00.81.98` / Android incremental `39158` Pigeon CP image (`za530` layout) and guarded patcher support alongside the validated `10.00.81.84` `wm169` layout.
**Inputs (in `/tmp/opencode`, not committed):**

| Artifact | Size | SHA-256 |
|---|---:|---|
| `/tmp/opencode/g2_vendor_39158/cp.img` (active `za530`) | 6,318,496 B | `d5aea357e352af87da298e0863c7c4fdcde3c54eec59e448ec42a4fc927de77b` |
| `/tmp/opencode/g2_vendor/cp.img` (second `za530`) | 6,318,496 B | `2ccd5623f9f159b958f1d6dd924845ed0eb4239c99c54e0dac5ed4451c628835` |
| `/tmp/opencode/live_39158_vendor/cp_wm169.img` (validated `wm169`) | 6,015,040 B | `510368dc636c13978cb1ec1abe783b3b7f77a13c9eb91efbb2d9fd0ce52d9a3a` |

**Method labels:** **STATIC** = offline disassembly/container and byte analysis; **HOST** = offline builder/unit tests on extracted images only; **LIVE** = on-device measurement (none performed in this pass; the existing 2026-12-31 `wm169` live validation is cited for context); **HYPOTHESIS** = not yet hardware-validated.

---

## 1. Container decryption and the two `za530` images (STATIC)

Both `za530` `cp.img` files are standard DJI `IM*H` v2 `PRAK`/`TBIE` containers and decrypt with the existing public `TBIE-2020-02` key and the unchanged `pigeon_unpack.py` parser (no new container format). Each has `header_size=0x1c0`, `signature_size=0x100`, `payload_size=0x6066e0`, 8 chunks, and a single continuous AES-128-CTR stream (zero nonce, 32-byte chunk padding); `plain_cksum` verifies for every chunk.

The two 6,318,496-byte containers have **identical chunk tables and byte-identical decrypted chunks** (all 8 chunks, including `RTOS` and `X164`). They differ only in wrapper metadata and encryption/signature bytes:

| Header field | `g2_vendor_39158/cp.img` | `g2_vendor/cp.img` |
|---|---|---|
| `scram_key` `0x30..0x3f` | `6072b03930f9756cf20055bad9e1c7ca` | `738d65893a9725db30a930efbcb291da` |
| `date` `0x68` | `539365634` (`0x20262602`) | `539296294` (`0x20252526`) |
| `encr_cksum` `0x6c` | `4154004186` (`0xf7939fda`) | `219036473` (`0x0d0e3b39`) |
| `payload_digest` `0xa0..0xbf` | `ef9fe36a…b91d26f` | `7c1099f0…924cf967` |
| signature `0x1c0..0x2bf` | differs | differs |
| encrypted payload `0x2c0..` | differs | differs (same plaintext) |

This is consistent with the same `za530` CP payload being packaged/re-encrypted twice with different per-image keys and signatures (for example two firmware packages/slots). Either container produces the same plaintext chunks; the patcher accepts either.

### Chunk map (STATIC)

| Chunk | File offset | Size | Load address | `g2_vendor_39158` SHA-256 | `wm169` SHA-256 |
|---|---:|---:|---:|---|---|
| `RTOS` | `0x0` | `0x3a4728` (3,819,304 B) | `0x10020000` | `d0af8ce845ad9761ef5654957532026e471b66a5c4905f5c3ddbd1c1c1daf51b` | `e2d7f538d639a2a667f490616d52036946791af5c778d174137a93109864223c` |
| `M0IM` | `0x3a4740` | `0x17e0` | `0x0fffc000` | `fae19f3c…` | `fae19f3c…` (same) |
| `X164` | `0x3a5f20` | `0xf5fe0` (1,007,584 B) | `0x12804000` | `cc95d2969dffae0912ee1b23213463e69e1c86a953ce3be173092ee22ce603e7` | `b08e0adb0824a6b7a2529d589b741013ebe41305cbb26d6b61d368e2659dd628` |
| `X450` | `0x49bf00` | `0xe2bc0` | `0x12a04000` | `c3fc524e…` | `d032e6cc…` (differs) |
| `X451` | `0x57eac0` | `0x75be0` | `0x12c04000` | `96f66060…` | `2af384be…` (differs) |
| `SHRI` | `0x5f46a0` | `0x38` | `0xfffc2000` | `abfe0663…` | `abfe0663…` (same) |
| `PHYS` | `0x5f46e0` | `0x2000` | `0x0bbd6000` | `3f918e2c7deb57d628e5536c5ada0d37b7c19e86b7e8f1414b5602b34f0923c1` | `d1d0ad22…` (differs) |
| `RFNV` | `0x5f66e0` | `0x10000` | `0x0bb66000` | `bc75b124…` | `bc75b124…` (same) |

`RTOS` is a raw ARM32 little-endian image mapped at VA `0x10020000`; file offset `off` corresponds to VA `0x10020000 + off`. `X164` is a 249-record CEVA-X DSP image (155 type-1 code segments, 94 type-2 data segments; `wm169` has 247 records: 152/95). Both `za530` files in `/tmp/opencode` decrypt to the same chunk hashes, so all offsets below apply to both.

---

## 2. RTOS equivalents of every wm169 CP patch site (STATIC)

### 2.1 `DMI_10_TX` task descriptor, priority word and hook call (STATIC)

The CP task table is a sequence of 28-byte records `{task_id, name_ptr, stack_size, fn_ptr, priority_word, 0, 0}`. In `za530` the `DMI_10_TX` record is at file `0x25449c` / VA `0x1027449c`:

- task id `0x87` at `0x25449c`
- name pointer `0x102fbab0` (`0x2544a0`) → `"DMI_10_TX"` at file `0x2dbab0`
- stack size `0x800` (`0x2544a4`)
- task function VA `0x10078f4c` (file `0x58f4c`, `0x2544a8`)
- priority word **`0x00180004`** at file **`0x2544ac`** / VA **`0x102744ac`** (`0x2544ac`; upper half = priority 24, low flags `0x0004`)

The `DMI_10_TX` function body at `0x10078f4c` disassembles instruction-for-instruction like the validated `wm169` function at `0x10078674` (same prologue, same message-loop structure, same hook call point at function `+0x38`):

| | wm169 (`10.00.81.84`) | za530 (`10.00.81.98`) |
|---|---|---|
| task descriptor | file `0x2402dc`, id `0x87` | file `0x25449c`, id `0x87` |
| task function | VA `0x10078674` (file `0x58674`) | VA `0x10078f4c` (file `0x58f4c`) |
| priority word | file `0x2402ec` (`0x00180004`) | file **`0x2544ac`** (`0x00180004`) |
| hook call | VA `0x100786ac` / file `0x586ac`, `52 f0 ff eb` (`bl 0x100747fc`) | VA `0x10078f84` / file **`0x58f84`**, `3d ef ff eb` (`bl 0x10074c80`) |
| patched priority | `0x001e0004` (priority 30) | `0x001e0004` (priority 30) |

The related HLC task (`id 0x6f`, name pointer `0x102fb9a4` → `"HLC"`) keeps its stock priority word `0x001b0004` at file `0x254420` (wm169 had the same value at `0x240260`); the patcher leaves it untouched as validated live on the wm169 image. Note `X1643_HLC_RX` (`id 0x9d`, file `0x25442c`) is a separate task at priority `0x00160004` in both builds.

The hook call site at `0x10078f84` is `bl 0x10074c80`; the original call target is the same helper function that wm169 calls at `0x100786ac` (`bl 0x100747fc`). The wm169 hook binary (`sdr/pigeon_rta7_hook.c`, SHA-256 `d058d17cfe6ad6113f8fb0d7c37080db70f69832312e92dfed505b9884cb9712`) has the original callee hard-coded in its entry tail (offset `0x10`); for `za530` that literal must become `0x10074c80`.

**Ghidra note (STATIC):** a headless Ghidra project was also created for the raw RTOS slice and the function was identified as `FUN_10078f4c`; raw-binary decompilation of the slice was inconclusive because unresolved calls leave the imported block, so the semantic confirmation here rests on the full ARM disassembly (objdump) and the task-descriptor/string-pointer cross-reference, not blind byte search. The function body and descriptor semantics match the previously Ghidra/objdump-analyzed `wm169` `DMI_10_TX`.

### 2.2 RXDFE cache descriptor (STATIC)

The memory-section table record covering `0xFAB00000..0xFAEFFFFF` (including the `0xFAD40000` IQ ring) has layout `{start=0xFAB00000, end=0xFAB00000, size=0x00400000, attr, flags=3}`. Its attribute word is:

- wm169: file `0x23c4ec`, stock `0x00020033` (Normal Non-cacheable) → patch `0x00014c32` (TEX=4, write-back cacheable)
- za530: file **`0x25062c`** / VA `0x1025c62c`, stock `0x00020033` → patch `0x00014c32` (surrounding 20-byte record and neighbors byte-identical to wm169)

### 2.3 4 KiB RTA7 hook window and relocation (STATIC + HOST)

The wm169 hook overwrites 4 KiB at file `0x210c00..0x211c00` / VA `0x10230c00..0x10231c00`, inside the unused `test/P1/media/test_cam` display-test text (`disp:` strings at `0x210838..0x210cac`). In `za530` the corresponding display-test region is shifted by `+0x13e7c`:

- display-test strings: `0x2246b4..0x224b0c` (`disp: %s …`)
- **za530 hook window: file `0x224a7c..0x225a7c` / VA `0x10244a7c..0x10245a7c`** (4,096 B, 4-byte aligned; contains only unused display-test code/strings; no active CP task references it in the static analysis)
- hook call patch at `0x58f84`: `3d ef ff` → **`bc 2e 07`** (`bl 0x10244a7c`, instruction `0xeb072ebc`; the stock fourth byte `0xeb` stays)

The default hook binary is linked at `0x10230c00` and contains absolute literal-pool words that must be adjusted when installed at `0x10244a7c`. `pigeon_patch_analog.py` now performs this relocation offline for the `za530` layout (a hook binary already built for `za530` passes through unchanged):

| Literal purpose | wm169-linked value | za530 value |
|---|---:|---:|
| return target at hook offset `0x10` | `0x100747fc` | `0x10074c80` |
| self `.rodata` pointer at hook offset `0xd14` | `0x10231944` | `0x102457c0` (`new_base+0xd44`) |
| optional `CMD_WATCH` ctx getter | `0x102146bc` | `0x10226c50` |
| optional `CMD_WATCH` freq getter | `0x10213c0c` | `0x10225608` |
| optional `CMD_WATCH` setter | `0x101d6e10` | `0x101e544c` |
| optional `CMD_WATCH` helper | `0x102149d8` | `0x10226f6c` |
| optional `CMD_DBG_WRITE`/`CMD_X164_BATCH` sender | `0x1019c4c0` | `0x101a7258` |

The relocation rebases any 32-bit aligned word in the old hook image range `0x10230c00..+len(hook_bin)` by `+0x13e7c` and remaps the literals above. The core streaming commands (`CAP_184K`, `BURST`, `STREAM`, `STREAM_7M68`, `PEEK32`, `PEEK_FAST`, `SNAP`, `POKE32`, `SAMPLE_PEAK`, `SET_NF` no-op, `CALL`) only use absolute RAM/DDR constants (`0x0F800000`, `0x0F001000`, `0x0F000000`, `0xFAD40000`, etc.) and do not depend on the moved helper addresses. The optional `CMD_WATCH`/`CMD_DBG_WRITE`/`CMD_X164_BATCH` commands were mapped from function-level similarity (`STATIC`), not live-tested on `za530`.

### 2.4 RTOS code patches (STATIC)

| Patch | wm169 file/VA | za530 file/VA | Stock bytes (wm → za) | Notes |
|---|---|---|---|---|
| Band mode normalization (`FUN_1018e2f4`) | `0x16e310` / `0x1018e310` (`030054e3 0600001a`) | **`0x1784f4` / `0x101984f4`** (`0040a0e1`) | replaced `cmp r4,#3; bne` with `mov r4,#2; b` | za function (`0x101984e4`) removed the explicit `r4==3` normalization block; patcher writes `mov r4,#2` (`e3a04002`) directly after the helper call, preserving `r4=2`, `FUN_101e5f98(2)`, `[r5,#37]=0x1f8` and the patched init-movw values. The dynamic `r7` argument to init-movw in za is irrelevant once all init-movw immediates are patched to target NF. |
| Band bitmap `FUN_10226358` | `0x206370` / `0x10226370` (`0100001a`→NOP) | **`0x219bb4` / `0x10239bb4`** | same orig/patch | NOPs the `bne` so band bitmap selects Band 4 (`0x10`). |
| Band bitmap `FUN_10226358` | `0x2063ec` / `0x102263ec` (`024084e3`→NOP) | **`0x219c30` / `0x10239c30`** | same orig/patch | NOPs `orr r4,r4,#2`; function also changed its bit-test constant `0x8ec→0x900` and helper call addresses, but the forced Band-4 return path is unchanged. |
| FUN_10216a74 count guard | `0x1f6a80` / `0x10216a80` (`0200a0e3`) | **`0x2093c0` / `0x102293c0`** (`0200a0e3`) | identical | Patcher only validates/stores count (never patches it to 1; old 1 caused BootROM reset live). |
| FUN_10216a74 movw sites | `0x1f6a98`/`0x1f6ac8`/`0x1f6ad0` (3 sites) | **`0x2093d8`, `0x209414`, `0x20941c`, `0x209428`, `0x209430`** (5 sites) | `000a00e3` / `420a00e3` | za has a new `0x1022e438` branch that swaps the `0xa00`/`0xa42` pair; all five movw instructions are guarded and rewritten to target NF. |
| Init-movw `FUN_101d8e3c` | `0x1b8ea4`, `0x1b8ec4`, `0x1b8ee4`, `0x1b8ef0`, `0x1b8f2c` | **`0x1c75dc`, `0x1c75fc`, `0x1c761c`, `0x1c7628`, `0x1c7664`** (+`0xe738`) | same bytes (`f20300e3`/`f60900e3`) | Function is structurally updated (loop indexing/stride changed) but the five movw immediates and guard bytes match. |

### 2.5 RTOS data tables (STATIC)

All mapped offsets below were checked byte-for-byte against the decrypted `wm169` and `za530` chunks. The patcher keeps the wm169 constants untouched and uses the new `ZA530_*` tables when the stock `za530` hook bytes are detected.

**NF/search tables:**

- **Early tables** (`wm 0x2bebac..0x2bef38` → `za 0x2d6f58..0x2d72e4`, delta **`+0x183ac`**): byte-identical. Covers `RTOS_NF_SLOTS` (`89` slots after mapping; includes `0x2d6fa2..0x2d73a2`, etc.) and `RTOS_EXTRA_NF_SLOTS` (`18` slots at `0x2d7188..0x2d721a`).
- **Tuple/limit region** (`wm 0x2bef4c..0x2bf488` → `za 0x2d7380..0x2d78bc`, delta **`+0x18434`**):
  - `RTOS_BAND4_LIMIT_OFF`: wm `0x2bf400` → za **`0x2d7834`** (6 pairs, identical bytes).
  - 132 8-byte scan tuples `{u16 start, u16 step, u16 count, u16 end}`: wm base `0x2bef70` → za base **`0x2d73a4`** (same count `132`, same stride; 4 stock bytes differ at wm `0x2befa6`/`0x2befae`/`0x2bf096`/`0x2bf09e`, all in the `end_nf` field which lock-5g8 patches overwrite).
  - 5.8 GHz min/max slots: wm `0x2bf3b0..0x2bf400` → za `0x2d77e4..0x2d7834`; wm `0x2bf418..0x2bf488` → za `0x2d784c..0x2d78bc`. **za has no trailing six `0x0824/0x0888` 2.4 GHz pairs at wm `0x2bf488..0x2bf4a0`**; the za plan table begins immediately at `0x2d78bc`.
- **Tail tables**:
  - 7-entry list at wm `0x375ace` → za **`0x3a2f02`** (`+0x2d434`, count `7`, all 7 entries identical); adjacent wm `0x375af8..0x375b04` → za `0x3a2f2c..0x3a2f38`; wm `0x375b0c..0x375b18` → za `0x3a2f40..0x3a2f4a`.
  - wm `0x375f4e..0x375f56` (4 16-bit slots `0409,0415,041f,042a`) → za **`0x3a33c6..0x3a33ce`** (`+0x2d478`; the 14-byte surrounding run at `0x3a33c3` is unique and identical, though neighboring table bytes differ from wm).
  - `ZA530_RTOS_5G8_SEARCH_NF_SLOTS` has `411` unique slots (same count as wm).

**Frequency-plan records** (`RTOS_5G8_PLAN_RECORDS`): wm169 has 36 fixed 0x24-byte records (18 low-band + 18 5.8 GHz), of which the patcher rewrites 18 records / 61 values. `za530` starts at **`0x2d78bc`** (`wm+0x1841c`) and has **42 records** (7 low-band + 7 5.8 GHz blocks), so the patcher rewrites **21 records / 68 values** at:

```
(0x2d7928,1) (0x2d794c,3) (0x2d7970,3) (0x2d7a00,1) (0x2d7a24,2) (0x2d7a48,2)
(0x2d7ad8,4) (0x2d7afc,8) (0x2d7b20,8) (0x2d7bb0,1) (0x2d7bd4,3) (0x2d7bf8,3)
(0x2d7c88,1) (0x2d7cac,3) (0x2d7cd0,3) (0x2d7d60,1) (0x2d7d84,2) (0x2d7da8,2)
(0x2d7e38,3) (0x2d7e5c,7) (0x2d7e80,7)
```

The two changed high-band records `(0x2d7cac,3)` and `(0x2d7cd0,3)` contain `0xa16, 0xa2b, 0xa44` (wm had two entries `0xa16, 0xa3a`), so the new table has one extra 0x24 record pair (low+high block) and two changed value sets. The plan record count guards are checked before any value writes.

---

## 3. X164 equivalents (STATIC)

`X164` uses the same 32-byte record headers/segments as `wm169`, with 249 records (155 type-1 / 94 type-2), ending at `0xf5fc0` (chunk size `0xf5fe0`). Data patch offsets map as follows (every mapped region compared byte-for-byte; all `X164_*` slot counts match):

| Patch | wm169 offset | za530 offset | Delta / notes |
|---|---:|---:|---|
| Band 4 descriptor `<HHI>` | `0x09a010` | **`0x09cf58`** | `+0x2f48`; descriptor `eb 09 80 0a 3c 5d 57 00` unchanged |
| Band 4 limit pairs (5×`<HH>`) | `0x0e8a90`, `0x0e8bb0` | **`0x0eb50c`, `0x0eb64c`** | `+0x2a7c` / `+0x2a9c`; table split across two type-2 segments |
| 5.8 GHz channel list / channel 5 | `0x0de92c`, `0x0de934` | **`0x0e103c`, `0x0e1044`** | `+0x2710` |
| `X164_NF_SLOTS` (43 slots) | `0x0de92c..0x0eb7ce` | mapped (see patcher table) | groups at `+0x2710`, `+0x2a7c`, `+0x2a9c`, `+0x2b50` |
| `X164_EXTRA_NF_SLOTS` (54 slots) | `0x0e8c24..0x0e8df2` | mapped | `+0x2a9c` block |
| 0x20-entry scan tables | `0x0e4cd0..0x0e4da4` | **`0x0e73dc..0x0e74b0`** | `+0x270c` |
| Min/max slots (60) | `0x0e8a40..0x0e8ab8` | **`0x0eb4bc..0x0eb534`** | `+0x2a7c` |
| 18 8-byte scan tuples | `0x0e8ad0..0x0e8b60` | **`0x0eb54c..0x0eb5dc`** | `+0x2a7c`; split after wm `0x0e8b60..0x0e8b63` at za `0x0eb5dc` |
| Min/max slots (60) | `0x0e8b60..0x0e8bd8` | split: **`0x0eb5dc`/`0x0eb5de`**, then **`0x0eb600..0x0eb674`** | first pair stays in the `+0x2a7c` segment; remaining 58 slots are `+0x2a9c` after an inserted 32-byte segment header at `0x0eb5e0..0x0eb5ff` |
| Channel slots | `0x0e8bec..0x0e8c54` | **`0x0eb688..0x0eb6f2`** | `+0x2a9c` |
| Band-min slots | `0x0e8d48..0x0e8d54` | **`0x0eb7e4..0x0eb7f0`** | `+0x2a9c` |
| Second 5.8 GHz scan tuple block | `0x0e90c4` | **`0x0ebb40`** | `+0x2a7c`; 3 tuples, 24 orig bytes identical |
| Hop list | `0x0eb7d0` | **`0x0ee320`** | `+0x2b50`; `0a0a1e0a320a460a` identical |
| Racing/channel list (16) | `0x0eb8bc..0x0eb8dc` | **`0x0ee428..0x0ee448`** | `+0x2b6c`; identical |
| Default channel slots | `0x0b3c38/40/48/50` | **`0x0b67d8/0b67e0/0b67e8/0b67f0`** | `+0x2ba0` |
| AGC-freeze calls (logical VAs) | `0x35f5e` (`00f88322639b9f0f`), `0x35f6a` (`00f88322649b9f17`) | **`0x35906` (`00f88322659b9f94`), `0x35912` (`00f88322669b1f9e`)** | same type-1 segment VA `0x35000` (file `0x356a0`), function shifted `-0x658` within segment; call targets/displacements changed but the two `SQ.bkrep`+`SQ.call{t}` sites are the corresponding AGC update call pair; NOP bytes `a03ca03ca03ca03c` unchanged |

The `X164_5G8_SEARCH_NF_SLOTS` patcher tuple has 366 entries in both layouts. All mapped X164 offsets and guard bytes are checked by the patcher before writing.

---

## 4. Patcher changes and verification (HOST)

`tools/pigeon/pigeon_patch_analog.py` now auto-detects the CP layout from stock bytes (`0x58f84` hook call bytes for `RTOS`; the Band 4 descriptor at `0x9cf58` for `X164`) and uses the guarded `ZA530_*` offset tables. The existing wm169 code path is unchanged; **wm169 outputs are byte-identical** to the previous builder for every flag combination (`default`, `--lock-all-tables`, `--lock-5g8-search`, `--hold-5g8-search`, `--freeze-agc`) on the real decrypted `wm169` chunks.

New tests in `tools/pigeon/test_pigeon_repack.py` build synthetic `za530` RTOS/X164 blobs (no vendor files or keys) and cover:

- layout detection and guard failures (hook bytes, cache word, priority word, band-mode bytes, plan count, tail count, scan tuples/hop/channel-5);
- hook-call patch bytes and hook-binary literal relocation/remapping;
- all base/extra/5G8 slots, band limits, init/fun movw patches, plan values, tuple hold counts and X164 AGC logical NOP patching;
- full synthetic container build selecting `za530`, and rejection of mixed `wm169`/`za530` RTOS+X164 layouts.

**Validation runs (HOST):**

- `python3 -m unittest discover -s tools/pigeon -p 'test_*.py'` → **44 tests OK** (includes all existing `wm169` tests and 3 new `za530` tests).
- Real decrypted `za530` chunks (from both `g2_vendor_39158/cp.img` and `g2_vendor/cp.img`) patch successfully with all guards; full offline builds with `--freq 5658 --lock-all-tables --lock-5g8-search --freeze-agc` produce identical patched `RTOS`/`X164` plaintext chunks for both containers (container wrappers differ only in preserved per-image metadata).
- `build_analog_images` guard rejects mixed layouts before patching.

---

## 5. Limitations and hypotheses (HYPOTHESIS)

- **No LIVE validation of the `za530` image was performed.** The host is under receive-only/no-device constraints for this pass; all conclusions are offline static/host evidence. Booting the `za530` patched image and re-running the strict gate/soak remains required before treating it as bench-validated.
- The `za530` band-mode function was refactored (the explicit wm169 `r4==3` normalization block is gone). The mapped patch `0x1784f4: mov r4, r0 → mov r4, #2` is intended to preserve the wm169 forced-Band-4 behavior, but the surrounding za function also computes a dynamic flag `r7` for init-movw; all init-movw immediates are patched to target NF, so the resulting values should match, but this differs structurally from wm169 and is unverified live.
- The tail table mapping `wm 0x375f4e → za 0x3a33c6` is supported by a unique 14-byte identical run but the surrounding bytes changed between builds; it is not a full-table identity match.
- The za frequency-plan table has a different record count/order (21 patched records vs 18) and changed values in two records; the patcher guards record counts but the live selection semantics of the seventh descriptor block are inferred from the data layout.
- Hook relocation assumes the default wm169-linked hook binary layout (literal offsets `0x10`, `0xd14`, `0xd2c..0xd3c`). A custom/recompiled hook binary with different absolute references may need a matching za530 link/relocation; the relocation scanner handles self-pointers generically but hardcoded optional helper literals are remapped only for the known wm169 addresses above.
- X164 is CEVA-X DSP code; full instruction-level CEVA-X decoding is not available in this toolchain. The AGC-freeze mapping is established by aligned function/control-flow layout and exact instruction bytes, not by decompilation of the CEVA code; the two call targets changed between builds.
- Both `za530` containers in `/tmp/opencode` are treated as equivalent; the second header's date/key/signature differences indicate re-packaging, not a payload difference.

---

## 5. Live validation (LIVE, 2027-01-01)

The patched `za530` container (`/tmp/opencode/live_za530_out/cp_analog_plain.img`,
6,318,496 B, SHA-256 `1caa2b3ca3cc684a88314cfc13ea6261e96db0940cb7da552165624883a364f4`)
was built with `--freq 5658 --lock-5g8-search --freeze-agc` from the active
unit dump `/tmp/opencode/g2_vendor_39158/` and booted on the G2 via
`pigeon_bringup.py --keepalive` with the unit's 81.98 `normal_adb_plain.img`
and `info_plain.img`.  The bringup was run twice for control: a first volatile
boot with either image can race `dji.sdrs_agent`/USB re-enumeration and end in
the stock agent re-flashing stock images; the unpatched stock `za530`
container showed the same transient, and a retry with the patched image stayed
online.  The patched Pigeon locked on 5658 MHz (`lock=1`) and streamed at
60 fields/s.

**Strict gate (LIVE PASS, `/tmp/opencode/strip_strict60_za530_3.json`):**
`GATE: PASS` — canvas **59.94 fps** (`fps_fid_x100=5994`, 3597 complete
fields), `dt_med=17 ms`, `dt_p95=21 ms`, `gaps100=0`, `anomalies=0`,
`disp_frames=0`, `corrupt_frames=0`, `disp_valid_min=15`, `disp_judged=3565`;
`strip_missing=0`, `strip_incomplete=0`, `strip_retries=0`,
`strip_repairs=31`; status fields/published **59.93/s**, `good_dropped=0`,
`free_wraps=0`, `rejected_vsync=0`, `gap_unavailable=0`, `gap_len_held`
and `gap_stat.unverified/fuse` unchanged during the window; sender
`ovr_sum=0`, `bk_max=38`, `to=0`, `wake_err=0`, `ring_ms_max=12.6 ms`;
VIDEO0 strips **59.939 fields/s** over 60,745 ms.  The in-place strip mod
re-ordered torn band reads before field transitions during this test
(commit `4343311` plus the follow-up retry fix); the strip-aware monitor was
likewise made to retry torn old-field bands before closing a field.

This validates the RTOS hook call/cave relocation, DMI_10_TX priority patch,
RXDFE cache word, 5.8 GHz lock tables and X164 AGC-freeze/table offsets
together on hardware.  Optional hook commands (`CMD_WATCH`/`CMD_DBG_WRITE`/
`CMD_X164_BATCH`) and alternative `--lock-all-tables`/`--hold-5g8-search`
combinations were not separately live-tested.

## References

- [G2 Pigeon analog RX and display bench](g2-pigeon-analog-rx-and-display.md) — validated `wm169` live results and original offset rationale.
- [Pigeon ZV900 architecture](pigeon-zv900-architecture.md) — `IM*H` container format and Pigeon chunk map.
- [Pigeon tools](../../tools/pigeon/README.md) — offline reader/repacker/patcher.
