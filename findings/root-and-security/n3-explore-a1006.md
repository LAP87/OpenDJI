# N3 A1006/A100x I2C authentication-chip surface (exploration T18)

Target: DJI N3 goggles (`e3t_zv300`), firmware `01.00.0900`, kernel `5.4.123-rt59`.
Scope: static analysis of `/tmp/zv900/libdji_secure.so`, `/tmp/zv900/libdji_secure.asm`,
`/tmp/zv900/libdji_secure_syms.txt`, plus archived `libduml_hal.so`, `libamt_util.so`,
`dji_sys` and product images under `~/Projekt/opendji-archive/artifacts/`
and `~/Projekt/raven-work/zv900/rootfs/` (G2/ZV900). Live portion is a
read-only sysfs/`/dev`/config survey on the N3 over `ssh root@<lab-pi>` →
`adb shell` (`u:r:su:s0`, 2026-12-19). **No I2C transaction, no A1006/A100x API call,
no DUSS/TEE/DUML command, no setprop/reboot, and no device write was performed.**

## 0. Evidence labels and summary

| Label | Meaning |
|---|---|
| **[STATIC]** | Proven from the pulled binaries/images; addresses, strings and asm line numbers cited |
| **[LIVE]** | Observed on the N3 in this survey (read-only `ls`/`cat`/`readlink`/`getprop` only) |
| **[REPLAY]** | Read back from preserved archive artifacts |
| **[HYPOTHESIS]** | Inference not fully byte-proven |
| **[EXTERNAL]** | Standard Linux/AArch64/Android interface fact |

Key findings:

1. **[STATIC]** The A1006 driver is inside `/system/lib64/libdji_secure.so`. Its I2C
   slave address is hardcoded to **7-bit `0x50`** in the `a100x_host_*` and
   `a1006_duss_*` helpers. Transactions go through `libduml_hal.so`, which opens the
   path from the JSON config and issues **`ioctl(I2C_RDWR=0x0707)`** with per-message
   `i2c_msg.addr = 0x50`. Register addresses are **16-bit big-endian** and writes use
   a 4-byte-word protocol with a status poll on register **`0x0009`**.
2. **[STATIC]** The configuration path is `/etc/ac_config.json` → product key →
   `"ssd"` array → `"ssd external"` entry → `"auth_chip_config"`:
   `chip_type == "a1006"`, `conn_type == "i2c"`, `conn_data.device_name` and
   `conn_data.baudrate`. `parse_dev_config_file()` **hardcodes the product key**:
   `e3t_zv300` on the N3 library (`libdji_secure.so:0xe388`, asm `0x65d2c`),
   `e3t_zv902` on the G3/ZV902 library (`fw-1400zv902`, string 0x50492 file offset,
   ref `0x4a990`), and `full_pigeon_zv900` is present in the G2/ZV900 library.
3. **[STATIC]** The only A1006 entry shipped in the N3 (and G3) `/etc/ac_config.json`
   is under `eagle2_hg330_native`: external SSD, `/dev/i2c-4`, baudrate `400000`.
   There is **no `e3t_zv300` or `e3t_zv902` key**, and the `e3t_pm440` section contains
   only `ciu98_d` I2C devices at `dev_addr 42` (0x2a) on buses 1/6/8/12. Therefore
   the external-SSD A1006 path cannot find a config entry for the N3/G3 product
   names and fails before any I2C I/O.
4. **[LIVE]** On the N3 only six I2C adapters exist: `i2c-0`, `i2c-7`, `i2c-11`,
   `i2c-12`, `i2c-13`, `i2c-15`. **There is no `i2c-4` adapter**, no child device at
   address `0x50`, and **no `/dev/i2c-*` character nodes** (although
   `/sys/class/i2c-dev/i2c-*` exists with major 89). `i2cdetect` is not installed.
5. **[STATIC]** A1006 is used by the **external-SSD bind/verify** flow: a vtable
   `{name="a1006", host_init, verify=a1006_verify_device, bind=a1006_bind_device,
   host_deinit}` is populated by `auth_chip_init()` and called only for
   `"ssd external"` entries. Bind obtains 0x88 bytes from **TA command 46**
   (`dji_ssd_bind_external` in `libamt_util.so` @0x9bb0) and writes 80+56 bytes to
   chip registers `0x0100`/`0x0000`; verify performs one-way authentication, reads
   those 136 bytes back, and passes them to **TA command 45**
   (`dji_ssd_verify_external` @0x9940).
6. **[STATIC]** No N3 system/vendor binary other than `libdji_secure.so` itself
   imports `dji_ssd_*`/`sec_cmd_ssd_*` symbols; `dji_sec` has no SSD/A1006 imports.
   `dji_sys` imports only `a100x_v1_challenge`/`a100x_v1_verify_response` and uses
   them in AC103 platform code (`sys_ac103_mcu_judge`, file `sys_platform_ac103.c`)
   over a DUSS event, not over local I2C. `dji_sys` also registers local A1006
   challenge/verify copies through a `.data.rel.ro` function-pointer table.
7. **[STATIC]** `a1006_lock_device()` is a **stub returning 0** (@0x5e320, asm line
   63513). `a1006_auth_challenge()` generates 21 bytes from libc `rand()` seeded
   with `time(NULL)` (@0x5dd40, asm line 63130) — predictable PRNG, though the
   challenge is wrapped into an ECC challenge before use. Certificate verification
   uses SHA-224 + ECDSA over `uECC_secp224r1` with a hardcoded 56-byte P-224 public
   key at `.rodata` `0x18760`.

