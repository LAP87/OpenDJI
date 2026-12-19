# N3 TEE Clients & Trustlets Beyond AMT/TA2 — Inventory, New TA UUIDs, HAL Gap Map (T19)

**Status:** static archive analysis complete; read-only live queries performed 2026-12-19. **No live TEE,
DUSS or DUML invoke was made; no state was changed; no device write, flash or reboot was done.**

**Scope / method:** offline review of the archived N3 fw `01.00.0900` images
`~/Projekt/opendji-archive/artifacts/zv300-0900/images/{system.img,vendor.img}` and their
extracted trees (`.../zv300-0900/root` = `/system`, `.../zv300-0900/root_vendor` = `/vendor`), plus
simple read-only `adb shell` queries through `ssh root@<lab-pi>` (N3 `e3t_zv300`, fw
`01.00.0900`, build `PD1A.180720.031/29024`, adb shell `u:r:su:s0`). No shared file was edited and
no commit was made.

Evidence labels: **[STATIC]** = read from archived images/binaries; **[LIVE]** = read-only query on
the N3 unit in this task; **[REPLAY]** = prior archived log/finding re-read, not re-executed;
**[HYPOTHESIS]** = inference not directly observed; **[EXTERNAL]** = standard AOSP/OP-TEE/Android
ABI knowledge not proved by the pulled files.

**Prior coverage (not duplicated here):**
[n3-tee-amt-ta.md](n3-tee-amt-ta.md), [n3-live-oracles-2026-12-19.md](n3-live-oracles-2026-12-19.md)
and [n3-explore-ta-remaining.md](n3-explore-ta-remaining.md) cover TA1 AMT
(`e91c9402-64a0-470f-88e7-bf5d3c606b6a`); [n3-tee-fw-verify-ta.md](n3-tee-fw-verify-ta.md) covers
TA2 fw-verify (`09db16c0-873b-4fed-b87ea5d2b86293a2`); [n3-explore-optee-supplicant.md](n3-explore-optee-supplicant.md)
covers `/dev/tee*`, `tee-supplicant`, kernel/OP-TEE boundary and the `/dev/tee*` labels;
[n3-property-gated-daemons.md](n3-property-gated-daemons.md) maps `libdji_secure.so` TA1 wrappers and
the A1006/A100x I2C auth chip; [n3-operational-hazards.md](n3-operational-hazards.md) holds H1–H13.
No prior root-and-security doc mentions the two new trustlets below (grep of `findings/` found only
the generic filename entries in [FUNCTION_INDEX.md](../reversing/FUNCTION_INDEX.md)).

---

## 1. Headline results

1. **[STATIC]** Exhaustive search of every file in the extracted `/system` and `/vendor` trees for
   `libteec.so`, `TEEC_OpenSession`, `TEEC_InitializeContext`, `TEEC_InvokeCommand` and `/dev/tee`
   finds exactly **four TA client libraries** that call the GP TEE client API:
   * `/system/lib64/libamt_util.so` → TA1 (known)
   * `/system/lib64/libfw_util_ca.so` → TA2 (known)
   * `/system/lib64/libadsb_util.so` → **new TA3**
   * `/system/lib64/libsec_util.so` → **new TA4**
   plus `/system/bin/tee-supplicant` (supplicant RPC daemon; no `TEEC_*` symbols) and
   `/system/bin/dji_ftpd` (`DT_NEEDED libteec.so` + `libamt_util.so`, but **no** `TEEC_*` undefined
   symbols and no `TEEC_` strings; it is a TA1 client through `libamt_util.so`). No other direct
   raw-ioctl `/dev/tee` client exists in the images. **[STATIC]**
2. **[STATIC]** Two previously unmapped trustlets are named by in-memory `TEEC_UUID` constants:
   * **TA3 "ADS-B / AES-CCM"**: canonical UUID **`ad09a153-f7b6-4dea-8d30-34d070d0dc73`** in
     `libadsb_util.so` `.rodata 0x8d4`; commands `0x11`–`0x14`; caller `bin/dji_sys` (ADS-B code
     paths). **[STATIC]**
   * **TA4 "passcode"**: canonical UUID **`b1183fe7-4a3a-4e3c-9afc-7b3da17fcb1b`** in
     `libsec_util.so` `.rodata 0x874`; commands `0`–`5`; exported `dji_sec_passcode_*_nw` wrappers,
     with **no caller** found in the image (`bin/dji_sec` only has an unused `DT_NEEDED` on
     `libsec_util.so`). **[STATIC]**
3. **[STATIC]/[LIVE]** `/vendor/ta` contains only the two known `.ta` containers (TA1 and TA2);
   neither TA3 nor TA4 has a `.ta` file in `vendor.img` or live `/vendor/ta`; the live
   `/blackbox/system/teec.log` tail has load-failure lines only for TA1/TA2. Whether TA3/TA4 exist
   in TZOS is **unverified** (no TEE invoke in this task). **[HYPOTHESIS]** if functional they are
   built into TZOS or loaded by another path, not `/vendor/ta`.
4. **[STATIC]/[LIVE] Scoped negative — Keymaster / Gatekeeper / DRM+Widevine / Android Secure
   Element:** the images contain stock AOSP **client-side** interface/support libraries
   (`libkeymaster4support.so`, `android.hardware.keymaster@{3.0,4.0}.so`, `libkeystore_*.so`) and
   stock SELinux/VINTF declarations (`vendor/etc/vintf/manifest.xml` declares Keymaster 3.0 and DRM
   1.0 passthrough), but **no** Keymaster HAL service binary, no `keystore`/`gatekeeperd`/
   `drmserver`/`mediadrmserver`, no `/system/lib64/hw` or `/vendor/bin/hw` HAL, no `libgatekeeper`/
   `libdrm`/Widevine engine, no `libteec` dependency or TA UUID for these functions. Direct live
   path checks returned `No such file or directory` for all of the named daemons/HALs, and the
   filtered `getprop` showed no `init.svc.{hwservicemanager,keystore,gatekeeperd,drmserver,mediadrmserver,wait_for_keymaster}`
   properties. No Android Keymaster attestation key/chain, Gatekeeper token or DRM/Widevine key is
   reachable through any TEE client visible on this unit/image. **[STATIC]**+**[LIVE]**
   Scope caveat: this is a negative for the archived images and the visible live paths, not proof
   that no such TA exists inside an unread TZOS/other partition.
5. **[STATIC]/[LIVE]** `/system/bin/tee` is a symlink to `toybox` (the toybox `tee` text utility),
   **not** a TEE client. `dji_sec` contains `sec_optee_log_saving_entry` / `dji_sec_optee_log`
   strings but has no `libteec.so` / `TEEC_*` / `/dev/tee` reference; it is a TA1 client via
   `libamt_util`/`libdji_secure`, not a new trustlet client. **[STATIC]**

