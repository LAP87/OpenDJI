# N3 Hardware, Debug and Fault-Injection Surface Map (T23)

**Date:** 2026-12-19 · **Device:** Goggles N3 (`e3t_zv300`, ZV300 / E3T, fw `01.00.0900`, build `29024`) ·
**Worktree:** `research/n3-unexplored` @ `08baaed` · **Scope:** hardware/fault-injection-level recovery gaps
that software-only paths cannot close. **No device writes, reboots, DUML/DUSS, TEE invocations or
hardware/state changes were performed.** Live access was read-only `adb ls/cat/getprop/readlink` via the Pi
(`ssh root@<lab-pi>`).

**Safety gate (applies to everything below):** this note is a map, not a procedure. Fault/glitch,
eMMC/boot-partition, eFuse/OTP, RPMB, secure-debug, JTAG and power experiments are **not authorized here**
and are described only at risk-map level (no voltages, timings, wiring, register writes or destructive
steps). Items marked **high irreversibility** have no known recovery from this project's software paths.

## Evidence labels

| Label | Meaning |
|---|---|
| **LIVE** | Read-only adb command or sysfs/DT read executed on the N3 on 2026-12-19 (or recorded live capture re-read locally) |
| **REPLAY** | Host-side decode/analysis of a recorded live artifact (e.g. the FDT dump or saved boot log) |
| **STATIC** | Archive/doc/decompiled-artifact reading, no device interaction |
| **HYPOTHESIS** | Inference from the above; not directly tested |
| **EXTERNAL** | FCC/public/lab report outside this run |

A decoded copy of the live N3 FDT (`/sys/firmware/fdt`, 165,929 B) is kept in scratch at
`/tmp/opencode/n3-fdt.dts`; the archive has no N3 DTB. Recorded boot logs are under
`~/goggles-backup/n3-oracles-20261219/evidence-R9/` and
`~/goggles-backup/n3-early-capture-20261218/`.

---

## 0. Executive answers

1. **AP UART / console:** the N3 AP has three enabled physical UARTs in the live DT: `f8020000`
   (`ttyS0`, earlycon target), `f8022000` (`ttyS4`, `gps` group), `f8025000` (`ttyS1`, the Sparrow2 die
   link). `console=secS0` is **not** a DT UART: it is the virtual `tty_sec` console `/dev/ttySec0`
   (4:128), and `/dev/console` currently routes there. `init.svc.console=running`, but no getty/console
   exists on `ttyS0`; `ttyS0` has 0 TX/RX. No UART shell is exposed to the host; a physical pad for
   `ttyS0` is plausible (earlycon) but **not proven by software**. `[LIVE]`/`[REPLAY]`/`[HYPOTHESIS]`
2. **AP LK fastboot / AP BootROM:** still unknown/unproven. AP LK is encrypted; no AP btloader PID is
   configured; the plaintext Sparrow2 BootROM (`2ca3:0040`) and LK (`18d1:d00d`) rescue only the radio
   die and require a live AP. No AP BootROM USB recovery path is known. `[STATIC]`
3. **JTAG / CoreSight / secure debug:** CoreSight parent `coresight@fa000000` and child
   `dbg@0xfb010000` (`dji,coresight-dbg`) are enabled, but all ETM/ETR/ETF/TPIU/funnel trace nodes are
   `disabled`. A `dji_breakpoint` HW-watchpoint driver is initialized; `tzdbg`/`tzlog` exist. Secure
   debug is disabled (`sec_debug_state=0`, `androidboot.secure_debug=0`, `mp_state=production`); the
   only software unlock path is a TA-signed secure-debug auth message (cid `0xe2`, ≥180 B) that is not
   available. `dev_info_enable_uart` is a no-op on `e3t`, and the old `f0a41080` block is unmapped.
   Physical JTAG/SWD pads and eFuse gating are a workbench question. `[LIVE]`/`[STATIC]`
4. **eMMC / boot partitions / hardware contact:** eMMC is one 8GTF4R 7.28 GiB device with 4 MiB
   `boot0`/`boot1`, 512 KiB RPMB and a 24-partition GPT. It is not exposed through USB mass storage
   (the live media test exported the exFAT microSD, not internal eMMC). No N3 board photos, test-point
   map, schematic/boardview or eMMC socket/pad location exists in the archive. Direct eMMC contact is a
   **physical workbench** item. `[LIVE]`/`[REPLAY]`/`[STATIC]`
5. **DMA / IOMMU / secure world:** the live FDT has **no SMMU/IOMMU node or `iommus` property**. Memory
   protection is the `dji,tzasc` TrustZone address-space controller (7 ports, 1 filter, 9 regions,
   36-bit width) plus `illegal_ddr_monitor`, `illegal_address_monitor`, AP security controllers and
   ATF/TZOS. The Linux `tzasc` driver configures all 7 ports at boot and exposes misc device `10:116`.
   Secure carve-outs (ATF 0x3ee00000, TZOS 0x3f000000, `sec_rsv`, `dsp`, `icc_rsv`) are 70 MiB at the
   top of the 1 GiB RAM and `no-map`. A userland root shell cannot map them, but **whether a
   normal-world kernel compromise could reprogram TZASC and DMA into TZOS/TA memory is unproven**; it
   depends on TZASC register lock/secure-world ownership and port coverage, which are not readable from
   Linux. `[LIVE]`/`[REPLAY]`/`[HYPOTHESIS]`
6. **Fault injection (risk map only):** power/clock/reset, eMMC/boot-partition, eFuse/OTP and
   secure-debug faults all sit in the **high-irreversibility** band. There is no documented AP recovery
   for a dead LK pair, corrupt env, dead TZOS/ATF or fuse state. SPI1 is the NRF52810 wireless-mic link
   and QSPI/flash is disabled — SPI is not a boot/recovery target. `[LIVE]`/`[STATIC]`

