# Goggles 3 (ZV902) SoC/TEE/DSP blockers — closeout audit (2026-12-20)

**Evidence:** STATIC (offline audit of existing 1400/1600 artifacts and prior
key-search evidence; no device access, no TEE/OTP/RPMB interaction, no key
brute force). **Scope:** the four open G3 blocks carried since the 1600 closure:
encrypted SoC containers (`normal`/`tos`/`scp`/`bootarea`), TEE TAs, DSPF
payloads, and CEVA-X DSP function bodies/CFG. **Verdict:** every container-level
block is a key-custody block, not a parser/format gap; the DSP body/CFG block is
an ISA-decoding/execution gap, not a key block. No new firmware plaintext was
recovered, and no blocker was bypassed.

Data table: [`data/zv902-blockers-closeout.csv`](data/zv902-blockers-closeout.csv)
(23 containers: header/chunk metadata, SHA-256, `plain_cksum`, `encr_cksum` and
keyless `encr_cksum` verification). Related reports:
[`zv902-1600-full.md`](zv902-1600-full.md),
[`zv902-1600-radio.md`](zv902-1600-radio.md),
[`zv902-decompilation-gaps.md`](zv902-decompilation-gaps.md),
[`zv902-decompilation-closeout.md`](zv902-decompilation-closeout.md),
[`../root-and-security/lk-boot-and-slot-fallback.md`](../root-and-security/lk-boot-and-slot-fallback.md),
[`../dsp/g3-segmentation.md`](../dsp/g3-segmentation.md),
[`../dsp/n3-live-verification.md`](../dsp/n3-live-verification.md).

## 1. Verdict matrix

| Blocker | Verified offline | Remaining block | Exact cause |
|---|---|---|---|
| SoC `normal`/`tos`/`scp` (1400 OTA + `g3-normal-1400.img`) | `IM*H` v2 `PRAK`/`TBIE` headers and full chunk tables parsed; 6 published o-gs `TBIE` keys fail `plain_cksum`; `encr_cksum` verified; 320-candidate key-search corpus (incl. donor G3 radio key) has 0 checksum passes on the same SoC-generation targets | Inner payload plaintext unavailable | SoC-generation `TBIE` content key is not in local/public artifacts; efuse/OTP/TEE/keyrepo custody (radio donor key is scoped to Sparrow2 radio only) |
| `bootarea.img` (1400 OTA, 1400/1600 radio) | `0x400` outer head + `IM*H` at `+0x400` parsed; chunk tables and `encr_cksum` verified; `0x400` head SHA-256 `eb6e573e…` identical across 1400 OTA, 1400 radio and 1600 radio | Payload plaintext unavailable; inner keyed layer blocked | Double layer: outer `TBIE` package + inner SoC-fused-key layer. For fw-1000 `boot0`, published `TBIE-2021-08` unwraps the outer scram key but the AES-CTR output is still high-entropy inner ciphertext (`plain_cksum` fails); 1400/1600 fail all six public `TBIE` keys at the `plain_cksum` oracle |
| TEE TAs (`djita` `09db16c0…`, `teeta` `e91c9402…`) | `IM*H` v2 `TZTA`/`PRAK`/`TBIE` metadata parsed for 1400/1600; 1600 differs from 1400 only in the 384-byte signature; payload/checksums identical (`0xbfc256a7` / `0x3d519b1f`); `encr_cksum` verified; same SoC-generation key-search 0-pass result | Inner `TZTA` payload plaintext unavailable; TA code/deployment not independently recompiled offline | SoC-generation `TBIE` key / TEE-backed key material; `teeta` is the `TA_KEYREPO` TA whose key pack lives in `TEE_UNRD`/RPMB secure storage, and no keyrepo image exists in offline backups/OTA archives |
| DSPF payloads (6 files each 1400/1600) | `IM*H` v2 `DIMG`/`PRAK`/`TBIE` headers/chunks parsed; `encr_cksum` verified; 1600 files keep 1400 `plain_cksum` values; bandwidth pair (`0x84d51242`) was one of the four prior 320-candidate key-search targets | Inner `DIMG` payload plaintext unavailable | Same SoC-generation `TBIE` key layer; not a missing-container/parser issue |
| CEVA-X DSP function bodies / CFG | All 13 current G3 DSP payloads (+9 historical G3-layout, +2 N3-layout) parse as record containers; 1600 new payload boundary-v2 and primary-v2 analyses completed (§5); N3 record-aware recount completed (§5); loader/variant relation corrections published | Exact function bodies, C-level semantics, CFG semantics and execution not proven | No Ghidra CEVA-X processor; SDK recognizes only part of the ISA (`bits15:14=11` widths heuristic); 1400 still has 93/361 primary entries undecodable at first cell (74 after width-aware traversal, 8 after optimistic resync); no DSP execution attempted |

