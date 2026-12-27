# O4 Air Unit (`ZA530_LITE`) — hardware, USB, DUML and Sparrow2 modem

[O4 research](README.md) · [O4 H.264 codec negotiation](o4-h264-codec-negotiation.md) · [O4 TDD and baseband](o4-tdd-and-baseband.md) · [O4 air-unit attack plan](../root-and-security/o4-airunit-attack-plan.md) · [Sparrow2 architecture](../sdr/sparrow2-architecture.md)

**Scope:** Measurements and static analysis of a retail DJI O4 Air Unit (non-Pro, `ZA530_LITE`, platform `e3t_za530`, fw `01.00.0400` / internal `10.00.17.07` / build `29696`), observed 2026-12-08 and 2026-12-09. Do not extrapolate unverified details to the O4 Air Unit Pro (`za530_pro` / `za5305`) or other firmware builds.

---

## 1. Hardware, OS and storage inventory

**LIVE** (captured on `e3t_za530` build `29696`, 2026-12-08):

| Item | Value |
|---|---|
| Product / model | `ZA530_LITE`, `Machine model: DJI e3t za530 V2 platform`, `hw 05.01.01.00` |
| Host SoC | DJI E3T: 4× Cortex-A55 (`0x412fd050`), 1 GiB DDR (373 MiB Linux, 642 MiB reserved) |
| Coprocessors / media | 2× CEVA DSP (`ss_dsp0`/`ss_dsp1`), Hantro HEVC/H.264 codecs, 4 OP-TEE TAs (`/vendor/ta/`) |
| Camera / PMICs | `OV48B2Q` on I2C `14-0036` (image also ships `IMX581` configs); `TPS65912` + `LP8758` (`15-0060`) |
| Host USB controllers | `f9100000.usb` (`dwc3` peripheral, external USB-C) and `f9000000` (`xhci-hcd` USB 3.0 host → Sparrow2) |
| Storage | 32 GiB `DV4032` eMMC, 23 partitions |
| OS | Android 9 (`PD1A.180720.031`), `userdebug`/`test-keys`, `ro.debuggable=1`, `ro.secure=1` |
| Firmware | external `01.00.0400`, internal `10.00.17.07`, build `29696` |
| Kernel | `5.4.123-rt59-g0ae7195fb52d-ab29696 #4 SMP PREEMPT_RT` (Apr 14 2026), aarch64 |
| Kernel symbols | **`CONFIG_KALLSYMS_ALL=n`** (36,013 `T/t/W/A` text symbols only; no data object symbols) |
| Active slot | **slot 1** (`androidboot.slot_suffix=1`); **A/B slots are byte-identical** (`system`, `vendor`, `tos`, `normal`, `scp`) |
| Verity / SELinux | `/system` dm-verity mode 2 (`restart_on_corruption` via `dm-0`); `/vendor` raw ext4 without verity; SELinux enforcing |
| OTA manifest | module `0802` (`ZA530_E3T`), formal `01.00.0400`, **`antirollback = 1`** (`0xdc610101`) |
| RPMB checks (LK) | `SecureDebug`, `MODEL-FLAG`, `DJICARE`, `DMVERITYDIS` |

### eMMC partition summary

