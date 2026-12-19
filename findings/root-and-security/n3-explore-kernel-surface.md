# N3 Kernel and Driver Surface from `su:s0` — Inventory and Read-Only Survey

**Status:** read-only inventory complete; **no device opens/ioctls, writes, reboots, DUML/DUSS traffic, TEE invokes, or fuzzing were performed** except the adb-shell plumbing itself. Live observations are from the connected N3 (`e3t_zv300`, fw `01.00.0900`) on 2026-12-19.

**Evidence labels:** `[LIVE]` read-only adb `ls`/`cat`/`getprop`/`readlink`/`uname` on the unit; `[REPLAY]` prior archived captures; `[STATIC]` offline analysis of archived firmware/binary/header/policy; `[EXTERNAL]` public CVE/documentation knowledge; `[HYPOTHESIS]` untested inference. A config fact extracted from the archived `kheaders.ko` is `[STATIC]`; its `compile.h` build string matches live `uname -a` exactly (`[LIVE]`), so it is treated as the live-build config with the stated caveat.

---

## 0. Key findings (fact / inference split)

| # | Claim | Evidence |
|---|---|---|
| 0.1 | Live identity: `uid=0(root)`, `context=u:r:su:s0`, `CapEff/CapPrm/CapBnd=0000003fffffffff`, `Seccomp:0`, `NoNewPrivs:0`, `Speculation_Store_Bypass: thread vulnerable`. `ro.debuggable=1`, `ro.secure=1`, userdebug/test-keys, incremental `29024`, `ro.build.version.security_patch=2018-09-05` (property is not a kernel patch manifest). | `[LIVE]` `id`, `/proc/self/status`, `getprop` |
| 0.2 | Kernel: `Linux localhost 5.4.123-rt59-g9f5c230d0af7-ab29024 #4 SMP PREEMPT_RT Wed Mar 25 12:27:08 CST 2026 aarch64`. `/proc/version`, `/proc/config.gz`, `/proc/kallsyms`, `/proc/modules`, `/proc/misc`, `/proc/iomem`, `dmesg`/`klogctl` are denied/absent from `su`. | `[LIVE]` `uname -a`, `cat` denials |
| 0.3 | **SELinux labeling collapse:** `/dev` readdir is EACCES, but individually probed nodes show almost every vendor misc/media/input/I2C/UART/GPIO node is labeled **`u:object_r:device:s0`**, not its per-device type from `plat_file_contexts`/`vendor_file_contexts`. Probed: 66 misc/special nodes (65 `device`, `/dev/kmsg` `kmsg_device`) and 80 video/input/I2C/sound/TTY/GPIO nodes (all `device`). Block nodes are `block_device` (`/dev/block/vold/*`: `vold_device`); `/dev/mapper/control` is `device`; `/dev/device-mapper`, `/dev/block/dm-0` and its sysfs attrs return EACCES. | `[LIVE]` `ls -laZ` on individual nodes; `[STATIC]` contexts in `plat_file_contexts:46,56,69,71,72,103,133,228,229,245,247,258,259,264,308` |
| 0.4 | `su` policy grants `chr_file` **rw + ioctl** on generic `device` (`plat_sepolicy.cil:10788`) with **no device `allowx` restriction** (only socket/devpts `allowx` exist), plus explicit `kmem_device`, `kmsg_device`, `ion_device`, `binder/hwbinder/vndbinder`, `uhid_device`, `input_device` (read/ioctl), `usb_device`, `uio_device`, `audio_device`, and **read/ioctl-only** `blk_file` on `block_device`/`vold_device`/`dji_device`. Combined with actual `device` labels this exposes almost the whole misc char-device set, `/dev/mem`, `/dev/tee0`, `/dev/teepriv0`, `/dev/tzasc`, `/dev/tzlog`, `/dev/unrd`, `/dev/sysak`, `/dev/fmem`, `/dev/uinput`, `/dev/video*`, `/dev/i2c-*`, `/dev/ttyS*`, `/dev/gpiochip*`, `/dev/oct`, `/dev/mapper/control`, etc. | `[LIVE]` labels + `[STATIC]` `plat_sepolicy.cil:10715-10834`, `plat_pub_versioned.cil`, `vendor_sepolicy.cil` |
| 0.5 | Live-build config has `CONFIG_DEVMEM=y`, `CONFIG_DEVMEM_ADDR_LIMIT=y`, `CONFIG_DJI_STRICT_MEM=y`, **no** `STRICT_DEVMEM`/`IO_STRICT_DEVMEM`; `/dev/mem` is label `device` and policy-allowed with `CAP_SYS_RAWIO` allowed by SELinux. `/dev/fmem` exists (241:1) and archived Image strings show an `fmem` physical-memory driver (`xlate FAIL`, `copy_to_user FAIL`). Exact effective `/dev/mem`/`fmem` address limits are unresolved. | `[LIVE]` + `[STATIC]` `autoconf.h:71,866,900,1363`; `Image_k2` strings @0x41f2ec |
| 0.6 | Secure-world/TEE surfaces reachable: `/dev/tee0` 248:0, `/dev/teepriv0` 248:16 (both `device:s0`, `implementation_id=1`), `/dev/tzlog` 242:0, `/dev/tzasc` 10:116, `/sys/class/tzdbg/optee/level` (reads `1`, sysfs writable per policy), `/dev/mmcblk0rpmb` 243:0 (`device:s0`, rw). `/dev/tzasc` exposes `TZASC_CONFIGURE/REGION_CONFIGURE/REGION_DISABLE` (`0xc0087487/88/89`). OP-TEE OS 3.2; two public-login trustlets already covered by prior findings. | `[LIVE]` sysfs/labels + `[STATIC]` `uapi/misc/dji-tzasc.h`, `[REPLAY]` prior TA reports |
| 0.7 | ION/vendor DMA: `CONFIG_ION=1`, `ION_EAGLE=1`, `ION_CARVEOUT_NO_ZERO=1`, `DMA_SHARED_BUFFER=1`, no `DMABUF_HEAPS`. DT has two heaps: `system_heap` id 0 and `carveout_heap1` id 2 (mask 4) at `0x20000000` size `0x1b900000` with `no-devmem-limit`. ION ioctl ABI recovered from `libion.so` and prior live probes. | `[LIVE]` DT + `[STATIC]` config/`libion.so`/`n3-tee-fw-verify-ta.md` |
| 0.8 | Many custom vendor ioctl families are directly reachable with unrestricted ioctl through generic `device`: display (`DISP_*` ~65), C2D, video-in, VTX, MRT scheduler/runtime, linesync, fg_pm, pinctrl, PPS, OCT, UNRD, kevent/khms, codec, camera-misc; user pointers, fds, register/command blobs, firmware-upgrade, power/panel, and RF/clock paths exist. | `[STATIC]` UAPI headers in `kheaders.ko`; `[LIVE]` nodes/labels |
| 0.9 | Standard surfaces: Binder devices (0666 `device`), FunctionFS endpoints (0666 `functionfs`, active `adb` gadget; configfs blocked), `/dev/uinput` + evdev, block read/ioctl-only from `su` + accessible `/dev/mapper/control` (DM ioctls, `CAP_SYS_ADMIN` allowed), writable generic **sysfs** (`/sys/module/*/parameters`, `force_ro`, `tzdbg/level`) and generic **proc** sysctls (`/proc/sys/kernel/*`). `loop`/overlay/FUSE/userfaultfd/BPF-syscall absent; `IO_URING` and `USER_NS` enabled. | `[LIVE]` + `[STATIC]` policy/config |
| 0.10 | No GPU/DRM char node currently: `/dev/dri` absent, `/sys/class/drm` only `version`, no `/dev/mali`/`pvrsrvkm`; `libew_gls.so` depends on `libewrte_gfx_soft.11.00.so` (software renderer). `DRM_DJI` ioctls exist in UAPI but are not reachable without a registered card node. | `[LIVE]` + `[STATIC]` |

---

## 1. Method and live boundary

- Host path: `ssh root@<lab-pi> 'adb shell …'`; session serial `<adb-serial>`. Only read-only `id`, `cat`, `ls`, `getprop`, `readlink`, `uname` were used. No `/dev/<node>` was opened/read/written, no ioctl was issued, no TEE/ION/DUML/DUSS traffic was generated.
- `/dev` directory listing is denied (EACCES) from `su`; device nodes were enumerated from `/sys/dev/char` (226 symlinks), `/sys/dev/block` (33 symlinks), `/sys/class/misc` (59 entries), `/sys/class/{video4linux,input,i2c-dev,sound,tee,tzdbg,watchdog,...}` and tested individually with `ls -laZ /dev/<name>` (146 successful node context reads).
- Access denials from `su` (scoped negative, live): `/proc/version`, `/proc/config.gz` (absent), `/proc/kallsyms`, `/proc/modules`, `/proc/misc`, `/proc/iomem`, `/proc/stat`, `/proc/meminfo`, `/proc/loadavg`, `/proc/sysrq-trigger`, `/proc/kcore` (absent), `/sys/fs/selinux` listing and `enforce`, `/sys/kernel/debug` listing, `/sys/kernel/config` / `/config` listing, `/sys/fs/pstore` listing, `/sys/class/{leds,rtc,android_usb}` listing, `/sys/kernel/{uevent_helper,notes}`, `/dev/device-mapper`, `/dev/block/dm-0`, `/sys/block/dm-0/{ro,dev}`; `/dev/socket` readdir succeeds but child stat/connect is denied for most sockets; `/dev/bus/usb` and `/dev/mapper` directory listing denied (individual known nodes can still be statted/opened by path).
- Live cmdline (`/proc/cmdline`): `security=selinux androidboot.selinux=enforcing audit=1 androidboot.veritymode=enforcing androidboot.verity=1 androidboot.secure_debug=0 mp_state=production androidboot.hardware=e3t androidboot.slot_suffix=2 androidboot.hw_version=02.02.01.00 kmemleak=off crashkernel=12M maxcpus=4 ... androidboot.android_dt_dir=/proc/device-tree/firmware/b/android/` (that DT path does not exist; only `firmware/optee` exists).
- Live mounts (`/proc/mounts`): `/system` = `/dev/block/dm-0` ext4 **ro**; `/vendor` = `/dev/block/mmcblk0p16` ext4 **ro**; `/data`, `/blackbox`, `/cali`, `/cache`, `/factory_data`, `/blackbox/upgrade` rw; configfs at `/config` and `/sys/kernel/config`; debugfs at `/sys/kernel/debug`; pstore at `/sys/fs/pstore`; functionfs at `/dev/usb-ffs/{adb,bulk,bulk1,bulk4,bulk5,bulk6}`; selinuxfs at `/sys/fs/selinux`; `/proc` with `hidepid=2,gid=3009`.
- Live `/proc/devices` majors include: `10 misc`, `13 input`, `81 video4linux`, `116 alsa`, `156/157 dji,wl-mic-rx-slave / dji,wl-nrf52810-master`, `189 usb_device`, `226 drm`, `241 fmem`, `242 tzlog`, `243 rpmb`, `245 uio`, `246 sysak`, `247 watchdog`, `248 tee`, `249 iio`, `250 ptp`, `251 pps`, `252 media`, `253 rtc`, `254 gpiochip`. Majors 226/245/249/250/251/253 have no `/sys/dev/char` nodes currently (no DRM/UIO/IIO/PTP/PPS/RTC char nodes active; class `uio`/`pps`/`ptp`/`rtc` empty or inaccessible).

---

## 2. Kernel version and configuration

**Version:** `[LIVE]` `uname -a` gives `5.4.123-rt59-g9f5c230d0af7-ab29024 #4 SMP PREEMPT_RT Wed Mar 25 12:27:08 CST 2026 aarch64`; build user `jenkins@android-6and9-ci-18.04-slim-img-release-w99v2`, GCC 4.9.x (prerelease), GNU ld 2.27.0.20170315. Getprop: `Wed Mar 25 12:14:08 CST 2026`, incremental `29024`.

**Config source (`[STATIC]`):** `/system/lib/modules/kheaders.ko` from the archived 0900 system image contains an XZ tar in `.rodata` with `include/generated/autoconf.h`, `include/generated/compile.h` and `include/generated/utsrelease.h`. Its `compile.h` says `UTS_VERSION "#4 SMP PREEMPT_RT Wed Mar 25 12:27:08 CST 2026"` and `UTS_RELEASE "5.4.123-rt59-g9f5c230d0af7-ab29024"` — an exact match to live `uname`, so this is the live-build config. By contrast `/system/bin/Image_k2` in the archive is build `#3` (12:25:01) and is not the booted kernel; strings from it are used only as indicative archived code evidence. `/proc/config.gz` is absent live because `CONFIG_IKCONFIG=y` with `CONFIG_IKCONFIG_PROC` not enabled.