Hash confirmation that the live client libraries equal the archive copies (full SHA-256,
live == archive) **[LIVE]**+**[STATIC]**:

| File | Size | SHA-256 |
|---|---:|---|
| `/system/lib64/libadsb_util.so` (TA3 client) | 8,096 B | `71278934377cd1a77a9e66c1badc8b21e06a1e2d5d407e2873e0254a3f539197` |
| `/system/lib64/libsec_util.so` (TA4 client) | 8,544 B | `2e3f36154b7e079d07fa3c00d4c1df5837030806a8886edb8f3e784a5c9f1380` |
| `/system/lib64/libamt_util.so` (TA1 client) | 77,344 B | `d1c587e9c4fa4b9e6219bc2bf8810b7956f2c47294abcfaccc1c9f0bc31a1f7a` |
| `/system/lib64/libfw_util_ca.so` (TA2 client) | 14,208 B | `e034d4bcbdc5c3ea00f22f39274334da778ea8f4750cd34c0966d32fc831453e` |
| `/system/lib64/libteec.so` (client lib) | 12,840 B | `858cb17e4c135c67b2e4305ce9951956ad1fa64af46fcc84ff0f1078004f6dc8` |
| `/system/lib64/libkeymaster4support.so` | 164,024 B | `8b9d475e3cba98dc1d934dd88a57bb6eeffa72c060d9e6f2cf804771cfb59ed9` |

Live `/vendor/ta` SHA-256 values also match the prior archive values: TA2
`1bc92808…b806e6c`, TA1 `b60ae340…03b408` **[LIVE]** (full values in prior findings).

---

## 2. Complete TEE client inventory from `/system` and `/vendor`

**[STATIC]** Dependency graph from ELF `DT_NEEDED` / undefined symbols in the extracted image:

| Client file | Direct TEE link | Target | Role / evidence |
|---|---|---|---|
| `/system/lib64/libamt_util.so` | `libteec.so`; imports all `TEEC_*` | TA1 `e91c9402-64a0-470f-88e7-bf5d3c606b6a` | AMT wrapper library; `.rodata 0x2580` raw `02 94 1c e9 a0 64 0f 47 88 e7 bf 5d 3c 60 6b 6a`; login 0. Commands in [n3-tee-amt-ta.md](n3-tee-amt-ta.md). |
| `/system/lib64/libfw_util_ca.so` | `libteec.so`; imports `TEEC_*` | TA2 `09db16c0-873b-4fed-b87ea5d2b86293a2` | Firmware-verify wrapper library; `.rodata 0x118c` raw `c0 16 db 09 3b 87 ed 4f b8 7e a5 d2 b8 62 93 a2`; login 0. Commands in [n3-tee-fw-verify-ta.md](n3-tee-fw-verify-ta.md). |
| `/system/lib64/libadsb_util.so` | `libteec.so`; imports `TEEC_*` | **TA3 `ad09a153-f7b6-4dea-8d30-34d070d0dc73`** | New ADS-B / AES-CCM wrapper; `.rodata 0x8d4`; see §3. |
| `/system/lib64/libsec_util.so` | `libteec.so`; imports `TEEC_*` | **TA4 `b1183fe7-4a3a-4e3c-9afc-7b3da17fcb1b`** | New passcode wrapper; `.rodata 0x874`; see §4. |
| `/system/bin/tee-supplicant` | `DT_NEEDED libteec.so`; **no `TEEC_*` symbols** | OP-TEE supplicant RPC | Not a TA client; raw `/dev/teepriv0` ioctls; see [n3-explore-optee-supplicant.md](n3-explore-optee-supplicant.md). |
| `/system/bin/dji_ftpd` | `DT_NEEDED libteec.so` + `libamt_util.so`; **no `TEEC_*` symbols** | TA1 (indirect) | Imports `dji_get_unrd`, `amt_get_randombuffer`, `amt_get_derive_log_key` from `libamt_util.so`; no direct `TEEC_*`. |
| `/system/bin/tee` | none | none | Symlink to `toybox` (not TEE). |
| `/vendor` tree (`vendor.img`) | none | none | Only `bin/unicore_fw_load`, `lib64/gps.default.so`, `lib/npidevice/*`, `/vendor/ta/*.ta`, firmware/config files; **zero** `libteec`/`TEEC_*` hits. |

**[STATIC]** Indirect consumers of the four client libraries:

* **TA1 (`libamt_util.so`) direct `DT_NEEDED`:** `bin/amt_test_cmd`, `bin/check_secure_debug`
  (`sec_debug_state`), `bin/dji_amt` (`amt_get_nonce`, `sec_debug_state`), `bin/dji_ftpd`,
  `bin/dji_sec`, `bin/dji_sys`, `lib64/libdji_secure.so`, `lib64/liblog_util.so`,
  `lib64/libupgrade_status_push.so`, `lib64/libupgrade_upgrade.so`.
  Additionally `libdji_secure.so` (which itself links `libamt_util.so`) is needed by
  `bin/dji_amt`, `bin/dji_charger`, `bin/dji_network`, `bin/dji_sec`, `bin/dji_sys` and exports the
  `sec_tee_*` TA1 wrappers used by `dji_sec`/`dji_amt`.
* **TA2 (`libfw_util_ca.so`) direct `DT_NEEDED`:** `lib64/libfw_util.so`,
  `lib64/libdji_fw_verify_util.so`. `libfw_util.so` is needed by `bin/dji_fw_verify`,
  `bin/dsp_dma_test`, `lib64/libapuapi.so`, `lib64/libdji_fw_verify_util.so`,
  `lib64/libduml_frwk.so`.
* **TA3 (`libadsb_util.so`) direct `DT_NEEDED`:** `bin/dji_sys` only. `dji_sys` imports
  `dji_aes_ccm_init`, `dji_aes_ccm_setkey`, `dji_aes_ccm_encrypt_and_tag`,
  `dji_aes_ccm_auth_decypt` (does **not** import `dji_aes_ccm_auth_multi_package_dec`).
* **TA4 (`libsec_util.so`) direct `DT_NEEDED`:** `bin/dji_sec` only; `dji_sec` has **no**
  undefined `dji_sec_passcode_*` symbols and no `dlopen`/`dlsym`; no other file in the image
  contains any of the six passcode wrapper names. `libsec_util.so` has no constructor (`INIT_ARRAY`
  absent), so loading it alone invokes no TEE call; a caller would have to call its exported
  functions directly.