| Partition | Size | Format / notes |
|---|---|---|
| `gpt` | 16 MiB | GPT (23 partitions, 32 GiB `DV4032` eMMC) |
| `env` | 16 MiB | `UNR0` bootloader env, A/B slot flags, `HW_VER`, `external.package.version=01.00.04.00` |
| `panic` | 16 MiB | 100% all-zeros |
| `factory` / `factory_raw` | 16 MiB each | ext4 (`board_id.txt`, `device_id.txt`, `camera/*.cali`) / `UNR0` (`IMU0`, `IMU1`) |
| `cali` / `cali_raw1` / `cali_raw2` | 32 / 8 / 8 MiB | ext4 (`sdr/nvram/*`, `camera/OV48B2Q/*`) / `UNR0` (`EEP0..3`, `IMU2..4`, `U_CFG`, `AGPS`, `P_HASH`, `P_REC`) / `cali_raw2` 100% all-zeros |
| `scp` / `scp_2` | 16 MiB each | E3T secure coprocessor (`IM*H` v2 product `0xb20000`), A/B identical |
| `tos` / `tos_2` | 16 MiB each | TEE OS (`IM*H` v2 product `0xb20000`), A/B identical |
| `normal` / `normal_2` | 32 MiB each | kernel/boot (`IM*H` v2 product `0xb20000`), A/B identical |
| `system` / `system_2` | 464 MiB each | ext4 (dm-verity mode 2), A/B identical; embeds 48.9 MiB `/squashfs_img` → `/dev/block/ram0` → `/squashfs/img` |
| `vendor` / `vendor_2` | 64 MiB each | ext4 (no verity), A/B identical |
| `userdata` | 64 MiB | `/data` ext4 (OTA manifest, camera/WLM settings) |
| `blackbox` | 1024 MiB | `/blackbox` ext4 (`lk_log_*`, `kmsg.log*`, `system.log*`, `upgrade.log*`, `teec.log*`, `sdrs/SDRUART-*`, `S2Whole-*`) |
| `reserve` | 3584 MiB | 100% all-zeros |
| `media` | 23.8 GiB | internal exFAT flight storage exposed over USB mass storage (`DCIM/`, `MISC/`) |
| `cache` | — | volatile |

**Tooling quirk (`LIVE`):** toybox `dd` on build `29696` rejects suffix block sizes (`bs=1M` fails with `illegal number`); pass numeric values such as `bs=1048576`.

---

## 2. USB and air-side DUML interface

**LIVE** (build `29696`, 2026-12-08):

| Item | Value |
|---|---|
| USB VID:PID | **`2ca3:0020`** (`bcdDevice 0x0504`) — identical VID:PID to G3/N3 |
| `iProduct` / `iSerial` | `O4-<serial>` / `123456789ABCDEF` (same default serial as G3 — disambiguate by `iProduct` or bus/address) |
| Stock USB config | `rndis,mass_storage,bulk,acm` (5 `ff/43/01` bulk interfaces `3..7`) |
| Live DUML pipe | **interface 4 (`EP 0x04` OUT / `0x85` IN)**; interface 5 consumes writes silently; `3/6/7` time out |
| Mass storage / RNDIS | exposes internal `media` exFAT (`DCIM/`, `MISC/`); RNDIS is inert stock (no DHCP, no `192.168.60.x` listener) |
| Handshake / beacon | No Assistant/glass handshake; broadcasts 1 Hz beacon on iface 4: `src=0x48` (`ve_air:2`) → `dst=0x2a` (`pc:1`), `cs=0x00 ci=0x81`, 64 B `"ZA530..."` |

### Air-side vs goggles DUML addressing

| Host | Goggles (ground) | O4 Air Unit |
|---|---|---|
| `network:0` / `dji_network` | `0x1B` | **`0x07`** |
| `blackbox` | `0x5D` (index 2) | **`0x1D`** (index 0) |
| `ve_air` | — (remote) | `0x08 + idx` (`0x48` broadcasts) |
| `glass` | `0x1C + idx` | absent |
| `pc` | `0x0A` / `0x2A` | `0x0A` / `0x2A` |

### Verified service and command-surface observations (build `29696`)

- **LIVE:** `07/60..6F` sent to `dst=0x07` from both `src=0x0A` and `src=0x2A` produced zero replies and no gadget change across all 32 combinations. The G3 `07/64` personality-switch primitive is **absent** on build `29696`.
- **LIVE:** `dji_blackbox` runs as `user root group root` (not `dji_services`). Its `19/31` ext log-export handler answers on **`dst=0x1D`** when addressed from **`src=0x0A`** (`src=0x2A` is unanswered) and did not apply character filtering on build `29696`, unlike G3 build `38460`.
- **STATIC:** `dji_engpc` on the air unit is the UNISOC/Spreadtrum WCN connectivity calibration/AT daemon (`vendor:/etc/engpc/chnl/normal.conf`, `wifi_enable: 0` in `wlm_cfg.json`), unrelated to G3's `dji_network` DUML handler.

