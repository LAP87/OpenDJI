# OpenDJI Findings Index

Master index of verified research on **DJI Goggles N3 (`ZV300`)**, **DJI Goggles 3 (`ZV902`)** and **DJI Goggles 2 (`ZV900`)** — plus the **O4 air side** (`za530`/`za5305`) and the **SDR Transmission 2** (`DST-2501`) link in [`o4/`](o4/README.md), third-party **digital video** (HDZero, Artosyn ArtLynk, display paths) in [`digital-video/`](digital-video/README.md), and the **Sparrow2 CEVA-X DSP** ISA/tooling in [`dsp/`](dsp/README.md).
Status badges: ✅ live-verified on hardware · ⚠️ static RE / host-verified / partial · ❌ disproven (scoped by date & method).

- **Quick lookups:** [`LEXICON.md`](LEXICON.md) (addresses, registers, frames, paths) · [`FINDINGS_LOG.md`](FINDINGS_LOG.md) (chronological ledger) · [`reversing/README.md`](reversing/README.md) (function index across N3 and G3 builds)

---

## 1. Sparrow2 SDR & Analog Reception

| Document | Summary | Status |
|---|---|---|
| [`sdr/sparrow2-architecture.md`](sdr/sparrow2-architecture.md) | Internal `2ca3:1020` C5 die, `gpio0` → BootROM `2ca3:0040` → `usbfs` `brload` → LK `18d1:d00d` (`eagle-fpga`), `/dev/ttyS1` 20-cmd console, plaintext decryption of all 6 die images (`1.77 MB`) | ✅ |
| [`sdr/pigeon-zv900-architecture.md`](sdr/pigeon-zv900-architecture.md) | Goggles 2 (`ZV900`) **Pigeon** die: `2ca3:5002` USB map, `gpio0` → BootROM `2ca3:0040` → `brload` → LK `18d1:d00d`, `IM*H` PRAK/TBIE plaintext (`TZOS/KERN/LRFS/LDTB` + `RTOS/M0IM/X164/X450/X451`), Pigeon DTB/ICC map, `dji_hdvt_gnd` `SDR_AP_CMD_SDR_DEBUG_READ/WRITE`, ADB-off condition, offline reader `tools/pigeon/`; live LK bringup + `getvar` (`eagle-fpga`, `version:0.5`) and recovery | ✅ live + ✅ offline |
| [`sdr/pigeon-sdr-command-map.md`](sdr/pigeon-sdr-command-map.md) | Pigeon SDR command map: `0xFEEDFACE` hdvt AP→CP frame, all 27 `SDR_AP_CMD_*` set/id values (debug read 3/0x06, write 3/0x07), `hdvt_sdr_debug_read/write` payloads, DUSS route tables, `dji_amt` `popen(cmdstr)` at `vt_gnd/2`, shared status block, live LK path | ⚠️ static + ✅ LK live |
| [`sdr/rxdfe-and-iq-streaming.md`](sdr/rxdfe-and-iq-streaming.md) | Volatile AP hook (`0x00051000`, `usb0bulk10` `27.37 MB/s`), `RXDFE2/3` → `0x50020000` Ch1 DMA → `0x731d8000`, `15.36/30.72/61.44 MSPS` 2×2 MIMO I/Q, Band 4 expansion (`5470.5–5969.5 MHz`), L1C `bw_code` & `g_link_ctx`, zero-copy `CMD_IQ_STREAM_RAW` | ✅ / ⚠️ |
| [`sdr/dump-engine-cfg.md`](sdr/dump-engine-cfg.md) | What the dump engine cfg word actually selects: stock writes only `0x00103100` (post) and `0x00130001` (raw); no stride/divider/window register; sweep plan and recovery | ⚠️ static |
| [`sdr/field-aligned-capture.md`](sdr/field-aligned-capture.md) | Capture-then-slice V-sync alignment, why arm-after-detection cannot work (1 ms tick vs 15.36 MSPS), timing budget and correlation test | ⚠️ offline |
| [`sdr/analog-fm-cvbs-and-ui.md`](sdr/analog-fm-cvbs-and-ui.md) | `s2_sdr_daemon`, 47-ch scanner, `<100 ms` `DIGITAL ↔ ANALOG`, ODJI UI IPC bridge, freestanding NTSC/PAL FM-CVBS demodulator (noise-gated colour killer, capture-gap line placement, interlace relock, VBI blanking; 11-test host suite), linear-polarization note | ✅ / ⚠️ |
| [`sdr/analog-intake-chroma-snr.md`](sdr/analog-intake-chroma-snr.md) | Intake contract (`fm_cvbs_push_*`, gap semantics), real `est_snr_db`, published 30..0 dB degradation curve ([CSV](sdr/fm-cvbs-snr-sweep.csv)), progressive chroma (full/2-line/4-line/mono) | ✅ host |
| [`sdr/tinkerglass-iq-transport.md`](sdr/tinkerglass-iq-transport.md) | How the Tinkerglass analog mod moves I/Q: usbfs bulk, 128 URBs × 8/16/32 KiB, 1 B/sample phase (8 B/instant for 4 antennas), class pool widened 2→32 KiB gives `31 → 94 MB/s`; decomposition of our 25 MB/s wall into depth-1 host latency + per-transfer cost + ~110 MB/s copy | ⚠️ static (their tree) |
| [`sdr/urb-pool.md`](sdr/urb-pool.md) | Ordered depth-N host bulk-IN path (`sdr/usb_bulk.c`): K URBs of S bytes, sequence-ordered reassembly, refill-before-consume, sync fallback; host tests prove ordering/short/failed-URB/fallback; `bench-async` chunk × depth matrix and the 31/67/94 MB/s pool-dependent prediction | ⚠️ host-verified (no hardware yet) |
| [`sdr/m7-dcache.md`](sdr/m7-dcache.md) | Ring moved out of stock's `HARQRAM0` into the quiet 512 KiB at `0x73340000` (4 subframes = 4 ms at `bw=4` + 32 KiB frame buffer, default on, `-DODJI_RING_QUIET=0` reverts); clean-room M7 write-back D-cache window in MPU `R13` with overlap + core-wide interlocks, default off (`-DODJI_M7_DCACHE=1` + `a3` bit 25); `quiet_window_probe.py` bench step with a positive control; G3 refuses | ⚠️ offline (model + probe, no hardware) |
| [`sdr/usbdev-bulk-pool.md`](sdr/usbdev-bulk-pool.md) | **The device-side cap.** The stock `f_bulk` class moves one `0x800`-byte pool element per DMA (`usbd_bulk_init` 0xa458 stores `(0x800,5)` twice; `usbd_bulk_write` 0xab80 loops `min(cap, remaining)`), so 64 KiB is 32 submissions and the saturation is 62.8 µs/element = ~31 MB/s. `CMD_USB_POOL` (id 19) reports the five elements read-only and, in an `ODJI_USB_POOL_WIDEN=1` build, rewrites `buf`/`cap` to widen them | ⚠️ static + build; bench plan, no hardware run |
| [`firmware/analog-cpu-re.md`](firmware/analog-cpu-re.md) | Analog CPU RE: stock CPU pinning (`dji_glasses` CPU3, `dji_media_server` CPU1+2), `sys_perf_monitor`, event-driven EW/compositor, hardware DVR, `dji.media_server` stop, ACPU 1.2 GHz hint, M7 P1/P2/P4, c2d limits | ⚠️ static |
| [`sdr/analog-receive-cycle.md`](sdr/analog-receive-cycle.md) | `~507 ms` radio receive cycle (period reproduced on G3 fw `1400`: `511/519 ms`, all 4 chains in lockstep), `0x5002005c` DMA-pointer capture stall, gain table at `0x71216180`, dead-phase antenna behaviour | ✅ period / ⚠️ rest external |
| [`sdr/esp32-c5-test-vtx.md`](sdr/esp32-c5-test-vtx.md) | XIAO ESP32-C5 + `esp-sdr-zephyr` `rfprobe`: built/flashed the app image at `0x2000`, `probe tx paint` test image at `5865 MHz`, received on the G3 SDR at `-42 dBm`; host paint script in `tools/esp-c5-vtx/` | ✅ live |
| [`sdr/antenna-paths-and-combos.md`](sdr/antenna-paths-and-combos.md) | Complete antenna map: 4 single chains, all 6 two-chain pairs x MIMO/DIV/COMBINE, raw mask specs, route interaction, lane mapping, `ant-survey`, live N3 `30/30` + `23/23` and G3 `115/115` matrix cells | ✅ / ✅ |
| [`sdr/radio-control-and-telemetry.md`](sdr/radio-control-and-telemetry.md) | `dji_sdrs_agent` (`0x8e`), `hdvt_gnd` (`0x0e`), `set 0x09` gating (`09/0d`, `09/45`, `09/2c`, `09/55`), WLM (`0xee`), `/dev/ttyS1` telemetry, `S2Whole`, GFSK `1403` RE; Pigeon power-off decoded (`0x0049xx` = `dst_host`+`attrib`, `0x0904` = `vt_air:4`), relay path proven dead on stock | ✅ / ❌ |
| [`sdr/rejected-external-routes.md`](sdr/rejected-external-routes.md) | Evaluated external dongles/receivers (`kepyur`, RTL8812BU, OpenVRX, AVIN, paid plugin ecosystems) — historical record of routes researched early in the project | 📄 historical |
| [`sdr/sparrow2-firmware-map.md`](sdr/sparrow2-firmware-map.md) | Static census of all radio images: core set, memory map, per-core module inventory (AP/CP/L1C/L1C2/CP2/DSP/SCP), L1C band table, TXDFE register interface, `pwr.bin` decoding, IPC queues, cross-release identity | ⚠️ |
| [`sdr/tx-path.md`](sdr/tx-path.md) | TXDFE chain end to end (descriptor builder, TX DMA, power tables, FEM enables), the `ODJI_TX_ENABLE` build, and the links that remain unverified | ⚠️ static |
| [`sdr/sparrow2-maskrom-and-bootrom.md`](sdr/sparrow2-maskrom-and-bootrom.md) | Mask-ROM reachability on `zv902`/`zv300`: `keymgr_get_rom*` proven to be efuse/OTP (`0x48043004/08/18`) + hardware AES, `0x00200000`/`0x08000000` shown to be a bitmask-table artifact, BootROM `2ca3:0040` download-only, live hard-fault matrix, AP DRAM (`00000000-3b9fffff`, 954 MiB) readable via `/dev/mem` | ✅ static + live |
| [`sdr/sparrow2-g3-live-surface-scan.md`](sdr/sparrow2-g3-live-surface-scan.md) | Live census of a production G3: firmware rip vs offline corpus (byte-identical), on-unit `SDRH` blobs, host SoC and partition map, security posture, radio-die efuse window behaviour, LK console/fastboot surface | ✅ |
| [`sdr/sparrow2-g3-1600-variants-and-selinux.md`](sdr/sparrow2-g3-1600-variants-and-selinux.md) | G3 `01.00.16.00` (`38460`) `za530_pro`/`wm1695` MD5s, verified `wm1695` AP+L1C symbols & Band 4 live tests, stock `plat_sepolicy.cil`/`vendor_sepolicy.cil` path matrix (`su:s0` vs `adbd` vs `dji_services`) | ✅ |
| [`sdr/pigeon-x450-o4-phy.md`](sdr/pigeon-x450-o4-phy.md) | Pigeon X450/X451 = O4 ground-side PHY: offline decrypt + string/data-mine of `cp.img` from bench ZV900, `TBIE-2020-02` key via `tools/pigeon/pigeon_unpack.py`, `plain_cksum 0x8c8a192a` verified | ⚠️ offline static |
| [`sdr/sparrow2-container-encryption.md`](sdr/sparrow2-container-encryption.md) | Sparrow2 `IM*H` v2 container encryption (TBIE family): format and verification for `ap/cp/dsp/l1c/scp.img` + variants across G3/N3 generations; `payload_digest` is over ciphertext, `plain_cksum` over plaintext | ✅ verified offline |
| [`sdr/sparrow2-lk-security-crosscheck.md`](sdr/sparrow2-lk-security-crosscheck.md) | Cross-check 2026-12-24: o-gs PR #521 PRAK keys verify all local ZV902/ZV300 signatures; independent G3 1300 LK analysis confirms 8+8 key slots, eFuse/KDF path, `0x49318000` cipher block, digest semantics and antirollback stub — security regions byte-identical on N3 0900/1000 LK; N3 symbol-address limits listed | ⚠️ third-party + ✅ local re-check (G3 + N3) |
| [`sdr/sparrow2-scp-firmware.md`](sdr/sparrow2-scp-firmware.md) | Sparrow2 SCP firmware (`scp.img` / `BLM0`, 46,188 B): first plaintext analysis, checksum-invariant across G3/N3 generations | ⚠️ static |
| [`sdr/sdrs-agent-surface.md`](sdr/sdrs-agent-surface.md) | `dji_sdrs_agent` surface — boot control, relay, GPIO map & "Pigeon": static analysis of live G3 `fw 1400` binary (419,240 B, aarch64, stripped) + `/system/etc/dji.json` | ⚠️ static |
| [`sdr/m7-usb-throughput.md`](sdr/m7-usb-throughput.md) | M7 → USB throughput: why the Sparrow2 link stops at 25 MB/s, host-side model + prototype code, what to try next | ⚠️ static RE + host model |
| [`sdr/cpu-budget-and-fast-path.md`](sdr/cpu-budget-and-fast-path.md) | CPU budget and the analog fast path: where the 4× Cortex-A55 at 90–95% goes (~2.2 cores ours), what's been removed, what's left | ⚠️ host-measured + static |
| [`sdr/fast-gain-in-radio.md`](sdr/fast-gain-in-radio.md) | Fast gain: the radio chips' own gain registers — why DJI's table+hold approach costs 3 video lines (~200 µs) and trips L1 asserts after 256–1598 changes | ⚠️ static + stress-run |
| [`sdr/dump-engine-decimation.md`](sdr/dump-engine-decimation.md) | Sparse RX: sample timing, aligned snapshots and decimation — corrected TEST20, offline-reproducible | ⚠️ offline |
| [`sdr/rx-timing.md`](sdr/rx-timing.md) | Sparse RX timing: what survives USB — source inspection + synthetic host replay; current IQ replies don't establish elapsed sample positions | ⚠️ source + synthetic |
| [`sdr/rx-transients.md`](sdr/rx-transients.md) | Does sync survive a damaged picture? Offline PAL/NTSC transient experiment with `fm_cvbs_demod.c` host suite | ⚠️ offline |
| [`sdr/clip-diversity.md`](sdr/clip-diversity.md) | Clipping-aware antenna diversity: offline synthetic I/Q test of the real daemon selector code (`rx_diversity.c`) | ⚠️ offline |
| [`sdr/tinkerglass-4ant-20mhz.md`](sdr/tinkerglass-4ant-20mhz.md) | Tinkerglass analog: four antennas at 20 MHz — read-only analysis of `fork-MacieGx/feat/analog-20mhz-4ant` @ `e7a8eb09` (G3 fw `01.00.1600` only), what OpenDJI would need to change | ⚠️ static (their tree) |
| [`sdr/custom-sdr-firmware-options.md`](sdr/custom-sdr-firmware-options.md) | Custom SDR firmware on Sparrow2: what it would unlock, what it would not — analysis of gains vs reachability without custom firmware | ⚠️ analysis |
| [`sdr/third-party-sdr.md`](sdr/third-party-sdr.md) | Third-party SDR stacks: what is public, what is secondhand — Twotoz Raven (2026-12-13), kept separate from OpenDJI's own measurements | ⚠️ survey |
| [`sdr/poc-backlog.md`](sdr/poc-backlog.md) | POC Backlog — prioritized experiment list for Sparrow2 radio work; transmit experiments in scope (2026-12-10), bench safety rules | ⚠️ standing queue |

