# N3 TA1/TA2 Remaining Commands, Device-Secret Oracle & Probe Review (T06)

**Date:** 2026-12-19 · **Unit:** N3 `e3t_zv300`, fw `01.00.0900` (single unit) · **Scope:** offline static RE of the
pulled host artifacts in `/tmp/zv900/` + offline review of archived live evidence in
`~/goggles-backup/n3-oracles-20261219/`. No new TEE, DUSS or DUML invocations were made in this task.

**Evidence labels**

- `[LIVE]` — previously executed on the N3 and recorded in an archived log or finding.
- `[REPLAY]` — re-read/re-computed offline in this task from those archived logs/artifacts.
- `[STATIC]` — read directly from the pulled disassembly/ELF files or scripts (addresses cited).
- `[HYPOTHESIS]` — inference from the static/live evidence that is **not** proven by a direct observation.
- `[EXTERNAL]` — standard protocol/ABI knowledge not present in the pulled binaries (e.g. OP-TEE
  `TEE_ERROR_*` names).

**Artifacts used**

- TA2 client: `/tmp/zv900/libfw_util_ca.asm` / `.so`, `/tmp/zv900/libfw_util.asm` / `.so`,
  `/tmp/zv900/dsp_dma_test.asm`.
- TA1 client/callers: `/tmp/zv900/libamt_util.asm` / `.so`, `/tmp/zv900/libdji_secure.asm` / `.so`,
  `/tmp/zv900/_dp_handler.asm` (merged copy of the same libdji_secure code at matching addresses),
  `/tmp/zv900/dji_sec.asm`, `/tmp/zv900/amt_test_cmd.asm`.
- Archived live logs: `~/goggles-backup/n3-oracles-20261219/oracle-logs/device-full-20261219/` and
  `~/goggles-backup/n3-oracles-20261219/duss/duss-s4secret-dump-20261219.txt`; the TA2 cmd-1
  `0xffff3024` observation is in the archived verifier transcript
  `/tmp/opencode/sub16-vibe-opencode/logs/opencode-verifiera-mistral-5-flash.txt` (~line 100).
- Tools (read-only review): `tools/root/tee_probe.c`, `tools/root/tee_probe2.c`.

---

## 1. TA2 (`fw_verify`, UUID `09db16c0-873b-4fed-b87ea5d2b86293a2`) — cmd 1, 4, 5, 6

### 1.1 Session model [STATIC]

Every TA2 wrapper opens a **fresh** `TEEC_InitializeContext` + `TEEC_OpenSession` and closes it at the end
of the single `TEEC_InvokeCommand` (`fw_util_load` 0x2a00/0x2c50–0x2cc4; `fw_util_verify_init`
0x2fc0/0x3170–0x31cc; `fw_util_verify_init_ext` 0x3220/0x34bc–0x3434; `fw_util_verify_update`
0x34f0/0x3660–0x36bc; `fw_util_verify_final` 0x38c0/0x397c–0x39b4; `fw_util_verify_load2ion`
0x2d20/0x2ef0–0x2f60). Therefore the streaming state shared by cmds 3/4/5/6 cannot be tied to a TEEC
session; it is either TA-global state or persisted by the TA [STATIC deduction; mechanism `[HYPOTHESIS]`].
Consequence: raw `tee_probe2` calls in separate processes mirror the real wrapper sequence, but they
share that TA-side state with every other TA2 client on the unit and must be serialized (H13).

`fw_util_load` retries `TEEC_OpenSession` up to 3 times with 50 ms sleeps (`libfw_util_ca.asm`
0x2a98–0x2b38); the other wrappers do not retry.

### 1.2 Cmd 1 `fw_util_load` — exact contract, caller, and live `0xffff3024`

**Wrapper** (`libfw_util_ca.asm` 0x2a00–0x2d1c): `int fw_util_load(int fd, u32 size, const char *name,
u32 arg3, u32 arg4)`.

- `paramTypes = 0x11dd` (`mov w8,#0x11dd` @0x2c40; stored at op+4 @0x2c4c) [STATIC]:
  - **p0** = registered partial **INPUT** (`0xd`), fd-backed shm offset 0, size = original `size`
    (0x2b5c sets shm `.size=size`; after `TEEC_RegisterSharedMemoryFileDescriptor` @0x2b60 the wrapper
    compares returned kernel size @0x2b80 and resets `.size` to the original `size` @0x2b9c).
  - **p1** = registered partial **INPUT** (`0xd`), 32-byte TEE shm (`TEEC_AllocateSharedMemory(32)`,
    flags=1 @0x2ba0–0x2bb8), filled with `strncpy(name, 32)` if `name != NULL` @0x2bf4–0x2c00.
  - **p2** = VALUE_INPUT (`0x1`), `value.a = arg3`, `value.b = 0` @0x2c44.
  - **p3** = VALUE_INPUT (`0x1`), `value.a = arg4`, `value.b = 0` @0x2c48.
- No output parameter. Return value is the raw `TEEC_InvokeCommand` return (`w23`; `0xffffffff` only for
  local setup failures). On invoke success logs `TA_FW_UTIL_CMD_LOAD end` (rodata 0x1138); failure logs
  `FW_LOAD[fw_invoke_load:...] ...` (rodata 0xda2 / 0x1024 / 0xd68) [STATIC].
- The name is copied as a fixed 32-byte field; `name == NULL` skips `strncpy` (allocated shm contents
  then not explicitly zeroed by the wrapper). Any non-NULL name should be ≤31 bytes for NUL termination.

**Caller chain [STATIC]**

- `dji_fw_load(buf, size, name, arg3, arg4)` @`libfw_util.asm` 0x2f10: ION alloc (heap mask 4, align
  0x10) @0x2f30–0x2f44, `memcpy` @0x2f5c, calls `fw_util_load(fd, size, name, arg3, arg4)` @0x2f80–0x2f94.
- `dji_fw_load_file(path, name, arg3, arg4)` @0x2fd0: fopen `"rb"` (rodata 0x110c), ftell/fread whole file
  into an ION buffer (mask 4), calls `fw_util_load` @0x3088; non-zero TA return is remapped to `0xff0000xx`
  (`0xff000031` on this path @0x30b4–0x30bc) unlike the raw wrapper return.
- The only caller in the pulled binaries is `dsp_dma_test` @0x2894–0x28a4:
  `dji_fw_load_file(path, "dspimage" rodata 0x10bb, 0, 0)`, where `path` is built from
  `/vendor/firmware/dspf/dsp_bandwidth_fw/ss_dsp%d.fw` (rodata 0x10d1) for a DSP core index. Thus the
  known-real input is a **DSP firmware image**, not an `IM*H`/TA container [STATIC].

**Live status**

- `[REPLAY]` Current live attempt on the N3 used TA2 `fw_util_load` on the TA2 container (`ta2.ta`,
  name `djita`, same ION path) and returned **`ret=0xffff3024`** with the ION buffer left untouched
  (archived verifier transcript; raw log not in `oracle-logs/`). The same transcript reports that a
  following `OPEN_SESSION` wedged in `optee_handle_rpc` and coincided with a device reboot (hazard H9,
  [n3-operational-hazards.md](n3-operational-hazards.md)).
- `[EXTERNAL]` In the standard OP-TEE/GPD error space `0xFFFF3024` is `TEE_ERROR_TARGET_DEAD` (TA panicked
  or the TEE core marked the target session dead). `fw_util_load` returns the invoke ret verbatim, so this
  is not a wrapper-generated code [STATIC + EXTERNAL].
- `[HYPOTHESIS]` Probable cause: cmd 1 expects a different file format/header/name (the only known caller
  loads DSP firmware named `dspimage`), and handing it the sealed `IM*H` TA2 container caused a fatal
  TA-side parse/panic rather than a clean error. Alternative: the TA returned a custom `0xffff3024` code.
  The buffer being untouched only shows failure before any output write; it does not prove absence of
  TA-side state change. **Do not retry cmd 1 on the lab N3** without a new reason and a disposable-unit /
  recovery plan.