---

## 1. Static map of the A1006/A100x implementation

All addresses below are from `/tmp/zv900/libdji_secure.so`; `asm` line numbers refer
to `/tmp/zv900/libdji_secure.asm`.

### 1.1 I2C transport and HAL layer

| Symbol | Address (asm line) | Behavior |
|---|---|---|
| `a1006_duss_i2c_device_init` | `0x5b600` (60598) | Prints `"begin init i2c"`, calls `duss_hal_initialize(&g)`; on failure prints `duss_hal_initialize() error: %d` and returns `-15` |
| `a1006_duss_open_i2c_device` | `0x5b650` (60619) | Reorders arguments and calls `duss_hal_device_open(devname, &cfg, out)`; on failure returns `-15` |
| `a1006_duss_read_i2c_data` | `0x5b690` (60636) | Raw exported helper: sends low 16 bits of `w1` as a 2-byte big-endian register address to slave `0x50`, then reads `w3` bytes via `duss_hal_i2c_write_then_read`; returns `0` or `-13` |
| `a1006_duss_write_i2c_data` | `0x5b700` (60666) | Raw exported helper: `duss_hal_i2c_write(handle, 0x50, buf, len)`; returns `0` or `-14` |
| `a1006_duss_i2c_device_deinit` | `0x5b730` (60680) | Tail-calls `duss_hal_deinitialize` |
| `a100x_init_i2c_device` | `0x5d650` (62681) | Stores `device_name` at global `0x6d120`; `duss_hal_initialize(&g)`; builds stack config `{u32 baudrate @+0, u16 7 @+4, u64 0 @+8}` and calls `a1006_duss_open_i2c_device(devpath, host_conn@+0x26, &cfg)`; prints `"init a1006 i2c device"` / `"open a1006 i2c device"` / `"i2c device open success!"` |
| `a100x_host_init` | `0x5d750` (62746) | Requires config byte `[+1] == 0` (`conn_type=i2c`), else `-18`; forwards `device_name` at config+2, `baudrate` at config+0x22, connection struct at config+0x26 to `a100x_init_i2c_device` |
| `a100x_host_deinit` | `0x5d780` (62758) | Tail-calls `a1006_duss_i2c_device_deinit` |
| `a100x_host_readData` | `0x5b740` (60684) | Writes 2-byte BE register `w2`, then reads `len+2` bytes (2-byte prefix skipped by callers) |
| `a100x_host_writeData` | `0x5b7c0` (60716) | Splits payload into 4-byte words; each word is a 7-byte I2C write: `{reg_hi, reg_lo, 0x04, data[4]}` with register increased by 4 per word; polls status reg `0x0009` up to 20 × 10 ms; requires `len % 4 == 0`; errors `-14` write, `-16` length, `-17` timeout |
| `a100x_host_status` | `0x5b900` (60796) | Reads 2 bytes from reg `0x0009`; returns byte1 if byte0==1 and transfer ok, else `-1` |
| `a100x_host_writeData_2` | `0x5b980` (60829) | Raw `duss_hal_i2c_write(handle, 0x50, buf, len)` then polls status reg `0x0009` up to 20 × 10 ms (`byte0==1 && byte1==0`), else `-17` |

HAL implementation in `~/Projekt/opendji-archive/artifacts/zv300-0900/root/lib64/libduml_hal.so`:

- **[STATIC]** `duss_hal_attach_linux_i2c` @ `0x735c0` registers the Linux I2C device
  ops; source path string `hardware/dji/duml/hal/linux/i2c/linux_i2c.c`.
- **[STATIC]** `duss_hal_i2c_write` @ `0x669e0` dispatches ops+24;
  `duss_hal_i2c_write_then_read` @ `0x66a40` dispatches ops+40; `duss_hal_i2c_read`
  @ `0x669b0`; `duss_hal_i2c_write2` @ `0x66a10`; `duss_hal_i2c_set_rate` @ `0x66b00`
  (ops+48), `duss_hal_i2c_get_rate` @ `0x66a70` (ops+56).
- **[STATIC]** `duss_hal_device_open` @ `0x69c40` resolves the device name and calls
  the registered open handler at `0x73690`. For a master device
  (`config[5]==0`), the handler opens the path with `open(devname, O_RDWR)` at
  `0x736dc–0x736e4`, sets `I2C_TENBIT` via `ioctl(fd, 0x0704, flag)` where flag is 1
  only if `config[4]==10` (the A1006 caller passes `7`, so flag=0), and calls
  `linux_i2c_set_rate(handle, config[0])` at `0x73704–0x7370c`.
- **[STATIC]** Transaction helpers use Linux `I2C_RDWR` (`0x0707`):
  - `0x73b00` single read message (`flags=1`), `0x73be0` single write message
    (`flags=0`), `0x73cc0` write-then-read (two messages), `0x73db0` two-write
    messages. Each `i2c_msg` is `{u16 addr, u16 flags, u16 len, u16 pad, void *buf}`
    and the ioctl data is `{msgs*, nmsgs}`. The address is supplied per message
    (`0x50` for A1006).
  - `0x74040`/`0x74250` are additional register-style wrappers (build an address
    byte-string from `w2`/`w3`, then call the write2 / write-then-read helpers).
  - `linux_i2c_set_rate` @ `0x73ea0` and `linux_i2c_get_rate` @ `0x73f70` use
    ioctls `0x731` / `0x730`; the strings `"linux_i2c_set_rate"` (file offset
    `0x25078`) and `"linux_i2c_get_rate"` (`0x337ad`) identify them. Their kernel-side
    implementation was not inspected. `a100x` only invokes write/write-then-read,
    plus set-rate during open.