## 2. Root, SELinux, Recovery & Crypto

| Document | Summary | Status |
|---|---|---|
| [`root-and-security/n3-root-and-persistence.md`](root-and-security/n3-root-and-persistence.md) | N3 `fw 0900` `dji_blackbox` `19/31` RCE → `boot-adb.sh` (`u:r:su:s0`), `sys_perf` rotation behavior, host auto-root, `fw 1000` whitelist fix | ✅ |
| [`root-and-security/n3-permaroot-hunt.md`](root-and-security/n3-permaroot-hunt.md) | Perma-root sweep: `swarm_md_upgrade_task` (`dji_sys`, root, unzips+execs `/blackbox/system/md_upgrade.zip`), `agent_internal_script_upgrade` (`/data/upgrade/temp.zip`), hardcoded FTP creds, no init-service exec from writable paths | ⚠️ static |
| [`root-and-security/n3-upgrade-test-trigger.md`](root-and-security/n3-upgrade-test-trigger.md) | **Perma-root vector closed:** stock boot chain (`start_dji_system` → `product_config.sh:239` → `start_upgrade_test.sh -r` → `upgrade_test load_cmd`) executes `/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD` via `system()` as uid 0 at ~9 s uptime; three-file arming on `/cache`, sh-prefix trick, one-shot self-rearm; also a no-host rescue vector | ✅ chain live-evidenced + decomp-verified · ⚠️ arming pending |
| [`root-and-security/community-methods-comparison.md`](root-and-security/community-methods-comparison.md) | Community persistent-root/unbrick methods (OpenGoggles, OpenG3, GogglesRoot-OpenDJI) vs ours: method table, SELinux flips, `gps.default.so` carrier, `upgrade_test` trigger, anti-brick watchdog discipline, the OpenDJI API surface GogglesRoot depends on | ⚠️ source-read |
| [`root-and-security/fw1300-sweep.md`](root-and-security/fw1300-sweep.md) | N3 `01.00.1300` fetched + verified from the Assistant-2 cache (DDD 404s); UFIE-encrypted with unpublished key → no offline extraction; 0900↔1000 re-verification table (19/31 whitelist gate, 0x54/0x30 identical, upgrade_test bit-identical); 1300 root-surface survival plausible but unproven | ✅ fetch · ⚠️ sweep UFIE-blocked |
| [`root-and-security/o4-airunit-attack-plan.md`](root-and-security/o4-airunit-attack-plan.md) | Air-side plan for O4 Air Unit / Pro (`za530`/`za5305`): same `dji_blackbox` `19/31` RCE at dst `0x1D`, identical USB DUML pipe (`2ca3:0020` MI4 `0x04/0x85`), goggles-route fallback (`ve_air 0x82/0x86`, `s_to_p_air 0xf2`), `UFIE`/PRAK limits, first-session steps and payload list | ⚠️ plan |
| [`root-and-security/rescue-matrix.md`](root-and-security/rescue-matrix.md) | Failure-mode → recovery matrix (13 modes; 13 = post-SDR parked state, live-verified), entry-surface table, standing pre-flight procedure; hidepid/SELinux ps-blindness iron rule; tools: `tools/rescue/n3_rescue.py`, `tools/safe-restore/safe_restore.py` (full 26-target kit + live write-path `rehearse`) | ✅ live (N3 `fw 0900`, 2026-12-12/16) |
| [`root-and-security/n3-next-rw-goals.md`](root-and-security/n3-next-rw-goals.md) | Next RW goals (plan): OTA survival (`sys_perf` byte-identical 0900/1000, `/data`+`/blackbox` survive, `19/31` closes) and `/vendor`/UI mods (no N3 vendor persistence; `mod_sounds` first test, `display-hook` hazard) | ⚠️ plan |
| [`root-and-security/n3-duss-event-self-helper.md`](root-and-security/n3-duss-event-self-helper.md) | In-process `duss_event_send_self` helper for the self-host `0x54/0x30` event: 4-byte `bl` patch at `libduml_frwk.so` `0x1a850c` (`0x97ffaf75` → `0x97ffb769`), Android/NDK `odji_patch_bl`; live attempt finds the site but `PTRACE_ATTACH` from `dji_services` is SELinux-denied (Yama absent) | ⚠️ scoped negative (live) |
| [`root-and-security/lk-boot-and-slot-fallback.md`](root-and-security/lk-boot-and-slot-fallback.md) | AP LK A/B (boot0=fw1000/boot1=fw0900 LK, doubly encrypted), UNR0 env key census (30 keys live), `crash_counter` fallback machinery, EXT_CSD[179] mapping, `unrd`/`mmc_utils bootarea` repair, 4 rescue procedures | ⚠️ static |
| [`root-and-security/ap-entry-surfaces.md`](root-and-security/ap-entry-surfaces.md) | 30+ host-reachable surfaces (adbd dual-dead on stock N3, TCP 5555 whenever adbd runs, `wifi_factory` branch dead code, mass-storage LUN = raw userdata RW, wms factory event `setenforce 0` trap), failure-class playbook | ⚠️ static |
| [`root-and-security/update-engine-repair.md`](root-and-security/update-engine-repair.md) | `dji_update_engine` = AOSP recovery (CLI + `/cache/recovery/command`, no DUML), 2-layer verify (TEE fw_verify skipped for unsigned; RPMB anti-rollback never), interrupted-OTA power-cut matrix, `boot_control -m/-c/-e`, safe rewrite procedures | ⚠️ static |
| [`root-and-security/g3-root-and-comparison.md`](root-and-security/g3-root-and-comparison.md) | G3 (`ZV902`, `fw 1400`) session ADB root (`07/60..65`), USB composition switch, shared C5 die, G3-only Iris6/CPLD/input hardware | ✅ |
| [`root-and-security/selinux-and-injection.md`](root-and-security/selinux-and-injection.md) | `su:s0` vs `dji_services` vs `init` boundaries, two-domain `/vendor` push, `unrd_flush` / `allowx` gating, `dcs_server` live behavior, reflective ELF64 loader | ✅ / ⚠️ |
| [`root-and-security/bootchain-ab-and-recovery.md`](root-and-security/bootchain-ab-and-recovery.md) | GPT & `mmcblk0boot0/1`, `UNR0` dual-copy KV spec, `dji_update_engine` `unrd` + `MMC_IOC_CMD` slot flip, 9-gate `safe_restore` & BootROM rescue | ✅ / ⚠️ |
| [`root-and-security/crypto-and-containers.md`](root-and-security/crypto-and-containers.md) | `IM*H` v2, `UFIE` encryption in `1100+`, `TBIE/TKIE` Sparrow2 containers, `flight_record` v14 XOR decode, `dji_ftpd` & keychain | ⚠️ |
| [`root-and-security/zv900-goggles2-recon.md`](root-and-security/zv900-goggles2-recon.md) | ZV900 (Goggles 2) recon — public root vector: ✅ ROOTED on bench ZV900 (2026-12-16), device identified, vector executed (marker + reboot over DUML), ADB uid=0, mapped from public `Twotoz/GxVRX` source | ✅ live (bench) |

