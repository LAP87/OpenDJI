# Kernel export matrix: N3 0900 vs G3 1400/1600

Offline inventory of exported kernel symbols (non-GPL `__ksymtab` and GPL-only
`__ksymtab_gpl`), table hashes and `kheaders.ko` vermagic/config for the
available N3 and Goggles 3 kernel artifacts. This extends the N3 `0900` export
summary in [Runtime SELinux permissive surface](runtime-permissive-surface.md#32-kheadersko-and-full-kallsyms)
and records the G3 export check that was still open there.

| Field | Value |
|---|---|
| Devices / builds | N3 `e3t_zv300`, fw `01.00.0900`, build `29024` (production kernel + `kheaders.ko`); N3 `01.00.1000`, build `32056` (`kheaders.ko` only); G3 `e3t_zv902`, fw `01.00.1400`, build `32055` (crash `Image_k2` + `kheaders.ko`); G3 `01.00.1600`, build `38460` (production kernel warm dump, crash `Image_k2` + `kheaders.ko`) |
| Date | 2026-12-22 |
| Method | **STATIC** offline parsing with [kernel_exports.py](../../tools/kernel/kernel_exports.py): raw ARM64 `Image` header/banner check; base-relative kallsyms boundary lookup (`__start___ksymtab`, `__stop___ksymtab`, `__start___ksymtab_gpl`, `__stop___ksymtab_gpl`); `__ksymtab`/`__ksymtab_gpl` PREL32 and absolute-pointer entry parsing with count/name/namespace/value validation; ELF `.modinfo` and embedded XZ tar extraction from `kheaders.ko` for vermagic and `autoconf.h` hash. No hardware, ADB, USB or network access; no new live runs. |
| Source | Local research artifacts outside the repository (paths and SHA-256 below); parser and tests in this repository. G3 `1600` `kernel_dump_full.img` was captured from a live unit on 2026-12-20 (recorded in the local `g3-1600-live` manifest and [ZV902 firmware matrix](../firmware/zv902-firmware-matrix.md)); this page's analysis of that saved dump is **STATIC**. |
| Limitations | Offline only; does not load a module or test runtime symbol resolution. Raw ARM64 `Image` files have no ELF section table, so table spans are derived from kallsyms boundary symbols; `table_sha256` hashes the raw table bytes. `kheaders.ko` carries `autoconf.h` (selected config hash) but no `.config` or `Module.symvers`; no symbol CRCs (`CONFIG_MODVERSIONS` absent). G3 `1400` production kernel was not available offline (see §5), and no N3 `1000` image was available. |

Evidence labels follow [Reading the evidence](../README.md#reading-the-evidence):
**LIVE**, **REPLAY**, **STATIC**, **EXTERNAL**, **HYPOTHESIS**, **DISPROVEN**,
**SUPERSEDED**.

## 1. Export format finding (PREL32 vs absolute pointers)

The workplan calls for PREL32 parsing. Both layouts occur in these artifacts, and
the parser handles both:

- **N3 `0900` production and G3 `1600` production kernels** (`production_kernel_Image.bin`,
  `kernel_dump_full.img`) use the **24-byte absolute-pointer** `struct kernel_symbol`
  layout (three 64-bit fields: value, name, namespace). Their embedded
  `autoconf.h` does **not** define `CONFIG_HAVE_ARCH_PREL32_RELOCATIONS` (**STATIC**).
  Entry spans are exactly `count * 24` bytes (`__ksymtab` and `__ksymtab_gpl`
  boundaries coincide or align exactly).
- **G3 `1400` and `1600` crash kernels `Image_k2`** use the **12-byte PREL32**
  layout (`value_offset`, `name_offset`, `namespace_offset`, signed 32-bit
  offsets relative to each field address; `namespace_offset == 0` means no
  namespace). Entry spans are exactly `count * 12` bytes. Their `kheaders.ko`
  config (built for the production kernel) lacks
  `CONFIG_HAVE_ARCH_PREL32_RELOCATIONS`, so the parser records
  `export_format_matches_config=false` for `Image_k2`; the `utsrelease`
  still matches (`...-ab32055` for 1400, `...-ab38460` for 1600). Do not use the
  production `kheaders.ko` config to infer the crash kernel's export layout.

Synthetic unit tests cover contiguous kallsyms-bounded tables in both layouts,
including namespace offsets and a structural fallback scan.

## 2. Image inventory and export counts

All rows are **STATIC** offline measurements. Counts are parsed entries; all four
images have zero duplicate export names and all names/values validate.

| Label | Image / role | Size (B) | Image SHA-256 | Layout | non-GPL | GPL-only | Total |
|---|---|---|---:|---|---:|---:|---:|
| `n3-0900` | N3 `0900` production `production_kernel_Image.bin` | 29,839,360 | `f4d5fb7034a3098978cb05f72668cb3d1e87e75060dc811f93b2d9cbc4180e6e` | abs64 | 5,410 | 4,707 | 10,117 |
| `g3-1400-k2` | G3 `1400` crash `Image_k2` | 5,212,168 | `bbde599e351eb377dcee4aa3208dc8e45a2dcf1b75c0564ff524daadf1f5a353` | PREL32 | 2,372 | 2,309 | 4,681 |
| `g3-1600-k2` | G3 `1600` crash `Image_k2` | 5,212,168 | `18698d64e38ea76f162e56ce14737d5ca4e19fe4e94711a23077a8e4739dd906` | PREL32 | 2,372 | 2,309 | 4,681 |
| `g3-1600-live` | G3 `1600` production warm dump `kernel_dump_full.img` | 30,068,736 | `b47254e84cf974006120c6abd1868876a1063944bef76591a3a97af242da1f62` | abs64 | 5,418 | 4,707 | 10,125 |
| `g3-1400-prod` | G3 `1400` production kernel | — | not available (encrypted `normal.img` only; §5) | — | — | — | — |

Paths:

- N3 `0900` production image: `~/.opendji-safe/zv300/gap_run/plaintext/p3/production_kernel_Image.bin`
- N3 `0900` kheaders: `opendji-archive/artifacts/zv300-0900/root/lib/modules/kheaders.ko`
- N3 `1000` kheaders: `opendji-archive/artifacts/fw-1000/root/lib/modules/kheaders.ko`
- G3 `1400` kheaders + `Image_k2`: `opendji-archive/artifacts/fw-1400zv902/root/lib/modules/kheaders.ko`, `opendji-archive/artifacts/fw-1400zv902/root/bin/Image_k2`
- G3 `1600` kheaders + `Image_k2`: `~/.opendji-safe/g3-1600-full/system/lib/modules/kheaders.ko`, `~/.opendji-safe/g3-1600-full/full/system/bin/Image_k2`
- G3 `1600` production warm dump: `~/.opendji-safe/g3-1600-live/extracted/kernel_dump_full.img`

### Export table spans and hashes

| Label | Section | VA range | File offset | Bytes | Entries | Table SHA-256 |
|---|---|---|---:|---:|---:|---|
| `n3-0900` | `__ksymtab` | `0xffffffc010e2ecc8..0xffffffc010e4e7f8` | `0xdaecc8` | 129,840 | 5,410 | `954fe6deb90280ab29c75b8a5ee281f1414e0025eb5172fa1ce80c9be1836386` |
| `n3-0900` | `__ksymtab_gpl` | `0xffffffc010e4e7f8..0xffffffc010e6a140` | `0xdce7f8` | 112,968 | 4,707 | `a671967d773f94371e5f11778b1c00bb6f202d16d4f95fe84dd966b3e08a1300` |
| `g3-1600-live` | `__ksymtab` | `0xffffffc010e5cd60..0xffffffc010e7c950` | `0xddcd60` | 130,032 | 5,418 | `4d639373de2a5b59d7a26dfef14f638874cbc31ac4a8650af39685e939f7b42f` |
| `g3-1600-live` | `__ksymtab_gpl` | `0xffffffc010e7c950..0xffffffc010e98298` | `0xdfc950` | 112,968 | 4,707 | `0fdeb55a36b03fbd1462230f520e608dc8a92f3a9671987bfa51313a1bb214a5` |
| `g3-1400-k2` / `g3-1600-k2` | `__ksymtab` | `0xffffffc0104bb2d4..0xffffffc0104c2204` | `0x43b2d4` | 28,464 | 2,372 | `606cd82d668453c4caf42b46819871ffde74df8904ad5de6ea4a9f83f69a2bda` |
| `g3-1400-k2` / `g3-1600-k2` | `__ksymtab_gpl` | `0xffffffc0104c2204..0xffffffc0104c8e40` | `0x442204` | 27,708 | 2,309 | `ddb738c475638e821e6c41c2758caf8334914af8ca258a93b441f1022a6a7492` |

The N3 `0900` spans independently reproduce the ranges/counts in
[Runtime SELinux permissive surface](runtime-permissive-surface.md#32-kheadersko-and-full-kallsyms)
(5,410 non-GPL, 4,707 GPL-only). Kallsyms symbol counts are 85,855 (N3 `0900`),
86,567 (G3 `1600` live) and 35,923 (both G3 `Image_k2`); `_text` is
`0xffffffc010080000` in all four.

### `kheaders.ko` metadata

All four modules have `name=kheaders`, `license=GPL v2` and an embedded XZ tar
(8,878 archive entries on N3, 8,879 on G3; `include/generated/autoconf.h` has
1,466 defines on N3 and 1,464 on G3). Configs are byte-identical within each
family:

| Label | Size (B) | Module SHA-256 | Vermagic (from `.modinfo`) | `autoconf.h` SHA-256 |
|---|---:|---|---|---|
| `n3-0900` | 3,912,808 | `e9bf59546c4cbdb1277d5154aa0647fa546c8df4eaa2c3960c04885e30c2ba6b` | `5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64` | `67e1eb212f82f0e45203347b346e1998c4631856a498d904f26fe38bdea17d16` |
| `n3-1000` | 3,912,424 | `497bb991e6d818fb4b0ef4169328950cd068f65a75c19d0af4dfec2827476efd` | `5.4.123-rt59-g9f5c230d0af7-ab32056 SMP preempt_rt mod_unload aarch64` | `67e1eb212f82f0e45203347b346e1998c4631856a498d904f26fe38bdea17d16` |
| `g3-1400` | 3,912,920 | `8fb017b3d4775ed086400c4a84ce27c731e79a4f67e446ae18b4c3ad085451ce` | `5.4.123-rt59-g9f5c230d0af7-ab32055 SMP preempt_rt mod_unload aarch64` | `1f9b97ae635cf3889868efc6d1c4bf7f0a053d7d19cd2a730493c703ab77a012` |
| `g3-1600` | 3,913,176 | `e0904337bc60b07ed22261394cd2a5c873d407137591373d2238aca70e5085a7` | `5.4.123-rt59-g4d0cc6697013-ab38460 SMP preempt_rt mod_unload aarch64` | `1f9b97ae635cf3889868efc6d1c4bf7f0a053d7d19cd2a730493c703ab77a012` |

Selected config flags from the parsed `autoconf.h` match the existing
[runtime-permissive surface](runtime-permissive-surface.md#32-kheadersko-and-full-kallsyms)
inventory: `CONFIG_KALLSYMS=1`, `CONFIG_KALLSYMS_ALL=1`,
`CONFIG_KALLSYMS_BASE_RELATIVE=1`, `CONFIG_KPROBES=1`,
`CONFIG_IKHEADERS_MODULE=1`, `CONFIG_MODULE_UNLOAD=1`;
`CONFIG_MODVERSIONS`, `CONFIG_MODULE_SIG`, `CONFIG_MODULE_SIG_FORCE` and
`CONFIG_HAVE_ARCH_PREL32_RELOCATIONS` are unset in all four builds.

## 3. Key symbol verification (N3 `0900` and G3 `1600` production)

**STATIC** results from the parsed `__ksymtab` / `__ksymtab_gpl` matrices. N3
`0900` addresses/counts match the earlier summary in
[runtime-permissive surface](runtime-permissive-surface.md#32-kheadersko-and-full-kallsyms);
G3 `1600` production is newly verified here.

| Symbol | N3 `0900` production | G3 `1600` production (`kernel_dump_full.img`) |
|---|---|---|
| `__ioremap` | non-GPL @ `0xffffffc0100a11b8` | non-GPL @ `0xffffffc0100a11b8` |
| `memremap` | non-GPL @ `0xffffffc01018df14` | non-GPL @ `0xffffffc01018e53c` |
| `__put_cred` | non-GPL @ `0xffffffc0100d0010` | non-GPL @ `0xffffffc0100cfff8` |
| `prepare_kernel_cred` | non-GPL @ `0xffffffc0100d04d4` | non-GPL @ `0xffffffc0100d04bc` |
| `override_creds` | non-GPL @ `0xffffffc0100d0074` | non-GPL @ `0xffffffc0100d005c` |
| `revert_creds` | non-GPL @ `0xffffffc0100d00a0` | non-GPL @ `0xffffffc0100d0088` |
| `kernel_write` | non-GPL @ `0xffffffc01021ac28` (ns `VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver`) | non-GPL @ `0xffffffc01021a85c` (same ns) |
| `filp_open` | non-GPL @ `0xffffffc010215180` | non-GPL @ `0xffffffc010214db4` |
| `filp_close` | non-GPL @ `0xffffffc010214940` | non-GPL @ `0xffffffc010214574` |
| `input_register_handler` | non-GPL @ `0xffffffc0106ab43c` | non-GPL @ `0xffffffc0106cf3ec` |
| `register_kprobe` | GPL-only @ `0xffffffc01016f3a0` | GPL-only @ `0xffffffc01016f980` |
| `usb_register_driver` | GPL-only @ `0xffffffc010629184` | GPL-only @ `0xffffffc01064c12c` |
| `usb_alloc_coherent` | GPL-only @ `0xffffffc010618034` | GPL-only @ `0xffffffc01063afdc` |
| `usb_alloc_streams` | GPL-only @ `0xffffffc010620fb4` | GPL-only @ `0xffffffc010643f5c` |
| `usb_submit_urb` | GPL-only @ `0xffffffc010624bfc` | GPL-only @ `0xffffffc010647ba4` |
| `pwm_request` | GPL-only @ `0xffffffc01041902c` | GPL-only @ `0xffffffc01041ce88` |
| `kallsyms_lookup_name` | **not exported**; kallsyms `T` @ `0xffffffc010147c68` | **not exported**; kallsyms `T` @ `0xffffffc010148248` |
| `put_cred` | **not exported**; no kallsyms symbol | **not exported**; no kallsyms symbol |

Additional **STATIC** verification:

- **License groups:** `usb_*` exports total 288 on both production kernels
  (17 non-GPL, 271 GPL-only); all 10 `pwm_*` exports are GPL-only on both.
  `dji_display_*` has 18 exports, all non-GPL, on both production kernels.
- **`put_cred`:** only `__put_cred` is exported (non-GPL); `put_cred` is not an
  export in any inspected image. `include/linux/cred.h` defines `put_cred()` as
  `static inline` (see [runtime-permissive surface](runtime-permissive-surface.md#3-kernel-module-abi-and-tooling));
  the G3 crash kernel has a local kallsyms `t` symbol named `put_cred` at
  `0xffffffc0100be280`, but it is **not** exported.
- **`kallsyms_lookup_name`:** exists in the full kallsyms table as a text symbol
  in all four images (G3 crash kernels: `0xffffffc010111c38`), but has no
  `__ksymtab`/`__ksymtab_gpl` entry. Resolving it via a GPL-only `register_kprobe`
  remains a **HYPOTHESIS** until a module is built and tested (as noted in
  [runtime-permissive surface](runtime-permissive-surface.md#32-kheadersko-and-full-kallsyms)).

### All 18 `dji_display_*` exports (non-GPL on N3 `0900` and G3 `1600` production)

| Symbol | N3 `0900` address | G3 `1600` production address |
|---|---|---|
| `dji_display_deinit` | `0xffffffc010442358` | `0xffffffc01044473c` |
| `dji_display_init` | `0xffffffc010441b2c` | `0xffffffc010443f10` |
| `dji_display_mode_duplicate` | `0xffffffc01048b608` | `0xffffffc01048e9f4` |
| `dji_display_mode_equal` | `0xffffffc01048aad8` | `0xffffffc01048dec4` |
| `dji_display_port_ctrl` | `0xffffffc0104423b0` | `0xffffffc010444794` |
| `dji_display_set_crop` | `0xffffffc010441354` | `0xffffffc010443738` |
| `dji_display_set_fcolor` | `0xffffffc0104416f4` | `0xffffffc010443ad8` |
| `dji_display_set_frame_offset` | `0xffffffc010441298` | `0xffffffc01044367c` |
| `dji_display_set_input_src` | `0xffffffc010440c80` | `0xffffffc010443064` |
| `dji_display_set_peaking` | `0xffffffc010441580` | `0xffffffc010443964` |
| `dji_display_set_proc_area` | `0xffffffc0104414cc` | `0xffffffc0104438b0` |
| `dji_display_set_scale` | `0xffffffc010441410` | `0xffffffc0104437f4` |
| `dji_display_set_timing` | `0xffffffc0104409e8` | `0xffffffc010442dcc` |
| `dji_display_set_timing_gen` | `0xffffffc010440b28` | `0xffffffc010442f0c` |
| `dji_display_set_zebra` | `0xffffffc01044163c` | `0xffffffc010443a20` |
| `dji_display_start` | `0xffffffc010441ec0` | `0xffffffc0104442a4` |
| `dji_display_stop` | `0xffffffc010442284` | `0xffffffc010444668` |
| `dji_display_wait_vsync` | `0xffffffc0104417f8` | `0xffffffc010443bdc` |

## 4. N3 vs G3 differences

### N3 `0900` production vs G3 `1600` production (`kernel_dump_full.img`)

**STATIC** compare (`compare_reports`):

- **Counts:** 10,117 → 10,125 total; non-GPL 5,410 → 5,418; GPL-only 4,707 → 4,707.
- **Export set:** all 10,117 N3 names are shared; 0 removed; **8 added**, all
  non-GPL: `LZ4_compress_default`, `LZ4_compress_destSize`,
  `LZ4_compress_fast`, `LZ4_compress_fast_continue`, `LZ4_loadDict`,
  `LZ4_saveDict`, `dji_iris_rd` (`0xffffffc010496504`), `dji_iris_send_cmd`
  (`0xffffffc010496418`). N3 `0900` exports 8 `LZ4_*` names (decompression and
  stream-decode symbols); G3 `1600` exports 14 (the 8 shared plus 4 compress
  entries and `LZ4_loadDict`/`LZ4_saveDict`).
- **Licensing:** 0 license changes across all 10,117 shared names.
- **Addresses:** 10,081 of 10,117 shared symbols changed address; the full
  10,117-name set is retained with the 8 non-GPL additions. The GPL-only name
  set is identical (normalized `names_sha256` equal) even though the raw GPL
  table hash differs because addresses moved.
- **Images/headers:** different SHA-256, banner, `code0` (`0x1438c000` vs
  `0x14398000`) and `image_size` (`0x1c75000` vs `0x1cad000`); both are `abs64`.
- **Config:** `autoconf.h` differs in 18 `CONFIG_*` defines:
  N3-only are `CONFIG_BOE_RS035FHU_DEFERRED_INITCALL`, `CONFIG_DEVMEM_ADDR_LIMIT`,
  `CONFIG_DJI_PANEL_BOE_RS035FHU`, `CONFIG_INPUT_EVBUG`, `CONFIG_LEDS_AW99703`,
  `CONFIG_LTCMON`, `CONFIG_OFFCPU_TRACE`, `CONFIG_PINCTRL_DJI`, `CONFIG_RT_MON`,
  `CONFIG_RT_THROTTLE_MON`; G3-only are
  `CONFIG_CFG80211_INTERNAL_REGDB`, `CONFIG_CRYPTO_LZ4`, `CONFIG_GLS_PANEL`,
  `CONFIG_GLS_PANEL_DEFERRED_INITCALL`, `CONFIG_LZ4_COMPRESS`,
  `CONFIG_MISC_PXLW_IRIS`, `CONFIG_VIRTIO_MENU`, `CONFIG_ZRAM`.
  The new G3 exports are consistent with these G3-only config options
  (`CONFIG_LZ4_COMPRESS`/`CONFIG_CRYPTO_LZ4`, `CONFIG_MISC_PXLW_IRIS`).

### G3 `1400` vs G3 `1600` crash kernel `Image_k2`

**STATIC** compare:

- Export counts are identical (2,372 non-GPL + 2,309 GPL-only = 4,681);
  both `__ksymtab` table SHA-256 values and both normalized name hashes are
  **identical** between `1400` and `1600`, and all 4,681 addresses are unchanged.
  `Image_k2` `1400` vs `1600` differs only in metadata/banner/build-id/cpio bytes
  (consistent with [ZV902 firmware matrix](../firmware/zv902-firmware-matrix.md)).
- Their `kheaders.ko` config hashes are identical (`1f9b97ae…`), while vermagic
  differs (`...ab32055` vs `...ab38460`); both crash images are PREL32 whereas
  their production `kheaders.ko` config lacks
  `CONFIG_HAVE_ARCH_PREL32_RELOCATIONS`.
- Crash kernel vs production kernel is a different ABI surface: both G3
  `Image_k2` images have 4,681 exports vs 10,125 on G3 `1600` production and
  10,117 on N3 `0900` (4,658 shared with N3 `0900`; 5,459 only in N3 `0900`;
  23 only in `Image_k2`, including `crypto_ecdh_*`, `ecc_*` and
  `elfcorehdr_addr`). In both `Image_k2` images, `__ioremap`, `memremap`,
  `__put_cred`, `prepare_kernel_cred`, `override_creds`, `revert_creds`,
  `kernel_write` (VFS namespace), `filp_open`, `filp_close` and
  `input_register_handler` are non-GPL exports; `register_kprobe`, every
  `usb_*`/`pwm_*` export, every `dji_display_*` export and `dji_iris_*` are
  **absent**. Their `kallsyms_lookup_name` is in kallsyms at
  `0xffffffc010111c38` but not exported.

## 5. G3 `1400` production kernel availability

**STATIC** investigation result: no plaintext G3 `1400` production ARM64 `Image`
was found in the inspected local archive trees.

- `fw-1400zv902/ota/normal.img` (30,196,960 B, SHA-256
  `0e111772c70dac5d8b87531a43058dfb3a4c656a290980b4baf604ddb5612e41`) and
  `~/.opendji-safe/g3-normal-1400.img` (33,554,527 B, SHA-256
  `1bec20dd888fbcffa27a59c48b0f7c635177c2aad4fa4dafbfa4805bcf830cae`) are
  encrypted `IM*H` (`PRAK`/`TBIE`) containers, not raw kernels.
- Searches of `opendji-archive/artifacts` (`g3-1400`,
  `g3-matrix`, `g3-full`, `fw-1400zv902`) and `~/.opendji-safe` found
  raw ARM64 `Image` files only for N3 `0900`, N3 live code, G2 warm kernel and
  G3 `1600` (`kernel_dump_full.img` and the derived `sd-os-bundle/Image`), plus
  the G3 `1400`/`1600` crash `Image_k2`.
- The local `g3-decomp-audit-2026-12-17/SUMMARY.md` also records that the G3
  `1400` production kernel in `ota/normal.img` was not decrypted/parsed.
- Consequence: G3 `1400` production export counts/table addresses remain
  **unverified**; only G3 `1400` `kheaders.ko` (vermagic/config) and G3 `1400`
  crash `Image_k2` exports are covered here. N3 `1000` likewise has `kheaders.ko`
  only in the inspected artifacts (no N3 `1000` image), so its export counts
  remain unverified; its `autoconf.h` hash matches N3 `0900` and its vermagic
  differs only in the build suffix (`ab32056`).

## 6. Reproducible commands

All commands are offline/read-only. Run from the repository root.

```bash
# Synthetic self-test
python3 tools/kernel/kernel_exports.py --self-test

# Unit tests (synthetic + real artifacts when present)
OPENDJI_SAFE_ROOT=~/.opendji-safe \
OPENDJI_ARCHIVE_ARTIFACTS=opendji-archive/artifacts \
python3 -m unittest tools/kernel/test_kernel_exports.py -v

# Inspect N3 0900 with kheaders and kallsyms lookup
python3 tools/kernel/kernel_exports.py inspect \
  --image ~/.opendji-safe/zv300/gap_run/plaintext/p3/production_kernel_Image.bin \
  --kheaders opendji-archive/artifacts/zv300-0900/root/lib/modules/kheaders.ko \
  --lookup-kallsyms kallsyms_lookup_name --lookup-kallsyms put_cred

# Deterministic normalized export matrix (29,604 rows + header)
python3 tools/kernel/kernel_exports.py matrix \
  --image n3-0900=~/.opendji-safe/zv300/gap_run/plaintext/p3/production_kernel_Image.bin \
  --kheaders n3-0900=opendji-archive/artifacts/zv300-0900/root/lib/modules/kheaders.ko \
  --image g3-1400-k2=opendji-archive/artifacts/fw-1400zv902/root/bin/Image_k2 \
  --kheaders g3-1400-k2=opendji-archive/artifacts/fw-1400zv902/root/lib/modules/kheaders.ko \
  --image g3-1600-k2=~/.opendji-safe/g3-1600-full/full/system/bin/Image_k2 \
  --kheaders g3-1600-k2=~/.opendji-safe/g3-1600-full/system/lib/modules/kheaders.ko \
  --image g3-1600-live=~/.opendji-safe/g3-1600-live/extracted/kernel_dump_full.img \
  --kheaders g3-1600-live=~/.opendji-safe/g3-1600-full/system/lib/modules/kheaders.ko \
  --format csv --output /tmp/kernel_export_matrix.csv

# Compare N3 0900 vs G3 1600 production
python3 tools/kernel/kernel_exports.py compare \
  n3-0900=~/.opendji-safe/zv300/gap_run/plaintext/p3/production_kernel_Image.bin \
  g3-1600-live=~/.opendji-safe/g3-1600-live/extracted/kernel_dump_full.img \
  --kheaders-a opendji-archive/artifacts/zv300-0900/root/lib/modules/kheaders.ko \
  --kheaders-b ~/.opendji-safe/g3-1600-full/system/lib/modules/kheaders.ko \
  --format text

# Compare G3 1400 vs 1600 crash kernels
python3 tools/kernel/kernel_exports.py compare \
  g3-1400-k2=opendji-archive/artifacts/fw-1400zv902/root/bin/Image_k2 \
  g3-1600-k2=~/.opendji-safe/g3-1600-full/full/system/bin/Image_k2 \
  --kheaders-a opendji-archive/artifacts/fw-1400zv902/root/lib/modules/kheaders.ko \
  --kheaders-b ~/.opendji-safe/g3-1600-full/system/lib/modules/kheaders.ko \
  --format text
```

Expected summary: the four-image matrix has 29,604 export rows (10,117 + 4,681 +
4,681 + 10,125) plus the CSV header, and repeated runs are byte-identical. The
unit suite has 19 tests (9 synthetic tests + 10 real-artifact tests when all
local files are present).

## Related pages

- [Runtime SELinux permissive surface](runtime-permissive-surface.md) — prior N3
  export summary, `kheaders.ko`/vermagic/config inventory and G3 module-load
  caveats.
- [G3 root and comparison](g3-root-and-comparison.md) — G3 `1400` root/hardware
  context.
- [ZV902 firmware matrix](../firmware/zv902-firmware-matrix.md) — G3 `1400`/`1600`
  build and crash-kernel metadata.
