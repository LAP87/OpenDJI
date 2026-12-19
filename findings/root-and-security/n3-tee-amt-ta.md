# N3 AMT Trustlet (TA) Attack Surface — Raw TEE Client, Command Map & Live Results

**Status:** ✅ live-verified on hardware (N3 `e3t_zv300`, fw `01.00.0900` "Ver.02", build
`PD1A.180720.031/29024` userdebug/test-keys, kernel `5.4.123-rt59`, 2026-12-18) · ⚠️ static RE of
pulled binaries · ❌ scoped negatives.

**Device / method:** N3 connected to Orange Pi 5 lab host; `adb root` shell (`u:r:su:s0`); custom
freestanding aarch64 raw-ioctl TEE client [`tools/root/tee_probe.c`](../../tools/root/tee_probe.c)
pushed to `/data/local/tmp/tee_probe`. Binaries pulled for static RE: `/system/bin/amt_test_cmd`,
`/system/lib64/libamt_util.so`, `/system/lib64/libteec.so`, `/vendor/ta/*.ta`,
`/factory_data/device.p12`. Limitation: single unit, single firmware; write commands
(`rpmb_key_inject`, `set_unrd`, `efuse`, `delete_flyctrl_filter`, `keyrepo_update_pack`) were
**not** executed live (destructive); their reachability is static + ret-code probed only.

---

## 1. Raw TEE access from the ADB root shell (new capability)

`/dev/tee0` is **openable `O_RDWR` from the `su:s0` adb root shell** even though `/dev` readdir is
SELinux-denied (open-by-name needs only directory search permission). The AMT trustlet
(TA UUID `e91c9402-64a0-470f-88e7-bf5d3c606b6a`) answers **every session with
`clnt_login = 0` (`TEE_IOCTL_LOGIN_PUBLIC`)** — no authentication at the client API layer; the only
gate is SELinux on the device node, which `su:s0` passes.

Device-specific protocol facts (verified against the on-device `/system/lib64/libteec.so`
disassembly, then confirmed live):

| Fact | Value |
|---|---|
| ioctl requests (kernel magic `0xa4`) | `VERSION=0x800ca400`, `SHM_ALLOC=0xc010a401`, `OPEN_SESSION=0x8010a402`, `INVOKE=0x8010a403`, `CLOSE_SESSION=0x8004a405`, `SHM_REGISTER=0xc018a409` |
| TA UUID in `open_session_arg.uuid` | wire bytes `e9 1c 94 02 64 a0 47 0f 88 e7 bf 5d 3c 60 6b 6a` (libteec field-wise byte-swaps the in-memory `TEEC_UUID` stored at `libamt_util.so` `.rodata 0x2580` = `02 94 1c e9 a0 64 0f 47 88 e7 bf 5d 3c 60 6b 6a`) |
| Session/invoke framing | TA **requires** `num_params = 4` with unused slots `ATTR_NONE`; open `buf_len = 184` (56+4·32), invoke `buf_len = 152` (24+4·32). With `num_params = 0/1` the TA rejects `OPEN_SESSION` with `ret=0xffff0006, origin=4` |
| Shared memory | **vendor kernel quirk:** `TEE_IOC_SHM_ALLOC` returns a **mappable file descriptor** as its ioctl return value (observed rc = 4, 5, 6 = next free fds); the shm id is written into the arg struct (1, 3, 5 per process). `mmap(NULL, size, PROT_RW, MAP_SHARED, rc_fd, 0)` yields the buffer. `SHM_REGISTER` (nr 9) always returns `EINVAL` (`gen_caps=1` = GP only, no `REG_MEM`); UBUF param attrs (8/9/10) return `EINVAL` at invoke |
| `VERSION` | `impl_id=1` (OPTEE), `impl_caps=1`, `gen_caps=1` |

Wrong parameter layouts are answered consistently with `ret=0xffff0006, origin=4` (TrustedApp), which
makes layout discovery empirical and safe (no crash observed across ~40 probe invocations).

