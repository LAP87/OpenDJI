# OpenDJI Technical Lexicon

Compact reference of protocol terms, wire formats, addresses, hardware IDs, device paths, and scoped negative findings. Status key: ✅ live-verified on hardware · ⚠️ static / partial · ❌ disproven (with date and scope).

---

## 1. Core Terms

| Term | Meaning |
|---|---|
| **DUML** | DJI's physical framing protocol (`0x55` sync, CRC-8/CRC-16, 8-bit `pack-id` sender/receiver). |
| **DUSS** | DJI's service layer above DUML (events, routing, 16-bit `host-id` / `logiid`). |
| **mb** | Message bus — DUSS transport layer (`mb_send_message_logic`, `@/duss/mb/<host-id>`). |
| **host-id (`logiid`)** | 16-bit DUSS address: `(machine << 8) \| service_index` (e.g., `0x1c05`). |
| **pack-id** | 8-bit DUML wire address: `((index & 7) << 5) \| (machine & 0x1f)`. |
| **Sparrow2 ("C5")** | DJI's internal 5.8 GHz SDR/modem die (`2ca3:1020`, USB 3.0 `5000M`, 11 `ff/43/01` interfaces). |
| **BootROM / LK** | Sparrow2 recovery/flash states: BootROM `2ca3:0040` (`brload`), Little Kernel `18d1:d00d` (`eagle-fpga`). |
| **RXDFE2 / RXDFE3** | Active N3 receive front-end chains (`0x52043000` / `0x52044000`, `ANT2` / `ANT3`) feeding `0x50020000` Ch1 DMA → SHARERAM `0x731d8000`. |
| **S2Whole** | Sparrow2 internal binary telemetry (`iface 7`, `s2_da`, magic `0x64f6`, 64 opcodes, no raw I/Q). |
| **UNR0** | Ping-pong dual-copy KV format used on `env`, `factory_raw`, and `cali_raw1` (CRC-32, generation ordinal). |
| **ZV300 / ZV902** | Platform codenames: `ZV300` = Goggles N3 (`e3t_zv300`), `ZV902` = Goggles 3 (`e3t_zv902`), `ZV900` = Goggles 2, `ZV901` = Integra. |
| **sys_perf** | `/blackbox/system/sys_perf/{0..3}` — rotating log directory used by `sys_perf_monitor` (`tar` filename hook). |
| **odji-mods** | MIT `LD_PRELOAD` mod loader (`libodji_loader.so`) + C mod API (`odji_mod_t`) + UI/SDR mods. |
| **Bionic `LD_PRELOAD` trap** | On Android 9 (bionic API 28), an `LD_PRELOAD`ed `.so` referencing `stdio`/`pthread`/`dirent` deadlocks at startup (`futex_wait`). |
| **R1–R5 (Historical scoping note)** | External analog alternatives (R1–R4: external Wi-Fi SDR/dongles, OpenVRX/C5VRX, HDMI/AVIN/UVC) temporarily set aside during internal Sparrow2 bring-up so that track stayed focused; open as separate optional tracks (not substitutes for internal Sparrow2). R5 (paid/device-locked proprietary ecosystems) remains out of scope. |
| **UavSwitch menu** | `DuStatusMenuUavSwitchDataSource` — the `Status → Switch Aircraft` Embedded Wizard auto-object in `libew_gls.so` (N3 `0900` auto-object @ `0x640c730`); the switch/pairing flow is F1-driven (`ConfirmPairingF1Switching`). |
| **GUI state (ac103)** | `dji_glasses` reports gui stat `0/1` to `dji_sys` (`ac103_gui_info_callback`); `0` = inactive → `ac103_usb0_into_suspend(1)` — USB/ADB drops after ~5 min without recognized input; `KEY_UNKNOWN` `sendevent` pokes do not reset the idle counter. |

---

## 2. DUML v1 Frame & Multiprotocol Demux ✅

```text
[0]      0x55
[1..2]   length (u16 LE): byte1 | ((byte2 & 0x03) << 8)   [byte2 bits 2..7 = version nibble, V1 = 0x04]
[3]      crc8 over bytes[0:3]   (seed 0x77, reflected poly 0x8c)
[4]      sender   (pack-id)
[5]      receiver (pack-id)
[6..7]   seq      (u16 LE)
[8]      cmd_type (1 byte: 0x40=REQ_ACK, 0xC0=RSP, 0x42=NO_ACK, 0xC2=NO_ACK_RSP, 0x00=PUSH)
[9]      cmd_set
[10]     cmd_id
[11..]   payload  (XOR'd with seq if (cmd_type & 0x0f) == 3)
[..]     crc16    (u16 LE over all preceding bytes; seed 0x3692, poly 0x8408)
```

