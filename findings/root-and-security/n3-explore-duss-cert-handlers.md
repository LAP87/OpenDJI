# N3 DUSS certificate handlers and read-only `dji_sec` command map (exploration T03)

Target: DJI N3 goggles (ZV300/e3t), firmware `01.00.0900`, kernel `5.4.123-rt59`.
Scope: offline static deep-dive of `dji_sec`, `libdji_secure.so`, `libamt_util.so`,
`libduml_frwk.so`, plus `dji_amt` (adjacent cmd `0x36` endpoint). **No live
DUSS/DUML/TEE command was sent in T03.** Live facts below are replayed from the
preserved 2026-12-19 session artifacts.

Artifacts: `/tmp/zv900/{dji_sec,dji_sec.asm,libdji_secure.so,libdji_secure.asm,libdji_secure_syms.txt,libamt_util.so,libamt_util.asm,libduml_frwk.so,libduml_frwk.asm,dji_amt,device.p12}` and
`~/goggles-backup/n3-oracles-20261219/` (`trackR4-djisec-cmdmap.md`,
`trackR6-certdispatcher.md`, `trackR7-readonly.md`, `trackR8-statechange.md`,
`trackR9-logging.md`, `duss/duss-s4secret-dump-20261219.txt`,
`oracle-logs/device-full-20261219/{w_c24_p12.log,w_c25_sign.log,x_c25_sign00.log,x_c25_sign10.log}`,
`oracle-logs/t_c48_t0.log`).

## 0. Labels and summary

| Label | Meaning in this document |
|---|---|
| **[STATIC]** | proven from the pulled binaries; addresses and asm line numbers cited |
| **[LIVE]** | observed on device in the preserved 2026-12-19 session logs (not re-run in T03) |
| **[REPLAY]** | read back/recomputed on host from preserved logs/artifacts |
| **[HYPOTHESIS]** | inference not byte-proven |
| **[EXTERNAL]** | external standard/header fact (e.g. OpenSSL NID 391) |

Key findings:

1. **[STATIC]** `sec_cmd_comm_network_event_handler` @ `libdji_secure.so` `0x2a070`
   (asm line 9790) has exactly five non-default selector cases: `0x00`, `0x01`, `0x02`,
   `0x10`, `0x20`; every other selector `0x03..0x20` lands on the default
   `resp[0]=0xc0, *resp_len=1` case, and selectors `>0x20` are rejected before
   the 33-entry jump table @ `0x12147`.
2. **[STATIC]+[HYPOTHESIS]** The cert-list global @ `libdji_secure.so` `0x6d260` is
   written only by `sec_cmd_comm_network_set_certs_list` @ `0x2a050`. No pulled
   binary imports or calls it or `sec_cert_list_init` @ `0x23510`; `dji_sec`
   imports no cert symbols from `libdji_secure.so`. Therefore the list is most
   likely NULL in the running `dji_sec`, making selectors `0x00/0x01/0x02/0x10`
   return wrapper error `0xe3` (1 byte) for every cert id. Selector `0x20` does
   not touch the list and is the one LIVE-confirmed selector.
3. **[STATIC]** The cert store is normal-world files (`/factory_data/device.p12`
   for id 1, inferred), parsed only inside the AMT TA (TA cmd 24). Private key
   material stays inside the TA; the TA parses the password-protected p12 with
   no password parameter. TA cmd 48 returns a nonce + 16-byte fresh value, not
   certificate entries. Neither TA cmd 24 nor cmd 48 enumerates cert ids.
4. **[STATIC]+[LIVE/REPLAY]** Selector `0x10` is an RSA signing oracle over the
   device HTTPS client identity key if the cert list and id 1 are ready. Raw TA
   cmd 25 probes on 2026-12-19 returned `0xffff0006 origin 4` for the tried
   inputs, so the exact live TA contract remains unproven. Do not execute the
   DUSS sign path without hazard approval.
5. **[STATIC]** `dji_amt` (host `0x1c02`) also registers cmd `0x36` (`sys_amt_security`
   @ `0xc2a0` -> `dji_command_security_module_general` @ `0xfc80`), with a
   *different* subcmd map. Its subcmd `4` selector `0` certarg `1` is a
   device-binding certificate check that calls `pkcs12_parse` (TA cmd 24) and
   compares the cert subject DC with the product SN. Its other subcmds include
   OTP/lock operations and must not be probed.
6. **[STATIC]** Read-only/top-level `dji_sec` commands: `0x00` ping echo, `0x01`
   keyrepo version, `0x0e` heartbeat stub, `0x51` RC SN/chipid, `0x8e` link stats,
   `0x2f` op `1` loopback, `0x74` subcmd `0` status, `0x32` subcmd `0` status,
   `0xe1` SN+nonce status, `0xe0` subcmd `2` debug count, `0xe5` subcmd `0xff`
   echo. **`0xfa` is NOT read-only** — it is `duss_event_log_control` (log-level
   control); exclude it from safe dumps.
7. **[REPLAY]** R9 caveat: `[SEC comm]` logging from the serving `dji_sec` is
   unavailable (pid 2750 went silent at 14:02:36 local; see
   `trackR9-logging.md` §0/§5). Verify live experiments by response bytes and
   length, never by log lines; do not toggle `dji.sec_service` to restore logs.

## 1. Framing and shared wrappers (`cid 0x36`)

### 1.1 DUML transport

The proven host -> `dji_sec` channel is DUML `cmd_set 0x00` / `cmd_id 0x89`
(shell) to receiver `0x5D`, payload = NUL-terminated ASCII:

```
msg_send target_machine=0x0 host_id=0x1c04 cmd_set=0x00 cmd_id=0x36 data=0x<hex>\0
```

The result is a DUML `00/8a` push. Extract the complete response with
`resp_data:\s*(.*?)(?:msg_send end|\Z)` (strip non-hex); the older sweep regex
stopped at the first non-hex char and truncated multi-byte replies
(`trackR7-readonly.md` §7.1; `duss/duss-s4secret-dump-20261219.txt`).
**[LIVE]** chain proven; **[STATIC]** shell `duss_event_shell` @
`libduml_frwk.so` `0x1a2570` (asm line 234606).

### 1.2 Wrapper and payload format

**[STATIC]** `dji_sec` wrapper `sec_comm_command_handler` @ `dji_sec` `0xb4f0`
(asm line 2506):

- enabled gate byte @ `0x1b118` nonzero, else `resp_err(0xe5)` (1 B);
- `payload_len == 0` -> `resp_err(0xe4)` (1 B);
- zeros 1008-byte response buffer (`0x3f0`, `b520–b540`), calls
  `sec_cmd_comm_event_handler(payload=msg+0x14, len, resp, &resp_len)`;
- handler return `!=0` -> `resp_err(0xe3)` (1 B, `b618/b6cc`);
- handler return `0` -> `duss_event_resp_data_without_retcode(resp, resp_len)`
  (`b758`, asm line 2660): sends the raw buffer, **does not add a framework
  retcode** (unlike `duss_event_resp_data`, which prepends `0x00`; see
  `libduml_frwk.so` `0x193b50`/`0x193bf0`, asm lines 219502/219544).

**[STATIC]** Parent `sec_cmd_comm_event_handler` @ `libdji_secure.so` `0x28980`
(asm line 8321):

- requires `payload_len >= 4` (`0x289a4`) and `u16@payload+2 + 4 <= payload_len`
  (`0x289b0–0x289c0`);
- `payload[0]` = subcmd, jump table @ `0x12143` = bytes `00 12 06 0c`, base
  `0x28a68` (asm line 8379):
  - `3` -> antirollback_write @ `0x2b050` (state-changing);
  - `4` -> network/cert @ `0x2a070` (this document);
  - `5` -> rpmb_clear @ `0x2ac10` (state-changing);
  - `6` -> license_auth @ `0x28b30` (state-changing);
  - other -> default @ `0x28ac8`: `resp[0]=0xc0, *resp_len=1, ret 0` (raw `c0`).

Common cid `0x36` payload header for subcmd 4:

