# N3 OP-TEE Supplicant, RPC Services & Kernel TEE Boundary (T07)

**Status:** research map — ✅ read-only live inventory + ⚠️ static RE of pulled binaries +
archived boot/probe logs (`REPLAY`) + upstream Linux v5.4/NVD references (`EXTERNAL`). No live
TEE/supplicant/RCE command was executed and no device state was changed during this track (only
read-only `ls`/`cat`/`grep`/`stat`/`md5sum`/`sha256sum`/`ps`/`uname`/`uptime`/`id`/`date` over
`ssh root@<lab-pi>` → `adb shell`).

**Worktree / base:** `research/n3-unexplored` @ `08baaed`; single output file, no commits.
**Device:** N3 `e3t_zv300`, fw `01.00.0900`, Android 9 / API 28, kernel
`5.4.123-rt59-g9f5c230d0af7-ab29024 #4 SMP PREEMPT_RT Wed Mar 25 12:27:08 CST 2026 aarch64`,
adb root shell `uid=0 context=u:r:su:s0`, `CapEff=0000003fffffffff`.

**Evidence labels:** `[LIVE]` read-only observation on the connected unit today (2026-12-19);
`[REPLAY]` archived raw evidence from an earlier boot/session (not re-run now); `[STATIC]`
disassembly/heuristics of the pulled files; `[EXTERNAL]` upstream Linux v5.4 source or NVD;
`[HYPOTHESIS]` inference not yet proven. Artifact addresses are ELF virtual offsets (PIE
load base 0; subtract 0x1000 for file offsets in `.text` of the two ELF files, and `.rodata`
vaddr == file offset in `tee-supplicant`).

**Artifacts (hashes match live `/system` files `[LIVE]`):**

| Artifact | Size | MD5 | Build ID |
|---|---|---|---|
| `/tmp/zv900/tee-supplicant` = live `/system/bin/tee-supplicant` | 37,280 B | `1c75bf4d8833fe55beac02a74bd1413c` | `ea4d29abf176f70ad46ebf0a45512687` |
| `/tmp/zv900/libteec.so` = live `/system/lib64/libteec.so` | 12,840 B | `73270a36a7071521d64e1fc4c64e6e81` | `3e00b4ba46b466bd4279f47b26b0a48c` |
| `/vendor/ta/09db16c0-873b-4fed-b87ea5d2b86293a2.ta` (TA2) | 203,296 B | `6bd6e7f45c842f9763878f1a407262ae` | sha256 `1bc92808…b806e6c` |
| `/vendor/ta/e91c9402-64a0-470f-88e7bf5d3c606b6a.ta` (TA1) | 284,384 B | `bc6a00510d306416937a78c37177e681` | sha256 `b60ae340…03b408` |

Companion findings: [n3-tee-amt-ta.md](n3-tee-amt-ta.md),
[n3-tee-fw-verify-ta.md](n3-tee-fw-verify-ta.md),
[n3-property-gated-daemons.md](n3-property-gated-daemons.md),
[n3-operational-hazards.md](n3-operational-hazards.md) (H9, H1/H2),
[selinux-and-injection.md](selinux-and-injection.md).

---

## 0. Key facts and open questions (fact / inference split)

| # | Statement | Label |
|---|---|---|
| 0.1 | `/dev/tee0` (char 248:0) and `/dev/teepriv0` (char 248:16) both exist, mode `0600 root:root`, SELinux label **`u:object_r:device:s0`** (not `tee_device`). Both sysfs `implementation_id` files read `1`. | `[LIVE]` |
| 0.2 | `/sys/module/optee/version` and `/sys/module/tee/version` = `1.0`; DT node `/firmware/optee` is `compatible=linaro,optee-tz`, `method=smc`, `status=okay`; driver log `optee: revision 3.2 (f300a6ea)`, `optee: initialized driver` (vendor line: `get tee vcom config success`). Thus **OP-TEE OS 3.2** on Linux **5.4.123-rt59** with vendor patches. | `[LIVE]` + `[REPLAY]` (`evidence-R9/kmsg.log:418-421`) |
| 0.3 | `tee-supplicant` (stripped PIE) implements RPC services **0 LOAD_TA, 1 RPMB, 2 FS, 6 SHM_ALLOC/REGISTER, 7 SHM_FREE, 10 SOCKET**; commands **3/4/5/8/9** return NOT_SUPPORTED (`0xffff000a`). No I2C RPC handler is present. | `[STATIC]` |
| 0.4 | `libteec.so` opens `/dev/tee%zu` (indices 0–9), requires `impl_id==1`; live VERSION from the client device is `impl_id=1 impl_caps=1 gen_caps=1` (`TEE_GEN_CAP_GP` only; no `REG_MEM` bit). | `[STATIC]` + `[REPLAY]` (`oracle-logs/.../c61.log:2`) |
| 0.5 | `/system/bin/tee-supplicant` is labeled `dji_services_exec` (`vendor_file_contexts:121`; device `/vendor/etc/file_contexts:672`). No `/dev/tee*` `file_contexts` entry exists, so the nodes stay `device:s0`; the policy's `tee_device` type / `allow tee_28_0 tee_device_28_0` rule is unused for them. | `[LIVE]` + `[STATIC]` |
| 0.6 | Shipped policy **allows `su` and `dji_services` to open/ioctl `device:chr_file`** (`plat_pub_versioned.cil:7958`; `vendor_sepolicy.cil:1423`), and `su` may execute `dji_exec_type` (includes `dji_services_exec`) with `execute_no_trans` (`plat_pub_versioned.cil:7978`). Archived probes show `su` opened `/dev/tee0` (fd=3, VERSION rc=0). | `[LIVE]` + `[REPLAY]` (`c61.log:1-2`) |
| 0.7 | The recorded `/dev/teepriv0` failure (`supp2.log`, generic message) **cannot be attributed to a type-level SELinux denial of `su`** on the shipped policy. Alternative causes: `-EBUSY` from an already-attached supplicant context (kernel allows one), invocation from a non-`su`/non-root context, or failure at the VERSION ioctl stage; the log omits UID/domain/errno and the binary prints the same message for all three. | `[HYPOTHESIS]` after `[STATIC]`/`[LIVE]` |
| 0.8 | Boot launcher `product_config.sh:122-123` runs `tee-supplicant &` from `start_dji_system.sh` (`start_dji_system` domain). That domain has **no `chr_file` allow on `device`** and **no type_transition to `dji_services`**; executing `dji_services_exec` is allowed `execute_no_trans` via `exec_type` attribute. Static inference: the boot copy likely fails `open("/dev/teepriv0")` with EACCES (silent: background stderr discarded). Not live-proven. | `[STATIC]` → `[HYPOTHESIS]` |
| 0.9 | `/data/tee` exists, mode `0700 root:root`, label `system_data_file:s0`, **empty**; mtime `1970-01-01 01:00`. `tee_supp_fs_init` would create it (after opening teepriv0 and VERSION) if absent. Provenance (factory image vs earlier manual run vs boot run) unknown. | `[LIVE]` (`ls -ldZ`, device `ls` + `stat`) |
| 0.10 | `dji_services` has `system_data_file` dir `add_name/write` and file `read/write/append/open`, but the policy read shows **no `file create`, `unlink`, or `rename`** for `dji_services` on `system_data_file` (`vendor_sepolicy.cil:1513-1514`). `su` does have `create/unlink/rename` (`plat_pub_versioned.cil:7948-7950`). Secure-storage file create/delete under a `dji_services`-run supplicant may therefore be denied — test hypothesis. | `[STATIC]` → `[HYPOTHESIS]` |
| 0.11 | Kernel 5.4.123 + OP-TEE OS 3.2 are nominally in range of several public TEE CVEs (CVE-2025-21871 supplicant wait loop; CVE-2021-44733 TEE shm UAF; CVE-2022-50080 shm register overflow; OP-TEE OS ≤3.3.0 issues CVE-2019-1010292…98); vendor backport status is unknown without the kernel/optee_os images. | `[EXTERNAL]` + `[HYPOTHESIS]` for applicability |

---

## 1. Static RE — `/system/bin/tee-supplicant`

### 1.1 Entry, device selection, startup order

`main` is at `0x4880` (stripped PIE; `.text` starts `0x3970`; strings are in `.rodata`
`0x13f0–0x201d`). `[STATIC]`

1. **RPMB backend selection** (`0x48a8–0x4994`): opens `/proc/cmdline` (string `0x1e3f`) and
   searches for `boot_device_type=ufs` (`0x166b`); `rpmb_dev_init` (`0x5da0`) stores a backend
   vtable pointer in global `0xc420`: eMMC table at `0xb368`, UFS table at `0xb388`
   (relocations confirmed with `llvm-readelf`: `0xb368→0x5fb0`, `0xb370→0x60d0`,
   `0xb378→0x63c0`, `0xb380→0x6650`; `0xb388→0x6720`, `0xb390→0x6800`,
   `0xb398→0x6a70`, `0xb3a0→0x6b10`). It logs `rpmb_dev_type is UFS? : %d` (line 680,
   string `0x1b03`). **Live `/proc/cmdline` has no `boot_device_type=ufs`, so N3 selects the
   eMMC backend (`rpmb_dev_type=0`)**, matching both archived log lines. `[LIVE]` `[REPLAY]`