---

## 1. Live snapshot used here (2026-12-19, read-only)

| Item | Observation | Label |
|---|---|---|
| FDT | `model = "DJI e3t zv300 V3 platform"`, `compatible = "dji,e3t"`; 1 GiB RAM `0x0..0x40000000`; 4× Cortex-A55; GICv3; OP-TEE `linaro,optee-tz` `method=smc` | **LIVE** |
| Kernel cmdline | `earlycon=uart8250,mmio32,0xf8020000 ... console=secS0 921600 ... mp_state=production ... androidboot.secure_debug=0 ... androidboot.slot_suffix=2 ...` | **LIVE** |
| Active console | `/proc/consoles`: `secS0 -W- (EC a) 4:128`, `pstore-1`; `/sys/class/tty/console/active` = `secS0`; `init.svc.console=running` | **LIVE** |
| Serial counters | `ttyS0` (0xf8020000, irq 57) tx:0 rx:0; `ttyS1` (0xf8025000, irq 59) tx:0 **rx:95,453,285 oe:1** RTS\|DTR; `ttyS4` (0xf8022000, irq 58) tx:0 rx:0 RTS\|DTR; `ttyS2/3/5/6/7` are uninitialized `serial8250` | **LIVE** |
| Block | `mmcblk0` 7,634,944 KiB, 24 partitions; `boot0`/`boot1` 8192 sectors (4 MiB), `ro=1 force_ro=1`; `mmcblk1` 62,367,744 KiB `SD64G` with 4 partitions | **LIVE** |
| USB | `f9100000.usb` DWC3 OTG + `typecotg@f910c000` okay; UDC `f9100000.usb` state `configured`, function `g1`, max super-speed/current high-speed; `f9000000.usb` DWC3 host (xhci-hcd.1.auto) is the internal radio-die bus | **LIVE** |
| `typec_usb_0` | only `otg_state` = `3`; no `extcon` or `power_supply` entries in `/sys/class` | **LIVE** |
| TZASC | DT node `tzasc@f5f00000` bound to driver `tzasc`; misc `10:116` (`/dev/tzasc` root-only); recorded boot log shows 7 ports configured and `TZASC setup succesed` | **LIVE**/**REPLAY** |
| Debug nodes | `/dev/ttySec0` 4:128, `/dev/tzlog` 242:0, `/dev/tzasc` 10:116 (`/dev/tzlog` read intentionally not attempted); `/sys/class/tzdbg/optee/level` contains `1` (read-only, not written) | **LIVE** |
| Denied even as root `su` | `/proc/version`, `/proc/meminfo`, `/proc/iomem`, `/proc/misc`, readdir `/dev`, `/sys/kernel/debug` (including `dji_breakpoint`) denied live; `mmc_utils extcsd read` denied (`open: Permission denied`, recorded live in T05 and not re-run) | **LIVE**/**REPLAY** |

---

## 2. AP UART, consoles, fastboot, BootROM, JTAG and test pads

### 2.1 Physical UART inventory (live DT + runtime)

Source: LIVE `/proc/device-tree` / `/sys/firmware/fdt` decode, `/proc/tty/driver/serial`,
`/proc/consoles`, `/sys/class/tty/*`; archived configs `artifacts/zv300-0900/root/etc/dji.json:221-224,2506-2507`.

| DT node | Alias / tty | Status | Live role and evidence | Physical exposure |
|---|---|---|---|---|
| `uart@f8020000` | `serial0` → `ttyS0` (4:64), irq 57 | `okay` | **earlycon** target (`earlycon=uart8250,mmio32,0xf8020000`, log `bootconsole [uart8250] enabled`, then disabled after `secS0` enabled). 16550A; live tx/rx = 0. Pinctrl `ap_uart0_pmx_func0/1` = pinmux offsets `0x218/0x21c`. | **Candidate AP debug UART pads.** No getty/console userland consumer; physical pad/header not proven (`HYPOTHESIS`). |
| `uart@f8025000` | `serial1` → `ttyS1` (4:65), irq 59 | `okay` | **Sparrow2 die link**, 921600 8N1: `dji_sdrs_agent` owns `/dev/ttyS1` (`dji.json` `uart_log_in`), live rx 95.45 MB / tx 0. This is the die LK/telemetry UART, **not an AP console**. | On-board link to die; not host-exposed. |
| `uart@f8022000` | `serial4` → `ttyS4` (4:68), irq 58 | `okay` | `gps` group; pinctrl `ap_uart2_pmx_func0..3` = offsets `0x24/0x28/0x2c/0x30`. Factory scripts use `ttyS4` for PPS/GPS (`test_enable_pps.sh`) and `libduml_frwk.so.c:136416` opens `/dev/ttyS4` as a UART feedback channel (`wl_prot_chn_fb_create`). Live tx/rx = 0. | Peripheral link, not a console. |
| `uart@f8021000` | `serial3` (disabled) | `disabled` | Present in DT, no runtime device; `ttyS3` is uninitialized `serial8250`. | None known |
| `uart@f8023000`, `f8024000`, `f8026000`, `f8027000`, `f8028000` | — | all `disabled` | No live devices. `dji_sys` references `/dev/ttyS6` for ADS-B (`dji_sys.c:89549`), but the corresponding DT UART is disabled on N3 (shared/legacy config); `ttyS6` is uninitialized. | None known |