**[LIVE]** Read-only live checks agree with the static picture:
* `/system/lib64/libadsb_util.so`, `libsec_util.so`, `libamt_util.so`, `libfw_util_ca.so`,
  `libteec.so`, `libkeymaster4support.so` exist with the same sizes/hashes as the archive.
* `/system/bin/keystore`, `gatekeeperd`, `drmserver`, `mediadrmserver`, `installd`,
  `app_process64`, `/system/bin/hw/android.hardware.{keymaster@3.0,gatekeeper@1.0,drm@1.0}-service`,
  `/vendor/bin/hw/android.hardware.{keymaster@3.0,drm@1.0}-service`,
  `/system/lib64/libgatekeeper.so`, `libdrm.so`, `libwvdrmengine.so`, `/vendor/lib64/libdrm.so` all
  returned `No such file or directory`.
* `/system/lib64/hw`, `/vendor/lib64/hw`, `/vendor/bin/hw` returned `No such file or directory`;
  `/vendor/bin` contains only `unicore_fw_load`; `/vendor/lib64` contains only `gps.default.so`;
  `/vendor/ta` contains only the two known `.ta` files. `/system/bin/tee-supplicant` exists
  (`dji_services_exec`).

---

## 3. New trustlet TA3 — ADS-B AES-CCM (`libadsb_util.so`)

### 3.1 UUID, binding and session model [STATIC]

* **Canonical UUID:** `ad09a153-f7b6-4dea-8d30-34d070d0dc73`
* **In-memory `TEEC_UUID` bytes** at `libadsb_util.so` `.rodata 0x8d4` (loaded with
  `ldr q0,[x9]` where `add x9,x9,#0x8d4` in every wrapper):
  `53 a1 09 ad b6 f7 ea 4d 8d 30 34 d0 70 d0 dc 73`.
* **Wire bytes** after `libteec.so` `TEEC_OpenSession` byte-swaps fields (`rev w8/w9/w10`,
  `libteec.so` `0x2370–0x23cc`; `/tmp/zv900/libteec.asm` lines 170–194):
  `ad 09 a1 53 f7 b6 4d ea 8d 30 34 d0 70 d0 dc 73`.
* Every wrapper calls `TEEC_InitializeContext(NULL, …)` + `TEEC_OpenSession(..., login = 0
  (LOGIN_PUBLIC), ...)`, allocates temporary/registered shared memory, invokes one command, then
  closes; no client authentication beyond `/dev/tee0` access. **[STATIC]**
* SHA-256 `71278934…f539197`; live equals archive **[LIVE]**.

### 3.2 Command map [STATIC]

Decoded from `aarch64-linux-gnu-objdump -d` of `libadsb_util.so`; paramTypes use the LSB-first
nibble rule (0x1/2/3 = value in/out/inout, 0x5/6/7 temp memref in/out/inout, 0xd/0xe/0xf =
registered partial memref in/out/inout).

| Cmd (dec/hex) | Wrapper @ address | paramTypes | Parameters / shared-memory flags | Notes |
|---|---|---|---|---|
| 17 (`0x11`) | `dji_aes_ccm_setkey` @ `0x1a70` | `0x0d` | p0 = registered MEMREF_INPUT (`0xd`), `TEEC_SharedMemory` flags=1, size = **`w3 >> 3`** bytes, copied from arg `x2`; `x0`/`x1` ignored by wrapper | Key-load command; caller `dji_sys` passes `w3 = 0x40` → **8-byte key blob**. No output/return-value parameter; returns invoke ret. **State-changing candidate.** |
| 18 (`0x12`) | `dji_aes_ccm_encrypt_and_tag` @ `0x1ee0` | `0xefdd` | p0 = reg input (flags=1), p1 = reg input (flags=1), p2 = reg INOUT (flags=3), p3 = reg output (flags=2) | Wrapper copies caller inputs into p0/p1/p2; on ret=0 copies p2 output (inout) and p3 output back to caller. Likely nonce/AAD/plaintext→ciphertext/tag roles — **[HYPOTHESIS]** (argument semantics not documented in image). |
| 19 (`0x13`) | `dji_aes_ccm_auth_decypt` @ `0x1c00` (binary spelling `decypt`) | `0xdfdd` | p0 = reg input (flags=1), p1 = reg input (flags=1), p2 = reg INOUT (flags=3), p3 = reg input (flags=1) | Wrapper copies four inputs into p0/p1/p2/p3; on ret=0 copies p2 output back to caller. Likely nonce/AAD/ciphertext→plaintext/tag-in roles — **[HYPOTHESIS]**. |
| 20 (`0x14`) | `dji_aes_ccm_auth_multi_package_dec` @ `0x21d0` | `0xf3` | p0 = VALUE_INOUT `{a=arg0, b=0}` (nibble 3), p1 = registered MEMREF_INOUT (nibble f, flags=3, `p1.size = arg2`) | Rejects `arg2 > 0x1000` locally with `0xffff0006` before TEE. Copies `arg1`/`arg2` into shm; on ret=0 copies shm back to `arg3`, writes `p1.size` to `*arg4`, writes `p0.value.a` to `*arg5`. No caller in the image. |
| — | `dji_aes_ccm_init` @ `0x1a60` | — | — | Just `ret`; no TEE call. |

Common wrapper behavior: logs failures with `printf("TEEC_* failed with code 0x%x origin 0x%x")`;
returns the raw `TEEC_InvokeCommand` return code (setup failures return local codes); always fresh
session per call, so any key retained across calls must be TA-side global/persistent state
**[HYPOTHESIS]**.

### 3.3 Caller evidence in `bin/dji_sys` [STATIC]

* Imports: `dji_aes_ccm_init`, `dji_aes_ccm_setkey`, `dji_aes_ccm_encrypt_and_tag`,
  `dji_aes_ccm_auth_decypt`, plus TA1 `amt_get_derive_adsb_key`.
* Call sites in `dji_sys` `.text`: `dji_aes_ccm_init` @ `0x146e90`, `0x148364`;
  `dji_aes_ccm_setkey` @ `0x146ea8`, `0x14837c` (both pass `w3 = 0x40` / 8-byte key blob;
  `w1 = 2` ignored by wrapper); `dji_aes_ccm_encrypt_and_tag` @ `0x121130`;
  `dji_aes_ccm_auth_decypt` @ `0x120f18`; TA1 `amt_get_derive_adsb_key` @ `0x12231c`.
* `dji_sys` strings tying this to ADS-B: `adsb_set_encryption_key_request`,
  `adsb_application_ecyp_request`, `adsb_application_unecyp_request`,
  `adsb_ccm_encrypt_and_tag`, `adsb_ccm_auth_decrypt`, `amt_get_derive_adsb_key`.