2. **Mutex setup** (`0x4998–0x49a8`): only one `pthread_mutex_init` here (ctx receive-state
   mutex, later at ctx offset); other mutexes (shm list `0xc3f0`, RPMB `0xc428`, socket list
   `0xc458`) are initialized lazily/elsewhere; mutex failures call `exit(1)`.
3. **Supplicant device open**:
   - If `argc == 2`: opens `argv[1]` with `O_RDWR` (`0x49c4`, `__open_2`), then
     `ioctl(TEE_IOC_VERSION=0x800ca400)` (`0x49dc`), requires `impl_id==1` (`0x49e4`),
     loads `gen_caps` (`0x49f0`).
   - If no argument: helper `0x5770` formats `/dev/teepriv%zu` (`0x17ed`) for indices `0..9`,
     `open(O_RDWR)` (`0x4a28`), `TEE_IOC_VERSION` (`0x4a40`), accepts the first with
     `impl_id==1`; closes and continues otherwise.
   - On failure: explicit path → log **`TEES:main:695: failed to open "%s"`** (`0x4ba8`,
     string `0x1cc2`) and `exit(1)`; scan path → log **`main:701: failed to find an OP-TEE
     supplicant device`** (`0x4af0`, string `0x1e13`) and `exit(1)`. **Both open(2) errors
     and VERSION-ioctl/impl-id errors reach the same line 695 message** (`0x49c0→0x4ba8`,
     `0x49e0/0x49ec→0x4ba0→0x4ba8`). No `strerror`/errno is printed. `[STATIC]`
   - Archived failures: `supp.log` (no arg) got line 701 after scanning; `supp2.log`
     (`/dev/teepriv0`) got line 695. Both show `rpmb_dev_type is UFS? : 0` first. `[REPLAY]`
4. **TA directory + FS init**: global at `0xc3e8` is set to literal `"ta"` (`0x1b6f`,
   written `0x4a60–0x4a68`); calls `tee_supp_fs_init` at `0x3c50`. If it returns non-zero, logs
   **`main:707: error tee_supp_fs_init`** (`0x1bec`) and `exit(1)`. `[STATIC]`
5. **Receive loop** (`0x4a7c` → `process_one_request` at `0x4bf0`): issues
   `TEE_IOC_SUPPL_RECV = 0x8010a406` (`0x4c74`) with a 5-parameter buffer
   (`buf_len=0xa8=168`, initialized `num_params=5` at `0x4c30–0x4c40`), parses the response
   and spawns detached worker threads (`pthread_create` at `0x4dc4`, start routine `0x5a10`;
   `pthread_detach` `0x4e54`). `[STATIC]`
6. **Response**: writes `ret` into buffer offset 0 and `num_params` at offset 4, sends
   `TEE_IOC_SUPPL_SEND = 0x8010a407` (`w25+1` at `0x5394`; ioctl at `0x53a8`); logs
   `TEE_IOC_SUPPL_SEND: %s` (`0x1f5c`) on failure. `[STATIC]`

### 1.2 RPC service dispatch map

The switch at `0x4e8c` tests `func <= 0xa` and indexes a 11-entry unsigned-16 jump table at
`0x1fac` (base `0x4eb4`, `target = base + offset*4`). Verified entries `[STATIC]`:

| `func` | Target | Service | Behavior |
|---|---|---|---|
| 0 | `0x4eb4` | **LOAD_TA** | Params: `VALUE_INPUT` (UUID) + `MEMREF_OUTPUT` (TA buffer). Calls loader `0x5a50`. |
| 1 | `0x4f44` | **RPMB** | Params: 2 memrefs (request, response); calls `rpmb_process_request_unlocked` wrapper at `0x5e10` (global mutex `0xc428`). |
| 2 | `0x4f98` | **FS** | Calls `tee_supp_fs_process` at `0x3e90` (12-op handler, §1.4). |
| 3 | `0x4f10` | unsupported | Logs `Cmd [0x%x] not supported` (`0x1680`), returns `0xffff000a`. |
| 4 | `0x4f10` | unsupported | same |
| 5 | `0x4f10` | unsupported | same |
| 6 | `0x5064` | **SHM_ALLOC / SHM_REGISTER** | 1 memref/value param; if `ctx->gen_caps & TEE_GEN_CAP_REG_MEM (bit 2)` (`0x5084/0x508c`) → `malloc(len)` + `ioctl(TEE_IOC_SHM_REGISTER=0xc018a409)` (`0x513c`); else `ioctl(TEE_IOC_SHM_ALLOC=0xc010a401)` (`0x50bc`), `mmap(fd, len)` (`0x50e4`), `close(fd)`. Registers entry in global shm list at `0xc3f0`. |
| 7 | `0x4fac` | **SHM_FREE** | 1 value param (shm id); removes entry from global list, `munmap`/`free`/`close` (`0x51c4`), error `0xffff0006` if missing. |
| 8 | `0x4f10` | unsupported | same |
| 9 | `0x5384` | unsupported | jumps straight to response with pre-set `0xffff000a`. |
| 10 | `0x5050` | **SOCKET** | Calls `tee_socket_process`-style handler at `0x7b30` (6-op sub-table at `0x2018`). |

No I2C RPC handler is present in the binary (no I2C strings or handlers; cmds 3/4/5/8/9 are
stubs). Kernel v5.4 handles `GET_TIME (3)`, `WAIT_QUEUE (4)`, `SUSPEND (5)` in kernel before
reaching the supplicant, consistent with these being stubs here. `[STATIC]` `[EXTERNAL]`

### 1.3 LOAD_TA (`func 0`)

`0x4eb4` validates exactly 2 params (`param0` value type 1–3, `param1` memref type 5–7),
looks up the output shm by `param1.c` (`0x5560`, global shm list mutex `0xc3f0`), checks
`offset+length <= shm->size`, then jumps to `0x5244`, which:

- builds an in-memory `TEEC_UUID`-style struct from `param0` value fields, byte-swapping
  `a/b` and the 16-bit fields (`rev` instructions at `0x526c–0x5280`);
- calls loader `0x5a50` with `ta_dir` global (`"ta"`), the UUID, output buffer, and size.
- Loader `0x5a50`:
  - rejects null uuid/size pointer (`wrong inparameter to TEECI_LoadSecureModule`, `0x1833`);
  - formats a filename with `0x18b0`:
    `%s/%s/%08x-%04x-%04x-%02x%02x%s%02x%02x%02x%02x%02x%02x.ta`, first `%s` = `"/vendor"`
    (`0x1d9a`), second `%s` = `"ta"`; third `%s` alternates between `"-"` (`0x16dc`) and
    empty string (`0x1e60`): loop at `0x5ac0–0x5b4c` tries **dashed UUID filename first**,
    then **undashed UUID filename**;
  - `fopen(path, "r")` (`0x5b3c`, mode string `0x1b72`), `fseek/ftell/fread` into the buffer,
    checks file size ≤ requested size (`0x5c24`);
  - no signature/hash/format check in the supplicant; it simply returns container bytes
    from `/vendor/ta/` (verification/loading is assumed to be in OP-TEE OS / vendor code).
  - on failure returns `0xffff0008` (`TEE_ERROR_ITEM_NOT_FOUND` per GP codes; logged
    `TA not found`, `failed to fread … TA-file`, etc.). `[STATIC]`

*Scope note:* TA1 and TA2 `OPEN_SESSION` succeeded in archived runs (`c61.log:5`,
`ta2_t4.log:5–6`, `ret=0`), but that does not prove whether those TAs are early/preloaded in
the TEE image or whether a live supplicant serviced `LOAD_TA` in that boot; recorded
`OPEN_SESSION` success alone does not resolve this. `[REPLAY]` `[HYPOTHESIS]`

### 1.4 FS RPC (`func 2`, handler `0x3e90`)

Root path global `0xb3c0` is built by `tee_supp_fs_init` (`0x3c50`) as **`/data/tee/`**
(format `"%s/tee/"` at `0x156c`, arg `"/data"` at `0x1574`); `0x3c50` walks each `/`-separated
component and `mkdir(..., 0700)`s it (tolerates `EEXIST` + `stat` dir check), returning `-1`
on failure → main exits (line 707). `[STATIC]`

FS sub-command jump table at `0x13f0` (base `0x3ef8`, 12 entries) `[STATIC]`:

| op | Target | Observed libc calls / behavior |
|---|---|---|
| 0 | `0x3ef8` | `open()` (`0x46b4`), 3 params (value flags? / path memref / fd out). **If path starts with `/`, uses it verbatim (`0x3f44–0x3f68`) instead of prefixing root.** |
| 1 | `0x4168` | Recursive `mkdir(dirname(path),0700)` + `open(path, O_CREAT-like flags, 0600)` → create file/TA-storage dirs. |
| 2 | `0x3f6c` | `close(fd)` (1 value param). |
| 3 | `0x3fa8` | `pread()` loop (value fd + memref output buffer, offset). |
| 4 | `0x4060` | `pwrite()` loop (value fd + memref input). |
| 5 | `0x42d0` | `ftruncate(fd, length)`. |
| 6 | `0x4314` | `unlink(path)` + `rmdir(dirname)` retry loop. |
| 7 | `0x43bc` | `rename(old_path,new_path)` (both prefixed root). |
| 8 | `0x44a8` | `opendir(path)` + directory handle table (`0x39c0`), returns handle in value_out. |
| 9 | `0x40ec` | removes dir handle from table (`0x3ab0`) + `closedir`. |
| 10 | `0x4588` | `readdir` + copies non-dot entry name into memref (size check at `0x45fc`). |
| 11 | `0x4120` | `lseek(fd, offset, whence)` returning result. |

Path concatenation helper `0x47a0` uses `"%s%s"` (`0x1ec9`) with root+name. **No rejection of
`..` components or absolute paths (except op 0 explicitly allowing leading `/`) was found in
the disassembly or string table.** The handler operates with the supplicant process's
credentials/domain. `[STATIC]`

### 1.5 RPMB RPC (`func 1`, parser `0x5e10`) and socket (`func 10`)

- **RPMB request parser** `0x5e10` locks mutex `0xc428`, verifies request length ≥ 6, reads
  `u16` type at `req[0]`: `[STATIC]`
  - `0` = **data frame**: calls backend `open/prepare` entry (`vtable+0`) with `u16` at
    `req[2]`, then `vtable+8(req+6, req_len>>9, rsp, rsp_len>>9)`; checks all frame
    types match and exactly one request/response frame where expected.
  - `1` = **GET_DEV_INFO**: requires `req_len==6`, `rsp_len==0x13` (19), calls `vtable+16`.
  - `2` = **GET_DEV_ID**: requires `req_len==6`, `rsp_len==4`, calls `vtable+24`.
  - other → `Unsupported RPMB command: %d` (`0x1f09`).
- **eMMC backend**: opens `/dev/mmcblk%urpmb` (`0x1426`, open error `Could not open %s`),
  reads CID from `/sys/class/mmc_host/mmc%u/mmc%u:0001/cid` (`0x1438`);
  `emmc_rpmb_data_req`/`read_cid`/`read_ext_csd`; `ioctl ret=%d errno=%d` (`0x190d`).
- **UFS backend**: `/dev/0:0:0:49476` (`0x1740`) or `/dev/ufs-bsg0` (`0x153c`), SCSI
  security-in/out (`0x1ae6/0x1a39`), BSG (`0x1f74`), query requests (`0x1ada`).
- **Important:** startup only assigns the backend vtable (`rpmb_dev_init`) and does **not**
  open `/dev/mmcblk0rpmb`; the device node is opened lazily when an RPMB RPC (`cmd 1`) is
  actually serviced. `[STATIC]`
- **SOCKET** handler `0x7b30`: sub-op table at `0x2018` (6 entries; targets `0x7b94`,
  `0x7cbc`, `0x7c0c`, `0x7d08`, `0x7c54`, `0x7d70`), checks 1–4 params of value/memref
  types, looks up instance/handle in a fd table under mutex `0xc458`, uses
  `getaddrinfo/socket/connect/getsockopt/setsockopt/poll/read/write`, `pthread_create`/
  `pthread_detach`, `tee_socket_close`, `sock_close_cb` (`0x1bba`), and logs
  `Unsupported message type: %d` (`0x1abc`). This is a full TCP/UDP socket service surface
  in the supplicant (only usable if the secure world/TA issues socket RPCs). `[STATIC]`

### 1.6 Concurrency / mutexes in the supplicant

- Receive loop spawns detached worker threads (`pthread_create` `0x4dc4` → `0x5a10`); a
  pending-receiver counter is maintained under a mutex at `ctx+0x18` (`0x5810` increment,
  `0x5910` decrement; logs `spawn_thread` on failure).
- Global mutexes: shm list at `0xc3f0` (lookup/free/register paths), RPMB lock at `0xc428`
  (wrapper calls `0x5670`/`0x56f0`), socket list at `0xc458`.
- Several mutex lock/unlock failure paths print diagnostics and call `exit(1)` (e.g.
  `0x5424–0x54bc`, `0x5860–0x5900`, `0x5960–0x5a0c`). A malformed/odd RPC can therefore
  terminate the whole supplicant if it drives one of these error paths; normal parameter
  errors return errors instead. `[STATIC]`

### 1.7 Normal boot launcher (live scripts)

- `[LIVE]` `/system/bin/start_dji_system.sh` (label `start_dji_system_exec`) runs
  `boot_config fs/module/service/misc/debug`; `boot_config service` calls
  `product_service_config`.
- `[LIVE]` `/system/bin/product_config.sh:120-123`:
  ```sh
  product_service_config() {
      # start optee client daemon
      tee-supplicant &
  ```
  It is unconditional (before the charger-bootmode branch).
- No `tee-supplicant` init service appears in live `/system/etc/init/*.rc` (27 `.rc` files
  listed and grep-matched, incl. `init.e3t.rc` contents) and `/vendor/etc/init` does not exist on N3
  (`/init.rc` is not readable from `su`, so an additional ramdisk-defined service cannot be
  ruled out). Archival `kmsg` shows `start_dji_system` as PID 320, exiting status 0 at
  ~15.2 s after `[BOOTUP]: start_dji_system end.` (`evidence-R9/kmsg.log:1035,1865-1866`).
  `[LIVE]` `[REPLAY]`

---

## 2. Static RE — `/system/lib64/libteec.so` and TEE UAPI

### 2.1 Client open / context initialization

`TEEC_InitializeContext` @ `0x2110`: `[STATIC]`
- loops `i=0..9`, formats **`/dev/tee%zu`** (`0xd13`), `open(O_RDWR)` (`0x21b8`), then
  `ioctl(TEE_IOC_VERSION=0x800ca400)` (`0x21d0`); requires `impl_id==1` (`0x21f4`);
  optional context name is compared with `"optee-tz"` (`0xd32`, `0x21ec`);
- stores fd at ctx+0, `reg_mem = (gen_caps >> 2) & 1` at ctx+4 (`0x2208–0x2214`).
- Live client `gen_caps=1` (`TEE_GEN_CAP_GP` only) → `reg_mem=0` on `/dev/tee0`. `[REPLAY]`
- On failure logs `TEE_IOC_VERSION failed` (`0xc82`) to `/blackbox/system/teec.log`
  (`0xcc0`, `_dprintf` @ `0x3040`).

### 2.2 ioctl values used by libteec / supplicant / probes

| Macro | Value | Arg size | Call site(s) | Notes |
|---|---|---|---|---|
| `TEE_IOC_VERSION` | `0x800ca400` | 12 B | libteec `0x21d0`; supp `0x49dc/0x4a40`; probes | struct `{u32 impl_id, impl_caps, gen_caps}` |
| `TEE_IOC_SHM_ALLOC` | `0xc010a401` | 16 B | libteec `0x2ccc/0x2eec`; supp `0x50bc`; probes | returns mappable fd; struct `{u64 size, u32 flags, s32 id}` |
| `TEE_IOC_OPEN_SESSION` | `0x8010a402` | `buf_data` | libteec `0x23f8`; probes | libteec uses fixed `buf_len=184` (56 + 4×32), `num_params=4` |
| `TEE_IOC_INVOKE` | `0x8010a403` | `buf_data` | libteec `0x2a98`; probes | fixed `buf_len=152` (24 + 4×32), `num_params=4` |
| `TEE_IOC_CANCEL` | `0x8008a404` | 8 B | libteec `0x2bb4` | `{u32 cancel_id, session}` |
| `TEE_IOC_CLOSE_SESSION` | `0x8004a405` | 4 B | libteec `0x2950`; probes | `{u32 session}` |
| `TEE_IOC_SUPPL_RECV` | `0x8010a406` | `buf_data` | supp `0x4c74` only | privileged device op |
| `TEE_IOC_SUPPL_SEND` | `0x8010a407` | `buf_data` | supp `0x53a8` only | privileged device op |
| `TEE_IOC_SHM_REGISTER_FD` | `0xc018a408` | 24 B | libteec `0x2dd0`; probes | vendor/backport; live: only fd@0 input, kernel fills size@8 & id@20, positive rc |
| `TEE_IOC_SHM_REGISTER` | `0xc018a409` | 24 B | libteec `0x2c98/0x2eb8`; supp `0x513c`; probes | user-pages path in upstream 5.4; live raw probe returned `-22` EINVAL (`c61.log:3`) |