## 2. TA command map (static RE of `libamt_util.so`, all `LOGIN_PUBLIC`)

Every exported wrapper opens the same TA with login 0. Command IDs extracted from each wrapper's
`TEEC_InvokeCommand` call:

| Cmd | Wrapper | Cmd | Wrapper |
|---|---|---|---|
| 1 | `amt_get_uuid` | 35 | `dji_upgrade_get_unrd` |
| 3 | `pro_state` | 48 | `cloud_get_device_secret` |
| 5 | `amt_get_nonce` | 54 | `dji_device_bind_get_security_sn` |
| 6 | `rpmb_key_inject` | 61 | `dji_generate_rpmb_clear_msg` |
| 7 | `dji_set_unrd` | 62 | `dji_verify_rpmb_clear_msg` |
| 8 | `dji_get_unrd` | 63 | `dji_generate_device_passwaord_flyctrl_mac` |
| 11 | `dji_export_secondary_key` | 64 | `dji_keyrepo_update_pack` |
| 12 | `amt_get_randombuffer` | 65 | `dji_keyrepo_read_pack_version` |
| 13 | `amt_get_derive_log_key` | 66 | `dji_keyrepo_read_key` |
| 14 | `dji_active_rpmb_set` | 67 | `dji_keyrepo_get_key_length` |
| 15 | `dji_active_rpmb_get` | 84 | `dji_rpmb_anti_msg` |
| 16 | `amt_get_derive_adsb_key` | 86 | `dji_save_flyctrl_filter` |
| 17 | `dji_upgrade_set_unrd` | 87 | `dji_get_flyctrl_filter` |
| 26 | `https_check_private_key` | 88 | `dji_delete_flyctrl_filter` |
| 32 | `sec_debug_state` | 97 | `lock_license_rpmb_verify` |
| 33 | `sec_debug_generate_internal_msg` | 111 | `amt_efuse_bit_rw` |
| 34 | `sec_debug_verify_internal_msg` | — | `efuse_pro` (ID not mapped) |

Previously documented: only `dji_upgrade_get_unrd` as "a pure TEE client" ([update-engine-repair.md](update-engine-repair.md) §2.2; its TA UUID was recorded as the raw in-memory bytes
`02941ce9-a064-0f47-...` — the canonical form is `e91c9402-64a0-470f-88e7-bf5d3c606b6a`, confirmed by
`/blackbox/system/teec.log`).

## 3. Live results (2026-12-18, N3 fw 0900)

| Cmd | Call | Result |
|---|---|---|
| 3 | `pro_state`, value out | `0xf2` (matches `amt_test_cmd` output) |
| 32 | `sec_debug_state`, value out | `0x0` (secure debug disabled) |
| 5 | `amt_get_nonce`, value out | `0x068573f9` |
| 1 | `amt_get_uuid`, 9-byte memref out | `01 14 68 34 36 59 38 41 50 00` (derived from `chip_sn=011468343659384150`) |
| 35 | `dji_upgrade_get_unrd("firmware.antirollback", 22)` | `ret=0`, value **`0xdc610000`** — magic `0xdc61` in high 16 bits (the exact `(val>>16)==0xdc61` check of [update-engine-repair.md](update-engine-repair.md) §2.2), **counter low 16 = `0x0000`**. Item `firmware.enforce` returns zeros (absent on this unit) |
| 87 | `dji_get_flyctrl_filter`, 1024-byte memref out | **`ret=0` with no `sec_debug_state` gate** — output empty on goggles (filter is drone-side) |
| 13 | `amt_get_derive_log_key`, 68-byte memref in (zeros) + memref out | `ret=0`, **32-byte key** `911d760cbb4043703e43e9979e9569620e2e6bb7339af7051b240536fa7667ce` |
| 16 | `amt_get_derive_adsb_key`, same layout | `ret=0`, **32-byte key** `dab08fd88527a5846945268cfc8414c5e11446f58c47a9cd359427b7f7faa946` |
| 15 | `dji_active_rpmb_get`, value in + memref out | `ret=0` (output zeros) |
| 65 | `dji_keyrepo_read_pack_version`, value out | `ret=0xffffffff` (no keyrepo pack loaded on this unit) |
| 8 | `dji_get_unrd("firmware.antirollback")` | `ret=0xffffffff` (different item space than cmd 35) |
| 67 | `dji_keyrepo_get_key_length(name, arg1)`, layout `(PARTIAL_INPUT name, VALUE_INPUT arg1, VALUE_OUTPUT len)` — names tried: `PRAK`, `TBIE`, `device`, `zv300`, `e3t` × arg1 0/1 | layout **accepted** (no `0xffff0006`), but `ret=0xffffffff` for all — **no keyrepo pack is provisioned on this unit** (same as cmd 65); key extraction needs a unit with a loaded pack (loaded via cmd 64 from an update image) |