## 3. Mods, Display & Ecosystem

| Document | Summary | Status |
|---|---|---|
| [`mods-and-ui/mod-framework-and-bionic.md`](mods-and-ui/mod-framework-and-bionic.md) | `odji-mods` loader (`flock` crash guard, `0.02` load delta), bionic API 28 `LD_PRELOAD` deadlock rule, render health signal, `aw99703-bl` powersave | ✅ |
| [`mods-and-ui/display-compositor-and-ui.md`](mods-and-ui/display-compositor-and-ui.md) | `libew_gls.so`, `dji_display` (51 `'D'` ioctls), `CompositorPriv`, `analog-menu` v0.3.0 + `sdr-view` + `input-guard`, `buzzer-mute`, 1080p60 OMX PC tunnel | ✅ / ⚠️ |
| [`mods-and-ui/g2-display-and-liveview.md`](mods-and-ui/g2-display-and-liveview.md) | Goggles 2 (`ZV900`) OLED render path: display HAL, EW addon, `libOmxMdcSenderSink` liveview, guarded read-only puller `tools/g2/pull_display.sh` | ⚠️ static |
| [`mods-and-ui/app-liveview-and-analog.md`](mods-and-ui/app-liveview-and-analog.md) | N3/G3 DJI Fly app-liveview & G3 Wi-Fi share: LCDC writeback `zv900_liveview_lcdc_chn` carries GRAP0 analog overlay; `dji_sys` SDR-state/Fly-online gate vs test-mode; N3 TCP tap and G3 Wi-Fi routes | ⚠️ static + reference-live |
| [`mods-and-ui/n3-wifi-feasibility.md`](mods-and-ui/n3-wifi-feasibility.md) | N3 Wi-Fi: `HasWIFI=0`, no UWE5622/Marlin3 kernel modules (`sprdwl_ng`/`uwe5622_bsp_sdio`/`sprdbt_tty`) in any N3 build, network service off, no FCC 802.11 cert; vendor firmware hints vs likely absent chip; RNDIS/USB relay alternatives | ⚠️ static + FCC/manual |
| [`mods-and-ui/ecosystem-comparison.md`](mods-and-ui/ecosystem-comparison.md) | Open tools (E420Z, toolya, natartos, tinkerglass, OpenDJI) compared by target, license and capability | ✅ |
| [`mods-and-ui/analog-ecosystem-and-borrowables.md`](mods-and-ui/analog-ecosystem-and-borrowables.md) | Survey of tinkerglass PR #84, `tinkerglass-upstream` and AnalG3N: architecture, licence boundary, and a ranked list of documentation/features to re-implement clean-room | ⚠️ survey |