### 1.3 Cmds 4/5/6 — exact wrapper layouts and state machine

| Cmd | Wrapper @ / invoke @ | paramTypes | Exact parameters (wrapper source) | Wrapper-side side effects / returns |
|---|---|---|---|---|
| **4** | `fw_util_verify_update` 0x34f0 / 0x3660 | **`0x1f`** (0x361c) | **p0** = registered partial **INOUT** (`0xf`), fd-backed shm offset 0, size = `*args->size` (input `*x2`, 32-bit), TEEC shm flags=3. **p1** = VALUE_INPUT (`0x1`), `value.a = w3`, `value.b = (w5 == 2 ? 0 : 1)` (0x3640–0x364c). | Opens no files itself. On success reads back `p0.size` into `*x2` (0x3714–0x3718). If `w5 == 1` and `x4` (path) non-NULL, opens path with `"ab+"` (rodata 0x1146), writes `new_size` bytes from `x1` (mapped buffer ptr), `fflush`+`fsync` per chunk (helper 0x3770), returns `-4` on write/fsync failure; otherwise returns invoke ret. |
| **5** | `fw_util_verify_final` 0x38c0 / 0x397c | **`0x0`** (zeroed op @0x3958–0x3978) | No parameters, no arguments. | Opens/closes session; invokes cmd 5; returns raw invoke ret; logs `fw_util_verify_final failed` (rodata 0xcbb) on error. No normal-world file I/O. |
| **6** | `fw_util_verify_init_ext` 0x3220 / 0x34bc | **`0x1ddd`** (0x34ac) | **p0/p1/p2** = three registered partial **INPUT** (`0xd`) memrefs, each a 32-byte TEE shm (flags=1 at sp+120 / sp+72; helper 0x2840 handles the third), filled via `strncpy(..., 32)` from string args `x0`, `x2`, `x4` respectively (NULL skips copy) @0x3358–0x33f0, 0x34a4–0x34b4. **p3** = VALUE_INPUT (`0x1`), `value.a = w3`, `value.b = w5` @0x34b0. | Signature `fw_util_verify_init_ext(name1, check_path, name2, arg3, name3, arg5)`. If `x1` non-NULL, opens it with **`"wb"`** (rodata 0x1078) and closes it @0x3274–0x329c: creates/truncates the path before the TA call; fails `-1` if open fails. No output param; returns raw invoke ret. |

**Cmd 3 reference** (`fw_util_verify_init` 0x2fc0 / invoke 0x3170): `paramTypes = 0x0d` (0x313c) → p0 =
registered partial INPUT, 32-byte name shm (flags=1); optional second arg `check_path` opened `"wb"`
(truncates/creates) before session open @0x2ff8–0x3020. Live `[LIVE]` cmd 3 with `djita` returned ret=0
([n3-tee-fw-verify-ta.md](n3-tee-fw-verify-ta.md) §0).

**Cmd 2 reference** (`fw_util_verify_load2ion` 0x2d20 / invoke 0x2ef0): `0x11df`; p0 registered partial
**INOUT** fd-backed shm size `*size`; p1 32-byte name shm input; p2 VALUE_INPUT a=chunk fourcc; p3
VALUE_INPUT a=1; on success writes `*size = p0.size` (0x2f3c–0x2f40). Live oracle results and the
post-invoke sampled-region zeroing are in [n3-tee-fw-verify-ta.md](n3-tee-fw-verify-ta.md) §0. (The live
cmd-2 result shows `ret=0` for genuine containers and distinct error codes for name/payload/magic
tampering; sampled regions came back zero on success and failure alike — no plaintext exposure proven.)

**Caller state machine — `dji_fw_verify_file` @`libfw_util.asm` 0x2970–0x2d98 [STATIC]**

The 8-argument caller (`x0` input path, `x1` image name, `w2` chunk/arg3, `x3` output path, `w4` buffer
size selector in MB-like units (0 → 0x02000000), `x5` name2, `w6` value arg, `x7` name3) does:

1. Copy `x0` input path and `x1` image name to 512-byte stacks; `fopen(input,"rb")` (0x29e8–0x29f8).
2. If `x5 | x7 != 0`: `fw_util_verify_init_ext(name1=x1, path=x3, name2=x5, w3=w6, name3=x7, w5=w6)`
   (0x2a28–0x2a48 — the caller passes the same `w6` for both p3 values). Else:
   `fw_util_verify_init(name=x1, path=x3)` (0x2a90). The wrapper creates/truncates `x3` with `"wb"`.
3. Allocates an ION buffer (heap mask 4, align 0x10, 0x2ac0–0x2b18), then loops reading the input file
   in chunks into that ION buffer and calling
   `fw_util_verify_update(fd = shared fd, buf = mapped ptr, &chunk_size, w3 = w2 chunk/arg3,
   x4 = x3 output path, w5 = 1)` (0x2c04–0x2c28).
4. Calls `fw_util_verify_final()` after the loop (0x2c4c) and also on most error paths after a successful
   init (e.g. 0x2ce0, 0x2d0c); success returns 0, failures return `0xff0000xx` codes.

**Intended order:** `init` (cmd 3) **or** `init_ext` (cmd 6) → zero or more `update` (cmd 4) → `final`
(cmd 5). `init_ext` is only chosen by this caller when name2/name3 are provided; `init` otherwise.
Cmd 4's p1 `value.b` is `1` in this caller (`w5=1`), selecting the append-to-output-path branch;
`w5=2` would make `value.b=0` and skip output-file writing.

**Cmd 4 output/decrypt `[HYPOTHESIS]`:** cmd 4's p0 is **INOUT** and the wrapper writes the post-invoke
buffer contents to the output path on success (`fwrite(x1, newsize, ...)` helper 0x3770). This suggests
the TA may place processed/decrypted chunk bytes into the ION buffer. It is not proven: the live cmd-2
runs showed sampled ION regions zeroed after the invoke, and cmd 4 has never been run live on this unit.
Any cmd 4 test that produces non-zero buffer data should be treated as potentially sensitive plaintext.

### 1.4 TA2 updated layout table & safe probe plan

| Cmd | Wrapper | paramTypes | Raw `tee_probe2 ta2` spec (proposed; **not executed**) | Risk / precondition |
|---|---|---|---|---|
| 1 | `fw_util_load` | `0x11dd` | `ta2 1 I:<file>:4:1 s:0:<name≤31> M5:0:<hexlen> m5:0:20 v1:<arg3>:0 v1:<arg4>:0 D:0:40` | **DO NOT RETRY on lab N3**: live `0xffff3024` TARGET_DEAD + RPC/reboot hazard. Static study of real DSP-firmware format first; only on disposable unit with recovery/re-entry ready. |
| 2 | `fw_util_verify_load2ion` | `0x11df` | `ta2 2 I:<container>:4:3 s:0:<name32> M7:0:<hexlen> m5:0:20 v1:<fourcc>:0 v1:1:0 D:0:40` | Already live-established verify oracle; post-invoke ION content zeroed in sampled regions. |
| 3 | `fw_util_verify_init` | `0x0d` | `ta2 3 s:0:<name≤31> m5:0:20` | Live `[LIVE]` ret=0 with `djita`; raw probe avoids wrapper `"wb"` file truncation. May reset/initialize TA state. |
| 4 | `fw_util_verify_update` | `0x1f` | `ta2 4 I:<file>:4:3 M7:<off>:<hexlen> v1:<chunkarg3>:1 D:<off>:<hexlen>` (use `v1:...:0` for wrapper `w5==2`) | Untested. Needs valid previous init/state; TA-global state; ION fd-backed INOUT; possible plaintext in buffer; serialize. |
| 5 | `fw_util_verify_final` | `0x0000` | `ta2 5` (no params) | Untested. No args, no file I/O; finalizes/consumes TA streaming state; one invocation only after approval, with timeout+log+`ps` check. |
| 6 | `fw_util_verify_init_ext` | `0x1ddd` | `ta2 6 s:0:<n1> m5:0:20 s:20:<n2> m5:20:20 s:40:<n3> m5:40:20 v1:<a3>:<a5>` | Untested. Three 32-byte names + `{a3,a5}`; wrapper-side `"wb"` truncation avoided by raw probe. State-initializing; serialize. |