| off | size | field | notes |
|---|---|---|---|
| +0 | 1 | subcmd = `0x04` | network/cert handler |
| +1 | 1 | pad/unused | send `0x00` |
| +2 | 2 | inner_len u16 LE | must satisfy `inner_len + 4 <= payload_len`; for 12-byte probe use `0x0008` |
| +4 | 2 | selector u16 LE | `0x0000/0x0001/0x0002/0x0010/0x0020` |
| +6… | — | selector-specific args | cert id u32, sign fields, or type u32 |

## 2. Cert dispatcher @ `0x2a070`

### 2.1 Selector table @ `0x12147`

**[STATIC]** Dispatch at `0x2a0e8–0x2a108` (asm lines 9820–9828): selector =
`u16@payload+4`; `cmp #0x20; b.hi` -> default; table bytes @ `0x12147` (33):

```
00 44 31 19 19 19 19 19 19 19 19 19 19 19 19 19 5a 19 19 19 19 19 19 19 19 19 19 19 19 19 19 19 75
```

Target = `0x2a10c + byte*4`. Only five non-default entries:

| sel | target | log-name / semantics | asm line |
|---|---|---|---|
| `0x00` | `0x2a10c` | `network_check_cert` — `sec_cert_check` | 9829 |
| `0x01` | `0x2a21c` | `network_req_cert_md5` — MD5 of cert file | 9897 |
| `0x02` | `0x2a1d0` | `network_req_cert_path` — cert file path | 9878 |
| `0x10` | `0x2a274` | `network_req_sign` — RSA sign | 9919 |
| `0x20` | `0x2a2e0` | `network_req_device_secret` -> `0x2a5e0` | 9946 |
| other ≤0x20 | `0x2a170` | default: log unsupport, `resp[0]=0xc0,*resp_len=1,ret 0` | 9854 |

Every case receives the same `(payload, payload_len, resp, &resp_len)`; the
cert-id argument convention is `u32 @ payload+6` (unaligned load
`ldur w[1], [x20,#6]`). Response buffer capacity from `dji_sec` is 1008, so
the dispatcher capacity gates (`>0x10`, `>0x82`, `>3`) never fire via cid
`0x36`.

### 2.2 Selector `0x00` — check_cert

Request (12-byte form): `04 00 08 00 00 00 <id u32 LE> 00 00`.

**[STATIC]** `0x2a10c–0x2a16c`:
- `sec_cert_find_cert(list@0x6d260, id)` (`0x2a110–0x2a11c`); NULL -> log
  `fail to find cert(%d) in certs` (`0xdb0f`), return `0xc0` -> wrapper sends
  **1 byte `e3`**.
- Found -> `sec_cert_check(entry)` @ `0x239f0` (asm line 3183) calls ops slot
  `entry+0x60`; dispatcher writes `resp[0]=result`, `*resp_len=1`, returns 0.
  Wire = **1 byte**: `00` success, or `c1/c2/c3/c5/c6` error.
- **[STATIC]** `cert_p12_check` @ `0x240d0` (asm line 3619) does **not** gate
  on status: it checks flag byte `entry+0x14` (`c2` if clear), path nonnull
  and `access(path,F_OK)` (`c1` if missing, `24118–24128`), formats
  `/tmp/cert_%p_%d.cert.tmp` (`0xde8c`, `24234–24250`), then calls
  `sec_tee_network_cert_parse(entry->id, path, tmp)` (`24254–24260`):
  thunk @ `0x20c50` only accepts **id == 1**, else `-1`; id 1 tail-calls
  `pkcs12_parse(path,tmp)` (TA cmd 24); failure `c6`; success calls
  `sec_cert_check_childs` @ `0x24a70` (`242c0–242c4`) and returns its result.
  (`cert_p12_init` @ `0x23ea0` separately has the status 1/2 early return at
  `23edc–23eec` for list-init idempotence, and sets status 1→2 on parse
  success; it is not the selector `0x00` handler path.) Type 1 check @
  `0x24f50`; type 2 has no check op -> `c5`.
- Therefore do **not** use `0x00` for enumeration: each call on a type-0
  entry re-invokes TA cmd 24 and writes a temp file (R6 was correct). Prefer
  `0x01`/`0x02`, which are pure file reads.

### 2.3 Selector `0x01` — cert_md5 (read-only file hash)

Request (12-byte): `04 00 08 00 01 00 <id u32 LE> 00 00`.

**[STATIC]** `0x2a21c–0x2a270`, handler path `0x2a36c–0x2a3d0`:
- capacity `*resp_len > 0x10` required (`2a220–2a224`); else `resp[0]=c1,
  *resp_len=1`.
- `sec_cert_find_cert` (`2a378`); NULL -> return `0xc0` -> wrapper 1 B `e3`.
- Else `sec_cert_get_md5(entry, resp+1)` (`2a384` -> ops slot `entry+0x68`);
  dispatcher sets `resp[0]=ret`, `*resp_len=17`, returns 0.
- Shared ops for type 0/1: `cert_req_md5` @ `0x242d0` (asm line 3747):
  flag `entry+0x14` clear -> `c2`; `status != 2` -> `c3`; path
  null/`access` fail -> `1`; `calc_file_md5(path, out)` nonzero -> `c6`;
  success `0`. Type 2 has no md5 op -> `c5`. No TA, no file writes
  (`24430–24438`).
- Wire response (raw, no framework retcode): **17 bytes**
  `[ret u8][16-byte raw MD5]`. On error `resp+1` stays zero (wrapper buffer
  zeroed) -> `[c2/c3/c5/01/c6] + 16 zero bytes`.
- Expected for id 1 if path = `/factory_data/device.p12`:
  `00 addd349cf78c6de03ff36f826b57fa30` **[REPLAY]** (`md5sum` of preserved
  2479-byte `/tmp/zv900/device.p12`).

### 2.4 Selector `0x02` — cert_path (read-only path disclosure)

Request (12-byte): `04 00 08 00 02 00 <id u32 LE> 00 00`.

**[STATIC]** capacity `*resp_len > 0x82` required (`2a1d4–2a1d8`); else
`c1`/1 B. Path branch `0x2a2f4–0x2a368`:
- find NULL -> `0xc0` -> wrapper 1 B `e3`.
- Found: pre-set `u16@resp+1 = 0x80` (128, `2a308–2a314`), call
  `sec_cert_get_path(entry, dst=resp+3, len_ptr=resp+1)` (`2a318` ->
  ops slot `entry+0x70`; `cert_req_path` @ `0x244a0`, asm line 3862).
- `cert_req_path`: flag clear `c2`; status!=2 `c3`; path missing `1`;
  `strlen(path)`; if `u16 cap < strlen` -> `c1`; else writes actual length
  to `u16* len` and `memcpy(dst, path, len)`, returns 0. No TA/writes.
- Dispatcher reads `u16@resp+1`, sets `resp[0]=ret`, `*resp_len = path_len+3`
  **even on error**. Wire:
  - success: `[00][u16 path_len][path bytes]` = `path_len+3` bytes. For
    `/factory_data/device.p12` (24 bytes): 27 bytes
    `00 18 00 2f 66 61 63 74 6f 72 79 5f 64 61 74 61 2f 64 65 76 69 63 65
    2e 70 31 32`.
  - error after find (e.g. flag/status/cap): `[ret][80 00][128 zero bytes]` =
    **131 bytes** (pre-set 0x80 survives).
  - find NULL: **1 byte `e3`**.

### 2.5 Selector `0x10` — RSA sign (sensitive)

Request layout **[STATIC]** (`0x2a274`, args `0x2a538–0x2a54c`):

| off | size | field | evidence |
|---|---|---|---|
| +0 | 1 | subcmd `0x04` | parent dispatch |
| +1 | 1 | pad | — |
| +2 | 2 | inner_len u16 LE | `inner_len+4 <= payload_len` |
| +4 | 2 | selector `0x0010` | `2a0e8` |
| +6 | 4 | cert_id u32 | `2a3dc` -> `sec_cert_find_cert` |
| +0xa | 4 | sign_type u32 — **must be 0** | `2a3f8–2a3fc`; else `c1` |
| +0xe | 4 | `a` u32 -> TA value param | `2a538` |
| +0x12 | 4 | `b` u32 -> TA value param | `2a540` |
| +0x16 | 2 | data_len u16 | `2a548` |
| +0x18 | data_len | data to sign | `2a53c` |

