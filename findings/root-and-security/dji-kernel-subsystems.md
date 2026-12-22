# DJI kernel subsystems and `/dev/mem` gates (N3 0900)

Offline map of the built-in DJI kernel features selected by the N3 `0900`
`autoconf.h`, the 18 exported `dji_display_*` functions, the `/dev/mem` range
gate and the SELinux runtime-disable hooks. This extends the config/export
inventory in [Runtime SELinux permissive surface](runtime-permissive-surface.md)
and the SELinux injection scope in [SELinux domains and injection](selinux-and-injection.md).

| Field | Value |
|---|---|
| Devices / builds | N3 `e3t_zv300`, fw `01.00.0900`, build `29024` (production kernel + `kheaders.ko`; primary target); N3 `01.00.1000`, build `32056` (`kheaders.ko` only); G3 `e3t_zv902`, fw `01.00.1400`, build `32055` (`kheaders.ko` only); G3 `01.00.1600`, build `38460` (`kheaders.ko` + derived kernel `Image` used for cross-build checks) |
| Date | 2026-12-22 |
| Method | **STATIC** offline analysis only: extract `include/generated/autoconf.h` from the embedded XZ tar in `kheaders.ko`; parse N3 `0900` kallsyms; inspect `__ksymtab`/`__ksymtab_gpl` boundaries; Ghidra 12.2 headless decompilation in a read-only copy of the existing `p3_prodkernel` project; `aarch64-linux-gnu-objdump` disassembly; G3 `1600` `Image` cross-check with the same kallsyms/objdump tools. No ADB, USB, network, hardware or device state was touched. |
| Source | Local research artifacts: `~/.opendji-safe/zv300/gap_run/plaintext/p3/production_kernel_Image.bin` (29,839,360 B, SHA-256 `f4d5fb7034a3098978cb05f72668cb3d1e87e75060dc811f93b2d9cbc4180e6e`), `~/.opendji-safe/zv300/gap_run/index/p3_kernel/production_kernel_Image.bin.csv`, a derived N3 `0900` kallsyms table (85,855 symbols), the four `kheaders.ko` files (`opendji-archive/artifacts/zv300-0900/root/lib/modules/kheaders.ko`, `opendji-archive/artifacts/fw-1000/root/lib/modules/kheaders.ko`, `opendji-archive/artifacts/fw-1400zv902/root/lib/modules/kheaders.ko`, `~/.opendji-safe/g3-1600-full/system/lib/modules/kheaders.ko`), and `~/.opendji-safe/g3-1600-live/sd-os-bundle/Image` (30,068,736 B, SHA-256 `e0a423730e4be93bcae6af076903870bb3a2f2d45ea66f38a87d7c89f847195e`, Linux banner `5.4.123-rt59-g4d0cc6697013-ab38460`). `autoconf.h` SHA-256: N3 `0900`/`1000` `67e1eb212f82f0e45203347b346e1998c4631856a498d904f26fe38bdea17d16`; G3 `1400`/`1600` `1f9b97ae635cf3889868efc6d1c4bf7f0a053d7d19cd2a730493c703ab77a012`. |
| Limitations | The N3 `0900` production image was reconstructed from live physical memory; its freed init window (`_sinittext` `0xffffffc010eb0000` through the init/data range `0xffffffc010f3ffff`) contains zeros/overwritten data, so init-only functions cannot be disassembled from that image. `kheaders.ko` provides headers and config only; it has no `.c` source, no `security/selinux` internal headers and no `include/video/dji_display.h` (despite `dji_disp_consumer.h` including it). Config-to-code attribution is inferred where no source/header reference exists and where all available builds set the option. No live test, module load, `/sys` write or `dmesg` capture was performed here. G3 `1400` and N3 `1000` production kernel images were not available offline. |