### Root entry and ADB activation

**LIVE** (build `29696`, 2026-12-08):

- **Wire format (`19/31`):** `cmd_set=0x19`, `cmd_id=0x31`, `ack=0x40`, payload `01 02 00 <len> <client string> 00`. The handler runs `busybox df | grep <string>` through `system()` as `uid=0`. Replies: `00` rc 0, `e8` non-zero rc (shell ran), `e0` no handler, `d6` filtered (not observed on build `29696`). `;`, space, `$`, `|`, `(`, `#`, backtick and `&` all pass; `foo&` returns `00` (backgrounding makes rc 0), confirming real shell interpretation.
- **Recon oracle:** the reply byte is a one-bit rc oracle; `grep <pattern> <file>` and `foo;test …` chains read files and test predicates without executing writes.
- **Two-injection root dance:** (1) write `/data/dji/boot-adb.sh` containing `setprop service.adb.root 1`, `setprop sys.usb.config none`, `sleep 2`, `setprop sys.usb.config rndis,mass_storage,bulk,acm,adb`; (2) run it via `foo;sh /data/dji/boot-adb.sh`. The DUML pipe drops mid-sequence and the gadget returns ~15 s later as `rndis,mass_storage,bulk,acm,adb`.
- `adbd` is present on the rootfs but disabled in the stock composition (`rndis,mass_storage,bulk,acm`). Because the build is `userdebug` with `ro.debuggable=1`, enabling `adb` spawns `adbd` as `uid=0(root) context=u:r:su:s0` without modifying SELinux.
- **Runtime-only:** reverts to stock `rndis,mass_storage,bulk,acm` on power cycle; the only persistent artifact is the inert `/data/dji/boot-adb.sh`.
- **Disambiguation:** because the air unit shares `2ca3:0020` and `iSerial` `123456789ABCDEF` with G3, match by `iProduct` (`O4-*`) or USB bus/address when both are attached. Unlike N3, RNDIS is inert stock (no DHCP, no `192.168.60.x` listener).

### SELinux and kernel `selinux_state` (build `29696`)

**LIVE + STATIC** (build `29696`, 2026-12-08):

- **Enforcing posture:** `u:r:su:s0` is denied `/dev/bus/usb` (so `brload`/`fastboot` fail with `rc=1`; run them under `runcon u:r:dji_services:s0`), `/proc/*`, `dmesg`, `logcat`, and `/sys/fs/selinux/enforce` while enforcing.
- **`CONFIG_KALLSYMS_ALL=n`:** the rebuilt kernel symbol table contains 36,013 `T/t/W/A` text symbols only (no data symbols), with `relative_base = 0xffffffc010080000`, `_text` at phys `0x80000`, token table at `0xb78840`, and names at `0xb0e570..0xb78608`.
- **Locating `selinux_state` without data symbols (`STATIC`):** scanning `.text` for `adrp`/`add` pairs followed within four instructions by a `bl` into a `security_*` callee and ranking the materialised addresses yields `virt 0xffffffc0111c5998` → phys **`0x11c5998`** from 11 calling functions, ahead of `0xedc778` (×4) and `0xbac508` (×1). Every SELinux hook materialises it in `x0` before calling into the `security_*` dispatcher.
- **Shape verification (build `29696` only):** the object at `0x11c5998` reads as `0x01000100` (32-bit) and has layout `00 01 00 01 01 01 01 00` + 8 zero bytes + pointers at `+0x10`/`+0x18` into the kernel data pages; byte `+1` at `0x11c5999` is the enforcing flag.
- **Address conversion:** disassembly addresses are virtual; convert with `phys = virt − relative_base + load_phys` (here `virt − 0xffffffc010000000`), never by stripping the high bits by eye.
- **Patch (runtime-only, reverts on reboot):** `busybox devmem 0x11c5998 32` reads `0x01000100`; `busybox devmem 0x11c5999 8 0x00` clears enforcing. This address is valid only for build `29696`; G3 is `0x17b6648` and SDR 2 (`eagle4_dt501`) has no usable `/dev/mem` path.
- **Post-toggle behavior:** `getenforce` returns `Permissive`, `runcon u:r:dji_services:s0 id` succeeds, and `/proc/1/` is readable. `/sys/fs/selinux/enforce` remains `EACCES` for `su:s0` (cosmetic quirk vs G3).
- **`dji_sdrs_agent` ordering caveat (`LIVE`):** stopping `dji_sdrs_agent` *after* clearing `0x11c5999` causes the kernel to revert `0x11c5999` back to `0x01` within ~10 s (making `brload` fail with `runcon: Permission denied`). Stop `dji_sdrs_agent` **first**, then clear and re-verify `0x11c5999`.

