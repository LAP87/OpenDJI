# N3 Firmware-Verify Trustlet (TA2) — Sealed-Container Verify Oracle (LIVE)

**Status:** ✅ **live-verified on hardware** (N3 `e3t_zv300`, fw `01.00.0900` "Ver.02", kernel
`5.4.123-rt59`, 2026-12-19, adb root shell `u:r:su:s0`) · ⚠️ static RE of pulled binaries.

**Device / method:** N3 connected to Orange Pi 5 lab host; raw TEE client
[`tools/root/tee_probe2.c`](../../tools/root/tee_probe2.c) pushed to `/data/local/tmp/tee_probe2`.
Static RE of `/system/lib64/libfw_util.so`, `/system/lib64/libfw_util_ca.so`,
`/system/lib64/libion.so`, `/system/lib64/libteec.so`, `/system/lib64/libduml_frwk.so`,
`/system/lib64/libapuapi.so`, `/bin/dsp_dma_test` (pulled from the live unit and/or extracted
from archived `zv300-0900` images with `debugfs dump`). Companion findings:
[n3-tee-amt-ta.md](n3-tee-amt-ta.md), [n3-property-gated-daemons.md](n3-property-gated-daemons.md).
Container crypto background: [crypto-and-containers.md](crypto-and-containers.md).

---

## 0. LIVE RESULTS (2026-12-19) — cmd 2 is a working verify oracle

TA2 `09db16c0-873b-4fed-b87ea5d2b86293a2` answers `LOGIN_PUBLIC` sessions from the adb root
shell. Cmd 2 `fw_util_verify_load2ion` was invoked with the exact contract of §3 (fd-registered
ION shm holding the whole `IM*H` container, 32 B name shm, chunk fourcc, const 1):

| Container (all 203,296 B unless noted) | Name param | Invoke ret | Meaning (⚠️ interpretation — see Conclusions) |
|---|---|---|---|
| `ta2.ta` (genuine TA2 container) | `djita` | **`0x00000000`** | verified OK |
| `amt_ta.ta` (genuine TA1 container, 284,384 B) | `teeta` | **`0x00000000`** | verified OK |
| `ta2.ta` with name `teeta` | `teeta` | `0xfffffffc` (-4) | name/container binding enforced |
| `amt_ta.ta` with name `djita` | `djita` | `0xfffffffc` (-4) | name/container binding enforced |
| `ta2.ta` with 1 payload byte flipped @0x1000 | `djita` | `0xfffffff3` (-13) | payload integrity enforced |
| `ta2.ta` with `IM*H` magic zeroed | `djita` | `0xffffffff` (-1) | header parse failure |
| `ta2.ta` with name field byte changed | `djita` | `0xfffffffc` (-4) | header name check |

**Conclusions:**
- The TA verifies sealed `IM*H`/`TBIE` containers and returns **distinct return codes per tamper
  class** — a precise verification oracle reachable raw from the adb root shell. The per-class
  *meanings* in the table above ("name/container binding", "payload integrity", "header parse")
  are ⚠️ **hypotheses** consistent with the distinct codes, not proven stage mappings inside
  the TA.
- **Integrity enforcement is a hypothesis, not proven:** the observed fact is that a single-byte
  payload flip changes the return from `0` to `-13` (name/magic tampering → `-4`/`-1`); that the
  name param must match the container's internal name field (header `+0x40`) is likewise an
  interpretation of the `-4` returns, not a directly observed check.
