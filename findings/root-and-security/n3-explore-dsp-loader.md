# N3 CEVA-X DSP — Loader, Memory Map, IPC and Coverage Gap Analysis (T16)

**Track:** T16 · **Worktree:** `research/n3-unexplored` @ `08baaed` · **Date:** 2026-12-19
**Scope:** offline archive and static analysis only. No live device access, no DSP execution, no
TX, no writes. The N3 radio die was not touched in this pass.

**Evidence labels**
- **LIVE** — recorded from the N3 unit in a read-only session (archived evidence, not re-run here).
- **REPLAY** — archived dump/log or offline re-run of recorded data.
- **STATIC** — parse/disassembly of archived binaries or data performed in this track.
- **HYPOTHESIS** — inference not directly verified.
- **EXTERNAL** — third-party SDK/RE or other-project report, not re-run by OpenDJI.

> **Worktree note.** `findings/dsp/` in this worktree predates commits `8d59a2d` and `c826cc1` in
> `~/Projekt/OpenDJI/findings/dsp/` (`n3-observations.md`, `capabilities.md`, updated `core.md`).
> This report uses the corrected type-1 numbers and true PMEM vector layout from those archived
> commits. The older raw-flat counts (`64,090` `.cells` for live `za530_lite`) included the 32-byte
> record header and type-2 data; they are not type-1 code counts.

---

## 0. Executive summary

1. **The ISA and tooling are decoded; the code/data boundary and ~59.5 % of true code cells are not.**
   The core is a CEVA-X-family VLIW DSP (scalar units + two 8×32-bit vector units; 16-bit cells,
   16-byte line reversal; `0x3CA0 = nop`). SDK `71dff17` provides assembler, disassembler, encoder
   tables, scalar simulator and 35 device-verified example programs. All 35 assemble/disassemble;
   the simulator runs 10 scalar examples (`tests/test_sdk.py` → `simulated 10 examples / OK`).
   **EXTERNAL / REPLAY**

2. **The `dsp_BLLK` payload is a typed record container, not flat PMEM.** It is a sequence of
   32-byte headers `{type, size, load_addr, 0,0,0,0,0}` + payload (`type=1` code, `type=2` data,
   `type=0` terminator). All seven N3 variants carry one shared external type-1 record at
   `0x73340000`, size `0x520` (1,312 B), SHA-256 `35eb2ce4190da3bb9ac44a7721106aeafa234e6dc8d0da6f57e501cbbf1b6bf3`.
   The same record is present in all archived G3 `zv902` variants. **STATIC**

3. **That `0x73340000` record is a real stock loader/record-copy routine, and we disassembled its
   entry path.** It sets up the vector unit, writes vendor CPM registers `0x530..0x590` and CPM
   `0x138`, reads CPM `0x250`, uses PDMA (`CPM 0x08/0x0C/0x10`, busy loop at `0x73340452`), parses
   records pointed to by `0x73200000`, and writes a value to `0x61001400`. The main PM entry calls
   it at PM `0x350`. This is a large piece of the missing loader path. **STATIC** (151 `.cells`
   remain unknown inside the record).

4. **The address conflict is mostly reconcilable; `0x20730000` is a bad old value.** **STATIC**
   - `0x73200000` = `IM*H` BLLK load/staging address (live probe after `fastboot flash` sees the
     decrypted record header there) and later the runtime RXDFE I/Q pool (`0x73200000..0x7333ffff`).
     It is not DSP PMEM.
   - `0x73340000` = stock DSP external type-1 loader record (`0x520` B), also used by AP (`im read`
     exclusive upper bound) and L1C (descriptor-list terminator). It is **not** empty in static
     maps.
   - `0x733e0000..0x733f4800` = DSP external type-2 data/zero/BSS pages and stack. Exact observed
     records begin at `0x733ef000` (4 KiB zero), then `0x733f0000..0x733f4700`/`0x733f4800`; stack
     top computed by the loader is `0x733f4ffc`. No record at exactly `0x733e0000` was found.
   - `0x20730000` appears in no local `TBLD dsp` container (123 scanned) and no branch target;
     treat as a misread of LE `0x73200000`. **STATIC / HYPOTHESIS on the misread origin**

5. **There is still no OpenDJI loader/start path for our own code on N3.** AP-side
   `dji_sdrs_agent` only drives `brload` + `fastboot flash`; LK verifies/decrypts `dsp.img` but its
   log and strings show `kick off l1c/cp/scp`, **not** `kick off dsp`. The SCP owns the `CP_DSP`
   power domain but no DSP release sequence is decoded. The SDK's G3 standalone loader at
   `0x73340000` (`modg=0x1B`, `sp=0x7EFFC`, vector setup, PDMA/DDMA, no vendor CPM `0x530..0x590`
   writes) has not been ported or tested on N3. **STATIC / EXTERNAL**

6. **L1C↔DSP IPC is only partially mapped.** `ipc.bin` at `0x61000000` contains 25 queues for most
   N3 variants, including L1C↔DSP queues `#21/#22` (endpoints `0x000b/0x010e`, `0x000e/0x010b`,
   1,024 B each). AP names (`DA_AP_2_DSP`, `LOCAL_L1C_2_DSP`, …), L1C `dsp_2_l1c`, L1C2 DSP clock
   strings and message builders (`0xc44a`, `0xc44c`, `0xc44b` per external N3 report, `0xc450`) are
   present. The N3 DSP string `MSG_L1_DSP_WIFI_DATA_CALC_REQ` is at type-2 load address `0x4c60`.
   The complete ABI, header format, dispatch table and response path are not mapped. **STATIC /
   EXTERNAL**

7. **352,387 `.cells` is exact for SDK `71dff17` on true type-1 code across the seven N3 variants.**
   592,688 code cells → 142,553 recognized entries consuming 240,301 cells → 352,387 unknown
   `.cells` (59.5 %). Live `za530_lite` alone: 50,394 unknown type-1 cells. A local conservative
   extension pass reduced the SDK `4f6afae` figure to 333,554 on code lines; it has not been re-run
   on `71dff17`. **STATIC / REPLAY**

8. **Safety flag for the “quiet” ring at `0x73340000`.** The 512 KiB window currently used by the
   AP hook starts exactly at the stock DSP external loader record (`0x73340000..0x7334051f`, every
   variant), and for `root`/`wa520`/`wa521` type-2 zero pages occupy `0x73371000..0x7338e000` /
   `0x73380000..0x7339d000`. The quiet-window probe only proves the window does not *change* at
   run time; it does not prove nothing addresses it. Overwriting `0x73340000` is an unverified
   hazard for the DSP loader. **STATIC + HYPOTHESIS**

---

## 1. Evidence base