| Config item (from `kheaders.ko` `autoconf.h`) | Value | Surface / consequence |
|---|---|---|
| `CONFIG_DEVMEM`, `CONFIG_ARCH_HAS_DEVMEM_IS_ALLOWED` | `=y` | `/dev/mem` present (1:1) |
| `CONFIG_DEVMEM_ADDR_LIMIT`, `CONFIG_DJI_STRICT_MEM` | `=y` | Vendor address-limit/“strict mem” hooks; source not in archive; live `/dev/mem` limit semantics **unresolved** `[HYPOTHESIS]` |
| `CONFIG_STRICT_DEVMEM`, `CONFIG_IO_STRICT_DEVMEM` | absent | No upstream strict-devmem check compiled in |
| `CONFIG_DEVKMEM`, `CONFIG_PROC_KCORE` | absent | `/dev/kmem`, `/proc/kcore` absent |
| `CONFIG_SECURITY_SELINUX`, `SECURITY_SELINUX_DEVELOP`, `SECURITY_SELINUX_DISABLE`, `CHECKREQPROT_VALUE=0` | `=y` / `=0` | Enforcing live; policy is main confiner |
| `CONFIG_HARDENED_USERCOPY`, `CONFIG_SLAB_FREELIST_RANDOM`, `CONFIG_SLAB_FREELIST_HARDENED`, `CONFIG_RANDOMIZE_BASE` | absent | No usercopy/slab/KASLR hardening; `STRICT_KERNEL_RWX=y`, `STRICT_MODULE_RWX=y`, `STACKPROTECTOR_STRONG=y`, `VMAP_STACK=y`, `THREAD_INFO_IN_TASK=y`, `ARM64_PAN/UAO/PTR_AUTH=y` |
| `CONFIG_MODULES`, `CONFIG_MODULE_UNLOAD`, `CONFIG_MODULE_FORCE_UNLOAD` | `=y` | Module loader present |
| `CONFIG_MODULE_SIG`, `CONFIG_MODULE_SIG_FORCE`, `CONFIG_MODULE_FORCE_LOAD` | absent | Unsigned module signature check not compiled; `su` still lacks `CAP_SYS_MODULE` and `kernel:system module_load` (`capability` allow list and policy) `[LIVE]`+`[STATIC]` |
| `CONFIG_KALLSYMS`, `CONFIG_KALLSYMS_ALL`, `CONFIG_KEXEC`, `CONFIG_KEXEC_FILE` | `=y`, absent | `/proc/kallsyms` denied; `kexec_load_disabled=0` live; `CAP_SYS_BOOT` not in `su` capability allow list |
| `CONFIG_KPROBES`, `CONFIG_UPROBES`, `CONFIG_BPF_SYSCALL`, `CONFIG_DJI_BPF` | `=y`, absent, absent, `=y` | No user BPF syscall; `DJI_BPF` custom config; debugfs blocked |
| `CONFIG_DEBUG_FS`, `CONFIG_FTRACE`, `CONFIG_FUNCTION_TRACER` | `=y`, absent, absent | debugfs mounted; no tracing/function tracer compiled; listing denied |
| `CONFIG_IO_URING`, `CONFIG_USER_NS`, `CONFIG_NAMESPACES`, `CONFIG_KEYS`, `CONFIG_SYSVIPC` | `=y` | Syscall attack surfaces enabled |
| `CONFIG_PANIC_ON_OOPS`, `PANIC_ON_OOPS_VALUE`, `BOOTPARAM_HARDLOCKUP_PANIC` | `=y`, `1`, `=y` | Any kernel oops likely panics/reboots; anti-fuzzing hazard |
| `CONFIG_WATCHDOG`, `CONFIG_WATCHDOG_OPEN_TIMEOUT` | `=y`, `0` | Watchdog nodes exist; opening/arming can reset |
| `CONFIG_PSTORE`, `CONFIG_PSTORE_RAM`, `CONFIG_RAMOOPS` | `=y`, `=y`, absent | DT `ramoops` 0x3b900000+1 MiB; `/sys/fs/pstore` listing denied to `su` |
| `CONFIG_ANDROID_BINDER_IPC`, `CONFIG_ANDROID_BINDER_DEVICES` | `=y`, `"binder,hwbinder,vndbinder"` | No binderfs; three device nodes |
| `CONFIG_ASHMEM`, `CONFIG_ANDROID_LOGGER` | `=y` | `/dev/ashmem`, `/dev/log_*` |
| `CONFIG_TEE`, `CONFIG_OPTEE`, `OPTEE_SHM_NUM_PRIV_PAGES=1` | `=y` | OP-TEE driver built-in; `/dev/tee0`, `/dev/teepriv0` |
| `CONFIG_ION`, `CONFIG_ION_EAGLE`, `CONFIG_ION_CARVEOUT_NO_ZERO`, `CONFIG_DMA_SHARED_BUFFER`, `CONFIG_SYNC_FILE`, `CONFIG_DMABUF_HEAPS` | `=y`, `=y`, `=y`, `=y`, `=y`, absent | Vendor ION with carveout; no dma-heap char device |
| `CONFIG_DM_VERITY`, `CONFIG_BLK_DEV_DM`, `CONFIG_DM_BUFIO`, `CONFIG_DM_DEBUG`, `CONFIG_DM_UEVENT` | `=y` | dm-verity root `/system`; DM control node reachable |
| `CONFIG_BLK_DEV_LOOP`, `CONFIG_BLK_DEV_NBD`, `CONFIG_BLK_DEV_RAM`, `CONFIG_ZRAM` | absent | No loop/zram/nbd devices; `/dev/loop-control` absent |
| `CONFIG_USB_CONFIGFS`, `USB_CONFIGFS_F_FS/F_UVC/RNDIS/MASS_STORAGE/F_MFI_IAP/F_MFI_NT/ACM/UEVENT`, `USB_F_FS/F_ACM/F_MASS_STORAGE/F_RNDIS/F_UVC`, `USB_VIDEO_CLASS`, `CONFIG_USB_GADGET` | `=y` | Configfs gadget + FunctionFS/UVC; configfs listing denied to `su`; ffs mounts exposed |
| `CONFIG_INPUT_UINPUT`, `CONFIG_UINPUT` alias | `=y`, alias absent | `/dev/uinput` via `CONFIG_INPUT_UINPUT` |
| `CONFIG_DRM`, `CONFIG_DRM_DJI`, `DRM_DJI_VOP_V4`; `MALI/KGSL/PANFROST` | `=y`; absent | No `/dev/dri` registered; software renderer used |
| `CONFIG_MEDIA_SUPPORT`, `MEDIA_CONTROLLER`, `VIDEO_V4L2`, `VIDEO_DEV`, `VIDEO_DJI_CAM_UIO`, `VIDEO_DJI_CAM_DATA_INTF`, `VIDEO_DJI_MCTF_V2`, `VIDEO_DJI_YCC_V2`, `VIDEO_DJI_GDC_V3`, `VIDEO_DJI_HARDLINK_V3`, `VIDEO_DJI_VTX`, `VIDEO_FLYCAM_PLAT_E3T` | `=y` | 20 V4L2 video nodes + 24 subdevs + media0 + many misc camera drivers |
| `CONFIG_FUSE_FS`, `CONFIG_OVERLAY_FS`, `CONFIG_USERFAULTFD`, `CONFIG_KCMP`, `CONFIG_CHECKPOINT_RESTORE` | absent | Reduced kernel surface |
| `CONFIG_NETFILTER`, `CONFIG_NETFILTER_NETLINK`, `CONFIG_NETFILTER_NETLINK_LOG`, `CONFIG_PACKET`, `CONFIG_XFRM_USER`, `CONFIG_INET`, `CONFIG_UNIX` | `=y` | Networking core; `NF_TABLES`, `IP_NF_IPTABLES`, `IP_NF_FILTER`, `NETFILTER_XTABLES` absent |

---

## 3. Modules, platform drivers and device tree

### 3.1 Modules

- `[LIVE]` `/sys/module` has 115 entries. `[LIVE]` `/sys/module/*/sections` exists for **19 loaded loadable modules**: `codec_cdma_e3t`, `codec_h264e_e3t`, `codec_h265e_e3t`, `codec_pm`, `codec_r2t_e3t`, `designware_i2s`, `icc_chnl`, `snd_hwdep`, `snd_rawmidi`, `snd_soc_dji_dummy_codec`, `snd_soc_simple_card`, `snd_soc_simple_card_utils`, `snd_usb_audio`, `snd_usbmidi_lib`, `spi_nrf52810_rx`, `spi_slave_nrf52810_rx`, `vc_decoder`, `vc_encoder`, `vc_encoder_pm_jpeg`.
- `[STATIC]` Archived `/system/lib/modules` contains **54 `.ko`** files (83 MB); the other 35 are present but not loaded as sections currently, including `bluetooth.ko`, `cfg80211.ko`, `mac80211.ko`, `hci_uart.ko`, `gspca_main.ko`, `hdmi_lt9611.ko`, `tc358749.ko`, `dji_gdc2.ko`, `dji-hpm.ko`, `proresenc_mod.ko`, `od_drv.ko`, `odcma_drv.ko`, sensor/audio codec modules, and `kheaders.ko`. `kheaders.ko` is in the image and provides the build-identical headers/config used in §2.
- `[LIVE]` Built-in driver/module indicators (no `sections` directory, parameters/version/class present): `optee`, `tee`, `binder`, `binder_alloc`, `dm_verity`, `dm_bufio`, `dm_mod`, `djidrm`, `uvcvideo`, `usb_f_uvc`, `cdc_ncm`, `qmi_wwan_f`, `qmi_wwan_q`, `dmatest`, `ccree`, `watchdog`, `snd_*`, `spi_slave_nrf52810_rx`, codec drivers, etc. `/sys/module/ion` does not exist despite `/dev/ion` (ION built-in without module metadata/params).
- `[LIVE]` `/sys/module/*/parameters` (775 lines) is readable; most parameter files are mode `0644` root or `0600`/`0444`. Examples: `binder/debug_mask`, `binder_alloc/debug_mask`, `vc_decoder/irq`, `dmatest/run`, `ccree/sec_disable`, `kernel/panic`, `kernel/panic_on_warn`, `drm/debug`, `uvcvideo/quirks`, `dji_lcdc/*`, `djidrm/*`. They are labeled `u:object_r:sysfs:s0` `[LIVE]`, which `su` may write (see §8).

### 3.2 Device tree (live `/proc/device-tree` = `/sys/firmware/devicetree/base`, readable)

- Root: `compatible="dji,e3t"`, `model="DJI e3t zv300 V3 platform"`. `/firmware/optee`: `compatible="linaro,optee-tz"`, `method="smc"`, `status="okay"`. `/firmware/android` is absent (despite boot arg `androidboot.android_dt_dir=/proc/device-tree/firmware/b/android/`).
- `/ion`: `compatible="dji,eagle-ion"`, `eagle,ion-nr=2`; children:
  - `system_heap`: `eagle,ion-id=0`, `eagle,ion-name="system_heap"`, `eagle,ion-type=0`.
  - `heap1`: `eagle,ion-id=2`, `eagle,ion-name="carveout_heap1"`, `eagle,ion-type=2`, `linux,contiguous-region` phandle to `reserved-memory/ion@20000000`.
- `/memory/reg`: `0x00000000` length `0x40000000` (1 GiB RAM).
- `/reserved-memory` (`[LIVE]` regs read as raw DT bytes):

| Node | Base | Size | Flags / notes |
|---|---|---|---|
| `ion@20000000` | `0x20000000` | `0x1b900000` (442.9 MiB) | property **`no-devmem-limit`**, phandle; ION carveout heap1 |
| `pstore@3b900000` | `0x3b900000` | `0x00100000` | pstore/ramoops |
| `sec_rsv@3ba00000` | `0x3ba00000` | `0x00200000` | `no-map` |
| `icc_rsv_mem@3bc00000` | `0x3bc00000` | `0x00200000` | inter-chip reserved |
| `dsp@3be00000` | `0x3be00000` | `0x03000000` (48 MiB) | DSP reserved |
| `atf@3ee00000` | `0x3ee00000` | `0x00200000` | `no-map` |
| `tzos@3f000000` | `0x3f000000` | `0x01000000` (16 MiB) | `no-map` |

- Other DT nodes: `ramoops` (`compatible="ramoops"`, reg 0x3b900000+1 MiB); `dji_breakpoint` (`compatible="dji,breakpoint"`, `status="okay"`); `page_alloc_tracer` (`compatible="dji,page-alloc-tracer"`, `status="okay"`); `/soc` has 67 entries including `tzasc@f5f00000`, `cam_loader/e3t-camera@f3000000` (media), `dji_display`, `c2d@f34c0000`, `icc`, `video_tx@f3501000`, `lcdc@f3480000`, `vc_dec@f3c08000`, `vc_enc@f3c0c000`, `h264_enc@f3c04000`, `hevc_enc@f3c00000`, `dsp`/`hsp`/`noc` nodes.
- `[LIVE]` `/sys/bus/platform/drivers` includes `tzasc`, `dji_breakpoint`, `dji-bt`, `dji-hwlock`, `dji-noc-err`, `dji-pm`, `dji_display`, `dji_display_consumer`, `dji_drm_display_subsystem`, `dji_video_in`, `e3t-camera`, `eagle-ion`, `eagle-isp-clk`, `fg_pm`, `gdc2`, `hantrodec`, `hardlink_drv`, `hx280`, `icc_dev`, `illegal-address-monitor`, `illegal-ddr-monitor`, `mctf2`, `omc-v1`, `power_monitor`, `ramoops`, `spi-dw-slave`, `stitch`, `suspend-monitor`, `vtx`, etc.
- `[STATIC]` Archived `Image_k2` strings include `dji_breakpoint initialization done!`, `HW Breakpoint for 0x%p write installed`, `dji_hw_breakpoint_register`, `register_wide_hw_breakpoint` (platform driver, no user char node identified; debug/hw-breakpoint facility — do not treat as a user entry point absent evidence). It also has `dji,optee_ramconsole` / `optee_ram_init` strings (ramconsole reserved area driver).