* At `0x1222e0` the helper calls TA1 `amt_get_derive_adsb_key` with 8-byte input (`w1=8`) and
  16-byte output capacity (`w3=0x10`); result stored at `context+0xc8` (`0x148454`). At
  `0x14837c` TA3 `dji_aes_ccm_setkey` is called with key pointer `context+0x215` and 8-byte size
  **before** that TA1 derive call. Whether the TA1-derived output is later fed into TA3 through
  another path is **not established** in this pass **[HYPOTHESIS]**.
* `dji_aes_ccm_auth_multi_package_dec` (cmd 20) has no caller in `bin/dji_sys` or any other image
  file (only definition in `libadsb_util.so`).

### 3.4 Sensitivity [STATIC facts + HYPOTHESIS]

* TA3 is an **AES-CCM encrypt/decrypt/authenticate oracle** bound to whatever key state the TA
  holds; no key-export/get-key wrapper is present.
* `dji_sys` passes an 8-byte key blob into cmd 17 with no TA-layer authentication; if TA3 key
  state is global/persistent, any `su:s0` process on `/dev/tee0` could overwrite it (DoS/state
  change) and then use cmd 18/19/20 with a chosen key, or use command 18/19 as traffic
  encrypt/decrypt oracles for ADS-B data. This is a **new unregistered state-changing/oracle
  surface** (see §9).
* TA3 UUID has no `/vendor/ta/<uuid>.ta` container; live responsiveness and key state were **not**
  tested (T19 forbids live TEE invokes).

---

## 4. New trustlet TA4 — passcode lifecycle (`libsec_util.so`)

### 4.1 UUID, binding and session model [STATIC]

* **Canonical UUID:** `b1183fe7-4a3a-4e3c-9afc-7b3da17fcb1b`
* **In-memory bytes** at `libsec_util.so` `.rodata 0x874` (loaded with `ldr q1,[x8]` where
  `add x8,x8,#0x874` in every wrapper):
  `e7 3f 18 b1 3a 4a 3c 4e 9a fc 7b 3d a1 7f cb 1b`.
* **Wire bytes** after `libteec.so` field swap:
  `b1 18 3f e7 4a 3a 4e 3c 9a fc 7b 3d a1 7f cb 1b`.
* All wrappers: `TEEC_InitializeContext(NULL, …)`, `TEEC_OpenSession(..., login=0
  LOGIN_PUBLIC)`, one invoke, close; no client authentication. `.rodata 0x7a8` strings include
  `"111TEEC_Opensession failed…"` (leading `111` literal) and normal `TEEC_* failed` messages.
* SHA-256 `2e3f3615…5c9f1380`; live equals archive **[LIVE]**.

### 4.2 Command map [STATIC]

| Cmd (dec/hex) | Wrapper @ address | paramTypes | Parameters / flags | Wrapper result / caller contract |
|---|---|---|---|---|
| 0 (`0x00`) | `dji_sec_passcode_protect_status_nw` @ `0x1a40` | `0x2f2` | p0 = VALUE_OUTPUT (flags: value), p1 = registered MEMREF_INOUT (`0xf`, 256-byte `TEEC_SharedMemory` flags=3), p2 = VALUE_OUTPUT | On success `*arg1` ← `p0.value.a` (length), `memcpy(arg2, shm.buffer, length)` (max 256 B), `*arg0` ← `p2.value.a` (status). Buffer is not pre-filled by wrapper. Semantics of the 256 B output **unverified**; likely protection/status blob from TA. |
| 1 (`0x01`) | `dji_sec_passcode_set_nw` @ `0x1bf0` | `0x2dd` | p0 = reg input (flags=1, size arg0/len1), p1 = reg input (flags=1, size arg2/len2), p2 = VALUE_OUTPUT | Wrapper signature `(len1, ptr1, len2, ptr2, out_status*)`: copies two caller buffers into two INPUT shms; on ret=0 `*out_status` ← `p2.value.a`. **State-changing candidate (set passcode).** |
| 2 (`0x02`) | `dji_sec_passcode_verify_nw` @ `0x1df0` | `0x2dd` | Same shape as cmd 1 (two input memrefs + value output) | Same wrapper shape; on ret=0 `*out_status` ← `p2.value.a`. **Verification/oracle candidate; may update attempt counters/state.** |
| 3 (`0x03`) | `dji_sec_passcode_change_nw` @ `0x1ff0` | `0x2ddd` | p0/p1/p2 = reg inputs (flags=1, three blobs: arg len1/ptr1, len2/ptr2, len4/ptr5), p3 = VALUE_OUTPUT | On ret=0 `*arg6` ← `p3.value.a`. **State-changing candidate (change passcode).** |
| 4 (`0x04`) | `dji_sec_passcode_clear_nw` @ `0x2250` | `0x2dd` | p0/p1 = reg inputs (flags=1, two blobs), p2 = VALUE_OUTPUT | On ret=0 `*arg4` ← `p2.value.a`. **State-changing candidate (clear passcode).** |
| 5 (`0x05`) | `dji_sec_passcode_format_nw` @ `0x2440` | `0x02` | p0 = VALUE_OUTPUT only | No shared memory, no inputs; on ret=0 `*arg0` ← `p0.value.a`. **State-changing candidate (format/reset passcode state).** |

**[STATIC]** No caller of any of these six exports exists in the `/system` or `/vendor` trees:
* `bin/dji_sec` has `DT_NEEDED libsec_util.so` but its dynamic imports contain no
  `dji_sec_passcode_*` symbol, no `dlopen`/`dlsym`, and no `passcode` strings; no other binary or
  library references the exports. `libsec_util.so` has no `.init_array` constructor.
* Therefore static evidence proves the client library targets TA4, but **not** which process
  calls TA4, nor whether TA4 is provisioned/active on this unit **[HYPOTHESIS/gap]**.

### 4.3 Sensitivity [STATIC facts + HYPOTHESIS]

* Names (`protect_status`, `set`, `verify`, `change`, `clear`, `format`) and public-login wrappers
  point to a **passcode/PIN credential trustlet**: potential credential-setup/verification oracle,
  lockout/attempt tracking, change/clear/format (wipe) operations, and a 256-byte status/protected
  blob query. Those semantics are inferred from symbol names and wrapper shapes, not verified
  against TA4 internals or live behavior **[HYPOTHESIS]**.
* No linkage to Android Gatekeeper (`gatekeeperd`, `IGatekeeper`, `libgatekeeper` all absent);
  wrappers are DJI `dji_sec_*` exports, not Gatekeeper tokens.
* All calls are `LOGIN_PUBLIC`; if TA4 exists in TZOS and the caller can open `/dev/tee0` (as `su`
  can), the only gate is the device-node SELinux label and TA existence. State-changing commands
  must not be invoked without a hazard-register entry and authorization.

---