## 4. Protocol & Firmware

| Document | Summary | Status |
|---|---|---|
| [`protocol/duml-and-duss.md`](protocol/duml-and-duss.md) | DUML v1 + iAP2/CAN demux, DUSS `logiid2packid`, service & `mb_route_table` map, `duss_event_shell` (`00/89`→`00/8a`), `setup_usb.sh`, AOA `0x53` | ✅ |
| [`protocol/duml-commands-reference.md`](protocol/duml-commands-reference.md) | 404 DUML commands extracted from DJI Fly 1.21.8 | ✅ |
| [`protocol/otg-host-and-field-control.md`](protocol/otg-host-and-field-control.md) | USB-C dual-role hosting (debugfs `mode`, Type-C/TCPM, VBUS regulator), stock `2ca3:0020` composition (RNDIS + mass storage + DUML), rooted `acm,adb`, radio die `2ca3:1020`, and the `tools/field` controller | ⚠️ host-side |
| [`firmware/zv900-firmware-matrix.md`](firmware/zv900-firmware-matrix.md) | ZV900 (Goggles 2) public firmware catalog: `01.01.0000`–`01.13.0000`, sizes/SHA-256, 01.05 root target, 01.13 module, bench build `10.00.81.84` gap; packages kept off-repo | ✅ downloaded/verified |
| [`firmware/zv900-ghidra-pass.md`](firmware/zv900-ghidra-pass.md) | Full offline Ghidra 12.2 pass over ZV900: 9 host ELFs + 132 Pigeon rootfs ELFs + 6 ARM raw images (147 programs, 139,550 functions), key SDR/DUSS/AMT/boot functions, raw load addresses; DSP `X164/X450/X451` unsupported | ✅ offline |
| [`firmware/zv300-firmware-matrix.md`](firmware/zv300-firmware-matrix.md) | ZV300 `0112`–`1300` SHA-256 catalog (`antirollback=0`), 12-dimension security audit (`otacerts` testkey, `/xbin/su`), `0900→1000` diff, downgrade routes | ✅ |
| [`firmware/liveview-buffer-size.md`](firmware/liveview-buffer-size.md) | Liveview MDC `mdc_channel_attr_t.buffer_size` across N3 `0112`–`1300` and G3/G2: N3 AVC liveview sender `zv900_app_liveview_chn` = 456; YUV `liveview_clean` = 816, DCAM = 856; binary/JSON SHA-256 and G3 816-log explanation | ⚠️ static all N3 + logged 0900; no N3 receiver live |
| [`firmware/decompilation-map.md`](firmware/decompilation-map.md) | ZV300 `0900` 601-ELF inventory (`335,189` functions), subsystem map, `wlm_cfg.json` & `disp_agent` glue | ✅ |
| [`firmware/o3-compat-on-goggles.md`](firmware/o3-compat-on-goggles.md) | Why G3 receives O3 and N3 does not: release dates, `UFIE` container delta, numeric `multi_type_compatibility` table, N3 read-only DUML probe, three-gate verdict, CRC correction | ⚠️ static + one probe |
| [`protocol/g3-usb-duml-and-duss-shell.md`](protocol/g3-usb-duml-and-duss-shell.md) | G3 first live pass (2026-12-11): USB composition, DUML-on-MI1, on-device DUSS tooling — stock composition over PC USB + rooted ADB shell, no write commands sent | ✅ live (read-only) |
| [`protocol/g3-mb-route-map.md`](protocol/g3-mb-route-map.md) | G3 MB route map from `/system/etc/dji.json` + `duss_shell` status: second live G3 pass (2026-12-11), found the host-id map that N3 lacked (every N3 address answered `status=255` on MI1) | ✅ live (read-only) |
| [`mobile-otg-aoa.md`](mobile-otg-aoa.md) | Mobile OTG — Orange Pi 5 (RK3588S, Armbian) as OpenDJI field host (2026-12-09): AOA is the wrong protocol (host=host), what a portable Linux box can do on the go | ⚠️ plan |