---

## 4. SELinux boundary for `su:s0`

Policy sources (`[STATIC]`): `/system/etc/selinux/{plat_sepolicy.cil,plat_file_contexts}` and `/vendor/etc/selinux/{vendor_sepolicy.cil,plat_pub_versioned.cil,precompiled_sepolicy,vendor_file_contexts}` (archived 0900 images). CIL S-expressions were expanded over `typeattributeset` memberships for `su` / `su_28_0`; `(allowx …)` extended permissions were also parsed. Live behavior was spot-checked with read-only commands.

### 4.1 Effective `su` permissions relevant to kernel surface

| Class / target | Permissions granted to `su` | Notes |
|---|---|---|
| `device:chr_file` | `ioctl read write getattr lock append map open` (`plat_sepolicy.cil:10788`) | **Generic catch-all**; no `allowx` on chr_file for `su` → all ioctl commands allowed. Because most `/dev` nodes are actually `device:s0`, this overrides most per-device policy. |
| `kmem_device:chr_file`, `kmsg_device:chr_file`, `ion_device:chr_file`, `binder_device:chr_file`, `hwbinder_device:chr_file`, `vndbinder_device:chr_file`, `uhid_device:chr_file`, `uio_device:chr_file`, `usb_device:chr_file`, `audio_device:chr_file` | `ioctl read write getattr lock append map open` (`10789-10796,10834`) | Redundant with generic `device` except for correctly labeled future nodes |
| `input_device:chr_file` | `ioctl read getattr lock map open` (`10798`) | No write; live `/dev/input/event*` is `device` so write is also allowed via generic rule |
| `block_device:blk_file`, `vold_device:blk_file`, `dji_device:blk_file` | `ioctl read getattr lock map open` (`10799-10801`) | **No `write`**; block writes denied (matches prior live `unix env` AVC). Read + arbitrary block ioctls permitted |
| `functionfs:dir/file/lnk_file` | dir `ioctl read getattr lock search open`; file `ioctl read write create getattr setattr lock append map unlink rename open`; lnk read/getattr (`10715-10718`) | FunctionFS endpoints reachable; parent `/dev/usb-ffs` is `device` (readdir denied) |
| `sysfs:dir/file` | dir `ioctl read write getattr lock add_name remove_name search open`; file `ioctl read write create getattr setattr lock append map unlink rename open` (`10757,10776`) | **Generic sysfs write/create** (module params, `force_ro`, `tzdbg/level`, `kexec_crash_size`, etc.) |
| `proc:dir/file`, `dji_proc_file:file`, `dji_sysfs_file:dir/file` | dir/file `rw + create/add_name/remove_name/rename/unlink/ioctl` (`10759-10760,10765,10775,10777`) | Generic proc/sysfs writes; `dji_proc_file`/`dji_sysfs_file` vendor-labeled paths also rw |
| `proc_net:file`, `proc_cmdline:file`, `proc_perf:file`, `proc_random:file`, `sysfs_net/sysfs_usb/sysfs_devices_system_cpu` | read/map/open/ioctl (no write) | `/proc/net/*`, `/proc/cmdline`, perf sysctls readable |
| `self:capability` | `chown dac_override fowner fsetid setuid sys_rawio sys_ptrace sys_admin sys_nice sys_resource sys_time` (`10722`) | **Denied by SELinux** (though `CapEff` has all bits): `sys_module`, `sys_boot`, `syslog`, `net_admin`, `net_raw`, `sys_chroot`, `ipc_lock`, `mknod`, `setfcap`, `mac_admin`, etc. |
| `self:socket`, `tcp_socket`, `udp_socket`, `rawip_socket`, `unix_stream_socket`, `unix_dgram_socket` | full rw/create/bind/connect/etc on `self` | `allowx` restricts socket ioctls to standard `SIOC*` ranges (`0x5401-0x5451`, `0x8906-0x8942`, `0x8b01-0x8b2d`) |
| `netlink_kobject_uevent_socket:self`, `netlink_route_socket:self` | kobject-uevent: `bind create read setopt`; route: `append bind connect create getattr getopt lock nlmsg_read read setattr setopt shutdown write` | No explicit `packet_socket`, `netlink_generic/audit/netfilter/selinux` allows; `CAP_NET_RAW`/`CAP_NET_ADMIN` also not allowed by SELinux |
| `kernel:process`, `kernel:system` | `setsched`, `module_request` (`10804,10811`) | No `module_load`; `init_module`/`finit_module` also blocked by missing `CAP_SYS_MODULE` capability allow |
| `filesystem labeledfs` | `remount` | `su` can remount (known from `selinux-and-injection.md`); `/system` is verity-protected |
| `binder` to HAL servers, `servicemanager`, `vndservicemanager`, `hwservicemanager` | `call transfer` (via `halclientdomain`/attributes) | Binder HAL reachable via binder devices; not the focus here |

- `allowx` lines for `su` only cover socket/devpts ioctls (`plat_sepolicy.cil` 12 rules; `plat_pub_versioned.cil` same). There is **no `allowx` on `device:chr_file` or other device classes**, so every ioctl command on permitted char devices is allowed. Prior finding `selinux-and-injection.md` line 17 confirms `su` has unrestricted `/dev/unrd` ioctls while `dji_services` is xperm-limited. `[STATIC]`+`[REPLAY]`
- Capability decode: live `CapEff=0x3fffffffff` sets bits 0–37, but SELinux capability allow list gates kernel `capable()` checks. Therefore `/dev/mem` open/`CAP_SYS_RAWIO` and DM ioctls/`CAP_SYS_ADMIN` are allowed at the capability layer, whereas reboot/kexec (`CAP_SYS_BOOT`), module load (`CAP_SYS_MODULE`), raw socket (`CAP_NET_RAW`), `klogctl` (`CAP_SYSLOG`), etc are denied even though the capability bit is present. `[LIVE]`+`[STATIC]`+`[HYPOTHESIS]` for individual syscall checks not executed.

### 4.2 Why actual labels matter

`plat_file_contexts` intends specific types (examples with line numbers): `/dev/mem → kmem_device` (:229), `/dev/ion → ion_device` (:228), `/dev/uinput → uhid_device` (:245), `/dev/binder → binder_device` (:247), `/dev/hwbinder → hwbinder_device` (:259), `/dev/vndbinder → vndbinder_device` (:264), `/dev/watchdog → watchdog_device` (:258), `/dev/video[0-9]* → video_device` (:69), `/dev/input → input_device` (:71), `/dev/i2c-* → i2c_device` (:56), `/dev/block/dm-* → dm_device` (:103), `/dev/block/vold/.+ → vold_device` (:133), `/dev/device-mapper → dm_device` (:308); `vendor_file_contexts` also has `/dev/ttyS4 → serial_device`, `/dev/dri/card0 → gpu_device`, `/dev/graphics/fb0 → graphics_device`, etc.

Live labels (`[LIVE]`):
- `/dev/kmsg` (1:11): `kmsg_device:s0` only exception among the char devices probed.
- All 65 other misc/special char nodes probed: `device:s0` (including `/dev/mem`, `/dev/ion`, `/dev/uinput`, `/dev/binder`, `/dev/hwbinder`, `/dev/vndbinder`, `/dev/tee0`, `/dev/teepriv0`, `/dev/tzlog`, `/dev/tzasc`, `/dev/unrd`, `/dev/fmem`, `/dev/sysak`, `/dev/watchdog`, `/dev/oct`, `/dev/pinctrl-dji`, `/dev/pps-dji-gpio`, `/dev/fg_pm`, `/dev/dji_*`, codec/camera misc).
- All 80 probed `video1..20`, `v4l-subdev0..23`, `event0..3`, `i2c-0/7/11/12/13/15`, `snd/*`, `ttyS*`, `gpiochip0..3`, `slave/master_nrf52810_rx`, `usb`/`bus usb` nodes: `device:s0` (so even `video_device`/`i2c_device`/`input_device`/`serial_device` restrictions do not apply).
- `/dev/block/*`, `/dev/block/by-name/*`, `/dev/block/mirror/*`, `/dev/block/dm*` symlinks: `block_device:s0`; `/dev/block/vold/{disk:179,24,sdcard0}`: `vold_device:s0`; `/dev/mapper/control` (10:236): `device:s0`; `/dev/block/dm-0` and `/dev/device-mapper`: lookup returns EACCES (intended `dm_device`, denied to `su`).
- `/dev/usb-ffs/{adb,bulk,bulk1,bulk4,bulk5,bulk6}`: directory `functionfs:s0`, files `ep0/ep1/ep2` mode 0666 `shell:shell u:object_r:functionfs:s0`; parent `/dev/usb-ffs` is `device:s0` (readdir EACCES, direct paths work).
- `/dev/socket` directory is `socket_device:s0`; named sockets exist (`vold`, `logd`, `logdr`, `logdw`, `property_service`, `netd`, `dnsproxyd`, `mdns`, `fwmarkd`, `tombstoned_*`) but individual stat/access is mostly EACCES.
- Mechanism of the broad `device` labeling is not established here (likely ueventd/restorecon behavior vs archived file_contexts); result is live-verified and the effective policy is therefore `device`-generic for most nodes. `[HYPOTHESIS]` root cause; live labels are facts.

---

## 5. `/dev` inventory (live nodes, labels, `su` reachability)

All listed nodes below were present via `/sys/dev/char`, `/sys/dev/block`, `/sys/class/misc` and/or direct `ls -laZ`. Unless noted, char nodes are label `u:object_r:device:s0` and are `su`-reachable with rw+ioctl through the generic rule; block nodes are read/ioctl-only.

### 5.1 Security, physical-memory, debug and board-control misc nodes

