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
| **R1–R5 (Rejected)** | Rejected external analog workarounds (`kepyur`/RTL8812BU, OpenVRX/C5VRX, HDMI/AVIN, paid plugin ecosystems). Analog is solved 100% internally via Sparrow2. |
| **UavSwitch menu** | `DuStatusMenuUavSwitchDataSource` — the `Status → Switch Aircraft` Embedded Wizard auto-object in `libew_gls.so` (N3 `0900` auto-object @ `0x640c730`); the switch/pairing flow is F1-driven (`ConfirmPairingF1Switching`). |
| **GUI state (ac103)** | `dji_glasses` reports gui stat `0/1` to `dji_sys` (`ac103_gui_info_callback`); `0` = inactive → `ac103_usb0_into_suspend(1)` — USB/ADB drops after ~5 min without recognized input; `KEY_UNKNOWN` `sendevent` pokes do not reset the idle counter. |
| **HDZero** | Divimath's low-latency digital FPV system; DM5680 baseband, open VTX/goggle firmware. On G3, an alpha mod receives 540p60 narrowband on Sparrow2 `bw=5` (20 MHz, 30.72 MS/s) — see `digital-video/hdzero.md`. |
| **ArtLynk / AR8030** | Artosyn's link stack: AR8030 radio baseband (USB ground / SDIO air), AR9201 "Sirius" app+radio SoC, AR9311 AArch64 host. 20 MHz downlink, 2048-FFT, 16-QAM, QC-LDPC. No DJI-goggle receiver. |
| **Virtual Flight** | Stock G2/Integra USB video mode (H.264 in, 1080p100, 0 B-frames); used by `goggles-bridge`, G2SimLink, Goggles2Stream. Display only. |
| **PC Display** | tinkerglass G3 mod: encoded video over `ff/54/03` USB or TCP `42420`, head pose back at 100 Hz; host side `eyepiece-pc`. Display only. |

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
| `0x52080000..0x5209ffff` | `TXDFE` MMIO (**guarded by default in `s2_ap_hook.c`; writable in the `ODJI_TX_ENABLE=1` build**) | ✅ |
| `0x731d8000..0x733bffff` | SHARERAM I/Q DMA ring (mapped RW via AP MPU `R12`) | ✅ |

---

## 5. O4 Air Side (`za530` / `za5305` / SDR 2) ⚠️

| Item | Value | Status |
|---|---|---|
| O4 Lite / Air Unit root | `dst 0x1D`, `set 0x19`, `id 0x31`, payload `01 02 00 <len> <string> 00`; `dji_blackbox` → `system("busybox df \| grep …")` | ⚠️ third-party live |
| Goggles N3 equivalent | `dst 0x5D`, same set/id and payload | ✅ ours |
| Air-router pack-ids | `0x1D` blackbox, `0x28` presence, `0x48` device info, `0x68` serial, `0x1F`, `0x0F` | ⚠️ |
| Reply codes (`19/31`) | `00` ok · `E8` ran/no match · `D7` busy · `E0` no handler | ✅ N3 / ⚠️ O4 |
| SELinux flip (`za530`) | one byte at phys `0x011c5998`, kernel `5.4.123-rt59`; not persistent | ⚠️ third-party |
| DroneID packets | `AA`/`CRYP` (SM2-wrapped AES key) + `87`/`INFP` (AES-128-CTR), shared 4-byte `hashcode` | ⚠️ mixed |
| `CRYP` layout | `[10:74]` C1 (x‖y) · `[74:106]` C3 · `[106:122]` C2 (16-byte key) · CRC-16 last 2 | ⚠️ |
| `INFP` layout | `[10:18]` nonce8 · `[18:20]` len LE · `[20:]` ciphertext · IV = nonce8‖0×8 | ⚠️ |
| DroneID telemetry | lon `22`, lat `26`, alt `30`, height `32`/10, yaw `40`/100, gps ms `42`, pilot `50/54`, home `58/62`, type `66`, uuid len `67` | ⚠️ |
| v3 DroneID raster | 2414.5/2429.5/2444.5/5756.5/5776.5/5796.5/5816.5 MHz; 640 ms; `i=(r+6)%7`; 163.84 s supercycle; 2459.5 excluded | ⚠️ public spec |
| Gyro part (2026 O4 Pro) | ICM-40609-D (`I469D`); `INTF_CONFIG1 0x4D` reset `0x91`, proposed `0x51` | ⚠️ third-party |
| Attitude track | `djmd`, 1 kHz unit quats `[w,x,y,z]`, each stored twice, −3 dB ≈ 143 Hz; only with RockSteady+HorizonSteady off | ⚠️ |
| SDR 2 AOA | `18d1:4ee1` → `18d1:2d00`; control `51`/`52`/`53`; FCC `2ANDR-DST2501` | ⚠️ third-party |
| SDR 2 gimbal DUML | `04/01` stick (centre `1024`, range `474..1574`) · `04/4C` `FE08` recenter / `FE09` flip / `0208` follow / `0108` FPV · `04/14` timed angle · `04/50` params | ⚠️ Pocket only |