| Evidence | Path / identifier | Label | Notes |
|---|---|---|---|
| Live N3 `dsp.img` | `/vendor/modem_firmware/sparrow2/dsp.img`; 245,408 B; SHA-256 `bcf07066…fcc748`; entry/chunk `0x73200000`; `plain_cksum 0xeb6d6606` | LIVE | Read-only pull, firmware `01.00.0900`; see `findings/dsp/n3-live-verification.md` |
| N3 live plaintext | `~/Projekt/opendji-archive/artifacts/sparrow2-plaintext/dsp_bllk.bin`; 244,800 B; SHA-256 `b1b0892e…156eda` | REPLAY | `za530_lite`; matches container checksum |
| All 7 N3 variants | `~/.opendji-safe/zv300/gap_run/plaintext/p5/{root,wa020,wa520,wa521,wa530,za530_pro,za530_lite}/dsp_BLLK.bin` | REPLAY | Live LK volatile extraction, checksums verified (`out/p5_*` in same tree) |
| G3 1400/1600 plaintext | `~/.opendji-safe/decrypted-all/g3-1400-live/dsp_BLLK.bin`; 255,040 B; SHA-256 `7d2e6990…` | REPLAY | Same hash as documented G3 `1600` FreeFPV plaintext; typed record container |
| G3 variant plaintexts | `~/.opendji-safe/decrypted-all/zv902-*/dsp_BLLK.bin` | REPLAY | 9 variant dirs; all carry the same `0x73340000` external record |
| SDK 71dff17 | `/tmp/opencode/dji_n3_g3_ceva_x_sdk` (`git rev-parse HEAD` = `71dff17`) | EXTERNAL | Also archive findings `~/Projekt/OpenDJI/findings/dsp/{n3-observations,capabilities,core,tooling}.md` |
| Newer archive findings | `~/Projekt/OpenDJI/findings/dsp/n3-observations.md`, `capabilities.md` (commits `8d59a2d`, `c826cc1`) | REPLAY/STATIC | Type-1 counts, corrected PMEM vectors, G3 silicon notes |
| N3 AP/L1C/L1C2/CP/SCP plaintext | `~/Projekt/opendji-archive/artifacts/sparrow2-plaintext/{ap_bllk,l1c_bllk,l1c_seg1,cp_bllk,scp_blm0}.bin` | STATIC | Used for literal-pool and disassembly checks |
| `ipc.bin` variants | `~/Projekt/opendji-archive/artifacts/sdr-research/sparrow2-fw/{ipc.bin,*}/ipc.bin` | STATIC | Parsed in §4 |
| AP agent | `~/Projekt/opendji-archive/artifacts/zv300-0900/decomp/dji_sdrs_agent.c` | STATIC | `sa_bootctrl_task_entry` @ `0x1342f0`, `sa_switch_multi_firmware` @ `0x1392c0` |
| AP orchestrator | `~/Projekt/opendji-archive/artifacts/zv300-0900/decomp/dji_sys.c` | STATIC | No radio-DSP loader call found; only agent reboot relay |
| `s2_fastboot.json` | `~/Projekt/opendji-archive/artifacts/zv300-0900/root/etc/s2_fastboot.json` | STATIC | Maps `modem-sparrow-dsp` → `/vendor/modem_firmware/sparrow2/dsp.img` |
| Radio LK plaintext | `~/Projekt/opendji-archive/artifacts/sparrow2-plaintext/lk_bllk.bin` (87,088 B) | STATIC | Strings + logs |
| LK stage log | `~/.opendji-safe/zv300/gap_run/logs/p5_test_stage2.log:74-81` | REPLAY | `flash:modem-sparrow-dsp` → `Verify`; no `kick off dsp`; `kick off l1c/cp` follow |
| Pre-start DSP dump | `~/.opendji-safe/zv300/gap_run/out/p5/probe_dsp/dsp_64.bin`; log `p5_probe_dsp.log:4-5` | LIVE/REPLAY | 64 B at `0x73200000` = `01 00 00 00 00 10 00 00 …` (record header) after staging `dsp` only |
| L1C DTCM snapshot | `~/Projekt/opendji-archive/artifacts/sparrow2-sdr-live/l1c_dtcm.bin`; 65,536 B; SHA-256 `5e71764f…` | LIVE/REPLAY | Contains pointer values `0x73341000` (+0x1db4), `0x61001400` (+0x7758), `0x733c6000` (+0x705c), `0x731d8000` (+0x78bc) |
| Third-party G3 DSP RE | `~/Projekt/OpenDJI/references/repos/FelipeCris/wtf-g3/docs/temas/DSP_*.md` | EXTERNAL | G3 `za530_pro`, forged-image freeze trick, XC4500 TRACE32 ISS, msg `0xc453`, `dsp_2_l1c` context |
| Third-party N3 port notes | `~/Projekt/raven-work/raven-{e,n3}/docs/{N3-PORT,CP-PORT-N3}.md` | EXTERNAL | Live N3 report of `0xc44b` DSP message and quiet-window observations |

---

## 2. What is decoded

### 2.1 ISA, core and features (**EXTERNAL device observations + STATIC tables**)

- **Core:** CEVA-X family VLIW DSP; version register `SC.mov version,rN` reads `0x4500131F`
  (source device run; we did not read it live). **EXTERNAL**
- **Execution model:** 16-bit little-endian cells; 16-byte lines execute highest-address cell
  first (`lmap(m) = (m & ~0xF) | (0xE - (m & 0xF))`); 1–4-cell instructions; bit 14 = packet
  continuation; units `SC`, `S`, `M0`, `M1`, `LS0`, `LS1`, `SQ`, `VA`, `VB`, `VM`; safe halt
  `3007`; `nop` = `3CA0`. **EXTERNAL / STATIC**
- **Memories:** program memory 256 KiB (`0x00000–0x3FFFF` byte addresses); data memory 512 KiB
  (`0x00000–0x7FFFF`); external bus via DMA. **EXTERNAL**
- **DMA:** program DMA `CPM 0x08` (external source), `0x0C` (PMEM destination), `0x10`
  (size/start, busy bit 29); data DMA `CPM 0x1C/0x20/0x24` (external/internal/control+size,
  `0x1C000000` in, `0x5C000000` out, busy bit 29). Measured ~2.3 GB/s ext→DMEM and ~3.3 GB/s
  DMEM→ext. Updated device note: poll `CPM 0x10/0x24` only after ~12 packets; `SC.in{cpm}` →
  `SC.tsts` requires distance 7 (6 NOPs). **EXTERNAL**
- **Interrupts:** vector table at PM `0`; IRQ entry PM `0x80`; `SQ.trap3` PM `0x2C0`; GIC-400
  `0x50080000` (distributor `0x50081000`, CPU interface `0x50082000`), 288 IDs, secure DSP access;
  masks through `modp`/`modpb`; `SQ.dint/eint`, `SQ.set #0x3F,imask`, `SQ.rst #0x0F,ipendt`.
  **EXTERNAL**
- **Vector units:** two units × 8 × 32-bit = 16 lanes per register; 64-byte `LS0.vlddw` /
  `LS0.vstdw`; `VB.vadd16/vsub16/vadd32/vsub32/vxor/vand/vshift`; `VA.vmpy`; packed int16
  complex multiply `VA.vmpyxp{8op,conj}` with 16 complex products per instruction and `vps0`
  shift table; vector latencies (VB→VB 3; `VA.vmpyxp`→`LS0.vstdw` 4, →`VB.vadd16/vsub16` 5).
  **EXTERNAL**
