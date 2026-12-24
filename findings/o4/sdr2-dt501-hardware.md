# SDR Transmission 2 (`DT501` RX) — hardware, USB, DUML and Sparrow2 modem

[O4 research](README.md) · [All findings](../README.md) · [Sparrow2 architecture](../sdr/sparrow2-architecture.md) · [O4 TDD and baseband](o4-tdd-and-baseband.md)

**Scope:** Measurements and static analysis of a retail DJI SDR Transmission 2 receiver (`DT501` RX, platform `eagle4_dt501`, fw `01.03.06.03` / internal `10.00.03.58` / build `35728`, active slot 2), observed 2026-12-23 and 2026-12-24. This device uses the **Eagle4** (`e4_dt501`) host platform — distinct from the O4 Air Unit (`e3t_za530`) and distinct from the separate [camera-control AOA case study](https://github.com/LAP87/OpenDJI/blob/7c8c744/findings/o4/sdr-transmission-2.md). Do not extrapolate unverified claims to TX units or other firmware builds.

---

## 1. Device, OS and storage identity

**LIVE** (captured on `eagle4_dt501` build `35728`, 2026-12-23):

| Item | Value |
|---|---|
| Platform | `eagle4_dt501` (`Android NATIVE on e4_dt501`) |
| Role / cmdline | `type=rx`, `sdr_path=/etc/s2_fastboot_rx.json` |
| OS | Android 9 (`PD1A.180720.031`), `userdebug`/`test-keys`, `ro.debuggable=1`, `ro.secure=1` |
| Firmware | external `01.03.06.03`, internal `ro.dji.build.version = 10.00.03.58`, build `35728` |
| Kernel | `5.4.123-rt59-g729441062ff6-ab35728` (Aug 19 2026), aarch64 |
| Memory | 2 GiB RAM (`1,144,296 KiB` available, `930,844 KiB` reserved) |
| Storage | 7.6 GiB eMMC, 23 partitions, `dm-0` 520 MB verity |
| Active slot | slot 2 (`ro.boot.slot_suffix=2`, `vendor_2.img` active; `vendor.img` is inactive slot A) |
| Verity | `ro.boot.verity=1`, `veritymode=enforcing` on `/system` |
| Userland services | `dji_sdrs_agent`, `dji_wlm` / `libwlm.so`, `dji_amt`, `amt_test_cmd`, `dji_mb_ctrl`, `dji_sys`, `dji_network`, `dji_blackbox`, `dji_upgrade`, `dji_media_server`, `dji_display`, `dt501_rx_gui`; `dji_gfsk_agent` absent |

### SELinux and `/dev/mem` posture

- **LIVE:** Enforcing from `/vendor/etc/selinux/precompiled_sepolicy` (`enforcing=1 old_enforcing=0` in kmsg). Raw CIL policy sources ship under `/system/etc/selinux` (`plat_sepolicy.cil`) and `/vendor/etc/selinux` (`mapping_28.0.cil`, `plat_pub_versioned.cil`, `vendor_sepolicy.cil`).
- **LIVE:** Kernel logs auto-rotate into `/blackbox/system/flight*.kmsg.log`, readable as root even when `dmesg` is denied by policy.
- **LIVE:** `/dev/mem` behaves as `STRICT_DEVMEM` on build `35728`: only non-reserved RAM windows (`0x80000000..0x80a00000` and `0xa0000000+`) are readable. Reserved banks — including the kernel image (not at `0x80080000`) — refuse reads, so `/dev/mem` kernel-memory inspection and enforcing-byte patching paths used on G3/O4 do not transfer to this build.
- **LIVE:** Kernel module signature enforcement is active (`sig_enforce=Y` at `/sys/module/module/parameters/sig_enforce`).

#### Domain boundaries (`STATIC` from raw CIL, confirmed `LIVE` where noted)

| Domain | Key allowed / denied surfaces |
|---|---|
| **`u:r:su:s0`** | **Capabilities:** `chown`, `dac_override`, `fowner`, `fsetid`, `setuid`, `sys_admin`, `sys_nice`, `sys_ptrace`, `sys_rawio`, `sys_resource`, `sys_time` (**no `sys_module`**). **Allowed:** `system_data_file` rw/create (`file`, `dir`, `fifo_file`) on `/data`, `/factory_data`, `/blackbox`, `/cali`; `labeledfs` remount; `ctl_default_prop`, `system_prop`, `ffs_prop`, `debug_prop` property sets; `execute_no_trans` on `system_file`, `shell_exec`, `toolbox_exec`, `sel_exec_type`. **Denied while enforcing:** `/sys/fs/selinux/*` (`getenforce` returns `EACCES`/`Permission denied`), `dmesg` (`klogctl`), `logcat`, DJI daemon `/proc/<pid>` entries (`ps -A` and `pidof` cannot see DJI services even when `init.svc.*` reports them running), `/dev/ttyS3` `ioctl`, `/dev/mem` (`kmem_device`), `/tmp` writes, `ln_file create`, `ctl_start_prop`, `security_prop` (`selinux.reload_policy`), and `setenforce`. |
| **Writable-FS execute neverallow** | `base_typeattr_314` (`sel_domain` plus execute violators) is neverallowed `execute` on `rootfs`, `tmpfs`, `unlabeled`, `system_data_file`, and `cache_file` files/chr_files; files planted in `/data`, `/factory_data`, or `/tmp` cannot be executed directly by `sel_*` domains. |
| **`sel_domain`** (`sel_amt`, `sel_sec`, `sel_services`, `sel_squashfs`, `sel_upgrade`, `hbl_camera_service`, `hbl_camera_upgrade`, `start_sel_system`) | **Capabilities:** all except `setfcap` (includes `sys_module`, `sys_admin`, `sys_rawio`, `sys_boot`); `system_file system module_load`; `system_file` rw/`execute_no_trans`; `system_data_file` rw (no execute); `fs_type`/`labeledfs` mount/remount/unmount. `dji_blackbox` runs as `u:r:sel_services:s0` (unlike O4 Air Unit build `29696`, where it runs as plain `root`). `sel_services` has `usermodehelper` file rw (including `/proc/sys/kernel/core_pattern`) and **read-only** `selinuxfs` (no write, no `security setenforce`). |
| **`u:r:kernel:s0`** | Has `security setenforce` and `selinuxfs` rw, plus `toolbox_exec`/`system_file`/`e2fs_exec`/`fsck_exec` execute (`no_trans`). **Denied:** `proc` file read (`append lock map open write` only), so libselinux-linked commands such as `toybox setenforce`/`getenforce` fail in `kernel` domain; `shell_exec` and `busybox_exec` lack required perms. |

#### Runtime permissive path (`LIVE`, 2026-12-24)

`/dev/mem` cannot reach `selinux_state` on this build, so the runtime-permissive toggle uses a stock code path from `su:s0` instead of a kernel-memory patch. `getenforce` reports `Permissive` afterward; the change is kernel state and reverts on reboot.

**STATIC** from raw CIL and the extracted `dji_blackbox` binary, **LIVE** on build `35728`:

1. **Plant files as `su`:** `/factory_data/camera/*` (`system_data_file`, mode `0644`, no execute needed) holds the sourced payload and a one-byte file containing `0`. A FIFO is created under `/blackbox/system/data_flow_folder/esc1/`; its filename is the shell payload. A `/` cannot appear in a filename, so the name constructs the path at runtime with `$(pwd)` and `${S:0:1}` (mksh builtins; verified with `env -i`).
2. **Trigger the scan:** `setprop ctl.restart dji_blackbox_v2` succeeds for `su` through `ctl_default_prop`; AOSP 9's legacy `ctl.<service>` check hits that rule. `dji_blackbox_v2` (`/system/bin/dji_blackbox -v 2`, `user root`, `disabled`, `class core`) is `sel_services_exec`, so it runs as `u:r:sel_services:s0`.
3. **Scan → `remove_dir` → `system()`:** `stat_dir_manager_task_entry` walks `/blackbox/system/data_flow_folder` once; any directory not matching `^flight\d{4}$` goes to `bb_misc_remove_dir()`. The FIFO is neither directory nor regular file, so `remove_dir()` returns `-1` with `unknow file type!`; the parent falls back to `snprintf("rm -rf %s", child)` + `system()`, which bionic runs as `/system/bin/sh -c` in `sel_services` (no typetransition; `shell_exec` `execute_no_trans`). The payload runs twice per restart and is idempotent; a later tar housekeeping pass compresses the directory to `<dir>.tar.gz`.
4. **`sel_services` writes `core_pattern`:** `/proc/sys/kernel/core_pattern` is genfs-labelled `usermodehelper`; `sel_services` has file read/write/open/append on it. The payload snapshots the stock value, then writes `|/system/bin/toybox dd if=<zero file> of=/sys/fs/selinux/enforce`.
5. **Crash → kernel usermodehelper:** `su` runs `sh -c 'kill -11 $$'`; `do_coredump()` splits the pipe pattern on whitespace (no shell) and execs the helper with the `kernel` initial SID (`u:r:kernel:s0`). `kernel` has `toolbox_exec` and `system_file` execute and `selinuxfs` read/write; `toybox dd` avoids libselinux, writes `0` to `enforce`, and `security_setenforce(0)` passes `allow kernel self (security (setenforce …))`.
6. **Restore:** the stock value embeds the running flight number (`/blackbox/system/coredump/flight%04d.core.%n.%p.%e.%i.%tS`), so it is snapshotted before overwriting. While permissive, `su` restores the snapshot to `core_pattern` and writes `1` to `/sys/fs/selinux/enforce`; afterwards `getenforce` is denied again. Planted files and `<dir>.tar.gz` are removed.

- **Harmless self-test (`LIVE`):** the same chain with `|/system/bin/toybox cp /sys/fs/selinux/enforce <out>` creates `<out>` containing `1`, proving `kernel`-domain helper execution and selinuxfs read, then restores `core_pattern` and leaves the unit enforcing.
- **Why `toybox dd`/`cp` and not `toybox setenforce`:** the `kernel` domain has only `proc file (append lock map open write)`, no read, so libselinux-based commands fail when locating selinuxfs through `/proc/filesystems`/`/proc/mounts`.
- **State changes:** device-side writes are limited to `/factory_data/camera/*`, the temporary FIFO directory under `/blackbox/system/data_flow_folder` (both removed afterward), and the kernel knobs `core_pattern` and `selinux/enforce` (both revert on reboot). No `/system` or `/vendor` write, remount, or reboot.
- **Scope:** verified on DT501 RX build `35728` only. The chain requires the `allow kernel toolbox_exec`, `allow sel_services usermodehelper`, and `dji_blackbox` `remove_dir` fallback; other builds and units are untested.
- **Unreachable alternatives (`STATIC`):** the `dji_amt` `task_start` → `popen` → `source /factory_data/camera/...` chain is policy-valid but unreachable from `su` (no `unix_stream_socket connectto` to any `sel_*` domain, `/tmp` is not writable for `dji_mb_ctrl`'s lock file); executing a planted file as `sel_*` from `/data`, `/factory_data` or `/tmp` is neverallowed; `su` has no `sys_module` (`init_module` `EPERM` regardless of SELinux) and `sig_enforce=Y`, so the module route is closed; the only `su` domain transition is `su → crash_dump`.

---

## 2. USB compositions, OTG behavior and DUML surface

### USB compositions and stock UVC mode

| Mode | VID:PID | Config string | Notes |
|---|---|---|---|
| Stock (device → processor) | `2ca3:0020` | `rndis,empty_storage,bulk` | `iProduct`: `DJISDR-<serial>`, `iSerial`: `123456789ABCDEF` (shared factory default) |
| Stock (device → PC) | `2ca3:0020` | `rndis,mass_storage,bulk` | DUML bulk pipe on interface 4 (`EP 0x04` OUT / `0x85` IN) |
| UVC webcam (touchscreen setting) | `2ca3:0023` | `uvc,uac1,adb` | UVC + UAC1 + ADB, **no bulk interfaces** |

- **LIVE:** In stock mode on a desktop USB host, `dji_sys`'s `plt_otg` state machine cycles every ~5 s between `otg_mode 0x00` (`rndis,empty_storage,bulk`) and `otg_mode 0x02` (`rndis,mass_storage,bulk`). Selecting UVC mode stops the cycling.

### Stock ADB activation (touchscreen UVC mode)

**LIVE + STATIC** (build `35728`, 2026-12-23):

1. Power on the activated SDR 2 in **RX** mode and connect USB-C to the host.
2. On the touchscreen: **Settings → USB mode → UVC / webcam** (`DeviceBasementUSBSetStatus_set_func 2`).
3. Within ~0.5 s the device re-enumerates from `2ca3:0020` to **`2ca3:0023`** (`uvc,uac1,adb`, no bulk/DUML interfaces).
4. On the host:
   - `adb devices -l` reports `123456789ABCDEF  device ... product:eagle4_dt501 model:Android_NATIVE_on_e4_dt501`
   - `adb shell id` reports **`uid=0(root) gid=0(root) ... context=u:r:su:s0`**

How it works (**STATIC** from `system.img` + **LIVE** from `system.log.1`):

- `/system/etc/init/init.eagle4.usb.rc` defines `service adbd /system/bin/adbd --root_seclabel=u:r:su:s0` (`disabled`) and, on `property:sys.usb.config=uvc,uac1,adb`, runs `start adbd`, `wait /dev/usb-ffs/adb/ep2 5`, links `uvc.usb0` + `uac1.0` + `ffs.adb`, sets `idProduct 0x0023`, and binds UDC `c400000.usb`.
- `dt501_rx_gui` (`gui_request_set_dt501_usb_mode(2|3)`) sets `sys.usb.config=none` then `sys.usb.config=uvc,uac1,adb` directly without checking `secure_debug`, `ro.debuggable`, or `persist.*`.
- Switching back to mode `1` returns control to `dji_sys`, whose `plat_usb_sm_init` sets `adb_flag=0` on production units (`mp_state=production` and `androidboot.secure_debug=0`), so `dji_sys`'s table (`rndis,empty_storage,bulk`, `rndis,mass_storage,bulk`, `uvc,uac1`) stops `adbd`.
- `persist.sys.usb.config=adb` (from `/system/etc/prop.default`) and `/tmp/debugger_connected` have no consumers in `system.img` or `vendor.img` on this build.
- `init.eagle4.usb.rc` also defines a `rndis,mass_storage,bulk,acm,adb` trigger (PID `0x0020`, `ffs.bulk` + `bulk1` + `bulk4–6` + `ffs.adb` + `start adbd`), though `dt501_rx_gui` only exposes `uvc,uac1,adb`.
- `dt501_rx_gui` persists the selection with `pm_write_data("UsbMode", 4)` and reads it back at GUI start (`pm_read_data("UsbMode")`), resetting to `1` only when the param-manager `LastDeviceType` differs. `req_0x063a_callback` re-applies `saved_mode ∈ {1,2}` on the first USB plug after boot (`status < 0xF0`). **HYPOTHESIS (untested):** reboot persistence across a power cycle; `ro.boottime.adbd` on the captured session shows `adbd` started ~119 s into boot, after the touchscreen selection, not at init.
- **Trade-off:** the GUI's `uvc,uac1,adb` composition has no DUML bulk interface. Because `su` holds `system_prop` and may set `sys.usb.config`, the `rndis,mass_storage,bulk,acm,adb` rc trigger can be requested from the shell (`setprop sys.usb.config rndis,mass_storage,bulk,acm,adb`) to combine DUML and ADB; **HYPOTHESIS (untested)** — `dji_sys`'s `plt_otg` state machine may override it.
- `dji_sys`'s state machine can be disabled via `persist.sys.usb_sm=0`; the whitelisted `persist.sys.usb_sm_prop` default is `rndis,empty_storage,bulk,adb` and is unset on this unit. `plat_sm_gui` indexes `table[gui_mode*2 + adb_flag]`, where `adb_flag` is evaluated once at init from `mp_state`/`androidboot.secure_debug`, so the GUI bypass does not depend on it.

### Air-side DUML surface

**LIVE** (build `35728`, interface 4, `EP 0x04`/`0x85`):

- Broadcasts a 1 Hz `DT501` version beacon: `src=0x48` (`ve_air:2`) → `dst=0x2a`, `cmd_set=0x00`, `cmd_id=0x81`.
- `00/01` host responses observed:
  - `0x00`, `0x28`, `0x48`, `0xe0`: `"DT501 AC Ver.02"`
  - `0x1f`: `"DT501 AC Ver.A"`
  - `0x09`, `0x29`: `"dt501_tx uav"` (reported even while booted with `type=rx`)
  - Also answering: `0x08`, `0x4b`, `0x68`, `0x88`
- Goggles-style `07/64` personality switch to `0x1B` is **absent** (air-side addressing, matching the O4 Air Unit).
- Pre-activation `dji_blackbox` `19/31` requests to `dst=0x1D` returned `0xe8` immediately for every string (including control strings and separators), indicating the export sink did not execute pre-activation on this build (`0xd6` returned only for non-`0x02` protocol bytes).

---

## 3. Sparrow2 (`C5`) modem integration and LK console

**LIVE** (build `35728`, verified via `dji.json` `sdrs_agent_service.configuration` and live modem bring-up, 2026-12-24):

| Item | Value on SDR 2 (`DT501`) |
|---|---|
| Console UART | **`/dev/ttyS3`** @ `921600` 8N1 (`sdrs_log.channel.uart_log_in`) |
| Console RX | **Interactive** (`help`, `dw`, etc. — unlike O4 Air Unit's output-only `/dev/ttyS5`) |
| Reset pin | **`gpio84`** (group 2 index 20, active low) |
| RF power pin | `rf_power_ctrl_pin` = **`gpio6`** (high; no rail cycle needed) |
| USB switch pin | `usb_switch_pin` = **`gpio113`**, must be set to **`0` ("S2 UAV")** before pulsing reset |
| BootROM USB | `2ca3:0040` on **USB bus 1** (`/sys/bus/usb/devices/1-1`) |
| LK fastboot USB | `18d1:d00d` on **USB bus 1** (`brload -B 1` and `fastboot -B 1` required) |
| Booted AP USB | `2ca3:1020` on bus 2 (`2-1`, SuperSpeed) |
| LK build | **`P8J7L_LOCAL`**, Aug 19 2026 15:42:26, target `SPARROW2_DT501` |

Operational notes (**LIVE**):

- Pulsing `gpio84` alone disconnects the modem without enumerating BootROM `2ca3:0040`; `gpio113` must be set to `0` first (matching `dji_sdrs_agent`'s own startup sequence).
- Running `brload` or `fastboot` without `-B 1` searches hub 0 and fails to open the device.
- `su:s0` receives `avc denied ioctl` on `/dev/ttyS3` while SELinux is enforcing.
- Restoring stock modem operation uses `start dji_sdrs_agent`, which re-enumerates `2ca3:1020`.

### Modem bring-up, console dump and plaintext verification (`LIVE`, 2026-12-24)

With SELinux permissive (required for `su` to `ioctl` `/dev/ttyS3`), the C5 was reset into stock LK, its console was used to `dw` RAM, and the unit was restored with `start dji_sdrs_agent` (`2ca3:1020`, agent `running`). Runtime-only: no partition write and no reboot.

Procedure (**LIVE**):

1. Stop `dji_sdrs_agent`; set `rf_power_ctrl_pin` `gpio6` high and `usb_switch_pin` `gpio113` low; pulse reset `gpio84` low for 100 ms; wait for BootROM `2ca3:0040` on bus 1; run `brload <image> -B 1`.
2. Replay the flash list with `modem-pub_key bootarea.img` first (populates the LK KEK slots), then `dsp → l1c → cp → scp`, then the corrupt `ap` probe, issuing `dw <addr> <len>` on `/dev/ttyS3` after each flash. End with `start dji_sdrs_agent`.
3. The corrupt `ap` probe is a copy of the unit's `dt501_rx/ap.img` with file byte `0x10260 ^= 0xa5` (payload offset `0x10000` from chunk start `0x400`). **Do not flash a stock valid `ap.img`:** the LK decrypts and chain-loads it, ending the console. Dumping the planted `ap` probe returned the slot A plaintext with 0 diffs after correcting the planted byte (word sum `0xce1619b0`), confirming the KEK/decryption path.
4. The `/dev/ttyS3` capture (5,969,133 B) decoded 9/9 dumps with zero gaps.

Dump vs offline KEK plaintext (**LIVE + STATIC**):

| Dump | Address / size | Result vs offline plaintext |
|---|---|---|
| LK | `0x61100000` / `0x16430` | LK image, contains the populated KEK table |
| `dsp` | `0x73200000` / `0x3f6c0` | live slot B: **0 diffs** |
| `l1c` `BLLK` | `0x71000000` / `0x48ba8` | live slot B: **0 diffs** |
| `l1c` `L1C2` | `0x73018000` / `0x59480` | live slot B: **0 diffs** |
| `cp` `BLLK` | `0x70000000` / `0x6d060` | live slot B: **0 diffs** |
| `cp` `CP2` | `0x733ca000` / `0xa0fc` | 1,942 B runtime-initialised after CP kick |
| `scp` | `0x62000000` / `0x94e4` | 71 B runtime-modified (vectors) after SCP kick |
| `BLFA` anchor | `0x57000` / `0x80` | anchor chunk |
| slot A `ap` (corrupt list copy) | `0x400` / `0x59db8` | **0 diffs** after the planted byte, word sum `0xce1619b0` |

The offline KEK-decrypted slot B plaintext is authoritative (every container's `plain_cksum` passes); console dumps match it byte-for-byte wherever the kicked core has not written runtime state.

### KEK slot table (`LIVE`)

After `modem-pub_key bootarea.img`, LK RAM `0x61100000..0x61116430` (91,184 B) holds the populated table:

| Record | Address | Key id / name |
|---|---|---|
| 0 | `0x61115bf0` | `TBIE` (`IMAGE ENC KEY`) |
| 1 | `0x61115c08` | `TKIE` (`IMAGE ENC KEY V2`) |
| 2 | `0x61115c20` | `FCIE` (`IMAGE ENC KEY V2`) |
| End/count | `0x61115c38` | word `3` |

Layout is `<16 B key><4 CC id><u32 name ptr>`, stride 24. All three 16-byte keys are non-zero and per-unit; the table address differs from G3 (`0x61114a18`) and O4 Air Unit (`0x611149a8`). No key bytes or key-table hashes are published here.

---

## 4. Modem firmware inventory and slot A/B differences

**LIVE + STATIC** (`/vendor/modem_firmware/sparrow2/`, build `35728`):

The RX unit's `s2_fastboot_rx.json` loads `dt501_rx/{ap,cp,dsp,l1c}.img`, top-level `scp.img`, `bootarea.img`, and the `SDRH` blobs from `/cali/sdr/nvram/`. Both `dt501_rx/` and `dt501_tx/` sets reside in `/vendor/modem_firmware/sparrow2/`.

### `IM*H` v2 container layout and `plain_cksum` (slot B active vs slot A inactive)

Even though both eMMC slots carry build `35728`, **slot A (`vendor.img`) and slot B (`vendor_2.img`) contain distinct modem builds**. In slot B, top-level `{ap,cp,dsp,l1c}.img` are byte-identical to `dt501_rx/`; in slot A, they match `dt501_tx/`. `scp.img` matches `dt501_rx/scp.img` in both slots.

| Container | Size (B) | Chunks (`load_addr / size`) | Slot B `dt501_rx` `plain_cksum` | Slot B `dt501_tx` `plain_cksum` | Slot A `dt501_rx` / `dt501_tx` `plain_cksum` |
|---|---:|---|---|---|---|
| `ap.img` (rx / tx) | 368,672 / 379,872 | `BLLK @ 0x400 / 0x59db8` (rx), `0x5c96c` (tx) | `0xd41225b6` | `0xe901575d` | `0xce1619b0` / `0xdbfb4a5b` |
| `cp.img` | 488,416 | `BLLK @ 0x70000000 / 0x6d060`, `CP2 @ 0x733ca000 / 0xa0fc` | `0x00bf51e3` | `0x8d06422c` | `0x6e0891d0` / `0xc05d0a26` |
| `l1c.img` (rx / tx) | 664,256 / 714,368 | `BLLK @ 0x71000000 / 0x48ba8`, `L1C2 @ 0x73018000 / 0x59480` (rx); `0x4df40` + `0x604bc` (tx) | `0xb540f4d6` | `0xa8770e1e` | `0xb03de4c8` / `0xa26ffe16` |
| `dsp.img` | 260,384 | `BLLK @ 0x73200000 / 0x3f6c0` | `0x274a3a1a` | `0x274a3a1a` | `0x274a3a16` / `0x274a3a16` |
| `scp.img` | 38,752 | `BLM0 @ 0x62000000 / 0x94e4` | `0x4c8a41ac` | `0x4c8a41ac` | `0x4c8a41ac` / `0x4c8a41ac` |
| `bootarea.img` | 131,072 | `0x400` wrapper + `IM*H` `bootloader`: `BLLK @ 0x61100000 / 0x16430`, `BLFA @ 0x57000 / 0x80` | — | — | `0x523d8a66` |

### Plaintext `SDRH` blobs

| File | Size (B) | Magic |
|---|---:|---|
| `amt.bin` | 428,128 | `SDRH` |
| `pwr.bin` | 123,248 | `SDRH` |
| `ipc.bin` | 816 | `SDRH` |
| `cp_nvram.bin` | 1,120 | `SDRH` |
| `rf_nvram.bin` | 10,336 | `SDRH` |
| `share_info.bin` | 80 | `SDRH` |

### Container key scope

**LIVE:** All `IM*H` v2 containers use `TBIE`/`TKIE`/`FCIE` key records populated in LK RAM only after `modem-pub_key bootarea.img`. Key material is **per-unit**: G3 (`zv902`) and O4 Air Unit (`za530`) keys both fail `plain_cksum` on DT501 containers. The unit's own populated table decrypts all 10 active-slot (slot B) `dt501_rx`/`dt501_tx` containers and all 10 extracted slot A containers; every container passes `plain_cksum`. No per-unit keys or key-table hashes are published here.

### Related

- [O4 Air Unit (`ZA530_LITE`) hardware](o4-air-unit-hardware.md)
- [O4 TDD protocol, baseband tables and cross-device matrix](o4-tdd-and-baseband.md)
- [Sparrow2 architecture](../sdr/sparrow2-architecture.md)