These match `/usr/include/linux/tee.h` (`_IOR` vs `_IOWR` encoded directions are preserved:
OPEN_SESSION/INVOKE are `_IOR(...,buf_data)`, SHM alloc/register are `_IOWR`) and the
recorded probe values in [n3-tee-fw-verify-ta.md](n3-tee-fw-verify-ta.md) §0 and
`tee_probe.c` / `tee_probe2.c`. `[EXTERNAL]` `[STATIC]` `[REPLAY]`

### 2.3 Shared-memory paths and quirks

- `TEEC_RegisterSharedMemory` @ `0x2c20`: validates flags `1..3`; if `ctx->reg_mem` (byte
  ctx+4) → `ioctl(SHM_REGISTER 0xc018a409)` with `{addr=shm->buffer, length, flags=0, id}`
  (`0x2c80–0x2cb0`); else `SHM_ALLOC 0xc010a401` + `mmap` + `close` (`0x2cbc–0x2d1c`).
  Positive return value is stored as handle (`shm+40`), only bit 31 treated as error.
- `TEEC_RegisterSharedMemoryFileDescriptor` @ `0x2d70`: **`ioctl(0xc018a408)` with a 24-byte
  arg containing only `fd` (s32 sign-extended) at offset 0** (`0x2db4–0x2dd0`); other fields
  zero. On success (`>=0`): `w0` stored at `shm+40`, `size` from arg+8 stored at `shm+8`,
  `id` from arg+20 stored at `shm+20` (`0x2dd8–0x2df4`). **Live behavior matches:** recorded
  `REGISTER_FD rc=5 size=204800 id=3` with only fd@0 set; passing size/flags at 8/16 was
  rejected `EINVAL` (`tee_probe2.c` §0 findings). Positive return likely is the kernel's
  returned dma-buf fd; interpretation `[HYPOTHESIS]` for semantics, fact for value.
- `TEEC_AllocateSharedMemory` @ `0x2e30`: if `ctx->reg_mem` → `malloc` + `SHM_REGISTER`; else
  `SHM_ALLOC` (`0xc010a401`) + `mmap` + `close`. `TEEC_ReleaseSharedMemory` @ `0x2fa0`
  unregisters/closes/munmaps.
- `TEEC_OpenSession` paramTypes translation helper @ `0x24c0` maps TEEC param types to
  kernel attrs and handles registered shm (high nibble flag) — documented in
  [n3-tee-fw-verify-ta.md](n3-tee-fw-verify-ta.md) §2. `TEEC_InvokeCommand` protects the
  current-operation pointer with a global pthread mutex at `0x5850` (used with
  `TEEC_RequestCancellation`). `[STATIC]`

---

## 3. SELinux boundary and the `/dev/teepriv0` open failure

### 3.1 Labels and policy facts (live reads)

- `[LIVE]` `ls -laZ`:
  - `/dev/tee0` = `crw------- 1 root root u:object_r:device:s0 248, 0`
  - `/dev/teepriv0` = `crw------- 1 root root u:object_r:device:s0 248, 16`
  - `/dev/mmcblk0rpmb` = `crw------- 1 root root u:object_r:device:s0 243, 0`
  - `/dev/ion` = `crw-rw-rw- 1 root root u:object_r:device:s0 10, 127`
  - `/dev/tzlog` = `crw------- 1 root root u:object_r:device:s0 242, 0`
  - `/system/bin/tee-supplicant` = `-rwxr-xr-x 1 root shell u:object_r:dji_services_exec:s0`
  - `/system/bin/start_dji_system.sh` = `u:object_r:start_dji_system_exec:s0`
  - `/data`, `/data/tee`, `/data/local/tmp`, `/blackbox` = `u:object_r:system_data_file:s0`
- `[LIVE]` `/sys/class/tee/tee0` and `/sys/class/tee/teepriv0`: `dev` 248:0 and 248:16,
  `implementation_id` = `1`. `/proc/self/attr/current` = `u:r:su:s0`.
- `[STATIC]` `/tmp/zv900/vendor_file_contexts:121` and device
  `/vendor/etc/file_contexts:672`: only `/system/bin/tee-supplicant →
  u:object_r:dji_services_exec:s0`. Neither vendor nor platform `file_contexts` has
  `/dev/tee*` entries (grep found none in `/tmp/zv900/plat_file_contexts`,
  `vendor_file_contexts`; live `/vendor/etc/file_contexts` only matched the binary). So the
  platform `tee_device` type is not applied to these nodes; they inherit `device` from
  devtmpfs default.
- `[LIVE]` policy (`/vendor/etc/selinux/vendor_sepolicy.cil` and
  `plat_pub_versioned.cil`, world-readable):
  - `su`: `allow su_28_0 device_28_0 (chr_file (ioctl read write getattr lock append map
    open))` (`plat_pub_versioned.cil:7958`); can execute `dji_exec_type` (includes
    `dji_services_exec`) with `execute_no_trans` (`:7978`); has full
    `system_data_file` file `create/unlink/rename` and dir `create/rmdir`
    (`:7948–7950`); `CAP_SYS_ADMIN` in `CapEff`.
  - `dji_services`: `allow dji_services device_28_0 (chr_file (ioctl read write getattr lock
    append map open))` (`vendor_sepolicy.cil:1423`); self `tcp_socket/udp_socket` allowed
    (`:1391–1393`); `allow dji_services dji_services_exec (file (read getattr map execute
    entrypoint open))` (`:1709`); `system_data_file` dir `{read write add_name remove_name
    ...}` and file `{read write append open}` but **no `create`, `unlink`, `rename`**
    (`:1513–1514`).
  - `start_dji_system`: `device_28_0` has only `file`/`dir` allows (`:2406–2407`); **no
    `chr_file` allow on `device`/`tee_device`** (only `kmem_device` chr_file `:2369`);
    `allow start_dji_system base_typeattr_350_28_0 (file (... execute execute_no_trans
    open))` (`:2408`) where `base_typeattr_350_28_0 = (and (exec_type) (not vendor_shell/
    toolbox))` (`:2542–2543`) — this covers `dji_services_exec`, but there is **no
    `typetransition start_dji_system dji_services_exec → dji_services`** (only
    `typetransition init_28_0 dji_services_exec process dji_services` at `:1712`).
  - `tee` domain has `allow tee_28_0 tee_device_28_0 (chr_file ...)` (`vendor_sepolicy.cil:1062`)
    but no service was found that runs in `tee`; binary is labeled `dji_services_exec`.
  - `su` is allowed on `system_data_file` and `device:chr_file`; archived `ps` denials are
    against `/proc/<pid>` of `dji_services` and `start_dji_system` directories
    (`evidence-R9/kmsg.log:2646-2654,4639-4640`), not against device nodes.

### 3.2 Why did `tee-supplicant /dev/teepriv0` fail earlier?

**Recorded facts:** `[REPLAY]` `.../oracle-logs/device-full-20261219/supp.log` and
`supp2.log` contain only:
`ERR +605561ms [3029] TEES:main:680: rpmb_dev_type is UFS? : 0` and
`ERR +605563ms [3029] TEES:main:695: failed to open "/dev/teepriv0"` (and the no-arg scan
ends with `main:701: failed to find an OP-TEE supplicant device`). The logs contain no
UID, SELinux domain, `errno`, or `strerror`.

**Static fact:** in the binary, `main:695` is emitted when (a) `open(argv[1], O_RDWR)`
returns `<0`, **or** (b) `ioctl(TEE_IOC_VERSION)` fails, **or** (c) returned `impl_id != 1`
(`0x49c4→0x49c8→0x4ba8`; `0x49e0/0x49ec→0x4ba0→0x4ba8`). No errno is printed. `[STATIC]`

**Policy fact:** a type-level SELinux denial of `su` on `/dev/teepriv0` is **not supported**
by the shipped policy: `su` has `chr_file {open, ioctl, read, write}` on `device`, the node
is labeled `device`, and archived root-shell probes opened `/dev/tee0` (same label, same
mode) with `fd=3` and `VERSION rc=0` (`c61.log:1-2`); `su` also has full capabilities and
can execute `dji_services_exec` with `no_trans`. `[LIVE]` `[REPLAY]`

**Hypotheses (cannot be distinguished from the saved logs):**
1. **Already busy (`-EBUSY`)**: upstream v5.4 `optee_open()` allows only one supplicant
   context on `/dev/teepriv0` (`optee->supp.ctx` non-null → `-EBUSY`). If any supplicant
   instance was already attached in that boot (boot launcher, earlier attempt, or a
   still-attached process), a second start fails exactly with the generic line-695 message.
   `[EXTERNAL]` `[HYPOTHESIS]`