- **Pitfalls:** store saturation on after reset (`S.mov #0x1B,modg` disables); no interlocks
  (scalar 1–5 packet distances; early reads return old value or 0 for some vector forms);
  hardware loop `SQ.bkrep` runs `lci0+1` low-16-bit passes and always executes two packets after
  the body; hidden predicates on `SQ` instructions; `0x3Dxx` fetch-line crossing headers; do not
  write `CPM 0x250` low-power bits `3` without a wake source; external code fetch ~8× slower.
  **EXTERNAL**
- **Stock firmware content:** O4-style OFDM L1 PHY: PDSCH/RACH/BEACON sync, DAGC, SRS, BCH/RS,
  FFT sizes 64–8192, CP ladders; shared algorithm family with Pigeon `X450/X451`; strings
  `algo_sync_prsch_peak_search`, `AlgoSyncBinComp`, `AlgoSyncRtkBchRsSymbDet`,
  `algo_conj_len16x_in_place`, `MSG_L1_DSP_WIFI_DATA_CALC_REQ`. **STATIC**

### 2.2 Tooling and examples (**EXTERNAL + REPLAY**)

- SDK `71dff17` (`/tmp/opencode/dji_n3_g3_ceva_x_sdk`) contains `cevasm.py`, `cevadis.py`,
  `cevax/{codec,fixed,forms,layout,sim}.py`, 35 examples (17 scalar + 18 vector), and
  `tests/test_sdk.py`.
- Encoder formulas cover the scalar subset, main vector loads/stores/ALU and 79 exact one-off
  encodings (older worktree table had 85; newest archived table has 79). Unknown opcodes print as
  `.cells XXXX`.
- Simulator covers scalar operations, hardware loops and 64-byte vector loads/stores; it rejects
  other instructions (`XErr("not simulated: ...")`); 10 scalar examples are simulated in the
  self-test. No full-system or VLIW-packet cycle model.
- Updated G3-silicon notes in the newer docs (not re-run by OpenDJI): `SC.in{cpm}`→`tsts`
  distance 7; `VA.vmpyxp` latencies; post-increment→`SC.adds` distance 2; `0x3Dxx` crossing
  headers; wide vector spills require DMEM `0x0–0x7FFFF`; standalone cold-boot loader from
  `0x73340000` (see §3.3).

### 2.3 Image format and seven N3 variants (**STATIC; counts match archive n3-observations**)

Each `dsp_BLLK` begins with a 32-byte record header `{type, size, load_addr, zero…}`. For the live
`za530_lite` image:

| Item | Value |
|---|---|
| Payload | 244,800 B; SHA-256 `b1b0892e…156eda` |
| Records | 64 total = 43 type-1 (42 main + 1 external) + 20 type-2 + 1 terminator |
| Type-1 main | 168,160 B from load address `0x0` to `0x290e0` (last record `0x29000`, size `0xe0`) |
| Type-1 external | `0x73340000`, size `0x520` (1,312 B), identical in all 7 N3 + archived G3 variants |
| Type-2 data | 73,280 B: internal DMEM pages `0x0..0x1c200`, `0x7f000`; external `0x733ef000`, `0x733f0000..0x733f4800` |

Per-variant record counts and type-1 sizes (our parse; matches archived `n3-observations.md`):

| Variant | Container / plaintext B | Records (t1/t2/t0) | Type-1 main B | External record | Type-2 external pages |
|---|---:|---|---:|---|---|
| `root` | 358,784 / 358,176 | 41 / 48 / 1 | 160,640 | `0x73340000+0x520` | `0x73371000..0x7338e000` (30 zero pages), `0x733ef000..0x733f4800` |
| `wa020` | 254,976 / 254,368 | 45 / 20 / 1 | 177,856 | same | `0x733ef000..0x733f4800` |
| `wa520` | 359,616 / 359,008 | 41 / 49 / 1 | 161,408 | same | `0x73380000..0x7339d000` (30 zero pages), `0x733ef000..0x733f4800` |
| `wa521` | 359,616 / 359,008 | 41 / 49 / 1 | 161,408 | same | same as `wa520` |
| `wa530` | 255,648 / 255,040 | 45 / 20 / 1 | 178,560 | same | `0x733ef000..0x733f4800` |
| `za530_lite` | 245,408 / 244,800 | 43 / 20 / 1 | 168,160 | same | `0x733ef000..0x733f4800` |
| `za530_pro` | 245,408 / 244,800 | 43 / 20 / 1 | 168,160 | same | `0x733ef000..0x733f4800` |

Relations: `za530_pro` differs from `za530_lite` at one byte `0x2DD9C`; `wa520`/`wa521` differ at
one byte `0x2C17C`; all seven share the first `0x300` bytes. G3 archived `zv902` images also use
the typed record container (e.g. `g3-1400-live/dsp_BLLK.bin`: 255,040 B, 66 records, 45 type-1
including the same `0x73340000+0x520` external record; main type-1 178,560 B). **STATIC**

### 2.4 Disassembly coverage and the 352,387 `.cells` (**STATIC / REPLAY**)

True type-1 code only (main + external record), SDK `71dff17`, all seven N3 variants:

| Metric | Value |
|---|---:|
| Type-1 code cells | 592,688 |
| Decoded entries | 494,940 |
| Recognized instruction entries | 142,553 |
| Cells consumed by recognized instructions | 240,301 |
| Unknown `.cells` | **352,387** (59.5 %) |
| `nop` entries / raw zero cells | 37,403 / 21,440 |
| Zero decoded entries | 5,982 |
| Other recognized entries | 99,168 |
| Live `za530_lite` type-1 cells | 84,736 (84,080 main + 656 ext) |
| Live `za530_lite` unknown `.cells` | 50,394 (50,243 main + 151 ext) |

Reconciliation:
- Earlier worktree raw flat decode counted 64,090 `.cells` for `za530_lite` under SDK `4f6afae`;
  `71dff17` flat gives 64,058. The difference from 50,394 is the 32-byte record header and
  type-2 data cells being decoded as code/data, plus address shift by `+0x20`.
- An independent local extension pass (conservative bit-14 `parallel_form`, generalized `SC.in`,
  `VB.vlbf` placeholders, `SQ.modlci`, `0x3Dxx` metadata) reached 146,845 recognized entries /
  248,127 cells and 11,007 metadata cells → 333,554 `.cells` on SDK `4f6afae`; not re-run on
  `71dff17`. **REPLAY**
- Unknown `.cells` include data/constants and operand/extension cells, not only unknown opcode
  heads; `.cells` is an encoding-coverage upper bound, not a count of unknown instructions.

### 2.5 Corrected true-PMEM layout (**STATIC / REPLAY**)

Unpacking the type-1 main records to PMEM `0` shifts the raw-file listing by `+0x20`:

- 14 vector stubs at PM `0x0, 0x20, 0x40, 0x60, 0x80, 0xC0, 0x100, 0x140, 0x180, 0x1C0, 0x200,
  0x240, 0x280, 0x2C0`; self-branch placeholders at `0x20, 0xC0, 0x100, 0x1C0, 0x2C0`.
- Reset `0x0` → `SQ.brr{t,ext} 0x2D0`; IRQ `0x80` → `SQ.brr{t,ext} 0x6484` (decoded entry start
  `LS0.push lr`); `SQ.trap3` slot `0x2C0` is a self-branch (`SQ.brr{t} 0x2C0`), not zero.