**Non-UART consoles:** `console=secS0` is served by the virtual `tty_sec` driver (`ttySec0`, major 4
minor 128; strings in the N3 crash kernel `Image_k2` at file offsets `tty_sec` 0x41f34d, `ttySec` 0x41f355,
`Couldn't register tty_sec driver`; sibling Pigeon kernel has the same `tty_sec`/`sec-console`
driver). It has no `iomem_base` or IRQ; it is not one of the DT UARTs. `init.svc.console=running` is
consistent with the standard AOSP `service console /system/bin/sh` on `/dev/console`; the active
console is `secS0`, so any such console I/O would be attached to `ttySec0`/`secS0`, not to `ttyS0`.
**The transport behind `secS0` (secure-world/shared-memory/virtual) is not established**, and whether it
is reachable externally is unknown. Do not open `/dev/ttySec0` or assume it is a hardware shell.
`/dev/ttySec0` is `0600 root`; `/dev/ttyS*_raw` (`uraw` helper) also exist in sysfs. `[LIVE]`/`[REPLAY]`/`[STATIC]`/`[HYPOTHESIS]`

**Test-script caveat:** archived factory scripts `test_pogo_uart.sh` (comment
`E3T f8024000.uart: ttyS1(uart4)`, POGO UART loopback with RX shorted to TX),
`test_v1_e3t_uart4_link.sh` and `test_sdrlog_e3t_uart5_link.sh` describe older/product-test UART
assignments that **do not match the live N3 DT** (`f8024000` is disabled; live `ttyS1` = `f8025000`,
`ttyS4` = `f8022000`). Treat them as evidence that factory fixtures/tests exist, not as a reliable N3
pad map. `[STATIC]` vs `[LIVE]`

**Sibling comparison:** G2/ZV900 Pigeon has a root console shell (`service console /system/bin/sh`) on
its `ttyS0` = `uart5@f0a05000` at 921600, but it is not exposed on the host; host-visible `ttyS1`
was Pigeon's log UART and produced no shell; Pigeon LK logs go to an OP-TEE ramconsole
(`pigeon-zv900-architecture.md:138-148,212-216,352-354,677-682`). On G2 `dev_info_enable_uart`
writes `0xf0a410c8/cc`; on N3 (`e3t`) it is a static no-op and live reads of that block return
Bus error (`n3-property-gated-daemons.md:47-49,136-156`). G3 has the same E3T UART base addresses
(`f8020000/1000/2000/5000`, 3 enabled) (`sparrow2-g3-live-surface-scan.md:58-68`), consistent with
the N3 DT. `[LIVE]`/`[STATIC]`

### 2.2 AP LK, fastboot, BootROM and logs

- **LK body is encrypted** (TBIE + inner efuse-keyed layer); the shared DJI LK framework contains
  fastboot code and commands, but the AP build's fastboot enable/entry and VID/PID are not readable
  and no AP btloader PID appears in `dji.json` (`bootctrl.usb` lists only `btrom_pid 0040`,
  `btloader_pid d00d`). `test_pogo_uart.sh`-style factory fixtures are not proof of an AP fastboot
  entry. `[STATIC]` (`lk-boot-and-slot-fallback.md` §6)
- **No AP BootROM recovery is known.** The documented BootROM `2ca3:0040` (`brload`) and LK
  `18d1:d00d` are the **Sparrow2 radio die**, entered by the AP pulsing `gpio0`; they need a live AP.
  The die BootROM is download-only (no read opcode; mask ROM needs SWD/JTAG or an on-die bus view)
  (`sparrow2-maskrom-and-bootrom.md:92-136`, `ap-entry-surfaces.md:133-145`). AP-side BootROM mode is
  not documented in any artifact. `[STATIC]`
- **Without UART, LK logs are still recoverable post-mortem** from `env` items `lk_log_1..5` and the
  userspace reaper `/blackbox/system/lk_log_N.log`; live `lk_log_num=0` after healthy boots
  (`lk-boot-and-slot-fallback.md:101,259`). Current `safe_restore` metadata captured 23-byte error
  text, not binary logs (`n3-explore-recovery-gaps.md:159,228`). `[STATIC]`/`[LIVE]`

### 2.3 JTAG / CoreSight / hardware debug / secure-debug gates