### 1.2 Logical register / command map (as used by the driver)

| Register (16-bit BE) | Access | Length | Driver function(s) | Meaning per logs / callers |
|---|---|---|---|---|
| `0x0009` | write-then-read 2 B | 2 | `a100x_host_status`, `a100x_host_writeData`, `a100x_host_writeData_2` | Status poll: success when byte0=`0x01`, byte1=`0x00` |
| `0x0000` | read/write | 56 B (`0x38`) | `a1006_get_cipher`, `a1006_set_cipher`, `a1006_update_cipher_1`, `a1006_bind_device` | `cipher_1`; reads return 2-byte prefix + 56 B, callers skip prefix |
| `0x0100` | read/write | 80 B (`0x50`) | `a1006_get_cipher`, `a1006_set_cipher`, `a1006_bind_device` | `cipher_0`; 2-byte prefix + 80 B |
| `0x0200` | read | 128 B (`0x80`) | `a1006_auth_get_certification`, `a1006_oneway_authentication` | Certificate blob ("get nxp certificate failed with 0x%x") |
| `0x0310` | read | 16 B (`0x10`) | `a1006_auth_get_certification`, `a1006_oneway_authentication` | Device ID blob ("read device id failed with 0x%x") |
| `0x0801` | read | 44 B (`0x2c`) | `a1006_auth_response`, `a1006_oneway_authentication` | Authentication response (`out_len = 0x2e = 46`, including 2-byte prefix) |
| raw write (no register prefix) | write | 47 B generated frame | `a1006_auth_response`, `a1006_oneway_authentication` via `a100x_host_writeData_2` | `a100x_generateChallenge` returns 47-byte frame with header `08 00 2c` (asm `0x5b35c–0x5b3bc`); caller passes `w2=0x800` in `x2` but `a100x_host_writeData_2` emits the buffer raw to slave `0x50` (asm `0x5b99c–0x5b9b4`) |
| write protocol | write | 7 B per 4-byte word | `a100x_host_writeData` | `{reg16 BE, 0x04, word}`; used for all `0x0100`/`0x0000` writes |

**[STATIC]** Read data framing: `a100x_host_readData` issues
`duss_hal_i2c_write_then_read(handle, 0x50, reg_be16, 2, buf, len+2)` (asm
`0x5b758–0x5b780`). All callers that need payload copy from `buf+2` (e.g.
`a1006_get_cipher` asm `0x5daf4–0x5db2c`/`0x5db70–0x5db8c`;
`a100x_decompressCert` asm `0x5b20c–0x5b234`). The semantic meaning of the 2-byte
prefix is not decoded (likely status/length).

### 1.3 Authentication, challenge/response and certificate verification