- Non-self stub targets: `0x2D0, 0x5E4, 0x5E8, 0x6484, 0x68A6, 0x68AA, 0x5EC, 0x618, 0x644`.
- Early entry (true PM): `0x2E4 SQ.brr{t,ext} 0x322,?prg0`; `0x2EC S.mov{u} #0x7FC,a4`;
  `0x2F4 S.mov #0x733F4800,a2`; `0x2FC M0.add a4,a2,a4`; `0x306 SC.mov a4,sp`;
  calls `0x486E`, `0x733403C2`, `0x4684`, `0x4726`; then local stack `0x7EFFC` and calls
  `0xACB4`, `0x73340000`.
- Re-encode check in archived observations: 18 entries in PM `0x2E0–0x33E` round-trip
  byte-identically.

---

## 3. Loader and boot path

### 3.1 AP/host-side loaders (**STATIC / LIVE log**)

| Layer | Finding | Evidence |
|---|---|---|
| `dji_sdrs_agent` | Owns reset GPIO and bootctrl. `sa_bootctrl_task_entry` (`0x1342f0`) waits for USB PID `0x0040` (BootROM) or `0xd00d` (LK), runs `brload <bootarea> -B ... [-P ...]` then `fastboot flash %s %s -B ... -T ...` for each `fastboot` array entry in `s2_fastboot.json`; creates `/dev/.pigeon_bringup_done`. `sa_reset_modem` (`0x133240`, 11 ms pulse) resets the die; `sa_switch_multi_firmware` (`0x1392c0`) relinks variant files under `/vendor/modem_firmware/sparrow2/<variant>/` according to `pigeon_current_type`. | `dji_sdrs_agent.c:17845-18100`, `:17250`, `:21137`; `s2_fastboot.json` |
| `s2_fastboot.json` | Contains `{"gpt":"modem-sparrow-dsp","image":"/vendor/modem_firmware/sparrow2/dsp.img"}` between `ipc` and `l1c`; 12-image order: pub_key, scp, info, amt, pwr, cpnvram, rfnvram, ipc, dsp, l1c, cp, ap. | `root/etc/s2_fastboot.json` |
| `dji_sys` | No radio-DSP image load or DSP start call found. It handles USB gadget/power/shutdown and sends `0x00/0x0B` power-off relay logs to `sdrs_agent`; its `check_dsp_reboot_happen` string runs a log grep over `/blackbox/flight*/dji_dsp` (exception logging, not a Sparrow2 DSP loader). | `dji_sys.c` around lines 57620–57680 and 83243 |
| Radio LK | `lk_bllk.bin` contains `modem-sparrow-dsp` and `kick off cp...`, `kick off l1c...`, `kick off scp...`, but **no `kick off dsp`**. In `p5_test_stage2.log:74-81`, `flash:modem-sparrow-dsp` logs `Begin verify image:dsp` / `Verify...` and proceeds directly to `modem-sparrow-l1c`; L1C then logs `kick off l1c...` and CP logs `kick off cp...`. | `lk_bllk.bin` strings; `p5_test_stage2.log:74-81` |
| Pre-start memory | After staging `dsp` only (no `l1c`/`cp`/`ap`), a live 64-byte dump at `0x73200000` is `0100000000100000…` — the decrypted record header. This confirms `@0x73200000` is the LK staging/loading location before the DSP runs. | `probe_dsp/dsp_64.bin`; `p5_probe_dsp.log:4-5` |
| SCP | Cortex-M0-class SCP at SRAM `0x5FFEC000`; power-domain console (`pd_get/pd_set/pd_list/reset`, `readl/writel`) and entity list includes `CP_DSP`, `MODEM_SUBSYS`, `CP_VIRTUAL`. Candidate owner of DSP power/reset release, but no DSP start sequence is decoded. | `findings/sdr/sparrow2-scp-firmware.md`; `scp_blm0.bin` strings `0x9c2c–0x9c44` |

**Conclusion:** `dji_sdrs_agent`/LK form a verified *image staging/decryption* chain ending at
`0x73200000`, but the *core start/kickoff* step and any DSP-side reset release are not present in
the AP-visible code path. **STATIC**

### 3.2 Stock DSP external record at `0x73340000` (**STATIC**)

All seven N3 variants and all archived G3 `zv902` variants contain the identical type-1 external
record at load address `0x73340000`, size `0x520`, SHA-256
`35eb2ce4190da3bb9ac44a7721106aeafa234e6dc8d0da6f57e501cbbf1b6bf3`. Disassembling it with SDK
`71dff17` (base `0x73340000`; 656 cells, 442 decoded entries, 291 recognized entries consuming 505
cells, 151 unknown `.cells`) yields:

| Address | Instruction / effect (SDK decode) | Interpretation |
|---|---|---|
| `0x73340000` | `S.mov{u} #0x7FC,a4` | `0x7FC` |
| `0x73340008` | `S.mov #0x733F4800,a2` | external data/stack top region |
| `0x73340010` | `M0.add a4,a2,a4` | `a4 = 0x733F4FFC` |
| `0x7334001a` | `SC.mov a4,sp` | stack pointer = `0x733F4FFC` (external memory, not local DMEM) |
| `0x7334001e` | `SQ.callr{t,ext} 0x733403C2` | vector/CPM init routine |
| `0x73340026` | `SQ.callr{t,ext} 0x7334033C` | calls main PM `0x46CC` and stores result at `0x61001400` |
| `0x7334002e` | `SQ.brr{t,ext} 0x2D0` | branch back to PM entry area (`0x2D0` has unknown `.cells`) |
| `0x733403c2` | `LS0.push lr`; `SC.lbf #0x1,vux`; `stride0=0x0C`; `stride1=0`; `VB.vlbf #0xF,vsatmod`; `vrndx=0`; `vrndv=0`; `SC.out cpm r7,(0x138)` | vector setup; clears CPM `0x138`; calls `0x73340474` and `0x733404DC`; returns |
| `0x7334042c` | writes `CPM 0x0C` (dest), `CPM 0x08` (external source), `CPM 0x10` (size/start) | program-memory DMA loader |
| `0x73340452` | `SC.in{cpm} (0x10),g1`; NOPs; `SC.tsts{bit} g1,#0x1D,prs0`; branch loop | PMEM DMA busy poll (bit 29) |
| `0x73340474` | writes vendor CPM: `0x590=0`, `0x580=0`, `0x570=0`, `0x560=0`, `0x550=0x40`, `0x540=0x022F0020`, `0x530=0x011F0000` | platform/CPM setup (vendor registers; SDK standalone loader avoids these) |
| `0x733404dc` | `SC.in{cpm} (0x250),r0` | power/core-status read |
| `0x73340060` | `SC.mov #0x73200000,r4`; loads first two words at `[r4]`, `[r4+4]`; branches on zero tests | reads record table at `0x73200000` |
| `0x73340168`, `0x73340258`, `0x733402dc` | `SQ.bkrep` loops of `LS0.ld{dw,u} (r?)+,aN` / `LS0.st{dw} aN,(r?)+` | record/data copy loops |
| `0x7334033c` | `SC.mov #0x61001400,r4`; calls `0x73340040` (returns `0x73340000` in a0) and PM `0x46CC`; `LS0.st{dw} a0,(r4)` | writes a value into `0x61001400` |