`libduml_frwk.so` byte-stream demux also accepts `0x5a` (Apple **iAP2**), `AA 55` (**CAN** frames), and `0xff` (escape).

---

## 3. DUSS Addressing & Service Map (N3 / G3) ✅

- `packid = ((index & 7) << 5) | (machine & 0x1f)` (`logiid2packid @ 0x1069d0`)
- `host_id = ((packid >> 5) & 7) | ((packid & 0x1f) << 8)`

| Service | Machine | Index | `host-id` | `pack-id` | Live Status |
|---|---|---:|---|---|---|
| `glass_service` (`dji_glasses`) | `0x1c` | 0 | `0x1c00` | `0x1c` | `WM150 GL` |
| `system_service` (`dji_sys`) | `0x1c` | 1 | `0x1c01` | `0x3c` | `zv300 gl Ver.02` |
| `amt_service` | `0x1c` | 2 | `0x1c02` | `0x5c` | `e0` |
| `upgrade_agent` | `0x1c` | 3 | `0x1c03` | `0x7c` | Silent |
| `sec_service` | `0x1c` | 4 | `0x1c04` | `0x9c` | Zeros |
| `upgrade_service` (`0xbc`) | `0x1c` | 5 | `0x1c05` | `0xbc` | `zv300 gl Ver.02` / `zv902 gl Ver.04` |
| `hdvt_gnd` (Sparrow2 die) | `0x0e` | 0 | `0x0e00` | `0x0e` | `zv300_gls rc Ver` |
| `gfsk_agent` | `0x0e` | 3 | `0x0e03` | `0x6e` | `00/01` |
| `sdrs_agent` | `0x0e` | 4 | `0x0e04` | `0x8e` | `00/00`, `00/01`, `00/ff`, `06/76,79` |
| `wlm` | `0x0e` | 7 | `0x0e07` | `0xee` | Uses `0x51xx` |

---

## 4. Key Memory & Hardware Registers (Sparrow2 N3 `fw 0900`)

| Address | Meaning | Status |
|---|---|---|
| `0x00000400` / `0x00000890` | Stock AP entry / `do_system_init[omc_init]` (`0x00028781 -> 0x00051001`) | ✅ |
| `0x00051000` / `0x61180000` | Volatile AP hook `s2_ap_hook.bin` ITCM / `.bss` in former LK-SRAM | ✅ |
| `0x61100000` / `0x6110bcc9` | LK base (`eagle-fpga`) / `tbb[ap]` no-jump patch (`0x57`) | ✅ |
| `0x71047e0c` (`0x71047e3c`/`b058`) | L1C Band 4 table (expanded `NF 0x08ec..0x0adf` = `5470.5..5969.5 MHz`) | ✅ (patch in LK only!) |
| `0x71201ddc` / `0x50020000` | Live dump-engine base pointer / Ch1 DMA controller | ✅ |
| `0x71202e64` | `RXDFE_DUMP_CTRL` (`+0x2e` tap, `+0x2f` enable, `+0x30` `ant_mask`) | ✅ |
| `0x71252a18` (`+0x904/90c/910`) | `g_link_ctx[0]`: `bw_cfg` (`0x7125331c`), `scan_freq_0/1` (`0x71253324/28`) | ✅ |
| `0x52043000` / `0x52044000` | Active `RXDFE2` (`ANT2`) and `RXDFE3` (`ANT3`) | ✅ |
| `0x52080000..0x5209ffff` | `TXDFE` MMIO (writable by the shared guard in `s2_ap_hook.c`; CP/TX release `0x50013150..0x5001315f` remains guarded; N3 same-value write read back, TX not demonstrated) | ⚠️ guard + same-value write live; TX open |
| `0x731d8000..0x733bffff` | SHARERAM I/Q DMA ring (mapped RW via AP MPU `R12`) | ✅ |

---

## 5. Key DUML `set/id` Commands