2. **Process context at invocation was not `su`/uid 0**: `shell` has only `dir getattr` on
   `device` (`plat_pub_versioned.cil:7835`) and DAC `0600 root:root` also blocks a non-root
   UID. If `supp2` was run from an unrooted shell or via a wrapper in another domain, the
   message is expected.
3. **VERSION-stage failure**: open succeeded, but `TEE_IOC_VERSION` (or the `impl_id==1`
   check) failed; this reaches the identical log line and would also explain why the no-arg
   scan failed at all indices.
4. Kernel/vendor-specific priv-device gating (not present in mainline v5.4; no evidence for
   it in the readable files) — unverified.

**To discriminate in a future authorized run:** run in a clean boot with captured stderr +
a tiny read-only helper that calls `open("/dev/teepriv0", O_RDWR)` once and prints `errno`
(without invoking `SUPPL_RECV`/`SUPPL_SEND`), after confirming no pending RPCs (§5). Do not
open/close the priv device casually otherwise: closing it invokes `optee_supp_release`,
which aborts any queued requests with `TEEC_ERROR_COMMUNICATION` (state change).

### 3.3 Boot-launch domain inference (why RPCs may not be served at boot)

- `start_dji_system.sh` is launched by init with entrypoint label `start_dji_system_exec`;
  policy has `typetransition init_28_0 start_dji_system_exec process start_dji_system`
  (`vendor_sepolicy.cil:2349`). `product_config.sh` is sourced into that shell and runs
  `tee-supplicant &`.
- `start_dji_system` may execute `dji_services_exec` with `execute_no_trans` (the
  `exec_type` attribute rule at `:2408`) but has **no transition** to `dji_services`, so the
  child stays in `start_dji_system` and inherits that domain. `start_dji_system` has no
  `device:chr_file` allow. Therefore the boot copy's `open("/dev/teepriv0", O_RDWR)` should
  be denied (`EACCES`) and the process exits immediately, leaving no supplicant attached;
  the error goes to the background job's stderr and is not captured in `system.log`/kmsg.
  `[STATIC]` + `[HYPOTHESIS]` — consistent with RPC-dependent TA invokes hanging in
  `optee_handle_rpc` (H9), but not directly observed at runtime because `dmesg` and the
  domain's `/proc` entries are inaccessible from `su`.
- If an init ramdisk `/init.rc` defines a `tee-supplicant` service (unreadable from `su`),
  init's `dji_services_exec → dji_services` transition (`:1712`) would let it run in
  `dji_services` and open `/dev/teepriv0`; this cannot be ruled out from readable sources.
  `[HYPOTHESIS]`

---

## 4. Kernel TEE boundary and attack-surface inventory

### 4.1 Read-only live inventory (all read-only `ls`/`cat`/`stat` via adb root)

- `/dev/tee0` char 248:0, `/dev/teepriv0` char 248:16, `0600 root:root`, label `device:s0`;
  `/sys/class/tee/{tee0,teepriv0}/{dev,uevent,implementation_id}` present (impl id `1`).
- `/sys/module/optee/version` = `1.0`, `/sys/module/tee/version` = `1.0`; no module
  parameters directories; platform device `/sys/devices/platform/firmware:optee` bound with
  OF node `/firmware/optee` (`compatible=linaro,optee-tz`, `method=smc`, `status=okay`).
- Kernel: `5.4.123-rt59-g9f5c230d0af7-ab29024 #4 SMP PREEMPT_RT … aarch64` (uname); OP-TEE
  OS revision `3.2 (f300a6ea)` (`evidence-R9/kmsg.log:419`), vendor `get tee vcom config
  success` (`:420`); `dji,optee_ramconsole` not defined (`:120`, vendor kpanic helper).
- `/proc/cmdline`: `security=selinux androidboot.selinux=enforcing … androidboot.verity=1
  androidboot.secure_debug=0 …`, no `boot_device_type=ufs`.
- Vendor TZ debug surface (non-mainline): `/sys/class/tzdbg/optee/level` (contents `1`,
  rw-r--r-- root), `/sys/class/tzdbg/tzlog/dev` = `242:0`, `/dev/tzlog` char 242:0
  `0600 root:root device:s0`. Read-only inventory only; do not write `level` or open/read
  `/dev/tzlog` without authorization.
- eMMC RPMB: `/dev/mmcblk0rpmb` char 243:0 `0600 root:root device:s0`; block
  `/dev/block/mmcblk0` 179:0; sysfs CID file readable
  (`/sys/class/mmc_host/mmc0/mmc0:0001/cid` = `15010038…ef…`); `boot_device_type` absent →
  eMMC backend selected by supplicant.
- Storage/TA paths: `/vendor/ta/` has the two sealed containers (hashes in header);
  `/data/tee` exists empty `0700 root:root system_data_file:s0`.
- **Scoped negative (inaccessible from `su`):** `/proc/version` permission denied;
  `/proc/config.gz` absent; `dmesg` (`klogctl`) permission denied; `/proc/stat` and
  `/proc/loadavg` permission denied; `/sys/fs/selinux` listing/permission denied;
  `/sys/kernel/debug` listing denied; `/proc/1/root/dev` denied; `ls /dev` readdir denied
  (`avc denied read … device:dir`, archived `kmsg.log:3281`); `ps` cannot read
  `dji_services`/`start_dji_system` `/proc/<pid>` dirs (archived AVC lines above).
  Therefore `ps`/`uptime` are not complete oracles for hidden-domain processes or pending
  RPC waiters; `uptime` at read time showed 2 h 41 m.

### 4.2 Kernel driver paths, session limits, and global mutex behavior (`EXTERNAL` Linux v5.4)

Fetched from `torvalds/linux` tag `v5.4`: `drivers/tee/tee_core.c`,
`drivers/tee/tee_shm.c`, `drivers/tee/optee/{core,call,rpc,supp,shm_pool}.c`,
`optee_msg.h`; compare with device behavior `[LIVE]`/`[STATIC]`.

- **Device model / open gating:** `TEE_NUM_DEVICES=32` (16 client `teeN`, 16 privileged
  `teeprivN`). `tee_open()` allocates a `tee_context` per open and sets `supp_nowait=false`
  for user-space opens. For `teepriv0`, `optee_open()` enforces a **single supplicant
  context**: if `optee->supp.ctx` is already set, returns **`-EBUSY`**; on release it calls
  `optee_supp_release()` which completes all retrieved and queued RPCs with
  `TEEC_ERROR_COMMUNICATION` and clears `supp->ctx`.
- **Client vs priv ioctl surface:** `tee_ioctl()` dispatches VERSION, SHM_ALLOC,
  SHM_REGISTER, OPEN_SESSION, INVOKE, CANCEL, CLOSE_SESSION, SUPPL_RECV, SUPPL_SEND
  (+ vendor FD registration). `SUPPL_RECV/SEND` are only valid when the device's
  `tee_driver_ops` has `supp_recv/supp_send` (the privileged `teepriv0`); invoking them on
  `tee0` returns `-EINVAL`. `TEE_IOC_VERSION` on `teepriv0` adds `TEE_GEN_CAP_PRIVILEGED`
  (bit 1); live `tee0` `gen_caps=1` only.
- **Session tracking/limits:** driver keeps a per-context `sess_list` protected by
  `ctxdata->mutex`; v5.4 has no normal-world numeric session cap in this layer. Secure
  world enforces its own TA instance/session/thread capacity; if secure world returns
  `OPTEE_SMC_RETURN_ETHREAD_LIMIT`, the call waits on `optee->call_queue` completion
  (`optee_cq_wait_for_completion`, `wait_for_completion` → uninterruptible wait) while
  `optee->call_queue.mutex` protects the waiter list. Exact OP-TEE OS 3.2 limits are not
  exposed to normal world.
- **RPC call path:** client `TEE_IOC_INVOKE` → `optee_invoke_func` → get_msg_arg
  (kernel shm for `optee_msg_arg`) → `optee_do_call_with_arg` → SMC loop. When secure world
  returns an RPC (`OPTEE_SMC_RETURN_IS_RPC`):
  - kernel handles `GET_TIME (3)`, `WAIT_QUEUE (4)`, `SUSPEND (5)`,
    `SHM_ALLOC (6)` (kernel type) and `SHM_FREE (7)` (kernel type) internally in `rpc.c`;
  - all other RPC commands (LOAD_TA `0`, RPMB `1`, FS `2`, SOCKET `10`, and application
    `SHM_ALLOC/SHM_FREE` types) go through `handle_rpc_supp_cmd` →
    `optee_supp_thrd_req()` → enqueue `optee_supp_req` under `optee->supp.mutex`, wake
    `supp->reqs_c` completion, and wait on `req->c`.
  - If no supplicant `ctx` exists and the client is user-space (`supp_nowait=false`),
    `optee_supp_thrd_req` waits **without timeout** (interruptible completion in v5.4
    source; the wait-loop bug fixed by CVE-2025-21871 can make it effectively stuck/kill-
    resistant when a supplicant is absent/hung). Kernel clients set `supp_nowait=true` and
    fail fast with `TEEC_ERROR_COMMUNICATION`.