**Reading (HYPOTHESIS where the 151 unknown cells obscure control flow):** this record is the
stock external loader/record-copy routine. It is called from PM `0x350` after early init; it sets
its own external stack, initializes the vector unit and vendor CPM registers, and consumes the
typed records at `0x73200000` using PDMA/DDMA. The exact record type dispatch and copy loops
cannot be fully proven until the 151 unknown cells are decoded.

**Important contrast:** the SDK's G3 standalone loader note says a loader at external
`0x73340000` sets `modg=0x1B`, `sp=0x7EFFC`, initializes vectors and loads PMEM/DMEM via
PDMA/DDMA **without any vendor CPM `0x530..0x590` writes**. The stock record above uses
`sp=0x733F4FFC` and does write `0x530..0x590`. This strongly suggests the SDK loader is a
replacement/drop-in at the same external slot (`0x73340000`) rather than the stock vendor loader.
**EXTERNAL + HYPOTHESIS**

### 3.3 G3 cold-boot sequence — not ported/verified on N3 (**EXTERNAL**)

- SDK `71dff17` `docs/CORE.md` (newer archive copy) adds a G3-silicon note: cold DSP boot from
  external `0x73340000` with `modg=0x1B`, `sp=0x7EFFC`, vector setup and PDMA/DDMA section loading
  runs cleanly without vendor CPM `0x530..0x590` writes. The loader source is not in the SDK repo.
- No such sequence has been run by OpenDJI on N3; the N3 `findings/dsp/n3-observations.md` records
  this explicitly as open. There is no live N3 result proving execution.
- Third-party G3 work (`wtf-g3`) reports an offline TRACE32 CEVA-XC4500 ISS for the G3 plaintext,
  and on-hardware G3 testing via an LK RAM signature-bypass + forged `dsp.img` freeze trick. That
  is G3-only, volatile, outside OpenDJI's evidence base, and involves bypassing verification; do
  not treat it as an N3 loader path. **EXTERNAL (not used here)**

### 3.4 Address-map conflict reconciliation (**STATIC + HYPOTHESIS**)

| Address | Observed use | Evidence / status |
|---|---|---|
| `0x20730000` | Not present in containers; old note | All 7 N3 containers and 123 local `TBLD dsp` containers carry `entry=BLLK load=0x73200000`; no branch target lands at `0x20730000`. Discard as a LE/u64 entry misread. **STATIC** |
| `0x73200000` | `IM*H` BLLK load address; decrypted record table at staging; runtime RXDFE I/Q pool (`0x73200000..0x7333ffff`); shared record pointer for stock loader | Live probe after `fastboot flash dsp` sees `0100…`; AP `im read` bounds `[0x73200000, 0x73340000)` at raw `0x30a34`/literals `0x30a78/0x30a7c`, duplicated at `0x30afc/0x30b3c`; L1C pool descriptors use `0x73200000` (`raw 0x16c08/0x16fd4`) and `0x73280000` (`raw 0x16c0c/0x16fd8`); L1C list loop loads `0x73200000` (`raw 0x1b3bc`). **LIVE / STATIC** |
| `0x73340000` | Stock external type-1 loader record `0x520` B at every variant; AP `im read` exclusive upper bound and L1C descriptor-list terminator (`0x73340000`, raw `0x1b3c0`); not free memory | **STATIC** |
| `0x73340000..0x733bffff` | AP-hook “quiet ring” window | Contains at least `0x73340000..0x7334051f` loader code; `root` adds 30 zero `type-2` pages at `0x73371000..0x7338e000`; `wa520`/`wa521` at `0x73380000..0x7339d000`. The quiet probe found 0 changed bytes, but that does not prove unaddressed. **STATIC + HYPOTHESIS** |
| `0x733ef000..0x733f47ff` | DSP external type-2 pages: `0x733ef000` zero 4 KiB; `0x733f0000` variant-specific 4 KiB; `0x733f1000` zero; `0x733f2000` shared nonzero; `0x733f3000` shared nonzero; `0x733f4000` zero 2 KiB | **STATIC** |
| `0x733f4ffc` | Stock external loader stack top (`0x733f4800 + 0x7fc`); main PM entry also temporarily sets `sp=0x733f4ffc` before resetting to local DMEM `0x7effc` | **STATIC** |
| `0x733e0000` | No exact type-2 record found; earliest external data record is `0x733ef000`. Existing notes' `0x733e0000..0x733f4800` is a range approximation; refine to `0x733ef000..0x733f47ff` + stack top `0x733f4ffc` | **STATIC** |

Residual open map questions: how the first stage loads PM `0x0..0x1000` and the `0x73340000`
record before the DSP starts; whether the DSP fetches/executes `0x73340000` directly over the
external bus; exact chip-level mapping of external bus addresses to DSP program/data spaces; and
whether the stock loader is used after boot.

---

## 4. L1C↔DSP IPC and ABI

### 4.1 `ipc.bin` tables (**STATIC**)

`ipc.bin` (`SDRH` module id `0x1e`, base address `0x61000000`) payload starts with
`magic 0xdeadbeef`, `u8 version=1`, `u8 count`, then `count` × 20-byte records:

```
{u8 attr_lo, u8 attr_hi, u8 id, u8 flags, u32 depth, u32 item_bytes, u16 dst_ep, u16 src_ep, u32 reserved}
```

Observed counts: `root`, `za530_lite`, `za530_pro`, `wa520`, `wa521` = 864 B / 25 records;
`wa020` = 608 B / 25 records; `wa530` = 816 B / 35 records. The L1C↔DSP and AP↔DSP queues are
identical across all variants:

| Queue | Attr | id | flags | depth | item B | dst_ep | src_ep | Pair |
|---|---|---:|---:|---:|---:|---|---|---|
| `#17` | `0x6000` | `0x11` | 3 | 1 | 1024 | `0x0104` | `0x000c` | AP↔DSP |
| `#18` | `0x0060` | `0x12` | 2 | 1 | 64 | `0x000c` | `0x0104` | AP↔DSP |
| `#21` | `0x6040` | `0x15` | 2 | 1 | 1024 | `0x000b` | `0x010e` | L1C↔DSP |
| `#22` | `0x4060` | `0x16` | 3 | 1 | 1024 | `0x000e` | `0x010b` | L1C↔DSP |

Other queues cover AP↔CP, AP↔L1C, CP↔L1C. The `flags`/endpoint semantics and message header
format are not decoded. Note `wa530` has 10 extra records; `wa020` has a trimmed file; do not
assume one universal queue count across variants.

### 4.2 Named channels and message builders (**STATIC / EXTERNAL**)

- **AP IPC names** (file offsets in `ap_bllk.bin`, load base `0x400`): `LOCAL_DSP_2_L1C`
  `0x4b698`, `LOCAL_L1C_2_DSP` `0x4b874`, `DA_AP_2_DSP` `0x4b884`, `DA_AP_F_DSP` `0x4b890`,
  `DspErr` `0x4ba74`, `DAFDSP` `0x4c178`. These are the AP-side names for queues/routes to the
  DSP; no callable DSP command is decoded from them in this pass.