| Node | dev_t | `su` policy / live | Role / static ABI evidence |
|---|---|---|---|
| `/dev/mem` | 1:1 | `device`; `chr_file` rw; `CAP_SYS_RAWIO` allowed | Physical memory; `CONFIG_DEVMEM=y`, `STRICT_DEVMEM` absent, `DEVMEM_ADDR_LIMIT`/`DJI_STRICT_MEM` present; `dji_sys`, `dji_pinmux_check`, `perf`, `vsi_*_testdec` reference `/dev/mem` `[STATIC]` |
| `/dev/fmem` | 241:1 | `device`; rw+ioctl | No UAPI header. `Image_k2` #3 strings @0x41f2ec: `fmem`, `unable to get major %d for memory devs`, `xlate FAIL, p: %lX`, `copy_to_user FAIL, ptr: %p` — physical-memory read driver; write/mmap capability unknown `[STATIC]`/`[HYPOTHESIS]` |
| `/dev/kmsg` | 1:11 | `kmsg_device`; rw+ioctl | `/dev/kmsg` mode 0644; writes inject kernel log; reading consumes/streams ring (avoid). `klogctl` denied to `su` (missing capability `syslog`) |
| `/dev/tee0` | 248:0 | `device` (intended no `tee_device` entry); rw+ioctl | OP-TEE client API; `implementation_id=1`; see §6.1 and `n3-explore-optee-supplicant.md`, `n3-tee-amt-ta.md`, `n3-tee-fw-verify-ta.md` |
| `/dev/teepriv0` | 248:16 | `device`; rw+ioctl | OP-TEE supplicant/priv API; single-attached-supplicant hazard; prior archived open failure unresolved (`n3-explore-optee-supplicant.md`); do not open casually |
| `/dev/tzlog` | 242:0 | `device`; rw+ioctl | Vendor TZ debug log; `/sys/class/tzdbg/tzlog/dev=242:0`; `dji_sec` strings `open /dev/tzlog failed`, `read tzlog failed` `[STATIC]`; no UAPI header |
| `/dev/tzasc` | 10:116 | `device`; rw+ioctl | TrustZone Address Space Controller driver; DT `/soc/tzasc@f5f00000`; UAPI `uapi/misc/dji-tzasc.h`: `TZASC_CONFIGURE 0xc0087487`, `TZASC_REGION_CONFIGURE 0xc0087488`, `TZASC_REGION_DISABLE 0xc0087489`, `struct tzasc_cfg {port,region,region_base,region_top,sec_attr,ns_device_access}`; `CONFIG_DJI_TZASC_CALLBACK/MONITOR=y`; `KEVENT_DJI_TZASC 0xabcd0701` |
| `/dev/unrd` | 10:120 | `device`; unrestricted ioctl; flush ultimately blocked by missing `blk_file:write` on env (`[REPLAY]` prior) | UAPI `uapi/misc/dji-unrd.h`: `UNRD_SET/GET_VERSION` (0x40047580/0x80047580), `SET_ITEM` 0x40287581, `GET_ITEM` 0x80287581, `DEL_ITEM` 0xc0287582, `CLEAR` 0xc0087583, `OPEN` 0xc0087584, `CLOSE` 0xc0087585, `FLUSH` 0xc0087586, `GET_LENGTH` 0x80287587, `CLEAR_ALL` 0xc0087588; env partition boot state (see `lk-boot-and-slot-fallback.md` §4.3) |
| `/dev/mmcblk0rpmb` | 243:0 | `device`; rw+ioctl | eMMC RPMB char device (not under /dev/block); direct secure-storage/RPMB surface; hazard register R5–R9 |
| `/dev/sysak` | 246:0 | `device`; mode `crwsrwsrwt`, `/sys/class/sysak/sysak/uevent` `DEVMODE=0777`; rw+ioctl | Vendor diagnostic/memleak interface; `dji_kmemleak` opens `/dev/sysak`; disassembly shows ioctl requests `0xc0a8010a`, `0xc010010d`, `0x010e` (candidate mapping not established); no UAPI header `[STATIC]` |
| `/dev/oct` | 10:119 | `device`; rw+ioctl | UAPI `uapi/linux/oct_uapi.h`: `OCT_GET_SYS_COUNTER/US_TIME/PERI_TIMEUS/COUNTER_ADDRESS/COUNTER_HZ/BOOTIME_DELTA` (magic `'o'`, 0x1–0x6); time counter reader, also `/dev/peri-timestamp` 10:118 |
| `/dev/pinctrl-dji` | 10:124 | `device`; rw+ioctl | UAPI `uapi/linux/pinctrl-dji.h`: `PINMUX_CMD_GET/SET`, `GPIO_CMD_GET/SET`; `pinctrl_tool` client; pinmux/drive/pull/GPIO write hazard |
| `/dev/pps-dji-gpio` | 10:117 | `device`; rw+ioctl | UAPI `uapi/linux/dji-pps-gpio.h`: 15 `PPS_*` ioctls (0x1–0xF, magic `'p'`) get/set time, SSFN, UTC, global/local delta, master role; `dji_sys` client |
| `/dev/fg_pm` | 10:100 | `device`; rw+ioctl | UAPI `uapi/misc/fg_pm.h`: `FG_RPM_GET/GET_SYNC/PUT/.../OFF_IN_SUSPEND` (0–12, magic `'F'`); `dji_charger` client; power refcount state changes |
| `/dev/watchdog`, `/dev/watchdog0` | 10:130, 247:0 | `device`; rw+ioctl | Watchdog char devices (`CONFIG_WATCHDOG`, open timeout 0); opening/arming can reset unit; never open in read-only survey |
| `/dev/rfkill` | 10:242 | `device`; rw+ioctl | `misc/rfkill`; `/sys/class/rfkill` empty; radio kill switch |
| `/dev/cpu_dma_latency` | 10:101 | `device`; rw+ioctl | PM QoS latency constraint; minor |
| `/dev/noc_qos` | 10:115 | `device`; rw+ioctl | DJI NOC QoS control; no UAPI header found |
| `/dev/perf_trace` | 10:110 | `device`; rw+ioctl | `perf_trace_drv` parameters `perf_trace_inf_level`, `perf_trace_log_level`; unknown ioctl ABI |
| `/dev/icc_dev` | 10:81 | `device`; rw+ioctl | AP↔DSP inter-chip communication (`icc_chnl` loaded; `dji_sys`/test tools; `test_icc2`, `icc_test.sh`); no UAPI header found; potential DSP boundary |
| `/dev/cam_uio`, `/dev/cam_data_intf` | 10:86, 10:83 | `device`; rw+ioctl | Camera UIO/register/data interfaces; no UAPI header; mmap/ioctl semantics unreversed |
| `/dev/linesync` | 10:111 | `device`; rw+ioctl | UAPI `uapi/media/line_sync.h`: `LINE_SYNC_IOC_CONNECT/DISCONNECT/ROLE_ENUM` (magic `'L'`); camera line-sync roles |
| `/dev/dji_kevent`, `/dev/dji_khms` | 10:125, 10:126 | `device`; rw+ioctl | `include/linux/dji_knotify.h` message structs (`kevent_message_content{module,str[256]}`, `khms_message_content{err_num,is_trigger}`), `KEVENT_*`/`KHMS_*` numbers; `dji_sys`, `vold` clients; kernel strings @0x3fdfb0 `register dji khms misc device failed!`, `kevent message too long!`; no ioctl header found |
| `/dev/device-mapper`; `/dev/mapper/control` | 10:236 | `/dev/device-mapper` EACCES; `/dev/mapper/control` `device` rw+ioctl | DM control ioctls reachable via mislabeled `/dev/mapper/control`; `BLK_DEV_DM=y`, `DM_VERITY=y`; CAP_SYS_ADMIN allowed; not tested |
| `/dev/bus/usb/001/001` | 189:0 | `device`; `usb_device` rule rw+ioctl | root hub usbfs node; other `/sys/bus/usb/devices` (`usb1`, `usb2`, `2-1`) exist; vendor ION usbfs ioctls 98/99 (see §6.5) |
| `/dev/slave_nrf52810_rx`, `/dev/master_nrf52810_rx` | 156:0, 157:0 | `device`; rw+ioctl | DJI SPI slave/master wireless-mic NRF52810 links; loaded modules `spi_slave_nrf52810_rx`, `spi_nrf52810_rx` |

### 5.2 Remaining misc-class nodes (all `device:s0`, `su` rw+ioctl via generic rule)

`/dev/aoa` 10:112, `/dev/apple_roleswitch` 10:113, `/dev/applecp` 10:114, `/dev/ashmem` 10:109 (0666), `/dev/codec-cdma` 10:78, `/dev/codec-h264e` 10:76, `/dev/codec-h265e` 10:79, `/dev/codec-r2t` 10:77, `/dev/dji_ae` 10:99, `/dev/dji_af` 10:98, `/dev/dji_awb` 10:97, `/dev/dji_blc` 10:95, `/dev/dji_c2d` 10:122, `/dev/dji_disp_consumer` 10:87, `/dev/dji_display` 10:123, `/dev/dji_frog` 10:91, `/dev/dji_gdc_v2` 10:85, `/dev/dji_hardlink_drv` 10:82, `/dev/dji_mctf_v2` 10:84, `/dev/dji_pfr` 10:94, `/dev/dji_pyrd_gen_v2` 10:90, `/dev/dji_pyrd_recon` 10:89, `/dev/dji_rgb_stat` 10:93, `/dev/dji_rltm` 10:96, `/dev/dji_video_in` 10:121, `/dev/dji_vtx` 10:0, `/dev/dji_ycc` 10:88, `/dev/hantrodec` 10:74, `/dev/hx280` 10:75, `/dev/log_events` 10:107, `/dev/log_main` 10:108, `/dev/log_radio` 10:106, `/dev/log_system` 10:105, `/dev/mrt_dev` 10:92, `/dev/vc8000ej_pm` 10:80. (`binder`, `hwbinder`, `vndbinder`, `ion`, `uinput` are also misc-class nodes and are covered in §6.2/§6.3/§6.7; `/dev/device-mapper` is EACCES via that path.)

- **Camera/media misc ABI gaps** `[STATIC]`/`[HYPOTHESIS]`: no UAPI headers were found for `codec-*`, `dji_ae/af/awb/blc`, `dji_gdc_v2`, `dji_mctf_v2`, `dji_hardlink_drv`, `dji_ycc`, `dji_pyrd_recon`, `dji_pyrd_gen_v2`, `dji_frog`, `dji_pfr`, `dji_rltm`, `dji_rgb_stat`, `hantrodec`, `hx280`, `vc8000ej_pm`, `cam_uio`, `cam_data_intf`, `icc_dev`, `perf_trace`, `mrt_dev` (partially covered by `uapi/media/dji-mrt-device.h`/`dji-media-runtime-device.h`), `dji_disp_consumer` and `dji_tzlog`. Test/client binaries in archive referencing some: `vsi_h264_testdec`/`vsi_jpeg_testdec` (`/dev/hantrodec`), `e3t_h264_testenc`, `e3t_hevc_testenc`, `e3t_venc_test`, `test_disp`, `c2d_ut`, `dsp_dma_test`, `test_vdec`, `test_vcodec`, `test_icc2`.

### 5.3 V4L2/media nodes (all `device:s0` live; `su` rw+ioctl)

- `/dev/media0` 252:0 (media controller; `/sys/class/media` absent, node under `f3000000.e3t-camera/media0`).
- 20 video nodes (`/sys/class/video4linux/video*/name`, `[LIVE]`): `video1=vdev<rin>`, `video2=vdev<yin>`, `video3..5=vdev<bout0..2>`, `video6..8=vdev<sideband0..2>`, `video9..11=vdev<cout0..2>`, `video12..14=vdev<yout0..2>`, `video15..16=vdev<vout0..1>`, `video17..19=vdev<hout0..2>`, `video20=vdev<dout>`.
- 24 subdevs (`/sys/class/video4linux/v4l-subdev*/name`, `[LIVE]`): `v4l-subdev0=gracex`, `1=yuv_snsr`, `2..4=pattern_gen0..2`, `5..7=snsr_intf0..2`, `8..10=data_mux0..2`, `11=raw_bin`, `12=raw_pix`, `13=raw_dns`, `14=raw_writer`, `15=raw_len`, `16=b2r`, `17=yuv_rd`, `18=r2y`, `19=ycc`, `20=vtx`, `21=mipi_tx`, `22=hum_enc`, `23=vis`.
- Devices `video1..20` are 81:0..19 (mapping permuted); subdevs 81:20..43. All under `f3000000.e3t-camera` (`drivers/media/...` + `e3t-camera`/`cam_loader` platform); `/sys/class/video4linux` links show driver.

### 5.4 Input, sound, I2C, UART, GPIO, USB, console

- Input `[LIVE]`: `/dev/input/event0` 13:64 (`gpio_keys`), `event1` 13:65 (`ext_touch`, bus virtual), `event2` 13:66 (`ext_key`, virtual), `event3` 13:67 (`omc_keys`, virtual); `/dev/uinput` 10:223 (`device`, mode 0600). Names/ev bits read from `/sys/class/input/input*/uevent`: `gpio_keys` EV=13, `ext_touch` EV=9 ABS, `ext_key`/`omc_keys` EV=3 full key bitmap. `/dev/input/event*` live label `device`, so evdev write/ioctl also allowed beyond intended `input_device` read-only rule. `dji_sys` strings show `ioctl UI_SET_EVBIT failed`, `ioctl key failed`, `ioctl touch failed` → userspace already creates virtual input via uinput; prior `sendevent` test in `n3-root-and-persistence.md` (no reset) is related coverage.
- Sound `[LIVE]`: `/dev/snd/controlC0` 116:0, `/dev/snd/pcmC0D0p` 116:16, `/dev/snd/pcmC0D0c` 116:24, `/dev/snd/timer` 116:33; all `device`; loaded `snd_usb_audio`, `snd_soc_*`, `snd_hwdep`, `snd_rawmidi`, `designware_i2s`.
- I2C `[LIVE]`: `/dev/i2c-{0,7,11,12,13,15}` 89:0/7/11/12/13/15, all `device` (intended `i2c_device` via `plat_file_contexts:56`); adapters DesignWare; bound devices `/sys/bus/i2c/devices`: `0-003e`, `7-0010`, `11-0036` (backlight `aw99703-bl`), `12-0051`; writes can touch PMIC/backlight/camera/sensor hardware — do not probe.
- UART/TTY `[LIVE]`: `/dev/ttyS0..7` 4:64..71, `/dev/ttyS{0,1,4}_raw` 4:72/73/76, `/dev/ttySec0` 4:128; all `device` (vendor_file_contexts intended `/dev/ttyS4 → serial_device`, not applied); `/dev/ttyS4` group gps; `/dev/tty` 5:0, `/dev/console` 5:1, `/dev/ptmx` 5:2, `/dev/ttySec0`; `/dev/vcs*`/`vcsu*`/`vcsa*`. `Image_k2` has strings `tty_sec`, `ttySec`; ttyS1 is radio LK console per `sdr/sparrow2-architecture.md`; receive-only RF rule applies.
- GPIO `[LIVE]`: `/dev/gpiochip0..3` 254:0..3, all `device`; `gpiochip` char ioctls can drive resets/power/control lines; do not use.
- USB `[LIVE]`: `/dev/bus/usb/001/001` 189:0 (`device`); `/sys/bus/usb/devices` has `usb1`, `usb2`, `2-1` with interfaces `2-1:1.0..1.10`; xHCI controller; `/dev/usbmon*` absent; `2-1` is the connected lab host-side gadget? (Do not reset/disconnect.)

### 5.5 Block, vold, device-mapper, FunctionFS