## 5. Android TEE HAL client map: Keymaster, Gatekeeper, DRM/Widevine, Secure Element, Keystore

**[STATIC]** Sources: `/vendor/etc/vintf/manifest.xml` (`vendor.img`), `/system/compatibility_matrix.xml`
and `/system/etc/vintf/manifest.xml`, `/system/etc/selinux/plat_sepolicy.cil`,
`/system/etc/selinux/plat_hwservice_contexts`, `/system/etc/selinux/plat_service_contexts`,
`/system/etc/selinux/plat_file_contexts`, `/vendor/etc/selinux/{vendor_file_contexts,vendor_sepolicy.cil,plat_pub_versioned.cil}`;
binary scan of all `/system/{bin,lib64}` and `/vendor` ELF files. **[LIVE]** direct
`ls`/`getprop`/`service list` checks listed in §5.1–§5.4.

### 5.1 Keymaster / Android Keystore / attestation

| Item | Evidence |
|---|---|
| VINTF device manifest | `vendor/etc/vintf/manifest.xml` lines 112–121 declares `android.hardware.keymaster` **3.0** (`IKeymasterDevice/default`, `hwbinder`). No 4.0/strongbox entry. **[STATIC]** |
| Framework compatibility matrix | `compatibility_matrix.xml` lines 156–170 (DRM 1.0 `optional="false"`) and 251–266 (Keymaster 3.0/4.0 `optional="false"`, strongbox 4.0 `optional="true"`). **[STATIC]** |
| Client/interface libs present | `/system/lib64/android.hardware.keymaster@3.0.so` (167,928 B) and `@4.0.so` (198,264 B) — HIDL interface/Bs/Bp stubs (`libhidlbase`, `libhidltransport`, `libhwbinder`); `libkeymaster4support.so` (164,024 B) — Keymaster 3/4 client support (`enumerateAvailableDevices`, `Keymaster::performHmacKeyAgreement`, `parse_attestation_record`, `AuthorizationSet`, `KeymasterCertificateChain`, ID-attestation tag names); `libkeystore_binder.so`, `libkeystore_aidl.so` (`IKeystoreService` Binder proxy/stub base, `attestKey`/`attestDeviceIds`/`exportKey`/`importWrappedKey` marshalling), `libkeystore_parcelables.so`, `libkeystore-engine.so` (OpenSSL `KeystoreBackend`). **[STATIC]** |
| Consumers | `bin/wait_for_keymaster` (strings `Waiting for Keymaster device`, `Keymaster device ready`; imports `enumerateAvailableDevices`, `performHmacKeyAgreement`) and `bin/vold` import `libkeymaster4support` symbols; neither links `libteec` nor has a TA UUID. `wait_for_keymaster` service rc exists at `etc/init/wait_for_keymaster.rc` but no matching HAL exists. **[STATIC]** |
| TEE client / TA | **None found:** no `libteec` dependency, no `TEEC_*` import, no UUID constant in any Keymaster/Keystore lib; no `libkeymaster3device` / `libkeymaster_portable` / `libsoftkeymaster`; no `android.hardware.keymaster@3.0-service` or `@4.0-service` binary in `/system/bin/hw` (only `configstore@1.1-service` there) or `/vendor/bin/hw` (dir absent). **[STATIC]** |
| SELinux | `plat_sepolicy.cil:8112` `(allow hal_keymaster tee_device (chr_file (ioctl read write getattr lock append map open)))`; `keystore` domain has **no** `tee_device` allow (it is expected to go through the Keymaster HAL over Binder/HIDL). `plat_service_contexts:6` names `android.security.keystore`; `plat_hwservice_contexts:31` names `android.hardware.keymaster::IKeymasterDevice`; `vendor_file_contexts:34-35` has stock path patterns for `.../bin/hw/android.hardware.keymaster@{3.0,4.0}-service` but no such files. **[STATIC]** |
| Live checks | `/system/bin/keystore`, `/system/bin/hw/android.hardware.keymaster@3.0-service`, `/vendor/bin/hw/android.hardware.keymaster@3.0-service` → `No such file or directory`; `/system/lib64/hw`, `/vendor/lib64/hw`, `/vendor/bin/hw` absent; filtered `getprop` shows no `init.svc.{keystore,wait_for_keymaster,hwservicemanager}` lines; `service list` printed `Found 0 services:`. **[LIVE]** |
| Assessment | **No visible Keymaster TEE client/HAL/TA on this image/unit.** No Android Keymaster key, attestation certificate chain, ID-attestation data, or StrongBox key is exposed by any visible service. The DJI device X.509 certificate/private key in `/factory_data/device.p12` via TA1 is a separate DJI PKI asset, **not** an Android Keymaster attestation chain. If a Keymaster HAL/TA exists in an unarchived partition/TZOS, `libkeymaster4support`/`libkeystore_*` show the API surface through which keys/attestation would be reachable (`generateKey`, `attestKey`, `attestDeviceIds`, `exportKey`, `importWrappedKey`, certificate chain), but that remains an unverified hypothesis. **[STATIC facts + HYPOTHESIS]** |

### 5.2 Gatekeeper

| Item | Evidence |
|---|---|
| VINTF | Vendor manifest does **not** declare Gatekeeper; framework compat matrix lists `android.hardware.gatekeeper` 1.0 `optional="true"` (lines 198–204). **[STATIC]** |
| Binaries/libs | No `gatekeeperd`, no `libgatekeeper*`, no `android.hardware.gatekeeper@1.0.so`, no `android.hardware.gatekeeper@1.0-service`; live direct `ls` of `/system/bin/gatekeeperd` and service path → `No such file or directory`; no `init.svc.gatekeeperd` property. **[STATIC]+[LIVE]** |
| SELinux | `plat_sepolicy.cil:7448` allow `gatekeeperd tee_device`; `plat_hwservice_contexts:24` stock `android.hardware.gatekeeper::IGatekeeper`; `plat_service_contexts:7` `android.service.gatekeeper.IGateKeeperService`; `vendor_file_contexts:39` stock service path pattern. All stock policy, no matching binaries. **[STATIC]** |
| Assessment | **No Gatekeeper TEE client/trustlet found.** No Gatekeeper auth token can be obtained on the visible image. TA4 (`b1183fe7…`) is a DJI passcode wrapper with no Gatekeeper linkage; it is not evidence of an Android Gatekeeper implementation. **[STATIC]** |

### 5.3 DRM / Widevine / CAS