| Surface | Live DT / runtime | Recorded boot evidence | Assessment |
|---|---|---|---|
| CoreSight | `coresight@fa000000` (`dji,coresight`, `reg 0xfa000000+0x13d0000`, status `okay`) bound to `arm-coresight`; child `dbg@0xfb010000` (`dji,coresight-dbg`, no status = enabled); clocks include `coresight_dap_atclk` | N3 boot log `hw-breakpoint: found 6 breakpoint and 4 watchpoint registers`; `dji_breakpoint initialization done!` | Trace fabric (4× ETM, ETF, ETR, TPIU, funnels) is **disabled** in DT; only parent + debug block are enabled. Debug access from normal world is through vendor drivers, not a proven external JTAG port. `[LIVE]`/`[REPLAY]` |
| `dji_breakpoint` | `dji_breakpoint` node `okay`, driver `dji_breakpoint` bound; debugfs interface `/sys/kernel/debug/dji_breakpoint/{register,unregister}` used by `libduml_util.so.decomp.c:58168-58404` | driver strings in `Image_k2` @0x41f6ed–0x41f84d: `dji,coresight-dbg`, `Failed to map coresight io region`, `breakpoint address=0x%llx, type=0x%x`, `HW Breakpoint for 0x%p write installed`, `dji_breakpoint initialization done!` | Hardware-watchpoint diagnostic facility; debugfs is denied from `su` (`Permission denied`). Not a recovery/fastboot path. `[LIVE]`/`[STATIC]` |
| TZ debug (`tzdbg`/`tzlog`) | `/sys/class/tzdbg/optee/level` = `1`; `/sys/class/tzdbg/tzlog/dev` = `242:0`; `/dev/tzlog` exists | `dji_sec` opens `/dev/tzlog` only when `dev_info_is_secure_debug()!=0` (`fw-0112/dji_sec/decomp.c:360-425`) | Vendor secure-world debug/log surface; read-only inventory only, **leave untouched** (`n3-explore-optee-supplicant.md:418-424,557-558`). `[LIVE]`/`[STATIC]` |
| Secure-debug state | `ro.boot.secure_debug=0`; `mp_state=production`; live TEE AMT cmd 32 `sec_debug_state` returns `0`; `pro_state=0xf2` | `check_secure_debug` binary (md5 `77b56eb5…`) calls `sec_debug_state()`; `libamt_util.so` falls back to grepping `mp_state=engineering` only if the TEE call fails | Secure debug is **off**; no runtime path to enable it found. TA `sec_debug_state` cmd 32/33/34 exist; DUSS cid `0xe2` auth handler requires ≥180 B TA-signed auth and would run `hook_after_debug_on` (adb/uart/sepolicy callbacks) only on valid auth — never available to us (`n3-explore-duss-cert-handlers.md:599`, `n3-explore-permaroot-writepaths.md:729-733`). `[LIVE]`/`[STATIC]` |
| eFuse | DT has only `efuse_power` (`simple-bus` + `on_off_ldo` consumer, `efuse-supply` = fixed regulator `efuse-power` GPIO-controlled); **no efuse controller node in Linux DT** | G3 census same (`sparrow2-g3-live-surface-scan.md:44-48,90-92`); N3 TA has `efuse_pro` (cmd 0) and `amt_efuse_bit_rw` (`rtk_beidou`) — irreversible; hazard H8 | No software eFuse read/write path in Linux; do not invoke TA efuse cmds or touch `efuse_power`. Hardware fuse/debug gating requires secure-world/workbench analysis. `[LIVE]`/`[STATIC]` |
| Faulty UART-enable block | `busybox devmem` reads of `0xf0a41080/84/88/c8/cc` return **Bus error** on N3 | e3t row of `dev_info_enable_uart()` is static no-op (`n3-property-gated-daemons.md:136-156`) | Legacy Pigeon/e1e/eagle register block is unmapped on N3; no software UART pinmux enable path. `[LIVE]`/`[STATIC]` |

### 2.4 FCC / board photos / schematics / test pads

- N3 FCC ID **`SS3-TKGSM24`** (model `TKGSM24`, grantee SZ DJI, granted **2024-10-24**).
  Local lab artifact `~/Projekt/raven-work/track-a/N3-4ANT.md`
  §1.1/§3.4 cites FCC exhibits **7755384** (DJI ZV300 antenna datasheet, 8 pp., Ant0..Ant3 + separate
  GFSK antenna) and **7755378** ("Antenna Spec – Photo for Antenna Location", 1-page image). The
  latter has no extractable text; its PDF copies in `track-a/` are Cloudflare HTML, not the exhibit.
  `[EXTERNAL]`/`[STATIC]`
- **No N3 internal photos, teardown, boardview, schematic or test-point/pinout map is present in the
  local archive.** `artifacts/rev-scratch/fcc/` contains O4 Air Unit (`SS3-DF3L290424`,
  `SS3-DF3P290424`) internal photos and text, not N3 board photos; those show the air-unit
  `E3TB`/`S2BH`/CXMT trio and no visible discrete eMMC (`o4-airunit-attack-plan.md:43-46`,
  `n3-explore-o4-airunit.md:276-305`). The N3 user manual (`n3_manual.txt`) has no board detail.
  `[STATIC]`/`[EXTERNAL]`
- `test_pogo_uart.sh` shows a factory **POGO UART loopback** concept exists historically, but no
  physical POGO pad location/test-point net is documented and its UART comment conflicts with the
  live DT. Workbench/continuity tracing is required. `[STATIC]`/`[HYPOTHESIS]`

---

## 3. eMMC, boot partitions, SD, USB VBUS/Type-C and mass storage

### 3.1 Storage inventory (LIVE)

| Object | Live facts | Recovery relevance / limit |
|---|---|---|
| eMMC `mmc0:0001` | Name `8GTF4R` (manfid `0x15`, oemid `0x0100`, serial `0xa76bbefa`, CID `15010038475446345206a76bbefa1b00`), 7,634,944 KiB = 7.28 GiB, HS200, date `01/2024`, `life_time 0x02 0x02`, `pre_eol_info 0x01`; DT `dwmmc0@f9300000` (`dji,sdhci-emmc`, non-removable, 8-bit, `dji,use-emmc-3318-phy`) | Internal boot storage; no visible card/connector path from software. `[LIVE]` |
| `mmcblk0boot0` / `boot1` | 8192 sectors = 4.00 MiB each; sysfs `ro=1`, `force_ro=1`; GPT `p1..p24` (24 partitions; `system` p13, `system_2` p14, `vendor` p15, `vendor_2` p16; active mount `/vendor` from p16) | Two hardware boot partitions hold A/B LK (`boot0` fw-1000 generation, `boot1` fw-0900; `lk-boot-and-slot-fallback.md` §1). Hidden from normal Linux partition scan; only via `/dev/block/mmcblk0boot*` (root/block-write-domain gated; `force_ro`). **Both dead = no known AP recovery.** `[LIVE]`/`[STATIC]` |
| `mmcblk0rpmb` | 512 KiB char device `243:0` in boot log; DT/live `mmc0:0001/mmcblk0rpmb`; `rpmb` is char 243:0 (`0600 root`) | Write-once secure storage; anti-rollback/RPMB counters; never write. `[LIVE]`/`[STATIC]` |
| microSD `mmcblk1` | `SD64G` (SanDisk, manfid `0x000003`, serial `0x2df60f27`, CID `0353445344363447852df60f2701a100`), 62,367,744 KiB (~59.5 GiB), 4 partitions; DT `dwsd0@f9304000` (`dji,sdhci`, 4-bit, `cd-gpio`, `vmmc-supply` = fixed `apsd-vdd`); `dwsd1`/`dwsdio` disabled | Removable medium. Recovery (`dji_update_engine`) supports "Apply update from SD card" (static `recovery.fstab` `sdcard0`), and the earlier live host file round-trip was this exFAT SD volume. **No evidence of BootROM/SD boot**; SD is a signed-update payload path only after recovery is entered. Card presence is a bench fixture, not stock state. `[LIVE]`/`[STATIC]` |
| USB mass storage | vold `attach_pc` exports the "major storage" volume over `mass_storage.0` LUN when file-transfer mode is active; live media test exported a 63,864,537,088 B exFAT **removable SD card**, not internal eMMC (`n3-recovery-evidence.md:27-36`) | **Does not expose `boot0`/`boot1`, raw eMMC or GPT.** Exact exported node/FBE state remains unconfirmed; do not treat LUN as eMMC recovery. `[STATIC]`/`[REPLAY]` |