Capacity gate: `*resp_len > 3` else `c1`/1 B (never via wrapper 1008).
Find cert NULL -> return `0xc0` -> wrapper 1 B `e3`. Found: pre-set
`u16@resp+1 = capacity-3` (`0x3ed` = 1005 for wrapper) at `2a3f4`; sign_type
check at `2a3f8`: nonzero -> log `unsupport sign type`, `resp[0]=c1`,
`*resp_len=1`, return 0 -> raw **1 byte `c1`** (no TA call). sign_type 0 ->
`sec_cert_req_rsa_sign(entry, a, b, data, data_len, resp+3, resp+1)`
(`2a54c`).

Call chain **[STATIC]**:
`sec_cert_req_rsa_sign` @ `0x23cf0` (asm 3375; ops slot `entry+0x78`,
`23d14`) -> type-0 `cert_req_rsa_sign` @ `0x24690` (asm 3986): legal-sign
byte `entry+0x16` must be nonzero else `c2`; status `entry+0x48` must be 2
else `c3`; loads `entry->id` and calls thunk `sec_tee_network_rsa_sign` @
`0x20c70` (asm 238): only `id == 1` passes, else return `-1` -> `c6`; id 1
shifts args to `https_client_sign(a,b,data,data_len,sig_out,sig_len_ptr)` @
`libamt_util.so` `0xa650` (asm line 4528) -> `TEEC_InvokeCommand` cmd **25
(0x19)** @ `0xa7bc` (line 4619), paramTypes `0x1ed` @ `0xa798` (line 4610):
p0 registered input memref (data_len), p1 registered output memref fixed
`0x100` (256 B), p2 VALUE_INPUT `{a,b}` @ `0xa7b4`; output actual length read
from p1.size @ `0xa7e0` and copied into `sig_out` @ `0xa7f4`. AMT TA UUID @
`libamt_util.so` `0x2580` = `e91c9402-64a0-470f-88e7-bf5d3c606b6a`, login
public (LIVE trackC).

Response shapes **[STATIC]** (`2a550–2a580`):

| condition | handler ret | wire bytes |
|---|---|---|
| list NULL / id absent | `0xc0` | **1 byte `e3`** (wrapper) |
| sign_type != 0 | 0 | **1 byte `c1`** |
| entry type has no sign op (type 1/2) | 0 | **1008 B**: `c5 ed 03` + 1005 zeros (stale u16) |
| sign-legal flag clear | 0 | **1008 B**: `c2 ed 03` + zeros |
| status != 2 | 0 | **1008 B**: `c3 ed 03` + zeros |
| id != 1 or TA cmd 25 error | 0 | **1008 B**: `c6 ed 03` + zeros |
| success | 0 | **3+sig_len B**: `00 <u16 sig_len LE> <signature>`; RSA-2048 = 259 B (`00 00 01` + 256 B) |

Caveats: no bounds check on `data_len` vs actual payload bytes (parent only
checks `inner_len+4 <= payload_len`); `https_client_sign` memcpy's `data_len`
bytes from `payload+0x18` (`a750–a75c`), so only send exact data. `a`/`b`
semantics and sign_type meaning (only 0 accepted, not forwarded) are unknown
inside the encrypted TA **[HYPOTHESIS]**; sweep only after approval.

### 2.6 Selector `0x20` — device secret (live-proven)

Request (12-byte LIVE-proven): `04 00 08 00 20 00 <type u32 LE> 00 00`
(e.g. `040008002000000000000000` for type 0). `type` at `payload+6` is not a
cert id.

**[STATIC]** `network_req_device_secret` @ `0x2a5e0` (asm line 10138):
`dev_info_is_encrypted` nonzero -> `sec_tee_network_get_device_secret`
(thunk @ `0x20d20` -> `cloud_get_device_secret` @ `libamt_util.so` `0xcb60`,
asm 6933) with `w0=type`, p1 out1=&nonce[16], size1=16, p2
out2=&secret[16], size2=16. TA cmd **48 (0x30)**, paramTypes `0xee1` @
`cc90` (line 7009), invoke @ `cccc` (line 7024): p0 VALUE_INPUT
`{type,0}`, p1/p2 output 16 B. On error helper sets `resp[0]=c6,
*resp_len=1` and dispatcher returns 0 -> wrapper sends raw **1 byte `c6`**.
On success: `dev_info_get_product_sn(resp+3)` sets `u16@resp+1 = sn_len`;
`bin2hex` nonce -> 32 ASCII at `resp+0x25`, `u16@resp+0x23 = 0x20`;
`bin2hex` secret -> 32 ASCII at `resp+0x67`, `u16@resp+0x65 = 0x20`;
`*resp_len=0xa7=167`, `resp[0]=0` (`2a6c8–2a7ec`). Non-encrypted branch
(`2a6ac`) derives locally from SN; not the live path.

Wire layout (167 B, verified byte-for-byte against
`duss/duss-s4secret-dump-20261219.txt` **[LIVE]**):

| off | size | content |
|---|---|---|
| 0 | 1 | `00` raw status |
| 1 | 2 | u16 SN length (14 = `0e 00`) |
| 3 | 32 | SN ASCII (`<device-serial>`, zero-padded) |
| 35 | 2 | `20 00` (32) |
| 37 | 32 | nonce as 32 ASCII hex chars (16 B value) |
| 69 | 32 | zero padding |
| 101 | 2 | `20 00` (32) |
| 103 | 32 | secret as 32 ASCII hex chars (16 B value) |
| 135 | 32 | zero padding |

Both 16-B values are fresh every call **[LIVE]**. Treat as sensitive
device-binding material.

### 2.7 Cert store, cert IDs and layout

**[STATIC]** `sec_cert_list_init(out_list, config_array, count)` @ `0x23510`
(asm 2869) is exported but uncalled in all pulled binaries. It allocates a
16-byte list (`+0 count`, `+8 entries`) and `count` entries of `0x98` bytes.
Each config entry is `0x40` bytes; copy at `235b8–235d0` maps:

| entry off | config off | meaning |
|---|---|---|
| +0x00 / +0x08 | +0x00 | u32 cert id (duplicated) |
| +0x0c | +0x04 | type: 0=p12, 1=x509-in-p12, 2=x509 |
| +0x10 | +0x08 | init pass (loop runs passes 0..4 only: `23700–23708` stops at `w26==5`; R6 said 0..5, off by one) |
| +0x14 | +0x0c | byte legal for check/md5/path |
| +0x16 | +0x0e | byte legal for sign |
| +0x17 | +0x0f | byte construct-chain-after-parse |
| +0x18 | +0x10 | char* file path |
| +0x20 | +0x18 | u32 issuer cert id |
| +0x24..0x44 | +0x1c..0x3c | 8× u32 dependency cert ids |
| +0x48 | runtime | status 0=init,1=parsed,2=ready (`cert_set_state` @ `0x247f0`, asm 4074) |
| +0x50..0x78 | ops table copied | init, ?, check, md5, path, sign |
| +0x80/+0x88 | runtime | chain length / chain data ptr |
| +0x90 | runtime | list back-pointer |

Ops tables (LIEF `AARCH64_RELATIVE` verified): type0 @ `0x6cfe8` →
`23ea0` init, `0` , `240d0` check, `242d0` md5, `244a0` path, `24690` sign;
type1 @ `0x6d018` → `24bf0`, `0`, `24f50`, `242d0`, `244a0`, `0`;
type2 @ `0x6d048` → `25420`, `0`, `0`, `0`, `244a0`, `0`.
`sec_cert_find_cert` @ `0x23330` (asm 2747) is a linear scan by entry id,
stride `0x98`. Init failure frees the whole list (`2379c–23808`).