---

## 3. Sparrow2 (`C5`) modem integration and firmware

### Hardware wiring and LK console

**LIVE** (from `dji.json` `sdrs_agent_service.configuration` and bring-up tests, 2026-12-08):

| Item | Value on O4 Air Unit (`ZA530_LITE`) |
|---|---|
| Power state on USB tether | **Powered down** (`wl_mgr` power off; rails read 0 and modem absent from internal xHCI bus until brought up) |
| Reset pin | **`gpio1`** (group 0 port 0 index 1, vs G3 `gpio0`) |
| Power pins | `sys_power_pin` = **`gpio89`**, `fem_power_pin` = **`gpio2`** (active high) |
| Console UART | **`/dev/ttyS5`** @ `921600` 8N1 (logged to `SDRUART-XXXX-01.log`) |
| Console RX | **UART-output-only** on `P4DKF_LOCAL`: prints full boot/fastboot log and `] ` prompt, ignores all UART RX input (`help`/`dw` unavailable) |
| BootROM / LK USB | `2ca3:0040` on bus 1 (`1-1`) / **`2ca3:d00d`** (`fastboot -B 1` remains interactive) |
| LK build | **`P4DKF_LOCAL`**, Apr 14 2026, target `SPARROW2_ZA530_TEST` |
| External FC link | SBUS / MSP DisplayPort OSD wired directly to **Sparrow2 UART1 & UART3** (`EXT_FC_MGR` runs on Sparrow2 AP) |
| WLM ↔ Sparrow2 | Sparrow2 UART4 (E3T exposes `ttyS0`/`ttyS5`/`ttyS7`) |
| Internal USB endpoints | Same 11-interface CherryUSB layout as G3 (`usb0bulk0..10`; video intf 3; `/bulk/s2` intf 4 `0x85/0x05`; `/bulk/s2_sdrdump` intf 6 `0x87`; `/bulk/s2_da` intf 7 `0x88`; `/bulk/s2_upgrade` intf 9 `0x8a/0x0a`) |

### Modem firmware containers (`/vendor/modem_firmware/sparrow2/`)

**LIVE + STATIC** (build `29696`): all 5 Sparrow2 `IM*H` v2 containers use product ID **`0xb10000`** (`f32=0x1000000`, vs G3 `0x810000`). AP-side `scp`/`tos`/`normal` containers use product ID **`0xb20000`** and are keyed separately from the modem's per-unit KEKs (no keys or key hashes published here).