- **L1C**: contains `dsp_2_l1c` at raw `0x4c384` (next to `cp_2_l1c`, `txbrp*_int0`, `txdfe_int0`,
  `rxdfe_int`), and interrupt-controller code `0x5200c000` references.
- **L1C2 overlay**:
  - strings `dsp_clk adjust start!`, `dsp_clk adjust end!`, `dsp_pll already lock!` at raw
    `0xeb7c`, `0xeb94`, `0xebb0`;
  - strings `to DSP PUSCH,%d, %d, %d` at raw `0x3abf7` and `to DSP PRSCH,%d, %d, %d` at `0x3ac14`
    (VAs `0x73052bf7`, `0x73052c14`);
  - message builder at VA `0x730528ba` (raw `0x3a8ba`) writes constants `0xc44a`/`0xc44c`;
    another builder at `0x73052adc` writes `0xc44b`; `0x73052d2c` writes `0xc450`; records are
    sent through `bl 0x7305bbf8` (site `0x73052e1e`). **STATIC**
  - External N3 live report (`raven-work/raven-e/docs/N3-PORT.md:515-530`) identifies `0xc44b`
    as an Eagle DSP RX-config IPC built at `0x730528ba`, sent at `0x73052e1e`, carrying SFN/field
    data at offsets `+0x1a/+0x40/+0x44/+0x4c`; dropping it or sending 1-in-8 makes the DSP assert
    and it requires monotonic SFN fields. This is currently the only L1C↔DSP message with
    external live behavioural evidence. **EXTERNAL**
- **DSP side**: type-2 data at load address `0x4c60` (raw `0x2d440` in `dsp_bllk.bin`) contains
  `Receive MSG_L1_DSP_WIFI_DATA_CALC_REQ: u8_beacon_type = %d, u32_uav_phy_id = %d,
  u32_timestamp = %d, u16_payload_len_byte = %d`. **STATIC**
  - External G3 RE (`wtf-g3/docs/temas/DSP_RX_DISASM.md` §§4,7-8) maps the G3 message ID
    `0xc453 = MSG_L1_DSP_WIFI_DATA_CALC_REQ`, payload struct
    `{u8 beacon_type, u32 uav_phy_id, u32 timestamp, u16 payload_len_byte}`, handler candidate at
    PM `0x29daa` (with data copy/result paths and references to `0x73200000` in branches). N3
    handler address and dispatch are not yet located. **EXTERNAL**

### 4.3 What is still open in the ABI (**HYPOTHESIS**)

- Mapping of queue IDs/endpoints to named channels, and whether L1C uses `#21/#22` directly or
  through a wrapper.
- Wire record format at `0x61000000` / shared memory: header size, message ID location, sequence/ACK
  fields, ring pointers, and how `flags=2/3` affects direction/ownership.
- Complete message ID table (N3 DSP contains many `0xc4xx`/similar constants; only a handful of
  L1C2 builder IDs are identified).
- N3 DSP entry/handler for `MSG_L1_DSP_WIFI_DATA_CALC_REQ` and response path; whether the DSP
  writes output back to `0x73200000`/shared RAM or via a queue.
- A safe way to ask the stock DSP (through L1C or AP IPC) to run an existing routine without
  corrupting the O4 state machine. No callable interface exists yet.

---

## 5. Platform clock, DMA and reset map

### 5.1 Verified/decoded parts

| Block / register | Evidence | Status |
|---|---|---|
| DSP program DMA `CPM 0x08/0x0C/0x10`; data DMA `CPM 0x1C/0x20/0x24` | SDK `core.md`; stock loader disassembly at `0x7334042c`/`0x73340452` | **EXTERNAL + STATIC** |
| DSP vendor CPM writes `0x530=0x011F0000`, `0x540=0x022F0020`, `0x550=0x40`, `0x560..0x590=0`, `0x138=0`, read `0x250` | Stock external loader `0x73340474`, `0x733403f6-0x733403fe`, `0x733404dc` | **STATIC**; semantics unknown |
| GIC-400 `0x50080000` (dist `0x50081000`, CPU `0x50082000`) | SDK `core.md`; external device test | **EXTERNAL** |
| L1C2 clock register `0x40004028` | L1C2 function at VA `0x73037760` (raw `0x1f760`): loads `0x40004028` (literal raw `0x1fb1c`), sets bit 24, polls bit 31 up to `0x2710` loops; same image has `dsp_clk adjust start/end` and `dsp_pll already lock` strings | **STATIC**; likely CRG/PLL control/status (**HYPOTHESIS**) |
| `0x40004020` labelled `CRG_DSP_PLL` | `sdr/s2_live_bringup.py` live probe list (read-only over USB agent); not re-run here | **STATIC local source / archived probe list**; relation to `0x40004028` open |
| AP CRG literals `0x4000403c/40/44/48/4c`, `0x40004160`, `0x40009000/0x4000900c` | AP literal-pool scan: loaded at raw offsets `0x2db46/0x2dad2/0x2dbba/0x2d9d2/0x2d976`, `0x2dc54`, `0x27744`/`0x2d2fc` | **STATIC**; exact functions/fields not decoded |
| Core reset/handshake `0x50013000` | L1C literal raw `0x1b3b8` loaded at `0x7101b2f0` and written `+0x18/+0x1c` in list-processing function raw `0x1b2e8`; AP loads `0x50013048/4c/150/154` at raw `0x2c43c..0x2c450`; L1C2 uses `0x50013000` at 14 sites | **STATIC**; archive notes call it core-reset handshake |
| AP doorbell/block `0x40001000` | AP literal loaded at raw `0x314cc/0x314e0`; `sparrow2-firmware-map.md` §2 lists offsets `+0x64/+0x7c/+0x3c0` | **STATIC/archived** |
| L1C interrupt controller `0x5200C000`; L1C/RXDFE DMA `0x50020000`, TXDMA `0x52081000` | `sparrow2-firmware-map.md`; separate from DSP CPM DMA | **STATIC** |
| Shared bootstrap location `0x61001400` | Stock loader `0x73340346` writes result of PM `0x46CC` there; live L1C DTCM snapshot has `0x61001400` at offset `0x7758`; `ipc.bin` base is `0x61000000` | **STATIC + LIVE/REPLAY**; role open (**HYPOTHESIS**: IPC/bootstrap mailbox) |

### 5.2 Missing

- Full platform clock tree for the DSP core (source, dividers, PLL lock bits, gating, reset
  release/deassert order). Only pointer-sized clues exist: `0x40004028` bit 24/31, `0x40004020`
  probe label, AP CRG literals, L1C2 `dsp_clk` strings.
- Exact meaning of vendor CPM `0x530..0x590` writes and `0x138`/`0x250` accesses in the stock
  loader; whether they are clock, reset, DMA route, or power controls.
- Core reset/kickoff path: how the DSP start is triggered after LK staging; whether SCP `CP_DSP`
  power-domain on/reset is required; how to read/write DSP PMEM/DMEM from outside.
- DMA path from host/AP to DSP PMEM/DMEM (if any); only DSP-internal PDMA/DDMA and shared
  external bus addresses are known. No safe host-driven DMA to DSP PMEM is mapped.