## 5. O4 Air Side

Third-party and static material for the air units and the SDR 2 link. Category index:
[`o4/README.md`](o4/README.md). Our own hardware plan stays in
[`root-and-security/o4-airunit-attack-plan.md`](root-and-security/o4-airunit-attack-plan.md).

| Document | Summary | Status |
|---|---|---|
| [`o4/o4-lite-root.md`](o4/o4-lite-root.md) | `za530` `dji_blackbox` `19/31` RCE at dst `0x1D`: payload, frame, reply codes, fw/root/ADB/anti-rollback matrix, ADB composition fix, `0x011c5998` SELinux byte, host tools | ⚠️ third-party live |
| [`o4/o4-link-phy.md`](o4/o4-link-phy.md) | O4/O4+ video-link PHY: 30 kHz/1024-FFT (Air 3S) vs 15 kHz/2048-FFT (Mini 5 Pro), ZC 601/1201, roots, CP, QPSK/64QAM, MAT dataset format | ⚠️ third-party |
| [`o4/o4-droneid.md`](o4/o4-droneid.md) | O4 DroneID `AA/CRYP` + `87/INFP`, SM2/AES-128-CTR model, packet and telemetry offsets, 8- vs 9-symbol PHY, 7-centre raster and 163.84 s supercycle, crypto status | ⚠️ mixed |
| [`o4/o4-gyro-telemetry.md`](o4/o4-gyro-telemetry.md) | "GyroGate": ICM-40609-D / I469D, `INTF_CONFIG1 0x4D`, bench and flight signature, `djmd` 1 kHz quaternion track, six repair tools and their limits | ⚠️ third-party |
| [`o4/sdr-transmission-2.md`](o4/sdr-transmission-2.md) | SDR Transmission 2 (`DST-2501`): AOA path, full DUML command table for gimbal/camera, stick encoding, UDP wrapper, observed limits, O4 overlap | ⚠️ third-party live |
| [`o4/ecosystem-and-sources.md`](o4/ecosystem-and-sources.md) | Repo map for all 24 reference trees: contribution, grade, licence, coverage, safe-to-reimplement list, gaps | ⚠️ survey |