- **Supp queue protocol:** `optee_supp_recv` pops queued requests, allocates an idr id,
  enforces sync vs async via `supp->req_id`; without `TEE_IOCTL_PARAM_ATTR_META` support only
  one synchronous request may be pending between recv and send (`supp_pop_req` returns
  `-EINVAL` on mismatch/`-ENOENT` on bad id). `optee_supp_send` copies output value/memref
  sizes back and completes `req->c`; errors return `-EINVAL` and the kernel comment says the
  supplicant should restart. The vendor supplicant logs `Unexpected meta parameter`
  (`0x1d03`) if a meta attr appears, consistent with synchronous mode.
- **Shared memory registration (user pages vs fd):**
  - Upstream v5.4 `TEE_IOC_SHM_REGISTER`: copies `tee_ioctl_shm_register_data`
    `{addr,length,flags,id}`, requires `flags==0`, calls `tee_shm_register()` — pins user
    pages with `get_user_pages_fast(...FOLL_WRITE)`, verifies normal memory VMA type
    (`optee_shm_register` → `check_mem_type`), sends `OPTEE_MSG_CMD_REGISTER_SHM` via SMC
    (`optee_do_call_with_arg`), allocates idr id, creates dma-buf and returns its fd via
    `tee_shm_get_fd`. `tee_shm_get_from_id` only resolves shms belonging to the *calling*
    `ctx` (IDOR guard).
  - Device vendor backport: `TEE_IOC_SHM_REGISTER_FD 0xc018a408` exists and was live-solved:
    24-byte struct with only `fd@0`, kernel fills `size@8` (page-rounded from dma-buf, e.g.
    203,296→204,800) and `id@20`; passing size/flags at offsets 8/16 → `EINVAL`; return is
    positive (recorded `rc=5`, `id=3`) and libteec stores it as a handle; upstream v5.4
    `tee_core.c` has no such ioctl case (vendor patch, exact refcount/locking unknown).
    Raw `TEE_IOC_SHM_REGISTER 0xc018a409` returned `-22` in the archived run (`c61.log:3`);
    libteec only takes this branch when `gen_caps` bit 2 is set, which live `tee0` does not
    advertise (`gen_caps=1`). The vendor ION `/dev/ion` path (alloc `0xc0204900` → handle,
    SHARE `0xc0084904` → fd, mmap, register fd) is documented in
    [n3-tee-fw-verify-ta.md](n3-tee-fw-verify-ta.md) §0. `[LIVE]` `[REPLAY]` `[STATIC]`
- **Supplicant-side global state:** see §1.6 — mutexes around shm list (`0xc3f0`), RPMB
  (`0xc428`), socket list (`0xc458`), ctx receiver count; mutex error paths `exit(1)`,
  which closes `teepriv0` and triggers kernel `optee_supp_release` for all waiters.
- **Supplicant service startup side effects:** `main` only opens `/dev/teepriv0` + VERSION
  + `tee_supp_fs_init` (mkdir-walk `/data/tee/`); it does not open `/dev/mmcblk0rpmb` or
  touch RPMB until an RPMB RPC arrives. `/data/tee` already exists, so a start on the
  current unit should be read-only for storage at startup (still a state change:
  process/context + possible `stat`/`mkdir` no-op). `[STATIC]` `[LIVE]`

### 4.3 Driver/OS versions and CVE considerations

**Static version facts:** Linux `5.4.123-rt59` (stable 5.4.123 from 2021, RT-patched; built
2026-03-25 with vendor modifications such as `SHM_REGISTER_FD`, `get tee vcom config`,
`tzdbg`/`tzlog`, and ION ABI changes); OP-TEE driver `MODULE_VERSION "1.0"`; OP-TEE OS
revision `3.2 (f300a6ea)` from archived boot log. Exact stable/Android backport level is
**unknown** without the kernel/optee_os images; NVD applicability below is nominal to the
base versions. `[LIVE]` `[REPLAY]` `[EXTERNAL]`

NVD query (2026-12-19, `services.nvd.nist.gov` keyword `optee` / `tee subsystem` / `tee_shm`):

| CVE | Area | Public description / nominal affected versions | N3 relevance |
|---|---|---|---|
| **CVE-2025-21871** | Linux `tee: optee` supplicant wait loop | Supplicant hung/crashed/killed mid-RPC → client waits in unkillable/hung state; fixed to allow killable wait. Affected `4.12–5.4.291` (and later series). | **Directly matches H9 D-state behavior** on base 5.4.123; check whether vendor backported (built 2026-03, status unknown). `[EXTERNAL]` `[HYPOTHESIS]` |
| **CVE-2021-44733** | Linux `tee_shm_get_from_id` | UAF race during shm free; NVD lists 4.20–5.4.170, 5.10.89, 5.15.12 (through 5.15.11). | Base 5.4.123 nominally in range; relevant to SHM register/free ioctls; vendor backport unknown. `[EXTERNAL]` |
| **CVE-2022-50080** | Linux `register_shm_helper()` | Integer overflow with special lengths → NULL deref in `get_user_pages_fast`; 4.20–5.4.211 etc. | Base 5.4.123 nominally in range for `TEE_IOC_SHM_REGISTER` user-buffer path; do not pass hostile lengths. `[EXTERNAL]` |
| **CVE-2021-47087** | Linux `tee: optee` page free | Incorrect `__free_pages` in optee probe error path; 5.4.140–5.4.168, 5.10.58+, 5.13.10+. | Post-dates 5.4.123 base; likely not applicable unless backported. `[EXTERNAL]` |
| **CVE-2024-35785** | Linux `tee: optee` device registration error path | Kernel panic on TEE-bus register failure; 5.10.204+/6.x ranges. | Not in 5.4.123 base; vendor enumeration patches alter this area. `[EXTERNAL]` |
| **CVE-2026-99024** | Linux `optee_probe` ordering | `tee_device_register()` called before `struct optee` fully initialized → race with open; fetched v5.4 `optee_probe` shows registration before `call_queue.mutex`/`optee_supp_init` too. | Candidate on old base; vendor `vcom` patch may change ordering; applicability unverified. `[EXTERNAL]` `[STATIC]` |
| **CVE-2019-1010292…98** | OP-TEE OS ≤ 3.3.0 (`optee_os`) | Boundary-check/rounding leak/buffer-overflow bugs in TEE OS, fixed in 3.4.0 (per NVD). | Device reports OP-TEE OS 3.2; whether DJI backported fixes is unknown. `[EXTERNAL]` `[HYPOTHESIS]` |
| **CVE-2022-47549** | OP-TEE OS < 3.20 | EM fault injection bypassing TA signature verification (physical access). | Version in range, but requires physical EM fault capability; out of remote/su scope. `[EXTERNAL]` |
| **CVE-2023-41325** | OP-TEE OS 3.20–3.21 | Double free in `shdr_verify_signature`. | Not applicable by version (3.2). `[EXTERNAL]` |
| **CVE-2025-46733** | OP-TEE OS 4.5.0 | Specially crafted REE supplicant can panic a TA via unsanitized Secure Storage API return codes. | Not version-matched (4.5.0), but conceptually relevant to trusting arbitrary supplicant responses; H9 caution. `[EXTERNAL]` |

Other NVD hits were not applicable by component/SoC: NXP i.MX CSU TrustZone bypasses
(CVE-2021-36133, CVE-2021-44149), MediaTek Android 11/13 OP-TEE issues (CVE-2023-20808,
CVE-2024-20020), non-TEE subsystems, and newer FF-A driver issues.

### 4.4 Safety hazards for testing the kernel surface (read-only rules)

- **Do not invoke any TA command or RPC-dependent path while no supplicant is attached**:
  user-space `optee_supp_thrd_req` waits with no timeout; the process can become stuck in
  D state and the device may need a reboot (H9; CVE-2025-21871 baseline behavior).
- **Do not open `/dev/teepriv0` casually**: only one opener; opening/closing it (even with
  no `SUPPL_RECV`) changes kernel supp state and on close aborts queued requests in the
  current boot. Reserve it for an intentional, authorized, clean-boot supplicant start.
- **Do not call `TEE_IOC_SUPPL_RECV/SEND` on an arbitrary `teepriv0` handle from a mock
  tool until the H9 plan is authorized**; a malformed or premature `SUPPL_SEND` returns
  `-EINVAL` and can wedge clients (kernel comment: "let supplicant restart").
- **Do not test hostile shared-memory lengths/fds** (`CVE-2022-50080` / vendor
  `SHM_REGISTER_FD` patch has no public upstream audit in v5.4; unknown refcount behavior).
- **Do not touch RPMB or FS write surfaces**: once supplicant is up, TA RPMB RPCs reach
  `/dev/mmcblk0rpmb` (H1/H2 irreversible anti-rollback/clear counter risks) and FS RPCs
  write under `/data/tee` (see H1/H2/H3/H8/H10 in the hazard register).