Layouts not yet solved (all answered `ret=0xffff0006` to initial guesses, i.e. reachable but
parameter-sensitive): cmds 11, 21, 22, 33, 34, 48, 54, 61, 62, 66.

### 3.1 The flyctrl-filter gate is client-side only

`amt_test_cmd read_fc_filter`/`del_fc_filter` gate on `pro_state()==0xf2 && sec_debug_state()!=0`
(wrapper logic in `amt_test_cmd`/`libamt_util.so`). The **TA itself does not enforce this gate**:
cmd 87 returned `ret=0` from the raw client with `sec_debug_state=0`. On a drone/air unit the same
raw call pattern reaches `dji_get_flyctrl_filter` (87) and `dji_delete_flyctrl_filter` (88) directly.
Cmd 88 was **not** executed live (destructive); reachability is static + the cmd-87 ret-code evidence.

### 3.2 The TA is a key-derivation oracle

Cmds 13/16 derive 32-byte keys from caller-supplied input plus device-secret material inside the TA.
No master-key extraction is needed to obtain working derivative keys; e.g. log decryption material
can be derived for any captured log header (compare the G3 log-encryption notes in the archive).
The derived values above are for an all-zero 68-byte input and are device-specific.

### 3.3 Cmd 61/62 — RPMB-clear message chain LIVE (2026-12-19)

The RPMB-clear message flow is reachable raw and **works** with the exact wrapper contract
(static RE of `libamt_util.so` @ `d430`/`d5e0` + the real caller in `libdji_secure.so`
`sec_cmd_comm_rpmb_clear_event_handler` @ `0x2ad58`):

- **Cmd 61 `dji_generate_rpmb_clear_msg`**: paramTypes `0xe1` → p0 = VALUE_INPUT
  {a = fourcc **`CBPR` = `0x52504243`** (rodata qword @ `libamt_util.so` `0x26b0`; an earlier
  `CBRR`/`0x52524243` guess was wrong), b = 0}, p1 = registered MEMREF_OUTPUT with
  **size exactly `0x68` (104)** — the size the real caller passes (`mov w1, #0x68` @ `0x2ad5c`).
  Every other size tried returns `0xffff0006` (BAD_PARAMETERS); the often-quoted "0x20–0x1000 swept" range was **not archived** (no saved log) — treat the exact tested boundary as unverified.