## 6. Digital Video on the Goggles

Third-party digital systems and the display paths that carry them. Category index:
[`digital-video/README.md`](digital-video/README.md).

| Document | Summary | Status |
|---|---|---|
| [`digital-video/hdzero.md`](digital-video/hdzero.md) | HDZero on Goggles 3 via the onboard Sparrow2: OFDM (1024 FFT, CP 32, 889 carriers), narrowband 17 MS/s vs wideband 27 MS/s, data-link/OSD, DCT video, M7 3:2 hook, CPU budget, alpha limits | ⚠️ host-tested |
| [`digital-video/artosyn-artlynk.md`](digital-video/artosyn-artlynk.md) | Artosyn AR8030/AR9201/AR9311, products, open host stacks (`ar_libre`, `ar8030-transport`, `FreeArtLynk`, `kestrel-gnd`), qualified 20 MHz/MCS8 waveform, why no DJI port | ⚠️ third-party |
| [`digital-video/display-path.md`](digital-video/display-path.md) | No HDMI in: Virtual Flight (G2/Integra), PC Display (G3/tinkerglass), Wi-Fi, USB video out, HDMI-capture chain, latency, per-goggle support | ✅ / ⚠️ |

## 7. Sparrow2 CEVA-X DSP

The DSP in the S2 radio chip (`dsp`/`BLLK`): CEVA-X family VLIW core, version register
`0x4500131F`, scalar + two vector units, CPM DMA and GIC-400 interrupts. Category index:
[`dsp/README.md`](dsp/README.md). Reference tree: `E420Z/Dji-N3-ceva-x-dsp-sdk-asm-dsm`
(AGPL; facts extracted, no code copied).

