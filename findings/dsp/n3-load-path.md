# N3 CEVA-X DSP — load path for our own code (offline plan)

**Scope:** how code of our own could get into the Sparrow2 DSP on the Goggles N3
(`zv300`, `fw 01.00.0900`, variant `za530_lite`) and be started, built only from artifacts
we can read: the seven N3 `dsp.img` plaintexts, the six radio images (`lk`, `ap`, `cp`,
`l1c`, `scp`, `dsp`), the `IM*H` container metadata and the reference CEVA-X SDK.
**No device access in this pass.** Every device step below is marked ⏳ EJ KÖRT.

Evidence key: **[measured]** = a byte offset, hash, count or decode we reproduced from a
file in this repository's archive and can be re-run with the commands in
[§7](#7-offline-verification-measured) · **[inference]** = a conclusion drawn from those
measurements, not itself read out of silicon · **[third-party]** = the reference SDK's
author, on their hardware (N3 for the ISA/latency tests, G3 for the cold-boot notes) ·
**[live]** = OpenDJI on our own unit, earlier sessions (see
[`n3-live-verification.md`](n3-live-verification.md)) · **[open]** = not established.

Related: [`README.md`](README.md) (category index), [`core.md`](core.md) (PMEM/DMEM/CPM/DMA),
[`../sdr/m7-dcache.md`](../sdr/m7-dcache.md) (the aperture map and M7 hook),
[`../sdr/sparrow2-firmware-map.md`](../sdr/sparrow2-firmware-map.md) (per-core load addresses),
[`../sdr/sparrow2-maskrom-and-bootrom.md`](../sdr/sparrow2-maskrom-and-bootrom.md) (radio LK,
efuse key helpers), [`../root-and-security/crypto-and-containers.md`](../root-and-security/crypto-and-containers.md)
(`IM*H`/`PRAK`/`TBIE`).

---

## 1. The address question, answered from the images

Five numbers circulate for "where the DSP lives". They are **not** five claims about one
address space: three of them are real addresses in three different spaces, one is a
loader's staging address, and one has no source in any image at all.

| Value | What it actually is | Space | Status |
|---|---|---|---|
| `0x73200000` | `IM*H` `entry` **and** the `BLLK` chunk load address — where the *loader* puts the decrypted container payload, and the base of `HARQRAM0` | SoC external aperture (M7-visible shared RAM) | **[measured]** in all 7 N3 containers and in the G3 `1400` container |
| `0x73340000` | The one type-1 code record every N3 DSP image carries: `0x520` B of code that the core **fetches from external memory**; also the top of the M7's `im read` bound and the M7 hook's quiet ring | DSP external bus = same aperture | **[measured]** (record header in all 7) + **[measured]** (AP compare constant) |
| `0x733e0000..0x733f4800` | The DSP image's **own external data** section: six type-2 records ending exactly at `0x733F4800`; the entry code uses the top of that range as its *first* stack | DSP external bus = same aperture | **[measured]** (record headers + `sp` immediate) |
| `0x733F4800` | Not a buffer base: the first stack *top* — entry code computes `sp = 0x733F4800 + 0x7FC` and grows down, then later moves `sp` to local DMEM `0x7EFFC` | DSP external bus, then DMEM | **[measured]** (`0x733f4800` occurs once in the payload, at `0x3a4ac`; the DMEM move is decoded in §1.2) |
| `0x20730000` | **No source.** Not a 32-bit constant in any of the six radio images; the documented value is a hex-string misread of the container's 8-byte `entry` field | — | **[measured] negative** + **[inference]** provenance, see §1.5 |

### 1.1 `0x73200000` is the staging address, not the core's PC

`python3 tools/pigeon/pigeon_unpack.py list dsp.img` prints `entry=0000207300000000` and a
single chunk `BLLK 0x00000000 0x0003bc40 0x0073200000`. The `entry` field is an 8-byte
little-endian value at header offset `0x90`, so it is `0x0000000073200000`; the chunk
address is the same. Measured for all seven N3 variants and for G3 `01.00.1400`:

| Set | `entry` | `BLLK` load address |
|---|---|---|
| N3 `za530_lite`, `za530_pro` (`fw 0900`, live unit) | `0x73200000` | `0x73200000` |
| N3 `root`, `wa020`, `wa520`, `wa521`, `wa530` | `0x73200000` | `0x73200000` |
| G3 `1400` | `0x73200000` | `0x73200000` |

`0x73200000` is also exactly the base of `HARQRAM0` in the AP's own partition table
(`CPIOT` `0x73000000`, `SHARERAM` `0x73100000`, `HARQRAM0` `0x73200000`,
`HARQRAM1` `0x73300000`, 1 MiB each — [`../sdr/m7-dcache.md`](../sdr/m7-dcache.md) §2.2).
Two independent artifacts therefore agree on the number, and neither is the DSP's program
memory: PMEM is a 256 KiB *core-local* space addressed `0x0..0x3FFFF`
([`core.md`](core.md), [`README.md`](README.md)).

**Consequence [inference]:** `0x73200000` is where a loader deposits the decrypted record
container. The container is then walked, and each record copied to its own destination —
PMEM for the main type-1 records, DMEM or external RAM for the type-2 records. The BLLK
file is *not* an image of PMEM at `0x73200000`.

The strongest single support for that reading: **the DSP image never mentions its own
staging address.** `tools/dsp/dsp_records.py constants` on the live plaintext prints
`0x73200000 absent` — zero occurrences in 244,800 B, in either a record header or a
payload. If `0x73200000` were part of the core's address space the image would have to
name it (it does name `0x73340000` and `0x733F4800`). Loader metadata is the only role left.

### 1.2 `0x73340000` is a real DSP external address — the image proves it

All seven N3 images contain exactly one **type-1 code record whose load address is
external**: `0x73340000`, size `0x520` (1,312 B), identical payload in every variant
(SHA-256 `35eb2ce4190da3bb…`). Measured, and reproduced by the parser for all seven
(see [`data/n3-record-map.csv`](data/n3-record-map.csv)).

The image's own entry code then *calls into* that segment. Decoded here from the true PMEM
image (record payloads reassembled in load order, SDK `71dff17`, `show_nops=True`):

```
0x02E4  SQ.brr{t,ext} 0x322,?prg0
0x02EC  S.mov{u} #0x7FC,a4
0x02F4  S.mov #0x733F4800,a2
0x02FC  M0.add a4,a2,a4          ; a4 = 0x733F47FC  -> external stack
0x0306  SC.mov a4,sp
0x030A  SQ.callr{t,ext} 0x486E
0x0312  SQ.callr{t,ext} 0x733403C2   ; call into the external segment +0x3C2
0x031A  SQ.callr{t,ext} 0x4684
0x0322  SQ.callr{t,ext} 0x4726
0x032A  S.mov{u} #0x1FFC,a1
0x0332  S.mov #0x7D000,a2
0x033A  M0.add a2,a1,a2          ; a2 = 0x7EFFC   -> local DMEM stack
0x0344  SC.mov a2,sp
0x0348  SQ.callr{t,ext} 0xACB4
0x0350  SQ.callr{t,ext} 0x73340000   ; call into the external segment base
```

`[measured]`, identical offsets in the live `za530_lite` plaintext. Two things fall out:
the image moves its stack **twice** — first into the external window
(`0x733F47FC`), then into **local DMEM at `0x7EFFC`** — and `0x7EFFC` is exactly the `sp`
the reference SDK documents for its G3 standalone cold-boot loader
([`core.md`](core.md), "cold DSP boot from `0x73340000` … points `sp` into local DMEM
(`0x7EFFC`)"). The N3 image and the SDK's G3 boot path therefore agree on both the external
entry address and the DMEM stack top — an independent, in-image cross-check of the memory
map. So `0x73340000` is simultaneously:

* a DSP external-bus destination the image is built for (record header),
* the top of the AP's `im read` window — measured here: the literals `0x73200000`/`0x73340000`
  sit in the AP's literal pool immediately before the string `ERROR:im read %u-%u error`
  (`ap_bllk.bin` VA `0x30e78`/`0x30e7c`, string at `0x30e80`), and the check at `0x30e3e`
  loads `0x73340000` and does `cmp/add/bls` on the *end* address,
* the base of the 512 KiB the M7 hook uses as its quiet ring
  ([`../sdr/m7-dcache.md`](../sdr/m7-dcache.md), `sdr/s2_ap_hook.c` `ODJI_RING_QUIET`),
* the "cold DSP boot from external `0x73340000`" address the SDK documents for G3
  [`third-party`].

**That is one address, not a conflict.** The DSP can fetch code from external memory
(`core.md`: external code fetch is ~8× slower than PMEM; copy hot code into PMEM with
PDMA). `0x73340000` is where the stock image keeps a small always-external segment, and the
G3 loader happens to occupy the same address because it is the first 4-byte-aligned,
non-conflicting, code-fetchable address in the aperture after `HARQRAM0`.

### 1.3 `0x733e0000..0x733f4800` is the DSP's own data, placed there by the image

This is the fact the earlier notes did not have. The record container's **type-2 (data)
records also use the external space**, and on the live variant they describe exactly the
window [`../sdr/m7-dcache.md`](../sdr/m7-dcache.md) §2.2 lists as "DSP" from code constants:

| Variant | external type-2 records | bytes | range |
|---|---:|---:|---|
| `za530_lite` (`fw 0900`, live) | 6 | 22,528 | `0x733EF000..0x733F4800` |
| `za530_pro` | 6 | 22,528 | `0x733EF000..0x733F4800` |
| `wa020`, `wa530` | 6 | 22,528 | `0x733EF000..0x733F4800` |
| `root` | 36 | 145,408 | `0x73371000..0x733F4800` |
| `wa520`, `wa521` | 36 | 145,408 | `0x73380000..0x733F4800` |

`[measured]`, from the record headers. The last record ends exactly at `0x733F4800`, and
the image's entry code sets `sp = 0x733F4800 + 0x7FC`. The top 2 KiB page
(`0x733F4000+0x800`) is the initial stack; the pages below it are the core's external data.

> **Correction to be carried into [`../sdr/m7-dcache.md`](../sdr/m7-dcache.md) §2.2:** the
> claim "the only 512 KiB in the aperture that no stock image addresses is
> `0x73340000..0x733bffff`" holds **for the variant we run** (`za530_lite`, and for
> `wa020`/`wa530`/`za530_pro`), but it does **not** hold for `root`, `wa520` and `wa521`:
> those three DSP images declare external data pages inside that window
> (`0x73371000..0x7338e000` and `0x73380000..0x7339d000` respectively). The ring is still
> safe on our unit — the 2026-12-12 measurement (`0 changed bytes in 30 × 100 ms`) is for
> `za530_lite` — but the *justification* must be variant-scoped, not image-independent.
> A unit that ships `wa520`/`wa521` (or `root`) would have stock DSP data in the ring.

### 1.4 The image is two address spaces plus one external one

| Record type | `load_addr` range seen | Destination | Volume (live variant) |
|---|---|---|---|
| type 1 (code) | `0x0..0x290E0`, contiguous from 0 | **PMEM** (256 KiB) | 42 records, 168,160 B |
| type 1 (code) | `0x73340000` | DSP **external** fetch | 1 record, 1,312 B |
| type 2 (data) | `0x0..0x80000` (ends exactly at DMEM size) | **DMEM** (512 KiB) | 14 records, 50,752 B |
| type 2 (data) | `0x733EF000..0x733F4800` | DSP **external** data/stack | 6 records, 22,528 B |
| type 0 | — | terminator | 1 record |

The overlap of the numeric ranges (`PMEM 0x0` and `DMEM 0x0` are different memories) is
resolved by the record *type*, not by the address. That is why a flat disassembly of the
whole `BLLK` (the method used before the container was understood) is off by `+0x20` per
record and mixes data into code.

### 1.5 `0x20730000` — the value has no source, and we can name the mistake

`[measured]` A 32-bit little-endian search for `0x20730000` over all six N3 radio images:

| Image | hits of `00 00 73 20` | nature of the hit |
|---|---:|---|
| `lk_bllk.bin`, `ap_bllk.bin`, `cp_bllk.bin`, `l1c_bllk.bin` | 0 | — |
| `dsp_bllk.bin` (all 7 variants) | 0 | — |
| `scp_blm0.bin` | 2 | both are **u16-boundary artifacts**: the 16-bit fields `0x0000` and `0x2073` are adjacent at `0x2a3c`/`0x2a3e` and at `0xb004`/`0xb008`. Neither is a 32-bit constant, and neither is used as a pointer |

`[inference]` The value in the 2026-12-08 census (`findings/sdr/sparrow2-firmware-map.md`
§1/§3.6, then `sparrow2-maskrom-and-bootrom.md`) is the container's `entry` field read as a
hex **string**: the field is the 8 bytes `00 00 20 73 00 00 00 00`, whose literal hex text
is `0000207300000000`, and characters 5–12 of that text are `20730000`. Our own tool prints
exactly that raw string (`verify` → `raw bytes 0000207300000000`), which is where the
transcription comes from. No other artifact in the archive contains the value.

**Action:** treat `0x20730000` as **refuted** and drop it from load-address tables. The DSP
row in `sparrow2-firmware-map.md` §1 already carries the correct `0x73200000` with a note;
`sparrow2-maskrom-and-bootrom.md`'s address table still needs the same fix (out of scope
for this file, flagged here).