---

## 6. Gap register

| ID | Gap | What is known (label) | What is missing / why it matters | Closeable statically? | Needs live radio die? |
|---|---|---|---|---|---|
| G1 | No loader/start path for own code on N3 | LK decrypts/stages `dsp.img` at `0x73200000`; AP agent drives fastboot; stock external loader at `0x73340000` disassembled; SCP has `CP_DSP` domain | Core kickoff/reset release; how to inject own record table or code without breaking signature/decryption; loader 151 unknown cells | Partly: finish loader decode, SCP/L1C/LK strings/CFG, xrefs | Yes, to test any start path |
| G2 | G3 cold-boot sequence not ported | SDK external note: G3 loader at `0x73340000` uses `modg=0x1B`, `sp=0x7EFFC`, vector init, PDMA/DDMA, no vendor `0x530..0x590` writes | Implement/verify equivalent on N3; confirm N3 silicon tolerates it; no N3 execution evidence | No (external device note only) | Yes, on isolated radio die with recovery |
| G3 | Address map conflict `0x73200000` / `0x73340000` / `0x733e0000` | `0x73200000` staging + IQ pool; `0x73340000` external loader record; `0x733ef000..0x733f4800` type-2 + stack `0x733f4ffc`; `0x20730000` invalid | Exact first-stage load/start sequence; external-bus vs core-space translation; whether loader is used after boot; ring/loader overlap | Mostly yes (static record/loader analysis and variant map) | Confirmation of load/execution and safe ring overlap |
| G4 | L1C↔DSP IPC/ABI unmapped | 25-entry `ipc.bin`; L1C↔DSP queues `#21/#22`; names `dsp_2_l1c`, AP DSP route names; L1C2 builders `0xc44a/c44c/c450` and `0xc44b` (external live); DSP string `MSG_L1_DSP_WIFI_DATA_CALC_REQ` at load `0x4c60` | Queue semantics, record format, complete message ID map, N3 DSP dispatch handler/response, callable interface | Yes for static dispatch/ABI (using aligned decoder and G3 clues) | Live confirmation/tracing of messages if needed |
| G5 | 352,387 `.cells` unknown | 592,688 type-1 cells; 142,553 recognized entries; 352,387 unknown; local extension 333,554 on 4f6afae; 10 scalar examples simulated | Unknown opcode heads + operand/extension cells; code/data boundary; vector predication, some loads/stores, `VA.vmpy` latency, `vcmp`, etc. | Yes: resync, function-entry decode, extend tables; TRACE32/ISS external optional | No for decoding; live only for new silicon tests |
| G6 | Platform clock/DMA/reset map missing | DSP PDMA/DDMA known; vendor CPM writes known; L1C2 `0x40004028` bit24/31; AP CRG literals; core-reset `0x50013000`; GIC `0x50080000`; `0x61001400` pointer | Register field semantics, reset/kickoff sequence, clock/PLL source, DSP reset ownership, host↔DSP DMA/access route | Partly: decode functions around known literals + SCP/L1C/L1C2 strings | Read-only register probes via radio side |
| G7 | Tooling/coverage limits | SDK assembler/disassembler/scalar simulator works; 35 examples; tests pass | No full VLIW/vector simulator, no cycle counter; Ghidra lacks processor; operand precision for 32/48-bit forms | Partly: extend local decoder/resync; external TRACE32/XC4500 ISS offline | Not for coverage; yes for silicon latency |

---

## 7. Static analysis that can be done now (no hardware)

Prioritized for the CEVA-X loader/IPC track:

1. **P0 — Finish the `0x73340000` loader decode and annotate its functions.** Decode the 151
   unknown cells; identify the record-loop dispatch and copy routines at `0x73340060`,
   `0x73340168`, `0x73340258`, `0x733402dc`; clarify `0x7334033c`/`0x46cc` and the write to
   `0x61001400`; map PM `0x2d0` entry and `0x2e4–0x358` early init. This turns the stock loader
   from a hint into a concrete record/loader spec.
2. **P0 — Reconcile the memory map and ring overlap in documentation/code follow-up.** Record
   the exact `0x73200000` / `0x73340000` / `0x733ef000..0x733f47ff` map, retire `0x20730000`, and
   flag that the AP hook's `0x73340000` ring overwrites the stock loader record (and variant
   type-2 pages for `root`/`wa520`/`wa521`). Statically check all references to `0x73340000`
   code after boot; propose starting the ring at `0x73341000` or another verified-free range.
   (No shared files edited in T16.)
3. **P0 — Map the L1C/L1C2↔DSP ABI statically.** Correlate `ipc.bin` records (`#17/#18/#21/#22`)
   with AP channel-name tables, L1C `dsp_2_l1c`, L1C2 message builders (`0x730528ba`,
   `0x73052adc`, `0x73052e1e`), and N3 DSP string `MSG_L1_DSP_WIFI_DATA_CALC_REQ` at load `0x4c60`.
   Decode N3 DSP function entries around `0x4c60`/message-dispatch by aligning from vector/call
   targets; use external G3 `0xc453` handler result only as a hypothesis.
4. **P0 — Improve `.cells` coverage on SDK `71dff17`.** Start decode from true-PMEM vector entries
   and `SQ.call`/`SQ.brr` targets; resynchronize variable-length VLIW packets; port/re-run the
   local conservative extension pass against `71dff17`; classify type-1 code vs type-2 data and
   unknown cells. Target the loader record first, then the `MSG_*`/FFT/sync handler regions.
5. **P1 — Decode the platform clock/reset clues.** Fully disassemble L1C2 function at VA
   `0x73037760` (raw `0x1f760`), find the callers/sites for `dsp_clk adjust`/`dsp_pll already lock`
   strings, and decode AP code around CRG literal sites (`0x2d9xx..0x2dcxx`) plus L1C/AP/L1C2
   `0x50013000` accessors. Cross-reference SCP `CP_DSP` power-domain code. Produce a table of
   register address, bit operations and inferred field, marking unverified fields.
6. **P1 — Verify variant/type-2 maps and G3↔N3 deltas.** Assert the shared `0x73340000` record
   hash, per-variant record/load-address tables, and the G3/N3 first-difference facts; check
   whether any G3-only type-2 records or offsets clarify the N3 map. No live G2 Pigeon test.
7. **P2 — Documentation refresh (separate change).** Update `findings/dsp/n3-live-verification.md`
   / `README.md` / `tooling.md` (old raw `+0x20` vector layout, 85 vs 79 encodings, raw `.cells`
   totals) and `findings/sdr/m7-dcache.md` quiet-window wording (loader overlap).

Reproduction aids used here (read-only, in-memory; no files written):
- Parse record container: `struct.unpack_from("<III", b, off)` loop until `type==0`.
- Disassemble external record: `cevax.disassemble(cells, base=0x73340000, show_nops=True)` with
  `/tmp/opencode/dji_n3_g3_ceva_x_sdk`.
- Literal-pool scans: Thumb-2 `LDR Rd,[pc,#imm]` / `LDR.W Rd,[pc,#imm12]` decoder (as in
  `sdr/tools/shareram_refs.py`) on `ap_bllk.bin`, `l1c_bllk.bin`, `l1c_seg1.bin`.