| Image | Container (B) | Container SHA-256 | Plaintext (B) | Plaintext SHA-256 |
|---|---:|---|---:|---|
| `ap.img` | 352,992 | `b246685b663726ac33fba9a923c1643e1b72eb859aaa590fbfaf8892e5cca71c` | 352,384 | `bd357a65ceca0ce6a396ea4a1026114674fc01379f728440c89d4ca9925aa116` |
| `cp.img` | 509,280 | `c660a6e1d9eb9ed76ff7ae7b75b3298b85d63d239c2dc23a199dbe356f99afaf` | 508,640 | `da7c5bdb4572c2064f66591360421310e2aa8d1c23f7d87261f025c821d8454b` |
| `dsp.img` | 255,648 | `16942b0ff9c979c15157b42ec8cc2bf12ce70d7ea27949c606447b904486d565` | 255,040 | `cd901f94be3dd2507cbd55da973b9f0d295e3bc9449b12e3dc91081d4325f0a5` |
| `l1c.img` | 646,176 | `cccfb78fed7b20807f951ef0d3882217086b754cdc446dd341744e9ab2877264` | 645,536 | `f8a731dcc0aca38e66a9feb8093deffdaa35b5e0ea2212cdad89271ca6a7532f` |
| `scp.img` | 38,752 | `0a0175e94642ac622fe5663dc616d792e4d258cebabd899edc8da2e3c5a19211` | 38,144 | `05b28269bbe4f279be717c80fbac310db71e8b9c09fa206136d8c86825433e9a` |