## 2. Key-layer boundary and search evidence

- The local G3 radio donor `TBIE` key (private, not committed) is verified only
  for the **Sparrow2 radio** container family (`ap/cp/dsp/l1c/scp`, all G3
  lineage and the 60/60 1600 radio images). Its documented boundary explicitly
  excludes SoC containers, TAs and DSPF
  ([`../sdr/sparrow2-container-encryption.md`](../sdr/sparrow2-container-encryption.md)).
- The SoC-generation search record in
  `/home/lenny/.opendji-safe/zv300/gap_run/out/tbie_keysearch_report.md` and
  `keysearch2_report.md` covers **320 unique 16-byte candidates × 4 targets =
  1,280 attempts, 0 PASS** on the same-generation `TZTA`/`DIMG` containers
  (`djita` `plain_cksum 0xbfc256a7`, `teeta` `0x3d519b1f`,
  `dsp_bandwidth_fw/ss_dsp0.fw` and `ss_dsp1.fw` `0x84d51242`). It also found
  no keyrepo image in N3 backup partitions, OTA packages, archives or the
  expanded local filesystem.
- For this audit, the six published o-gs `TBIE` keys (`TBIE-2018-07`,
  `2019-11`, `2020-02`, `2020-04`, `2021-06`, `2021-08`, read from the local
  `dji-firmware-tools` reference) were checked offline against the G3
  `normal`/`tos`/`scp`/`bootarea` containers (including `g3-normal-1400.img`),
  both TAs and the 1600 main DSPF `ss_dsp0.fw`; none produced a matching
  `plain_cksum`. This is a published-key compatibility check only — no
  candidate generation or brute force was performed.
- Keyrepo provenance (from the plaintext G2 Pigeon `teeta` TA and live N3
  observations): `keyrepo` keys are stored in `TEE_UNRD`/RPMB secure storage
  under tag `key_repo` and updated only through a factory `amt_util_factory`
  path that is absent from shipped images and offline archives.

## 3. Container verification (keyless)