| Symbol | Address (asm line) | Notes |
|---|---|---|
| `a1006_auth_challenge` | `0x5dd40` (63130) | Sets `*len = 21 (0x15)`; fills 21 bytes using libc `rand()` after `srand(time(NULL))` (per-byte reduction emitted by compiler); returns 0 |
| `a100x_generateChallenge` | `0x5b2b0` (60382) | Reorders a 5-word input into `.bss` globals `0x6f4cc/0x6f4e4/0x6f4fc`; calls `bECC_generateChallenge` and `bECC_toEPIF` twice; returns 47-byte frame (`out[0..1]=08 00`, `out[2]=0x2c`) |
| `a100x_generate_v1_challenge` | `0x5ba70` (60890) | Calls `a100x_generateChallenge`, strips 3-byte header, returns `len-3` (44) bytes |
| `a100x_v1_challenge` | `0x5baf0` (60924) | Calls `a1006_auth_challenge` + `a100x_generateChallenge`; builds a response/request blob: `out[0..1]=0x0003`, copies 44-byte ECC frame, returns 0 |
| `a100x_verifyResponse` | `0x5b410` (60472) | Checks response length `w2 == 0x2e (46)`, first byte `0x2d ('-')`, second byte 0; decodes EPIF fields and calls `bECC_precomputeResponse`, `bECC_fromEPIF` (twice), `bECC_verifyResponse`; returns 0 on success |
| `a100x_v1_verify_response` | `0x5bc60` (61016) | Re-packs caller response and calls `a1006_auth_verify` (len 0x94 / response len 0x2e) |
| `a1006_auth_response` | `0x5e020` (63316) | Generates challenge frame, raw-writes it via `a100x_host_writeData_2`, reads 44 B from reg `0x0801`, sets output length `0x2e` |
| `a1006_auth_get_certification` | `0x5e100` (63374) | Reads 16 B from `0x0310` then 128 B from `0x0200` into `buf+0x12`, sets length `0x94` (148 = 18 + 130 including prefixes); logs device-ID/cert failures |
| `a1006_oneway_authentication` | `0x5d8d0` (62842) | 1) `a1006_auth_challenge` (21 B); 2) `a100x_generateChallenge`; 3) raw write via `writeData_2`; 4) read `0x0801` len 44; 5) read `0x0310` len 16; 6) read `0x0200` len 128; 7) `a1006_auth_verify(challenge, cert_buf, response, len=0x2e)` |
| `a100x_decompressCert` | `0x5b1e0` (60328) | Copies 305-byte (`0x131`) X.509-like template from `.rodata` `0x16264` to output; merges certificate fields from input blobs skipping 2-byte prefixes; fixes header lengths. Template contains placeholder `0xcc` serial/issuer/subject bytes and validity `19700101000000Z`–`99991231235959Z` |
| `a100x_verifyDERSig` | `0x5bd30` (61068) | Parses DER ECDSA signature (`0x30 0x02 ...`), computes SHA-224 over message (`sha224_*`), calls `uECC_secp224r1` and `uECC_verify(pubkey, hash, 28, sig, curve)` at `0x5c4cc–0x5c4e4`; returns 0 iff verify == 1, else 7 |
| `a1006_auth_verify` | `0x5e1a0` (63414) | 1) `a100x_decompressCert(out, cert_buf, cert_buf+0x12)`; 2) `a100x_verifyDERSig(pubkey=0x18760, sig=cert+0xf1, msg=cert+4, len=0xde(222), out=stack)` (`0x5e234–0x5e24c`); 3) `a100x_generateChallenge(stack, challenge)`; 4) `a100x_verifyResponse(cert+0xb8, response, 0x2e)` |
| `a1006_get_cipher` | `0x5da80` (62952) | Reads `0x0100` len 80 (prefix skipped) into `out[0..0x4f]`, then `0x0000` len 56 into `out[0x50..0x87]`; total 0x88 bytes |
| `a1006_set_cipher` | `0x5dcb0` (63094) | Writes `in[0..0x4f]` to `0x0100`, then `in[0x50..0x87]` to `0x0000` using `a100x_host_writeData` |
| `a1006_update_cipher_1` | `0x5e2d0` (63492) | Writes 56 bytes to reg `0x0000` only |
| `a1006_bind_device` | `0x5dba0` (63024) | Requires `w2 == 0x6c (108)`; allocates 0x88 bytes; calls `dji_ssd_bind_external(context, buf)`; writes `buf[0..0x4f]` to `0x0100` and `buf[0x50..0x87]` to `0x0000` |
| `a1006_verify_device` | `0x5d790` (62762) | Requires `w2 == 0x6d (109)`; calls `a1006_oneway_authentication` up to 3 attempts with 15 ms sleeps (`"a1006 onetime authentication failed. try again in 15ms"`); then `a1006_get_cipher(handle, 0x88 buf)`, prints 80 bytes as hex, and calls `dji_ssd_verify_external(context, buf)` |
| `a1006_lock_device` | `0x5e320` (63513) | Stub: `mov w0, wzr; ret` — always returns 0 |

Hardcoded verification material **[STATIC]**:

- P-224 root public key: `.rodata` `0x18760` (56 bytes consumed by `uECC_verify`
  with `uECC_secp224r1`; passed as `x0` at asm `0x5e234–0x5e240`).
- Certificate template: `.rodata` `0x16264`, 305 bytes (`0x131`), copied by
  `a100x_decompressCert`. Placeholder fields are `0xcc` bytes (serial
  `01 cc cc cc cc cc cc cc cc`, issuer/subject CN/OU placeholders, dates
  `19700101000000Z`/`99991231235959Z`).
- Logs: `"get nxp certificate failed with 0x%x"` (0xee83),
  `"read device id failed with 0x%x"` (0xf1a2),
  `"hardware/dji/common/tools/dji_secure/vendor/a1006/a1006_v1.c"` (0xee46),
  `"[SEC auth] a1006 authentication failed with 0x%x"` (0x1206c),
  `"[SEC auth] verify cert failed with 0x%02x"` (0xd95d),
  `"[SEC auth] verify response failed with 0x%02x"` (0xf634),
  `"[SEC auth] a1006 get cipher_0/1 failed"` (0x105c7 / 0xfc00),
  `"[SEC auth] a1006 write cipher_0/1 failed"` (0x10595 / 0x1209e).

### 1.4 Config parsing and product gating