- **Do not write `/sys/class/tzdbg/optee/level`** (vendor TZ debug control) or assume
  `/dev/tzlog` is a passive log; leave vendor debug nodes untouched in this track.
- **Safe read-only tests that can be done without touching TEE state:** `ls`/`stat`/`cat`
  of `/sys/class/tee/*`, `/sys/module/{tee,optee}/version`,
  `/sys/firmware/devicetree/base/firmware/optee/*`, `/proc/cmdline`, sysfs CID; reading
  `/vendor/etc/selinux` CIL; checking `/data/tee`, `/vendor/ta` hashes; read-only `ps`.
  Opening `/dev/tee0` and doing only `TEE_IOC_VERSION` (no session, no SHM) is ephemeral,
  but even that is a TEE driver ioctl — only run it when authorized for TEE probing.
- **Do not assume `ps` shows all processes**: archived AVC denials (`kmsg.log:2646-2654,
  4639-4640`) and live `ps` show `dji_services` and `start_dji_system` `/proc` entries are
  hidden from `su`; `dmesg`, `/proc/stat`, `/proc/loadavg` are inaccessible. Use the
  clean-boot invariant, not process-table heuristics, to establish "no pending RPCs".

---

## 5. Hazard H9 — analysis and SAFE future start plan (plan only, not executed)

### 5.1 Observed incident and mechanism map

**Recorded (`[REPLAY]` log 2026-12-19 / `[LIVE]` session history in
[n3-operational-hazards.md](n3-operational-hazards.md) H9):** after malformed TA experiments
that made TAs issue RPCs, two processes were left blocked (`optee_handle_rpc` / D state)
when no supplicant was serving requests; starting `tee-supplicant` from the RCE
`dji_services` domain while those bogus RPCs were pending coincided with a device reboot.
Well-formed TA invokes (e.g., TA2 cmd 2 oracle) completed without RPCs. `[REPLAY]`

**Static/kernel path (why pending RPCs + late supplicant start is hazardous):**
- Each blocked client has a queued `optee_supp_req` (with original params + shm refs) in
  `optee->supp.reqs` and a waiter in `optee_supp_thrd_req`; in v5.4.123 base this wait can be
  effectively unkillable/hung (CVE-2025-21871), and secure-world threads may be exhausted
  (later callers wait on `call_queue` in uninterruptible state).
- A newly attached supplicant immediately calls `TEE_IOC_SUPPL_RECV`; kernel pops the
  **oldest queued/stale request** and hands it over. The supplicant then executes whatever
  the stale RPC asks: FS path operations under `/data/tee` (op 0 even accepts absolute
  paths), RPMB frames to `/dev/mmcblk0rpmb` (backend open + ioctl on first data frame),
  SHM alloc/free, or socket operations. Its response is sent back into the waiting client
  and OP-TEE OS resumes TA code.
- If the stale request came from a malformed probe/dead process, the TA/secure world can
  resume with an error/odd state; CVE-2025-46733 (newer OS) documents how unsanitized
  supplicant return codes can panic a TA through Secure Storage API; older 3.2 behavior is
  unknown. The observed reboot mechanism is **not proven** (could be TA/secure-world fault,
  watchdog/hung-task reset, or unrelated), but the ordering "pending RPCs → attach
  supplicant → immediately service stale requests" is an avoidable hazard.
- Starting the supplicant also performs state changes: `tee_supp_fs_init` may create
  `/data/tee` (already exists now), and `optee_open` sets `supp.ctx`, changing blocking
  behavior for all new RPCs.
- `[STATIC]` `[EXTERNAL]` `[HYPOTHESIS]`

### 5.2 Safety gates (must hold before any start)

1. **Operator authorization** per AGENTS.md §1 and [n3-operational-hazards.md](n3-operational-hazards.md):
   starting supplicant is a state change that enables RPC servicing (and thus possible
   RPMB/FS actions from any queued or future TA request). Require explicit approval and
   hazard-register update; serialize hardware access (no concurrent agent).
2. **Recovery readiness:** confirm USB recovery `tools/root/n3_reentry.sh` path is available
   and physical power-cycle recovery exists; keep host log capture ready. Do not run while
   other tracks are probing the device.
3. **Clean-boot invariant:** reboot the unit (physical power cycle/RCE recovery if needed)
   and wait for boot completion (`start_dji_system` end ~15 s in archived kmsg; verify
   `uptime` and props read-only). **Execute zero TEE client ioctls/probes in this boot before
   starting the supplicant.** This is the only reliable guarantee that `optee->supp.reqs`
   is empty, because `/proc/stat`, `/proc/loadavg`, `dmesg`, and hidden-domain
   `/proc/<pid>` are inaccessible from `su`. If any TA invoke (even a well-formed one or a
   failed probe) happened since boot, stop and reboot again — do not start.
4. **Do not attempt to start while any evidence of stuck work exists:** visible
   `tee_probe*`/`tee-supplicant` processes in `su` domain via `ps` must be absent (remember
   `ps` hides `dji_services`/`start_dji_system`); `uptime` load is not a reliable oracle
   (hidden services). If in doubt, fresh reboot.
5. **Baseline capture (read-only):** record `id`, `cat /proc/self/attr/current`,
   `ls -lZ /dev/tee0 /dev/teepriv0 /dev/mmcblk0rpmb /dev/ion`, `ls -ldZ /data /data/tee`,
   `ls -la /data/tee` (currently empty), `/sys/class/tee/{tee0,teepriv0}/implementation_id`
   (both 1), `/sys/module/optee/version` (1.0), `/proc/cmdline` (no UFS), and
   `sha256sum /vendor/ta/*.ta` (baseline values in header). Keep these for after-diff.
6. **Do not open `/dev/teepriv0` for any other test beforehand** (including a diagnostic
   helper); if a preflight probe must check policy/exec, do not call `tee_open` on
   `teepriv0`. If a future authorized diagnostic opens it, it must be the sole attempt in a
   clean boot and must close cleanly (which releases/clears any queued requests).
7. **No RPMB/FS state-changing TA commands** during the session; keep H1/H2 gates in force.
   If a TA command from an earlier session could still be pending, assumption 3 is violated
   → reboot instead.

### 5.3 Clean-start procedure (future authorized execution — not run in this track)

**Primary path (requested): start from `dji_services` via the `19/31` RCE `system()`.**

- The RCE command handler runs as `uid=0`, `u:r:dji_services:s0`; policy allows
  `dji_services` to execute `/system/bin/tee-supplicant` (`dji_services_exec`,
  `vendor_sepolicy.cil:1709`), and to open `device:chr_file` (including `/dev/teepriv0`,
  `:1423`). Starting there avoids the `start_dji_system` domain denial and uses the same
  domain as the incident's successful-open attempt.
- In the clean boot (no prior TEE invokes), issue a single RCE `system()` command to start
  the daemon in the background with default device scan (or explicit `/dev/teepriv0`):
  `/system/bin/tee-supplicant /dev/teepriv0 >/dev/null 2>&1 &`
  (Redirect to a file only in a path writable by `dji_services`; note `dji_services` policy
  has no `system_data_file` file `create`, so `/data/tee/supp.log` creation may be denied.
  If an existing writable log path such as an existing file under `/blackbox/system` is
  chosen, treat that write itself as a state change and back it up first; simplest is
  `/dev/null` plus post-start verification in the same domain.)
- **Fallback / alternative for FS-heavy work:** running `/system/bin/tee-supplicant
  /dev/teepriv0` from the `su` shell (with stderr redirected to `/data/local/tmp/...`) is
  policy-allowed end-to-end (`su` can execute `dji_exec_type` `execute_no_trans`,
  open `device:chr_file`, and has full `system_data_file` `create/unlink/rename`), and
  keeps the process visible in `su` `ps`. Its only prior attempt failed ambiguously
  (supp2.log / §3.2), so if used, treat the failure as a diagnostic branch (capture errno
  in a controlled way) rather than a blind retry; do not start a second supplicant while a
  first may hold `teepriv0` (would log generic "failed to open" from `-EBUSY`).
- **Do not** attempt to start from `start_dji_system`/`product_config.sh` manually: that
  domain lacks `device:chr_file` permission (static inference §3.3).

### 5.4 What to check first/after (read-only, no TEE state)

**Before (all read-only; clean boot invariant already satisfied):**
- `id; cat /proc/self/attr/current` → uid 0 / `u:r:su:s0`.
- `uptime` (fresh boot, no prior TEE work); `ps -A -o pid,ppid,user,stat,comm,args | grep -E
  'tee_probe|tee-supplicant'` (expect empty/only current shell; remember hidden domains).