**Notes for probe design [STATIC]:**

- For cmd 1 p0 (fd-registered input) the wrapper sends the **original** length, not the kernel
  page-rounded size: it resets `.size` back to `size` after registration (0x2b80–0x2b9c). The live
  cmd-2 wrapper does the same size reset (0x2e18–0x2e38), which is why the raw probe size matching the
  file size is the right wire value. (A session note claimed the aligned size should be sent; the
  disassembly and the successful cmd-2 live runs using the file size point to the original length.)
- For cmd 4, `tee_probe2`'s `I:` loads a **file** into the ION buffer; to test an arbitrary chunk without
  a device-side test file, an ION hex-preload spec is needed (see §4). `M7:<off>:<len>` selects the
  window. The wrapper's `x1` buffer pointer is not a TA parameter; the TA sees only the fd-backed shm.
- Cmd 4/5/6 are stateful. Because each wrapper makes a fresh TEEC session, the probe must invoke
  init/init_ext and final in **separate `tee_probe2` processes** in the intended order, matching the
  wrapper; do not interleave with other TA2 users. Cmd 5 without prior init may simply return an error,
  but its exact TA-side effect is unknown.
- **Offline first step for cmd 1:** extract the real DSP firmware path
  `/vendor/firmware/dspf/dsp_bandwidth_fw/ss_dsp*.fw` from an archived N3 firmware image (not present
  in `/tmp/zv900/vendor_img`, which only has `gps.default.so`) and compare its header/size with the
  `dspimage` name contract; this is purely host-side/read-only and avoids risking the lab unit.

---

## 2. TA1 (`amt`, UUID `e91c9402-64a0-470f-88e7-bf5d3c606b6a`) — remaining commands

### 2.1 Updated summary table

All paramTypes below were re-derived from the wrapper disassembly (`TEEC_Operation` paramTypes nibbles
LSB-first; `0xd`=registered partial INPUT, `0xe`=registered partial OUTPUT, `0xf`=registered partial
INOUT, `0x1`=VALUE_INPUT, `0x2`=VALUE_OUTPUT, `0`=NONE) [STATIC].