| `set/id` | Target | Meaning | Status |
|---|---|---|---|
| `00/00`, `00/01`, `00/ff` | All / `0x0e` / `0x8e` | Ping / Get Version / Build String | ✅ |
| `00/4f` | `0xbc` | Pull firmware identity XML (24 chunks, `3,360 B`) | ✅ |
| `00/89` → `00/8a` | AP hosts (`0xbc`, `0x3c`, `0x8e`) | `duss_event_shell` (`dump`, `stat`, `msg_send`, `capture`) | ✅ |
| `07/60..07/65` | `0x1b` | G3 (`ZV902`) session ADB root enable | ✅ |
| `19/31` | `0x5d` (`dji_blackbox`) | N3 `fw 0900` log-export RCE (`bb_event_cb_log_export_ext`) | ✅ (`0900`) / ❌ (`1000+`) |
| `09/45`, `09/a4` | `0x0e` | Radio/link status (`b3=chan`, `b4=band`) / watch/link flag | ✅ |
| `09/2c` | `0x0e` | Die TM identity (`54 4D 19 05` → `"Sparrow"`) | ✅ |
| `09/55 0002` | `0x0e` | CP state (`00` Idle .. `07` Search .. `0a` L1C_ERR) | ✅ |
| `09/55 00640018` | `0x0e` | Factory console (silent / `-1002` on retail N3 & G3) | ❌ (retail gated) |
| `09/0d` | `0x0e` | Parallel channel select (acked when linked, ignored by stock UI) | ⚠️ |
| `53/00` | `0x1c` | GUI accessibility tree (52 nodes) | ✅ |

---

## 6. Device Paths & Hardware Files

| Path | Purpose | Status |
|---|---|---|
| `/data/local/tmp/odji/` | `odji-mods` runtime dir, `analog.*`, `sdr-canvas.bin`, `menu.cmd`, `DISABLED` | ✅ |
| `/data/dji/boot-adb.sh` | Boot ADB switch script (`service.adb.root=1`) | ✅ |
| `/blackbox/system/md_upgrade.zip` | SWARM md-upgrade payload — `dji_sys` unzips to `/blackbox/upgrade/` and root-executes `md_upgrade/upgrade_script.sh` (set `0x54`, id `0x30`) | ⚠️ static |
| `/data/upgrade/temp.zip` | `dji_agent` internal-upgrade payload — extracted + `upgrade.sh` executed as root | ⚠️ static |
| `/blackbox/system/sys_perf/{0..3}` | `sys_perf_monitor` tar hook directories | ✅ |
| `/dev/ttyS1` (`921600`) | Sparrow2 LK interactive `] ` console (boot) / one-way telemetry (runtime) | ✅ |
| `/dev/gps_dev` | GNSS device node — `dji_sys` opens it via `duss_hal_device_open` (`gnss_enable_loop`); N3 also loads `/vendor/lib64/gps.default.so` via `libduml_hal` | ⚠️ |
| `/vendor/lib64/gps.default.so` | N3 and G3: explicit-path `dlopen` from `libduml_hal` (loader edge confirmed on N3 via `/system/lib64/libduml_hal.so`, SHA-256 `3df35f7d…`). N3: 130,936 B, stock MD5 `3d16501de7a4ed0d7232eb4611dccd03`; 15-byte `DT_SONAME`→`DT_NEEDED` `/vendor/b.so` swap, patched MD5 `18512db0aee96d3ad6d94292423e35f3`; `analog-n3`/tinkerglass PR #228 report N3 `0900`/29024 cold starts. G3: 33,680 B, `libandroid_net.so\0` 18-byte `DT_NEEDED` swap — viable, unimplemented | N3 ✅+⚠️ / G3 ✅+⚠️ |
| `/vendor/default.prop` + N3 early init hook | Stock `default.prop` is loaded before `LoadBootScripts()`; an appended `ro.boot.init_rc=/vendor/<hook>.rc` makes init parse only the hook rc, which imports `/init.rc`, `/init.devtmpfs.rc`, `/system/etc/init` and a flat `/vendor` service rc. Live-verified pre-free `.init` capture at `0.748 s` (zero eMMC writes); stock restored and post-reboot stock verified. See [N3 early boot hook](firmware/n3-early-boot-hook.md). | N3 ✅ live (fw `0900`/29024) |
| `/dev/input/event0..3` | N3 input map: `event0` `gpio_keys` (kbd), `event1` `ext_touch`, `event2` `ext_key` (sysrq kbd), `event3` `omc_keys` — read directly by the `dji_glasses` EW BSP | ✅ |
| `/sys/class/gpio/gpio0` | Sparrow2 `reset_pin` (`0 → 11 ms → 1` → BootROM) | ✅ |
| `/sys/class/backlight/aw99703-bl/brightness` | Screen backlight (`0..2047`, default `1453`) | ✅ |
| `/vendor/modem_firmware/sparrow2/` | Encrypted Sparrow2 images (`bootarea`, `ap`, `cp`, `dsp`, `l1c`, `scp`, `pwr`, `ipc`) | ✅ |
| `/dev/dji_display` / `/dev/unrd` | Display driver (51 `'D'` ioctls) / UNR0 driver (`10:120`, `u:object_r:device:s0`) | ✅ |
| `/dev/fmem` | N3 read-only physical-memory device (`crw------- root root`, `device:s0`); readable from `su:s0` and live from a `dji_services` `LD_PRELOAD` service; exposes System RAM `00000000-3b9fffff`; `/dev/mem` reads return `EPERM` (custom `devmem limit`) | N3 ✅ read-only |
| `/mnt/media_rw/sdcard0` / `/mnt/media_rw/emulated` | N3 media volumes: microSD is logical `INTERNAL` master (`NormalRecord` DCF path on `sdcard0`); built-in 140 MiB eMMC exFAT partition (`p24`) is `EXTERNAL0` at `emulated`, and stock `BackgroundRecord` hardcodes it for rolling clips. See [N3 media and DVR storage](firmware/n3-dvr-media-storage.md). | N3 ⚠️ config + decomp; NormalRecord live, BackgroundRecord live test pending |