**Hardware-contact gap:** no eMMC test points, BGA balls, ISP header, socket location, board photo or
schematic are documented in the archive. Reading/writing `boot0`/`boot1`/`env` outside Linux would
require teardown and eMMC-level physical access; write operations are high-irreversibility and not
authorized. `[STATIC]`/`[HYPOTHESIS]`

### 3.2 USB / VBUS / Type-C

- Two DWC3 controllers: **`f9100000.usb`** (`usb_id=0`, `dr_mode=otg`, `dji,sw_otg`, `dji,lowpower`,
  `typecotg@f910c000` okay) is the external Type-C path; live UDC `f9100000.usb` is `configured`
  (function `g1`, max super-speed, current high-speed). **`f9000000.usb`** (`usb_id=1`,
  `dr_mode=host`) drives `xhci-hcd.1.auto`, the internal bus for the Sparrow2 die; `typecotg@f900c000`
  and `otg@*` are disabled. `[LIVE]`
- `/sys/class/typec_usb_0/typec_usb/otg_state` = `3`; `data_role`/`power_role` do not exist, and there
  are no `extcon` or `power_supply` class devices exposed. `dji_sys` writes `otg_state` on its ac103
  state machine and idle GUI state drops USB after ~5 min (`ap-entry-surfaces.md` §1.3). `[LIVE]`/`[STATIC]`
- VBUS/charger/power-role hardware is PMIC/charger-controlled, not exposed as a normal-world role
  switch; physical VBUS/power measurements are workbench-only. `[HYPOTHESIS]`

---

## 4. Memory layout, TZASC, DMA/IOMMU and secure-world boundary

### 4.1 RAM / carve-out map (LIVE FDT, 1 GiB)

| Range | Size | DT / live property | Use |
|---|---:|---|---|
| `0x00000000–0x3b8fffff` (within System RAM) | 954 MiB total System RAM (0–0x3b9fffff) | Linux `System RAM` (recorded `/dev/mem` range in `sparrow2-maskrom-and-bootrom.md:112-121`) | Normal world; includes `ion@20000000` carveout `0x20000000–0x3b8fffff` (0x1b900000 = 441 MiB, `no-devmem-limit`) |
| `0x3b900000–0x3b9fffff` | 1 MiB | `pstore@3b900000` / `ramoops` (`record-size 0x20000`, `console-size 0x80000`) | pstore/ramoops (`pstore: Invalid compression size for deflate: 0` in boot log; status unverified) |
| `0x3ba00000–0x3bbfffff` | 2 MiB | `sec_rsv@3ba00000` `no-map` | Security reserved |
| `0x3bc00000–0x3bdfffff` | 2 MiB | `icc_rsv_mem@3bc00000` `no-map` | ICC shared/reserved |
| `0x3be00000–0x3edfffff` | 48 MiB | `dsp@3be00000` `no-map` | DSP reserved |
| `0x3ee00000–0x3effffff` | 2 MiB | `atf@3ee00000` `no-map` | ATF (EL3) |
| `0x3f000000–0x3fffffff` | 16 MiB | `tzos@3f000000` `no-map` | TZOS / OP-TEE secure memory |

Also present: `sys_ram@fffb0000` 256 KiB SRAM (ICC uses it), `scmi_shmem@fffef200` 512 B, OP-TEE
`firmware/optee` (`method=smc`, `status=okay`), optee revision 3.2 (`f300a6ea`), and
`dji_breakpoint`/`tzasc`/security-controller nodes. The crash kernel reserves 12 MiB
(`0x1e00000–0x2a00000`, recorded boot log) for kexec `Image_k2`. `[LIVE]`/`[REPLAY]`

### 4.2 TZASC and missing SMMU/IOMMU

- **No SMMU or IOMMU** node/property exists in the live N3 FDT (`grep smmu|iommu|iommus` over the full
  DTS finds none). DMA masters (`dmac0/1`, `dwmmc0`, `dwsd0`, DWC3 USB, display/VPU/codec, ADMA/SDHCI,
  DSP) therefore program **physical addresses**; there is no per-device I/O page-table translation to
  stop a rogue DMA descriptor. `[LIVE]`