- **Scoped observation (live, 2026-12-19, N3 fw `01.00.0900`, raw `tee_probe2` invokes):** after
  the cmd-2 invoke, the *sampled* regions of the shared ION buffer read back all-zero — on the
  successful verify (three 64 B windows at offsets 0/192/4096, log `ta2_t4.log`) **and** on the
  failure returns (22 B at offset 0 in `ta2_tamper1.log` / `ta2_badname.log` /
  `ta2_badmagic.log`; logs preserved under
  `~/goggles-backup/n3-oracles-20261219/oracle-logs/device-full-20261219/`). Only sampled
  regions were checked; unsampled regions were not verified. No plaintext appeared in any
  sampled region, so the decrypt-in-place oracle hypothesis (plaintext readable from the normal
  world) is **disproven for the sampled regions of this path**. The interpretation "the TA
  consumes the container into secure memory / decrypted content lands in secure memory" is an
  **unsupported hypothesis** — the zeroing also occurs on failure returns, so it is not specific
  to a successful decrypt; the mechanism (TA-side cleanup vs kernel/TEEC-layer behavior) was not
  determined. What remains is the verify verdict oracle above.
- Cmd 3 `fw_util_verify_init` with just the 32 B name shm also returns `ret=0` (accepts `djita`).

### Vendor ION ABI — corrected live (supersedes the static guesses)

| Step | Value | Live result |
|---|---|---|
| alloc ioctl | **`0xc0204900`** (`_IOWR('I',0,32B)`; nr 0 — an earlier `0xc0204901` guess was wrong, nr 1/size 32 is ENOTTY) | rc=0, returns **u32 handle** at arg offset 24 |
| handle→fd | **`0xc0084904`** (`_IOWR('I',4,8B)` `{u32 handle; u32 fd(out)@4}`) — the classic ion SHARE step | rc=0, fd=6 |
| mmap of the ion fd | works from the `su` domain (heap mask 4, align 0x10, flags 0) | buffer readable/writable |
| `TEE_IOC_SHM_REGISTER_FD` `0xc018a408` | 24-byte arg with **only fd@0 set** (u64); kernel fills **size@8** (page-rounded from the dma-buf: 203,296→204,800) and **id@20**; passing size/flags at offsets 8/16 returns EINVAL | rc=**5** (positive = success in this vendor kernel; libteec only treats bit 31 as error), id=3 |
| invoke with the registered shm as p0 (MEMREF_INOUT, offset 0, size = file size) | kernel accepts; TA runs | see table above |

An ioctl sweep of `/dev/ion` (nr 0–15 × sizes 4–48) also showed `0xc0184908` (nr 8, 24 B) answers
rc=0 with u32 `2` in word 0 (heap count / ABI version query). ⚠️ sweep log **not archived** —
this observation is recorded from session notes only; no saved artifact exists under
`~/goggles-backup/n3-oracles-20261219/`.

## 1. Discovery: a second trustlet, mapped to its client library

The AMT TA (`e91c9402-…`, client `libamt_util.so`) is not the only trustlet on the unit.
`/vendor/ta/` holds a second sealed container, `09db16c0-873b-4fed-b87ea5d2b86293a2.ta` (203,296 B).
Method (reproducible offline): grep the archive `system.img` for the TA UUID **wire bytes**
(`09 db 16 c0 87 3b 4f ed b8 7e a5 d2 b8 62 93 a2` — the field-wise byte-swap of the in-memory
little-endian `TEEC_UUID`), then map the hit block to a file with `debugfs icheck`/`ncheck`:

| TA | UUID hit in | Client library |
|---|---|---|
| TA1 "amt" | block 96076 → inode 1436 | `/system/lib64/libamt_util.so` |
| TA2 "fw verify" | block 89784 → inode 1354 | `/system/lib64/libfw_util_ca.so` |

TA2's wire UUID sits at `libfw_util_ca.so` `.rodata` vaddr `0x118c` and is loaded with
`ldr q0, [x9]` into `TEEC_OpenSession` — i.e. every wrapper in that library opens TA2 with
`clnt_login = 0` (`LOGIN_PUBLIC`), same as TA1.

## 2. TA2 command map (static, from `libfw_util_ca.so` disassembly)