---

## 2. What the image says about free space (for our own code)

Measured on the live variant (`za530_lite`, 244,800 B):

| Space | Size | Occupied by the image | Free |
|---|---:|---|---:|
| PMEM | 262,144 B (`0x0..0x40000`) | code `0x0..0x290E0` | **93,984 B** (`0x290E0..0x40000`) |
| DMEM | 524,288 B (`0x0..0x80000`) | `0x0..0x1000`, `0x2400..0x55A0`, `0x15200..0x1C6A0`, `0x7F000..0x80000`; the image's own `sp` is `0x7EFFC` (§1.2) | **462 KiB** in three runs: `0x1000..0x2400` (5,120 B), `0x55A0..0x15200` (64,608 B), `0x1C6A0..0x7F000` (403,808 B — less whatever the live stack below `0x7EFFC` holds) |
| External | aperture | code `0x73340000+0x520`; data `0x733EF000..0x733F4800` | quiet window `0x73340000..0x733BFFFF` minus the 1,312 B code record |

PMEM headroom is the number that matters: 93,984 B is enough for a full FM-CVBS
discriminator plus a waterfall kernel, and it needs no new memory at all — only a way to
get bytes there.

---

## 3. The primitives a load needs, and which of them we have

| # | Primitive | Who owns it (evidence) | Status |
|---|---|---|---|
| P1 | **Write the decrypted container to `0x73200000`** | whoever consumes `IM*H` — LK's fastboot path is live-proven to stage+decrypt radio images in RAM ([`../sdr/sparrow2-architecture.md`](../sdr/sparrow2-architecture.md) §4, `sdr/sparrow2_lk_dump.py`); radio LK carries the partition name `modem-sparrow-dsp` (see P2) | **[live]** for the read/decrypt path (our own tool did it); **[open]** for the DSP's boot-time copy — we never observed `0x73200000` contents |
| P2 | **Name → partition → image lookup** | radio LK: a 30-entry `char*` table at `0x61107C30` holds `modem-share_info … modem-sparrow-dsp … modem-sparrow-ipc`, followed by the string `Not known pname!` (`[measured]`; no immediate xref to the table in `.text`, so it is consumed as data) | **[measured]** table; **[open]** which code indexes it and whether the DSP image is copied at all |
| P3 | **Record walk into PMEM/DMEM** (PDMA/DDMA or a ROM loader) | nobody we can see. No radio image contains `0x73200000`, so no other core is known to write the DSP's local memories | **[open]** — this is the load path's single hard unknown |
| P4 | **Clock / reset release of the DSP core** | the **SCP** image: `clk_en_timeout`, `clk_dis_timeout`, `crg_scctrl:%x`, `clk_state:%x`, `CP_DSP`, `system reset by GLBRST`, `config_reset`, `reset cmd: %d` (`[measured]` strings) — SCP is the CRG manager, with a command protocol | **[measured]** that SCP owns clocks/reset; **[open]** the request format, the requester, and whether `CP_DSP` is the DSP core domain |
| P5 | **TBIE image verification** | LK, before decrypt (`se_get_image_root_enc_key`, efuse group reads at `0x48043004` — [`../sdr/sparrow2-maskrom-and-bootrom.md`](../sdr/sparrow2-maskrom-and-bootrom.md)); `plain_cksum` is checked after decrypt (`[live]` — our pulls only worked for intact images) | **[live]/[measured]** on the loader side. **Whether the DSP core verifies what it was given is [open]** — if LK hands over plaintext, the core cannot be checking a container signature it never sees |
| P6 | **Start the core at an entry** | DSP vector table is at PMEM `0x0` (14 stubs), IRQ `P 0x80`, `SQ.trap3` `P 0x2C0` ([`core.md`](core.md), [`n3-live-verification.md`](n3-live-verification.md) §4) | **[measured]** layout; **[open]** which address the reset vector fetches and whether any external master can force a PC |
| P7 | **IPC queue to the DSP** | AP image strings `DA_AP_2_DSP`, `DA_AP_F_DSP`, `LOCAL_DSP_2_L1C`, `LOCAL_L1C_2_DSP` (`[measured]`); `ipc.bin` = `SDRH` channel table, 25 queues ([`../sdr/sparrow2-firmware-map.md`](../sdr/sparrow2-firmware-map.md) §7) | **[measured]** names/table; **[open]** message format, and whether the DSP services any queue for load/control |
| P8 | **Read back what the DSP did** | the aperture: `CMD_READ_MEM` through the M7 hook (`sdr/s2_ap_hook.c`, live `[live]`); PMEM/DMEM themselves have **no known window from any other master** | **[live]** for aperture reads; **[open]** for DSP-local memories |
| P9 | **Stop / hold the core** | the SDK notes a reset resets the GIC, and power mode is in CPM `0x250` (never set to 3 without a wake source — [`pitfalls.md`](pitfalls.md)); no "halt" primitive is documented | **[open]** |