- `[LIVE]` `/sys/dev/block` has 33 symlinks: `mmcblk0` 179:0, `mmcblk0p1..p7` 179:1..7, `mmcblk0boot0/1` 179:8/16, `mmcblk0p8..p24` 259:0..16 (names p8..p24 permuted), `mmcblk1` 179:24 + p1..p4 179:25..28 (SD card), `dm-0` 254:0. All `/dev/block/*` nodes/symlinks `block_device:s0`; `su` can read + issue block ioctls, **no write**.
- `/dev/block/by-name` mapping (`[LIVE]`): `gpt→p1`, `env→p2`, `panic→p3`, `factory→p4`, `cali→p5`, `meta_raw→p6`, `scp→p7`, `scp_2→p8`, `tos→p9`, `tos_2→p10`, `normal→p11`, `normal_2→p12`, `system→p13`, `system_2→p14`, `vendor→p15`, `vendor_2→p16`, `factory_raw→p17`, `cali_raw1→p18`, `cali_raw2→p19`, `cache→p20`, `blackbox→p21`, `userdata→p22`, `upgrade→p23`, `media→p24`. `/dev/block/mirror/*` contains swapped symlinks (`normal↔normal_2`, `scp↔scp_2`, `system↔system_2`, `tos↔tos_2`, `vendor↔vendor_2`). `/dev/block/dm/by-name/system→/dev/block/mmcblk0p14` (odd raw symlink; `[LIVE]`).
- `/dev/block/vold/{disk:179,24,sdcard0}` label `vold_device`; `su` read/ioctl only. `/dev/block/mmcblk0` direct path exists; prior `mmc_utils extcsd read /dev/block/mmcblk0` from `su` returned EACCES (`n3-explore-recovery-gaps.md`), likely because it opens O_RDWR while policy has no `write`; `[HYPOTHESIS]` based on rule/observed open flags.
- `/dev/block/dm-0` (mounted `/system` ro) direct lstat/read and `/sys/block/dm-0/{ro,dev}` return EACCES; intended `dm_device` (no `su` allow). `/dev/block/dm` directory is readable (`su` has `block_device:dir` read/search) and contains `by-name/system`; `/dev/block/mirror` mode 0700 root still listed via block_device dir rule. `/dev/block/mmcblk0boot{0,1}/force_ro` are labeled `sysfs`, mode 0644, value `1` (`[LIVE]`), and generic `su` sysfs write applies (`[STATIC]` policy) — **do not write** (boot partition protection gate).
- `/dev/mapper/control` (10:236, `device`) vs `/dev/device-mapper` EACCES: DM ioctl surface reachable per policy; `CONFIG_DM_VERITY=y`, `BLK_DEV_DM=y`, `DM_DEBUG=y`; no loop device (`BLK_DEV_LOOP` absent, no loop nodes). `device-mapper` control can create/load tables if kernel checks accept; bypass of block-write policy not tested `[HYPOTHESIS]`.
- FunctionFS `[LIVE]`: mounts `/dev/usb-ffs/{adb,bulk,bulk1,bulk4,bulk5,bulk6}`; each has `ep0`, `ep1`, `ep2` mode 0666 shell:shell `functionfs:s0`; `/sys/class/udc/f9100000.usb` state `configured`, function `g1`; parent `/dev/usb-ffs` `device` and readdir denied. `su` policy allows functionfs file rw/create/rename/unlink; configfs `/config` and `/sys/kernel/config` listing denied (no `configfs` allow for `su`). `CONFIG_USB_CONFIGFS_F_FS=y`, `USB_F_FS=y`, `USB_CONFIGFS_F_UVC=y`, etc.
- `/dev/socket` named sockets exist (`vold`, `logd`, `logdr`, `logdw`, `property_service`, `netd`, `dnsproxyd`, `mdns`, `fwmarkd`, `tombstoned_*`); most child stat/connect denied. `su` policy permits `property_socket` write and `logdw_socket` write, plus `unix_stream_socket` self/`init`/`adbd` targets; raw DUSS socket sends from `su` are EACCES-blocked per `n3-duss-raw-framing.md`.

---

## 6. Ioctl / ABI surface maps by subsystem

### 6.1 OP-TEE (`/dev/tee0`, `/dev/teepriv0`)

Existing detailed coverage (avoid duplication): [`n3-explore-optee-supplicant.md`](n3-explore-optee-supplicant.md) (§0 facts, supplicant, SELinux, CVE table), [`n3-tee-amt-ta.md`](n3-tee-amt-ta.md) (TA1 AMT commands/oracles), [`n3-tee-fw-verify-ta.md`](n3-tee-fw-verify-ta.md) (TA2 verify oracle, ION ABI).

- `[LIVE]` `/dev/tee0` (248:0) and `/dev/teepriv0` (248:16), mode 0600 root, label `device:s0`; sysfs `implementation_id=1` for both; `/sys/module/optee/version=1.0`, `/sys/module/tee/version=1.0`; DT `/firmware/optee` `linaro,optee-tz`, `method=smc`, `status=okay`; `/sys/class/tzdbg/optee/level=1`.
- `[STATIC]` `uapi/linux/tee.h` + `libteec.so` (prior report): client ioctls `TEE_IOC_VERSION 0x800ca400` (12 B), `SHM_ALLOC 0xc010a401` (16 B), `OPEN_SESSION 0x8010a402` (`tee_ioctl_buf_data`), `INVOKE 0x8010a403`, `CANCEL 0x8008a404` (8 B), `CLOSE_SESSION 0x8004a405` (4 B); priv-only `SUPPL_RECV 0x8010a406`, `SUPPL_SEND 0x8010a407` (invalid on tee0); vendor/backport `SHM_REGISTER_FD 0xc018a408` (24 B; live works when only fd@0 set; kernel fills size/id; rc positive), `SHM_REGISTER 0xc018a409` (24 B; live EINVAL on this kernel/untested user memref path). Live VERSION reported `impl_id=1, impl_caps=1, gen_caps=1` (`TEE_GEN_CAP_GP` only).
- `[REPLAY]` OP-TEE OS 3.2 (`optee: revision 3.2 (f300a6ea)`), kernel 5.4.123-rt59; `tee-supplicant` labeled `dji_services_exec`, single priv opener; archived `/dev/teepriv0` open failed generically, cause unresolved (possible EBUSY/domain/VERSION failure); `/data/tee` empty. Do not open `teepriv0`; do not invoke hostile TA RPCs (`optee_handle_rpc` D-state/reboot hazard, prior H9).
- Public-login TAs: AMT `e91c9402-64a0-470f-88e7bf5d3c606b6a` (client `libamt_util.so`) and fw-verify `09db16c0-873b-4fed-b87ea5d2b86293a2` (client `libfw_util_ca.so`); `OPEN_SESSION clnt_login=0`; prior reports have command maps/oracles and `tools/root/tee_probe{,2}.c`.

### 6.2 ION, dma-buf, TEE shared memory

- `[STATIC]` `/system/lib64/libion.so` (stripped aarch64) exports `ion_open/close/alloc/free/map/map_fixed/share/import/sync_fd/alloc_fd/query_heap_cnt/query_get_heaps/is_legacy`. Disassembly (`aarch64-linux-gnu-objdump -d`): `ion_alloc` @0x1d70 → `ioctl(…, 0xc0204900, 32B)`; `ion_free` @0x1c40 → `0xc0044901` (4 B handle); `ion_map` @0x1f10 → `0xc0084902` (8 B); `ion_share` @0x2380 → `0xc0084904` (8 B `{handle,fd}`); `ion_import` @0x2730 → `0xc0084905` (8 B); `ion_sync_fd` @0x2890 → `0xc0084907` (8 B); `ion_query_heap_cnt` @0x29e0 and `ion_query_get_heaps` @0x2ab0 → `0xc0184908` (24 B); `ion_is_legacy` @0x1b70 probes `0xc0044901`. UAPI `uapi/linux/ion.h` declares `ION_IOC_ALLOC` nr0, `ION_IOC_HEAP_QUERY` nr8, `ION_IOC_ABI_VERSION` nr9 (`0x80044909`); libion does not issue nr9 in the disassembled paths.
- `[REPLAY]` live solved ABI (`n3-tee-fw-verify-ta.md` §0): `ALLOC 0xc0204900` (32 B, heap mask 4, align 0x10, flags 0) → u32 handle @offset24; `SHARE 0xc0084904` → fd; `mmap` works; `TEE_IOC_SHM_REGISTER_FD 0xc018a408` (fd@0 only; kernel fills size@8/id@20; rc positive); `HEAP_QUERY 0xc0184908` returns u32 `2`; earlier sweep nr0–15 log not archived.
- `[LIVE]` DT/config facts in §2/§3: `ION_EAGLE=y`, `ION_CARVEOUT_NO_ZERO=y`, heaps system id0 and carveout_heap1 id2 (mask 4) `0x20000000..0x3b900000` (442.9 MiB) with `no-devmem-limit`; `DMA_SHARED_BUFFER=y`, `SYNC_FILE=y`; no `DMABUF_HEAPS`, no `/dev/dma_heap*` node. `/dev/ion` label `device`, mode 0666, `su` rw+ioctl.
- `[STATIC]` dma-buf UAPI `uapi/linux/dma-buf.h`: `DMA_BUF_IOCTL_SYNC 0x40086200` (`struct dma_buf_sync`); dma-buf fds come from ION SHARE/MAP and TEE `SHM_REGISTER_FD`. Vendor USB UAPI adds ION-backed USB URBs (`uapi/linux/usbdevice_fs.h:226-227`): `USBDEVFS_SUBMITURB_ION_SG _IOWR('U',98,struct usbdevfs_drb)` and `USBDEVFS_SUBMITURB_ION _IOWR('U',99,struct usbdevfs_urb)`.
- `[HYPOTHESIS]` `ION_CARVEOUT_NO_ZERO` (name inference: carveout allocations not zeroed) + carveout heap1 used as TEE/TA shared memory (heap mask 4 in TA1/TA2 clients) could expose stale carveout contents or cross-boundary data to `su` ION allocations; not tested. `no-devmem-limit` on the ION reserved node likely modifies the vendor `/dev/mem` address-limit logic for that range; semantics unresolved.

### 6.3 Binder

- `[LIVE]` `/dev/binder` 10:104, `/dev/hwbinder` 10:103, `/dev/vndbinder` 10:102; all mode 0666 `device:s0`; `/sys/module/binder/parameters/devices` = `binder,hwbinder,vndbinder`; `CONFIG_ANDROID_BINDER_IPC=y`, `BINDERFS` absent; `su` policy allows `binder_device`/`hwbinder_device`/`vndbinder_device` and generic `device` rw+ioctl; `allow su binder` call/transfer to `servicemanager`, `vndservicemanager`, HAL servers (`halclientdomain` attributes).
- `[STATIC]` `uapi/linux/android/binder.h`: `BINDER_WRITE_READ _IOWR('b',1,struct binder_write_read)` = `0xc0306201` (6 fields, 48 B), `BINDER_SET_MAX_THREADS 0x40046205`, `BINDER_SET_CONTEXT_MGR 0x40046207`, `BINDER_THREAD_EXIT 0x40046208`, `BINDER_VERSION 0xc0046209` (`struct binder_version` 4 B), `BINDER_SET_CONTEXT_MGR_EXT _IOW('b',13,struct flat_binder_object)`. Standard BC_*/BR_* protocol surface. `/system/bin/binderDriverInterfaceTest` and `binderLibTest` exist in archive; not executed.
- `[EXTERNAL]`/`[HYPOTHESIS]` base 5.4.123 (2021-01) predates later binder fixes; candidates include CVE-2023-20938 and CVE-2022-20421 (binder UAF/race classes); vendor 2026 build may carry Android backports, unknown. Binder devices are reachable from `su`, so applicability is worth checking against vendor source if obtained.

### 6.4 Media/video/display/GPU