- **TZASC:** DT node `tzasc@f5f00000`, `compatible = "dji,tzasc"`, `reg` = 7 × 0x1000 banks
  (`f5f00000`–`f5f06000`), 7 interrupts, `tzasc-port-num = 7`, `limit = <0x20000000 0x43e00000>`,
  `no-of-filters = 1`, `addr-width = 0x24` (36-bit), `no-of-regions = 9`. Live: bound to driver
  `tzasc`; misc device `10:116` (`/dev/tzasc`); boot log:
  `tzasc port 0..6 configured with 1 filters, 9 regions`,
  `TZASC limit: 0x20000000 0x43e00000 0x00000000 0xffffffc0`,
  `tzasc f5f00000.tzasc: TZASC setup succesed`,
  `15 register master ip tzasc callback successfully!` and `30 register sub ip tzasc callback
  successfully!` (`evidence-R9/kmsg2.log:270-288`, `kmsg.log:130-132`). `[LIVE]`/`[REPLAY]`
- **Related containment/monitoring:** `illegal_ddr_monitor@f5f0c000` (`dji,illegal-ddr-monitor`,
  status okay), `illegal_address_monitor@ff211000` (`dji,illegal-address-monitor`, 3 ranges, status
  okay), `ddr_trace@f5f0f000`, `ap_sc@f8040000`, `ap_unsec_sc@f8041000`, `acpu_sc@ff210000`,
  `hw_lock_nsec@f8041000` (8 locks), `nsec_ipcm@f8112000`/SCMI mailbox. `dji,tzasc` is configured by
  the **normal-world Linux driver at ~0.24 s** according to the boot log; whether the hardware also
  enforces a secure-world lock or restricts TZASC MMIO writes to EL3 cannot be read from userland or
  DT. `[LIVE]`/`[REPLAY]`/`[HYPOTHESIS]`
- **What root can/cannot do:**
  - From `su:s0` (uid 0) alone: `/dev/mem` maps only System RAM `0x0–0x3b9fffff`; `/dev/kmem` and
    `/proc/kcore` are absent, `/sys/kernel/debug` and `/proc/kallsyms`/`/proc/iomem` are denied;
    TZOS/ATF/`sec_rsv`/`dsp` are `no-map` and outside System RAM; `/dev/mem` cannot reach them.
    OP-TEE TA private memory lives behind the SMC boundary in TZOS; normal-world buffers passed to
    TEE are the intended shared-memory path (ION/dma-buf), not TA memory. So **userland root has no
    mapped CPU window or raw-PA DMA interface into TZOS/ATF**. `[LIVE]`/`[STATIC]`/`[HYPOTHESIS]`
  - With arbitrary normal-world **kernel** execution/write: no SMMU means the only DMA firewall is
    TZASC (plus SoC security controllers/monitors). A kernel attacker could program DMA master
    registers or, if TZASC MMIO is writable from normal world and not locked by EL3/ATF, potentially
    alter TZASC region permissions. Whether that is actually possible on N3 is **unproven**; the
    `dji,tzasc` driver is normal-world code and configures the 7 ports/9 regions at boot, but its
    register-lock state, EL3 ownership, and coverage of every master/port are not visible from Linux.
    `[HYPOTHESIS]`
  - **Fault detection is not recovery:** `illegal_ddr_monitor`/`illegal_address_monitor` and the
    TZASC master/sub-IP callbacks may log/panic on a violation, but no artifact shows a recovery path.
    Do not test TZASC or DMA boundaries from this worktree. `[STATIC]`/`[HYPOTHESIS]`
- **Secure debug / eFuse gates:** see §2.3; `sec_debug_state=0`, TA-signed auth only, `efuse_power`
  only, no Linux eFuse controller, TA efuse commands irreversible. `[LIVE]`/`[STATIC]`

---

## 5. Fault-injection risk map (conceptual only — no procedures)

No fault-injection test was performed or is authorized. This table only ranks where physical
faults could matter and where irreversibility lies; it intentionally omits parameters, timings,
voltages, wiring and register sequences.