IDs are arbitrary u32 values chosen by the (unpulled) config-array owner.
Known: **id 1 = device PKCS#12** (all three TEE thunks gate on `cmp w0,#1`:
`20c50` pkcs12_parse, `20c70` rsa_sign, `20ca0` https_check_private_key);
**[HYPOTHESIS]** path `/factory_data/device.p12` (used by
`generate_verify_file` @ `libamt_util.so` `0x11a40`). Other IDs unknown;
likely WM-CA issuer/chain entries of type 1/2 as dependencies, but no pulled
artifact contains the config array.

`libdji_secure.so` has no `.init_array`; global `0x6d260` is written only at
`2a05c` (`sec_cmd_comm_network_set_certs_list` @ `0x2a050`, asm 9782). Checked
dynamic imports of `dji_sec`, `dji_network`, `dji_sys`, `dji_amt`,
`dji_blackbox`, `dji_config_store`, `dji_update_engine`, `libamt_util.so`,
`libduml_frwk.so`: no import of `sec_cert_list_init` or
`sec_cmd_comm_network_set_certs_list`; `dji_sec` imports no `sec_cert*`
symbols. Correction: trackC called `/etc/ac_config.json` cert config; xrefs
to `0xea02` are only in `parse_dev_config_file` @ `0x65cb0` (asm 71293, called
from `read_from_config_file*` @ `0x6668c/0x66800`), not in the cert
subsystem. The cert config array source remains unpulled **[HYPOTHESIS]**.

Cert/private-key facts **[LIVE/REPLAY]**: `/factory_data/device.p12` is 2479 B
(0x9af), SHA-1 MAC protected, offline password search negative over finite
spaces; TA cmd 24 parses it without a password parameter and returns an
885-byte DER X.509 cert (subject `... CN=<board-id>, DC=<device-serial>`,
issuer `CN=WM CA, O=DJI WM`, serial
`D59ACFB11B2CEF21CDCC57205C63A107`, RSA-2048; preserved
`device_cert.der`, SHA-256 prefix `dc9590dcd9fa01ac`). Temp parse paths:
`/tmp/cert_%p_%d.cert.tmp` (`0xde8c`), `/tmp/cert_%d.cert_chain.tmp`
(`0xf281`); `/tmp/device.der` is the runtime extract path. `sec_cert_read_cert`
@ `0x22e50` printf's cert bytes to stdout (minor log leak, R6).

## 3. TA cmd 24 / cmd 48 and read-only enumeration

### 3.1 TA cmd 24 — `pkcs12_parse` (certificate extraction, not ID enumeration)

**[STATIC]** `libamt_util.so` `pkcs12_parse` @ `0xa2b0` (asm 4296):
paramTypes `0xed` @ `0xa3ec` (line 4375), cmd `0x18` @ `0xa400` (4380),
invoke @ `0xa428` (4390). Signature
`pkcs12_parse(const char *p12_path /*x0*/, const char *out_path /*x1*/)`:

- p0 = registered partial INPUT memref, size = `st_size` of p12 file, filled
  by fopen/fread helper @ `0xa4b0`;
- p1 = registered partial OUTPUT memref, same size; TA updates `p1.size`; on
  success wrapper helper @ `0xa580` writes `p1.size` bytes to `out_path`;
- **no password parameter**; p2/p3 NONE.

**[LIVE]** preserved `w_c24_p12.log` (line 7 preload 2479 B; line 10 output):
`nparams=2 cmd=00000018`, `INVOKE ret=0`, output = 885-byte DER certificate
(`30 82 03 71 ...`) + zero padding. The 885-byte DER is the one device cert
(`device_cert.der`); no cert id/index is involved. Callers in pulled
binaries: `generate_verify_file` @ `libamt_util.so` `0x11a40`
(`/factory_data/device.p12` -> `/tmp/device.der`), `libdji_secure` cert thunk
@ `0x20c50` (id 1 only), and `dji_amt` @ `0x101f0` (see §3.4).

### 3.2 TA cmd 48 — `cloud_get_device_secret` (nonce/secret oracle, not certs)

**[STATIC]** `libamt_util.so` `cloud_get_device_secret` @ `0xcb60` (asm 6933):
paramTypes `0xee1` @ `0xcc90` (7009), cmd `0x30` @ `0xcca8` (7015), invoke @
`0xcccc` (7024). p0=VALUE_INPUT `{a=type,b=0}`; p1=output memref size arg w2
(real caller 16 B nonce); p2=output memref size arg x4 (16 B secret); p3
NONE. **[LIVE]** `oracle-logs/t_c48_t0.log` etc: `nparams=3 cmd=00000030`,
`ret=0` for types 0–4 and 0xff; p1/p2 are 16-byte fresh values each call
(types 0 run 1 ≠ run 2; see `n3-live-oracles-2026-12-19.md` §2). This is not
a certificate store or ID enumerator; DUSS selector `0x20` wraps it with the
device serial (§2.6).

### 3.3 How to enumerate cert ids read-only

There is no cert-id enumerator in TA cmd 24 or 48. The only cert-id-indexed
surface is DUSS cid `0x36` subcmd `4` selector `0x01`/`0x02`, and it only
finds entries if the serving process has registered the cert list at
`0x6d260` (likely NULL in `dji_sec`, §2.7). Safe procedure for a later
serialized session:

1. Send liveness control (harmless default selector):
   `data=0x0400040003000000` (8 bytes: `04 00 04 00 03 00 00 00`) ->
   expect **1 byte `c0`** (default case `0x2a170`).
2. Sweep selector `0x01` over ids `0,1,2,...,0x20,0x100,0xffffffff` (12-byte
   payload `04 00 08 00 01 00 <id LE> 00 00`). Pure file read, no TA, no
   writes. Interpret **[STATIC]**:
   - **1 byte `e3`** -> id absent **or list NULL** (indistinguishable);
   - **17 bytes beginning `00`** -> valid initialized cert; bytes 1..16 =
     MD5 of its backing file; id 1 expected
     `00 addd349cf78c6de03ff36f826b57fa30` if path is device.p12;
   - **17 bytes beginning `c2/c3/c5/01/c6`** -> valid id but flag/status/no
     op/file error.
3. For any id that returned 17 B, use selector `0x02` (`04 00 08 00 02 00
   <id LE> 00 00`) to disclose its path **[STATIC]**: success =
   `[00][u16 path_len][path]` (`path_len+3` B); op error = 131 B
   `[ret][80 00][128 zero]`; missing = 1 B `e3`.
4. If all ids return `e3`, the list is NULL in `dji_sec`; stop, do not fire
   selector `0x10` or `0x00`. Only if selector `0x01` shows a live cert id
   may a harmless sign-reachability probe (selector `0x10` with sign_type=1,
   §4.4) be considered.

Expected id-1 selector `0x01`/`0x02` values if a list exists **[REPLAY]**:
`device.p12` size 2479 = `0x9af`, MD5 = `addd349cf78c6de03ff36f826b57fa30`;
path `/factory_data/device.p12` (24 bytes) -> selector `0x02` response
`00 18 00 2f 66 61 63 74 6f 72 79 5f 64 61 74 61 2f 64 65 76 69 63 65 2e
70 31 32`.

### 3.4 Adjacent endpoint: `dji_amt` host `0x1c02` also serves cmd `0x36`

Not covered by R6/R7: **[STATIC]** `/tmp/zv900/dji_amt` (ELF64, stripped,
`.gnu_debugdata` 95 symbols) has a static cmd_set-0 table @ `0x14c58`
(249 entries, `0xf9`) and a cmd_set-33 table @ `0x163b0` (6 entries); entry
`0x36` @ `0x15168` has `AARCH64_RELATIVE` addend `0xc2a0`
(`sys_amt_security`; verified with LIEF). Table setup is in
`sys_amt_all_event_start` @ `0xecf0` (`ed8c/ed90/ed94/ed98` store table ptrs
and sizes into `duss_event_create_client` arrays). Host id: `amt_service`
-> `0x1c02` **[REPLAY]** (`findings/protocol/duml-and-duss.md` service map;
`evidence-R9/getprop.txt:47` `init.svc.dji_amt=running`;
`oracle-logs/device-full-20261219/daemon.log` socket
`@/duss/mb/0x1c02`). Not live-probed in T03.