- `[LIVE]` all 20 `/dev/video*`, 24 `/dev/v4l-subdev*`, `/dev/media0`, `/dev/dji_display`, `/dev/dji_c2d`, `/dev/dji_video_in`, `/dev/dji_vtx`, `/dev/mrt_dev`, `/dev/linesync`, codec/camera misc are `device:s0` and `su` rw+ioctl (unrestricted ioctl, no `allowx`).
- `[STATIC]` UAPI headers from `kheaders.ko`:
  - `uapi/video/dji_display.h`: magic `'D'`, ~65 ioctls `DISP_INIT/CLOSE/RESET/FEATURE`, `DISP_VOP_INIT/CLOSE/RESET/MODE/SET_MANAGER/GET_VSYNC/SET_BKG/SET_MD/OUTPUT_CTRL_ON/OFF/SET_TIMING_GEN/SET/GET_TIMING/…/PORT_ENABLE/DISABLE/POWRON/POWROFF/HPD/…/SET_PANEL_POW/BKL/SLEEP/…/ACQUIRE_PLANE/PUSH_FRAME/POP_FRAME/SET_DISPWIN/SET_COLOR/CROP/BLENDING/DIMMING/PEAKING/SCALE/TDLUT/ZEBRA/HIST/FCOLOR/PROC_AREA/SET/GET_PROPERTY/AOD_REQUIRE/SET_DITHER/UPDATE_GLOBAL_IQ` (0x00–0x80), argument `struct dji_disp_parm` union with many nested structs/pointers. `/dev/dji_display` used by `dji_glasses`/`test_disp`.
  - `uapi/video/dji_video_in_uapi.h`: magic `'I'`, 10 `VIDEO_IN_*` ioctls (init/close, VDI init/close, get source, set source power, HPD, set source data, **FW_UPGRADE**, get FW version); argument `struct dji_video_in_parm`. `/dev/dji_video_in` exists; source names `LT7911D`/`LT6911UXC` (HDMI/DP bridge).
  - `uapi/video/dji_c2d_uapi.h`: magic `'C'`, `DJI_2D_CREATE_INSTANCE/CLOSE_INSTANCE/DRAW_CMD/DRAW_DONE/FLUSH_REG_GROUP/USER_SETTING/SET_POWER/SET_SCALER_COEF/PUSH_CMD_BATCH` (0x0–0x6,0x10,0x20); register-group arrays/draw commands; `/dev/dji_c2d` (`f34c0000.c2d`), client `c2d_ut` uses `/dev/ion`.
  - `uapi/video/dji_v2d_uapi.h`: magic `'V'`, `DJI_V2D_DRAW_CMD` (0x2), `DJI_V2D_RESET_CMD` (0x3); no `/dev/dji_v2d` node observed (client/mapping gap).
  - `uapi/media/dji_vtx_uapi.h`: magic `'V'`, `DJI_VTX_GET_SYNC_PROTO` (0), `PUT_SYNC_PROTO` (1), `SET_HD_MODE` (2), `GET_SYNC_PROTO_CMD` (3), `SET_SYNC_PROTO_CMD` (4), `SWITCH_CLK_MODE` (5); `/dev/dji_vtx` 10:0. VTX/clock mode surface — treat as RF/transmit-adjacent; do not invoke.
  - `uapi/media/dji-media-common.h`: media-device `MEDIOC_READ_UEVENTS/SUBSCRIBE_UEVENT/UNSUBSCRIBE_UEVENT` (magic `'-'`), V4L2-private `VIDIOC_GET_FRAME_INFO/PUT_FRAME_INFO/GET_WR_ERR_INFO/SET_ADJUST/GET_BUFF/PUT_BUFF/SYNC_BUFF/ROI_CFG/SET/GET_BATCH_INFO/BATCH_DQBUF/QBUF` (magic `'V'`, `BASE_VIDIOC_PRIVATE+20`), V4L2 CID base `V4L2_CID_CAMERA_CLASS_BASE+0x1000`; `uapi/media/{isp-dji.h,grace.h,cinema.h}` add private `VIDIOC_ISPDJI_*` (7), `VIDIOC_GRACE_*` (4), `VIDIOC_CINEMA_*` (2); `uapi/media/isp_stats_device.h` `IMGIOC_DEQUEUE/ENQUEUE/GET_BUF/PUT_BUF/CONFIG/ADJUST` (magic `'I'`); `uapi/media/line_sync.h` `LINE_SYNC_IOC_CONNECT/DISCONNECT/ROLE_ENUM` (magic `'L'`, `/dev/linesync`).
  - `uapi/media/dji-mrt-device.h` + `dji-media-runtime-device.h`: `MRTCTX_IOC_*` magic `'T'` (BIND/UNBIND/SET_VREG/SET_IQ_TOPO/SET_PARCEL/ENQ_PARCEL/DEQ_PARCEL/ENQ_VREG/DEQ_VREG/DUMP_REG/ENQ_REG_DUMP/DEQ_REG_DUMP), `MRTSCHED_IOC_*` magic `'S'` (SWITCH_CTX/TRIGGER/DEQUEUE/ENQUEUE/BATCH_ENQUEUE/BATCH_DEQUEUE), `MRTCOP_IOC_CONFIG` magic `'C'`, `MRTIOC_CTX_BIND_FDS/UNBIND_FDS/APPLY_IQ_VREG/APPLY_IQ_TOPO/SET_PARCEL/DUMP_REG` magic `'C'`; structs carry **fds** (`mrt_ctx_fd_desc`, `parcel_func_buf_v2.fd`), user pointers (`func_arg`, `time_stat`) and physical address descriptors (`reg_dump_dscr.pa`) — high-value custom ioctl surface (`/dev/mrt_dev` 10:92).
  - `uapi/hw` display helpers (`uapi/video/dji_framebuffer.h`, `dji_panel.h`, `dji_display_timing.h`, `uapi/dji/display/dji_lcdc_common_uapi.h`) define structs/enums only.
- `[LIVE]`/`[STATIC]` GPU/DRM: `/sys/class/drm` has only `version`; no `/dev/dri` directory, `/dev/fb0`, `/dev/mali`, `/dev/pvrsrvkm`; `/sys/module/djidrm` has parameters but no card; `libew_gls.so` (104 MB, stripped, UI/GL library) `DT_NEEDED` includes `libewrte_gfx_soft.11.00.so` and contains no `/dev/dri` strings; `DRM_DJI`/`DRM_DJI_VOP_V4` ioctl definitions (`uapi/drm/dji_drm.h`: `DRM_IOCTL_DRM_DJI_BO_CREATE/DESTROY/GET_ID_TABLE/GET_VSYNC`) are therefore currently unreachable from `su` (no card node) `[LIVE]`+`[HYPOTHESIS]` unless dynamic registration creates one later.
- `[STATIC]` `uapi/linux/dji_csa.h` defines `CSA_IOC_SET_START/GET_CHSTATUS/GET_RESLT/MODE_INIT` (magic `'s'`); no `/dev/csa*` node in `/sys/dev/char` — driver/device mapping gap.

### 6.5 USB gadget, FunctionFS, usbfs

- `[LIVE]` `/sys/class/udc/f9100000.usb`: state `configured`, function `g1`; attributes include writable `soft_connect` (mode 0200) and `srp`; functionfs dirs `/dev/usb-ffs/{adb,bulk,bulk1,bulk4,bulk5,bulk6}` with `ep0/ep1/ep2` 0666 `functionfs`; parent `/dev/usb-ffs` is `device` (readdir denied). `[STATIC]` configfs gadget config is mounted at `/config`/`/sys/kernel/config` but not readable/accessible to `su` (no `configfs` rule); UDC sysfs attributes are generic `sysfs` (su write policy, modes restrict some).
- `[STATIC]` `uapi/linux/usbdevice_fs.h`: standard usbfs `USBDEVFS_CONTROL/BULK/RESETEP/SUBMITURB/REAPURB/CLAIMINTERFACE/IOCTL/RESET/DISCONNECT/CONNECT/ALLOC_STREAMS/...` plus vendor ION additions at lines 226-227: `SUBMITURB_ION_SG _IOWR('U',98,struct usbdevfs_drb)`, `SUBMITURB_ION _IOWR('U',99,struct usbdevfs_urb)`. `/dev/bus/usb/001/001` is `device` and `su` has `usb_device` rw+ioctl; `/sys/bus/usb/devices` shows `usb1`, `usb2`, `2-1` with 11 interfaces.
- Hazard: opening/writing ffs eps or UDC `soft_connect` / gadget config while `adb` is active could disconnect the only host transport or reconfigure USB; do not test.

### 6.6 Block / vold / dm-verity / loop

- `[LIVE]` `/proc/mounts`: `/system` = `/dev/block/dm-0` ro, `/vendor` = `/dev/block/mmcblk0p16` ro; dm-verity enforcing (`androidboot.veritymode=enforcing`, `androidboot.verity=1`), `CONFIG_DM_VERITY=y`; dm-0 inaccessible to `su` (EACCES); `/dev/mapper/control` reachable (device).
- `[STATIC]` block ioctl families: standard `BLKROGET`, `BLKROSET`, `BLKGETSIZE`, `BLKGETSIZE64`, `BLKPG`, `BLKRRPART`, `BLKSSZGET`, `BLKDISCARD`/`BLKZEROOUT`/`BLKWRITERO`, `MMC_IOC_CMD`/`MMC_IOC_MULTI_CMD` (note `MMC_IOC_CMD` config symbol not in autoconf; `mmc_utils` binary uses `0xc048b300` per `lk-boot-and-slot-fallback.md:382`), SCSI `SG_IO` on `sg` if present (no `/dev/sg*` node observed). `su` has blk_file `ioctl read getattr lock map open` only on `block_device`/`vold_device`/`dji_device`; no write.
- `/dev/mmcblk0rpmb` char device (243:0, `device`, rw+ioctl) is separate from `/dev/block`; direct RPMB surface; do not issue RPMB/MMC ioctls.
- `[STATIC]` `uapi/linux/dm-ioctl.h`: `DM_VERSION` (0), `DM_DEV_CREATE` (3), `DM_DEV_REMOVE` (4), `DM_DEV_SUSPEND` (6), `DM_TABLE_LOAD` (9), etc via `/dev/mapper/control`; `DM_VERSION_MAJOR.MINOR.PATCH=4.41.0`. `su` has `CAP_SYS_ADMIN` allowed at SELinux layer and `chr_file device` unrestricted ioctl; whether `DM_DEV_CREATE`/`TABLE_LOAD` succeed under kernel checks or could write through a mapped block device despite `su`'s lack of `blk_file:write` is an untested `[HYPOTHESIS]` (do not test; boot/write hazard).
- Loop/FUSE/zram/nbd: configs absent; `/dev/loop-control`, `/dev/loop*`, `/dev/fuse`, `/dev/zram*` absent. `/dev/block/loop*` file_context exists but no device; no loop surface.
- `force_ro`: `/sys/block/mmcblk0boot0/force_ro` and `boot1` are `sysfs` 0644 value `1`; su policy `sysfs:file` write allows changing to 0, but block write remains SELinux-denied; `dji_services` (via RCE) was separately shown allowed block write; do not flip.

### 6.7 Input/uinput, ashmem/logger, netlink/sockets

- `[LIVE]` `/dev/uinput` 10:223 `device` (intended `uhid_device`); `/dev/input/event0..3` `device` (intended `input_device` read-only); `su` rw+ioctl on both through generic `device`. `[STATIC]` UAPI `uapi/linux/input.h` (`EVIOCGVERSION/EVIOCGID/EVIOCGNAME/EVIOCGBIT/EVIOCGKEY/EVIOCGABS/EVIOCGRAB/EVIOCSFF/…`), `uapi/linux/uinput.h`: `UI_DEV_CREATE 0x00005501`, `UI_DEV_DESTROY 0x00005502`, `UI_DEV_SETUP _IOW('U',3,struct uinput_setup)` (struct 92 B → `0x405c5503`), `UI_ABS_SETUP`, `UI_BEGIN/END_FF_UPLOAD/ERASE`, `UI_GET_SYSNAME`, `UI_GET_VERSION 0x8004552d`. Existing `dji_sys` uses uinput (virtual key/touch); prior `sendevent` tests in `n3-root-and-persistence.md`.
- `[LIVE]` `/dev/ashmem` 10:109 (`device`, 0666; `CONFIG_ASHMEM=y`), `/dev/log_main` 10:108, `log_radio` 10:106, `log_events` 10:107, `log_system` 10:105 (`device`, 0600; `ANDROID_LOGGER=y`); `su` can open/ioctl/read/write these via `device` rule (log spoofing/exposure; ashmem surface). No `/dev/dma_heap`.
- `[LIVE]` network: `/proc/net/protocols` shows `KEY`, `PACKET`, `UNIX` (114 sockets), `UDP-Lite`, `PING`, `RAW`, `UDP`, `TCP`, `NETLINK` (20 sockets); `/proc/net/netlink` lists protocol families 0,4,6,7,9,10,12,15. Device `/dev/net/tun` absent (CONFIG_TUN absent). `su` policy permits `tcp_socket`, `udp_socket`, `rawip_socket`, `unix_stream_socket`, `unix_dgram_socket`, `netlink_route_socket`, `netlink_kobject_uevent_socket` on self (and `allowx` limits socket ioctls to standard `SIOC*`); `CAP_NET_RAW`/`NET_ADMIN` not allowed by SELinux, no `packet_socket`/generic-netlink class rule. `/dev/socket` UNIX sockets mostly EACCES; `property_socket` and `logdw_socket` write allowed.

### 6.8 Vendor debug/diag and custom misc surfaces (static UAPI/string map)

| Node(s) | ABI source / static evidence | Surface notes |
|---|---|---|
| `/dev/dji_display` | `uapi/video/dji_display.h` (magic `'D'`, 0x00–0x80) | VOP/panel/timing/power/backlight/frame push/pop, property get/set; user-provided unions; display hardware hazard; clients `dji_glasses`, `test_disp` |
| `/dev/dji_c2d` | `uapi/video/dji_c2d_uapi.h` (magic `'C'`, 0x0–0x6,0x10,0x20) | 2D accelerator instances, register-group flush (`reg_array[MAX_C2D_REG_WRITE_NUM][2]`), power/scaler/batch commands; `c2d_ut` client |
| `/dev/dji_video_in` | `uapi/video/dji_video_in_uapi.h` (magic `'I'`, 0x01–0x35) | Bridge source power/HPD/data and **FW upgrade**; external LT7911D/LT6911UXC; hardware/FW hazard |
| `/dev/dji_vtx` | `uapi/media/dji_vtx_uapi.h` (magic `'V'`, 0–5) | Sync protocol get/put/set-command, HD mode, clock mode; RF/clock/VTX-adjacent, receive-only rule |
| `/dev/mrt_dev` | `uapi/media/dji-mrt-device.h`, `dji-media-runtime-device.h` (magics `'T'`,`'S'`,`'C'`) | Context bind/unbind fds, vreg/IQ topology, parcel enqueue/dequeue, register dump (`pa`), scheduler/trigger; complex fd/pointer surface |
| `/dev/linesync` | `uapi/media/line_sync.h` (magic `'L'`) | Connect/disconnect/role enum; camera line sync |
| `/dev/pinctrl-dji` | `uapi/linux/pinctrl-dji.h` | Pinmux get/set, GPIO get/set; hardware pin/power/reset hazard |
| `/dev/pps-dji-gpio` | `uapi/linux/dji-pps-gpio.h` (magic `'p'`) | Time/UTC/SSFN/global delta/master role get/set |
| `/dev/fg_pm` | `uapi/misc/fg_pm.h` (magic `'F'`) | FG RPM get/put/auto/suspend/keepalive |
| `/dev/oct`, `/dev/peri-timestamp` | `uapi/linux/oct_uapi.h` | System/peripheral time counter and delta queries |
| `/dev/tzasc` | `uapi/misc/dji-tzasc.h` (magic `'t'`, 0x87–0x89) | TZASC region configure/disable (`port, region, base, top, sec_attr, ns_device_access`) |
| `/dev/unrd` | `uapi/misc/dji-unrd.h` (magic `'u'`, 0x80–0x88) | Env key/value get/set/delete/clear/flush/open/close; backed by env partition; state mutation hazard |
| `/dev/dji_kevent`, `/dev/dji_khms` | `include/linux/dji_knotify.h`, `include/linux/kernel_exception.h` | Kernel event/HMS notification messages (`KEVENT_DJI_HUNGTASK 0xabcd0101`, `TZASC 0xabcd0701`, `KHMS_PERF_* 0x1900…`); clients `dji_sys`, `vold`; no ioctl header found |
| `/dev/sysak` | no UAPI; `dji_kmemleak` binary strings/disasm | Memleak/diagnostic ioctls (`0xc0a8010a`, `0xc010010d`, `0x010e` candidates); world-rwx node; debug surface |
| `/dev/fmem` | no UAPI; `Image_k2` strings @0x41f2ec | Physical memory `xlate`/`copy_to_user` driver; read path indicated; write/mmap unknown |
| `/dev/tzlog` | no UAPI; `dji_sec` strings | TZ debug log read path (`open /dev/tzlog failed`, `read tzlog failed`); sysfs `tzdbg/optee/level` writable |
| `/dev/icc_dev`, `/dev/cam_uio`, `/dev/cam_data_intf`, codec/misc camera nodes | no UAPI headers found; test binaries (`test_icc2`, `vsi_*testdec`, `e3t_*testenc`, `dsp_dma_test`, `c2d_ut`, `test_disp`) | Large custom ioctl/mmap surface; static RE gap (§9) |