| Item | Evidence |
|---|---|
| VINTF | Vendor manifest lines 57–71 declares `android.hardware.drm` 1.0 **`transport arch="32">passthrough`** with `ICryptoFactory/default` and `IDrmFactory/default`; lines 37–46 declare `android.hardware.cas` 1.0 `IMediaCasService/default` (`hwbinder`). Framework compat matrix requires DRM 1.0 `IDrmFactory`/`ICryptoFactory` with `optional="false"` (lines 156–170); DRM 1.0/1.1 wildcard optional (172–188); CAS optional (124–131). **[STATIC]** |
| Binaries/libs | No `drmserver`, `mediadrmserver`, `android.hardware.drm@1.0-service`, `android.hardware.cas@1.0-service`, `libdrm.so`, 32/64-bit DRM HAL (`/vendor/lib*/hw`, `/system/lib*/hw` absent), `libwvdrmengine.so`, `libwvhidl`, Widevine/ClearKey libs. File scan found **no** DRM/Widevine HAL or TEE client and no DRM/CAS TA UUID. Live direct `ls` of `drmserver`, `mediadrmserver`, `libdrm.so`, `libwvdrmengine.so`, `/vendor/lib64/libdrm.so` → `No such file or directory`. **[STATIC]+[LIVE]** |
| SELinux | `plat_sepolicy.cil:7078` `allow drmserver tee_device`, `:7701` `allow hal_cas tee_device`, `:7901` `allow hal_drm tee_device`, `:15091` `allow surfaceflinger tee_device`; `plat_service_contexts:48` `drm.drmManager`, `:96` `media.drm`; `plat_hwservice_contexts:21-22` DRM factories. Stock policy only. **[STATIC]** |
| Assessment | **No DRM/Widevine/CAS TEE client/trustlet visible.** Widevine/DRM content keys and CAS keys are not reachable via any visible TEE path on this image/unit. Vendor VINTF declares a 32-bit passthrough DRM HAL but the library/binary is absent from `vendor.img` and live paths; the reason is an open gap (§8). **[STATIC]+[HYPOTHESIS]** |

### 5.4 Android Secure Element, Keystore daemon, ConfirmationUI/AuthSecret/Weaver/OEMLock/StrongBox

* **Secure Element:** framework compat matrix lists `android.hardware.secure_element` 1.0
  `optional="true"` (lines 382–389); vendor manifest has no secure-element entry;
  `vendor_file_contexts:46` has only a stock path pattern; no `ISecureElement` service binary/lib,
  no `secure_element` executable, no TEE client/UUID. `plat_sepolicy.cil` has stock
  `allow hal_secure_element tee_device` type rules, no implementation. **[STATIC]**
  Separately, `libdji_secure.so` exports A1006/A100x authentication-chip helpers and raw
  `duss_hal_i2c_write` (I2C secure element, not TEE; covered in
  [n3-property-gated-daemons.md](n3-property-gated-daemons.md)). **[STATIC]**
* **Keystore daemon:** client libs present (§5.1) and `android.security.keystore` service context
  exists, but no `/system/bin/keystore` binary/rc/service and `service list` returned zero
  services; `libkeystore_aidl.so` contains `BnKeystoreService` binder server base (stock library
  content) but no process implements it in the image. **[STATIC]+[LIVE]**
* **ConfirmationUI / AuthSecret / Weaver / OEMLock / StrongBox:** only stock framework compatibility
  matrix optional entries and stock SELinux types/hwservice contexts
  (`plat_hwservice_contexts:6,18,46,59`; `plat_sepolicy.cil` allow rules); no vendor manifest
  entries, binaries, libraries, or TA UUIDs. No TEE client found. **[STATIC]**
* **SurfaceFlinger:** stock `allow surfaceflinger tee_device` (`plat_sepolicy.cil:15091`) but no
  `surfaceflinger`/framework binary in the image; not a TEE client here. **[STATIC]**

### 5.5 SELinux/device-node nuance [STATIC]+**[HYPOTHESIS]**

* `/dev/tee0` and `/dev/teepriv0` are labeled `u:object_r:device:s0` on the live unit (direct
  `ls -laZ`), not `tee_device`; no `/dev/tee*` entry exists in `plat_file_contexts`/`vendor_file_contexts`
  (prior [n3-explore-optee-supplicant.md](n3-explore-optee-supplicant.md) §3).
* Therefore the stock `allow hal_keymaster/hal_gatekeeper/hal_drm/hal_cas/drmserver/gatekeeperd/
  surfaceflinger tee_device` rules target an unused type; those domains have **no** allow on
  `device:chr_file`. Conversely `su` has generic `(allow su device (chr_file (...)))`
  (`plat_sepolicy.cil:10788`) and `dji_services` has `(allow dji_services device_28_0 ...)`
  (`vendor_sepolicy.cil:1423`, plus `:1428 setattr`), which is why raw `/dev/tee0` access works from
  `su` (proven in [n3-tee-amt-ta.md](n3-tee-amt-ta.md) §1 and [n3-explore-optee-supplicant.md](n3-explore-optee-supplicant.md) §3).
  **Hypothesis:** even if a stock Keymaster/Gatekeeper/DRM HAL were added, it would need a
  `/dev/tee*` relabel or additional allow on `device`; the current `tee_device` rules are inert for
  these nodes as labeled. Unverified (no HAL present to test).
* `vendor_sepolicy.cil:1062` has `(allow tee_28_0 tee_device_28_0 ...)`, but no file context maps
  any executable to `tee_exec` and `/system/bin/tee-supplicant` is labeled `dji_services_exec`
  (`vendor_file_contexts:121`); the `tee` domain is unused. **[STATIC]**

---

## 6. `/vendor/ta` containers and TZOS residency

* **[STATIC]** `vendor.img` `/ta` and live `/vendor/ta` contain only:
  * `e91c9402-64a0-470f-88e7bf5d3c606b6a.ta` (284,384 B) — TA1
  * `09db16c0-873b-4fed-b87ea5d2b86293a2.ta` (203,296 B) — TA2
  Neither file has a `.ta` container for TA3 (`ad09…`) or TA4 (`b118…`); live
  `ls -ldZ` of those paths returned `No such file or directory`. **[LIVE]**
* **[LIVE]** `/blackbox/system/teec.log` (331 B, mode 0600, tail read-only) contains only:
  `ERR +3917ms [889] TEES:main:680: rpmb_dev_type is UFS? : 0`;
  `ERR +3920ms [889] TEES:try_load_secure_module:148: buf size error to read ta /vendor/ta/e91c9402-64a0-470f-88e7bf5d3c606b6a.ta TA-file`;
  `ERR +6451ms [1288] TEES:try_load_secure_module:148: buf size error to read ta /vendor/ta/09db16c0-873b-4fed-b87ea5d2b86293a2.ta TA-file`.
  No load attempt is logged for TA3/TA4.