- **Live result**: `ret=0` and a **deterministic** 104-byte message (two runs byte-identical).
  Structure (2026-12-19; device serial, chip SN and MAC **redacted** — the message is replayable
  verbatim, so the raw bytes are not reproduced here; raw values are preserved in the lab archive
  `~/goggles-backup/n3-oracles-20261219/`):

  | Offset | Content |
  |---|---|
  | 0–3 | `05 00 64 00` — header (version 5, payload length 0x64 = 100 = 104−4) |
  | 4–6 | `01 01 09` — type/flag fields |
  | 7–15 | chip SN as 9 raw bytes (hex-pair encoding of `chip_sn`; same derivation as cmd 1 `amt_get_uuid`) — value redacted, raw bytes in `~/goggles-backup/n3-oracles-20261219/` |
  | 16–38 | zero padding |
  | 39 | `0e` — serial length (14) |
  | 40–53 | device serial ASCII, 14 bytes — redacted (raw value in `~/goggles-backup/n3-oracles-20261219/`) |
  | 54–71 | zero padding |
  | 72–103 | 32-byte MAC — redacted (raw value in `~/goggles-backup/n3-oracles-20261219/`) |

  Full hex: **redacted** (104 bytes total; layout per the table above — header `05 00 64 00`,
  type/flags `01 01 09`, 9-byte chip-SN field, 14-byte serial field, 32-byte MAC). Raw value
  preserved in `~/goggles-backup/n3-oracles-20261219/`.

  The message is **byte-identical across runs** (no nonce/counter) — the clear-request is
  replayable verbatim; the MAC key stays inside the TA.
- **Cmd 62 `dji_verify_rpmb_clear_msg`**: paramTypes `0x2d` → p0 = registered MEMREF_INPUT (msg),
  p1 = VALUE_OUTPUT (result written to `value.a`). The real caller verifies a **`0xb9`-byte peer
  response** (`cmp w1, #0xb9` in the same handler). Feeding our own 0x68-byte request returns
  `0xffff0006`; padded to 0xb9 the TA gets as far as writing `0xffff0007` into `value.a`
  (return code `0xffff0007`; the format/MAC-stage interpretation is a **hypothesis**) — whether the oracle distinguishes message stages is unproven, but forging a
  valid peer response requires the MAC key, which stays inside the TA.
- Flow context (static): `dji_sec` drives this via DUSS `sec_cmd_comm_rpmb_clear_*` handlers —
  generate request → send to peer → verify response → "update anti-rollback value"
  (item `firmware.antirollback`). See
  [n3-property-gated-daemons.md](n3-property-gated-daemons.md) for the daemon reachability.

## 4. `amt_test_cmd` — full CLI (archive knew only `rpmb_rw`)

Disassembly of `/system/bin/amt_test_cmd` (aarch64, stripped) shows a 7-command `strcmp` dispatch:

| argv[1] | Action |
|---|---|
| `efuse` | `efuse_pro()` (eFuse programming via TA) |
| `rpmb` | `rpmb_key_inject()` — **RPMB key injection** (TA cmd 6), prints `rpmb key inject` + retcode |
| `rpmb_rw <iter>` | loop: `dji_upgrade_get_unrd("firmware.enforce",16,&a,&len)`; if `len==4` increment `a` and `dji_upgrade_set_unrd(...)` — **increments the unrd counter once per iteration** (default 1000) |
| `pro` | `pro_state() & ~1 == 0xf0` check |
| `read_fc_filter` | gated (see §3.1) → `dji_get_flyctrl_filter(1024)` |
| `del_fc_filter` | gated → `dji_delete_flyctrl_filter(1024)` |
| `rtk_beidou` | `amt_efuse_bit_rw(1, 0x7fe)` — **eFuse bit write** |

The archive (`DJI-GOGGLE-N3-ADB-ROOT-SHELL-APP/docs/RADIO-PROBE.md`) recorded only
"`amt_test_cmd` only supports `rpmb_rw <iter>`"; the other six commands were not mapped.

## 5. `sec_debug_state()` wrapper fallback (static, new)

`libamt_util.so` `sec_debug_state` @ `0x6350`: when `TEEC_InvokeCommand` **fails**, it runs
`system("cat /proc/cmdline | busybox grep mp_state=engineering")` and, on success, reports
secure-debug state = 1. On this unit the TEE path succeeds and returns the real value `0`, so the
fallback does not trigger; it matters on units where the TA call fails (e.g. unprovisioned factory
units). Related: [ap-entry-surfaces.md](ap-entry-surfaces.md) row 126 lists `sec_debug_state` as
"no runtime host path" — `amt_test_cmd read_fc_filter`/`del_fc_filter` are runtime host paths that
consume it.