| Symbol | Address (asm line) | Behavior |
|---|---|---|
| `parse_dev_config_file` | `0x65cb0` (71293) | `fopen("/etc/ac_config.json" @0xea02, "r" @0xfa1b)`; `cJSON_Parse`; `cJSON_GetObjectItem(root, "e3t_zv300" @0xe388)`; then `cJSON_GetObjectItem(obj, arg)` (arg = `"ssd"` @0x10643) |
| `read_from_config_file` | `0x66660` | Calls `parse_dev_config_file(arg)` and if arg == `"ssd"` calls `init_ssd_config(out, json)` |
| `init_ssd_config` | `0x664e0` (71826) | Iterates `"ssd"` array; matches config by id/dev_path; copies 0x202-byte `ssd_config` |
| `init_dev_config` | `0x66300` (71706) | Reads id (1 B) and `dev_config`; compares type strings encoded in code: `"ssd"` (bytes `73 73 64 00` @`0x663e8–0x663f4`) vs `"ssd external"` (bytes `73 73 64 20 65 78 74 65 72 6e 61 6c` @`0x663f8–0x6642c`); stores type byte at config+1; calls `init_ssd_dev_config(config+2, ...)` |
| `init_ssd_dev_config` | `0x66050` (71530) | Copies `"dev_path"` (@0x11e93) to config+2; if type==1 calls `init_chip_config_from_json` on `"auth_chip_config"` (@0x11513) into config+0x102 |
| `init_chip_config_from_json` | `0x66200` (71640) | Calls `init_auth_chip_from_json` then `init_conn_type_from_json` then (if `"conn_data"` @0xe5f9 exists and conn_type==0) `init_i2c_conn_data` |
| `init_auth_chip_from_json` | `0x66b70` (72249) | Compares `"chip_type"` to `"a1006"`; on match writes byte `1` at config+0 |
| `init_conn_type_from_json` | `0x66d30` (72363) | Compares `"conn_type"` to `"i2c"` (constant `0x00633269`); on match writes byte `0` at config+1 |
| `init_i2c_conn_data` | `0x66ee0` (72472) | `cJSON_GetObjectItem(json, "device_name" @0xcb6e)` → `strcpy(config+2)`; `get_number_from_cJson(json, "baudrate" @0x11baf)` → config+0x22 (32-bit); logs via `config_helper.c` |
| `auth_chip_init` | `0x65a20` (71127) | Requires `config[0] == 1` (`chip_type a1006`); fills vtable `[+0]="a1006"(0x1027d)`, `[+8]=a100x_host_init`, `[+0x10]=a1006_verify_device`, `[+0x18]=a1006_bind_device`, `[+0x20]=a100x_host_deinit` (GOT entries `0x6b190/0x6b1a0/0x6b1a8/0x6b198`); calls `a100x_host_init(config)`; returns error `-18` if not A1006 |

Resulting `auth_chip_config` layout **[STATIC]**: `+0x00` chip_type (1=a1006),
`+0x01` conn_type (0=i2c), `+0x02..0x21` `device_name` (32-byte strcpy buffer),
`+0x22..0x25` `baudrate` (u32), `+0x26..` connection object filled by
`duss_hal_device_open`.

### 1.5 Callers and data flow

- **[STATIC]** External-SSD command handlers in `libdji_secure.so`:
  - `sec_cmd_ssd_command_handler` @ `0x2f1e0` (asm line 15045) switches on
    `payload[0]` 0..3 (jump table at rodata `0x121ae`): 0→`sec_cmd_ssd_get_challenge_resp`,
    1→`sec_cmd_ssd_unbind_resp`, 2→`sec_tee_ssd_get_device_ssd`, 3→`sec_cmd_ssd_bind_resp`.
  - `sec_cmd_ssd_bind_resp` @ `0x2ef80` (asm line 14890) calls
    `sec_tee_ssd_bind` @ `0x214a0` (line 769). `sec_tee_ssd_bind` copies the 0x6c
    request; if type byte `[+1] == 1` (`ssd external`), calls
    `sec_tee_ssd_bind_external_aux` @ `0x212e0` (line 656); else calls
    `dji_ssd_bind` (TA wrapper).
  - `sec_tee_ssd_bind_external_aux` reads `/etc/ac_config.json` with
    `read_from_config_file`, copies `auth_chip_config` (0x102 B), calls
    `auth_chip_init`, then invokes vtable **bind** `[+0x18]` with
    `(config_copy, request, w2=0x6c)` → `a1006_bind_device`.
  - `sec_tee_ssd_verify` @ `0x20ff0` (line 467) reads the SSD config, calls
    `duss_hal_storage_get_sec_verify_info`, and if type byte == 1 calls
    `sec_tee_ssd_verify_external_aux` @ `0x20ee0` (line 398); else calls
    `dji_ssd_verify`. The external aux calls `auth_chip_init`, then vtable
    **verify** `[+0x10]` with `(config_copy, context, w2=0x6d)` →
    `a1006_verify_device`.
- **[STATIC]** `dji_ssd_bind_external` @ `libamt_util.so:0x9bb0` and
  `dji_ssd_verify_external` @ `0x9940` are TEEC Client wrappers
  (`TEEC_InitializeContext`/`TEEC_OpenSession`/`TEEC_AllocateSharedMemory`/
  `TEEC_InvokeCommand`). Bind invokes command **`0x2e` (46)** with shared-memory
  sizes `0x6c` (request) and `0x88` (cipher output); verify invokes command
  **`0x2d` (45)** with sizes `0x6d` (request) and `0x88` (cipher input/output).
  Thus `a1006_bind_device` receives the 0x88-byte TA binding blob and writes it to
  chip registers `0x0100`/`0x0000`; `a1006_verify_device` reads those blobs from the
  chip and supplies them to the TA for verification.
- **[STATIC]** `get_auth_chip_config_from_file` @ `0x20d50` (asm line 295) is an
  exported wrapper that reads the same config (initializes dev_path with literal
  `"invalid path"` at `0x11bb8` before `read_from_config_file`) and returns the
  0x102-byte chip config; no local callers found in `libdji_secure.so`.
- **[STATIC]** `a1006_auth_response`, `a1006_auth_get_certification`,
  `a1006_set_cipher`, `a1006_update_cipher_1`, `a1006_lock_device`,
  `a100x_generate_v1_challenge`, `a100x_v1_challenge`, `a100x_v1_verify_response`,
  `a1006_duss_read_i2c_data`, `a1006_duss_write_i2c_data`,
  `duss_hal_attach_linux_i2c`, `duss_hal_detach_linux_i2c` are exported but have no
  local `bl` callers in `libdji_secure.so` (some are vtable/API exports; several
  are referenced via vtable or intended for external callers). `a100x_v1_challenge`
  calls `a1006_auth_challenge` + `a100x_generateChallenge` only (no I2C);
  `a100x_v1_verify_response` calls `a1006_auth_verify` only (no I2C).