| Target class | Known surface (facts) | Theoretical relevance | Brick / irreversibility | Known recovery |
|---|---|---|---|---|
| **eMMC boot partitions / env / eMMC bus** | `boot0`/`boot1` 4 MiB A/B LK, `env` dual UNR0, GPT active slot; RPMB write-once; no AP BootROM/fastboot | Any corruption of selected LK, both LKs, env or RPMB | **High / no known AP recovery** if selected LK or both LK partitions are lost; env both-bad is the documented brick edge; RPMB permanent | Software recovery exists only while a good LK/slot and live session exist (`lk-boot-and-slot-fallback.md`, `update-engine-repair.md`) |
| **Power / voltage / reset / clock** | PMIC/regulators (`regulator_e3t_*`, `apsd-vdd`, `efuse-power`), top-CRG resets, watchdogs, Type-C/charger; `ptn_panic`/env handoffs | Brown-out/reset during eMMC write/LK env update/OTA; faulting boot/TEE timing in principle | **High** during boot/flash; can leave partial eMMC/env or watchdog loop; no workbench-verified recovery | No documented glitch-assisted recovery; only intact alternate slot/LK if state survived |
| **Power/clock/EMI into secure boot / TZASC / TEE** | ATF+TZOS carve-outs, TZASC 7 ports, 7 IRQs; secure debug disabled; TA auth required | Theoretical bypass of signature/TZ debug gate would require SoC-specific characterization; no evidence in project | **High**, unknown; could hang before USB or damage hardware; no recovery method | None known; workbench + sacrificial unit only |
| **SPI / QSPI** | Enabled: `spi@f802b000` + `spi_slave@f8048000` only, both NRF52810 (`wl-nrf52810-master`, `wl-mic-rx-slave`) for wireless-mic link; `spi@f8007000` QSPI `flash@0` (`spinand,mt29f`) **disabled** | Not an AP boot or recovery bus; disturbing SPI1 may affect wireless mic/audio only | Low for boot; not a recovery path | N/A |
| **USB VBUS / Type-C / CC** | `f9100000` OTG + `typecotg@f910c000`; `f9000000` host is internal die only; `otg_state=3`; no power-role sysfs; idle suspend drops USB after ~5 min | External VBUS/role manipulation or back-power; cannot provide a host recovery channel by itself | **Hardware-damage / power-rail uncertainty**; no recovery gain | Replug/physical power-cycle only for idle suspend; no VBUS recovery path |
| **JTAG / SWD / CoreSight / DAP** | CoreSight parent + `dji,coresight-dbg` enabled; trace nodes disabled; `coresight_dap_atclk` clock gate; `dji_breakpoint`; `tzdbg` present; secure debug off | If DAP pads are bonded and fuse/unlock allows, could inspect CPU/TZ state; otherwise gated | **High** if misuse; no documented external header/pinout | Requires teardown + pinout + secure-debug authorization; not available from software |
| **eFuse / OTP / secure-debug auth** | `efuse_power` regulator, no Linux eFuse controller; TA `efuse_pro` / `amt_efuse_bit_rw`; `sec_debug_state=0`; cid `0xe2` signed-auth gate | Fuse/secure-debug state is the hardware root of trust; writes are one-time | **Irreversible by construction** (hazard H8) | None |
| **TZASC / DMA / secure memory** | No SMMU; TZASC 7 ports/9 regions configured by `tzasc` driver; illegal DDR/address monitors; TZOS/ATF carve-outs | DMA into TZOS/TA or TZASC reprogramming if lock/port coverage fails | **High** if secure world is corrupted; no software repair of TZOS/ATF | None known; secure-world recovery/ATF boot ROM not documented |

---

## 6. Gap map: what software can vs cannot answer

| Question / gap | Why software-only cannot close it | Cheapest safe next evidence | Workbench needed? |
|---|---|---|---|
| Is AP UART0 (`f8020000`/ttyS0) bonded to a test pad or connector, and does it carry LK/early boot output? | DT/earlycon proves the SoC UART and firmware config; pad/continuity and logic levels are physical | Read-only DT/earlycon done; physical continuity + scope capture at power-on | **Yes** |
| What is `console=secS0` / `ttySec0` physically connected to? | Virtual tty_sec driver, no MMIO/DT UART, no public spec; opening `/dev/ttySec0`/`tzdbg` is not authorized | Static driver analysis only (`Image_k2` strings; sibling kernel) + workbench/secure-world analysis; do not open node | **Yes** (or secure-world firmware) |
| Does AP LK expose a console or fastboot, how is it entered, and what is the crash fallback threshold? | LK body doubly encrypted; no AP btloader PID; only framework strings | LK key/plaintext or physical LK debug console; do not guess entry combos on production unit | **Yes** (or inner-layer key) |
| Does an AP BootROM recovery exist (USB/UART/strap)? | No DT/config artifact; encrypted LK; no public AP path | SoC boot documentation + physical boot pin/pad analysis; sacrificial unit | **Yes** |
| Are external JTAG/SWD/CoreSight DAP pads present, and are they gated by `sec_debug`/fuse? | DT enables only parent/debug block; pins/mux and fuse lock unknown; `/sys/kernel/debug` denied | Teardown/photo/pin continuity + debug probe read-only; requires secure-debug auth analysis | **Yes** |
| Can normal-world root/kernel DMA into TZOS/ATF or reprogram TZASC? | No SMMU/IOMMU; TZASC lock/EL3 ownership and per-master port coverage are not visible from userland; register writes forbidden here | Secure-world (ATF/TZOS) analysis; or bench instrumentation on sacrificial unit; read-only `/dev/tzasc` not attempted (unknown ioctl/state) | **Yes** (or ATF/TZOS source) |
| Exact eMMC test points / boot-partition physical contact / part supplier | No N3 photos/schematics/boardview; eMMC under shield/BGA unknown; sysfs gives part `8GTF4R` only | Teardown + high-res photos + FCC internal photos + boardview/continuity; eMMC ISP/socket read-only dump in lab | **Yes** |
| EXT_CSD[179] current boot partition / boot partition config | `mmc_utils extcsd read` denied from `su:s0`; no sysfs `ext_csd` attribute | Read-only `mmc_utils extcsd read` from a `dji_services`-permitted lane (operator-coordinated; no writes) | No (service lane) |
| Mass-storage LUN exported node and FBE state | Only file-transfer session reveals it; live host test was SD exFAT, not eMMC | Read-only inspection during an authorized file-transfer session (not eMMC boot recovery) | No |
| `pstore`/ramoops usability | Boot log reports `pstore: Invalid compression size for deflate: 0`; no dump studied | Check `/sys/fs/pstore` read-only after a crash in an authorized session | No |
| Hardware fault-injection thresholds / glitch resistance | No SoC/board documentation; no lab results; destructive and high-risk | Controlled bench only with sacrificial unit, instrumented supply/debug, and operator approval | **Yes** |

---

## 7. Prioritized checks

### 7.1 Read-only software — completed this session (baseline)

1. Dumped `/sys/firmware/fdt` (165,929 B) and decoded all nodes (model, UARTs, SPI/I2C, USB, MMC,
   reserved-memory, TZASC, CoreSight, breakpoint, regulators, efuse_power).