- `ls -laZ /dev/tee0 /dev/teepriv0 /dev/mmcblk0rpmb`; `cat
  /sys/class/tee/tee0/implementation_id /sys/class/tee/teepriv0/implementation_id` → 1;
  `cat /sys/module/optee/version` → 1.0; `grep -o boot_device_type=ufs /proc/cmdline`
  (absent → eMMC); `ls -ldZ /data /data/tee; ls -la /data/tee` (empty); `sha256sum
  /vendor/ta/*.ta` (matches header).
- Do **not** call `dmesg`, `/proc/stat`, `/proc/loadavg` as gates — they are denied from `su`
  (scoped negative §4.1).

**Immediately after starting (still no TA command):**
- From a second RCE command in the same `dji_services` domain, check the process is alive
  and not in D state: e.g. `pidof tee-supplicant` and `ps -A -o pid,ppid,stat,comm,args |
  grep -E 'tee-supplicant|PID'` (or, if started from `su`, visible via `su` `ps`). A live
  process should be sleeping in `TEE_IOC_SUPPL_RECV` (S state), not D.
- Re-check `/data/tee` listing and `/vendor/ta` hashes (no unexpected changes; `/data/tee`
  stays empty at startup).
- Optional first RPC handshake (only after process check, bounded, background + timeout +
  log, serialized): open `/dev/tee0`, issue `TEE_IOC_OPEN_SESSION` for a **synthetic
  non-existent UUID** (no file under `/vendor/ta`), e.g. via a tiny probe that only does
  VERSION/OPEN_SESSION/CLOSE, or `tee_probe` with a dummy selector. This triggers a
  `LOAD_TA` RPC (and its supporting SHM_ALLOC/FREE) in the supplicant, which should return
  quickly with an item-not-found/TA ret != 0 instead of blocking. If it blocks, the
  supplicant did not attach/serve: treat as failure, avoid killing loops, recover by reboot
  or `n3_reentry.sh`; do not start a second copy.
- Do not run TA1/TA2 commands until the handshake completes with a bounded return.

### 5.5 How to avoid reboot / abort criteria

- The reboot risk is tied to **pending/stale/malformed RPCs** and unexpected supplicant
  responses; avoid it by clean-boot ordering (supplicant before any TA invoke), process
  verification via same-domain RCE, and bounded probes with timeout + log.
- Never leave probes running in background without a short timeout; check for D-state
  (`ps` in same domain for RCE-started, `su` for su-started) before any subsequent invoke.
- Stop immediately if: supplicant process absent/exited; a probe hangs in D; `ps` shows
  stuck processes; repeated `failed to open` (implies busy/EBUSY or permission); any
  unexpected change under `/data/tee` or `/vendor/ta`.
- If a hang occurs: do not spam supplicant starts (second open → `-EBUSY`) and do not issue
  more TA invokes; use `tools/root/n3_reentry.sh` for USB loss or reboot/power-cycle
  recovery, then re-baseline. The reboot itself must be recorded in the log.
- Avoid issuing malformed TA parameter shapes (the prior "bogus RPC" experiments) without
  understanding what RPC the TA issues; prefer well-formed wrappers/contracts from
  [n3-tee-amt-ta.md](n3-tee-amt-ta.md) and [n3-tee-fw-verify-ta.md](n3-tee-fw-verify-ta.md).
- Keep the supplicant running rather than stopping it with live clients mid-RPC; closing
  `teepriv0` triggers `optee_supp_release` (all queued requests completed with
  `TEEC_ERROR_COMMUNICATION`), and supplicant mutex failure paths `exit(1)`.

### 5.6 TEE features/RPC paths newly testable once supplicant runs cleanly

1. **TA loading (cmd 0, LOAD_TA)** — enables the `/vendor/ta/<uuid>.ta` load service for
   TAs that are not preloaded/early. The two shipped TAs already answered `OPEN_SESSION`
   in archived runs, so first prove RPC service with the synthetic-UUID `OPEN_SESSION`
   handshake; then only use well-formed TA opens. Static loader path: `/vendor/ta/` dashed
   or undashed `<uuid>.ta`; no supplicant-side signature check (OP-TEE OS/vendor side
   presumed). Do not replace `/vendor/ta` files (writes to `/vendor` are outside this
   plan and hazardous).
2. **Secure storage / FS RPC (cmd 2, ops 0–11)** — makes TAs that call TEE Internal API
   persistent-object/FS operations work; observable side effect is directories/files under
   `/data/tee/` (`0700 root:root system_data_file`). Test first with read-only TA commands
   (if any can be identified) and observe directory creation; be aware that a
   `dji_services`-run supplicant may be denied `file create/unlink/rename` on
   `system_data_file` by SELinux (`vendor_sepolicy.cil:1513-1514`), in which case a
   `su`-run supplicant is the policy-allowed alternative. **Do not** fire state-changing
   TA commands (RPMB clear/anti-rollback/license/efuse/etc.; hazard H1/H2/H3/H8/H10).
3. **SHM_ALLOC/SHM_FREE RPC (cmd 6/7)** — enables TA-side dynamic shared memory requests
   (supplicant allocates via `TEE_IOC_SHM_ALLOC` or `TEE_IOC_SHM_REGISTER` depending on
   `gen_caps`, maps, returns id). Previously any TA command needing this would block;
   now testable with well-formed, bounded TA commands. Watch for supplicant mutex/shm list
   state.
4. **RPMB RPC (cmd 1)** — makes TA RPMB operations actually reach `/dev/mmcblk0rpmb`
   (eMMC backend, CID sysfs). Enables RPMB read/query paths in principle, but **any write
   frame is highly hazardous (RPMB clear/anti-rollback, H1/H2)**; do not invoke TA commands
   that emit RPMB writes; classify each command first. Also explains why stale pending
   RPMB RPCs at supplicant start would be dangerous.
5. **Socket RPC (cmd 10)** — supplicant offers a full IPv4/IPv6 TCP/UDP socket service via
   network stack (getaddrinfo/socket/connect/poll/read/write), and `dji_services` has
   `tcp_socket/udp_socket` allow. Only reachable if OP-TEE OS 3.2 / a TA issues socket
   RPCs; no current wrapper evidence. Potential network side channel from TEE; static
   follow-up: inspect optee_os 3.2 socket support/TA imports offline.
6. **Not supplied by supplicant:** `GET_TIME/WAIT_QUEUE/SUSPEND` are kernel-handled in
   v5.4 (and stubs 3/4/5 are NOT_SUPPORTED in this supplicant); no I2C RPC handler exists.
7. **TA RPC-dependency mapping (read-only alternative):** a future authorized mock
   supplicant (using `teepriv0` in place of the real binary after the same clean-boot
   gates) could log incoming RPC func/params and reply errors to map which TA commands
   touch FS/RPMB/SHM without performing real storage/RPMB I/O; caveat: TA behavior on
   unexpected/error RPC responses may fault (see CVE-2025-46733 style trust), so treat as
   gated diagnostic, not a casual probe.

---

## 6. Limitations / scoped negatives

- Single N3 unit, fw `01.00.0900`; no live supplicant/TEE/RCE/driver tests were executed in
  this track. All live device checks were read-only; device state was not altered.
- `su` domain cannot read `/proc/version`, `/proc/stat`, `/proc/loadavg`, `/proc/config.gz`
  (absent), `dmesg` (`klogctl` denied), `/sys/kernel/debug`, `/sys/fs/selinux` listing,
  `/proc/1/root/dev`, `/init.rc`, or readdir `/dev`; `ps` entries for `dji_services` and
  `start_dji_system` domains are hidden (archived AVC denials + live `ps`). Conclusions
  about hidden processes / pending RPCs are therefore scoped and rely on the clean-boot
  ordering, not on live introspection.
- Whether `/data/tee` was created by the factory image or by an earlier supplicant/run is
  undetermined (empty dir, mtime 1970-01-01 01:00).
- Whether a boot-time supplicant was ever alive on N3 is unresolved: static policy
  analysis predicts the `start_dji_system`-domain launch from `product_config.sh` is denied
  `device:chr_file` open, but no runtime audit/denial was captured in the archived kmsg
  (stderr is discarded); an unreadable ramdisk `/init.rc` service cannot be excluded.
- The exact cause of the archived `supp2.log` `/dev/teepriv0` open failure is unresolved
  (generic message covers open/ioctl/impl-id failure; no errno); the "su domain denied"
  explanation from the prior log is not supported by policy/node labels and is superseded
  by the hypotheses in §3.2.
- Kernel CVE applicability is nominal to base 5.4.123 / OP-TEE 3.2 only; vendor kernel
  and optee_os images were not inspected for backports (future offline check of
  `~/goggles-backup/n3-20261212-full/boot0/1.img` or kernel/tee partitions could resolve).
- TA binaries are sealed `IM*H`/`TBIE` containers; which TA command numbers trigger FS,
  RPMB, or SHM RPCs is not visible statically from the normal world and must be established
  only through authorized, well-formed, hazard-gated tests (or mock-supplicant tracing).