- **[STATIC]** Import scan of the extracted N3 `root/bin`, `root/lib64/*.so`,
  `root_vendor/bin`, `root_vendor/lib64/*.so`: no binary other than
  `libdji_secure.so` itself imports `dji_ssd_*` / `sec_cmd_ssd_*`; `dji_sec`'s
  undefined symbols do not include `sec_cmd_ssd_*`, `sec_tee_ssd_*` or `dji_ssd_*`.
  `dji_sys` imports only `a100x_v1_challenge` and `a100x_v1_verify_response`.
- **[STATIC] `dji_sys` separate A1006-crypto use (not the I2C driver):**
  - `dji_sys` contains local copies of `a100x_decompressCert` (`0x131f20`),
    `a100x_generateChallenge` (`0x131ff0`), `a100x_verifyResponse` (`0x132150`),
    `a100x_verifyDERSig` (`0x131750`), `a1006_auth_challenge` (`0x13ab80`),
    `a1006_auth_verify` (`0x13ae60`), plus `sha224_*`, `bECC_*`, `uECC_*`.
    `.data.rel.ro` pointers at `0x1a19c8`/`0x1a19e0` reference `0x13ab80`/`0x13ae60`
    (registered callback table; no direct `bl` callers).
  - Function at `dji_sys:0xf6840` (`hardware/dji/service/system/products/sys_platform_ac103.c`,
    `sys_ac103_mcu_judge`) calls imported `a100x_v1_challenge`/`a100x_v1_verify_response`
    and sends the challenge with `duss_event_send_sync`; logs
    `"ac103 send message to mcu failed! result %d"` and
    `"ac103 verify retcode:%d, ret: %d"`. Strings
    `hardware/dji/service/system/security/auth/a1006/dji_auth_a1006.c`,
    `"[SEC auth] a1006 verify cert failed"` and
    `"[SEC auth] a1006 verify response failed, res=%d"` show a separate
    security-auth use of the same crypto code. Neither path opens an A1006 I2C
    device. `dji_sys`'s own `duss_hal_i2c_write`/`write_then_read` calls target
    other platform devices (e.g. 2-byte writes to address `0x33` in
    `sys_platform_common_power_save` via `/dev/i2c-4` string, and `hg330ds` battery
    reads on `/dev/i2c-13`); none use slave `0x50`.

---

## 2. Config/product coverage: N3 vs G3 vs G2

| Product | Build product | Product key looked up by `parse_dev_config_file` | `/etc/ac_config.json` presence / A1006 entry | Verdict |
|---|---|---|---|---|
| N3 (ZV300, fw 0900) | `e3t_zv300` [LIVE/REPLAY] | `e3t_zv300` @ libdji_secure `0xe388` [STATIC] | Present, 3287 B [LIVE/REPLAY]; keys: `eagle2_wm260_native`, `eagle2_wm261`, `eagle2_hg330_native` (ssd external, a1006, `/dev/i2c-4`, 400000), `e3t_pm440` (`ciu98_d` only; `dev_addr:42` on i2c-1/6/8/12) | **No config entry for `e3t_zv300`**; lookup fails before I2C; live has no `i2c-4` and no `/dev/i2c-*` |
| G3 (ZV902, fw 1400) | `e3t_zv902` [REPLAY] | `e3t_zv902` (string 0x50492; ref `0x4a990`) [STATIC] | Present in image, same keys as N3; only `eagle2_hg330_native` has A1006 `/dev/i2c-4` 400000 | **No config entry for `e3t_zv902`**; same code path unreachable via config (no live survey performed) |
| G2 (ZV900/pigeon) | `full_pigeon_zv900` [REPLAY build.prop] | strings `full_pigeon_zv900`, `/etc/ac_config.json`, `a1006` present in G2 `libdji_secure.so` [STATIC] | Extracted G2 rootfs (`raven-work/zv900/rootfs/system/etc`) has **no `ac_config.json`**; `/vendor/etc/ac_config.json` also not found in archive [STATIC/REPLAY; extraction completeness caveat] | Driver code present on G2; no config found in extracted rootfs. G2 `dji_sys` also imports `a100x_v1_challenge`/`a100x_v1_verify_response` and has `/dev/i2c-4` + AC103 strings [STATIC] |

Notes:

- **[STATIC]** All three `libdji_secure.so` variants still export the A1006/A100x
  symbol set (`a1006_*`, `a100x_*`); code presence is not evidence of a populated
  chip.
- **[STATIC]** The only literal A1006 device configuration in the shipped N3/G3
  `ac_config.json` is `eagle2_hg330_native` with `device_name="/dev/i2c-4"` and
  `baudrate=400000`. Which physical SKU `eagle2_hg330_native` corresponds to is
  **not established** [HYPOTHESIS: sibling product sharing the system image].
- **[STATIC]** `parse_dev_config_file` in N3 opens `/etc/ac_config.json` (in
  Android `/etc -> /system/etc`; live `/etc` is symlink to `/system/etc`) and
  selects `root["e3t_zv300"]["ssd"]`. Because the key is absent, `parse_dev_config_file`
  returns NULL (missing-key error path with `"config file %s do not have config for
  product %s..."`, rodata `0x11e57`), and `read_from_config_file` returns `-21`.