`pigeon_unpack.py verify-encrypted` validates the `IM*H` v2 `encr_cksum`
(two's-complement sum of header with `encr_cksum` zeroed plus encrypted payload)
without a key. All **23/23** containers in
[`data/zv902-blockers-closeout.csv`](data/zv902-blockers-closeout.csv) match:
7 SoC rows (`ota/normal.img`, `tos.img`, `scp.img`, `bootarea.img`,
`g3-normal-1400.img`, radio `bootarea.img` 1400 and 1600), 4 TA rows (1400 +
1600), and 12 DSPF rows (6 each 1400 + 1600). This establishes that the
container headers, chunk tables and encrypted payloads are complete and
unmodified; the only missing input is the key.

Selected rows (full hashes/chunks in the CSV):

| Group | Label | Size (B) | Chunks | `plain_cksum` | `encr_cksum` | Status |
|---|---|---:|---:|---|---|---|
| SoC | 1400 `ota/normal.img` | 30,196,960 | 24 | `0x4af015c5` | `0x7560d1e9` ✓ | key-blocked |
| SoC | 1400 `ota/tos.img` | 516,480 | 2 | `0xafb614e0` | `0x16c735e8` ✓ | key-blocked |
| SoC | 1400 `ota/scp.img` | 81,952 | 1 | `0xb8253b3c` | `0x70c729cf` ✓ | key-blocked |
| SoC | 1400 `ota/bootarea.img` | 1,173,344 | 2 | `0xf0343270` | `0x5946a634` ✓ | inner layer blocked |
| SoC | `g3-normal-1400.img` | 33,554,527 | 25 | `0x4877130b` | `0x1805442a` ✓ | key-blocked |
| SoC | 1400 radio `bootarea.img` | 131,072 | 2 | `0x60f8d0d8` | `0xf86e7f8f` ✓ | inner layer blocked |
| SoC | 1600 radio `bootarea.img` | 131,072 | 2 | `0xddaf6766` | `0x0b75a542` ✓ | inner layer blocked |
| TA | `09db16c0…ta` (`djita`) 1400 / 1600 | 203,296 | 1 | `0xbfc256a7` | `0xd0eb3c83` ✓ | key-blocked |
| TA | `e91c9402…ta` (`teeta`) 1400 / 1600 | 284,384 | 1 | `0x3d519b1f` | `0xddfabb4e` ✓ | key-blocked |
| DSPF | `ss_dsp0.fw` 1400 / 1600 | 4,385,120 | 6 | `0xcc748e89` | 1400 `0x751511ca` / 1600 `0x83e01869` ✓ | key-blocked |
| DSPF | `ss_dsp1.fw` 1400 / 1600 | 4,385,120 | 6 | `0x4287d689` | 1400 `0x445c5d4d` / 1600 `0xd1825534` ✓ | key-blocked |
| DSPF | `ss_dsp0_no_EC.fw` 1400 / 1600 | 315,264 | 5 | `0xaac23dfb` | 1400 `0x45b27196` / 1600 `0xa0205206` ✓ | key-blocked |
| DSPF | `ss_dsp1_no_EC.fw` 1400 / 1600 | 315,264 | 5 | `0x1be4a5fb` | 1400 `0xf92d432e` / 1600 `0x8cd12726` ✓ | key-blocked |
| DSPF | `dsp_bandwidth_fw/ss_dsp0/1.fw` 1400 / 1600 | 35,968 | 4 | `0x84d51242` | `0x8d990d47` / `0x34f72c14` ✓ | key-blocked |

Notes:
- 1400/1600 `bootarea.img` share the same `0x400` outer head SHA-256
  `eb6e573e15f1d0e61608ac8dac93f2899605c17ebb7ce826acd183a3734f4452`
  (the fw-1000 `boot0`/`bootarea.img` head differs,
  `cdac4ee3…`, and its outer scram key is the one opened by `TBIE-2021-08` in
  `lk-boot-and-slot-fallback.md`).
- All 1600 TAs retain the 1400 payload bytes/checksums and differ only in the
  384-byte signature region; the 1600 `sha256` differs, the inner payload does
  not.
- All six 1600 DSPF files retain their 1400 `plain_cksum`; the four main files
  are re-encrypted (different `encr_cksum`/payload), while the two
  `dsp_bandwidth_fw` files changed only in header/signature bytes.

## 4. What remains blocked (exact)

1. **SoC `normal`/`tos`/`scp` payloads:** blocked on the SoC-generation `TBIE`
   content key (efuse/OTP/TEE/keyrepo-backed). No local artifact, published key
   or key-search candidate opens them; parser and payload integrity are proven.
   The production kernel and ramdisk therefore remain unextracted from the 1400
   OTA/local `normal.img`; unchanged 1400 kernel code is only represented by
   the separate crash kernel `Image_k2` analysis.
2. **`bootarea.img` inner layer:** outer `IM*H` container is parsed and
   checksummed; after the outer layer (where a public key unwraps it, fw-1000
   `boot0`), the payload is still a high-entropy inner layer. It requires
   SoC-fused/TEE material; no LK body plaintext is available for 1400/1600
   (radio-die LK plaintext is a separate radio-side artifact).
3. **TEE TAs:** `djita` (`fw_util` TA, commands 0–6) and `teeta` (`keyrepo`/AMT
   TA, commands `0x40`–`0x43`) are on the same key layer; their inner `TZTA`
   payloads cannot be extracted offline without that key/TEE keyrepo material.
   The TEE keyrepo itself is absent from all offline partitions/OTA archives.
4. **DSPF payloads:** same key layer; no inner `CODE`/`CODI`/`DATI`/`DATE`
   plaintext extracted. Metadata (chunk IDs, load addresses, dates, plain and
   encrypted checksums) is complete and verified.
5. **DSP bodies/CFG:** not key-blocked, but not closed: see §5 for the bounded
   offline progress and the remaining ISA/execution gap.

No TEE/OTP bypass, key brute force, hardware write, or live device action was
attempted; these are out of scope and would not be a legitimate offline path.

## 5. DSP metadata/CFG progress closed offline in this audit

**Record-container facts corrected/confirmed (all 1600 payloads):**
- The eight 1400-lineage 1600 DSP payloads carry the old 1,312-byte loader
  (`sha256 35eb2ce4190da3bb9ac44a7721106aeafa234e6dc8d0da6f57e501cbbf1b6bf3`).
- The **three new 1600 payloads** (`universal`, `wa030`, `wa530`) carry a
  **different** 1,312-byte loader (`sha256
  e3335f60a530b7cc8dac3d9e522b09506a3fc0244824b0654d4e05183289e693`; 10 bytes
  differ from the old loader) at the same `0x73340000` address and with the
  same decoded metrics (442 entries / 291 recognized / 151 unknown cells;
  10 calls / 21 branches / 8 returns). Earlier text claiming `35eb2ce4…` in
  all eleven 1600 payloads was incorrect and has been corrected in
  [`zv902-1600-radio.md`](zv902-1600-radio.md) and
  [`../dsp/g3-segmentation.md`](../dsp/g3-segmentation.md).
- `universal` and `wa030` have byte-identical main code
  (`sha256 df620043d311…`) and loader and differ by exactly **one byte in a
  type-2 data segment** at logical `0x549C` (`0x70` vs `0x88`; segment base
  `0x2400`, payload offset 12,444). `wa530` has distinct main code
  (`eea1a3611c50…`) and type-2 content; its loader is shared with the other
  two new 1600 payloads.

**1600 boundary-width v2** (`g3parse_v2.py` rule, same heuristic caveats as
[`../dsp/g3-dsp-boundary-v2.md`](../dsp/g3-dsp-boundary-v2.md)):

| Payload | Code cells | Entries | Rec / ctrl / unknown | Tiling | 3Dxx headers body/cross | Boundary unknown runs / cells | Linear unknown runs / cells |
|---|---:|---:|---|---:|---|---:|---:|
| `universal` | 87,184 | 45,758 | 16,454 / 1,694 / 27,610 | 2/2 ✓ (0 notes) | 1,694 / 1,694 ✓ | 8,951 / 54,884 | 11,590 / 51,979 |
| `wa030` | 87,184 | 45,758 | 16,454 / 1,694 / 27,610 | 2/2 ✓ (0 notes) | 1,694 / 1,694 ✓ | 8,951 / 54,884 | 11,590 / 51,979 |
| `wa530` | 87,056 | 45,682 | 16,434 / 1,685 / 27,563 | 2/2 ✓ (0 notes) | 1,685 / 1,685 ✓ | 8,932 / 54,794 | 11,565 / 51,892 |

Table: [`../dsp/data/g3-dsp-1600-boundary-v2.csv`](../dsp/data/g3-dsp-1600-boundary-v2.csv).
The same parser validates 3/3 segments with no truncation/edge notes; combined
extension cells absorbed = 3,833 / 3,833 / 3,829 for the three payloads.

**1600 primary traversal v2** (heuristic upper bound; exact-body proof still
open):

| Payload | In-code primaries | Vector stubs | Targeted rec / unk | Bit-14 resolved / und. | `wv` & `wr` complete/partial/undecodable/other | `wv`/`wr` decoded insns | `wr` opaque insns / cells |
|---|---:|---:|---|---:|---|---:|---:|
| `universal` | 364 | 5 | 257 / 107 | 11 / 96 | 359 / 0 / 0 / 5 | 17,242 | 28,973 / 55,937 |
| `wa030` | 364 | 5 | 257 / 107 | 11 / 96 | 359 / 0 / 0 / 5 | 17,242 | 28,973 / 55,937 |
| `wa530` | 363 | 5 | 255 / 108 | 11 / 97 | 358 / 0 / 0 / 5 | 17,278 | 29,126 / 56,205 |

> Authoritative table:
> [`../dsp/data/g3-dsp-1600-primary-v2.csv`](../dsp/data/g3-dsp-1600-primary-v2.csv).
> In all three payloads `wv == wr` under the boundary-v2 rule (0 resync steps /
> skipped cells); `wr` calls/returns are 1,941/362, 1,941/362 and 1,951/361.
> The 5 "other" bodies per variant are the five self-branch vector stubs. These
> figures are an upper bound under the unproven plain-2-cell `top2=3` rule, not
> verified function boundaries.

**N3 live DSP record-aware recount (closes the follow-up left in
`g3-verification.md`):** the N3 `01.00.0900` live `dsp_BLLK` plaintext
(`b1b0892e…`, 244,800 B) parses as a 64-record container (43 type-1, 20
type-2, terminator) with main code 168,160 B at `0x0`, the same 1,312 B loader
(`35eb2ce4…`) at `0x73340000`, and five type-2 segments (73,280 B). Record-aware
linear decode: 84,736 code cells, 70,691 entries = 20,265 recognized + 50,426
unknown `.cells`; 1,964 calls, 1,625 branches, 120 loops, 320 returns, 668
stack ops; 358 in-code primary call/vector targets, 1,237 branch-only, 59
out-of-code, 15 vector stubs; `in-code primary` entries: 254 recognized / 103
unknown / 1 mid-linear. Full row:
[`../dsp/data/n3-dsp-record-analysis.csv`](../dsp/data/n3-dsp-record-analysis.csv).
The earlier flat-file N3 table in [`../dsp/n3-live-verification.md`](../dsp/n3-live-verification.md)
is superseded by this record-aware recount (the old table decoded record
headers and type-2 data as one flat stream).

**Still open:** exact function bodies and CFG semantics (93/361 `1400` primary
entries undecodable at the first cell after bit-14 fallback; 74 after
width-aware traversal; 8 after optimistic resync), `CFEA`/`8FEA` relation,
`8737`/`873A` exact fields, plain `top2=3` width proof, and any execution
validation. These need further SDK/ISA reversing or an external simulator/hardware
probe; they are not resolved by key or container work.

## 6. Documentation corrections made (stale claims removed)

- [`zv902-decompilation-gaps.md`](zv902-decompilation-gaps.md): replaced
  "outer-container unparsed" / "outer container unresolved" with the parsed
  `IM*H`/`+0x400` status; corrected the 1600 radio summary that mislabelled
  `bootarea.img` as not a TBIE container; linked this closeout; clarified
  `TAs/DSPF` are key-blocked rather than un-decompiled.
- [`zv902-1600-full.md`](zv902-1600-full.md) and
  [`zv902-1600-radio.md`](zv902-1600-radio.md): corrected the loader hash/layer
  statement for the three new 1600 DSP payloads; added the universal/wa030
  one-byte type-2 relation; clarified TA/DSPF/bootarea key-layer status and
  `encr_cksum` verification.
- [`../firmware/README.md`](README.md): removed the stale "`1600` missing"
  summary text and added this closeout row.
- [`../sdr/sparrow2-container-encryption.md`](../sdr/sparrow2-container-encryption.md),
  [`../root-and-security/crypto-and-containers.md`](../root-and-security/crypto-and-containers.md):
  clarified SoC/TEE/DSPF scope boundaries and correct `bootarea.img` +0x400
  parse status; updated the Sparrow2 radio encryption summary to the verified
  AES-128-CTR/zero-nonce/continuous-stream scheme.
- [`../dsp/g3-verification.md`](../dsp/g3-verification.md),
  [`../dsp/g3-segmentation.md`](../dsp/g3-segmentation.md),
  [`../dsp/g3-dsp-boundary-v2.md`](../dsp/g3-dsp-boundary-v2.md),
  [`../dsp/n3-live-verification.md`](../dsp/n3-live-verification.md) and
  [`../dsp/README.md`](../dsp/README.md): corrected loader hashes, added the
  1600 boundary/primary-v2 data and N3 record-aware closure, and flagged N3's
  old flat-file table as superseded.

## 7. Reproduction

```sh
# Keyless container integrity (no key, no device)
python3 tools/pigeon/pigeon_unpack.py verify-encrypted <container>
python3 tools/pigeon/pigeon_unpack.py verify-encrypted --json <container>

# Synthetic unit tests (no vendor data/keys)
python3 -m unittest discover -s tools/pigeon -p 'test_*.py' -v
python3 .github/scripts/check_docs.py
```

Local raw evidence remains outside the repository under
`/home/lenny/.opendji-safe/` (`g3-1600-full/analysis/`,
`g3-1600-full/radio-analysis/`, `g3-dsp-2026-12-20/`,
`zv300/gap_run/out/keysearch*`) and
`/home/lenny/Projekt/opendji-archive/artifacts/` (`fw-1400zv902/ota/`,
`root_vendor/`, `sparrow2-plaintext/`).