| Document | Summary | Status |
|---|---|---|
| [`dsp/core.md`](dsp/core.md) | Program/data memories, program DMA (`0x08/0x0C/0x10`), data DMA (`0x1C/0x20/0x24`, 2.3/3.3 GB/s), core registers, power/IO traps, GIC-400 interrupts/vector table | ⚠️ device |
| [`dsp/isa.md`](dsp/isa.md) | Execution model (16-bit cells, line reversal/lmap, packets, units, registers), full instruction reference with encodings, system fixed encodings, unknown areas | ⚠️ device + encoding |
| [`dsp/pitfalls.md`](dsp/pitfalls.md) | Store saturation (`modg 0x1B`), hidden `SQ` predicates, no-interlock latency table, `SQ.bkrep` rules, packet/fetch-line traps, power/IO, speed | ⚠️ device |
| [`dsp/vector.md`](dsp/vector.md) | Two 64-byte vector units, setup prologue, loads/stores, vector ALU, `vmpy`/`vmpyxp` complex multiply, `vps0` shift table, vector latencies | ⚠️ device |
| [`dsp/tooling.md`](dsp/tooling.md) | Assembler syntax, line/pack layouts, CLI, encoder coverage, Python API, simulator semantics/limits | ⚠️ third-party |
| [`dsp/examples.md`](dsp/examples.md) | All 35 device-verified example programs and their headline results | ⚠️ device |
| [`dsp/n3-live-verification.md`](dsp/n3-live-verification.md) | Our live N3 `0900` `dsp.img` pull (SHA-256, container, plaintext `plain_cksum`), N3↔G3 first `0x300` bytes identical, disassembly coverage, what was not executed | ✅ live read-only |
| [`dsp/n3-ceva-analog-offload.md`](dsp/n3-ceva-analog-offload.md) | Tinkerglass PR #64 (closed 2026-12-27, branch kept): first third-party live custom code on N3 `0900` CEVA-X DSP — L1C2 reset trampoline, MRS1 4-antenna MRC worker at 10/20 MHz with CPU fallback; measured −49/−45 µs radio→USB, 97.2/95.6 % DSP pieces, no camera-to-eye/quality gain; STOP/recovery contract, power-cycle block and assessment | ⚠️ third-party live bench (PR closed) |