`sys_amt_security` wrapper @ `0xc2a0`: zeros 1028-byte response buffer, calls
`dji_command_security_module_general(payload=msg+0x14, payload_len, resp,
&resp_len)` @ `0xfc80`, always replies via
`duss_event_resp_data_without_retcode` (`c340–c350`). `fc80` requires
`payload_len >= 4`; `subcmd = payload[0]`; dispatch table for subcmd `2..6`
@ file offset `0x5a8c` (`00 2c 16 41 30`, base `0xfd3c`):

| subcmd | case | behavior | class |
|---|---|---|---|
| 2 | `0xfd3c` | default `e3`/1 B; secondary u16 selector @ `payload+6` 0..4 -> table @ `0x5a91` | mixed |
| 3 | `0xfdec` | len>=10: if `payload[4]=payload[5]=0`, calls `dji_upgrade_get_unrd("firmware.antirollback",21,resp+1,&4)` (ops @ `0x14c20` reloc to symbol `dji_upgrade_get_unrd`), reply `[ret][4 B]` len 5; else `e1`/1 B. Len<10 takes `fdf4` -> returns without setting `resp_len`; wrapper may send 1028 zero bytes | RO read / quirk |
| **4** | `0xfd94` | len>9 then selector u16@`payload+4` must be 0 (`fe74–ff28`), certarg u32@`payload+6` must be 1 (`ff28`); **certificate binding check** | **RO parse check** |
| 5 | `0xfe40` | reply `e1 <subcmd>` len 2 | inert |
| 6 | `0xfdfc` | secondary u16 @ `payload+6`: 0 -> ops_lock[0] @ `0x14c40` -> `0xcf20 lock_req_otp`; 1 -> `0x14c48` -> `0xd100 lock_otp_run` | **SC OTP/lock** |
| other | `0xfe40` | reply `e1 <subcmd>` len 2 | inert |

Subcmd 2 secondary selectors (`u16 @ payload+6`, `0xfd4c`):
0 -> `ops_amt[0]` @ `0x14c28` -> `0xc670 otp_req`;
1 -> `ops_amt[1]` @ `0x14c30` -> `0xc850 otp_burn` (**OTP burn**);
2 -> `ops_amt[2]` @ `0x14c38` -> `0xc9f0 otp_product`;
3 -> reads `/proc/cmdline` for `androidboot.slot_suffix=1/2` (`0x10004`,
returns 2 B `00 01` / `00 02`, or `e0 00`);
4 -> `check_single_slot_sha1` for slots 1/2 (`0x1009c`, 3 B).
Operations tables are installed by `sys_amt_init_sec_ops` @ `0xc570`
(0x14c28 -> global `0x3c208`, 0x14c40 -> `0x3c210`, 0x14c20 -> `0x3c218`,
auth flag `0x1799c`). **Only subcmd 4 selector 0 certarg 1 is relevant to
this cert track; never send subcmd 2 selectors 0/1/2 or subcmd 6.**

Subcmd 4 certificate check (`0xfd94` -> `0xfe74` -> `0xff28` -> `0x101f0`):
- pre-check `payload_len > 9`; insufficient -> `e0`/1 B;
- selector u16@`payload+4` must be `0`; else log `unsupport action(0x%04x)`
  -> `e0`/1 B;
- certarg u32@`payload+6` must be `1`; else log
  `[SEC comm network]doesn't support certag(%d)` (`0x4c79`; function name in
  log head `0x5681 = network_comm_check_cert`) -> `e0`/1 B;
- calls `access("/factory_data/device.p12",F_OK)`:
  - absent -> `resp[0]=1`, len 1 (`0xff94`);
  - present -> `pkcs12_parse("/factory_data/device.p12","/tmp/device.der")`
    @ PLT `0x12120` (`0x101f0–0x10200`; strings `0x3dc2`, `0x45e2`). This is
    the libamt_util/TA cmd 24 wrapper (no password). Failure -> `resp[0]=2`,
    len 1 (`0x1025c`);
  - success -> local helper @ `0xbb10` gets product SN from `/proc/cmdline`
    type 4 (`production_sn=`; string tables `0x3838/0x3842/0x3851`), then
    stats/reads `/tmp/device.der`, `d2i_X509`, walks subject name entries,
    checks `OBJ_obj2nid == 0x187` (391 = `NID_domainComponent`, external
    OpenSSL `obj_mac.h`:3891), compares ASN1 string length+bytes with product
    SN (`0x10348–0x10400`; mismatch log string `0x5699`); success
    `resp[0]=0`, mismatch/SN fail -> `3`, X509/read parse fail -> `2`
    (`0x10548/0x10560`).
- response is **1 byte** raw: `00` success, `01` p12 absent, `02` p12/der
  parse failure, `03` product-SN retrieval or cert-DC mismatch/short,
  `e0` bad selector/certarg/too-short.
- **Side effect:** calls TA cmd 24 and writes `/tmp/device.der`; otherwise
  no persistent state. Expected on this unit `00` **[HYPOTHESIS]** because
  the known cert subject DC equals `/proc/cmdline production_sn`
  (`<device-serial>`) [REPLAY]. Host `0x1c02` probe payload (10 B):
  `data=0x04000000000001000000` (subcmd 04, selector 00 00 @+4, certarg
  01 00 00 00 @+6). Do not confuse with `dji_sec` host `0x1c04` selector
  `0x20`.

## 4. RSA sign (`selector 0x10` / TA cmd 25) risk assessment

**Required inputs / gates [STATIC]:** cid `0x36` subcmd 4, selector `0x0010`,
cert id 1, `sign_type=0`, `a`, `b`, `data_len`, `data[]`, resp capacity >3.
Cert entry must exist in list @`0x6d260`, type 0 (sign op present), legal-sign
flag `entry+0x16` set, status 2, id == 1. Only sign_type 0 is accepted and it
is not forwarded to the TA (likely request-policy selector; actual schema not
recoverable **[HYPOTHESIS]**). `a`/`b` are forwarded as TA VALUE_INPUT
`{a,b}`; algorithm/key selection semantics are inside the encrypted TA
(`IM*H`, PRAK/TBIE) **[HYPOTHESIS]**. `https_client_sign` fixed output shm
256 B, so max sig_len 256.

**Key/cert selection:** dispatcher `sec_cert_find_cert(list, cert_id)` selects
entry; `cert_req_rsa_sign` uses entry id; thunk `0x20c70` hard-gates id 1;
TA cmd 25 signs with the factory-provisioned device key inside the AMT TA
(UUID `e91c9402-64a0-470f-88e7-bf5d3c606b6a`, login public). Normal world
never sees the private key; TA cmd 24 returns only the certificate (885 B).
Offline p12 password search remains negative over completed finite spaces
(`n3-live-oracles-2026-12-19.md` §7 update; **[HYPOTHESIS]** password held
inside TA).

**Live TA cmd 25 status [REPLAY]:** `w_c25_sign.log`, `x_c25_sign00.log`,
`x_c25_sign10.log` (`oracle-logs/device-full-20261219/`) all show
`nparams=3 cmd=00000019`, `INVOKE rc=0 ret=ffff0006 origin=00000004`, shm
output zeros. Tried data `HELLO` 5 B, selectors (0,0)/(1,0), both param
orders; exact contract unresolved **[HYPOTHESIS]** (could be data length,
padding, a/b values, or TA-side provisioning/state). Do not brute-force.

**Oracle/operational risk:**
- If reachable, returns an RSA signature over chosen data under the device
  HTTPS client identity key -> impersonation/relay/TLS-client-auth risk;
  treat any 259-byte response as sensitive key-operation output.
- Unknown TA-internal counters/state **[HYPOTHESIS]**; per-call TEEC
  context/session + two shm allocs (`0xa6cc–0xa814`) -> resource churn if
  spammed, minor DoS vector; no RPMB/anti-rollback/license/activation access
  in this chain **[STATIC]**.
- DUSS data_len has no bounds check vs actual payload; malformed probe can
  copy out-of-bounds payload bytes into TA shm.
- No live sign was fired; hazard status per `n3-operational-hazards.md` H1–H13
  remains "sensitive until assessed / no execution without approval".