Steps P3 and P4 are the load path. P1, P2, P5 and P8 we can already exercise; P6, P7 and P9
are unknowns whose answers change which route below is viable.

---

## 4. The three possible load paths

**Route A — substitute the container, restart the DSP.**
Get a reset + release we control (P4), write our own record container where the stock one
would be (P1), and let the stock walk (P3) load it. Requires: a staging window that recurs,
our container's shape to be accepted, and a restart primitive. Does not require any new
memory window, and does not require breaking PRAK/TBIE: our bytes arrive **after** the
loader's verification, exactly the position our existing AP hook occupies for the M7.

**Route B — ask the stock firmware to load something.**
Use an existing IPC queue (P7) so L1C (which has `dsp_2_l1c`/`LOCAL_DSP_2_L1C` and is
documented as the DSP's controller) loads a section for us. Requires reversing the
L1C↔DSP command ABI — and reverse engineering of the stock DSP routines would be needed
anyway. No reset, no race.

**Route C — write PMEM/DMEM directly from the M7.**
Cheapest if it exists: the M7 hook writes code into `0x0..0x40000` of the DSP window and
then kicks the core. **No evidence for such a window exists**: no radio image contains a
DSP-local address, and the DSP's external view is the shared aperture, which is the wrong
direction. Treat as **[open]** and do not spend bench time on it before P3 is answered.

## 5. The plan, ordered by evidence needed

Ordered by evidence needed, cheapest and safest first. Risk is "what goes wrong if this
step is wrong", not "what it costs".

Every N-step that needs the unit is marked ⏳ EJ KÖRT and uses only the existing bring-up:
`sdr/build.sh` cross-compiles `s2_usb3_ctl`, which talks to the AP hook (`sdr/s2_ap_hook.c`)
over `usb0bulk10`; `python3 sdr/quiet_window_probe.py --adb` already drives bulk
`CMD_READ_MEM` (clamp `0x1E8000` per call, hook `sdr/s2_ap_hook.c` `IQ_DUMP_MAX`).

### N0 — offline, no unit

```sh
python3 tools/dsp/dsp_records.py selftest
python3 tools/dsp/dsp_records.py info    /…/dsp_bllk.bin
python3 tools/dsp/dsp_records.py verify  /…/dsp_bllk.bin --container /…/za530_lite/dsp.img
python3 tools/dsp/dsp_records.py constants /…/dsp_bllk.bin
```

Risk: none. Acceptance: all checks `ok`, `0x20730000` reported absent, `0x73340000`
reported as a header hit and `0x733F4800` as a payload hit.

### N1 — is the container still staged? (read-only, decisive) ⏳ EJ KÖRT

One read of the whole payload; `0x3BC40` B is under the `0x1E8000` clamp, so a single
command returns it:

```sh
s2_usb3_ctl ping
s2_usb3_ctl read 0x73200000 0x3bc40 /tmp/n3_stage.bin     # ⏳
sha256sum /tmp/n3_stage.bin
python3 tools/dsp/dsp_records.py info /tmp/n3_stage.bin    # parses only if it is the chain
```

Acceptance tests, in order:

| Observation | Reading |
|---|---|
| starts `0100 0000 0010 0000` + 24 zeros and `info` parses 64 records | the decrypted stock record container is sitting in `HARQRAM0` — the loader writes plaintext there |
| SHA-256 equals `b1b0892e62a2e37c89ad0a27ac0712d62c9768349c77e50bdd41ea90cf156eda` | it is byte-identical to the archived plaintext → a restage by us would be the same shape the loader already accepts |
| `info` refuses to parse, and `s2_usb3_ctl ping` reports a live capture | the DSP consumed the image at boot and `HARQRAM0` is back to being stock's I/Q pool |

The same step in the other direction: `s2_usb3_ctl read 0x73340000 0x40 /tmp/n3_ext.bin`
must start `00 12 ec 8d e9 67 0e f8` if the external code segment is resident.

### N2 — did the image actually run from the external data pages? (read-only) ⏳ EJ KÖRT

```sh
s2_usb3_ctl read 0x733ef000 0x1000 /tmp/n3_extdata.bin    # ⏳
s2_usb3_ctl read 0x733f4000 0x800  /tmp/n3_stack.bin      # ⏳ top 2 KiB = initial stack
```

Compare `n3_extdata.bin` with the corresponding type-2 records from
`dsp_records.py info` (they are loaded verbatim, so equality means the image ran);
`n3_stack.bin` should be mostly zeros plus whatever the core pushed.

Risk: none (reads). Note the DSP may be actively using these pages — reading them while
it runs gives a torn but harmless snapshot.

### N3 — recover the SCP reset/clock request (offline)

Static work on `scp_blm0.bin` (Cortex-M0, linked at `0`, copied to `0x5FFEC000` per
[`../sdr/sparrow2-maskrom-and-bootrom.md`](../sdr/sparrow2-maskrom-and-bootrom.md)):
find the dispatcher behind `reset cmd: %d`, `config_reset`, `clk_state:%x`,
`crg_scctrl:%x`, and the `CP_DSP` domain table; then find the requester side by
cross-referencing the doorbell block (`0x40001000`) in the AP/CP images.

```sh
arm-none-eabi-objdump -D -b binary -m armv6-m scp_blm0.bin > /tmp/scp.dis
grep -n "5ffec" /tmp/scp.dis | head
```

Risk: none. Output: the reset/release primitive (P4) or the finding that it is not
reachable from the M7 at all.

### N4 — build the payload (offline)

A record chain that is valid by construction and observable at either entry:

* type-1 record at PMEM `0x0`: `S.mov #imm, a2` / store a 32-bit magic to `0x73350000` /
  self-branch — plus a minimal vector table stub so the same words are safe if the reset
  vector lands at `0x0`;
* type-1 record at `0x73340000`: the same stub, so an entry via the external segment also
  reports;
* terminator, nothing else. Magic address `0x73350000` is inside the quiet 512 KiB, so the
  M7 can read it with the existing hook and stock does not touch it
  ([`../sdr/m7-dcache.md`](../sdr/m7-dcache.md), `[live]` 2026-12-12).

Assemble with the reference SDK [`third-party`], then wrap with a small writer that emits
the 32-byte headers; `dsp_records.py info` is the acceptance test (`all checks ok`).

Risk: none offline. Do **not** assemble anything that writes to `HARQRAM0`, the CP mailbox
(`0x733C6000`) or the stack window below `0x733F0000`.

### N5 — stage and release (the first write step) ⏳ EJ KÖRT

Only if N1 shows a window and N3 yields a request. Sequence, with abort points:

1. confirm the DSP is idle (N1 shows a staged container, or N3 gives a reset we can drive);
2. write the N4 chain at `0x73200000` through the hook, in one pass, verifying the read-back
   of the first 64 bytes;
3. request `CP_DSP` reset → release through the SCP path from N3;
4. poll `0x73350000` for the magic.

Risk: **medium**. `0x73200000` is `HARQRAM0`; stock's L1C writes live I/Q there, so a write
races a DMA engine. Worst case the radio die hangs until a power cycle — no flash, OTP or
partition is touched, and the AP hook is volatile by construction. Abort (power cycle)
if read-back does not match after step 2.

### N6 — verify execution, then measure

Read the magic; if it changed, an instruction of ours ran on the DSP. Everything after
that (a discriminator kernel, DDMA from the aperture into DMEM, throughput) is ordinary
DSP work and is out of scope for this plan.

Explicitly out of scope and not done: any flash/OTP/partition write, any RF transmission,
any change to `HARQRAM0` while a capture is running, and any use of the secure-world TAs.

### 5.1 What each bench result rules in or out

| N1 result (contents of `0x73200000` after boot) | Meaning |
|---|---|
| the record header is there | the image was staged and **not yet consumed**, or staged and left; a restage + release is directly plumbed |
| stock I/Q data | the DSP consumed it at boot; **Route A needs a reset we can drive** (N3/N5) |
| zeros/erased | the staging buffer is cleared after use — same conclusion as above |

| N1 result across an O4→analog→O4 cycle | Meaning |
|---|---|
| header reappears | stock restarts the DSP at runtime → Route A has a window we can target |
| nothing changes | the DSP runs once per cold boot → Route A is only reachable from an earlier boot stage, i.e. it needs a signed-boot bypass (out of scope), and **Route B becomes the only route** |

---

## 6. Why the container shape matters (the trap in Route A)

Anything we stage must be a *record chain*, not a raw binary, and three details are
load-bearing:

1. **The terminator must be present and exact** (`type 0, size 0`) — a missing terminator
   makes a walker read payload bytes as a header.
2. **The main type-1 records must tile PMEM from `0x0` with no hole** — all seven stock
   images do exactly that (checked by `dsp_records.py`); a hole is either rejected or
   silently leaves a gap in a vector table.
3. **The external `0x73340000` record is not optional**: the stock entry code `SQ.call`s
   into it. If we replace the container, our version of that record must contain a
   plausible target for a call (return, or a stub), or the first call will run into
   whatever we left there.

A container that satisfies all three is what `dsp_records.py` validates; the tool's
`info` output is the acceptance test before anything is written to a device.

---

## 7. Offline verification (measured)

Run on 2026-12-19 against the seven N3 plaintexts and their containers. Nothing here needs
a device, and nothing here is an estimate: every number is produced by the committed tool.

```
$ python3 tools/dsp/dsp_records.py selftest
selftest: all checks passed
```

| Variant | `BLLK` bytes | records | type1/type2 | PMEM end | ext code | ext data |
|---|---:|---:|---|---:|---|---:|
| `za530_lite` (live `0900`) | 244,800 | 64 | 43/20 | `0x290E0` | `0x73340000+0x520` | 22,528 B |
| `root` | 358,176 | 90 | 41/48 | `0x27380` | `0x73340000+0x520` | 145,408 B |
| `wa020` | 254,368 | 66 | 45/20 | `0x2B6C0` | `0x73340000+0x520` | 22,528 B |
| `wa520` | 359,008 | 91 | 41/49 | `0x27680` | `0x73340000+0x520` | 145,408 B |
| `wa521` | 359,008 | 91 | 41/49 | `0x27680` | `0x73340000+0x520` | 145,408 B |
| `wa530` | 255,040 | 66 | 45/20 | `0x2B980` | `0x73340000+0x520` | 22,528 B |
| `za530_pro` | 244,800 | 64 | 43/20 | `0x290E0` | `0x73340000+0x520` | 22,528 B |

All seven **passed every structural check**: terminator last, only types 0/1/2, zeroed
header tails, main code tiling PMEM contiguously from `0`, PMEM image inside 256 KiB,
external records inside the aperture. Full rows incl. SHA-256 and `plain_cksum`:
[`data/n3-record-map.csv`](data/n3-record-map.csv).

Container ↔ plaintext cross-check (size + 32-bit word sum vs the container's
`plain_cksum`), all seven **ok**:

| Variant | container | `plain_cksum` | word sum | result |
|---|---|---|---:|---|
| `za530_lite` | `sdr-research/sparrow2-fw/za530_lite/dsp.img` | `0xeb6d6606` | `0xeb6d6606` | ok |
| `root` | `zv300-0900/root_vendor/modem_firmware/sparrow2/dsp.img` | `0x91a51066` | `0x91a51066` | ok |
| `wa020` | `…/sparrow2-fw/wa020/dsp.img` | `0x819a627b` | `0x819a627b` | ok |
| `wa520` | `…/sparrow2-fw/wa520/dsp.img` | `0xa0bb90a7` | `0xa0bb90a7` | ok |
| `wa521` | `…/sparrow2-fw/wa521/dsp.img` | `0xa0bb90b3` | `0xa0bb90b3` | ok |
| `wa530` | `…/sparrow2-fw/wa530/dsp.img` | `0x5d2663fa` | `0x5d2663fa` | ok |
| `za530_pro` | `…/sparrow2-fw/za530_pro/dsp.img` | `0xeb6d6605` | `0xeb6d6605` | ok |

Note `za530_pro` = `0xeb6d6605`, exactly one less than `za530_lite`: byte-compare of the two
plaintexts shows **one** differing byte, `0x2DD9C: 0xBF → 0xBE`, the low byte of the word
at `0x2DD9C` (`0x7DBF → 0x7DBE`), so the word sum drops by exactly 1. Measured here, and
consistent with the earlier note about the same offset.

Constant map (`dsp_records.py constants`, live variant) — this is §1 in one table:

| Constant | Where it occurs | Meaning |
|---|---|---|
| `0x73200000` | **absent** | loader metadata only; the core never names it |
| `0x73340000` | record **header**, `0x29628` | load *destination* of the external code segment |
| `0x733F4800` | **payload**, `0x3A4AC` | the image's stack top (`sp` base) |
| `0x733E0000`, `0x733C6000`, `0x73100000`, `0x73300000` | absent | not named by the image; `0x733E0000` is a window base, not a literal |
| `0x20730000` | **absent** | refuted (§1.5) |

Reproduce:

```sh
# structure, map, checks (no firmware needed)
python3 tools/dsp/dsp_records.py selftest

# the seven variants, one CSV row each (produces findings/dsp/data/n3-record-map.csv)
python3 tools/dsp/dsp_records.py map \
    za530_lite=/…/sparrow2-plaintext/dsp_bllk.bin \
    root=/…/plaintext/p5/root/dsp_BLLK.bin \
    wa020=/…/plaintext/p5/wa020/dsp_BLLK.bin \
    wa520=/…/plaintext/p5/wa520/dsp_BLLK.bin \
    wa521=/…/plaintext/p5/wa521/dsp_BLLK.bin \
    wa530=/…/plaintext/p5/wa530/dsp_BLLK.bin \
    za530_pro=/…/plaintext/p5/za530_pro/dsp_BLLK.bin

# container vs plaintext
python3 tools/dsp/dsp_records.py verify /…/dsp_bllk.bin \
    --container /…/sparrow2-fw/za530_lite/dsp.img

# which bus addresses the image itself names
python3 tools/dsp/dsp_records.py constants /…/dsp_bllk.bin
```

---

## 8. What is still unknown (and in what order it matters)

1. **P3 — who walks the records.** If the answer is "the DSP's own ROM", Route A works
   without any new memory window and N1/N2 are the decisive reads. If the answer is
   "L1C copies them over a window", that window is itself the injection point, and Route C
   comes back into play. Not answerable offline: no image names `0x73200000`.
2. **P4 — the SCP reset/clock request.** Offline-recoverable (N3): the SCP image is 46 KB of
   Cortex-M0 with a command dispatcher.
3. **P6 — the reset entry.** PMEM `0x0` is the natural vector table, but nothing we have
   observed proves the core's reset PC. The N4 payload's dual stub makes the answer
   observable rather than assumed.
4. **P5 — DSP-side verification.** If the core checks a signature over what it is handed,
   Route A dies at N5 and Route B is the only route. No artifact has shown a core-side
   check; LK's check happens before the plaintext exists in RAM.
5. **Whether the DSP is even restarted in analog mode.** `[inference]` the stock PHY is
   lightly loaded in analog mode (the radio is tuned away from the O4 link), so the DSP may
   simply stay in its last state — in which case the interesting window is the *transition*,
   not the steady state.

Also still open from earlier notes and unchanged here: `0x4500131F` was never read live,
and no DSP instruction has been executed by OpenDJI.