- IPC parse: `deadbeef` magic at `0x50`; `u8 ver=1`, `u8 count`; 20-byte records from `0x58`.

---

## 8. What requires live radio-die access

Radio-die access here means the volatile BootROM/LK window reached through the N3 AP (stop
`dji_sdrs_agent`, `gpio0` pulse, `brload`, LK console/`fastboot`), or a running radio-side
core/console. None of these is an AP-only read-only ADB operation, and all state-changing steps
need explicit operator approval and a recovery plan.

1. **Confirm how/when the stock loader at `0x73340000` is loaded and executed.** Requires reading
   memory at `0x73340000` / PM `0x0` before and after DSP start, and seeing whether the core
   starts or is already running; possible via LK console memory reads or an AP/L1C hook.
2. **Confirm the first-stage bootstrap of the record table at `0x73200000` and the role of
   `0x61001400`.** Requires observing timing/bus state across `fastboot flash dsp` and boot, or
   instrumenting a radio core; static analysis can only infer.
3. **Test the G3 cold-boot loader sequence on N3 silicon.** Needs a way to place a standalone
   loader at `0x73340000` and release/start the DSP core; requires volatile LK path and possibly a
   signature-bypass step (outside this track; not to be run without explicit approval).
4. **Read DSP `version` (`0x4500131F`), measure G3-silicon latencies and validate vector/packet
   behaviour on N3.** Requires executing code on the DSP; no AP-only path; not done here.
5. **Read/confirm platform clock, reset and power-domain registers.** Read-only `readl` on SCP
   console or L1C/AP probe of CRG `0x40004020/28`, AP CRG literals, and `0x50013000` block would
   validate static field interpretations; writes must not be attempted without a recovered
   power/reset sequence.
6. **Capture L1C↔DSP IPC traffic / L1C DTCM state.** Only one live DTCM snapshot exists; live
   read-only snapshots or instrumentation of L1C/L1C2 would confirm queue use, message IDs and
   response format. No AP-only route to DSP internals.
7. **Any actual execution of our own code or forged `dsp.img`.** Requires the radio LK path and
   signature/decryption handling; explicitly out of scope for T16 and unsafe without a dedicated
   authorized bench procedure.

Simple AP-side read-only ADB can still pull `/vendor/modem_firmware/sparrow2/*`, properties and
logs, but cannot observe or change DSP loader/core state.

---

## 9. Safe test plan

### 9.1 This track (offline only; completed/no hardware)

- Do not run DSP instructions, do not write DSP PMEM/DMEM, do not send RF/TX, do not change
  `/vendor`, NVRAM, partitions or device state.
- Static checks that can be rerun freely:
  - Parse all seven N3 `dsp_BLLK.bin` record containers; assert counts, type-1 sizes, load
    addresses, terminator, and shared external-record hash `35eb2ce4190da3bb…`.
  - Disassemble true type-1 main and external records with SDK `71dff17`; assert the corrected
    vector table at PM `0x0..0x2C0`, reset `0x0→0x2D0`, IRQ `0x80→0x6484`, and the early-entry
    instructions through PM `0x358`.
  - Assert the 352,387 `.cells` arithmetic from true type-1 cells (592,688 − 240,301) and record
    per-variant counts.
  - Parse `ipc.bin` from all seven archived variants; assert `#17/#18/#21/#22` fields match the
    table in §4.1; decode AP/L1C/L1C2 literal-pool sites listed in §§3–5.
  - Run SDK self-test separately: `python3 tests/test_sdk.py` expects `simulated 10 examples / OK`.
  - No writes to repo files other than this report; no `git commit`.

### 9.2 If a future authorized live read-only pass is approved

- Use the existing N3 AP root preflight/read-only methods; prefer archived live pulls first.
- For any radio-side probe, use an isolated unit, confirm `adb` recovery and stock restore
  (`setprop dji.sdrs_agent_service 1`; power-cycle fallback), record stock hashes before/after.
- First probes should be read-only: L1C DTCM/diagnostic memory dumps, read-only `readl` of
  `0x40004020/0x40004028`, L1C/AP reset status registers, and a pre/post DSP staging dump at
  `0x73200000`/`0x73340000` via LK console (`dw`/`hexdump` only, no writes).
- Do not stop `dji_sdrs_agent` or pulse `gpio0` unless the operator explicitly authorizes the
  volatile LK bring-up and recovery sequence. Do not write OTP/partition/`/system`/`/vendor`.
- No TX and no RF emission checks in this DSP track.

### 9.3 Future execution test (not authorized here; outline only)

If a loader path is ever approved for an isolated N3 unit, the minimum safe first test is:
1. stock image backup + recovery rehearsal;
2. volatile LK staging only, no flash/OTP;
3. first payload a `halt`/branch-to-self marker in otherwise unused padding (e.g. beyond the
   loader's used area), with no RF/TX commands;
4. read back DMEM/PMEM via the external bus or LK/M7 to verify the marker;
5. abort on any USB/agent failure and power-cycle; never test TX or arbitrary clock/reset writes
   first.

---

## 10. Quick reference: files and addresses

- **Live N3 plaintext / container:** `~/Projekt/opendji-archive/artifacts/sparrow2-plaintext/dsp_bllk.bin`; `dsp.img` entry/chunk `0x73200000`; record header at file offset `0x0`, external record header at `0x29620` (load address field `0x73340000`).
- **External loader record:** load `0x73340000`, size `0x520`, raw file offset `0x29620` in `za530_lite`; entry `0x73340000`; vector init `0x733403c2`; CPM init `0x73340474`; PDMA start `0x7334042c`; PDMA poll `0x73340452`; CPM status read `0x733404dc`; record pointer `0x73340060`; `0x61001400` write `0x733403a2`.
- **Main PM early entry:** `0x2d0`; `0x2e4` branch; stack `0x733f4ffc` vs local `0x7effc`; calls `0x312` (`0x733403c2`) and `0x350` (`0x73340000`).
- **AP hook ring:** `0x73340000..0x733bffff`; overlaps loader `0x73340000..0x7334051f`; variant type-2 zero pages at `0x73371000..0x7338e000` (`root`) and `0x73380000..0x7339d000` (`wa520`/`wa521`).
- **IPC queues:** `ipc.bin` at `0x61000000`; `#17/#18` AP↔DSP, `#21/#22` L1C↔DSP; L1C `dsp_2_l1c` raw `0x4c384`; L1C2 builders VA `0x730528ba`/`0x73052adc`/`0x73052e1e`; DSP string `MSG_L1_DSP_WIFI_DATA_CALC_REQ` type-2 load `0x4c60` (raw `0x2d440`).
- **Clock/reset clues:** L1C2 `0x40004028` function raw `0x1f760` (VA `0x73037760`), literal raw `0x1fb1c`; live probe label `CRG_DSP_PLL 0x40004020`; core reset `0x50013000`; AP CRG literals `0x4000403c/40/44/48/4c`; DSP vendor CPM `0x530..0x590`.
- **Coverage:** true type-1 across 7 N3 variants: 592,688 cells; 240,301 consumed; **352,387 `.cells`**; live `za530_lite` 50,394 unknown; local extension 333,554 on `4f6afae`.