| Cmd | Wrapper | paramTypes (TEEC layer) | Decoded params |
|---|---|---|---|
| 1 | `fw_util_load` | `0x11dd` | p0 = registered MEMREF_INPUT (fd-backed shm, the file), p1 = registered MEMREF_INPUT (32 B name shm), p2 = VALUE_INPUT arg3, p3 = VALUE_INPUT arg4 |
| 2 | `fw_util_verify_load2ion` | `0x11df` | p0 = registered MEMREF **INOUT** (fd-backed ION shm, whole container), p1 = registered MEMREF_INPUT (32 B name), p2 = VALUE_INPUT (chunk fourcc), p3 = VALUE_INPUT const `1` |
| 3 | `fw_util_verify_init` | `0xd` | p0 = registered MEMREF_INPUT (32 B name shm, `strncpy`) |
| 4 | `fw_util_verify_update` | — | fd-register flags `3`, value `0x1f` observed |
| 5 | `fw_util_verify_final` | — | minimal |
| 6 | `fw_util_verify_init_ext` | `0x1ddd` | 3 × registered MEMREF_INPUT (two 32 B name shms + …) + VALUE_INPUT |

**paramTypes decoding rule (applies to TA1 too):** nibbles are read LSB-first per param; a nibble
`>= 0x8` means "**registered** shared memory" (the low 3 bits are the GP attr: 5/6/7 = memref
in/out/inout, 1/2/3 = value in/out/inout). This re-decodes every previously "anomalous" AMT
layout — the earlier cmd 61 test failed only because `value.a` was left `0` instead of the module
fourcc:

| Cmd | Wrapper | paramTypes | Decoded |
|---|---|---|---|
| 61 | `dji_generate_rpmb_clear_msg` | `0xe1` | p0 = VALUE_INPUT (**a = `0x52504243` = fourcc `CBPR`** — live-solved 2026-12-19 from the rodata qword @ `libamt_util.so` `0x26b0`; the earlier static guess `CBRR`/`0x52524243` was wrong — see [n3-tee-amt-ta.md](n3-tee-amt-ta.md) §3.3), p1 = registered MEMREF_OUTPUT |
| 62 | `dji_verify_rpmb_clear_msg` | `0x2d` | p0 = registered MEMREF_INPUT (msg), p1 = VALUE_OUTPUT |
| 48 | `cloud_get_device_secret` | `0xee1` | p0 = VALUE_INPUT, p1/p2 = registered MEMREF_OUTPUT |
| 11 | `dji_export_secondary_key` | `0xff` | 2 × registered MEMREF_INOUT |
| 33 | `sec_debug_generate_internal_msg` | `0xe1` | p0 = VALUE_INPUT selector, p1 = registered MEMREF_OUTPUT |
| 34 | `sec_debug_verify_internal_msg` | `0xdd` | 2 × registered MEMREF_INPUT |

## 3. The cmd 2 call contract — exact, from the caller chain

`dji_fw_verify_load2mem(buf, size, out, &out_size)` (`libfw_util.so` @ `0x2f00`) sets
**heap mask `w4 = 4`** and tail-calls `dji_fw_verify_load2mem_with_heap_mask` @ `0x2da0`, which:

1. checks `size >= 0xc0`, `IM*H` magic (`0x482a4d49`) at `buf[0]`, `chunk_num` at `buf+156 <= 1`;
2. copies `chunk_num * 32` bytes of **chunk descriptors from `buf+0xc0`** to a stack array;
3. `ion_create_with_heap_mask(size, align=0x10, heap_mask=4)` → ION buffer;
4. `memcpy(ion_ptr, buf, size)` — the **whole container including the `IM*H` header**;
5. calls `fw_util_verify_load2ion(ion_fd, &size, name=buf+0x40, desc_first_u32)`;
6. **on `ret == 0`: `memcpy(out, ion_ptr, size)` — the ION buffer content is returned to the
   caller**, then `ion_release`. *(Static RE of the caller chain — the live §0 runs used the raw
   probe, not this wrapper, so the copy-back itself was not exercised live; the live post-invoke
   dumps showed the sampled buffer regions zeroed on success and failure returns alike, so this
   copy-back returns the post-invoke content — zeros in every sampled region — not plaintext.)*