## 8. Controllers, RC-N3 & Neo 2 RC spoof

RC-N3 / `rc151` USB states, DUML surface, write-risk assessment, buzzer/inactivity findings, and
the live Bumblebee HID + Motion 3 / Neo 2 goggles baseline. Work plan:
[`docs/neo2-rc-spoof-workplan.md`](../docs/neo2-rc-spoof-workplan.md); mod scaffold:
[`mods/mods/neo2-rc-spoof/`](../mods/mods/neo2-rc-spoof/README.md).

| Document | Summary | Status |
|---|---|---|
| [`controllers/rc-n3-and-rc151.md`](controllers/rc-n3-and-rc151.md) | RC-N3 (`OPR186`, `2ca3:1020` C5, `rc151b`/`rc151`, `Sparrow`): three USB states (off=none; lower=6-IF CDC raw DUML on `ttyACM0`; upper=2-IF iAP + LogicLink-wrapped DUML), verified safe read queries, write-risk/volatility classification (no DUML write sent; only USB alt-setting verified volatile; avoid list incl. MMIO/TXDFE), beep/inactivity deep dive (no Fly setting or RC beep DUML; manual facts; hardware mod only; no local rc151 firmware) | ✅ live read-only + ⚠️ static/manual/SDK |
| [`controllers/neo2-rc-spoof-live.md`](controllers/neo2-rc-spoof-live.md) | Jumper Bumblebee USB HID live mapping (VID/PID `1209:4f54`, 24 buttons, 8 axes 0..2048; CH1–4 sticks; CH5 SF ARM; CH6 SB 3-way N/S/M; buttons CH9–32), Gate 0 parser/mod scaffold, live N3 `1300` Motion 3 peer (`rc221`/stick mode 6) + Neo 2 link baseline (`WA020`, product type 140, RCSignalPercent 90), B1 live test on N3 (RC171 identity + Bumblebee event4 + throttle injected into `SpecialManager channel_2`; C1 Double setting missing; roll/pitch/yaw/SB/SF and air-relay unverified) | ✅ live goggle-side + ⚠️ static RE; air relay open |