| Cmd (dec/hex) | Wrapper @ libamt_util | paramTypes | Exact wrapper parameters | Fixed sizes / wrapper behavior | Caller / gate [STATIC] | Live status [LIVE/REPLAY] | Class |
|---|---|---|---|---|---|---|---|
| **11** (`0x0b`) | `dji_export_secondary_key` @0x85c0 (invoke 0x8730) | **`0xff`** (0x8700) | p0 = reg partial **INOUT** `{size=arg w1 in_len, off=0}`; p1 = reg partial **INOUT** `{size=0x10, off=0}` | shm_A alloc **14 B** flags=3; `memcpy(shm_A, in, in_len)` with **no bounds check** (0x86d0; library caller must keep `in_len ≤ 14`); shm_B alloc 16 B flags=3; success copies **16 B** to `out` and writes `*out_len=16` (0x8754–0x8764). No fixed input content/size gate in wrapper. | **No caller** in any pulled/disassembled binary (only exported symbol in libamt_util.so; no thunk/import in libdji_secure/dji_sec). | All tested layouts/content → **`0xffff0006`**: 0xff shape with 14 B zeros/serial/board/names; 0xed shape with 4/5/6/14/20 B names. | **Sensitive key-export oracle — do not invoke.** Parked pending caller/state evidence (no keyrepo pack on unit, cmds 65/67 `0xffffffff`). |
| **54** (`0x36`) | `dji_device_bind_get_security_sn` @0xc5d0 (invoke 0xc738) | **`0xed`** (0xc710) | p0 = reg partial **INPUT** `{size=arg w1 in_len}`; p1 = reg partial **OUTPUT** `{size=arg w3 out_len}` | Sizes are pure caller args; shm_in flags=1, shm_out flags=2; success `memcpy(out, shm_out, out_len)` — **does not read back actual size** and no fixed constants. | No caller in pulled binaries; only exported thunk `sec_tee_dji_device_bind_get_security_sn` @libdji_secure 0x20b80 → PLT 0x678d0, with no `bl` call site. | `0xffff0006` for in/out (0x10,0x20), (0x20,0x40), 14 B serial/out 0x20. | **Sensitive identity oracle — do not invoke.** Unexplained bad-params; needs real caller from another binary or state. |
| **63** (`0x3f`) | `dji_generate_device_passwaord_flyctrl_mac` @0xcd70 (invoke 0xcedc) | **`0xed`** (0xceac) | p0 = reg partial **INPUT** `{size=arg w1 in_len}`; p1 = reg partial **OUTPUT** `{size=0x10}` | p1 fixed 16 B (rodata 0x2600 @0xcecc); shm_in flags=1, shm_out alloc 32 B flags=2; success copies 16 B MAC to `out` (0xcf00–0xcf08). No wrapper input length check. | `sec_cmd_dp_send_flyctrl_req` @libdji_secure 0x2d3b0: requires `*resp_len > 0x1e` (`>30`), sets `*resp_len=0x1f` (31), builds first bytes `[0]=0x0f`, `[1..4]=01 00 00 00`, `[5]=w0`, `[6]=w1` (0x2d420–0x2d444), then calls wrapper with **`in_len = 0x1f−0x10 = 0x0f = 15`** and `out = req+0x0f` (0x2d448–0x2d458). So the real contract is a **15-byte input** + 16-byte MAC in a 31-byte message. | `0xffff0006` for 14 B zeros/serial/board (`m5:0:e m6:100:10`); 15-byte contract **untested**. | **Sensitive MAC oracle — do not invoke without approval.** Static correction: live tested 14 B, caller uses 15 B. |
| **25** (`0x19`) | `https_client_sign` @0xa650 (invoke 0xa7bc) | **`0x1ed`** (0xa77c) | p0 = reg partial **INPUT** `{size=arg w3 data_len}`; p1 = reg partial **OUTPUT** `{size=0x100 offset 0}`; p2 = **VALUE_INPUT `{a=arg w0, b=arg w1}`** | p1 fixed **256 B** (0xa730/0xa798); writes actual p1.size read-back to `*arg x5` and copies actual bytes to `sig_out` (0xa7e0–0xa7f4). No fixed p0 size or selector constraints in wrapper. | DUSS selector 0x10 path: `sec_cmd_comm_network_event_handler` @libdji_secure 0x2a3d4–0x2a54c → `sec_cert_req_rsa_sign` @0x23cf0 (entry ops slot +0x78) → `cert_req_rsa_sign` @0x24690 (requires entry type 0, sign-legal flag @+0x16, status @+0x48==2) → `sec_tee_network_rsa_sign` @0x20c70 (hard-gates cert id `w0==1`) → `https_client_sign`. `a = u32 @payload+0xe`, `b = u32 @payload+0x12`, `data_len = u16 @payload+0x16`, `data @payload+0x18`; `sign_type @+0xa` must be 0. Cert-list global @0x6d260 is not set by pulled binaries [STATIC inference in trackR6]. | `0xffff0006` on both the initial wrong-order attempt and the **wrapper-exact order** attempts with 5 B `"HELLO"`, a/b = (0,0) and (1,0). | **Sensitive device-key RSA signing oracle — do not invoke.** Unknown a/b selectors or minimum/expected data length; exact wrapper layout is solved. |
| **9** (`0x09`) | `dji_generate_active_mac` @0x7920 (invoke 0x7adc) | **`0xedd`** (0x7aa0) | p0 = reg partial **INPUT** `{d1, size=arg w1 l1}`; p1 = reg partial **INPUT** `{d2, size=arg w3 l2}`; p2 = reg partial **OUTPUT** `{size=0x20}` | p2 fixed **32 B** (rodata 0x25a0 @0x7ad0), flags=2; **wrapper copies only 16 bytes** from p2 shm (`ldr q0; str q0` @0x7b00–0x7b08) to caller's out pointer. Input lengths caller-supplied, no wrapper gate. | `sec_cmd_act_send_auth` @libdji_secure 0x26ab0: builds a 154-byte (`*len=0x9a`) message buffer, calls cmd 9 @0x26bd0 with **`d1=buf`, `l1 = 0x9a−0x10 = 0x8a = 138`**, **`d2=buf+0x29`**, **`l2 = byte [buf+0x28]`** (a 1-byte field from the caller arg `w5`), `out=buf+0x8a`; total 154 B = 138 + **16-byte MAC** field. DUSS caller `dji_sec` @0xd3cc passes request-derived lengths/bytes. | `0xffff0006` with `l1=14`, `l2=16` (`x_c9_mac.log`); the **0x8a** l1 contract is untested. | **Sensitive MAC oracle — do not invoke without approval.** Static correction: l1 is 0x8a and the protocol-visible MAC is 16 B (wrapper's 32 B shm but 16 B copy). |
| **94** (`0x5e`) | `country_code_get` @0xfdb0 (invoke 0xfed4) | **`0x0e`** (0xfeb0) | p0 = reg partial **OUTPUT** `{size = *(u32*)arg x1, off=0}` | shm flags=2; on invoke success copies **capacity** `*out_len` bytes (not actual size read-back) to `out` (0xfef8–0xff04); returns invoke ret. No other params. | `sec_country_code_get` @libdji_secure 0x2e600: requires `*out_len > 3` (`cmp w8,#3; b.hi` @0x2e620–0x2e628), else returns 0xe4; sets `*out_len=4`, clears 4 bytes @0x2e678–0x2e684, calls wrapper with **capacity exactly 4** @0x2e688; on ret 0 sets byte[1]=3 @0x2e6ec–0x2e6f0; on error sets byte[0]=0xc6, returns 0xe4. | Cap 4 → **`0xffff0007`**; caps 5/6/8/0x10/0x20/0x40 → `0xffff0006` (all archived logs). | **Read-only** (single output buffer, no write-looking params). Exact capacity **is 4**; prior "still unsolved" note is superseded. `0xffff0007` is a TA-side state/data response, not proven to be "SHORT_BUFFER". |
| **33** (`0x21`) | `sec_debug_generate_internal_msg` @0x64e0 (invoke 0x6620) | **`0xe1`** (0x65f0) | p0 = **VALUE_INPUT `{a=arg w0 type, b=0}`**; p1 = reg partial **OUTPUT** `{size=*arg x2 out_len, off=0}` | shm flags=2, buffer memset to 0 @0x65e0; returns `0xffff000c` if TA-returned p1.size actual > capacity @0x6644–0x6658; on success copies actual bytes and writes `*out_len=actual`. | `sec_cmd_dbg_misc_event_handler` @libdji_secure 0x2b440: subcmd dispatch; at 0x2b4f4 requires **payload length > 0x27 (≥40)**, takes **type = u32 @request+0x24**, capacity = `*resp_len−1`, calls cmd33 @0x2b798; on success resp[0]=0, `*resp_len=out_len+1`; on error resp[0]=0xf0 (1 byte) @0x2b7ec–0x2b7f8. Live calls used types 0,1,2 (batch4 swept 0..7 but only logs 0/1/2 are archived). | type 0 (`cap 0x40`) → `0xffff0006`; type 1 (`cap 0x100`) and type 2 (`cap 0x400`) → **`0xffffffff`**, output all zeros (`t_c33_t0.log`, `u_c33_t1.log`, `u_c33_t2.log`). | **Sensitive secure-debug generate step — do not invoke.** Layout accepted for types 1/2; state-gated (`sec_debug_state=0`). |
| **34** (`0x22`) | `sec_debug_verify_internal_msg` @0x66c0 (invoke 0x6860) | **`0xdd`** (0x6824) | p0 = reg partial **INPUT** `{msg1, size=arg w1 l1}`; p1 = reg partial **INPUT** `{msg2, size=arg w3 l2}` | Both shms flags=1; no output param; verdict is invoke ret. Caller contract l2 fixed 0x73. | `sec_cmd_dbg_misc_check_internal_request` @libdji_secure 0x2b950: checks `msg2[0]==0` @0x2b974–0x2b978 and `len2 > 0x73` @0x2b9c8–0x2b9cc, then invokes wrapper with `(msg1=x0, len1=w1, msg2=x2+1, len2=0x73)` @0x2ba0c–0x2ba14. `dji_sec` caller @0x9f48–0x9f58 passes `msg1=config struct +0x14`, `len1=[config+0x34]`, `msg2=DUSS peer reply at sp+0x90`, `len2=[sp+8]`. | `0xffff0006` with msg1 = 104-byte CBPR message, msg2 = 0x73 zeros (`v_c34_cbpr.log`). | **Sensitive secure-debug verify step — do not invoke.** Real msg1 length/content is config-derived (not a fixed static constant); msg2 is 0x73 bytes after a leading 0 status byte. |
| **26** (`0x1a`) | `https_check_private_key` @0xa850 (invoke 0xa9bc) | **`0x2dd`** (0xa980) | p0 = reg partial **INPUT** `{data1, size=arg w1 len1}`; p1 = reg partial **INPUT** `{data2, size=arg w3 len2}`; p2 = **VALUE_OUTPUT** → `*arg x4` | Both input shms flags=1; no fixed sizes; returns invoke ret in w0. | Thunk `sec_tee_network_check_private_key` @libdji_secure 0x20ca0: gates selector `w0==1`, passes `(x1,w2,x3,w4)` to wrapper with local result pointer, then **returns the result value (value.a), not the invoke ret**; initializes result 0. No call site in pulled binaries (exported only). | (16 B zeros, 16 B zeros) → `0xffff0006`, value.a=0 (`v_c26_zeros.log`); (885 B cert, 885 B cert), (885 B cert, 16 B zeros), (16 B zeros, 885 B cert) → **ret 0, value.a=1 in all three** (`x_c26_certpair.log`, `y_c26_cert_zeros.log`, `y_c26_zeros_cert.log`; note `0x375 = 885` bytes). | **Caution / check-key oracle.** Layout accepted for cert-sized inputs; result semantics (success vs error flag) unproven and non-discriminating in the tested pairs. Do not invoke new variants without approval. |
| **47** (`0x2f`) | `dji_ssd_get_info` @0x9e10 (invoke 0x9f44) | **`0x2e`** (0x9f1c) | p0 = reg partial **OUTPUT** `{size=0xdc0}`; **p1 = VALUE_OUTPUT** (reads `p1.value.a` @0x9f68 → count) | p0 fixed **3520 B** (0xdc0; rodata 0x2690) = **32 × 110-byte records** (`0x6e`); shm flags=2; on success writes count to `*arg x1` and copies `count * 0x6e` bytes from shm to `out` (no wrapper upper-bound check on count; expected ≤32). | `sec_tee_ssd_get_device_ssd` @libdji_secure 0x21890 calls wrapper @0x218f0 with 3520-byte stack buffer and count pointer; DUSS `sec_cmd_ssd_command_handler` @_dp_handler 0x2f1e0 (subcmd case @0x2f27c) reaches it. | **Not live-tested** (no log in archive). | **Read-only info read.** Probe needs **no NONE slot**: `m6:0:dc0 v2` (trackB's `n v2` example was wrong). |
| **77** (`0x4d`) | `model_get_info` @0x11090 (invoke 0x1120c) | **`0x200e`** (0x111dc) | p0 = reg partial **OUTPUT** `{size=8}`; p1/p2 = **NONE**; **p3 = VALUE_OUTPUT** | p0 fixed 8 B (`mov w8,#8` @0x1118c), flags=2; returns p3.value.a (0 = ok, copies 8 B to `out`; non-zero status returned, logs); NULL `out` returns 0x23 before invoke. | No caller in pulled binaries; exported wrapper only. | Not live-tested. | **Read-only** (8-byte info + status); needs NONE-slot tool support. |
| **78** (`0x4e`) | `model_gen_req_msg` @0x113f0 (invoke 0x115a8) | **`0x20e1`** (0x11578) | p0 = **VALUE_INPUT `{a=arg w0 sel, b=0}`**; p1 = reg partial **OUTPUT** `{size=0x160}`; p2 = **NONE**; p3 = VALUE_OUTPUT | p1 fixed 352 B (0x160); wrapper checks `out != NULL`, `capacity_ptr != NULL`, `*capacity_ptr > 0x15f` else `0xffff000c` @0x11454–0x1145c; after success requires p3.value.a==0 and p1.size actual==0x160, copies 352 B, sets capacity=352, returns status. | No caller in pulled binaries. | Not live-tested. | **Generate/compute; no write params visible.** Caution/no live test without caller context; needs NONE slot. |
| **79** (`0x4f`) | `model_verify_auth_msg` @0x11670 (invoke 0x1181c) | **`0x20d1`** (0x117ec) | p0 = **VALUE_INPUT `{a=arg w0 sel, b=0}`**; p1 = reg partial **INPUT** `{size=0x160}`; p2 = **NONE**; p3 = VALUE_OUTPUT | p1 fixed 352 B; wrapper checks `msg != NULL` and `size > 0x15f` else `0xffff000c` @0x116c4–0x116d0; memcpy 352 B from input; result = p3.value.a returned (0 success). | No caller in pulled binaries. | Not live-tested. | **Verify oracle** (auth-message verification); needs NONE slot; no visible state write. |
| **100** (`0x64`) | `anti_rs_get_rs_info` @0x11ff0 (invoke 0x1217c) | **`0x200e`** (0x12148) | p0 = reg partial **OUTPUT** `{size=0x80}`; p1/p2 = **NONE**; p3 = VALUE_OUTPUT | p0 fixed **128 B** (`mov w8,#0x80` @0x120ec), flags=2; status in p3.value.a; if status 0 copies 128 B to `out`; NULL out returns `0xffffffff` before invoke. | `sec_cmd_anti_rs_get_info` @libdji_secure 0x27a10 and `sec_cmd_anti_rs_get_uav_info` @0x27c10 call thunk `sec_tee_get_rs_info` @0x20a60 → wrapper, with 128-byte stack buffer; no input args. | Not live-tested. | **Read-only** (128 B RS info + status); needs two NONE slots. |
| **102** (`0x66`) | `anti_rs_verify_rs_info` @0x12490 (invoke 0x12638) | **`0x200d`** (0x125e8) | p0 = reg partial **INPUT** `{size=0x80}`; p1/p2 = **NONE**; p3 = VALUE_OUTPUT | p0 fixed **128 B**, flags=1; wrapper copies 128 B from `info` (arg pointer must be non-NULL else -1); returns p3.value.a (verdict; logs if nonzero). | No caller in pulled binaries (exported thunk `sec_tee_verify_rs_info` @0x20a80). | Not live-tested. | **Verify oracle** (128 B input); needs two NONE slots. |
| **103** (`0x67`) | `anti_rs_get_fc_state` @0x12700 (invoke 0x127e0) | **`0x2002`** (0x127b8) | p0 = **VALUE_OUTPUT**; p1/p2 = **NONE**; p3 = VALUE_OUTPUT | No memrefs. On success stores p0.value.a to `*arg x0` and returns p3.value.a (status); returns invoke ret on error. | No caller in pulled binaries (exported thunk `sec_tee_get_last_fc_state` @0x20a90). | Not live-tested. | **Read-only** (state + status); needs two NONE slots. |

### 2.2 Corrections / additions to the existing layout tables

- **Cmd 47 does not need a NONE slot.** `paramTypes 0x2e` places VALUE_OUTPUT at p1 (immediately after
  p0); it is not a p3-with-gap layout. Correct probe: `tee_probe 2f m6:0:dc0 v2 d:0:dc0`.
- **Cmd 9:** the protocol uses a **16-byte** MAC field at `buf+0x8a` in the caller's 154-byte message
  even though the wrapper requests a 32-byte p2 shm; the wrapper copies only the first 16 bytes
  (0x7b00–0x7b08). The first input length in the real caller is fixed **0x8a** (`*len − 0x10` after
  `*len=0x9a` at 0x26b38); the live attempt used `0xe` (14).
- **Cmd 94:** exact capacity is **4** (from the caller gate and set at 0x2e678–0x2e684); the previous
  "exact capacity still unsolved" note is superseded. The live return for cap 4 is `0xffff0007`; note
  `[EXTERNAL]` standard OP-TEE names `0xFFFF0007` `TEE_ERROR_BAD_STATE`, whereas prior notes called it
  SHORT_BUFFER — the raw code and origin=4 are the reliable facts; semantics remain unproven.
- **Cmd 63:** real caller input length is **15 (`0x0f`)**, not 14; first 7 bytes are built as
  `0f 01 00 00 00 <w0> <w1>` (rest of the 15-byte prefix is whatever the caller's buffer holds; likely
  zero-filled). Output MAC is 16 B.
- **Cmd 25:** live test `w_c25_sign.log` had the **wrong param order** (`v1:0:0` first); the later
  `x_c25_sign00/10.log` used wrapper-exact order (`h`, `m5`, `m6`, `v1`) and still returned
  `0xffff0006`. Thus the failure is not merely param order; valid `a/b` selectors and/or data
  length/content are unknown. All wrapper constraints are static from 0xa650–0xa814: p1 fixed 0x100,
  p0 size caller `w3`, p2 `{a=w0,b=w1}`.
- **Cmd 33:** real DUSS gate is payload length `> 0x27` (≥40), type at request offset `0x24`, response
  capacity `*resp_len−1`; wrapper returns `0xffff000c` if TA actual exceeds capacity. Live type 0 is
  rejected as bad parameters; types 1 and 2 reach a TA state error `0xffffffff` with zeroed output.
- **Cmd 34:** real caller passes `msg2 = peer_reply+1` with fixed `len2=0x73` and requires
  `peer_reply[0]==0`; `msg1/len1` come from a config structure (not the 104-byte CBPR message tested
  live), so the live bad-params result does not mean the wrapper layout is wrong.
- **Cmd 26:** live "cert" inputs were **885 bytes** (`m5:...:375` is hex 0x375 = 885), i.e. the full DER
  certificate, not a truncated 375-byte slice. Both input slots were tested with cert/zeros; all
  combinations containing the 885-byte cert returned invoke ret 0 with `value.a=1`; 16 B zeros/zeros
  returned `0xffff0006`. Result semantics remain unknown (no caller in pulled binaries; the thunk
  returns `value.a` directly).

### 2.3 Sensitive/state-changing classification for the remaining TA1 items

No remaining wrapper exposes an obvious write/lock/RPMB/efuse parameter, but the TA internals are
opaque (the TA container is encrypted) and several are clearly secrets or secure-debug flows:

- **Sensitive — do not invoke without explicit approval:** cmd 11 (key export), cmd 25 (device RSA
  signing oracle), cmd 54 (security SN), cmd 63 (device-password/flyctrl MAC oracle), cmd 9 (active MAC
  oracle), cmd 33/34 (secure-debug enable message generate/verify, state-gated), cmd 26 (private-key
  check oracle; result semantics unclear).
- **Low-risk read/verify candidates for a future approved layout pass:** cmd 94 (read-only, exact
  capacity 4 already known; further live testing adds no value), cmd 47 (SSD info read; needs no tool
  patch), cmd 77 (8-byte model info), cmd 100 (128-byte RS info), cmd 102 (128-byte verify), cmd 103
  (FC state read) after NONE-slot support is added. Cmd 78/79 are generate/verify compute with no
  write-looking params and no known caller; treat as cautious/needs caller context rather than
  automatic.
- Commands already known to be write/state-changing from prior tracks (not retested here): cmd 0
  `efuse_pro`, 6 `rpmb_key_inject`, 7/17 unrd writes, 14 `dji_active_rpmb_set`, 64 keyrepo update, 84
  `dji_rpmb_anti_msg`, 88 delete flyctrl filter, 92/96/101/104/114 lock/license/anti_rs/password writes.

---

## 3. Device-secret oracle — TA1 cmd 48 `cloud_get_device_secret` and DUSS selector 0x20

### 3.1 Static wrapper and caller path

**TA wrapper** `cloud_get_device_secret` @`libamt_util.asm` 0xcb60–0xcd64 [STATIC]:

- `paramTypes = 0xee1` (`mov w8,#0xee1` @0xcc90; stored @0xccbc) → **p0** VALUE_INPUT
  `{a=arg w0 type, b=0}`; **p1** registered partial OUTPUT (`0xe`) size `w2` (shm flags=2);
  **p2** registered partial OUTPUT (`0xe`) size `*(u32*)x4` (shm flags=2); p3 NONE.
- Signature `cloud_get_device_secret(u32 type, void *out1, u32 size1, void *out2, u32 *size2)`.
- On success: copies `size1` bytes from shm1 to `out1` @0xccec–0xccf8; reads shm2 buffer/size
  (`ldp x1,x8,[sp,#8]` @0xccfc), writes the actual size to `*size2` @0xcd08, copies actual bytes to
  `out2` @0xcd0c. No normal-world derivation or filtering on `type`.
- Errors: setup returns `-1`/printf; invoke failures return the raw TA ret; logs via libamt messages.

**Real caller chain** [STATIC]:

- DUSS cid `0x36` → `sec_comm_command_handler` (dji_sec 0xb4f0) → `sec_cmd_comm_event_handler`
  (libdji_secure 0x28980) → subcmd `4` → `sec_cmd_comm_network_event_handler` @0x2a070 (verified
  numbering 4=network, 5=rpmb_clear, 6=license_auth).
- Selector dispatch @0x2a0e8–0x2a108; selector `0x20` jumps to 0x2a2e0 → helper
  `network_req_device_secret` @0x2a5e0 (inlined in the handler, no separate symbol):
  - `dev_info_is_encrypted` @0x21e40 runs `system("cat /proc/cmdline | busybox grep mp_state=engineer")`
    and returns 1 when the command fails (i.e. non-engineering cmdline) @0x21e48–0x21e58. Live unit
    therefore takes the encrypted (TA) branch.
  - Encrypted branch @0x2a630–0x2a644: `type = *(u32 *)(payload+6)` (unaligned `ldur w0,[x21,#6]`),
    `out1 = stack nonce[16]`, `size1=16`, `out2 = stack secret[16]`, `size2=&16`, calls
    `sec_tee_network_get_device_secret` (thunk @0x20d20 tail-calls `cloud_get_device_secret`).
  - On TA success: `dev_info_get_product_sn` copied to `resp+3` @0x2a6c8–0x2a6d8; `resp[1..2]` u16
    serial length; `bin2hex(nonce,16)` → 32 ASCII hex at `resp+0x25`, u16 len `0x20` at `resp+0x23`;
    `bin2hex(secret,16)` → 32 ASCII hex at `resp+0x67`, u16 len `0x20` at `resp+0x65`;
    `*resp_len = 0xa7 = 167`; `resp[0]=0` @0x2a7e0–0x2a7ec.
  - On TA error: log `fail to get device secret from ta with error code 0x%x`, `resp[0]=0xc6`,
    `*resp_len=1` @0x2a69c–0x2a6a4.
  - Non-encrypted fallback @0x2a6ac–0x2a7f0: skips the TA, calls `dev_info_get_chip_sn` into `resp+3`,
    and `bin2hex`es the zero-initialized 16-byte nonce/secret stack buffers (both initialized to zero at
    0x2a6b4–0x2a6b8); `[STATIC]` reading implies this branch yields 32 ASCII `0` chars in each value
    field. Live response had non-zero fresh hex and the **product** serial, confirming the TA branch
    was taken on the N3 [REPLAY + STATIC].
- DUSS request framing: `data=0x040008002000000000000000` = `[0]=0x04` subcmd, `[1]=0x00`,
  `[2..3]=inner_len=0x0008`, `[4..5]=selector=0x0020`, `[6..9]=type=0` (u32, unaligned), `[10..11]=0`.
  Parent length checks `payload_len≥4` and `inner_len+4≤payload_len` @0x289a4–0x289c0.
- Response: raw 167 bytes, no added wrapper retcode; layout is
  `00 | 0e 00 | "<device-serial>" (14 B) | 18 zero pad | 20 00 | 32 ASCII hex nonce | 32 zero pad |
  20 00 | 32 ASCII hex secret | 32 zero pad` (live decode matches byte-for-byte per trackR6/R4).

### 3.2 Live observed behavior and known-pair material

- `[LIVE/REPLAY]` Direct TA cmd 48 (`tee_probe 30 v1:<type>:0 m6:0:10 m6:20:10 d:0:10 d:20:10`) returned
  **ret=0** for **type 0, 1, 2, 3, 4 and 0xff** (`t_c48_t0.log`, `u_c48_t0b.log`, `t_c48_t1.log`,
  `u_c48_t1b.log`, `u_c48_t2/3/4/ff.log` under `oracle-logs/device-full-20261219/`). Both outputs are
  16 bytes and **fresh on every call** (type 0 run 1 ≠ run 2; all other types also differ).
- `[REPLAY]` Offline parse of the archived logs: **8 archived TA cmd-48 pairs** (types 0 twice, 1 twice,
  2, 3, 4, 0xff), all 8 nonces distinct and all 8 secrets distinct; all 16 values distinct; no value
  equals its paired counterpart; none matches any value in the DUSS dump. Raw values are **not
  reproduced here**; they remain in the archived logs (treat as device-specific sensitive material).
- `[LIVE/REPLAY]` DUSS selector 0x20 (`duss-s4secret-dump-20261219.txt`) returned two archived
  **167-byte** responses; both decoded to the layout above with the 14-char product serial, u16 length
  fields 0x20, and 32 ASCII hex chars for each 16-byte value; all four values are distinct and differ
  from the direct-TA pairs. This also confirms that the DUSS path reaches the same TA cmd 48 oracle
  (fresh per call, not a static secret dump).
- `[REPLAY]` Simple offline relation checks against the 8 + 2 captured pairs found no hit for
  `secret` = MD5/SHA1/SHA256/SHA512/SHA3-256(nonce) (first/last 16 bytes or reversed), no
  `nonce XOR secret == 0`, and no HMAC-MD5/SHA1/SHA256 (first/last 16 B) with candidate keys
  `<device-serial>`, `<board-id>`, `<chip-sn>`, `zv300`, `e3t`, `zv300e3t` over
  nonce / `type||nonce` variants. **Scoped negative only:** this does not establish an absence of
  derivation from other inputs/key material.

### 3.3 Derivation inputs and offline/read-only analysis plan

- **Normal-world inputs to the TA call are only:** `type` (u32, attacker-controllable via DUSS
  payload+6 or the direct probe `value.a`), and the two output memref sizes (16/16 in the caller).
  No password, nonce, serial or secret is sent by the normal world [STATIC].
- **Likely TA-side inputs (not visible in pulled binaries; `[HYPOTHESIS]`):** a device-unique secret
  (efuse-fused or provisioned key material), a fresh nonce/random source (TRNG or counter), the type
  selector, and possibly device identity fields (chip/product SN). The TA container is encrypted
  (`IM*H`/`PRAK`/`TBIE`), so the derivation cannot be recovered statically from these artifacts.
- **Why it is an oracle, not a static secret dump:** type 0 produced different nonce and different
  secret on consecutive calls; all 16 output values are distinct. It behaves like a per-call
  challenge/derivative oracle (`HMAC(key, nonce||type)`-like is one unproven model). Treat captured
  pairs as sensitive device-specific output.
- **Proposed offline/read-only analysis (no device calls):**
  1. Re-parse all archived logs and DUSS dump; canonicalize binary (TA) and ASCII-hex (DUSS) forms;
     verify lengths, padding, serial fields and uniqueness (already checked for the 8+2 pairs).
  2. Search the archive for any additional captured (type, nonce, secret) pairs or logs from other
     units; compare across units if any exist to test whether the secret is device-unique.
  3. Test more offline KDF hypotheses only against known public identity strings/config values
     (e.g. type appended to key instead of message, board/chip serial concatenations, SHA-256/HMAC
     variants, AES-ECB/CTR with candidate 128/256-bit keys derived from identity strings); every
     negative must be reported as finite-space scoped only.
  4. Static/offline: inspect `dev_info_is_encrypted`/`dev_info_get_product_sn` and `dji_sec`/DUSS
     logging strings for any indication of what `type` values mean; inspect other firmware/binary
     artifacts (not just the pulled set) for the producer side that supplies the server-verifiable
     value; check whether the type selector is logged (`type is %d, nonce in device secret is %s`).
  5. Do **not** run new live cmd 48 or DUSS selector 0x20 invokes for this track; the oracle output is
     sensitive and the existing pair material is sufficient for offline work.

---

## 4. Review of `tools/root/tee_probe.c` and `tools/root/tee_probe2.c`

No shared tool files were modified; the following are the exact blockers and minimal interface changes
needed for the remaining layout tests.

### 4.1 Blockers found

| Tool | Blocker | Consequence |
|---|---|---|
| `tee_probe.c` and `tee_probe2.c` | **No explicit NONE-slot spec.** The parser assigns `params[nparams++]` only for `v1/v2/v3`, `m5/m6/m7`, `b5/b6/b7` specs; there is no token that advances a parameter slot with `ATTR_NONE`. | Cannot express any layout with a NONE hole before a later used param: TA1 cmds **77/78/79/100/102/103** (see table below). Cmd 47 is **not** affected (`0x2e` = p0 memref, p1 value-out). |
| `tee_probe.c` | Spec loop is `for (int ai = 2; ai < argc && nparams < 4; ai++)` (line 326). Once 4 param specs are seen, the loop stops and ignores remaining `h:`/`s:`/`d:` specs. | Any 4-parameter command whose preload/dump specs are appended after the params loses its dumps (e.g. cmd 66/72 style invocations). `tee_probe2.c` loops over all args and guards only param branches (lines 437–602), so it does not have this bug. |
| Both tools | After INVOKE they print only VALUE_OUTPUT/INOUT `a`/`b` (tee_probe.c lines 435–444; tee_probe2.c lines 631–640); they never print `params[i].b` for MEMREF_OUTPUT/INOUT parameters. | The TA writes the actual size back into the memref `b` field (libteec copy-back @0x273c note; wrappers cmd 24/33/66/78 rely on it); actual size is invisible in probe output. |
| `tee_probe.c` | No TA2 selector and no ION path; only TA1 + plain TEE shm. | Cannot drive TA2 cmd 1/2/4; use `tee_probe2` (which also defaults to TA1 when the first arg is not `ta2`, so it can run the TA1 layouts too). |
| `tee_probe2.c` | `I:PATH:MASK:FLAGS` parses `FLAGS` then ignores it (`(void)rflags`; alloc flags hardcoded 0, `REGISTER_FD` always sends only `fd` with 0/0/0), supports only one ION buffer, and only fills the ION buffer from an existing file — there is no way to preload hex bytes into the ION buffer. | For TA2 cmd 4 (fd-backed INOUT shm) you need an existing file on device or a new ION-preload spec; cannot use `h:`/`s:` to put controlled bytes into the ION buffer. The ignored FLAGS field is actually correct for the raw kernel ioctl (live `REGISTER_FD` returns EINVAL if size/flags are set at offsets 8/16), but the usage string is misleading. The plain TEE-shm fallback path is untested (see [n3-tee-fw-verify-ta.md](n3-tee-fw-verify-ta.md) §7). |
| `tee_probe2.c` | Only one `I:` buffer (`ion_buf` overwritten if second `I:` given); `M5/M6/M7` use the last `ion_shm_id`; `m5/m6/m7` use the 16 KB TEE shm. | Sufficient for one-fd-shm commands (cmd 1/2/4), but not two simultaneous fd-backed buffers. |

### 4.2 Minimal patches (snippets only — not applied)

**A. NONE placeholder (`n`) in both tools.** In `tee_probe2.c`, add a branch in the spec chain (e.g.
after the `v2` branch at line 450 and before the `m/M/b` branch at line 456); in `tee_probe.c` the same
branch can go before the `m/b` branch at line 346, but the loop must also be changed per B below:

```c
} else if (sp[0] == 'n' && sp[1] == 0) {      /* explicit ATTR_NONE slot */
    if (nparams < 4) {
        params[nparams].attr = ATTR_NONE;
        params[nparams].a = 0;
        params[nparams].b = 0;
        params[nparams].c = 0;
        nparams++;
    }
}
```

Usage after patch (cmd ids/lengths in hex):

```text
# TA1 p3-with-NONE layouts (proposed static layouts; no live run in this track)
tee_probe 4d m6:0:8   n n v2 d:0:8          # cmd 77 model_get_info (p0 out8, p3 vout)
tee_probe 4e v1:<sel>:0 m6:0:160 n v2 d:0:160   # cmd 78 model_gen_req_msg (p0 v1, p1 out352, p3 vout)
tee_probe 4f v1:<sel>:0 h:0:<352B> m5:0:160 n v2 # cmd 79 model_verify_auth_msg (p0 v1, p1 in352, p3 vout)
tee_probe 64 m6:0:80  n n v2 d:0:80        # cmd 100 anti_rs_get_rs_info (p0 out128, p3 vout)
tee_probe 66 h:0:<128B> m5:0:80 n n v2     # cmd 102 anti_rs_verify_rs_info (p0 in128, p3 vout)
tee_probe 67 v2 n n v2                     # cmd 103 anti_rs_get_fc_state (p0 vout, p3 vout)
# cmd 47 needs NO NONE slot:
tee_probe 2f m6:0:dc0 v2 d:0:dc0           # cmd 47 dji_ssd_get_info (0x2e = p0 out, p1 vout)
```

**B. `tee_probe.c` four-param parser fix.** Replace `for (int ai = 2; ai < argc && nparams < 4; ai++)`
(line 326) with `for (int ai = 2; ai < argc; ai++)`, and guard each parameter-consuming branch
(`v1/v3`, `v2`, `n`, `m/b`) with `&& nparams < 4` so `h:`/`s:`/`d:` specs after four params are still
processed. (No loop change is needed in `tee_probe2.c`; its branches already check `nparams < 4`.)

**C. Memref actual-size reporting in both tools.** After the existing value-output loop add:

```c
for (u32 i = 0; i < nparams; i++) {
    u64 at = invoke_arg_buf.params[i].attr;
    if (at >= ATTR_MEMREF_INPUT && at <= ATTR_MEMREF_INOUT) {
        out_str("param"); out_dec(i); out_str(" memref.size=");
        out_hex32((u32)invoke_arg_buf.params[i].b);
        out_str("\n");
    }
}
```

(For `ATTR_MEMREF_INPUT` the value is normally the requested size; for OUTPUT/INOUT it should show the
size written back by libteec/kernel. Verify on a known cmd 33/24 output.)

**D. ION preload for TA2 cmd 4 (optional interface need).** Add a spec processed **after** `I:` that
writes controlled bytes into `ion_buf` without needing a device-side test file, for example
`J:OFF:HEX`:

```c
} else if (sp[0] == 'J' && sp[1] == ':') {
    const char *p = sp + 2;
    u32 off = parse_hex(p);
    while (*p && *p != ':') p++;
    if (*p == ':') p++;
    if (ion_buf && off < ion_len) {
        u32 n = 0;
        while (p[0] && p[1] && off + n < ion_len) {
            int a = hex_nib(p[0]), b = hex_nib(p[1]);
            if (a < 0 || b < 0) break;
            ion_buf[off + n] = (u8)((a << 4) | b);
            n++; p += 2;
        }
        out_str("ion preload hex off="); out_dec(off); out_str(" n="); out_dec(n); out_str("\n");
    }
}
```

Without this, cmd 4 can still be tested in an approved session by using `I:` with a deliberately
chosen file already present on the device (the whole file is loaded into the ION buffer and
`M7:<off>:<len>` selects the window), but that requires a file write/push, which this track did not do.

### 4.3 Probe syntax impact summary

- **Blocked until `n` patch:** TA1 cmds 77, 78, 79, 100, 102, 103.
- **Not blocked:** TA1 cmd 47 (`m6:0:dc0 v2`), cmds 11/25/26/33/34/54/63/9/94 (all have contiguous params),
  TA2 cmds 1/2/3/4/5/6 (TA2 layouts have no internal NONE gaps before used slots).
- **Prefer `tee_probe2` for all new tests** (default TA1, `ta2` selector for TA2, ION support); it still
  needs the `n` patch and memref size print. Wrap every invocation in `timeout` + log and check `ps`
  afterward per H9.

---

## 5. Safe next tests and hazard summary

No live tests were performed in this task. The following are the proposed safe order once the parent
operator approves further device work.

### 5.1 Offline / host-only first (no device access)

1. **TA2 cmd 1 input study:** extract real `/vendor/firmware/dspf/dsp_bandwidth_fw/ss_dsp*.fw` from an
   archived N3 image and inspect its header against `IM*H` (TA2 container) and `dspimage`; do not use
   cmd 1 on the lab N3 until a reason for `0xffff3024` is understood.
2. **TA1 callers outside the pulled set:** search archived firmware images for imports/callers of
   `dji_export_secondary_key`, `dji_device_bind_get_security_sn`, `model_get_info`,
   `model_gen_req_msg`, `model_verify_auth_msg`, `anti_rs_verify_rs_info`, `anti_rs_get_fc_state`, and
   for the caller/config that supplies cmd 34's `msg1/len1` and cmd 33's type values.
3. **Cmd 48 offline pairs:** continue only with archived pair material; document finite negative
   checks without publishing raw secret values; look for additional units' pairs to test device-uniqueness.
4. **Probe tooling preparation:** add the `n` NONE-slot spec, `tee_probe.c` loop fix, memref-size print,
   and optional ION hex preload in a separate approved tool change (not done here).

### 5.2 Device tests requiring explicit approval (serialize; background timeout+log; `ps` check)

| Priority | Test | Exact proposed command (after tool patch where needed) | Risk / notes |
|---|---|---|---|
| Low | TA1 cmd 47 SSD info read | `timeout 15 tee_probe 2f m6:0:dc0 v2 d:0:dc0` | Read-only 3520 B info + count; no NONE patch needed. |
| Low | TA1 cmd 94 (no further sweep) | already have cap 4 (`tee_probe 5e m6:0:4 v2 d:0:4`) | Read-only; capacity 4 is exact; result likely state-gated. |
| Low–med | TA1 cmd 77/100/102/103/78/79 layout pass | probes in §4.2 after `n` patch | Read/verify/compute; start with cmd 77/100/103 (pure 8/128 B reads) and all-zero 128/352 B inputs for verify; stop on any unexpected non-zero/sensitive output; do not invoke cmd 78/79 repeatedly. |
| Med | TA2 cmd 5 alone | `timeout 15 tee_probe2 ta2 5` | No params/args/file side effects; may finalize/reset TA-global state; only after confirming no TA2 verification flow is active; check `ps` after. |
| Med–high | TA2 cmd 3/6/4 sequence | init cmd 3/6 with `m5:0:20` names, then cmd 4 with `I:<controlled-file>:4:3 M7:off:len v1:<arg3>:1 D:...`, then cmd 5 | Stateful TA-global flow; cmd 4 INOUT may return decrypted/processed bytes (sensitive); needs controlled ION file/preload; observe D dump and actual `M7` size; avoid concurrent TEE users. |
| **Blocked / do not run** | TA2 cmd 1 | — | Observed `0xffff3024` TARGET_DEAD, next OPEN_SESSION wedge/reboot hazard H9; retry only on disposable unit with recovery path and known-good DSP firmware. |
| **Do not run** | TA1 cmds 11, 25, 54, 63, 9, 33, 34, 26 new variants; cmd 48/DUSS selector 0x20 new invokes | — | Sensitive key/MAC/signing/private-key/secure-debug/device-secret oracles; outputs/state impact not fully characterized. |

### 5.3 Hazards / caveats

- **H9 (OP-TEE RPC wedge/reboot):** TA2 cmd 1 already produced a target-dead return and the session
  transcript correlates a following `OPEN_SESSION` wedge in `optee_handle_rpc` with a reboot. Keep all
  future TEE invokes backgrounded with `timeout`+log and check `ps` for D-state processes after each
  batch; do not start `tee-supplicant` while RPCs are pending.
- **TA global state across sessions:** every TA1/TA2 wrapper opens/closes its own TEEC session, so
  streaming/finalize state (TA2 cmds 3/4/5/6) and any other TA-internal state persist outside a
  probe's session. Serialize device access (H13) and avoid running cmd 4/5 while another verification
  could be active.
- **Sensitive output:** cmd 48 nonce/secret pairs, cmd 24 certificate/parse output, cmd 25 signatures,
  cmd 9/63 MACs, cmd 26 result, cmd 11/54 outputs, and cmd 33/34 debug messages must be treated as
  device-specific secrets; raw values are preserved in the lab archive, not in this finding.
- **Do not call the normal-world wrappers for these tests** unless the wrapper's side effects are
  intended: TA2 wrappers cmd 3/6 open the supplied path with `"wb"` (truncate/create) and cmd 4 with
  `w5==1` appends the post-invoke buffer to the path with `"ab+"`; raw `tee_probe2` avoids normal-world
  file I/O but not TA-side state effects.
- **Wrapper bugs/constraints (static):** cmd 11's `memcpy(shm_A, in, in_len)` overflows its 14-byte
  shm if a normal-world caller passes `in_len > 14`; cmd 47's copy loop trusts TA `count` up to 32
  records / no upper-bound check; cmd 9 copies 16 of its 32-byte output shm; cmd 54 copies caller
  `out_len` bytes without reading back actual size; cmd 94 copies capacity bytes. These matter if
  invoking the libraries via FFI rather than the raw probe.

---

*End of T06 report. Only this file was written; shared tools/docs were not modified and no commits
were made.*