## 6. Key DUML `set/id` Commands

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

## 7. Device Paths & Hardware Files

| Path | Purpose | Status |
|---|---|---|
| `/data/local/tmp/odji/` | `odji-mods` runtime dir, `analog.*`, `sdr-canvas.bin`, `menu.cmd`, `DISABLED` | ✅ |
| `/data/dji/boot-adb.sh` | Boot ADB switch script (`service.adb.root=1`) | ✅ |
| `/blackbox/system/md_upgrade.zip` | SWARM md-upgrade payload — `dji_sys` unzips to `/blackbox/upgrade/` and root-executes `md_upgrade/upgrade_script.sh` (set `0x54`, id `0x30`) | ⚠️ static |
| `/data/upgrade/temp.zip` | `dji_agent` internal-upgrade payload — extracted + `upgrade.sh` executed as root | ⚠️ static |
| `/blackbox/system/sys_perf/{0..3}` | `sys_perf_monitor` tar hook directories | ✅ |
| `/dev/ttyS1` (`921600`) | Sparrow2 LK interactive `] ` console (boot) / one-way telemetry (runtime) | ✅ |
| `/dev/gps_dev` | GNSS device node — `dji_sys` opens it via `duss_hal_device_open` (`gnss_enable_loop`); the GPS access path on N3, which has no GPS HAL | ⚠️ |
| `/vendor/lib64/gps.default.so` | N3: orphaned vendor GPS HAL blob — no loader edge (no `/hw/` directories, no `hw_get_module` callers, zero `dlopen` in `dji_sys`); not loaded at boot (❌ 2026-12-08). G3 `fw 1400`: opened once per boot by `dji_sys` via `libduml_hal` explicit-path `dlopen`; `libandroid_net.so\0` = byte-exact `18 B` `DT_NEEDED` swap window — viable, unimplemented | N3 ❌ / G3 ✅+⚠️ |
| `/dev/input/event0..3` | N3 input map: `event0` `gpio_keys` (kbd), `event1` `ext_touch`, `event2` `ext_key` (sysrq kbd), `event3` `omc_keys` — read directly by the `dji_glasses` EW BSP | ✅ |
| `/sys/class/gpio/gpio0` | Sparrow2 `reset_pin` (`0 → 11 ms → 1` → BootROM) | ✅ |
| `/sys/class/backlight/aw99703-bl/brightness` | Screen backlight (`0..2047`, default `1453`) | ✅ |
| `/vendor/modem_firmware/sparrow2/` | Encrypted Sparrow2 images (`bootarea`, `ap`, `cp`, `dsp`, `l1c`, `scp`, `pwr`, `ipc`) | ✅ |
| `/dev/dji_display` / `/dev/unrd` | Display driver (51 `'D'` ioctls) / UNR0 driver (`10:120`, `u:object_r:device:s0`) | ✅ |

---

## 8. Sparrow2 CEVA-X DSP (`dsp` / `BLLK`)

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
| **CEVA live bootstrap (N3 `0900`, third-party)** | Tinkerglass PR #64 (closed 2026-12-27): 26-word/104 B Thumb-2 trampoline at `0x73068080` hooks L1C2 search `bl` at `0x73029ebc` (`0xfcfdf028`→`0xf8e03f3e`, stock target `0x730528ba`); trigger/tick/boots `0x7124fff4/ff8/ffc`; L1C pulses DSP reset/boot via `0x500d0004/08/0c` and `0x50013090/94`. Volatile RAM only, fw `01.00.0900` specific | ⚠️ third-party live bench |
| **MRS1 / MPC1 (CEVA analog worker ABI)** | `MRS_ID 0x3153524d`; wide token `0x3253524d`; CP ABI `MRS_ABI 0x3143504d`; mailbox `MRS_BOX 0x733b6000`; result `0x733b5000` (4,032 B); boot/stage/input `0x733b7000/0x733b7400/0x733b8000` (16,128 B fixture), limit `0x733bc000`; CP info `CP_CTRL_ADDR+0x600`; piece 2,016 samples, budget 81,900 cycles @624 MHz (~131 µs). Loader 544 B, stage 2,336/2,496 B (10/20 MHz) | ⚠️ third-party live bench |
| **N3 CEVA capture layout** | Ring `0x732f0000..0x733a4000` (6×122,880 B = 737,280 B), frame buffer `0x733a4000..0x733b4000` (64 KiB), CP result/worker regions above; `PK_RING_BASE=0x732f0000`, `PK_RING_MS=6`, `N3_PIECE=2016` | ⚠️ third-party live bench |
| **DSP ownership marker (`radio`)** | Tinkerglass analog data file: plain `<boot_id>` = normal radio ownership; `dsp <boot_id>` = CEVA owned; `blocked <boot_id>` = unconfirmed STOP/stock recovery, refuses analog sessions until power cycle; other-boot ID ignored/unlinked, malformed/unknown refused | ⚠️ third-party / source |