2. Read `/proc/cmdline`, `/proc/partitions`, `/proc/tty/driver/serial`, `/proc/consoles`,
   `/proc/devices`, `/sys/class/tty/*`, `/sys/class/mmc_host/*`, `/sys/block/mmcblk0boot*`,
   `/sys/class/udc/f9100000.usb/*`, `/sys/class/typec_usb_0/typec_usb/otg_state`, driver bindings,
   `/sys/class/misc` and `/sys/class/tzdbg` inventory.
3. Confirmed `dji_sdrs_agent`/`dji.json` UART mapping (`ttyS1` die link, 921600), `libduml_frwk`
   `ttyS4` use, `dji_sys` `ttyS6` ADS-B reference, factory UART/pogo scripts, and Pigeon/G3 sibling
   console surfaces from archive files.
4. Recorded scoped negatives: `/proc/version|meminfo|iomem|misc`, readdir `/dev`, `/sys/kernel/debug`,
   `mmc_utils extcsd read` denied from `su:s0`; old UART-enable register block returns Bus error;
   no SMMU/IOMMU node; no Linux eFuse controller node; no `extcon`/`power_supply` devices.

### 7.2 Remaining safe read-only software checks (no state change)

1. **EXT_CSD[179]/boot config via a permitted service-domain read-only `mmc_utils extcsd read`**
   (currently denied from `su:s0`; do not write/flip). This answers which eMMC hardware boot partition
   is selected and confirms `boot0`/`boot1` sizes/config without physical access.
2. **Retain/repeat the FDT + sysfs baseline as a hashed snapshot** for comparison after any future
   firmware change; no writes to `/sys` or `/dev`.
3. **Read-only LK log/post-mortem collection** (`unrd -g lk_log_*` / `/blackbox/system/lk_log_*.log`
   if present) to see the AP LK's own boot console output without UART. Currently `lk_log_num=0` and
   archived metadata had error-only stubs.
4. **Read-only `pstore` directory listing** after an authorized crash to see whether ramoops still
   works despite the boot warning.
5. **Do not open** `/dev/tzlog`, `/dev/tzasc`, `/dev/ttySec0`, `/sys/kernel/debug/*`, or write
   `/sys/class/tzdbg/optee/level`; these are debug/secure surfaces and not safe probes under this
   task.

### 7.3 Requires physical workbench (clear list)

1. **Teardown + high-resolution board photos (both sides, shields, markings)** for N3/ZV300:
   SoC/PMIC/eMMC/Sparrow2 die, connectors, test pads, POGO pads, shield labels; cross-check against
   FCC `SS3-TKGSM24` internal photos (not in local archive).
2. **Boardview/schematic or continuity map** for: UART0 `f8020000` pinctrl pins (`0x218/0x21c`
   offsets in `pinmux@f5e45000`), UART1 die link `f8025000`, UART2/ttyS4 `f8022000`, USB-C/Type-C
   (`f9100000`/`f9311000`), eMMC `f9300000`/`f9313000`, JTAG/SWD/CoreSight DAP (`0xfa000000`/
   `0xfb010000`), PMIC/rails, and `efuse-power` regulator.
3. **Logic-analyzer/oscilloscope capture on identified UART0 pads at power-on** (3.3 V-safe probe
   only, after continuity/level confirmation) to confirm earlycon/LK output and whether a console or
   fastboot prompt exists. Do not drive unknown pads.
4. **eMMC-level read-only identification/dump in a lab fixture** (boot0/boot1/env/GPT/EXT_CSD) if
   physical pads are identified; **all writes/RPMB operations are out of scope and high risk**.
5. **JTAG/SWD/CoreSight probe check** (`dji,coresight-dbg` / DAP clock/pins) and secure-debug fuse
   state assessment; requires secure-debug authorization and sacrificial hardware.
6. **TZASC/DMA containment validation** on secure-world firmware or instrumented sacrificial unit:
   verify TZASC lock/EL3 ownership and whether every bus master is covered; do not attempt from the
   bench N3.
7. **Power/rail/clock/reset measurement and fault-injection lab work** only with sacrificial unit,
   instrumented supply, recovery plan and explicit operator authorization; high irreversibility
   acknowledged.
8. **USB VBUS/CC/VBUS-role measurement** with an instrumented host/charger if power-role behavior
   becomes relevant; no blind back-powering.

---

## 8. Safety gates and non-goals

- **No hardware or state changes in this track:** only read-only `adb ls/cat/getprop/readlink` and
  local decode of the dumped FDT/logs. No `/dev/mem` access, no TZASC/TZDBG/TZLOG/TEE ops, no `unrd`
  writes, no slot/env/boot changes, no `mmc_utils` write, no fuses/RPMB.
- **High-irreversibility set:** `boot0`/`boot1`, `env`, RPMB, TA `efuse_pro`/`amt_efuse_bit_rw`,
  secure-debug auth, TZOS/ATF, and any power/clock/eMMC fault experiment. No recovery path is known
  for dual-LK loss, both-copies-bad env on a non-booting unit, dead TZOS/ATF, or fuse damage.
- **Do not conflate:** Sparrow2 BootROM/LK rescue (`2ca3:0040` / `18d1:d00d`) is radio-die only and
  needs a live AP; SD mass-storage export is not eMMC boot recovery; `ttyS1` is the die link, not an
  AP console; `console=secS0` is a virtual `tty_sec` console, not a DT UART; the old POGO/uart factory
  script comments do not match the live N3 DT.
- **Evidence preservation:** if a future authorized session collects new hardware evidence, record
  device, firmware, date, method, source and limitations; preserve raw dumps and do not overwrite
  backups (`AGENTS.md` §1.2). Physical fault-injection work must stay out of this receive-only track
  until a separate authorized track with sacrificial hardware and recovery gates exists.