Evidence labels follow [Reading the evidence](../README.md#reading-the-evidence):
**LIVE**, **REPLAY**, **STATIC**, **EXTERNAL**, **HYPOTHESIS**, **DISPROVEN**,
**SUPERSEDED**.

## 1. Embedded config matrix

**STATIC** (`include/generated/autoconf.h` extracted from `kheaders.ko`; the
`.ko` files contain an XZ stream at offset `0xfc` in `.rodata`, and the archive
member is `./include/generated/autoconf.h`). `absent` means no `#define` for
that config exists. Empty `include/config/.../*.h` marker files in the archive
are not used as presence evidence. The matrix and export lookup are
reproducible with [dji_config_matrix.py](../../tools/kernel/dji_config_matrix.py)
(tests: [test_dji_config_matrix.py](../../tools/kernel/test_dji_config_matrix.py)).

| Config | N3 `0900` | N3 `1000` | G3 `1400` | G3 `1600` | Notes |
|---|---|---|---|---:|---|
| `CONFIG_DEVMEM` | `1` | `1` | `1` | `1` | `/dev/mem` core |
| `CONFIG_ARCH_HAS_DEVMEM_IS_ALLOWED` | `1` | `1` | `1` | `1` | declaration exists in `arch/arm64/include/asm/io.h`; no `devmem_is_allowed` symbol observed |
| `CONFIG_DEVMEM_ADDR_LIMIT` | `1` | `1` | `absent` | `absent` | N3-only DT `/soc`/`reserved-memory` `/dev/mem` range gate |
| `CONFIG_DJI_STRICT_MEM` | `1` | `1` | `1` | `1` | DT `dji,address_limit` / `remap_pfn_is_allowed` mechanism |
| `CONFIG_STRICT_MEM_DJI_DEFERRED_INITCALL` | `1` | `1` | `1` | `1` | related to `address_limit_init` (`__initcall_address_limit_initdef_early`) |
| `CONFIG_STRICT_DEVMEM` | `absent` | `absent` | `absent` | `absent` | no generic strict `/dev/mem` |
| `CONFIG_IO_STRICT_DEVMEM` | `absent` | `absent` | `absent` | `absent` | no generic I/O strict `/dev/mem` |
| `CONFIG_RT_MON` | `1` | `1` | `absent` | `absent` | N3-only RT runtime/latency/tick monitor |
| `CONFIG_RT_THROTTLE_MON` | `1` | `1` | `absent` | `absent` | N3-only RT throttling monitor |
| `CONFIG_OFFCPU_TRACE` | `1` | `1` | `absent` | `absent` | N3-only off-CPU trace helper |
| `CONFIG_LTCMON` | `1` | `1` | `absent` | `absent` | N3-only per-task block monitor |
| `CONFIG_DJI_KEE_ISR_MONITOR` | `1` | `1` | `1` | `1` | built in on both families |
| `CONFIG_DJI_REG_TRACER` | `1` | `1` | `1` | `1` | built in on both families |
| `CONFIG_DJI_POWER_MONITOR` | `1` | `1` | `1` | `1` | built in on both families |
| `CONFIG_DDR_TRACE` | `1` | `1` | `1` | `1` | built in on both families |
| `CONFIG_DDR_TRACE_DEFERRED_INITCALL` | `1` | `1` | `1` | `1` | related deferred initcall |
| `CONFIG_DJI_BPF` | `1` | `1` | `1` | `1` | header macro/enum change; see §6.8 |
| `CONFIG_DRM_DJI` | `1` | `1` | `1` | `1` | DRM DJI driver |
| `CONFIG_DRM_DJI_VOP_V4` | `1` | `1` | `1` | `1` | VOP option set on all four builds |
| `CONFIG_VIDEO_DJI_VTX` | `1` | `1` | `1` | `1` | VTX video driver |
| `CONFIG_SECURITY` | `1` | `1` | `1` | `1` | LSM framework |
| `CONFIG_SECURITY_SELINUX` | `1` | `1` | `1` | `1` | SELinux built in |
| `CONFIG_SECURITY_SELINUX_DISABLE` | `1` | `1` | `1` | `1` | see §4 |
| `CONFIG_SECURITY_WRITABLE_HOOKS` | `1` | `1` | `1` | `1` | see §4 |
| `CONFIG_SECURITY_SELINUX_DEVELOP` | `1` | `1` | `1` | `1` | |
| `CONFIG_SECURITY_SELINUX_BOOTPARAM` | `1` | `1` | `1` | `1` | |
| `CONFIG_SECURITY_SELINUX_AVC_STATS` | `1` | `1` | `1` | `1` | |
| `CONFIG_SECURITY_SELINUX_CHECKREQPROT_VALUE` | `0` | `0` | `0` | `0` | |
| `CONFIG_SECURITY_SELINUX_SIDTAB_HASH_BITS` | `9` | `9` | `9` | `9` | |
| `CONFIG_SECURITY_NETWORK` | `1` | `1` | `1` | `1` | |
| `CONFIG_SECURITY_PATH` | `1` | `1` | `1` | `1` | |
| `CONFIG_SECURITYFS` | `1` | `1` | `1` | `1` | |
| `CONFIG_DEFAULT_SECURITY_DAC` | `1` | `1` | `1` | `1` | |
| `CONFIG_LSM` | `"lockdown,yama,loadpin,safesetid,integrity"` | same | same | same | config string only; `CONFIG_SECURITY_YAMA` is absent, and earlier N3 SD-OS live observation listed only `capability,selinux` active |
| `CONFIG_SECURITY_YAMA` | `absent` | `absent` | `absent` | `absent` | |
| `CONFIG_RT_GROUP_SCHED` | `absent` | `absent` | `absent` | `absent` | |
| `CONFIG_DEBUG_CREDENTIALS` | `absent` | `absent` | `absent` | `absent` | |
| `CONFIG_KPROBES` | `1` | `1` | `1` | `1` | |
| `CONFIG_DEBUG_FS` | `1` | `1` | `1` | `1` | |
| `CONFIG_KALLSYMS` / `_ALL` / `_BASE_RELATIVE` | `1` / `1` / `1` | same | same | same | |
| `CONFIG_IKHEADERS_MODULE` | `1` | `1` | `1` | `1` | |
| `CONFIG_MODULES` / `CONFIG_MODULE_UNLOAD` | `1` / `1` | same | same | same | |
| `CONFIG_MODULE_SIG` / `_FORCE` / `CONFIG_MODVERSIONS` | `absent` | `absent` | `absent` | `absent` | |
| `CONFIG_INPUT_EVBUG` | `1` | `1` | `absent` | `absent` | N3-only (outside the requested set) |
| `CONFIG_ZRAM` | `absent` | `absent` | `1` | `1` | G3-only |
| `CONFIG_BPF` | `1` | `1` | `1` | `1` | core BPF present; see `CONFIG_DJI_BPF` |
| `CONFIG_BPF_SYSCALL` | `absent` | `absent` | `absent` | `absent` | `__arm64_sys_bpf` is the `-ENOSYS` stub in N3 `0900` |
| `CONFIG_TRACING` / `CONFIG_FTRACE` / `CONFIG_KPROBE_EVENTS` | `absent` | `absent` | `absent` | `absent` | |
| `CONFIG_USB_MON` / `CONFIG_BLK_DEV_IO_TRACE` | `absent` | `absent` | `absent` | `absent` | |

The N3 `0900`/`1000` `autoconf.h` files are byte-identical, as are the G3
`1400`/`1600` files; the two families differ in 18 lines, including the
monitor and `/dev/mem` options above. This corrects any reading that the other
DJI monitor drivers (`DJI_KEE_ISR_MONITOR`, `DJI_REG_TRACER`,
`DJI_POWER_MONITOR`, `DDR_TRACE`) are N3-only: all four builds set them; only
`RT_MON`, `RT_THROTTLE_MON`, `OFFCPU_TRACE`, `LTCMON` and
`DEVMEM_ADDR_LIMIT` are N3-only among the requested options.

## 2. N3 `0900` image and symbol map scope

**STATIC**. `production_kernel_Image.bin` is a raw ARM64 `Image` reconstructed
from the live `/dev/fmem` dump, mapped at `_text = 0xffffffc010080000`
(`image_size = 0x1c75000`, `text_offset = 0x80000`). File offset for a virtual
address in the reconstructed image is `VA - 0xffffffc010080000`. The kallsyms
table decodes to 85,855 symbols. Export boundaries from kallsyms:

- `__ksymtab` (`non-GPL`) `0xffffffc010e2ecc8`..`0xffffffc010e4e7f8`: 5,410 entries.
- `__ksymtab_gpl` (`GPL-only`) `0xffffffc010e4e7f8`..`0xffffffc010e6a140`: 4,707 entries.
- `_etext = 0xffffffc010a30000`; `_sinittext = 0xffffffc010eb0000`;
  `_einittext = 0xffffffc010ee6a40`; `__start_ro_after_init = 0xffffffc010e03828`;
  `__end_ro_after_init = 0xffffffc010e1b808`.

**Limitation (freed init window).** In this live-reconstructed image, the
physical/VA window containing `.init.text`/`.init.data` (the `/proc/iomem`
reserved pad `0xeb0000..0xf3ffff`, `_sinittext` at `0xffffffc010eb0000`) is
overwritten/zeroed; e.g. bytes at `0xffffffc010eb0000` and
`0xffffffc010ed1220` are not valid AArch64 instructions. Symbols in that window
(including `rtmon_init`, `offcpu_trace_init`, `power_monitor_init`,
`dji_isr_monitor_init_async`, `selinux_init`, `address_limit_init`, `fmem_init`)
are listed by kallsyms but their code could not be decompiled from this N3
image. Resident text/data, rodata strings and all BSS/data globals remain usable.
G3 `1600` `Image` has intact init text and is used only as a cross-build check
in the notes below.

## 3. Exported `dji_display_*` API (N3 `0900`)

**STATIC**; all 18 functions are `EXPORT_SYMBOL` (non-GPL) entries in
`__ksymtab` (`__ksymtab_*` at `0xffffffc010e35460`..`0xffffffc010e355f8`,
all before `__start___ksymtab_gpl`), with no export namespace. The companion
`of_dji_display_timings_exist`, `of_dji_display_timings_release`,
`of_get_dji_display_timing` and `of_get_dji_display_timings` exports are
`GPL-only` (`0xffffffc010e5d678`..`0xffffffc010e5d8b8`). G3 `1600` has the same
18 non-GPL names at shifted addresses.

The API declarations for 16 functions are in the `kheaders.ko` member
`include/video/dji_disp_consumer.h`; `include/video/dji_display.h` (included by
that header) and the declarations of `dji_display_mode_equal` /
`dji_display_mode_duplicate` are not in the extracted archive, so their
signatures are inferred from disassembly and `include/video/dji_disp_mode.h`.

| Exported symbol | N3 `0900` VA | Declared / inferred signature | Decompiled behavior (N3 `0900`) |
|---|---|---|---|
| `dji_display_init` | `0xffffffc010441b2c` | `struct dji_disp_consumer *dji_display_init(struct dji_disp_init_cfg *icfg)` | Validates `icfg` and `vop_id`/`port_id`/`plane_id` capability bits; allocates and initializes a consumer object (capability IDs, wait queue at `+0x6e0`, mutex at `+0x730`, global lock, active flag at `+0x768` = 0); returns `NULL` on any invalid/unsupported/allocation path. |
| `dji_display_deinit` | `0xffffffc010442358` | `void dji_display_deinit(struct dji_disp_consumer *disp_con)` | Calls `dji_display_stop`, `disp_dev_deinit` (0xffffffc01044018c), then frees the consumer (`kfree`). |
| `dji_display_start` | `0xffffffc010441ec0` | `int dji_display_start(struct dji_disp_consumer *disp_con)` | Allocates a 0x420-byte `dji_disp_parm`, calls `disp_vop_init` (0xffffffc01043829c) and `disp_vop_aquire_plane` (0xffffffc01043b044), applies cached dirty settings through the `__set_*` helpers, creates/wakes the `__vsync_listener` kthread (`kthread_create_on_node`/`wake_up_process`), sets active=1; returns 0 or a negative error after cleanup. |
| `dji_display_stop` | `0xffffffc010442284` | `void dji_display_stop(struct dji_disp_consumer *disp_con)` | If active: builds a `dji_disp_parm`, calls `__reset_config`, releases the plane, stops the kthread (`kthread_stop`), calls `disp_vop_deinit`, clears active; logs when already inactive. |
| `dji_display_port_ctrl` | `0xffffffc0104423b0` | `int dji_display_port_ctrl(struct dji_disp_consumer *disp_con, bool enable)` | Mutex-protected; returns 0 if state unchanged; if active calls `disp_port_enable` (0xffffffc0104399c0) with a stack `dji_disp_parm`; caches `enable` and sets dirty bit `0x8000000`; returns the helper error. |
| `dji_display_set_timing` | `0xffffffc0104409e8` | `int dji_display_set_timing(struct dji_disp_consumer *, struct dji_display_timing *)` | Mutex; if active calls `__set_timing` (0xffffffc01044094c); caches timing bytes and sets dirty bit `0x4000000`. |
| `dji_display_set_timing_gen` | `0xffffffc010440b28` | `int dji_display_set_timing_gen(struct dji_disp_consumer *, struct dji_display_timing_gen *)` | Mutex; if active calls `__set_timing_gen` (0xffffffc010440a80); copies 40-byte timing-gen block; sets bit `0x2000000`. |
| `dji_display_set_input_src` | `0xffffffc010440c80` | `int dji_display_set_input_src(struct dji_disp_consumer *, struct dji_display_src *)` | Checks source-type bit in mask `*(*(disp_con+0x6d0)+0x1c)`; returns `-EINVAL` (-22) if unsupported; mutex; active helper `__set_input_src` (0xffffffc010440bcc); caches 24 bytes; sets bit `0x1000000`. |
| `dji_display_set_frame_offset` | `0xffffffc010441298` | `int dji_display_set_frame_offset(struct dji_disp_consumer *, uint32_t hoffset, uint32_t voffset)` | Capability bit 3 (`(*(disp_con+0x6d0)+0x18)>>3`) required else `-EINVAL`; mutex; active helper at `0xffffffc010440d4c` (kallsyms name `__set_blending`); caches offsets; sets bit 3. |
| `dji_display_set_crop` | `0xffffffc010441354` | `int dji_display_set_crop(struct dji_disp_consumer *, struct dji_display_crop *)` | Capability bit 2 required else `-EINVAL`; mutex; active helper `__set_crop` (0xffffffc010440e08); caches crop; sets bit 2. |
| `dji_display_set_scale` | `0xffffffc010441410` | `int dji_display_set_scale(struct dji_disp_consumer *, struct dji_display_scale *)` | Capability bit 6 required else `-EINVAL`; mutex; active helper `__set_scale` (0xffffffc010440ebc); caches scale; sets bit 6. |
| `dji_display_set_proc_area` | `0xffffffc0104414cc` | `int dji_display_set_proc_area(struct dji_disp_consumer *, struct dji_display_proc_area *)` | Capability bit 12 required else `-EINVAL`; mutex; active helper `__set_proc_area` (0xffffffc010440f70); caches area; sets bit 12. |
| `dji_display_set_peaking` | `0xffffffc010441580` | `int dji_display_set_peaking(struct dji_disp_consumer *, struct dji_display_peaking *)` | Capability bit 5 required else `-EINVAL`; mutex; active helper `__set_peaking` (0xffffffc01044101c); caches peaking; sets bit 5. |
| `dji_display_set_zebra` | `0xffffffc01044163c` | `int dji_display_set_zebra(struct dji_disp_consumer *, struct dji_display_zebra *)` | Capability bit 8 required else `-EINVAL`; mutex; active helper `__set_zebra` (0xffffffc0104410d0); caches zebra; sets bit 8. |
| `dji_display_set_fcolor` | `0xffffffc0104416f4` | `int dji_display_set_fcolor(struct dji_disp_consumer *, struct dji_display_fcolor *)` | Capability bit 10 required else `-EINVAL`; mutex; active helper `__set_fcolor` (0xffffffc010441184); caches fcolor; sets bit 10. |
| `dji_display_wait_vsync` | `0xffffffc0104417f8` | `int dji_display_wait_vsync(struct dji_disp_consumer *)` | Locks mutex, rejects if inactive (logs, returns `-EINVAL` = -22). If active, calls `init_wait_entry`, `prepare_to_wait_event(&disp_con+0x6e0, &wait, 2)`, `finish_wait(...)`, returns 0. **Static disassembly has no `schedule()` call in this function**; it only enqueues/dequeues the wait entry. The intended vsync blocking semantics are unresolved. |
| `dji_display_mode_equal` | `0xffffffc01048aad8` | inferred `bool dji_display_mode_equal(const struct dji_display_mode *, const struct dji_display_mode *)` | Compares bytes/fields at offsets `+0x14` (32-bit), `+0x18` (64-bit), `+0x20` (32-bit), `+0x28` (64-bit), `+0x30` (64-bit) and returns true only if all are equal; corresponds to a subset of `struct dji_display_mode` timing fields (it ignores `pixclock`, `hskew`, `vscan`, flags and name). |
| `dji_display_mode_duplicate` | `0xffffffc01048b608` | inferred `struct dji_display_mode *dji_display_mode_duplicate(struct dji_display_mode *)` | Allocates via `kmem_cache_alloc` (`DAT_ffffffc010e03d18`, flags `0xdc0`), stores the new pointer in the first word, then `memcpy(new, src, 0x90)`; returns the pointer or `NULL`. No NULL check on `src` is present. |

Related exported timing helpers (GPL-only, not part of the 18): `of_dji_display_timings_exist` 0xffffffc010e5d678, `of_dji_display_timings_release` 0xffffffc010e5d690, `of_get_dji_display_timing` 0xffffffc010e5d8a0, `of_get_dji_display_timings` 0xffffffc010e5d8b8. Internal entry points `disp_dev_init`/`disp_dev_deinit`/`disp_port_enable`/`disp_vop_*` are not exported in `__ksymtab`.

## 4. `/dev/mem`, `/dev/fmem`, `DEVMEM_ADDR_LIMIT` and `DJI_STRICT_MEM`

### 4.1 Device fops and entry points

**STATIC**. The standard `/dev/mem` `mem_fops` at `0xffffffc010ace010` has
`read_mem` (`0xffffffc01052e478`), `write_mem` (`0xffffffc01052e194`),
`mmap_mem` (`0xffffffc01052e780`), `open_port` (`0xffffffc01052e120`) and
`memory_lseek` (`0xffffffc01052e038`). A second `mem_fops` at
`0xffffffc010ac1158` belongs to the separate built-in `fmem` driver ("fmem"
string at `0xffffffc010d4cec0`): `open_mem` (`0xffffffc0104dc328`),
`memory_lseek` (`0xffffffc0104dc34c`), `read_mem` (`0xffffffc0104dc424`) and
`memory_open` (`0xffffffc0104dc3c8`). `fmem_init` (`0xffffffc010ed068c`) is in
the freed init window; its `read_mem` is resident and maps System-RAM pages
through the direct map (`addr - physvirt_offset`) or non-RAM pages through
`__ioremap`, then copies to user space (`copy_to_user`), logging
`"xlate FAIL, p: %lX"` or `"copy_to_user FAIL, ptr: %p"` on failure. It does
**not** call `valid_phys_addr_range`, `range_is_soc_allowed`, or
`remap_pfn_is_allowed`. Its open path checks `capable(17)` (`CAP_SYS_RAWIO`.
`0xffffffc0100b2908` is `capable`) and minor==1. This is why `/dev/fmem` can
read System RAM where `/dev/mem` returns `EPERM`; it is a separate exposure and
is not gated by either `/dev/mem` config.

### 4.2 Common address validators

| Function | N3 `0900` VA | Decompiled/disassembled behavior |
|---|---|---|
| `valid_phys_addr_range` | `0xffffffc0100a1284` | Returns `memblock_is_region_memory(addr, size) && memblock_is_map_memory(addr)` (calls `0xffffffc0101eb644` and `0xffffffc0101eb5c8`). |
| `valid_mmap_phys_addr_range` | `0xffffffc0100a12bc` | Returns true when `(pfn << 12) + size` has no bits above bit 47 (`tst x0,#0xffff000000000000` is zero); `mmap_mem` also checks `pfn`/size overflow before calling it. |
| `devmem_is_allowed` | none | No kallsyms symbol, string or call was found in N3 `0900` or G3 `1600`; only the extern declaration in `arch/arm64/include/asm/io.h` exists. `CONFIG_ARCH_HAS_DEVMEM_IS_ALLOWED=1` is not evidence of a compiled implementation here. |

### 4.3 `CONFIG_DEVMEM_ADDR_LIMIT` `/dev/mem` range gate

**STATIC**, N3 `0900` (and absent in G3 `1600`, matching the config matrix):

1. `read_mem`, `write_mem` and `mmap_mem` call `valid_phys_addr_range` (or
   `valid_mmap_phys_addr_range` for mmap). `read_mem`/`write_mem` return
   `-EFAULT` (-14) when it fails; `mmap_mem` returns `-EINVAL` (-22) when its
   range check fails.
2. When the address passes, the N3 `0900` path checks the DT node named `"soc"`
   (`of_find_node_by_name(NULL, "soc")`; string at `0xffffffc010d57358`) and
   its `"ranges"` property (`0xffffffc010dd8880`). If the requested range is
   inside a `/soc` `ranges` entry, it proceeds to the read/write/mmap body.
   Otherwise it looks for the DT node `"reserved-memory"` (string
   `0xffffffc010cf0a98`), iterates its children and, for a child that has the
   property `"no-devmem-limit"` (`0xffffffc010d57360`) and a valid `"reg"`
   property (`0xffffffc010cc6bd8`), allows a range fully inside that child's
   `reg` range.
3. If neither condition matches, the call goes to
   `range_is_soc_allowed.part.16` at `0xffffffc010a131ec`. That function is
   just `printk("\0013devmem limit: start addr 0x%x size 0x%x ppid(%d) parent(%s)\n")`
   (format `0xffffffc010d57290`, `%s` = parent comm) and returns 0. The callers
   translate 0 to `-EPERM` (-1) for `read_mem`, `write_mem` and `mmap_mem`.
4. `mmap_mem` then calls `remap_pfn_range` (`0xffffffc0101cfaa0`) after the
   gate, so mmap is additionally subject to `CONFIG_DJI_STRICT_MEM` (below).

**Mechanism evidence / config attribution.** G3 `1600` has no
`CONFIG_DEVMEM_ADDR_LIMIT`, no `range_is_soc_allowed` symbol, and no
`"devmem limit"` / `"no-devmem-limit"` strings; its `read_mem` at
`0xffffffc010550374` calls `valid_phys_addr_range` but has no `/soc` or
reserved-memory check. N3 `0900` has both config and code. This is consistent
with the **LIVE** N3 observation that `/dev/mem` System-RAM reads return
`EPERM` from `su:s0` and `dji_services` even without `CONFIG_STRICT_DEVMEM`
([N3 SD-card OS](../firmware/n3-sd-card-os.md)). The exact DT contents for
this N3 unit were not read in this offline pass; which System-RAM ranges are
whitelisted by `/soc`/`reserved-memory` is therefore a remaining live/DT
question.

### 4.4 `CONFIG_DJI_STRICT_MEM` / DT `dji,address_limit`

**STATIC**. The resident globals in N3 `0900` are `addr_limit_num` at
`0xffffffc01181ace0` and `address_limit` at `0xffffffc01181ace8`; both read as
zero/NULL in the N3 live-dump image, so on that captured boot the blocked-range
check returns allowed immediately (`addr_limit_num < 1`). The checking code is:

- `remap_pfn_is_allowed(pfn, size)` at `0xffffffc0104e77dc`. It computes the
  page range `[pfn<<12, round_up(size, 4096) + (pfn<<12)]`. If
  `addr_limit_num < 1`, returns 1. Otherwise it compares the request against
  every `[start, end]` pair in the `address_limit` array; if the request
  overlaps any pair it prints
  `"\0013remap_pfn_is_allowed: address range 0x%llx, 0x%llx can't be accessed\n"`
  (format `0xffffffc010d51840`, function-name string `0xffffffc010ac3888`) and
  returns 0; otherwise returns 1.
- Its only direct callers are `vm_insert_page` at `0xffffffc0101cdcd4` and
  `remap_pfn_range` at `0xffffffc0101cfae4`. Both check the return value and
  jump to an error return of `-EINVAL` (-22) when it is 0 (`0xffffffc0101cdeac`
  and `0xffffffc0101cfd08`). Thus a blocked `dji,address_limit` range makes
  PFN remapping fail with `-EINVAL`, not `-EPERM`.
- The early initcall `address_limit_init` (`0xffffffc010ed1220`, freed init text
  in N3) is the likely parser for `dji,address_limit`; the G3 `1600` `Image`
  has intact init text and its `address_limit_init` at
  `0xffffffc010f010b8` calls `of_find_compatible_node(NULL, NULL, "dji,address_limit")`,
  requires `of_n_addr_cells == 2` and `of_n_size_cells == 1`, reads the `"reg"`
  property (3 cells per interval: 2-cell start + 1-cell size), stores
  `[start, start+size]` pairs in a `kmalloc` array, and logs
  `"address_limit start 0x%llx, end 0x%llx"`; a missing node logs
  `"can't find 'dji,address_limit' compatible"` and a malformed property logs
  `"incorrect format"`.
- This mechanism is present on both N3 `0900` and G3 `1600`, and both have
  `CONFIG_DJI_STRICT_MEM=1` / `CONFIG_STRICT_MEM_DJI_DEFERRED_INITCALL=1`
  while G3 lacks `CONFIG_DEVMEM_ADDR_LIMIT`. The attribution to
  `CONFIG_DJI_STRICT_MEM` is therefore a strong **STATIC** correlation, not a
  source-level compile-time proof (the config has no matching header/source in
  kheaders).

## 5. SELinux runtime disable and writable hooks

### 5.1 What the embedded headers contain

**STATIC**; `kheaders.ko` contains no `.c` files and no `security/selinux/*`
internal headers, and no `include/linux/selinux.h`. The only relevant header is
`include/linux/lsm_hooks.h` (N3 `0900` archive):

- Lines 691–699: under `#ifdef CONFIG_SECURITY_SELINUX_DISABLE`, it defines
  `static inline void security_delete_hooks(struct security_hook_list *hooks, int count)`
  which loops `hlist_del_rcu(&hooks[i].list)` for each entry.
- Lines 704–708: under `#ifdef CONFIG_SECURITY_WRITABLE_HOOKS`,
  `#define __lsm_ro_after_init` (empty), otherwise
  `#define __lsm_ro_after_init __ro_after_init`.

All four builds define both options (see §1). The kheaders archive does not
contain the Kconfig help text or the security/selinux source, so the exact
`security/selinux/hooks.c` implementation is recovered from the N3 binary
instead.

### 5.2 N3 `0900` binary implementation

**STATIC**:

| Symbol / data | N3 `0900` VA | Meaning / evidence |
|---|---|---|
| `selinux_disable` | `0xffffffc01035f9a4` | `int` function; only `bl` call site in the image is `sel_write_disable+0xd8` at `0xffffffc010360954`. |
| `sel_write_disable` | `0xffffffc01036087c` | selinuxfs write handler. Requires `count <= 0xfff` and `*ppos == 0`; `memdup_user_nul`, `sscanf(buf, "%d", &val)` must return 1; zero value is a no-op returning `count`; nonzero calls `selinux_disable(state)` where state is loaded from `selinux_fs_info+0x80`. |
| `selinux_state` | `0xffffffc011780708` | Runtime bytes at this address: `00 01 00 01 01 01 01 00 ...` (`+0 = 0x00`, `+1 = 0x01`, `+2 = 0x00`, `+3 = 0x01`). |
| `selinux_enabled` | `0xffffffc010f7d6a8` | Value `1` in the runtime image; `selinux_disable` writes it to 0. |
| `selinux_hooks` | `0xffffffc010f7d6b0` | Static hook array; `selinux_disable` unlinks 179 entries (stride 40 bytes, total span `0x1bf8`), writing `0xdead000000000122` poison through the unlink loop. |
| `security_hook_heads` | `0xffffffc011777008` | BSS hook-list heads; `selinux_hooks` entries point into these lists. |
| `security_load_policy` | `0xffffffc01036fd10` | At `+0x35c` (`0xffffffc01037006c`) stores `w1 = 1` to `[x21,#3]` (`selinux_state+3`) after `security_load_policycaps`. This proves byte `+3` is the `initialized` flag. |
| `sel_read_enforce` / `sel_write_enforce` | `0xffffffc010360158` / `0xffffffc010360d50` | Read/write byte `+1` of `selinux_state` as enforcing. |
| `sel_read_checkreqprot` / `sel_write_checkreqprot` | `0xffffffc010360050` / `0xffffffc01035fd88` | Read/write byte `+2` of `selinux_state` as checkreqprot. |
| `avc_disable` / `unregister_pernet_subsys` / `exit_sel_fs` | `0xffffffc010354044` / `0xffffffc010900650` / `0xffffffc010362e20` | Called by `selinux_disable` after hook removal; `unregister_pernet_subsys` gets `selinux_net_ops` at `0xffffffc010f7f2e0`. |

`selinux_disable` behavior from decompilation/disassembly:

```text
if (state[3] != 0) return -EINVAL;   // initialized != 0
if (state[0] != 0) return -EINVAL;   // disabled already set
state[0] = 1;
printk("\0016SELinux:  Disabled at runtime.\n");
selinux_enabled = 0;
for each of 179 selinux_hooks entries: unlink from hlist and poison list pointers;
avc_disable();
unregister_pernet_subsys(&selinux_net_ops);
exit_sel_fs();
return 0;
```

**Gate consequences (STATIC):** after normal policy load (`security_load_policy`
sets `selinux_state[3] = 1`), `selinux_disable` returns `-EINVAL` immediately;
the runtime state at `selinux_state` in the analyzed N3 boot has `+3 = 1` and
`+0 = 0`. Thus the `CONFIG_SECURITY_SELINUX_DISABLE` selinuxfs write path is
compiled in, but on a post-policy boot it is gated off by the initialized byte.
This is a static code/runtime-snapshot conclusion; writing
`/sys/fs/selinux/disable` was not tested live here. `selinux_disable` is not
exported in `__ksymtab`.

**`CONFIG_SECURITY_WRITABLE_HOOKS` evidence:** the header makes
`__lsm_ro_after_init` empty. Consistent with that, `selinux_hooks`
(`0xffffffc010f7d6b0`) and `security_hook_heads` are in writable data/BSS,
outside the N3 `.ro_after_init` range
(`__start_ro_after_init = 0xffffffc010e03828`,
`__end_ro_after_init = 0xffffffc010e1b808`), so the inlined
`security_delete_hooks` loop can unlink them at runtime. G3 `1600` has the same
config and symbols (`selinux_disable` at `0xffffffc01035f320`,
`selinux_hooks` at `0xffffffc010fad5f0`, `selinux_state` at
`0xffffffc0117b6648`).

## 6. Monitor and driver subsystems gated by the configs

All addresses below are N3 `0900` `STATIC` symbols unless noted. Exported
symbol classes come from `__ksymtab`/`__ksymtab_gpl` boundaries (§2).

### 6.1 `CONFIG_RT_MON` (N3 `0900`/`1000` only)

Header `include/linux/rtmon.h` is present in kheaders and contains the inline
monitor logic; the binary contains the out-of-line globals/sysfs helpers and
the compiled call sites in the scheduler.

| Symbol / data | VA | Evidence / behavior |
|---|---|---|
| `rtmon_tick_check` | `0xffffffc0100d94e8` | Called from `scheduler_tick` at `0xffffffc0100d9758`. Checks `rtmon_tc_enable`, `task->nvcsw + task->nivcsw` vs cached `rtmon_last_csw`, priority thresholds (compiled constants 10/37/100 ticks for the three priority bands), logs `"RTMON: thread %s(%d) prio(%d) run over %ums, print %d"`, saves exception event `0xabcd0207` with `"rtmon: [task:%s],[prio:%d],[run:%ums]"`, calls `sched_show_task_warn(task, 1)` and resets counter. |
| `__schedule` | `0xffffffc010a1a670` | Contains the inlined `rtmon_overtime_check` path: reads `rtmon_enable`/`rtmon_rt_enable`/`rtmon_ltc_enable` and emits `"RTMON: RT thread %s(%d) runtime overload: %lluus, print %llu"` (`0xffffffc010ccc4f8`) and `"RTMON: RT thread %s latency overload: %lluus, print %llu"` (`0xffffffc010ccc538`). The exact comparison/signal rules are visible in `include/linux/rtmon.h` (header). |
| `rtmon_init_async` | `0xffffffc010196524` | Creates debugfs directory `"rtmon"` (`0xffffffc010cd9060`) and files for enable/runtime/latency/tick_check via `rtmon_create_one` (`0xffffffc01019646c`); sets defaults `rtmon_enable=0`, `rtmon_rt_enable=0`, `rtmon_ltc_enable=0`, `rtmon_tc_enable=1`, `rtmon_rt_print_cn=3`, `rtmon_ltc_print_cn=3`, `rtmon_rt_prio=999`, `rtmon_ltc_prio=999`, `rtmon_rt_max_overtime=2000`, `rtmon_ltc_max_overtime=1000`. |
| `rtmon_simple_get` / `rtmon_simple_set` / `rtmon_comm_get` / `rtmon_comm_set` | `0xffffffc010196b1c` / `0xffffffc0101967f8` / `0xffffffc010196390` / `0xffffffc010196264` | Debugfs get/set helpers and comm string helpers; `rtmon_simple_get` handles node types 0–2, 4–9 and 11–14 and logs `"RTMON: Node type error."` for invalid types. |
| `rtmon_init` / `rtmon_enable` / `rtmon_rt_enable` / `rtmon_ltc_enable` / `rtmon_tc_enable` / `rtmon_rt_pid` / `rtmon_ltc_pid` / `rtmon_rt_max_overtime` / `rtmon_ltc_max_overtime` / `rtmon_rt_print_cn` / `rtmon_ltc_print_cn` / `rtmon_rt_prio` / `rtmon_ltc_prio` / `rtmon_rt_dump_on` / `rtmon_rt_comm` / `rtmon_ltc_comm` | init `0xffffffc010ebecc4`; globals `0xffffffc011264080`, `+0x88`, `+0x90`, `+0x98`, `+0xd0`, `+0x8`, `+0xc0`, `+0xc8`, `+0xa0`, `+0xa8`, `+0xb0`, `+0xb8`, `+0xd8`, `+0xe0`, `0xffffffc011264058`, `0xffffffc011264068` | `rtmon_init` is in the freed init window; globals are BSS. No exported symbols. |

`G3 1600` has no `rtmon*` symbols/strings, matching absent `CONFIG_RT_MON`.

### 6.2 `CONFIG_RT_THROTTLE_MON` (N3 `0900`/`1000` only)

| Symbol / data | VA | Evidence / behavior |
|---|---|---|
| `update_curr_rt` | `0xffffffc0100eca18` | On RT throttling activation logs `"sched: RT throttling activated"` (`0xffffffc010cccb88`), calls `dji_knotify_hms_submit(0x19000007, 1)` (ID `KHMS_PERF_RT_THROTTLE` in `include/linux/dji_knotify.h:31`), `save_exception(0xabcd0206, "rtthrottle: [msg:activated]")` (`0xffffffc010cccbb0`), and dumps/decorates per-CPU RT stats. |
| `__dump_throttled_rt_tasks.isra.64` | `0xffffffc010a0d67c` | Formats per-CPU RT throttle state (`"cpu %d period %llu rt throttling info:"` etc.) into `rt_thro_print_buf` (fallback 0x200-byte stack buffer if allocation fails); for the worst RT task calls `stack_trace_save_tsk`/`stack_trace_snprint`, logs `"rt thro mon failed to dumpstack."` on failure, otherwise `"Calltrace of %s(%d)\n%s"`; calls `send_sig_to_user_async(task, "rt_throttle", sysctl_sched_rt_thro_sig)`. |
| `sysctl_sched_rt_thro_sig` | `0xffffffc010f6192c` (D) | Value bytes in image `0x25` (37); sysctl table points to name string `"sched_rt_thro_sig"` at `0xffffffc010cca4b0` (table entry at `0xffffffc010f5e288`). |
| `rt_thro_print_buf` | `0xffffffc0111472d8` (B) | Output buffer used with per-CPU stride `0x480`; nearby static print counter at `0xffffffc0111472d0` is initialized 3 in the image. |
| `sched_show_task_trace_print` | `0xffffffc0100db798` (T) | Exported by kallsyms as global text but not in `__ksymtab`; disassembly shows a task dump with refcount check on `task+0xae0` and stack/register output. |

`G3 1600` has no `rt_throttle`/`rtmon` symbols/strings, matching absent config.

### 6.3 `CONFIG_OFFCPU_TRACE` (N3 `0900`/`1000` only)

`include/misc/offcpu_trace.h` defines an inline
`offcpu_trace(unsigned long long off_duration)` under `CONFIG_OFFCPU_TRACE`:
it returns unless `offcpu_trace_enable` is nonzero; when `pid_to_trace == 0` or
matches `current->pid` and duration `>= offtime_threshold`, it saves up to 20
stack entries (`save_stack_trace_tsk`) and calls `trace_printk` for the
duration and each `%pS` entry. Binary globals:

| Symbol | VA | Notes |
|---|---|---|
| `pid_to_trace` | `0xffffffc0118192c8` (B) | Read from `__schedule` at `0xffffffc010a1b010`. |
| `offtime_threshold` | `0xffffffc0118192cc` (B) | Read from `__schedule` at `0xffffffc010a1b030`. |
| `offcpu_trace_enable` | `0xffffffc0118192d0` (B) | Read from `__schedule` at `0xffffffc010a1a998`. |
| `offcpu_trace_init` | `0xffffffc010ed0f1c` (init/freed) | Initcall `__initcall_offcpu_trace_init7` at `0xf30108`; strings include `"sched tracer offcpu_trace init"` and `"Failed to create offcpu_trace debugfs at %s/%s"` (`offcpu_trace` debugfs name). |
| `trace_printk` | not in kallsyms | `CONFIG_TRACING`/`CONFIG_FTRACE`/`CONFIG_TRACEPOINTS` are absent; `trace_printk` is not present as a symbol (only `bpf_get_trace_printk_proto`), so the runtime output path when tracing is off is unverified. |

`G3 1600` has no `offcpu*` symbols/strings, matching absent config.

### 6.4 `CONFIG_LTCMON` (N3 `0900`/`1000` only)

Header evidence: `include/linux/sched.h` adds `u64 ltcmon_expire_time` and
`struct hrtimer ltcmon_timer` to `task_struct` under `CONFIG_LTCMON` (observed
offsets in decompilation `+0xb20` and `+0xb28`).

| Symbol | VA | Evidence / behavior |
|---|---|---|
| `ltcmon_timer_fn` | `0xffffffc0102a0ac0` | hrtimer callback: logs `"ltcmon: %s:%d/%d has blocked for %llu us. block reason: task %s"` (`0xffffffc010ce3d18`), calls `sched_show_task`, and if the task appears running logs `"ltcmon: %s:%d/%d is in running state, show on cpu task:"` (`0xffffffc010ce3d60`), dumps the on-CPU task and sends signal 0x25; returns 0. |
| `ltcmon_read` | `0xffffffc0102a10a0` | Reads the task's `ltcmon_expire_time` (via task lookup around `proc` inode) and formats `%lld` using `simple_read_from_buffer`-style helper. |
| `ltcmon_write` | `0xffffffc0102a12e4` | Parses a signed long from user; zero cancels the hrtimer (`ltcmon_expire_time = 0`); nonzero arms/updates `task->ltcmon_timer` with callback `ltcmon_timer_fn` and expires at the parsed value. |
| `ltcmon_operations` | `0xffffffc010a52b80` | File-operations table; the exact procfs registration path was not located in the resident text (likely init/proc setup in the freed init region). No exported symbols. |

`G3 1600` has no `ltcmon*` symbols or strings, matching absent config.

### 6.5 `CONFIG_DJI_KEE_ISR_MONITOR` (all four builds)

Source path string: `drivers/soc/dji/sched_monitor/isr_monitor.c`
(`0xffffffc010d499e1`). DT compatible `"dji,isr-monitor"`
(`0xffffffc010d49b60`), properties `"irq-monitor-period"`
(`0xffffffc010d49b70`) and `"irq-monitor-threshold"`
(`0xffffffc010d49b88`); debugfs/control strings include
`"irq_monitor_period"` (`0xffffffc010d49be0`),
`"irq_monitor_burst_panic"` (`0xffffffc010d49c38`), and the `previous irq_threshold` / `previous irq_monitor_period` messages.

| Symbol | VA | Evidence / behavior |
|---|---|---|
| `irq_monitor_disable` | `0xffffffc0104d0868` | Verifies current CPU id against expected cpu id, removes/cancels per-cpu hrtimer at `0xffffffc010f36de8+cpu`. |
| `irq_monitor_enable` | `0xffffffc0104d08b4` | Sets per-cpu active flag, initialises/arms hrtimer using `irq_monitor_period` (`0xffffffc010f9c348`). |
| `irq_monitor_timer_fn` | `0xffffffc0104d096c` | Sets per-cpu flag, wakes work/thread (`irq_monitor_con` at `0xffffffc010f36e30`), re-arms hrtimer using the global period. |
| `irq_monitor_handler` | `0xffffffc0104d0c88` | Clears per-cpu flag, reads CPU/irq state and calls `hrtimer_check_irq_state_count` (`0xffffffc0104d09dc`). |
| `irq_should_run` / `check_threaded_irq_runtime` / `register_irq_check_handler` | `0xffffffc0104d0854` / `0xffffffc0104d07ec` / `0xffffffc0104d04d0` | Helper/per-IRQ check registration and threaded-IRQ runtime checks; getter/setter handlers for period/threshold/burst-panic are at `0xffffffc0104d046c`..`0xffffffc0104d07ec`. |
| `irq_monitor_period` / `irq_monitor_threads` / `irq_monitor_con` / `start_thread_irq_monitor` | `0xffffffc010f9c348` / `0xffffffc010f9c358` / `0xffffffc010f36e30` / `0xffffffc0118173e0` | Data globals. |
| `dji_isr_monitor_init_async` / `dji_isr_monitor_init` / `dji_isr_monitor_exit` | `0xffffffc010ed00f8` / `0xffffffc010ed0250` / `0xffffffc010ee7734` | Init/exit functions fall in the N3 freed init window. G3 `1600` `Image` has intact init code and shows parsing of the DT properties, creation of five debugfs files via `debugfs_create_file`, `smpboot_register_percpu_thread`, and logging `"isr monitor work with monitor-period(%u), burst-irq-avg(%u)"`. No export in `__ksymtab`. |

G3 `1600` has the same symbols and strings, matching config=1.

### 6.6 `CONFIG_DJI_REG_TRACER` (all four builds)

Header `include/linux/reg_tracer.h` declares `notrace`/`noinline` functions:

```c
noinline int notrace regtracer_ioremap_record(void *phys_addr,
                                              unsigned long size,
                                              void *virt_addr, void *caller);
noinline int notrace regtracer_record(unsigned int op_type,
                                      const volatile void *op_addr);
```

| Symbol | VA | Evidence / behavior |
|---|---|---|
| `regtracer_ioremap_record` | `0xffffffc0104de944` | **NON-GPL** export (`__ksymtab_regtracer_ioremap_record` at `0xffffffc010e46788`). Lazily initializes an rt spinlock (`0xffffffc011819190`) and records `{phys_addr, size, virt_addr, caller}` in a 200-entry static/dynamic I/O-map ring; stores `caller` at +24, increments ring count and wraps by 200 or 0x708 (1800) entries; returns 0 or `-ENOMEM` if no dynamic buffer is available. |
| `regtracer_record` | `0xffffffc0104deab4` | **NON-GPL** export (`__ksymtab_regtracer_record` at `0xffffffc010e467a0`). Per-CPU ring record: reads CPU id, uses per-CPU `rt_info` pointer/`record` count, stores caller `x30`, `op_addr`, and `u16 op_type` at record slots; returns 0 or `-ENOMEM` if not enabled/allocated. `REG_WR_OP=0x0a`, `REG_RD_OP=0x0b` are in the header. |
| `reg_tracer_probe` | `0xffffffc0104dec30` | Parses DT phandle/property (`of_parse_phandle(..., "linux,contiguous-region", 0)`, reads `"reg"` property), requires 4K-aligned addresses, allocates ring buffers with `vmalloc`/`vmap`, initializes `rt_info`/`rt_stat` (`"rt_stat"` at `0xffffffc010d4e2b8`) via `device_create_file`, and logs `"regtracer_buffer_alloc"` messages (`0xffffffc010ac1980`). |
| `reg_tracer_init` / `reg_tracer_exit` / `reg_tracer_driver` / `reg_tracer_match_table` | `0xffffffc010ed087c` / `0xffffffc010ee7810` / `0xffffffc010fa9178` / `0xffffffc010ac1998` | Init/exit are in the N3 freed init window (`__initcall_reg_tracer_initrootfs` at `0xf2f6d0`); driver/match table are resident data. |
| `rt_info` | `0xffffffc011817868` (B) | Per-CPU/ring state used by `regtracer_record`. |

G3 `1600` has the same symbols/exports; both configs set `DJI_REG_TRACER=1`.

### 6.7 `CONFIG_DJI_POWER_MONITOR` (all four builds)

Header `include/linux/power/power_monitor.h` declares the API. All exports are
in `__ksymtab_gpl` (GPL-only), so a non-GPL module cannot use them:

| Symbol | VA | Export table VA / class | Behavior |
|---|---|---|---|
| `power_monitor_register` | `0xffffffc0104d3af8` | `0xffffffc010e5f820` GPL-only | Validates device/name against the global `power_monitor_driver` list (mutex at `+0xa0`); finds existing entry by device name (`dev_name`/DT node) or allocates a callback node via `kmem_cache_alloc` (cache `DAT_ffffffc010e03d10`), copies the device name and stores device, callback, data; returns 0 or `-ENOMEM`/`-EINVAL`/`-EFAULT`. |
| `power_monitor_unregister` | `0xffffffc0104d2c24` | `0xffffffc010e5f838` GPL-only | Finds matching entry, removes/unpoisons list, frees node; returns `-EINVAL`/`-ENOENT` on missing/invalid entries. |
| `power_monitor_log_save` | `0xffffffc0104d46e0` | `0xffffffc010e5f808` GPL-only | Calls `regulator_status_log_save` (0xffffffc0104d4410), `peri_status_log_save` (0xffffffc0104d4208), `clk_status_log_save` (0xffffffc0104d4320), `power_domain_status_log_save` (0xffffffc0104d4040), `io_status_log_save` (0xffffffc0104d4500). |
| `get_all_lists` | `0xffffffc01049df94` | `0xffffffc010e57df8` GPL-only | Returns global list-head pointer array. |
| `clk_status_log_save` | `0xffffffc0104d4320` | `0xffffffc010e51840` GPL-only | Clock status log helper. |
| `regulator_status_log_save` | `0xffffffc0104d4410` | `0xffffffc010e61038` GPL-only | Regulator status log helper. |
| `peri_status_log_save` | `0xffffffc0104d4208` | `0xffffffc010e5e2f0` GPL-only | Peripheral status log helper. |
| `power_domain_status_log_save` | `0xffffffc0104d4040` | `0xffffffc010e5f7d8` GPL-only | Power-domain status log helper. |
| internal probe/init/match | `power_monitor_probe` `0x4d3414`, `power_monitor_init` `0xed066c` (freed init), `power_monitor_driver` `0xf9c518`, `power_monitor_dt_match` `0xac0580` | not exported | Platform driver `power_monitor`, source string `drivers/soc/dji/power/power_monitor.c`; module metadata `power_monitor.license=GPL v2`; logs include `"failed to read pinctrl-range 1"` etc. |

G3 `1600` has the same symbols, all four builds set `DJI_POWER_MONITOR=1`.

### 6.8 `CONFIG_DDR_TRACE` (all four builds)

Headers `include/linux/ddr_trace.h` and `include/linux/ddr_trace_v2.h` define
register offsets (`DDR_TRACE_CFG`, `STOP`, `TIME_MODE`, `FREQ_UPD`,
`DDR_ADDR_BASE`, `DDR_BUF_SIZE`, `RD_CFG`, counters, filter registers, etc.).

| Symbol | VA | Evidence / behavior |
|---|---|---|
| `ddr_trace_probe` | `0xffffffc0107db988` | Platform-driver probe (source `drivers/hwmon/ddr_trace.c`): maps registers, parses DT properties (`heap_id_mask`, `num`, `int_clr_val`, `assert_rst`, `deassert_rst`, `rst_val`, `trace_ctrl`, `is_fpga`, `address_set_region`, `multi_ddrc`, `clock_rate`, `addr_offset`, `trace_ptr_shift`, `base_addr_shift`, `trace_addr_shift`, `dji_mux_clocks`), allocates per-DDR state (`devm_kmalloc`), requests IRQ handler `ddr_trace_handler`, logs `"ddr_trace start"` etc. |
| `ddr_trace_remove` | `0xffffffc0107d9fd4` | Removes/frees driver state. |
| `ddr_trace_handler` | `0xffffffc0107dcd70` | IRQ handler: reads status at base+0x11c and clears at +0x118; on bit 0 logs `"ddr_trace stop, int status is 0x%x"`, on bits 1..2 logs `"ddr_trace overflow, int status is 0x%x"`, resets trace registers via `reset_ddr_trace` (`0xffffffc0107da43c`) and returns 1. |
| `ddr_trace_gen_sync` | `0xffffffc0107da0d4` | Builds a filename ending `DDR_TRACE_SYNC.info` (`0xffffffc010dcf010`), opens it with `filp_open` (`0xffffffc010215180`), writes `"ddr_trace start"`, sys counter, wall clock and boot time via kernel writes, closes via `filp_close`; logs `"ddr_trace: create SYNC file fail: %ld"` on open error. |
| `ddr_trace_init` / `ddr_trace_exit` / `ddr_trace_driver` / `ddr_trace_ids` | `0xffffffc010ed86f4` / `0xffffffc010ee90d4` / `0xffffffc0110ccd30` / `0xffffffc010b3ce40` | Init/exit in freed init window; driver/DT match table in data/rodata. No `__ksymtab` exports. |

G3 `1600` has the same symbols/strings; all four builds set `DDR_TRACE=1`.

### 6.9 `CONFIG_DJI_BPF` (all four builds)

The only config effect visible in kheaders is header-level:

- `include/linux/bpf.h`: under `CONFIG_DJI_BPF`, `__BPF_PROG_RUN_ARRAY` uses
  `preempt_disable()`/`preempt_enable()` around the RCU loop instead of the
  non-DJI `migrate_disable()`/`migrate_enable()`.
- `include/linux/bpf_types.h`: adds
  `BPF_MAP_TYPE(BPF_MAP_TYPE_DJI_PERCPU_ARRAY, dji_percpu_array_map_ops)`.
- `include/uapi/linux/bpf.h`: appends `BPF_MAP_TYPE_DJI_PERCPU_ARRAY` to the
  map-type enum.

In the N3 `0900` binary (`CONFIG_BPF=1`, `CONFIG_HAVE_EBPF_JIT=1`, but
`CONFIG_BPF_SYSCALL` absent):

- `__arm64_sys_bpf` is the weak `-ENOSYS` stub at `0xffffffc0100ce3d4`
  (`mov x0,#-38; ret`), and no `dji_percpu`, `dji_bpf`, `dji_percpu_array_map_ops`
  symbol or string was found in kallsyms/rodata. Generic `bpf_prog_*`/`___bpf_prog_run`
  functions exist, but no BPF map-ops table (`array_map_ops`, etc.) is present.
- G3 `1600` has the same config/binary pattern (`__arm64_sys_bpf` at
  `0xffffffc0100ce3b8` is also `-ENOSYS`, no `dji_percpu` symbols).
- Thus `CONFIG_DJI_BPF` is observable as a header/inline-macro and UAPI enum
  change, but no dedicated BPF map implementation is linked in the inspected
  kernels (attribution limited by the absent BPF syscall implementation).

### 6.10 `CONFIG_DRM_DJI`, `CONFIG_DRM_DJI_VOP_V4`, `CONFIG_VIDEO_DJI_VTX` (all four builds)

**DRM DJI** (`CONFIG_DRM_DJI=1`): source paths include
`drivers/gpu/drm/dji/dji_drm_drv.c`, `dji_drm_gem.c`, `dji_drm_vop.c`,
`dji_drm_plane.c`, `dji_drm_writeback.c`, `dji_drm_debugfs_crtc.c`,
`dji_drm_dw_dsi_host.c`, and `drivers/video/eagle/display/dji_*.c`.
Representative symbols in N3 `0900`:

- DRM device/ioctls: `dji_pdev_probe` `0xffffffc010579884`, `dji_pdev_remove`
  `0xffffffc0105795fc`, `dji_drm_bind` `0xffffffc01057970c`, `dji_drm_unbind`
  `0xffffffc0105796a0`, `dji_drm_register` `0xffffffc010ed35e4` (init/freed),
  `dji_ioctl_drm_bo_create` `0xffffffc01057ac00`, `dji_ioctl_drm_bo_destroy`
  `0xffffffc01057aed4`, `dji_ioctl_drm_get_id_table` `0xffffffc010582f50`,
  `dji_ioctl_drm_get_vsync` `0xffffffc010583320`, `dji_gem_mmap`
  `0xffffffc01057a89c`, `dji_drm_ion_*` `0xffffffc01057a000`..,
  `dji_drm_driver` `0xffffffc010fb5d10`, `dji_ioctls` `0xffffffc010ade2f0`.
  UAPI ioctls are in `include/uapi/drm/dji_drm.h`:
  `DRM_DJI_BO_CREATE`, `DRM_DJI_BO_DESTROY`, `DRM_DJI_GET_ID_TABLE`,
  `DRM_DJI_GET_VSYNC`.
- VOP/display: `dji_vop_bind` `0xffffffc010582a6c`, `dji_vop_unbind`
  `0xffffffc01058169c`, `dji_single_vop_init` `0xffffffc010581b58`,
  `dji_single_vop_deinit` `0xffffffc010581444`, `dji_drm_vop_set_timing_gen`
  `0xffffffc010580480`, `dji_vop_plane_atomic_update` `0xffffffc0105840c4`,
  `vop_reg_write`/`vop_reg_read` `0xffffffc010583740`/`0xffffffc010583754`,
  `vop_probe` `0xffffffc010580b14`, `dji_lcdc_vop_ops`
  `0xffffffc010f8d908`, headers `include/soc/dji/display/dji_lcdc_platform.h`,
  `dji_lcdc_e3t.h`, `dji_lcdc_e4.h`. No `vop_v4`/`vop4` named symbol or
  string is present; both N3 and G3 set `CONFIG_DRM_DJI_VOP_V4=1`, so the
  precise compile-time branches selected by that option cannot be isolated
  from the available builds.

**VTX** (`CONFIG_VIDEO_DJI_VTX=1`): source paths include
`drivers/media/platform/dji/vtx/vtx_core.c`, `vtx_wrap.c`,
`drivers/media/platform/dji/vcam_drv/drivers/platform/e3t/vtx_subdev.c`,
`vtx_wr.c`, `drivers/media/common/vtx_v1_protocol.c` and
`vtx_simple_protocol.c`. Representative symbols: `vtx_probe`
`0xffffffc0106f3718`, `vtx_remove` `0xffffffc0106f1ff8`, `vtx_isr`
`0xffffffc0106f2094`, `vtx_sink_register`/`unregister`
`0xffffffc0106f3c08`/`0xffffffc0106f3c60`, `vtx_attach_source`/`dettach_source`
`0xffffffc010a14aa4`/`0xffffffc010a14958`, protocol ops `vtx_2pin_*`/`vtx_v1_*`/`vtx_simple_*`
(`0xffffffc0106f683c`..`0xffffffc0106f74e4`), writer `vtx_wr_*`
(`0xffffffc01076d8..`), core ops `vtx_core_*` (`0xffffffc0107a328c`..),
`vtx_subdev_create` `0xffffffc01078cef4`, DT match `"dji,vtx"`
(`0xffffffc010b35370`), driver table `vtx_of_table` `0xffffffc010b35330`.
There are 22 non-GPL `vtx_core_*` exports in `__ksymtab` at
`0xffffffc010e4d880`..`0xffffffc010e4da78` (online, deactive, get, put,
register_eof_irq, set_blur_en, set_blur_zone, set_mux_in, set_param,
set_sample_rate, unregister_eof_irq, and 10 `vtx_core_wr_*` helpers). G3 `1600`
has the same config and symbol groups.

## 7. Cross-build observations

**STATIC**, comparing N3 `0900` (production image) with G3 `1600`
`~/.opendji-safe/g3-1600-live/sd-os-bundle/Image` (86,567 decoded kallsyms
symbols; same `_text` base `0xffffffc010080000`):

| Config group | N3 `0900` image | G3 `1600` image | Config match |
|---|---|---|---|
| `CONFIG_RT_MON` / `RT_THROTTLE_MON` / `OFFCPU_TRACE` / `LTCMON` | `rtmon*`, `ltcmon*`, `offcpu*`, `sysctl_sched_rt_thro_sig` present | no such symbols/strings | N3=1, G3=absent |
| `CONFIG_DEVMEM_ADDR_LIMIT` | `range_is_soc_allowed.part.16`, `"devmem limit"`, `"no-devmem-limit"` present | absent | N3=1, G3=absent |
| `CONFIG_DJI_STRICT_MEM` | `remap_pfn_is_allowed` `0xffffffc0104e77dc`, `address_limit_init` present | `remap_pfn_is_allowed` `0xffffffc010509804`, `address_limit_init` present | both=1 |
| `CONFIG_DJI_KEE_ISR_MONITOR` / `DJI_REG_TRACER` / `DJI_POWER_MONITOR` / `DDR_TRACE` | all present | all present | both=1 |
| `CONFIG_DRM_DJI` / `VIDEO_DJI_VTX` / `DRM_DJI_VOP_V4` | all present | all present | both=1 |
| `dji_display_*` exports | 18 non-GPL symbols | 18 non-GPL symbols at shifted addresses | both=1 |
| SELinux disable/writable hooks | `selinux_disable` `0x35f9a4`, `selinux_hooks` `0xf7d6b0`, `selinux_state` `0x11780708` | `selinux_disable` `0x35f320`, `selinux_hooks` `0xfad5f0`, `selinux_state` `0x117b6648` | both=1 |

The derived `~/.opendji-safe/g3-1600-live/sd-os-bundle/Image` differs from
`kernel_dump_full.img` in bytes but has the same export tables/counts (5,418
non-GPL / 4,707 GPL-only); the warm dump is the production reference in
[kernel export matrix](kernel-export-matrix.md). G3 `1600` also confirms the
init-text semantics that are unavailable in the N3 live image: its `selinux_init` initializes enforcing/checkreqprot bytes from
boot parameters, and its `address_limit_init` parses `dji,address_limit`
`reg` intervals as described in §4.4. These are cross-build observations; N3
`0900` resident code and data were used for the N3 conclusions above.

## 8. Remaining unknowns and validation limits

- **N3 `0900` init-only code:** `selinux_init`, `rtmon_init`,
  `offcpu_trace_init`, `power_monitor_init`, `dji_isr_monitor_init_async`,
  `fmem_init`, `address_limit_init`, `dji_drm_register` and related initcall
  bodies are in the freed init window and could not be read from the N3 image.
  Their exact N3 instructions remain unverified; G3 `1600` intact init text is
  supporting evidence only.
- **Runtime `/dev/mem` whitelist:** the N3 DT contents for `/soc` `ranges` and
  `reserved-memory` children with `no-devmem-limit` were not extracted; the
  static code explains the `-EPERM` path but not the exact allowed ranges.
  `addr_limit_num=0`/`address_limit=NULL` in the N3 live dump means the
  `dji,address_limit` block list was inactive in that snapshot; whether the N3
  DT contains the node or whether a later action changes it is open.
- **SELinux disable:** `selinux_disable` is statically gated off after
  `security_load_policy` sets the initialized byte (`selinux_state+3`).
  `sel_write_disable` parsing and error paths were not exercised live; the
  field names come from observed setters/readers, not from `kheaders` source.
- **Monitor control paths:** the exact `/proc` path for `ltcmon_operations` and
  the N3 debugfs registration details for `dji_isr_monitor`/`offcpu_trace` are
  not fully resolved because the relevant init code is in the freed window;
  G3 `1600` init code shows the isr-monitor debugfs creation pattern.
- **Config attribution:** `CONFIG_DJI_STRICT_MEM` vs the `dji,address_limit`
  mechanism, and `CONFIG_DRM_DJI_VOP_V4` vs the VOP code, are inferred from
  config/presence correlation; no build with those options disabled was
  available offline.
- **BPF:** `CONFIG_DJI_BPF` has no located map implementation or `dji_percpu`
  symbol in the inspected images because BPF syscall/map tables are not built
  (`__arm64_sys_bpf` is an `-ENOSYS` stub). A live/compiled test would be needed
  to observe any header-inline effect.
- **G3 `1400` / N3 `1000`:** no production kernel image was available for local
  decompilation; only their embedded configs were compared. The N3 `1000`
  config is byte-identical to `0900`, and G3 `1400` to `1600`.