`fw_util_verify_load2ion` (`libfw_util_ca.so` @ `0x2d20`) then, in one session:
`TEEC_RegisterSharedMemoryFileDescriptor(ion_fd, size, flags=3)` → `TEEC_AllocateSharedMemory(32,
flags=1)` + `strncpy(shm32, name, 32)` → `TEEC_InvokeCommand(cmd=2, paramTypes=0x11df)` with
p0 = the fd-registered shm (offset 0, size = file size), p1 = the 32 B name shm, p2 = VALUE_INPUT
`a =` first u32 of the chunk descriptor at `buf+0xc0`, p3 = VALUE_INPUT `a = 1`.

**Oracle hypothesis (formulated pre-live; SUPERSEDED by the §0 live results):** it was initially
believed that either (a) TA2 cmd 2 decrypts the container **in place** in the shared ION buffer —
making any sealed `IM*H`/`TBIE` container the unit can verify (TA files, UFIE firmware `1100+`,
O4 `dsp`/`l1c` blobs) readable from the normal world — or (b) it only verifies and the buffer
comes back unchanged. **Live result (2026-12-19): neither was observed** — the sampled buffer
regions read back all-zero after the invoke on the successful verify *and* on the failure
returns, so "buffer comes back unchanged" is disproven for the sampled regions and no plaintext
appeared in any sampled region (only sampled regions were checked; scoped wording in §0/§8). The
modified-container test did return a distinct code (`-13` vs `0`), which is consistent with — but
does not by itself prove — integrity enforcement (⚠️ hypothesis).

## 4. `IM*H` v2 container layout as consumed by this path

Derived from the two `/vendor/ta/*.ta` files (identical in archive `vendor.img` and live unit):

| Offset | Field |
|---|---|
| `0x00` | magic `IM*H` (`0x482a4d49`) |
| `0x04` | version `2` |
| `0x08` | total size (equals file size) |
| `0x28` | auth fourcc `PRAK` |
| `0x2c` | enc fourcc `TBIE` |
| `0x30` | 16 B random-looking (nonce/IV candidate) |
| `0x40` | **name, 32 B** — `djita` (TA2 container), `teeta` (TA1 container) |
| `0x60` | first `TZTA` descriptor (32 B) |
| `0x9c` | **chunk_num** (`1` on both) |
| `0xc0` | **chunk descriptor array** — 32 B each; first u32 = fourcc `TZTA` (`0x41545a54` LE), then size fields; this is what cmd 2 p2 carries |
| `0xc0+` | `TZTA` chunk headers + encrypted payload |

## 5. Who uses this path (archive `system.img` importers)

| Importer | Function | Uses |
|---|---|---|
| `/system/lib64/libduml_frwk.so` | `duss_bb_load_encrypt_json` @ `0x24302c` | `dji_fw_verify_load2mem` — **the DUML framework verifies/decrypts encrypted JSON configs through TA2 cmd 2** (DUML = the upgrade protocol used by the RCE tooling) |
| `/system/lib64/libapuapi.so` | `audio_encrypt_file_read` @ `0x8718` | `dji_fw_verify_load2mem` on audio files |
| `/bin/dsp_dma_test` | @ `0x28a4` | `dji_fw_load_file` → `dji_fw_load` → TA2 **cmd 1** (ION mask 4, align `0x10`, arg3/arg4 = 0 from this caller) |

`dji_fw_load(buf, size, name, arg3, arg4)` @ `0x2f10` = ION alloc (mask 4) + `memcpy` +
`fw_util_load` (cmd 1). `dji_fw_load_file(path, name, arg3, arg4)` @ `0x2fd0` = fopen/read +
`dji_fw_load`.

## 6. Vendor ION ABI — static first pass (SUPERSEDED by the live-solved ABI in §0)

Static RE of the on-device `libion.so` disassembly initially produced the guesses below; the
2026-12-19 live runs corrected them (live-solved values in §0). Kept as the record of what was
initially believed statically:

- Legacy probe ioctl `0xc0044901` returns `ENOTTY` on this kernel → library switches to the **new
  ABI**. Static guess: alloc ioctl `0xc0204901`, 32-byte arg `{ u64 len; u64 align; u32 heap_mask;
  u32 flags; s32 fd (out) @ offset 24; u32 pad }`. **Live-solved:** the alloc ioctl is
  **`0xc0204900`** (nr 0; `0xc0204901`/nr 1 answers ENOTTY) and arg offset 24 returns a u32
  **handle**, not an fd — handle→fd requires the separate SHARE ioctl `0xc0084904`
  (`{u32 handle; u32 fd(out)@4}`).
- Device call pattern: `align = 0x10`, `flags = 0`, `heap_mask = 4` (default in
  `dji_fw_verify_load2mem` / `dji_fw_load`) — confirmed live.
- TEE fd registration: `TEE_IOC_SHM_REGISTER_FD = 0xc018a408`, 24-byte arg. Static guess:
  `{ s64 fd; u64 size; u32 flags; s32 id }` with flags mirroring `TEEC_MEM_*` (`1` = input,
  `3` = inout). **Live-solved:** the raw kernel ioctl takes **only fd@0 set** (u64); the kernel
  fills size@8 (page-rounded from the dma-buf) and id@20 and returns a **positive** rc on
  success; passing size/flags at offsets 8/16 returns EINVAL. The flags `1`/`3` are a
  libteec-layer abstraction (`TEEC_RegisterSharedMemoryFileDescriptor`), not raw-ioctl fields.

## 7. Tooling (ION path live-verified; TEE-SHM fallback untested)

[`tools/root/tee_probe2.c`](../../tools/root/tee_probe2.c) — extends `tee_probe.c` with:

- `ta2` first-arg selector (TA2 wire UUID),
- `I:PATH:MASK:FLAGS` spec: open `/dev/ion`, new-ABI alloc (`0xc0204900`) → handle, SHARE
  (`0xc0084904`) → fd, mmap, read file into the buffer, `REGISTER_FD` (fd-only arg); falls back to
  a plain TEE `SHM_ALLOC` of the file size if the ion path fails; prints a pre-invoke hexdump,
- `M5/M6/M7:OFF:LEN` specs: memref params on the ION fd-backed shm (kernel attrs 5/6/7, a=offset,
  b=size, c=shm id — mapping confirmed against libteec's translation helper @0x24c0),
- `D:OFF:LEN` specs: post-invoke hexdump of the buffer.

All spec parsing dry-run-verified under `qemu-aarch64` before the live session; the ION-fd ioctl
sequence (alloc → SHARE → mmap → REGISTER_FD) was then confirmed live on the unit. The plain TEE
`SHM_ALLOC` fallback path is **UNTESTED** (never exercised live — scoped negative: N3 `e3t_zv300`,
fw `01.00.0900`, 2026-12-19 sessions used the ION-fd path only).

## 8. Limitations

- The verify oracle gives verdicts only. Live post-invoke dumps showed the *sampled* buffer
  regions zeroed on both success and failure returns (§0; only sampled regions were checked),
  and no plaintext appeared in any sampled region — so this path did not expose plaintext *in
  the regions sampled*. "Decrypted content lands in secure memory" remains an unsupported
  hypothesis, not an established mechanism.
- TA2's binary is itself a sealed `IM*H`/`TBIE` container; all six public TBIE keys fail to decrypt
  it (see [crypto-and-containers.md](crypto-and-containers.md) §1 and
  [n3-tee-amt-ta.md](n3-tee-amt-ta.md) §7), so TA-internal key storage remains unknown.
- Single unit, single firmware (`0900`).
- OP-TEE note: invokes that make the TA issue an RPC (e.g. malformed early experiments) block in
  `optee_handle_rpc` (D state) when no `tee-supplicant` is running; `/system/bin/tee-supplicant`
  exists (labeled `dji_services_exec`) but could not open `/dev/teepriv0` from the `su` domain, and
  starting it from the `dji_services` RCE domain while bogus RPCs were pending coincided with a
  device reboot — approach with care. Well-formed invokes (all §0 tests) complete without RPCs.