* **[REPLAY]** Prior live findings show TA1 and TA2 still answer `TEEC_OpenSession` with
  `LOGIN_PUBLIC` despite those `/vendor/ta` load errors — consistent with both TAs being embedded
  in TZOS ([n3-tee-amt-ta.md](n3-tee-amt-ta.md) §7, [n3-tee-fw-verify-ta.md](n3-tee-fw-verify-ta.md)
  §0). For TA3/TA4 there is no live answer evidence (T19 did not invoke TEE):
  **[HYPOTHESIS]** if they are functional on this unit they are likely TZOS-embedded or loaded by
  a path other than `/vendor/ta` (not `/vendor/ta` containers). The TZOS/boot image was not
  extracted or scanned in this task.
* **[STATIC]+[LIVE]** `/dev/tee0` (`crw------- 248,0 root root u:object_r:device:s0`) and
  `/dev/teepriv0` (`248,16`) exist, and `/sys/class/tee/tee0` symlink exists; `tee-supplicant`
  (`/system/bin/tee-supplicant`, `dji_services_exec`) is present and started from
  `/system/bin/product_config.sh` lines 122–123. No supplicant was started/stopped/invoked here.

---

## 7. Credentials / keys / attestation exposure — facts vs inference

| Surface | Confirmed exposure path [STATIC/LIVE/REPLAY] | Inference / sensitivity [HYPOTHESIS] |
|---|---|---|
| TA1 AMT `e91c9402…` | Raw `/dev/tee0` public-login access from `su`; commands for unrd/counter, RPMB key inject/clear-message, keyrepo, log/ADSB key derivation, device secret, `pkcs12_parse` device cert, signing/check-key, flyctrl, efuse (prior docs). | High sensitivity: device identity/private key stays in TA but cert/public identity and derived keys/device-secret oracle are reachable; write/RPMB/efuse commands irreversible (H1/H2/H8/H10). |
| TA2 fw-verify `09db16c0…` | Raw public verify oracle for `IM*H`/`TBIE` containers; sampled buffer zeroed post-invoke (prior docs). | Integrity-sensitive (could validate tampered firmware containers); no plaintext exposure proven; malformed cmd 1 caused TARGET_DEAD/RPC-reboot hazard H9. |
| TA3 ADS-B `ad09a153…` | Client lib and UUID in image; `dji_sys` calls setkey/encrypt/decrypt; no live invoke in T19. **No key-export wrapper.** | Likely holds ADS-B AES-CCM key state; oracle for ADS-B traffic decrypt/encrypt/authenticate (or chosen-key use) if TA responds. Cmd 17 may overwrite persistent/global key (state change) and race with running `dji_sys` (H13). Raw key blobs are 8 bytes (`w3=0x40`) at the observed `dji_sys` call sites; relationship to TA1 cmd 16 output unproven. |
| TA4 passcode `b1183fe7…` | Client lib and UUID in image; six `dji_sec_passcode_*_nw` wrappers; no caller found; no live invoke. | Likely device-passcode storage/verify/change/clear/format trustlet. Possible verification oracle (brute force), status/lockout oracle, or destructive wipe/change if invoked; whether passcode/blob returned by cmd 0 is sensitive or encrypted is unknown. All commands public-login at TEEC layer. |
| Keymaster / Android Keystore attestation | Client/HIDL/keystore libs only: `libkeymaster4support`, keymaster@3.0/4.0 HIDL libs, keystore binder/AIDL/parcelable/engine libs; VINTF declares keymaster 3.0; no HAL service/daemon/TA. | If a Keymaster HAL/TZOS TA existed elsewhere, client API surface (`attestKey`, `attestDeviceIds`, `exportKey`, `importWrappedKey`, certificate-chain/ID-attestation marshalling) would carry device-bound keys and attestation chains — highly sensitive identity material. On visible image/unit, no service or TEE path is present; scoped negative. The DJI device X.509 cert from TA1 is a separate `WM CA` device cert, not Android Keymaster attestation. |
| Gatekeeper tokens | No service/lib/HAL/TA; stock SELinux contexts only. | No Gatekeeper auth tokens or secret material observable; TA4 is not linked to `gatekeeperd`. |
| DRM / Widevine / CAS | Vendor manifest declares DRM 1.0 passthrough + CAS 1.0; client libraries/service binaries/HAL libs/Widevine engine/TA UUID all absent; live paths missing. | Widevine/DRM/CAS keys would be high-sensitivity content-protection assets if a hidden HAL/TA existed, but no implementation is visible in the archived images or live paths. Scoped negative; reason for VINTF/implementation mismatch open. |
| Android Secure Element / ConfirmationUI / Weaver / AuthSecret / StrongBox | Policy/compat-matrix types only; no binaries/libs/manifest entries/TA UUIDs. | No TEE exposure visible. A1006/A100x auth chip is an I2C secure element in `libdji_secure` (existing finding), not a TEE trustlet. |

**Sensitive-data handling:** this report deliberately contains no new secrets. Do not publish raw
outputs from TA3/TA4 or from Keymaster/DRM if ever found; device identity material, ADS-B keys,
passcode state and attestation/DRM keys require redaction and controlled storage as in prior
tracks.

---

## 8. Gap map (what is not yet known)

1. **TA3/TA4 existence and state are unverified.** No live TEE invoke was done; no `/vendor/ta`
   container for them; live `teec.log` only shows TA1/TA2 load attempts. Whether TA3/TA4 are
   built-in TZOS TAs, early TAs, or dormant/unused client code (TA4) is open. TZOS/firmware image
   was not extracted/scanned.
2. **TA4 callers missing.** `bin/dji_sec` links `libsec_util.so` but has no imports of its
   `dji_sec_passcode_*` exports, no `dlopen`/`dlsym`, and no passcode strings; no other image file
   references them. Could be dead link/section GC survivor, a library for future/external
   consumers, or called through code not in the archive/firmware `1000`. Unknown whether TA4
   stores passcode in TZOS secure storage/RPMB or RAM-only; rate limiting, retry counters and
   whether cmd 0 returns protected data are unknown.
3. **TA3 semantics and key flow.** Exact argument roles for cmds 18/19 (nonce/AAD/plaintext/
   ciphertext/tag ordering) are inferred from wrapper copy patterns; cmd 20 has no caller. Does cmd
   17 persist the key globally across fresh sessions, and does `dji_sys` ever feed the TA1 cmd 16
   output (`context+0xc8`) into TA3? Not established. Any TA3 state interaction with the live
   `dji_sys` daemon is untested.