- `bootarea.img` (131,072 B): carries its own `0x400`-byte `ImgRSAPublicKey96` (786/1,024 B differ from G3's) followed by `IM*H` `bootloader` (`BLLK` + `BLFA`, size `0x15340`). `ap.img`/`cp.img`/`dsp.img`/`l1c.img`/`scp.img` in `/vendor/modem_firmware/sparrow2/` all decrypt and pass `plain_cksum` with the unit's populated modem KEK table.
- **Plaintext `SDRH` blobs:** `cp_nvram.bin` (1,120 B), `rf_nvram.bin` (10,336 B), and `share_info.bin` (80 B) vendor defaults are **byte-for-byte identical to G3** (live unit-calibrated copies live in `cali:/sdr/nvram/`); `ipc.bin` (608 B vs 864 B on G3) defines 25 channels with **reversed TX/RX direction on channels 4–7** (UAV transmits video); `pwr.bin` is 123 KiB (15 segments) and `amt.bin` is 428 KiB.
- **LK relocation (`STATIC`):** `P4DKF_LOCAL` is the same source as G3's `P68JD_LOCAL` slightly relinked (early boot/OTP functions `+0x4`, `memcpy`/copy loop/`se_lcs_get` `−0x28`/`−0x2c`, `.rodata`/`.data` `−0x70`).

### Modem bring-up and LK console

**LIVE** (build `29696`, 2026-12-08):

- On USB tether the modem is powered down (`wl_mgr` power off; `sys_power_pin` gpio89 and `fem_power_pin` gpio2 read 0; modem absent from the internal xHCI bus until brought up).
- Bring-up verified: stop `dji_sdrs_agent` first, move SELinux permissive, rail-cycle the modem (reset `gpio1`, `gpio89`/`gpio2` high), capture `/dev/ttyS5` before the rail cycle, then `brload ... -B 1` under `runcon u:r:dji_services:s0`; fastboot `-B 1 getvar product` answers; `stage1 usb: 0040` → `brload rc=0` → `stage2 usb: d00d`, 788 B of LK log; restore puts enforcing back and restarts the agent (`running`).
- The LK console on `/dev/ttyS5` is **output-only** on `P4DKF_LOCAL`: it prints the full LK log and `] ` prompt but ignores `help`, `?` and all UART RX input; `dw`/`dh` are unavailable. Stock recovery is `start dji_sdrs_agent`, after which the agent parks the modem again on USB power.
- **HALT-safe flashing:** against a halted LK, `fastboot` blocks in an uninterruptible kernel wait and `timeout` cannot kill it; rail-cycling the modem completes the USB disconnect and releases fastboot (`rc=1`). Check the enforcing byte is `0x00` and stage 2 is `d00d` before every flash.

### Reading LK memory without console RX: keyless `IM*H` copy door

**LIVE + STATIC** (build `29696`, 2026-12-08/09):

- **Door:** the keyless image path (`verify secure image` → `Begin verify image:%s`) copies every chunk to `chunk.address` from `image_base + header_size + signature_size + chunk.offset` with no range check (`chunk.offset` is a `u32` and wraps; up to 32 chunks per image). With keyid bit 4 set (`0x214` has it), the destination is `chunk.address`. Pointing one-byte chunks at the LK console UART THR (`0x48020000`, port 0 of the LK UART table `{base 0x48020000, clk 0x3197500, reg_shift 2}`; port 1 `0x48021000`) with sources `target..target+N-1` emits the bytes on `ttyS5` between `Begin verify image:dsp` and `I:Verify success.` (one byte per chunk, 32 B per flash at 921600 8N1).
- **Self-test and fault oracle:** reading the image payload start returns `41 00×31` (the `'A'` marker plus alignment padding). An unmapped destination (`0x48041000`) makes the copy fault; the LK prints a register frame and halts (`HALT reason 9`), with `r11` = image base, `r7` = `chunk.address`, `r8` = `chunk.offset`. `0x73080000` is mapped and reads fine.
- **Batching:** the LK remains alive after a keyless read (`I:Verify success.`, USB stays `d00d`), so one LK session accepts any number of keyless flashes; batched reads were byte-identical to single-flash reads. The full `0x15430`-B LK image takes 170 batches (~1 h 45 min) and is resumable.
- **Address bias:** keyless copy-loop labels are dump file positions; `TRUE = label − 0x640`. The copy reads `requested − 0x640`; `0x640` equals header + RSA signature for a 32-chunk image, which is the inferred but unverified cause. Every op address is TRUE `+ 0x640`; a dump at file position `p` is TRUE `0x61100000 + p − 0x640`.
- **LK image:** same source as G3's LK, slightly relinked (TRUE addresses): vector table `0x61100000`; `FUN_6110018c` `0x61100190` (`+0x4`); `boot_verify_init` `0x61102954` (`+0x4`); OTP read `0x61102cee` (`+0x4`); OTP unlock `0x61102d54` (`+0x4`); eFuse root-key reader `0x61103734` (`+0x4`); flash handler `0x61103916` (`+0x4`); `memcpy` `0x6110877a` (`−0x2c`); `se_lcs_get` `0x6110accc` (`−0x28`); keyless copy loop `0x6110ad80` (`−0x28`); KEK slot table `0x611149a8` (`−0x70`); `.rodata` `0x61114038` (`−0x70`). The first `0x200` B at `0x61100000` are not a stable vector table (about 40 % of bytes differ between sessions); `.text` from `0x611007c8` on is static.

### KEK slot table and mode-2 copy door

**LIVE + STATIC** (build `29696`, 2026-12-08/09):

- **Layout:** `<16 B key><4 CC id><u32 name ptr>`, stride 24, three records followed by end word `3`. In keyless mode (keyid `0x214`) the records exist with the right 4CCs and name pointers but every key byte is `0x00` — the true no-slots state. Record 0 `TBIE` at `0x611149a8` (`IMAGE ENC KEY`), record 1 `TKIE` at `0x611149c0` (`IMAGE ENC KEY V2`), record 2 `FCIE` at `0x611149d8` (`IMAGE ENC KEY V2`); count word `1` at `0x611149a4`; end word `3` at `0x611149f0`.
- **Slot fill:** slots are filled from eFuse only by `boot_verify_init`, which the `flash modem-pub_key bootarea.img` action runs (`SE_PRODUCT_LCS` seen, then mode 2). After that an unpatched keyless probe fails with `failed to auth the image: dsp` / `Secure image verify failure`. A rail cycle zeroes the table again.
- **Mode-2 door-holder:** once slots are filled, the mode word at `0x61116280` is `2` and the flash handler pushes keyid `0x613` for a `hdr[0x26]==0` image, which the verifier rejects as plaintext. The door can be held open runtime-only in the same LK session **before** the pubkey flash with three RAM writes through the keyless copy loop (write order: pool → ldr → movw):
  - `0x611039fc`: `f2d91061` → `00801261` (pool word becomes `0x61128000`, the 2624-B probe download-buffer address)
  - `0x611039c0`: `4638` → `0e48` (`mov r0,r7` → `ldr r0,[pc,#56]`, loading that pool word)
  - `0x611039b4`: `40f21363` → `40f21463` (`movw r3,#0x613` → `#0x614`)
  Keyid `0x614` sets bits 9 and 10 (plaintext/ciphertext verification) plus bit 2 (word-sum check) and skips RSA. Rejected: keyid `0x214` in mode 2 (`can NOT support plaintext verification`) and NOPing the `cbnz r2` at `0x61103916` (usagefault).
- **Populated table verified:** in three independent LK sessions, the same three non-zero, pairwise-distinct 16-byte keys were read; TBIE differs from G3's. The keys are per-unit and derived from eFuse; no key bytes or key-table hashes are published here.
- **AP boot-chain containers:** `scp`/`tos`/`normal` (product ID `0xb20000`) carry the same key id `TBIE` but the modem's TBIE key fails their checksums; the modem KEK table and AP boot chain are keyed separately, and the AP-side KEKs remain unrecovered.
- **OTP/strap (`STATIC`):** the LK's OTP read path uses `[0x48043008]=i`, sets `[0x48043000] |= 4` (read-go), polls `[0x48043004] & 2`, reads `[0x48043018]`; ctrl bits are `0` write-go, `1` write-mode (burn, magic `0x5a5a5a5a`), `2` read-go, `3` enable; unlock polls `[0x4804002c] & 1`, clears `[0x48040020] & ~1`, sets `[0x48043000] |= 8`. `se_lcs_get` reads `[0x4804003c]` bits 16–18. Bit 25 of `0x4804003c` is a hardware status bit with no software writer in the image; the eFuse root-key read is gated on it, which closes the "force bit 25" branch. In keyless mode the OTP block `0x48043000` faults on load and the sysctrl window `0x48040018..0x48040058` reads zero.

### Structural comparison: O4 Air Unit (`za530`) vs Goggles 3 (`zv902`)

**STATIC** (from decrypted firmware binaries):

| Core | G3 (`zv902`) | O4 Air Unit (`za530`) |
|---|---|---|
| **AP** | 1,967 functions; DRD Host+Device (xHCI host, AOA, `f_bulk`/`usbd_acm`, GFSK `UART4`) | 2,125 functions; **pure USB Device** (no xHCI host, AOA, or GFSK `UART4`); adds `EXT_FC_MGR`, `CRASH_RECOVERY`, `ENH_PAIR`, `P2MP_V1`, `TOPO_MGR`, `RMC`/`RMC_AUTH`, `FWD`, `DEV_MID`/`DEV_PUSH`, `TEMPERATURE`, and structured `<SDRAP>[T=...]` logging (55 tags) |
| **CP** | 2,491 functions | **3,886 functions (+56%)**: 398.5 KiB `BLLK` + 50.1 KiB `CP2 @ 0x733ca000` (offloads `hlc_amt`, `hlc_lrrc`, `local_cmd`, `rrm`, `rrm_antenna_adjust`, `rrm_test_api`); adds 10 modules (`hlc_fsm`, `hlc_relay`, `rrm_band_capa`, `rrm_link_process`, `rrm_topo_adaptive`, `srrm_info`, `mac_cfg`, `mac_groupc`, `mac_route`, `time_sync`) |
| **L1C** | `BLLK` + `L1C2 @ 0x73018000` (2026) / `0x73190000` (2024) | `BLLK` (1,549 functions, 265,432 B) + `L1C2 @ 0x73018000` (1,583 functions, 298,056 B); byte-exact parity with 2024 G3 on core `RFIC_LPF_RC_CAL` (286 B), `TXDFE_PACK_144B` (1,676 B), `TXDFE_DOORBELL` (22 B), `RXDFE_INIT_RING` (346 B), and `RXDFE_CFG_DEFAULT` (494 B) |

### Related

- [SDR Transmission 2 (`DT501` RX) hardware](sdr2-dt501-hardware.md)
- [O4 TDD protocol, baseband tables and cross-device matrix](o4-tdd-and-baseband.md)
- [O4 air-unit attack plan](../root-and-security/o4-airunit-attack-plan.md)
- [Sparrow2 architecture](../sdr/sparrow2-architecture.md)