**Harmless reachability probe (no TA call) [STATIC]:** selector `0x10`,
cert_id 1, sign_type 1: `data=0x04000a0010000100000001000000`; control id
`0xffffffff`: `data=0x04000a001000ffffffff01000000`. Reply: **1 B `e3`** =
list NULL/id absent (stop), **1 B `c1`** = id present and sign_type gate hit
(list exists; do not proceed to real sign without approval). Never send
sign_type 0 until authorized.

## 5. Read-only `dji_sec` cmd_id map and safe probe recipes

### 5.1 Response-framing conventions

| handler wrapper | success wire | error wire |
|---|---|---|
| `duss_event_resp_data` (`0x193b50`) | `00` retcode + data | `resp_err`: 1 B error |
| `duss_event_resp_data_without_retcode` | raw buffer including buffer's own byte 0 | `resp_err`: 1 B error |

**[STATIC]** Mapping: `0x01`, `0x0e`, `0x51`, `0x32`, `0x74`, `0xe5 sub0xff`
use `resp_data` (prepend `00`); `0x36`, `0xe0`, `0xe1`, `0xe2` use
`without_retcode`; `0x8e` / `0x00` framework use `resp_data_v2` (prepend `00`);
`0x2f` uses `resp_data`.

### 5.2 Top-level commands (full 11-entry static table + framework built-ins)