4. **Keymaster/Gatekeeper/DRM absence vs VINTF/policy.** `vendor/etc/vintf/manifest.xml` declares
   Keymaster 3.0 and DRM 1.0 passthrough; framework compatibility matrix marks DRM and Keymaster
   non-optional; SELinux/file contexts contain stock HAL rules/paths, yet no HAL binaries, HAL
   directories, daemons, libs, or libteec clients exist in `system.img`/`vendor.img` or at live
   paths. Whether the archived images are stripped/custom-embedded builds, HALs live in an
   unarchived partition/ramdisk, or the manifest/policy is merely copied AOSP metadata is unknown.
5. **Live service visibility anomaly.** `getprop` showed `init.svc.servicemanager=running` and
   `vold`/`dji_*` running, but `service list` printed `Found 0 services:` and
   `hwservicemanager` had no property. This was not investigated; it limits conclusions drawn from
   `service list` alone (the direct file checks and static scan are the primary evidence).
6. **No Widevine/DRM/CAS implementation or key provision data** was found; no `/data/misc/keystore`,
   `/data/misc/gatekeeper`, `/data/drm`, `/data/mediadrm` content was examined (avoided).
7. **`dji_ftpd` `DT_NEEDED libteec.so` is unused at symbol level** (no `TEEC_*` imports/strings);
   reason for linkage (build system/leftover) not investigated; not a new trustlet.
8. **`dji_sec` `optee` log strings** (`sec_optee_log_saving_entry`, `dji_sec_optee_log`,
   `optee_log_chn`) are logging/DUSS-related; no libteec/TEEC/`/dev/tee` reference, so not counted
   as a TEE client; exact logging channel not mapped.
9. **`tee-supplicant`** is not a trustlet client; its `/dev/teepriv0` behavior and H9 risk are in
   [n3-explore-optee-supplicant.md](n3-explore-optee-supplicant.md); no supplicant action was taken
   in T19.
10. **Firmware/OTA variants:** only fw `0900` archive images were inspected; fw `1000`/other
    archived images were not compared for TA3/TA4 or HAL changes.

---

## 9. Safe next steps and hazards

### 9.1 Safe offline / read-only next steps

1. **Offline reverse engineering:** finish C-level argument maps for `libadsb_util.so` and
   `libsec_util.so` (wrapper copy directions and TA3 cmd 18/19 field roles; TA4 cmd 0 output
   structure), and identify `dji_sys` ADS-B callers around `0x120eb0`/`0x120ff0`/`0x1211a0` to
   confirm whether the TA1-derived 16-byte key (`context+0xc8`) reaches TA3 or only local crypto.
2. **Search other archived firmware/TZOS artifacts offline** for TA3/TA4 UUID wire bytes /
   `IM*H` containers / passcode wrapper callers and for Keymaster/Gatekeeper/DRM HAL binaries
   (`/vendor/bin/hw`, `/system/lib64/hw`, 32-bit `/vendor/lib/hw`, TZOS images). Do not extract/write
   to device; this explains the VINTF/policy mismatch.
3. **Safe read-only live checks (no TEE/DUSS/DUML invokes):** direct `ls -laZ`/`stat` of
   `/data/misc/keystore`, `/data/misc/gatekeeper`, `/data/drm`, `/data/mediadrm`, `/data/tee`,
   `/proc/misc` (tee entries), `/sys/class/tee`; verify no hidden `/system/lib`, `/vendor/lib/hw`
   or HAL files; check `init.svc.*` properties for absent HALs. Avoid reading credential stores
   even if present; listing only. `ls /dev` fails (`Permission denied` for directory read) so use
   explicit `/dev/tee0` paths.
4. **Static documentation only:** update hazard register (shared file — not edited in T19) with
   proposed entries for TA3 setkey state change and TA4 set/verify/change/clear/format; keep this
   finding linked from the topic index in a separate authorized change.

### 9.2 Hazards (do not bypass)

* **H9 — OP-TEE RPC starvation:** TA3/TA4 wrappers open fresh sessions and likely use TEE state/
  secure storage; an invoke that triggers an RPC without a running supplicant can block in
  `optee_handle_rpc` D-state; prior supplicant/start experiments coincided with a reboot. Any future
  TA3/TA4 probe must be backgrounded with timeout + logging and `ps` check, and only after hazard
  analysis/approval.
* **H13 — shared hardware coordination / live daemon races:** `dji_sys` (`init.svc.dji_sys=running`
  at query time) is the TA3 client for ADS-B; `dji_sec` is running and links `libsec_util`. TA3 cmd
  17 and TA4 state-changing commands could overwrite or race live daemon state; serialize device
  access and do not interleave with other agents.
* **New unregistered state-changing commands:** TA3 cmd 17 (`dji_aes_ccm_setkey`) can overwrite
  TA3 key state; TA4 cmds 1–5 (`set`, `verify`, `change`, `clear`, `format`) can change/clear/wipe
  passcode state or alter retry counters; `verify` may be an online guessing oracle. Do not invoke
  these live without an approved hazard entry, explicit scope (disposable unit/recovery path),
  and post-test state check.
* **Read-only-looking but state-unknown:** TA4 cmd 0 (`protect_status`) is a 256 B INOUT buffer
  query; TA3 cmds 18/19/20 are crypto operations whose state/key requirements are unverified. Treat
  all TA3/TA4 invokes as **no-go for T19 and until explicitly authorized**.
* **Credential sensitivity:** TA1 device identity/private key, `device.p12`, device secret and
  derived keys; TA3 ADS-B key/traffic material; TA4 passcode/verification state; and (if a hidden
  HAL exists) Android Keymaster attestation chains/device-bound keys and Widevine/DRM/CAS keys are
  all sensitive. Do not dump, log or publish secrets; redact raw oracle outputs.
* **Device-node/SELinux:** `/dev/tee0` is labeled `device:s0`, `0600 root:root`; `su` has generic
  `device:chr_file` allow and can open it (prior live proof). Public-login trustlets therefore rely
  only on that node permission plus TA-side state for protection; any `su` process with the client
  library or a raw TEEC helper can attempt sessions if the TA exists.

---

## 10. Limitations

* Single unit, single firmware (`0900`); static images from the archive tree
  `.../zv300-0900/{root,root_vendor}` correspond to `images/{system.img,vendor.img}`; live hashes
  match for the TEE client libs and TA1/TA2 containers.
* No live TEE invoke, no session opened, no supplicant started/stopped, no DUSS/DUML traffic; TA3/
  TA4 responsiveness and all state/credentials inside them are untested.
* TZOS/other partition images were not parsed; absence of TA3/TA4/Keymaster/Gatekeeper/DRM HALs is
  scoped to the archived `system`/`vendor` images and direct live paths checked.
* `/dev` directory readdir is SELinux-denied from `su`; direct-path `stat`/`ls` results are used.
* `service list` returned zero services despite `init.svc.servicemanager=running`; not diagnosed,
  so conclusions do not rely on it alone.