---

## 7. Sparrow2 CEVA-X DSP (`dsp` / `BLLK`)

| Term | Meaning |
|---|---|
| **CEVA-X DSP** | VLIW DSP core in the S2 radio chip; `SC.mov version,rN` reads `0x4500131F`; scalar side + two vector units (`VA`/`VB`/`VM`) |
| **Cell** | 16-bit instruction word; instruction = 1–4 cells, little-endian; `F8xx` prefix for long immediates/absolute addresses |
| **Line reversal / `lmap`** | 16-byte line of 8 cells executes from highest-address cell down; `lmap(m) = (m & ~0xF) \| (0xE - (m & 0xF))`, self-inverse |
| **Packet** | Instructions issued together; opcode cell bit 14 = packet continues; one instruction per unit per packet |
| **Units** | `SC` scalar/address, `S` move/shift, `M0`/`M1` multiply/ALU, `LS0`/`LS1` load/store, `SQ` sequencer, `VA`/`VB`/`VM` vector |
| **Registers** | `r0-7` address, `g0-7` general, `a0-15` accumulators (`aNl`/`aNh` halves), `lci0` loop count, `s0-3` steps, `sp`; vector `vi0-11`, `vo0-3`, `vc0-3`, `vpr0-2`, `modv0-2` |
| **Store saturation** | On after reset (writes `0x7FFFFFFF`); disable with `S.mov #0x1B,modg` |
| **No interlocks** | Early reads return the old value; safe scalar rule = 5 packets, `SQ.mov` reads +3 early; vector `VB.vadd32/vsub32/vshift` early read returns 0 |
| **`SQ.bkrep`** | Hardware loop, runs `lci0 + 1` times, low 16 bits of lci0 only; two packets after loop end run every pass |
| **Vector setup** | `SC.lbf #0x1,vux`; `VB.vlbf #imm,FIELD` (`vps0 C6`, `vmsn0 AC`, `vsatmod C2`, `vrndx CA`, `vrndv 9E`); `SC.lbf #0x0C,stride0`, `SC.lbf #0x0,stride1` for 64-byte loads |
| **Vector registers** | 64 bytes per register = two units × 8×32-bit; 4-bit field: 0-11 `vi`, 12-15 `vo`; `{8op}` = 16×32-bit results |
| **`VA.vmpyxp`** | Packed int16 complex multiply; `vps0` sets shift (0→>>16, 4→>>13, 12→>>7, 15→>>4; 6/7/16→zero; `19-vps0` for 8..15) |
| **Program DMA** | CPM `0x08` ext source, `0x0C` prog dest, `0x10` size/start, bit 29 busy |
| **Data DMA** | CPM `0x1C` ext, `0x20` internal, `0x24` control\|size (`0x1C000000` ext→int, `0x5C000000` int→ext), bit 29 busy; ~2.3/3.3 GB/s |
| **Power/IO** | CPM `0x250` bits 1..0: never write `3` without wake source; `SC.in{dw}` without `cpm` stalls; bus reads during data DMA stall |
| **Interrupts** | Vector table at P 0; IRQ P `0x80`, `SQ.trap3` P `0x2C0`; imask = `modp` bits 8..13; GIC-400 at `0x50080000` (dist `0x50081000`, CPU `0x50082000`), 288 IDs |
| **Live N3 `dsp.img`** | `/vendor/modem_firmware/sparrow2/dsp.img` 245,408 B, SHA-256 `bcf07066…fcc748`; IM*H v2 PRAK/TBIE, one BLLK 244,800 B, entry/chunk address `0x73200000`, `plain_cksum 0xeb6d6606`; decrypted `BLLK` word sum matches |
| **N3 vs G3 DSP** | N3 `0900` BLLK 244,800 B and G3 `1600` BLLK 255,040 B share first `0x300` bytes (vector table + entry stubs), first diff `0x361` |