---

## 7. `/proc` and `/sys` exposure from `su:s0`

### 7.1 `/sys`

- `[LIVE]` Readable/listed: `/sys/class` (57 entries), `/sys/module` (115), `/sys/dev/char` (226 symlinks), `/sys/dev/block` (33), `/sys/class/misc` (59), `/sys/class/{video4linux,input,i2c-dev,sound,tee,tzdbg,watchdog,...}`, `/sys/devices`, `/sys/bus/platform/{drivers,devices}`, `/sys/bus/i2c/devices`, `/sys/bus/usb/devices`, `/sys/firmware/devicetree/base` (`/proc/device-tree`), `/sys/class/tzdbg/optee/level` (`1`), `/sys/class/tzdbg/tzlog/dev` (`242:0`), `/sys/class/tee/*/{dev,implementation_id}`, `/sys/class/udc/f9100000.usb/*`, `/sys/module/*/parameters/*`.
- `[LIVE]` **Writable per policy** (`sysfs:file/dir` rw): `/sys/module/*/parameters/*` (label `sysfs`, most `0644 root`; e.g., `binder/parameters/debug_mask`, `binder/alloc`, `vc_decoder/parameters/irq`, `dmatest/parameters/run`, `ccree/parameters/sec_disable` (0600 root), `kernel/parameters/panic`, `panic_on_warn`, `drm/parameters/debug` (0600), `uvcvideo/parameters/*`, `dji_lcdc/*`, `djidrm/*`); `/sys/kernel/kexec_crash_size` (`0644`), `profiling`, `/sys/class/tzdbg/optee/level` (`0644`), `/sys/block/mmcblk0boot{0,1}/force_ro` (`0644`, value 1). Writes were **not** performed; potential DoS/state change.
- `[LIVE]` Readable only / other: `/sys/kernel/vmcoreinfo` (`0444`, sysfs), `/sys/kernel/{fscaps,kexec_loaded,kexec_crash_loaded,profiling,vmcoreinfo}`, `/sys/fs/ext4`, `/sys/fs/cgroup`, `/sys/fs/nullfs`; `/sys/kernel/security` exists empty (no files listed).
- `[LIVE]` Denied to `su`: `/sys/kernel/debug` (listing; debugfs dir has `search` only, no generic debugfs file allow; `debugfs_trace_marker` write rule exists but `/sys/kernel/debug/tracing/trace_marker` absent and FTRACE/FUNCTION_TRACER off), `/sys/kernel/config` and `/config` (configfs; no `configfs` allow), `/sys/fs/pstore` (pstore), `/sys/fs/selinux` (selinuxfs; `enforce` read denied), `/sys/kernel/{uevent_helper,notes}`, `/sys/class/{leds,rtc,android_usb}` listing, `/sys/block/dm-0/*`, `/dev/bus/usb` directory, `/dev/mapper` directory.
- `[STATIC]` Note `CONFIG_SECURITY_SELINUX_DISABLE=y`: SELinux policy can be disabled at boot only via `selinux=0`/disable path; `/sys/fs/selinux` not writable by `su` (policy allows only `selinuxfs:file getattr`), and `selinux.reload_policy` property handling is separate (see `n3-property-gated-daemons.md`).

### 7.2 `/proc`

- `[LIVE]` Accessible: `/proc/cmdline`, `/proc/mounts`, `/proc/devices`, `/proc/net/{protocols,netlink,dev,route,…}` (specific files via `proc_net:file` read; `/proc/net` dir itself is `self/net` and readable), `/proc/self/status`, `/proc/self/attr/current`, `/proc/self/maps`, `/proc/self/mountinfo`, `/proc/self/limits`/`cgroup`/`stat` (self), `/proc/sys/kernel/perf_event_paranoid` (`proc_perf`, value `2`), `/proc/sys/kernel/kexec_load_disabled` (`proc`, value `0`), `/proc/sys/kernel/printk` (`4 4 1 7`), `/proc/sys/vm/panic_on_oom` (0), `/proc/keys`, `/proc/sched_debug`, `/proc/kpageflags` (0400 root), `/proc/slabinfo` (0640 root:log; su in group 1007), `/proc/self/pagemap` (0400 root).
- `[LIVE]` Denied/absent: `/proc/version`, `/proc/config.gz` absent, `/proc/kallsyms`, `/proc/modules`, `/proc/misc`, `/proc/iomem`, `/proc/stat`, `/proc/meminfo`, `/proc/loadavg`, `/proc/filesystems`, `/proc/kmsg`, `/proc/sysrq-trigger`, `/proc/timer_list`, `/proc/zoneinfo`, `/proc/self?` non-self PIDs (e.g., `/proc/2750` EACCES; see `n3-explore-duss-state-audit.md`); `/proc/kcore` absent. `/proc/sys/kernel/{core_pattern,kptr_restrict,dmesg_restrict,modprobe,modules_disabled,randomize_va_space,sysrq,poweroff_cmd,hostname,domainname,...}` return EACCES (labels not in `su` read allow), while many generic `proc` sysctls are listed under `u:object_r:proc:s0` (`panic`, `panic_on_warn`, `panic_print`, `hung_task_panic`, `softlockup_panic`, `hardlockup_panic`, `watchdog`, `watchdog_thresh`, `kexec_load_disabled`, `printk`, `cad_pid`, etc.) and are **writable per `su proc:file` rw policy** (`[LIVE]` labels/modes + `[STATIC]` policy). `kexec_load_disabled=0` live; `CAP_SYS_BOOT` denied by SELinux `[STATIC]`.
- `[LIVE]` `/sys/kernel/vmcoreinfo` is readable `0444`; `CONFIG_KALLSYMS_ALL=y` and KASLR off (`RANDOMIZE_BASE` absent) mean address leaks from proc/sysfs would be deterministic if not otherwise restricted. `/proc/kallsyms` itself denied.

---

## 8. Privilege boundaries and CVE applicability

### 8.1 Root (`su:s0`) → kernel / secure world

- **Kernel memory / physical memory:** `/dev/mem` (device label, policy rw+ioctl, `CAP_SYS_RAWIO` allowed) with `DEVMEM=y` and no `STRICT_DEVMEM`; vendor `DEVMEM_ADDR_LIMIT`/`DJI_STRICT_MEM` could restrict ranges, and DT marks ION reserved region `no-devmem-limit`; `/dev/fmem` physical-memory read driver; `/proc/kpageflags`/`/proc/self/pagemap` readable; `/sys/kernel/vmcoreinfo` readable. This is the highest-impact unresolved boundary (`[LIVE]`+`[STATIC]`+`[HYPOTHESIS]` for limit semantics; no test performed).
- **Custom kernel ioctl surface:** ~80 misc/char nodes, almost all reachable via generic `device:chr_file` rw+ioctl, many custom out-of-tree drivers with user pointers/fds/register blobs and no public source/UAPI (display, camera pipeline, codecs, MRT scheduler, icc, sysak, tzlog, fmem, cam_uio). Potential root→kernel bugs; no fuzzing allowed.
- **Kernel configuration/control:** generic sysfs rw (`sysfs:file`) and generic proc sysctls rw (`proc:file`): module parameters, `force_ro`, `panic`/`panic_on_warn` sysctls, `perf_event_paranoid`, `kexec_crash_size`, `tzdbg/level`; `PANIC_ON_OOPS=1` makes malformed operations reboot the unit; `WATCHDOG_OPEN_TIMEOUT=0`.
- **Standard kernel subsystems reachable:** Binder (`binder,hwbinder,vndbinder`, 0666), FunctionFS (`ep0/1/2` 0666, active adb gadget), evdev/uinput, V4L2/media/display, usbfs (with vendor ION URB ioctls), I2C/UART/GPIO (actual label `device`), DM control (`/dev/mapper/control`), `IO_URING` syscalls, `USER_NS`/namespaces, TEE and ION; block writes denied by SELinux (`block_device:blk_file` no `write`), module load blocked by missing `CAP_SYS_MODULE` and no `module_load` allow, kexec/reboot blocked by missing `CAP_SYS_BOOT`.
- **Secure-world/TEE boundary:** `/dev/tee0` + `/dev/teepriv0` (OP-TEE OS 3.2, public-login TAs), `/dev/tzasc` TZASC region configuration, `/dev/tzlog` + `/sys/class/tzdbg/optee/level`, `/dev/mmcblk0rpmb` (RPMB), `/dev/unrd` (env / anti-rollback / slot state), `/dev/mem`+`TZOS`/`ATF`/`sec_rsv` reserved-memory regions (`no-map`; hardware TZASC may block non-secure access), ION carveout heap shared with TEE clients (`heap mask 4`). Prior TA reports already proved public-login TEE oracles; TZASC/RPMB/UNRD writes are explicitly out of scope/forbidden.

### 8.2 Known CVE applicability (base 5.4.123-rt59, vendor build 2026-03-25)

**Caveat:** The archived kernel is an old stable base (`5.4.123`, Jan 2021) built by vendor in Mar 2026; `ro.build.version.security_patch=2018-09-05` is a stale framework property, not a kernel patch manifest; no vendor backport list or live source is archived. All applicability claims below are `[EXTERNAL]` + `[HYPOTHESIS]` unless a prior finding measured a behavior. Config-gated exclusions are `[STATIC]`.

| CVE / issue | Subsystem | Known affected range / basis | Relevance on this unit |
|---|---|---|---|
| CVE-2025-21871 | Linux `tee`/OP-TEE supplicant wait loop | Affected 4.12–5.4.291 etc. per prior report | Base 5.4.123 in range; vendor built 2026-03, backport unknown; supplicant RPC hang can make client unkillable/D-state; prior `n3-explore-optee-supplicant.md` H9; directly relevant if `/dev/tee0` RPC path is driven (do not test) |
| CVE-2021-44733 | Linux `tee_shm_get_from_id` UAF | 4.20–5.4.170, 5.10.89, 5.15.12 per prior report | Base in range; SHM register/free ioctls reachable from `su`; backport unknown |
| CVE-2022-50080 | Linux `register_shm_helper` integer overflow | 4.20–5.4.211 etc. per prior report | Base in range for `TEE_IOC_SHM_REGISTER` user-buffer path; live `0xc018a409` returned EINVAL in prior probe, but avoid hostile lengths on any TEE SHM path |
| CVE-2021-47087 | `tee: optee` page free error path | 5.4.140–5.4.168 per prior report | Post-dates 5.4.123; likely not applicable unless vendor backported |
| CVE-2019-1010292…98 | OP-TEE OS ≤3.3.0 | Prior report; device reports OP-TEE 3.2 | Version in range; whether DJI backported fixes in OP-TEE OS 3.2 unknown |
| CVE-2022-47549 | OP-TEE OS <3.20 EM fault injection | Prior report | Requires physical EM fault capability; out of remote/su scope |
| CVE-2026-99024 | Linux `optee_probe` ordering race | Prior report; candidate on old base | Vendor `vcom` patch may alter ordering; unverified |
| CVE-2023-20938, CVE-2022-20421 | Android Binder UAF/race classes | Android kernel fixes 2022–2023; base 5.4.123 predates | Binder devices reachable from `su` (`binder,hwbinder,vndbinder`); vendor 2026 build likely carries Android patches but no manifest; applicability unverified |
| CVE-2022-29582 | Linux `io_uring` use-after-free | Pre-5.17.3 / stable backports (5.4.188-era); base 5.4.123 predates | `CONFIG_IO_URING=y`; syscall reachable from `su`; vendor backport unknown |
| CVE-2022-0185 | Linux legacy `fs_context` heap overflow via unprivileged user namespaces | 5.4+ before 5.4.173-era fix; base 5.4.123 predates | `CONFIG_USER_NS=y`; `su` has `CAP_SYS_ADMIN`; vendor backport unknown; do not test |
| CVE-2021-33909 | Linux `seq_file` size_t overflow | 3.16–5.13; fixed 5.4.134/5.13.4-era | Base 5.4.123 predates; userns enabled; candidate; unverified |
| CVE-2021-22555 | Netfilter xtables heap OOB | Pre-5.12-era | Config-gated: `IP_NF_IPTABLES`/`NETFILTER_XTABLES` not enabled (only `NETFILTER` core/netlink-log); likely **not applicable** `[STATIC]` |
| CVE-2022-0847 (Dirty Pipe) | Pipe/splice | Introduced 5.8 | Not in 5.4 base; **not applicable** |
| CVE-2023-0386 / CVE-2024-1086 / CVE-2023-32233 | OverlayFS / nftables | Newer/config-gated | `OVERLAY_FS`, `NF_TABLES` absent; **not applicable by config/version** `[STATIC]` |
| CVE-2021-3490 / CVE-2021-31440 etc | eBPF verifier | Requires `CONFIG_BPF_SYSCALL` | `BPF_SYSCALL` absent; **not applicable** `[STATIC]` |
| CVE-2021-26708 | vsock | Requires `CONFIG_VSOCKETS` | `VSOCKETS` absent; **not applicable** `[STATIC]` |
| CVE-2023-41325 (OP-TEE 3.20–3.21 double free), CVE-2025-46733 (OP-TEE 4.5.0 TA RPC) | OP-TEE OS | Version-specific | Device reports 3.2; **not version-matched**, but CVE-2025-46733's “untrusted supplicant responses can fault a TA” principle remains relevant to H9 hazard |