## 6. Scoped negative: kernel-cmdline override via bind mount

`mount --bind /data/local/tmp/fake_cmdline /proc/cmdline` (with `mp_state=engineering` /
`androidboot.secure_debug=1` substituted) from the `su:s0` shell fails with `EACCES` (SELinux).
The documented "no host-settable path" for `mp_state` ([ap-entry-surfaces.md](ap-entry-surfaces.md)
row 124) **holds for this vector from `su:s0`** on N3 fw 0900. (The old FPV-platform margerine
 exploit used a cmdline remount on `*150` hardware; that technique does not transfer.)

## 7. Readable secure material (new)

- **`/vendor/ta/`** is readable from `su:s0`: `e91c9402-64a0-470f-88e7bf5d3c606b6a.ta` (284 384 B,
  the AMT TA) and `09db16c0-873b-4fed-b87ea5d2b86293a2.ta` (203 296 B, second TA). Both are `IM*H`
  v2 containers (`auth_key=PRAK`, `enc_key=TBIE`, name `teeta`, type `TZTA`, payload at file offset
  608). **All six public TBIE keys (2018-07 … 2021-08) fail to decrypt them** — private/rotated key,
  same outcome as the O4 pro dsp/l1c containers. `/blackbox/system/teec.log` shows the boot-time
  load attempt failing (`TEES:try_load_secure_module:148: buf size error to read ta
  /vendor/ta/<uuid>.ta`) for both TAs plus `rpmb_dev_type is UFS? : 0` (eMMC RPMB); the TA still
  answers sessions, so it is embedded in the TZOS image rather than loaded from `/vendor/ta`.
- **`/factory_data/`** is readable from `su:s0`: `device.p12` (2 479 B, PKCS#12, MAC sha1 —
  password-protected; empty password fails MAC verify), `board_id.txt` = `8EJXMBD0A108SP`,
  `device_id.txt` = `8HAXMBF00136JX` (both match the kernel cmdline `board_sn`/`production_sn`).
  `libamt_util.so` references `/factory_data/device.p12` and `/tmp/device.der` (certificate extract
  path used by the keyrepo/crypto helpers).

## 8. Tool

[`tools/root/tee_probe.c`](../../tools/root/tee_probe.c) — freestanding aarch64 raw-ioctl TEE
client (no libc, same build pattern as `sdr/pigeon_dmi_cmd.c`). Usage:
`tee_probe <cmd_hex> [v1:AA:BB|v2|v3:AA:BB|m5:OFF:LEN|m6:OFF:LEN|m7:OFF:LEN|h:OFF:HEX|s:OFF:TEXT|d:OFF:LEN]`
(offsets/lengths/cmd in hex; up to 4 params; preloads and dumps the shared buffer). Read-only by
construction for the commands listed in §3; write commands exist in the TA map (§2) and are marked
destructive.

## 9. Open questions / next steps

1. Solve parameter layouts for cmds 33/34 (secure-debug message generate/verify — the secure-debug
   enable flow), 61/62 (RPMB-clear message generate/verify — the anti-rollback reset protocol),
   66/67 (keyrepo read key / key length — key extraction), 11 (export secondary key), 48 (cloud
   device secret).
2. Test cmd 87/88 against a **paired drone/air unit** (the filter is drone-side; goggles return
   empty). Cmd 88 live test only on a disposable unit.
3. Determine whether `dji_upgrade_set_unrd` (17) accepts counter writes on this unit (anti-rollback
   manipulation) — **not attempted**; would affect downgrade protection.
4. Password recovery for `/factory_data/device.p12` (factory default candidates, or extraction via
   the `/tmp/device.der` runtime path).
5. Second TA `09db16c0-873b-4fed-b87ea5d2b86293a2`: map its client library and command surface.