- **[REPLAY]** G3 `libdji_secure.so` (`fw-1400zv902`) has the same parser structure
  with key `e3t_zv902`; G3 `ac_config.json` is byte-size identical (3287 B) to N3
  and also lacks that key.

---

## 3. Live read-only N3 survey (2026-12-19, `u:r:su:s0`)

All commands below were issued as `ls` / `cat` / `readlink` / `getprop` inside
`adb shell`; no I2C node was opened, no I2C ioctl, no writes.

### 3.1 Product and config files

- **[LIVE]** `getprop ro.product.name` = `e3t_zv300`;
  `getprop ro.build.product` = `e3t_zv300`.
- **[LIVE]** `/etc` is symlink `-> /system/etc` (`u:object_r:rootfs:s0`);
  `/system/etc/ac_config.json` is 3287 B, `root:root`, mode `0644`,
  `u:object_r:system_file:s0`; content matches archive for the visible entries:
  `eagle2_hg330_native` external SSD/a1006 `/dev/i2c-4` 400000, `e3t_pm440`
  `ciu98_d` entries. `/vendor/etc/ac_config.json` does not exist.
- **[LIVE]** `/system/lib64/libdji_secure.so` exists, 438792 B,
  `u:object_r:system_file:s0`.

### 3.2 I2C adapters and instantiated devices

- **[LIVE]** `/sys/bus/i2c/devices` contains only these six adapters and four
  child devices:

| Device | OF node / name | Driver / compatible (from `uevent`) | `/sys/class/i2c-dev/*/dev` |
|---|---|---|---|
| `i2c-0` | `f8031000.i2c0` (i2c0), `snps,designware-i2c-async` | child `0-003e` `sgm3804`, driver `sgm3804`, compatible `sgmicro,sgm3804` | `89:0` |
| `i2c-7` | `f8059000.i2c7` (i2c7), `snps,designware-i2c-async` | child `7-0010` `mfi`, driver `mfi`, compatible `mfi` | `89:7` |
| `i2c-11` | `f805d000.i2c11` (i2c11), `snps,designware-i2c-async` | child `11-0036` `aw99703-bl`, driver `aw99703-bl`, compatible `dji,aw99703-bl` | `89:11` |
| `i2c-12` | `f805e000.i2c12` (i2c12), `snps,designware-i2c-async` | child `12-0051` `pcf85063a`, compatible `nxp,pcf85063a` (uevent has no `DRIVER=` line) | `89:12` |
| `i2c-13` | `f3304000.vi_i2c0` (vi_i2c0), `snps,designware-i2c-async` | none | `89:13` |
| `i2c-15` | `f5e46000.m0_i2c0` (m0_i2c0), `snps,designware-i2c-async` | none | `89:15` |

- **[LIVE]** No `i2c-4` adapter exists:
  `/sys/bus/i2c/devices/i2c-4` and `/dev/i2c-4` both return
  `No such file or directory`. No child device exists at 7-bit address `0x50` on
  any bus (all listed children are `0x3e`, `0x10`, `0x36`, `0x51`).
- **[LIVE]** `/sys/class/i2c-adapter` mirrors the same six adapters;
  `/sys/class/i2c-dev` mirrors the same six entries (major 89, minors 0,7,11,12,13,15).
  However `ls -la /dev/i2c*` returns `No such file or directory` — **there are no
  `/dev/i2c-*` character nodes**. (`ls -la /dev` returned `Permission denied` even
  under `su:s0`; direct glob/direct path checks show the nodes absent.)
- **[LIVE]** `/system/bin/i2cdetect`, `/system/xbin/i2cdetect`,
  `/vendor/bin/i2cdetect`, `/sbin/i2cdetect` are all absent.
- **[LIVE]** SELinux contexts: `/sys/bus/i2c/devices/*` and `name`/`uevent` files are
  `u:object_r:sysfs:s0` (readable; all above reads succeeded);
  `/proc/self/attr/current` = `u:r:su:s0`. Static policy:
  `plat_file_contexts:56` labels `/dev/i2c-[0-9]+` as `u:object_r:i2c_device:s0`;
  `plat_sepolicy.cil:1357` declares type `i2c_device` (in `dev_type` attribute at
  line 595); a grep for direct `(allow ... i2c_device ...)` rules in the shipped
  plat/vendor CIL found only type/attribute declarations (no node existed to test
  live accessibility). `su` has broad `sysfs` file access (`plat_sepolicy.cil:10757`)
  and `device` chr_file access (`:10788`).
- **[LIVE]** No I2C transaction was attempted, including no `i2cdetect`; no
  `/dev/i2c-*` node exists to open anyway.

---

## 4. What the chip holds / inference vs fact

**Fact [STATIC]:** The driver reads/writes these chip-side objects:

- 16-byte device ID at `0x0310` (read, log "read device id failed").
- 128-byte certificate at `0x0200` (read, log "get nxp certificate failed"),
  merged into the 305-byte X.509-like template and verified as a DER ECDSA
  signature over 222 bytes with SHA-224 and a hardcoded P-224 public key.
- 44-byte authentication response at `0x0801` (read; 46-byte response buffer
  including 2-byte prefix).
- 80-byte `cipher_0` at `0x0100` and 56-byte `cipher_1` at `0x0000` (read/write);
  bind writes 136 bytes returned by TA command 46; verify reads them back and
  gives them to TA command 45.