| cid | handler (address) | class / payload | response data | safe recipe (msg_send `data=`) |
|---|---|---|---|---|
| `0x00` | `duss_event_ping` `libduml_frwk.so` `0x1a2500` (asm 234576) | **RO echo**; any payload | `00` + exact payload, `1+N` B | `0x4142434445464748` -> 9 B `00 41 42 43 44 45 46 47 48` |
| `0x01` | `sys_common_dev_ver_get_handler` `dji_sec` `0x9510` (asm 483) | **RO**; payload ignored | 31 B fixed struct; bytes: `00` retcode, `12`, 16×`00`, `29 3b`, `00`, `0a`, u32 version LE, `01 00 00 00`, `00`. Version from TA cmd `0x41` (`dji_keyrepo_read_pack_version` @ `libamt_util.so` `0xda20`, asm 7887); wrapper writes version only on invoke success (`db24`, line 7952); on this unit TA ret `0xffffffff` [REPLAY] -> version stays `00000000` | `0x0000040000000000` -> expect 31 B `001200000000000000000000000000000000293b000a000000000100000000` |
| `0x0e` | `sec_heartbeat_command_general` `0xd920` (asm 4811) | **RO stub**; payload only logged | `00` + 160×`00` = 161 B, always | `0x0000040000000000` -> 161 zero bytes |
| `0x51` | `sys_sec_djicare_req_rc_sn_chipid_receive` `0x10fc0` (asm 8287) | **RO identifiers**; reads only `payload[0]` pattern (len unchecked; send ≥1) | pattern `02`: `00 09 00` + 9-byte TA chip id (`amt_get_uuid`, TA cmd 1; value encodes `chip_sn`, e.g. `01 14 68 34 36 59 38 41 50` [REPLAY]) = 12 B. pattern `04`: `00` + u16 `sn_len` + SN ASCII from `/proc/cmdline production_sn=` via `popen`=`3+sn_len` B (14-char serial -> 17 B `00 0e 00` + `<device-serial>`). other -> 1 B `e3`; callee failure -> 1 B `d6` | `0x0200000000000000` (chip id) or `0x0400000000000000` (SN). Treat output sensitive. |
| `0x8e` | `duss_event_query_msg_stats` `libduml_frwk` `0x19f080` (asm 231194) | **RO**; requires `payload[0]=0` and exactly 14 B | 58 B = `00` + 57-byte link-stats blob; `df` (1 B) if flow not found/other error; `e3` (1 B) if length/params reject | corrected LE payload `0x000000041c0000041c0100000000` (cmd_type `00`, src_a `0000`, src_b `041c`=0x1c04, target_a `0000`, target_b `041c`, msg_id `01000000`, mode `00`). R7's example `0000001c04...` had the u16 pairs byte-swapped; vary pair order if `df`/`e3`. |
| `0x2f` | `duss_trans_diag_event` `0x1a0240` (asm 232345) | **mixed**; op `payload[0]`: only `0x01` is RO loopback; ops `0x02..0x22` active pings/state | op1: u16 `len` @payload+1 capped 1008; wire `00` + u16 `len` + (`len-2`)×`5f` (`1+len` B) | `0x011000` -> 17 B `00 10 00` + 14×`5f`. Do not use other ops. |
| `0x74` | `sec_dp_command_general` `0x13380` (asm 10556) -> `sec_cmd_dp_command_handler` @ `libdji_secure` `0x2d840` (asm 13395) | **only subcmd 0 is fixed RO ack**; all other subcmds password ops (SC) | subcmd 0: dispatcher @ `0x2d97c` sets `resp[0]=1,*resp_len=4`, buffer zeroed -> wire 5 B `00 01 00 00 00` | `0x0000040000000000` -> 5 B. Do not send other subcmds. |
| `0x32` | `sec_act_command_general` `0xd810` (asm 4743) -> `sec_cmd_act_command_handler` @ `0x27320` (asm 6873) | **activation**; only subcmd 0 is fixed RO no-op (`0x273a0`); other subcmds include RPMB counter write/reboot/onetime auth (SC; see R8) | subcmd 0: `resp[0]=3,*resp_len=1` -> wire 2 B `00 03` | `0x0000040000000000` -> 2 B `00 03`. Do not use other subcmds without hazard review (R8 lists some RO reads: 0x31/0x37/0x3f type1-2). |
| `0xe0` | `sec_dbg_command_misc_handler` `0xa1f0` (asm 1299) -> `sec_cmd_dbg_misc_event_handler` @ `0x2b440` (asm 11068) | **debug misc**; gate byte `0x1b610` bit0 open on unit; `subcmd=u16@payload[0]` 0..5. Subcmd `2` **RO**; 0/1/4/5 are generate/thread/verify; 3/>5 error | subcmd 2 (`0x2b598`): `*resp_len=5`; `resp[0]=0`; `sec_tee_amt_get_secure_debug_count` -> `dji_get_unrd("SecureDebug",11,resp+1,4)`; wire 5 B `00` + 4-byte count (raw little-endian; zeros if call fails) | `0x0200000000000000` (first 2 bytes `02 00`) -> 5 B. Do not send subcmd 0 (>39 B gen), 1 (thread hook), 4/5 (verify). |
| `0xe1` | `sec_dbg_command_req_handler` `0xa430` (asm 1441) -> master `0x2bae0` (asm 11500) / slave `0x2bbf0` (asm 11570) | **RO**; requires `payload_len > 7`; role global `0x1b0ac` master==0. `u32@payload+4 != 0` -> status 1; `==0` -> SN + 4-B nonce | 39 B raw (`without_retcode`): `resp[0]` `0` (or `1` if u32@+4 nonzero), `u16@+1` SN len, SN at `+3` (master `dev_info_get_product_sn`, slave `dev_info_get_chip_sn`), `u32@+0x23` nonce from `sec_tee_amt_get_nonce_4Byte` -> `amt_get_nonce` TA cmd 5; rest zeros | `0x0000040000000000` (live sweep already hit this; 39 B) or `0x0000000001000000` for 39 B starting `01` (no SN/nonce). Identifier/nonce-disclosing; TA nonce query read-only. |
| `0xe2` | `sec_dbg_command_auth_handler` `0xa630` (asm 1569) -> `0x2bd00` (asm 11640) | **SC/debug unlock**; requires ≥180 B; valid TA-signed auth triggers `hook_after_debug_on` (adb/uart/sepolicy callbacks); short payload fails closed `e4`->wrapper `e3` | success raw 1 B `00` (verify ok; callbacks run) or `01` (fail); short/error 1 B `e3` | Do **not** send ≥180 B. Only an invalid short probe has value (live already got e3 with 8 B). |
| `0xe5` | `sys_sec_djicare_gls_general` `0xf8b0` (asm 6817) | gate global `0x1b680` (`dev_info_is_production`) open [LIVE]; subcmd table @ `0x6888`; **subcmd `0xff` RO echo**; `0x03` loss-verify SC; `0x10` generate; `0x12` whitelist write SC; `0x17` verify; `0x43` rcinfo; other -> e3 | subcmd `0xff` (`0xf9cc`): buffer zeroed (160 B) then `resp[0]=0xff`; calls `resp_data(..., len=1)` -> wire **2 B `00 ff`** (correction to R8's "64-byte" note) | `0xff00000000000000` -> 2 B `00 ff`. Do not probe `0x12`/`0x03` etc. |
| `0x2a` | `sys_common_general_file_trans_handler` `0x9650` (asm 561) + ack `0x9790` (asm 640) | **SC when enabled**, currently disabled: enable bytes @ `0x1b5d8` and `0x1b5d8+0x10` are 0 -> `resp_err(0xc0)` | 1 B `c0` (live) | inert control only; not a data source. Do not rely if config changes. |
| `0xbe`/`0xbf` | framework availability mgmt `0x19f340`/`0x19f870` | **SC by design**, inert here ("rs manager not supported") | 1 B `d6` [LIVE sweep] | no data; avoid. |
| `0xfa` | `duss_event_log_control` `libduml_frwk` `0x1a90e0` (asm 241469) | **CONTROL — NOT read-only**. `payload[0]` type 0..9 -> unresolved `duss_log_control` (`1a9190`/`1a91e0`/`1a92a4`) can change log level/module filtering | success 5 B `00` + u32 result | **do not use for dumping**; task prompt's "read-only 0xfa" is corrected here (R7/R8 classify as control). |
| `0x89`, `0x8f`, `0xaa`, `0x51/0x05` | framework shell / route-switch / sniffer / wl-route-switch | **CONTROL**; `00/8f`/`51/05`/route_control can drop USB/adb (hazard H5) | — | do not probe. |

### 5.3 Other sub-operation read-only notes (cid `0x36`, cite R8)

- subcmd 4 selector `0x01`/`0x02`: pure file reads (above).
- subcmd 5 payload[4]=`2` (`verify_req`, exact len `0xb9`): TA verify only,
  read-only (R8 §5.2; not a data dump; do not send unless specifically
  testing verify).
- subcmd 6 payload[4]=`3`, payload[6]=`3` (`get_state`): read-only license
  state (R8 §5.3); adjacent delete/enable are SC — avoid.
- Everything else in cid `0x36` (subcmd 3 antirollback write, subcmd 5
  data_req generation is safe-but-noisy, subcmd 6 fetch/enable/delete,
  subcmd 4 selector 0x10 sign) is state-changing or sensitive.

## 6. Safe read-only experiments for a later serialized live session

**Do not run now.** Preconditions for any future session: coordinate shared
device access; one request at a time; background each invoke with `timeout`
+ log and check `ps` for D-state TEE RPC afterward (hazard H9); do not toggle
`dji.sec_service` for logging (R9 §6); rely on response bytes/length because
the serving pid 2750 emitted no logs after 14:02:36 local and its last
`[SEC comm]` line was 14:02:05 [REPLAY `trackR9-logging.md`].
Use `msg_send` via DUML `00/89` receiver `0x5D`; extract full `resp_data`
between `resp_data:` and `msg_send end`; note `resp_len` authoritative.

Proposed read-only probes (all `host_id=0x1c04 cmd_set=0x00` unless noted):

| # | cid | `data=0x` | expected response | meaning / caveat |
|---|---|---|---|---|
| E1 | `0x01` | `0000040000000000` | 31 B hex in table §5.2 (version `00000000` expected) | keyrepo version; TA cmd 0x41 read |
| E2 | `0x0e` | `0000040000000000` | 161 zero bytes | heartbeat stub; confirms endpoint |
| E3 | `0x00` | `4142434445464748` | `004142434445464748` | ping echo |
| E4 | `0x51` | `0200000000000000` | 12 B `000900` + 9 B chip id | identifier-disclosing |
| E5 | `0x51` | `0400000000000000` | `000e00` + `<device-serial>` (17 B) | product SN; spawns popen; identifier-disclosing |
| E6 | `0x74` | `0000040000000000` | `0001000000` (5 B) | only subcmd 0 safe |
| E7 | `0x32` | `0000040000000000` | `0003` (2 B) | only subcmd 0 safe |
| E8 | `0x8e` | `000000041c0000041c0100000000` | 58 B `00`+57 B stats, or `df`/`e3` 1 B | corrected LE pairs; read-only |
| E9 | `0x2f` | `011000` | `001000` + 14×`5f` (17 B) | op 1 loopback only |
| E10 | `0xe1` | `0000040000000000` | 39 B raw: `00`, u16 SN len, SN, zeros, u32 nonce @+0x23 | already exercised by prior sweep; read-only SN+nonce, sensitive |
| E11 | `0xe0` | `0200000000000000` | 5 B `00` + 4 B count (or zeros) | subcmd 2 debug count via `dji_get_unrd("SecureDebug")` |
| E12 | `0xe5` | `ff00000000000000` | `00ff` (2 B) | subcmd 0xff echo; gate open |
| E13 | `0x36` | `0400040003000000` | 1 B `c0` | cert dispatcher liveness/default selector; no cert/TA access |
| E14 | `0x36` | `040008000100010000000000` then ids `0,2..0x20,0x100,0xffffffff` | 1 B `e3` expected if list NULL; 17 B `00`+MD5 if cert exists | selector 0x01 cert_md5 enumeration (pure file read; no TA/writes) |
| E15 | `0x36` | `040008000200010000000000` (only if E14 id1 gave 17 B) | 27 B `001800` + `/factory_data/device.p12`, or 131 B error | selector 0x02 path disclosure (pure read); 1 B `e3` if absent/list NULL |
| E16 | `0x36` | `04000a0010000100000001000000` (only if E14 showed id1) | 1 B `e3` (list NULL/absent) or 1 B `c1` (cert present, sign_type gate) | harmless selector 0x10 reachability; **no TA call**; never send sign_type=0 without approval |
| E17 | `0x36` host `0x1c02` (`dji_amt`) | `04000000000001000000` | 1 B `00` success / `01` p12 absent / `02` parse fail / `03` SN mismatch / `e0` bad arg | optional cert-binding check; calls TA cmd 24 and writes `/tmp/device.der`; host 0x1c02 only. Do not send other `dji_amt` 0x36 subcmds. |

Explicitly forbidden in any unapproved session: cid `0x36` subcmd 3/5/6;
cid `0x36` selector `0x10` with sign_type 0; `dji_amt` cmd `0x36` subcmd 2
selectors 0/1/2 and subcmd 6; cid `0xfa`; cid `0xe2` with ≥180 B; cid
`0x32` subcmds other than 0 without separate hazard clearance; cid `0x74`
subcmds other than 0; `route_control`/`00/8f`/`51/05` (USB drop hazard H5);
`dji.sec_service` toggle (R9).

Host-side read-only file checks for a later session (not DUSS; no device
commands in T03): `ls -la /factory_data /etc/ac_config.json /tmp/device.der
/tmp/cert_* 2>/dev/null`; compare `/tmp/device.der` and any
`/tmp/cert_*.cert.tmp` SHA-256 to preserved `device_cert.der`; inspect
`/etc/ac_config.json` only to confirm/disprove any cert config relation (we
expect unrelated device/connection config per §2.7).

## 7. Static evidence index, corrections, gaps

### 7.1 Address/line index

| fact | file:address (asm line) |
|---|---|
| cid `0x36` dji_sec wrapper/gates/resp framing | `dji_sec.asm` `0xb4f0` (2506), `0xb520–b540` (2518), `0xb5b8` (2556), `0xb618` (2625), `0xb758` (2660) |
| cid `0x36` subcmd dispatcher/table | `libdji_secure.asm` `0x28980` (8321), `0x28a38–0x28a68` (8367–8379), table `0x12143` = `00 12 06 0c` |
| cert selector dispatcher/table | `libdji_secure.asm` `0x2a070` (9790), `0x2a0e8` (9820), table `0x12147` (33 B), cases `0x2a10c` (9829), `0x2a1d0` (9878), `0x2a21c` (9897), `0x2a274` (9919), `0x2a2e0` (9946), default `0x2a170` (9854), `0x2a5e0` (10138) |
| cert core | `sec_cert_find_cert` `0x23330` (2747), `sec_cert_list_init` `0x23510` (2869), `sec_cert_check` `0x239f0` (3183), `get_path` `0x23af0` (3247), `get_md5` `0x23bf0` (3311), `req_rsa_sign` `0x23cf0` (3375), `cert_p12_init` `0x23ea0` (3479), `cert_p12_check` `0x240d0` (3619), `cert_req_md5` `0x242d0` (3747), `cert_req_path` `0x244a0` (3862), `cert_req_rsa_sign` `0x24690` (3986), `cert_set_state` `0x247f0` (4074), `cert_init_childs` `0x248a0` (4117), `cert_x509_in_p12_init` `0x24bf0` (4328), check `0x24f50` (4543), `x509_init` `0x25420` (4851) |
| TEE thunks | `sec_tee_network_cert_parse` `0x20c50` (228), `rsa_sign` `0x20c70` (238), `check_private_key` `0x20ca0` (251), `get_device_secret` `0x20d20` (283), `sec_tee_amt_get_secure_debug_count` `0x209e0` (70), `get_nonce_4Byte` `0x20990` (50) |
| list global/setters | `sec_cmd_comm_network_set_certs_list` `0x2a050` (9782), `str x8,[0x6d260]` at `0x2a05c`; reads at `0x2a110/2a2f8/2a370/2a3d8` |
| TA wrappers | `pkcs12_parse` `libamt_util.asm` `0xa2b0` (4296), `0xa3ec` (4375), `0xa400` (4380), `0xa428` (4390); `https_client_sign` `0xa650` (4528), `0xa790` (4608), `0xa798` (4610), `0xa7b4` (4617); `https_check_private_key` `0xa850` (4658); `cloud_get_device_secret` `0xcb60` (6933), `0xcccc` (7024); `dji_keyrepo_read_pack_version` `0xda20` (7887), `0xdb00` (7943), `0xdb24` (7952); `amt_get_uuid` `0x68e0` (551), invoke `0x6a04`; `amt_get_nonce` `0x6a90` (659), invoke `0x6b6c` |
| read-only handlers | cid `0x01` `dji_sec.asm` `0x9510` (483); `0x0e` `0xd920` (4811); `0x51` `0x10fc0` (8287), patterns `0x11050`/`0x110ac`/`0x11170`; `0x2a` `0x9650` (561)/`0x9790` (640); `0x32` `0xd810` (4743)->`0x27320` (6873); `0x74` `0x13380` (10556)->`0x2d840` (13395); `0xe0` `0xa1f0` (1299)->`0x2b440` (11068); `0xe1` `0xa430` (1441)->`0x2bae0` (11500)/`0x2bbf0` (11570); `0xe2` `0xa630` (1569)->`0x2bd00` (11640); `0xe5` `0xf8b0` (6817) |
| framework | `duss_event_ping` `0x1a2500` (234576); `query_msg_stats` `0x19f080` (231194); `trans_diag` `0x1a0240` (232345); `log_control` `0x1a90e0` (241469); `duss_event_resp_data` `0x193b50` (219502); `resp_data_v2` `0x193bf0` (219544); shell `0x1a2570` (234606) |
| `dji_amt` cmd `0x36` | ELF `/tmp/zv900/dji_amt`; cmd table `0x14c58` entry `0x36` @ `0x15168` -> reloc `0xc2a0`; wrapper `0xc2a0`; dispatcher `0xfc80`; subcmd4 `0xfd94`, selector/certarg `0xfe74`/`0xff28`, `pkcs12_parse` call `0x101f0`; strings offsets `0x3dc2` `/factory_data/device.p12`, `0x45e2` `/tmp/device.der`, `0x5681` `network_comm_check_cert`, `0x4c79` certarg log, `0x5699` SN mismatch, `0x4986` log head; ops init `0xc570` and tables `0x14c20/28/38/40/48` |
| preserved live logs | `~/goggles-backup/n3-oracles-20261219/oracle-logs/device-full-20261219/w_c24_p12.log` (lines 7,10); `.../w_c25_sign.log`, `x_c25_sign00.log`, `x_c25_sign10.log` (lines 7–10); `oracle-logs/t_c48_t0.log`; `duss/duss-s4secret-dump-20261219.txt`; `device_cert.der` (885 B); `oracle-logs/device-full-20261219/daemon.log`; `evidence-R9/getprop.txt` line 47 |

### 7.2 Corrections / review notes

1. **R6 pass count:** `sec_cert_list_init` executes init passes `0..4` (5
   passes; `w26` stops when incremented to 5 at `23700–23708`), not 6
   (`0..5`).
2. **R6 selector `0x00` side effect confirmed:** `cert_p12_check` @ `0x240d0`
   re-invokes TA cmd 24 and writes `/tmp/cert_%p_%d.cert.tmp` on every check
   for a type-0 entry (the status 1/2 early return at `23edc–23eec` belongs
   to `cert_p12_init` @ `0x23ea0`, not the check handler). Keep selector
   `0x01`/`0x02` as the read-only enumeration choices.
3. **R7 cid `0x8e` example:** `0000001c0400001c040100000000` encodes u16
   fields byte-swapped; LE-correct example is
   `000000041c0000041c0100000000` (verify field semantics if `df`/`e3`).
4. **R8 cid `0xe5` subcmd `0xff`:** handler sends `len=1` byte `0xff` via
   `resp_data`, so wire is **2 bytes `00 ff`**, not a 64-byte echo.
5. **TrackC `/etc/ac_config.json` cert-config claim:** xrefs are in
   `parse_dev_config_file` @ `0x65cb0` (`read_from_config_file*`), not cert
   code; no static link to `sec_cert_list_init`/`0x6d260`.
6. **Prompt `0xfa` classification:** `0xfa` is log-level control, not
   read-only; excluded from safe dump recipes.
7. **Adjacent `dji_amt` host `0x1c02`:** R6/R7 covered only `dji_sec`
   (`0x1c04`); `dji_amt` has a separate cmd `0x36` security/cert-check
   handler (`sys_amt_security`/`dji_command_security_module_general`) with
   different subcmd numbering (§3.4).

### 7.3 Gaps and next safe tests

- **Cert list registration source [HYPOTHESIS]:** config array and caller of
  `sec_cert_list_init`/`sec_cmd_comm_network_set_certs_list` live outside the
  pulled set (possibly another daemon/process). Confirm via static scan of
  unpulled binaries or read-only config listing; do not assume list exists in
  `dji_sec`.
- **Live list NULL confirmation:** serialized DUSS selector `0x01`/`0x02` id1
  sweep (E14/E15); expected 1 byte `e3` if list NULL. No TA/file side effects.
- **Cert ids other than 1 [HYPOTHESIS]:** not statically recoverable; only
  live enumeration in a process with a registered list can reveal them.
- **TA cmd 25 contract:** raw probes returned `0xffff0006` for tried
  layouts; exact `a/b`/data contract/provisioning unresolved. Do not execute
  DUSS selector `0x10` signing or further TA cmd 25 attempts without explicit
  hazard approval; treat success as sensitive.
- **TA cmd 24/48 enumeration limits:** confirmed no cert id argument;
  preserved cert DER matches `device_cert.der`; cmd 48 values fresh per call.
- **`dji_amt` cert check runtime:** static path expected `00`, but not yet
  live-probed; only test subcmd 4 selector 0 certarg 1 in a serialized
  read-only window; never test OTP/lock subcmds.
- **R9 logging:** unavailable for `[SEC comm]`; all future observations must
  be response-based; don't touch `dji.sec_service` without coordinated
  maintenance and abort criteria (`trackR9-logging.md` §6).

*T03 offline report. No live DUSS/DUML/TEE commands executed; no commits or
shared-file edits.*