**Mitigation snapshot:** `[STATIC]` SELinux enforcing, `STRICT_KERNEL_RWX`, `STRICT_MODULE_RWX`, `STACKPROTECTOR_STRONG`, `VMAP_STACK`, `SECCOMP_FILTER`, `ARM64_PAN/UAO/PTR_AUTH` configured; **absent/weak:** no KASLR, no `HARDENED_USERCOPY`, no slab freelist random/hardening, no module signature enforcement, `PANIC_ON_OOPS=1` (availability/reboot hazard), generic `device` labels + broad `su` file policy. `[LIVE]` userland has `Seccomp:0`, `NoNewPrivs:0`.

---

## 9. Gaps and limitations

1. **Live kernel source/image mismatch:** archived `/system/bin/Image_k2` is build `#3` (12:25:01); live kernel is build `#4` (12:27:08). `kheaders.ko` compile.h matches live `#4` exactly, so config is reliable, but source/disassembly of the live #4 kernel image and vendor patches is not in the archive. Strings from `Image_k2` #3 (`fmem`, `dji_breakpoint`, `tty_sec`, etc.) are indicative only; e.g., `sysak`/`tzasc`/`tzlog` strings were not found in #3, though nodes/UAPI/DT exist live.
2. **Config source limit:** `/proc/config.gz` absent (`IKCONFIG_PROC` off); `compatibility_matrix.xml` lists required VINTF configs, not actual runtime config, and was not used as source. `CONFIG_DEVMEM_ADDR_LIMIT`, `CONFIG_DJI_STRICT_MEM`, `no-devmem-limit`, and `CONFIG_DJI_BPF` semantics/code are not in the archives.
3. **`/dev` labeling root cause unknown:** live labels are mostly `device:s0` while file_contexts intend specific types; whether due to ueventd/restorecon omission or policy build mismatch was not established (read-only). `/dev` readdir is denied, so non-sysfs nodes could not be exhaustively inventoried (nodes enumerated from sysfs + direct known paths; 146 live node contexts captured).
4. **Unmapped custom driver ABIs:** no UAPI/headers found for `sysak`, `fmem`, `tzlog`, `icc_dev`, `cam_uio`, `cam_data_intf`, codec misc (`codec-*`, `hantrodec`, `hx280`, `vc8000ej_pm`), image pipeline blocks (`dji_mctf_v2`, `dji_gdc_v2`, `dji_hardlink_drv`, `dji_ycc`, `dji_pyrd_*`, `dji_frog`, `dji_pfr`, `dji_rltm`, `dji_rgb_stat`, `dji_ae/af/awb/blc`), `dji_disp_consumer`, `perf_trace`. `dji-csa` UAPI has no observed node. `oct_uapi.h` is mapped but no userspace client found.
5. **CVE backport status unknown:** no vendor patch list/source; `security_patch` property is 2018-09-05; build date 2026-03-25. Do not claim vulnerable or patched from version alone.
6. **No runtime device tests:** no ioctl/open probes on target nodes were done in this track (prior TEE/ION probes are in separate findings; their results were only referenced). `/dev/mem` limit, DM-control behavior, sysfs/proc writes, label root cause and custom ioctl semantics are untested.
7. **GPU/DRM:** no char node currently; `DRM_DJI` ioctls unreachable live; whether display/GPU registration can change at runtime is untested (`[HYPOTHESIS]`). `libew_gls.so` is stripped and uses `libewrte_gfx_soft.11.00.so`.
8. **`/sys/class/{leds,rtc,android_usb}` and `/dev/socket` children:** listing/stat mostly EACCES; content not enumerated.

---

## 10. Safe read-only probes vs hazards and prioritized next steps

### 10.1 Safe read-only probes (no device writes/opens/ioctls)

- **Already executed in this track (safe):** `id`, `cat /proc/self/attr/current`, `uname -a`, `getprop`, `cat /proc/cmdline`, `/proc/mounts`, `/proc/devices`, `/proc/self/status`, `/proc/net/{protocols,netlink,dev,route}`, selected `/proc/sys/kernel/*` reads, `ls/cat` of `/sys/class`, `/sys/dev/char`, `/sys/dev/block`, `/sys/module`, `/sys/module/*/parameters`, DT nodes/properties, `/sys/class/tzdbg/optee/level`, `/sys/class/tee/*/{dev,implementation_id}`, `/sys/block/mmcblk0boot*/force_ro` (read), individual `/dev/<node>` `ls -laZ`, `/sys/class/video4linux/video*/name`, input `uevent`, UDC state/function. No device node was opened by this track.
- **Still safe read-only (metadata/text only):** `ls -laZ` of any remaining known `/dev` node; `ls/cat` of non-device sysfs/proc files (modes/labels/values such as `/sys/module/*/parameters` read-only, `/sys/class/.../uevent`, `/proc/sys` allowed entries, DT properties); `readlink` of symlinks; `getprop`; `/sys/kernel/vmcoreinfo` is a read-only 0444 file but contains kernel symbol/offset info — read only if address disclosure is acceptable. Do **not** read `/dev/kmsg` (blocks/consumes stream), `/dev/tzlog` (could block/side effects), `/dev/watchdog`, TEE/ION devices, or `/dev/mem` as a “probe.”
- **Offline-static only (no device):** finish full CIL expansion including `allowx`/attributes for all `su` rules; inspect archived `ueventd`/init rc to explain `/dev` labels; disassemble client binaries/test tools for custom ioctl numbers/structures; extract UAPI/internal headers from `kheaders.ko` and archive images; parse `precompiled_sepolicy`; compare 0900 vs 1000 kernel module/header deltas.

### 10.2 Gated open/query-only probes (require explicit operator approval; still no writes/fuzzing)

- `/dev/oct` read-only time-counter query (`OCT_GET_*`) or `/dev/ion` heap/ABI query (prior live sweep already answered alloc/share/heap query); `/dev/tee0` `TEE_IOC_VERSION` only is already covered in prior findings and need not be repeated. These still open device nodes and should be gated/reversible.
- `/dev/mem` open-only / read-only address-limit characterization would establish whether `DEVMEM_ADDR_LIMIT` restricts access; however reading physical memory is sensitive and must be an operator-approved experiment, not a casual probe.
- Avoid even gated open on `/dev/watchdog*` (open may arm/reset), `/dev/teepriv0` (single supplicant), `/dev/mmcblk0rpmb`, `/dev/unrd`, `/dev/tzasc`, `/dev/mapper/control`, `/dev/usb-ffs/*/ep0`, `/dev/mem` writes, `/dev/fmem`, `/dev/video*`/media/display (`dji_display` etc), `/dev/i2c-*`, `/dev/gpiochip*`, `/dev/pinctrl-dji`, `/dev/fg_pm`, `/dev/dji_vtx` (RF/TX), `/dev/dji_video_in` (source/FW), `/dev/dji_c2d`, `/dev/mrt_dev`, `/dev/icc_dev`, `/sysfs`/`proc` write paths, or block/DM mutations.

### 10.3 Prohibited under AGENTS receive-only/no-writes (do not attempt)

- Any ioctl sweep/fuzzing/exploit test against `/dev/tee0`, `/dev/teepriv0`, `/dev/ion`, `/dev/mem`, `/dev/fmem`, `/dev/sysak`, `/dev/tzasc`, `/dev/unrd`, `/dev/mmcblk0rpmb`, `/dev/dji_*`, `/dev/video*`/media/display, codec/icc/mrt/cam misc, `/dev/mapper/control`, `/dev/uinput`, `/dev/bus/usb`, FunctionFS endpoints, or block devices.
- Any write/ioctl to `/dev/mem`, `/dev/fmem`, `/dev/tzasc`, `/dev/tzlog`, `/dev/unrd`, `/dev/mmcblk0rpmb`, `/dev/dji_*`, `/dev/i2c-*`, `/dev/gpiochip*`, `/dev/pinctrl-dji`, `/dev/fg_pm`, `/dev/pps-dji-gpio`, `/dev/oct`, `/dev/sysak`, `/dev/watchdog*`, `/dev/uinput`, `/dev/video*`, `/dev/media0`, `/dev/snd/*`, `/dev/ttyS*`, USB gadget/FunctionFS/configfs, sysfs/proc sysctls/module parameters/`force_ro`/`tzdbg/level`, `DM_*`, block devices, or TEE TA/supplicant flows.
- Any RF/transmit-related test (`/dev/dji_vtx`, radio UARTs, TX paths) — AGENTS requires RF receive-only. Any reboot/power/write to boot partitions or RPMB — hazard register R5–R9.

### 10.4 Prioritized next steps

1. **P0 — Static policy/label reconciliation (offline):** determine why live `/dev` nodes are generic `device:s0` (inspect archived `init*.rc`/ueventd/restorecon, compare `plat_file_contexts`/`vendor_file_contexts` against `precompiled_sepolicy`); produce a complete matrix of `su` allowed classes/targets + `allowx` + capability checks. No device access.
2. **P1 — Static ABI catalogue for highest-risk vendor drivers:** analyze `dji_display`, `dji_c2d`, `mrt_dev`/scheduler, `icc_dev`, `cam_uio`/`cam_data_intf`, codec/misc drivers, `sysak`, `tzlog`, `fmem` from archived binaries/libs/headers (and obtain live-build kernel image/source read-only if an approved operator retrieval exists). Focus on copy_from_user, user pointers, fd/ION interactions, size arithmetic, ioctl dispatch bounds.
3. **P2 — Read-only live metadata confirmations (no opens):** finish `ls -laZ`/uevent/DT/sysfs/proc text reads; confirm all node labels and writable-by-mode sysfs/proc entries; check `/sys/module/*/parameters` sensitive callbacks and `force_ro` values without writing; record `/proc/sys` accessible labels/values.
4. **P3 — Operator-gated read-only queries:** only if needed, `/dev/oct` `OCT_GET_*` read-only query, `/dev/ion` heap query (already covered), and a strictly read-only `/dev/mem` limit characterization with explicit approval and recovery plan. Document result and hazard evaluation first.
5. **P4 — Never in this track:** TEE/OP-TEE invoke or supplicant manipulation, TZASC/unrd/RPMB writes, `/dev/mem`/fmem writes, display/camera/power/GPIO/I2C/RF writes, fuzzing/ioctl sweeps, or block/DM changes.

---

**Cross-references (existing coverage, not duplicated here):** [`n3-explore-optee-supplicant.md`](n3-explore-optee-supplicant.md), [`n3-tee-amt-ta.md`](n3-tee-amt-ta.md), [`n3-tee-fw-verify-ta.md`](n3-tee-fw-verify-ta.md), [`n3-live-oracles-2026-12-19.md`](n3-live-oracles-2026-12-19.md), [`n3-explore-display-dvr.md`](n3-explore-display-dvr.md), [`selinux-and-injection.md`](selinux-and-injection.md), [`lk-boot-and-slot-fallback.md`](lk-boot-and-slot-fallback.md), [`n3-operational-hazards.md`](n3-operational-hazards.md), [`ap-entry-surfaces.md`](ap-entry-surfaces.md), [`n3-root-and-persistence.md`](n3-root-and-persistence.md), [`n3-explore-permaroot-writepaths.md`](n3-explore-permaroot-writepaths.md), [`n3-explore-recovery-gaps.md`](n3-explore-recovery-gaps.md).