- 2-byte status at `0x0009` (`0x01,0x00` = ready/no error).

**Inference [HYPOTHESIS]:** The chip is an NXP A1006/A100x secure authenticator
(the driver logs "nxp certificate" and the source path is `vendor/a1006/a1006_v1.c`)
holding an internal ECC key/certificate for challenge-response; the certificate
fields are placeholder-masked in the host template (`0xcc` bytes) so host
verification checks only the hardcoded P-224 key/signature and extracted fields.
The exact private-key algorithm for the `bECC_*` challenge/response transform and
the chip's internal key protection are not observable from this library. The 136-byte
"cipher" blobs are most plausibly TA-bound SSD/device binding data (TA command 46
produces them, TA command 45 verifies them), but their cryptographic construction is
inside the AMT TA and was not reversed here.

**Not supported by evidence:** license/auth-comm/battery code using the A1006 I2C
driver. `a1006` symbols do not appear in `dji_sec`/`dji_amt` imports or license paths;
`dji_sys`'s A1006 crypto flow is for AC103/security-auth over DUSS, not the local
I2C chip. No evidence of the chip being populated or used on N3: no config entry,
no bus 4, no sysfs child 0x50, no `/dev/i2c-*` nodes.

---

## 5. Gaps and limitations

1. No I2C/register read was performed (forbidden under T18 scope); physical
   presence/absence of an A1006 on N3 cannot be proven by electrical probing. It is
   only shown that the stock N3 software/config exposes no A1006 I2C path.
2. `ls -la /dev` itself returned `Permission denied` under `su:s0`; absence of
   `/dev/i2c-*` is established for the standard `/dev/i2c-*` names via glob and
   `/dev/i2c-4`, not by enumerating `/dev`.
3. Live `/etc/ac_config.json` size and visible entries match the archive, but a full
   byte-for-byte live-vs-archive diff was not computed.
4. G2/ZV900 ac_config absence is based on the extracted rootfs; extraction
   completeness or runtime-mounted config on G2 was not checked live. G2/G3 live
   surveys were not performed.
5. `libduml_hal.so` custom rate ioctls `0x730`/`0x731` kernel implementation and the
   exact `duss_hal_device_open` device-name lookup table were not fully reversed.
6. Meaning of the 2-byte read prefix, writeData opcode `0x04`, the `w2=0x800` value
   passed to `a100x_host_writeData_2` (ignored by that function), and the `bECC_*`
   curve/algorithm vs P-224 cert verification were not fully decoded.
7. Several exported A1006/A100x functions have no in-image callers (`bl`) in
   `libdji_secure.so`; they may be vtable/API exports or used by external/other
   binaries not in the scanned set. `dji_sys` local `a1006_auth_verify` is referenced
   via `.data.rel.ro` table rather than direct calls; its runtime use on N3 was not
   established.
8. `sec_cmd_ssd_*`/`sec_tee_ssd_*` handlers exist in `libdji_secure.so` but no N3
   binary in the scanned system/vendor tree imports them; whether any live process
   invokes them via a non-symbol mechanism was not tested.

---

## 6. Safe next-step plan (no writes now)

**Within current read-only scope (safe to repeat):**

- On N3: keep to sysfs/config reads; record `/sys/bus/i2c/devices`, `/sys/class/i2c-dev`,
  `/etc/ac_config.json`, and absence of `/dev/i2c-*` as above. Do **not** create a
  `/dev/i2c-*` node, bind a driver, load a module, or run `i2cdetect`.
- On any G2/G3 unit: perform the same read-only survey (`ls`/`cat`/`readlink`/
  `getprop` only): check `/sys/bus/i2c/devices` for an `i2c-4` adapter or 0x50 child,
  `/dev/i2c-*` node existence and SELinux context, `i2cdetect -l` only if binary
  exists (no scan), and read live `/etc/ac_config.json` to see whether it contains
  the product key expected by that build's `libdji_secure.so` and whether an
  `eagle2_hg330_native`/A1006 entry is active.

**Requires explicit authorization before execution (not done):**

- On hardware whose config points to an A1006 and where `/dev/i2c-N` exists, first
  confirm SELinux/open permissions, then limit any probe to **read-only register
  transactions** at 7-bit `0x50`: `I2C_RDWR` write-then-read of `0x0009` (2 bytes),
  `0x0310` (16 bytes + 2-byte prefix), and `0x0200` (128 bytes + 2-byte prefix).
  Compare returned certificate/ID against the template `0x16264` and verify the DER
  signature offline with SHA-224/P-224 public key `0x18760`. Do **not** call
  `a1006_oneway_authentication`, `a1006_auth_response`, `a1006_bind_device`,
  `a1006_set_cipher`, `a1006_update_cipher_1`, or `writeData*` without a separate
  hazard review, because those write command/cipher registers and can alter
  binding state.
- Static follow-ups: decode the `libduml_hal.so` device-name lookup for `/dev/i2c-4`
  (string at `0x2226e`) and custom rate ioctls `0x730/0x731`; resolve `bECC_*` curve;
  inspect AMT TA command 45/46 implementation in archived TA blobs
  (`/tmp/zv900/amt_ta.ta` / archive) to characterize the 136-byte binding blob; check
  the full G2/G3 firmware images (not only extracted rootfs) for `ac_config.json`
  and live `ac_config.json` content.
