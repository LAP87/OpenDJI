# sdr/ — Internal 5.8 GHz SDR Stack (N3 / G3 Sparrow2 & G2 Pigeon)

[Receiver research](../findings/sdr/README.md) · [Offline IQ captures](../captures/README.md) · [M7 USB prototype](m7usb/README.md)

For **Goggles 2 (`ZV900` / Pigeon `2ca3:5002`)**, see [`../docs/guides/g2-analog.md`](../docs/guides/g2-analog.md), [`../findings/sdr/pigeon-zv900-architecture.md`](../findings/sdr/pigeon-zv900-architecture.md), and the G2 pipeline (`pigeon_rta7_hook.c`, `pigeon_iq_tx.c`, `pigeon_sdr_daemon.c`, `pigeon_bringup.py`, `pigeon_adb.c`, `g2_analog_start.sh`, plus `mods/mods/g2-video0/`).

100% internal, **TX/RX** software-defined radio stack running directly on the DJI Goggles N3 (`e3t_zv300`, fw `01.00.0900` / `01.00.1000`) and Goggles 3 (`e3t_zv902`, fw `01.00.1400` / `01.00.1600`) Sparrow2 radio die (`2ca3:1020`, Cortex-M7 AP + L1C + `RXDFE`) and Goggles 2 (`e3t_zv900`, fw `10.00.81.84`) Pigeon radio die (`2ca3:5002`, Cortex-A7 Linux + RTA7 + CEVA DSPs), plus E3T Linux ARM64 host CPU. Zero external RF hardware required. Supports Linux and Windows (`libusb-win32` + WSL2) hosts.

See [`../findings/sdr/sparrow2-architecture.md`](../findings/sdr/sparrow2-architecture.md), [`../findings/sdr/rxdfe-and-iq-streaming.md`](../findings/sdr/rxdfe-and-iq-streaming.md), and [`../findings/sdr/analog-fm-cvbs-and-ui.md`](../findings/sdr/analog-fm-cvbs-and-ui.md) for the underlying reverse-engineering details.

---

## Components

| File | Target | Role |
|---|---|---|
| `s2_ap_hook.c` / `s2_ap_hook.ld` | Sparrow2 AP (Cortex-M7) | Volatile ITCM hook (`0x00051000`): builds the historical default `s2_ap_hook.bin` for N3 `0900`, and the explicit `s2_ap_hook_n3_0900.bin` via `-DTARGET_N3_0900` with the statically derived dual-word hold/clamp and guarded gain/DC layout from [`findings/sdr/n3-0900-static.md`](../findings/sdr/n3-0900-static.md) (live `0900` validation pending; default binary unchanged); `s2_ap_hook_n3_1000.bin` via `-DTARGET_N3_1000` for N3 fw `01.00.1000`/`1300` (true `omc_init` row `0x89c/0x8a0 = 0x00022d91`; G3 1400-style packed L1C scan record `0x712863a0..b8`; Band-4 check `0x71047430`; quiet ring confirmed 2026-12-23/25; hold/gain/DC layout live-validated; bring-up, scan/tune/bw/restore, host16 sync/async A/B and forced stall follow-up live on 1000 and 1300) and `s2_ap_hook_n3_1000_pool.bin` with `ODJI_USB_POOL_WIDEN=1`; `s2_ap_hook_g3.bin` via `-DTARGET_G3_1400` for G3 `1400` and `1600 za530_pro` (identical plaintexts); `s2_ap_hook_g3_wm1695.bin` via `-DTARGET_G3_WM1695` (live scan/NF/tune/bw/restore and, since 2026-12-23, live-validated hold/clamp + gain/DC using the layout derived from the wm1695 L1C2 plaintext); and live-validated `s2_ap_hook_g3_{universal,wa030,wa530}.bin` via `-DTARGET_G3_1600_{UNIVERSAL,WA030,WA530}` (AP symbols/Band-4/dump map + packed L1C scan record, hold/clamp and gain/DC layouts verified live including fixed D-cache hooks on 2026-12-23; tune/scan/bw/hold/gain/restore work, `ODJI_ERR_UNSUPPORTED_LAYOUT=0xe0000005` still guards mismatched layouts such as N3 `0900`/`1000` and cross-variant stock words). Opens `usb0bulk10` (`iface 10`), maps SHARERAM RW (`R12`), exposes `TXDFE` and RX paths (CP/TX core release registers guarded), enforces `bw` in `{4, 5}` with a 35 ms post-lock RFIC settle delay, provides `CMD_TUNE_5G`, `CMD_SCAN_CH`, `CMD_IQ_CAPTURE`, `CMD_IQ_STREAM_I8`, `CMD_IQ_STREAM_RAW` (`25.52 MB/s` live on G3), `CMD_IQ_DEMOD_S8` (on-AP FM-S8), and `CMD_RESTORE_DIGITAL` (`cmd=14`). The 8 KiB new 1600 variant hooks share the outlined RXDFE arm/stop helpers and omit the bench-only `CMD_IQ_CAPTURE_ALIGN` command (`ODJI_TARGET_G3_1600_NEW`); all other targets keep it. Streaming commands write the quiet ring at `0x73340000` (4 × 122,880 B subframes; `-DODJI_RING_QUIET=0` restores the old `0x731d8000`), while the one-shot `CMD_IQ_CAPTURE` snapshot stays at `0x731d8000` for its 16 ms window. D-cache/ring policy: N3 `0900` and N3 `1000`/`1300` use the quiet ring by default (`ODJI_RING_QUIET=1`; N3 1000/1300 quiet-window probes CONFIRMED 2026-12-23/25); all G3 `1600` targets (`wm1695`, `universal`, `wa030`, `wa530`) keep the quiet ring only with `-DODJI_M7_DCACHE=1` and then target `M7C_TARGET_G3_1600`; G3 `1400` forces the old ring and refuses the D-cache window (`M7C_TARGET_G3_1400`); N3 `1000`/`1300` keep the quiet ring and, with `-DODJI_M7_DCACHE=1`, map to the dedicated `M7C_TARGET_N3_1000_1300` (static AP MPU audit: 12-entry table at VA `0x37570` byte-identical to N3 `0900`, all non-cacheable, R13 free; N3 `1300` live 16-region preflight/quiet probe/A-B passed 2026-12-25, N3 `1000` pending; default `ODJI_M7_DCACHE=0` unchanged). `-DODJI_M7_DCACHE=1` is off by default and additionally lets `CMD_IQ_DEMOD_S8` a3 bit 25 run the packer through a write-back D-cache window in MPU `R13`; see [`findings/sdr/m7-dcache.md`](../findings/sdr/m7-dcache.md), `m7_cache.h`, `n3_ap_mpu_audit.py`, and `quiet_window_probe.py` (live quiet-window probes cover N3 `1000`/`1300` and G3 `1600` `wm1695` and `universal`/`wa030`/`wa530`; fixed G3 1600 D-cache hooks live-validated 2026-12-23, N3 1300 live-validated 2026-12-25, N3 1000 static target/host model only). |
| `s2_sdr_agent.c` / `s2_sdr.ld` | Sparrow2 AP (bare-metal) | Standalone LK-chainable probe agent for raw register & `RXDFE` inspection. |
| `s2_sdr_daemon.c` | E3T Linux (ARM64) | Freestanding `-nostdlib` daemon (links `fm_cvbs_demod.c` + `analog_routes.c` + `rx_diversity.c` + `usb_bulk.c` + `usb_async.c`): drives `usb0bulk10`, runs the selected `host16`/`host8`/`ap8`/`raw` route and `auto`/`ant2`/`ant3`/`rx0`/`rx1`/`mimo`/`div` antenna mode, renders live decoded NTSC/PAL video into `sdr-canvas.bin` when H-sync locks (or FFT/waterfall/Raceband fallback), runs the 47/67-ch scanner, handles `<100 ms` `DIGITAL ↔ ANALOG` switches, bridges IPC with `analog-menu` & `sdr-view`, and samples the receive cycle on demand (`gate-scan`) with a DMA-pointer stall watchdog (`stall`/`dma_ptr` in `analog.status`, `stall.flag` on an unrecovered stall). Opt-in `--usb-async` (default off) uses the depth-N URB pipeline for large bulk-IN payloads; see [N3 SDR baseline](../findings/sdr/n3-sdr-baseline.md#7-daemon-depth-n-async-opt-in-host-verified). |
| `fm_cvbs_demod.c` / `.h`, `test_fm_cvbs.c` | E3T Linux / Host | Freestanding NTSC/PAL FM-CVBS demodulator + synthetic 5.8 GHz FPV VTX host test suite (live-verified on real `5805 MHz` NTSC VTX); also hosts the `host8` int8 and `ap8` phase front-ends. NTSC and PAL chroma (PAL swinging burst), capture-gap staging (`fm_cvbs_reset_line()`) and gap-tolerant row carry (`fm_cvbs_set_gap()` / `fm_cvbs_gap()`, §17.1 of the intake findings), short-dropout repair and VBI blanking. Host suite: 16 tests. `ODJI_DUMP_CVBS` / `ODJI_DUMP_IQ16` write the NTSC composite / FM I/Q for an external TX; `ODJI_DUMP_PAL_CVBS` / `ODJI_DUMP_PAL_IQ16` write the same for the PAL 625i/50 test image. `ODJI_SWEEP_CSV=<path>` runs a 30..0 dB NTSC sweep and writes luma-PSNR / chroma-MAE / colour-lock / chroma-gain / `est_snr_db` per point. |
| `fm_s8_ap.h` / `tools/gen_atan_lut.py` | Sparrow2 AP / Host | Clean-room fixed-point FM-S8 discriminator: 256-entry `atan` LUT, `127` codes ≈ π rad; generated table, host accuracy/antisymmetry test. The table is `__attribute__((weak))` so the hook's `--gc-sections` link keeps one copy (needed for the new-variant 8 KiB hook budget). |
| `analog_routes.c` / `.h`, `test_analog_routes.c` | E3T Linux / Host | Antenna/route mapping for **all 23 modes** (AUTO, 4 singles, 6 pairs x MIMO/DIV/COMBINE; raw `0xNN`/`div:0xNN` specs), N3/G3 chain scan and pair tables, per-frame diversity selector, sign-aligned combiner, shared pair statistics. |
| `rx_diversity.c` / `.h`, `test_rx_diversity.c` | E3T Linux / Host / M7 | Clipping-aware two-lane selection: per-block rail detector, lane vote with hysteresis, silent/both-clipped fallbacks. Integer-only, freestanding and libgcc-free; `set-diversity 1` wires it into the `host16`/`host16raw` MIMO/DIV path. Host suite covers clean input, one/both clipped lanes, a silent lane, threshold edges, hysteresis, odd block counts and phase continuity. |
| `analog_offline.c` | Host PC | Offline decoder for `host16`/`host8`/`ap8` captures → PPM (companion to the RAW route and `s2_usb3_ctl`). |
| `analog_matrix.sh` | Host PC | Live route × antenna matrix runner: writes `analog.cmd`, reads `analog.status`, and emits a CSV for N3/G3. |
| `analog_ctl.sh` | Host PC | One-line toggle helper: `route`, `antenna`, `scan`, `mode`, `status`, `matrix`. |
| `s2_usb3_ctl.c` | E3T Linux (ARM64) | Static `usbfs` CLI (`ping`, `tune`, `bw`, `scan`, `iq <outfile> [len] [cfg] [ant] [sfc]`, `stream`, `streamraw`, `demods8`, `ant`, `antsurvey`, `hold`, `swap`, `restore`, `bench`, `bench-async`, `r32`, `w32`, `w32batch` for up to 64 `(addr,val)` pairs via `CMD_W32_BATCH`). |
| `usb_bulk.c` / `.h`, `test_usb_bulk.c` | E3T Linux / Host | Ordered depth-N bulk-IN pipeline: K URBs of S bytes, sequence-numbered reassembly, refill-before-consume, short-URB top-up, failed-URB stop, synchronous fallback. 98 host checks; `bench-async` sweep in [`findings/sdr/urb-pool.md`](../findings/sdr/urb-pool.md). |
| `usb_async.c` / `.h`, `test_usb_async.c` | E3T Linux / Host | Opt-in daemon adapter for `usb_bulk` over usbfs (`0x8b`): submit/reap-Ndelay/cancel, idle timeout, exact-payload sink, stats; if cancellation cannot reap every URB the static pool is poisoned and daemon `bulk_xfer()` rejects sync bulk I/O on that fd until close + `usb_async_reset()`. Host fake-ioctl suite covers out-of-order/short/fallback/failure/timeout/poison+reset/max depth+chunk and config parsing. Default daemon remains synchronous. |
| `s2_ap_bringup.py` | Host PC | Auto-detects N3 (`e3t_zv300`) vs G3 (`e3t_zv902`), selects the N3 `1000` or `1300` profile by verified radio image md5 (`ap.img=317344 B`, `l1c.img=647072 B`; N3 1300 shares the N3 1000 plaintext/hook) or N3 `0900`/G3 `--variant` profiles (`za530_pro`, `wm1695`, `universal`, `wa030`, `wa530`; other 1600 vendor variants fail closed), boots Sparrow2 to LK, patches Band 4 (`5470.5–5969.5 MHz`), injects the matching hook binary, and restarts `dji.sdrs_agent_service`. Default stage dir is `/data/local/tmp` (explicit `--stage-dir`/`ODJI_STAGE_DIR` wins). |
| `sparrow2_lk_dump.py` | Host PC | Cross-platform helper library + plaintext RAM dumper for Sparrow2 LK (`] `) UART console + fastboot (`e3t_zv300` & `e3t_zv902`). |
| `pwr_tables.py` | Host PC | Offline `pwr.bin` SDRH parser/validator (15 selectable 8192-byte blocks, `-100` sentinel), variant diff, byte-compatible container writer, `CMD_W32_BATCH` re-point planner and selftest; never touches a device. See [`findings/sdr/pwr-tables.md`](../findings/sdr/pwr-tables.md). |
| `odji_analog_start.sh` | Host PC | One-command bringup, deployment (default `/data/local/odji` on G3 `1600`/enforcing, `/data/local/tmp/odji` on N3), daemon launch, `--status`, and `--stop` stock restore. Exports `ODJI_STATE_DIR=$ODJI_DIR` and `ODJI_MODS_DIR=$ODJI_DIR/mods` in the UI launch command so mods/loader use the same state dir; deploys `mod_resource_redirect.so` and includes it in the UI `LD_PRELOAD`; `--serial <serial>` selects an explicit adb device (`ADB="adb -s <serial>"`). |
| `iq_inspect.py` | Host PC | Offline spectrum / DC / PSD analyzer for captured `RXDFE` binary I/Q dumps. |
| `codec_abi.h`, `codec_ioctl_logger.c`, `test_codec_abi.c` | Host PC / N3 arm64 | Byte-exact N3 `0900`/`1300` `/dev/codec-h264e`, `/dev/codec-cdma` (`0x80086301..0x80086313`) and legacy ION ioctl ABI plus host `_Static_assert` test; `LD_PRELOAD` `ioctl` logger snapshots pre/post args and ION GET_PA inner data to `ODJI_IOCTL_LOG` (default `/tmp/odji_ioctl.log`). Host tests and NDK r27c arm64 compile pass; live PAL/NTSC `e3t_h264_testenc` logger bench completed on stock N3 `1300` (`su` + `/data/local/odji/codec`; `/tmp` tmpfs blocked under Enforcing) ([analog DVR](../findings/sdr/analog-dvr-design.md#live-codec-logger-active-bench-2026-12-25-n3-1300-stock-enforcing)). |
| `die-usb/` | E3T Linux (ARM64) | Freestanding `usbfs`-only BootROM (`2ca3:0040`) & LK (`18d1:d00d`) loader (`die_probe.c`) — no `libusb` required. |

---

## Analog routes & antenna toggles

See the [N3 field cadence and antenna bench](../findings/sdr/n3-bench.md) for offline replay, the experimental progressive AP8 reader and IQ8×4 layout checks.

Every live path is selectable at runtime. The same choices are exposed by the
daemon CLI, `analog.cmd`, `analog.status`, the analog-menu rows, and the
launcher environment.

| Toggle | Values | Effect |
|---|---|---|
| `--route` / `set-route` | `host16`, `host16raw`, `host8`, `ap8`, `raw` | where the FM discriminator runs |
| `--std` / `set-standard` | `auto`, `ntsc`, `pal` (`0`/`1`/`2`) | force the video standard instead of auto-detecting it; `auto` resumes detection at the next V-sync |
| `--decim` / `set-decim` | `0`, `1` | AP8 only: keep every 2nd phase byte (7.68 MSPS) so the USB and the A55 baseband halve; NTSC luma, PAL chroma aliases |
| `--diversity` / `set-diversity` | `0`, `1` | **off by default.** Clipping-aware per-block lane selection on `host16`/`host16raw` with a MIMO or DIV pair: a lane whose ADC rail is hit is replaced by the synchronized lane that is still in range. Not available on `host8`/`ap8`/`raw` (one lane) or with `combine` (phase-aligned sum). Status: `diversity`, `div_active`, `div_lane`, `div_switches`, `div_clips` |
| `--bw` / `set-bw` | `3`, `4` | analog DFE bandwidth: `3` = 7.68 MSPS (NTSC luma; PAL chroma aliases), `4` = 15.36 MSPS (full PAL colour); magic-gated `CMD_SET_BW_EX` |
| `--ant` / `set-antenna` | `auto`, `ant2`, `ant3`, `rx0`, `rx1`, `mimo`, `div`, `combine`, `mimo01`..`mimo13`, `div01`..`div13`, `combine01`..`combine13`, `0xNN`, `mask:0xNN`, `div:0xNN`, `combine:0xNN` | which RXDFE chain(s) feed the dump engine, and how a pair is used |
| `--target` | `n3`, `g3` | 2-chain (N3) or 4-chain (G3) AUTO scan |
| `--usb-async` / `ODJI_USB_ASYNC=1` | flag | opt-in depth-N usbfs URB reads for large bulk-IN payloads (capture / `host8` / `host16raw` / buffered `ap8`); default is synchronous depth-1. `--usb-async-chunk`/`ODJI_USB_ASYNC_CHUNK` 1024..65536 (default 8192), `--usb-async-depth`/`ODJI_USB_ASYNC_DEPTH` 1..32 (default 8). Progressive AP8 stays synchronous. `analog.status` adds `usb_async`, `usb_chunk`, `usb_depth`, `usb_calls`, `usb_bytes`, `usb_high_water`, `usb_fallbacks`, `usb_fallback_bytes`, `usb_errors` only when enabled. |
| `ant-scan` | action | probe the chains and update the AUTO choice |
| `ant-survey` | action | probe every single chain + every pair, write `ant-survey.csv` |

### Build knobs

`ODJI_FAST_MATH=1` adds `-ffast-math` (host suite validates it), `ODJI_LTO=1`
links with LTO (`-flto -fuse-ld=lld -Wl,-u,c_main`, ~238 KB), and
`ODJI_PGO=<profdata>` applies a host-generated PGO profile to the demod. The
default keeps strict IEEE, no LTO and no PGO.

### Analog intake contract

`fm_cvbs_push_i16/i8/phase_i8(d, data, n, seq)` accepts arbitrary-length chunks;
`seq` must increase by one for contiguous data, anything else re-locks
(`fm_cvbs_reset_line`). One-shot captures are separated by a daemon sleep and are
not contiguous: the `host16` route estimates the gap from the wall-clock interval
between windows and passes it via `fm_cvbs_set_gap()` (no-skip intake —
[`findings/sdr/analog-intake-chroma-snr.md`](../findings/sdr/analog-intake-chroma-snr.md)
§17.1), while tune/antenna/standard/route changes still reset. `est_snr_db` is the smoothed burst/back-porch ratio (a control
signal, not the RF SNR); `chroma_stage` is 0 full / 1 2-line / 2 4-line / 3 mono.
Full contract and the 30..0 dB degradation curve:
[`findings/sdr/analog-intake-chroma-snr.md`](../findings/sdr/analog-intake-chroma-snr.md).

| Route | Path | Host test |
|---|---|---|
| **HOST16** | raw int16 I/Q snapshot → E3T gap-estimated no-skip intake (`fm_cvbs_set_gap()` + `fm_cvbs_push_i16()`, §17.1) | `25.02 dB` PSNR |
| **HOST16RAW** | continuous zero-copy int16 I/Q (`CMD_IQ_STREAM_RAW`) → E3T | same demod, no DMA freeze |
| **HOST8** | int8 I/Q (`CMD_IQ_STREAM_I8`, decim=2) → E3T `fm_cvbs_process_i8` | `23.83 dB` PSNR |
| **AP8** | on-AP FM-S8 phase (`CMD_IQ_DEMOD_S8`) → E3T `fm_cvbs_process_phase_i8` | `24.94 dB` PSNR, 4 KiB split-block identical |
| **RAW** | capture int16 I/Q to `/data/local/tmp/odji/capture_<MHz>MHz.iq` | decode offline with `analog_offline host16` |

AP8 is the lowest-USB route but is CPU/AXI-bandwidth sensitive on the AP: if the
DMA ring laps, the discriminator restarts and the E3T re-locks. Use `host16`
as the safe default and `ap8` when you want to offload the E3T or test the
on-die path. AP8 `signal_db` is derived from phase activity, not a calibrated
RF power measurement; use `ant`/`scan` for RF RMS. Repeated AP8 runs can leave
the volatile hook endpoint unresponsive; re-run `s2_ap_bringup.py` if a fresh
daemon reports `ping failed` after AP8.

### Sticky analog video

Once the FM-CVBS demod produces a field, the daemon keeps publishing the analog
video canvas (last frame, with `HOLD` in the HUD during a transient unlock)
instead of flashing back to the spectrum/meters canvas.  Search and digital
changes reset the state, so a new search shows the scanner until it locks
again.  The decision is isolated in `video_state.h` and covered by
`test_video_state.c` (`video_state host test: ALL PASS`).  The daemon also
relaxes its per-loop sleep from 30 ms to 5 ms while video is held, and the
canvas floor is 16 ms, to keep the field rate up.

### Integrated AP8 video and bench options

In shared-memory mode both buffered and progressive AP8 use the same
field publisher. Run `bash sdr/test_n3_ap8.sh` from the repository root
for offline AArch64 comparisons. [N3 bench notes](../findings/sdr/n3-bench.md)
cover the replay modes, telemetry and source discontinuities.

`ODJI_M7_DCACHE=1` is an optional cache experiment. The G3 daemon can
retry uncached on refusal. The measured G3 1600 window is eligible for
`wm1695` (and the `za530_pro`/1600 shared layout); G3 1400 remains excluded.
The new `universal`/`wa030`/`wa530` 1600 targets follow the same compile-time
1600 ring/D-cache policy and map to `M7C_TARGET_G3_1600`; their scan/NF,
search-hold and gain/DC layouts are live-validated, and their own live
quiet-window probes returned `CONFIRMED` (quiet window 0 changed bytes while
`HARQRAM0` moved). N3 `1000`/`1300` share `M7C_TARGET_N3_1000_1300` under
`ODJI_M7_DCACHE=1`; `sdr/n3_ap_mpu_audit.py --selftest` and `test_m7_cache.c` T12
cover the exact 12-entry AP MPU table (all non-cacheable, R13 free); N3 `1300`
live MPU/CCR preflight, quiet probe and gated A/B passed on 2026-12-25
(`findings/sdr/m7-dcache.md` §2.6), and N3 `1000` live preflight, quiet probe
and gated A/B passed on 2026-12-25 (§2.7); the N3 `1300` daemon bit-25 AP8 route
and 30-minute soak passed late 2026-12-25/26 (§2.8), while N3 `1000` daemon/soak
and the default-enable decision remain open. `ODJI_M7_DCACHE` remains off by default. Shared outline helpers
for the RXDFE arm/stop sequence, shortened logs, omitting the bench-only
`CMD_IQ_CAPTURE_ALIGN` on the three new 1600 targets and the wm1695 dual-branch
fix bring the new variants to 7141/7137/7141 B default and 8120/8116/8120 B
with `ODJI_M7_DCACHE=1` (`universal`/`wa030`/`wa530`), so both builds pass the
8192 B guard (wm1695: 7665/8628 B, exempt because its AP ends before 0x51000).
Fixed D-cache live status (2026-12-23): all three new variants ran bringup,
tune/bw/scan, hold/gain/restore and three paired `demods8 --dcache` runs;
cached phase rates were 4.98/4.51/4.68 (`universal`), 4.66/4.72/4.90
(`wa030`) and 4.68/4.70/4.68 MB/s (`wa530`) vs 3.89–4.35 MB/s uncached; after
each run CCR.DC was clear and RNR13 RASR = 0, and restore returned
`scan_bw=0x000403fc`. `universal`'s first combined gain call returned
`0xe0000005` once and succeeded on diagnostics/repeats; a clean universal-only
rerun on 2026-12-23 passed 26/26 commands with no retries or error (mean
4.31 vs 4.52 MB/s; evidence `dcache-universal-clean-20261223/`). The CCSIDR off-by-one
in whole-cache maintenance is fixed in `m7_cache.h` and host-tested (T11).
See [`findings/sdr/m7-dcache.md`](../findings/sdr/m7-dcache.md) §2.3.1.
`ODJI_RAW_STATS_TAIL=1` is for paired raw benchmark builds only. The bench
capture includes four extra 32-bit words. Never mix that build with a normal
raw consumer. Both options are off by default.

### N3 fw 1000 / 1300 profiles

`s2_ap_bringup.py` selects the `e3t_zv300_1000` profile when the live radio image set is fw `1000` (`ap.img=317344 B` md5 `9c06b4b14ab9c16457282adfa83f15cf`, `l1c.img=647072 B` md5 `ceb95f5db98fdb40628295b1e0ab5659`; root files are hardlinked to `za530_lite`). The `e3t_zv300_1300` profile selects the N3 1300 signed containers (`ap.img=317344 B` md5 `fd48d1548bf3c4db636fd6114f100e86`, `l1c.img=647072 B` md5 `1d3c9e2b2aaa2ddb7c53164fa2484ab8`) with the same `s2_ap_hook_n3_1000.bin` (`TARGET_N3_1000`): live LK dump on 1300 build `38448` showed AP/L1C plaintext is byte-identical to N3 1000 (same sum32 `0x97e58c22` / `0x9f52c600`; see [N3 SDR baseline §10](../findings/sdr/n3-sdr-baseline.md#10-n3-1300-radio-plaintext-parity-bring-up-and-active-pwr-block-2026-12-25)). Both profiles patch the true `omc_init` row `0x89c/0x8a0 = 0x00022d91` and apply the 8 Band-4 patches at check `0x71047430`. L1C addresses are `L1C_DUMP_BASE_PTR=0x712020e8`, `L1C_RXDFE_DUMP_CTL=0x71202f9c`, packed scan record `0x712863a0..b8` (stock `0x00040a00`, `0x08560001`, `0x00000005`, `0x00040a00`, `0x00050856`), and `L1C_RF_CUR_NF=0x7124888c` (low 16 bits). `s2_ap_hook_n3_1000.bin` is 9,185 B with the quiet ring default (the earlier §9 run used 9,181 B before the quiet-ring rebuild); `ODJI_USB_POOL_WIDEN=1` builds `s2_ap_hook_n3_1000_pool.bin` (9,685 B); `ODJI_M7_DCACHE=1` builds `s2_ap_hook_n3_1000.bin` at 10,044 B (entry `0x51000`, fits the 24 KiB ITCM slot, libgcc-free). The 1000 profile is live-validated on stock N3 `1000`/32056 (2026-12-23): bring-up without `--allow-size-mismatch`, scan/tune/bw/restore, fresh-hook `host16` daemon sync vs `--usb-async` A/B plus forced post-stream synchronous-command follow-up ([N3 SDR baseline §9](../findings/sdr/n3-sdr-baseline.md#9-live-n3-1000-radio-plaintext-hook-profile-and-daemon-async-ab-2026-12-23)), quiet-window probe CONFIRMED with quiet streaming ring enabled, hold/gain/DC layout live-validated (branch `0x7302a6ec`, clamp `0x7302f904`, gain table `0x71276d58` stride `0x13c`, DC words `0x7120e4d4` stride `0x1c`), pool-widen hook live bench/route, ap8 `demods8` 4.00–4.30 MB/s and fine `gate-scan` ~510 ms (§11). The 1300 profile is live-validated on stock N3 `1300`/38448 (2026-12-25): volatile bring-up/ping, scan/tune/bw/restore, quiet window CONFIRMED, quiet-ring `demods8` 4.25–4.38 MB/s, `streamraw` sync/async and `stream-i8` rates, hold/gain/DC restore (hold branch/clamp exact; checked gain/DC words), four fresh-hook host16 sync/async arms, forced post-stream stall follow-up clean, pool widen/revert, `gate-scan` (Otsu median 518 ms), and privileged RT/IRQ/xHCI debugfs metrics read as `dji_services` under Enforcing ([§10](../findings/sdr/n3-sdr-baseline.md#10-n3-1300-radio-plaintext-parity-bring-up-and-active-pwr-block-2026-12-25), [§13](../findings/sdr/n3-sdr-baseline.md#13-n3-1300-sdr-parity-daemon-ab-poolgate-cadence-and-privileged-metrics-live-2026-12-25)). The N3 `1000`/`1300` D-cache target is implemented for `ODJI_M7_DCACHE=1` (`M7C_TARGET_N3_1000_1300`; default build stays D-cache off); N3 `1300` live MPU/CCR preflight, quiet probe and gated A/B passed on 2026-12-25 (cached 4.64 vs uncached 3.83 MB/s median; 1.5 MiB pairs 4.68–4.93 vs 4.20–4.32 MB/s; active-variant/CP-NVRAM caveat recorded in [m7-dcache](../findings/sdr/m7-dcache.md) §2.6), N3 `1000` live MPU/CCR preflight, quiet probe and gated A/B also passed on 2026-12-25 (`m7-dcache.md` §2.7; cached median 4.545 vs uncached 3.92 MB/s; 3 x 1.5 MiB pairs 4.51–4.60 vs 4.11–4.27 MB/s); the N3 `1300` daemon bit-25 AP8 route and 30-minute soak passed late 2026-12-25/26 (`m7-dcache.md` §2.8; 59 samples, `in_mbps` median 3.6, zero stall/fallback, stock restored), while N3 `1000` daemon/soak and the default-enable decision remain open. Live TX remains untested.

### G3 1600 radio variants

`findings/sdr/sparrow2-g3-1600-variants-and-selinux.md` records the decrypted
1600 plaintext relations, the static symbol/table derivation and the live
packed scan/NF validation. `s2_ap_bringup.py` has a profile per supported G3
variant:

| Variant | Hook target | AP symbols / OMC slot | L1C Band-4 check / patches | L1C dump map | Scan/NF layout |
|---|---|---|---|---|---|
| `za530_pro` (root/1400-live) | `TARGET_G3_1400` (shared by 1400 & 1600) | `bsp_version_init 0x894/0x898 = 0x0000a625` (historical `STOCK_OMC_INIT` label; true `omc_init` row `0x89c`/`0x8a0 = 0x00022d91` is NOT patched) | `0x71047084`, 8 patches | `0x71202780` / `0x71203634` | ✅ live |
| `wm1695` | `TARGET_G3_WM1695` | `omc 0x88c/0x890 = 0x00027a21` | `0x71047158`, 8 patches | `0x71201ec8` / `0x71202eac` | ✅ live scan/NF/tune/bw/restore and hold/gain/DC (`0x731a1522`/`0x731a15ba` + `0x731a7624`, `0x71282d18` stride `0x124`, `0x733c3b28`; live-verified 2026-12-23) |
| `universal` | `TARGET_G3_1600_UNIVERSAL` | `omc 0x8ac/0x8b0 = 0x0002a4d5` | `0x71041da0`, 12 patches (both start/count copies) | `0x7120183c` / `0x71201edc` | ✅ live packed scan (`0x71276e72`, cur NF `0x7124a234>>16`); hold/gain/DC live (`0x7303ba04`/`0x7303f466`, `0x7121cb68`/`0x71226e76`); quiet-window CONFIRMED |
| `wa030` | `TARGET_G3_1600_WA030` | `omc 0x8a4/0x8a8 = 0x000260f5` | `0x71041dd4`, 12 patches (both copies) | `0x7120183c` / `0x71201edc` | ✅ live packed scan (`0x71276e72`, cur NF `0x7124a234>>16`); hold/gain/DC live (`0x7303ba04`/`0x7303f466`, `0x7121cb68`/`0x71226e76`); quiet-window CONFIRMED |
| `wa530` | `TARGET_G3_1600_WA530` | `omc 0x8ac/0x8b0 = 0x0002a431` | `0x71041d4c`, 12 patches (both copies) | `0x7120183c` / `0x71201edc` | ✅ live packed scan (`0x71276e22`, cur NF `0x7124a22c>>16`); hold/gain/DC live (`0x7303b9c8`/`0x7303f3ee`, `0x7121cb68`/`0x71226e76`); quiet-window CONFIRMED |

The new 1600 variants' `universal`/`wa030`/`wa530` plaintexts use a newer L1C
build with two copies of the band start/count table and a byte-packed scan record
at L1C2 `ctx + 0x11da` (`ctx` base `0x71275c98` universal/wa030, `0x71275c48`
wa530). `CMD_TUNE_5G`, `CMD_SCAN_CH`, `CMD_SET_BW*`, `CMD_SEARCH_HOLD`,
`CMD_SET_GAIN` and `CMD_RESTORE_DIGITAL` are live-validated (stock record slot0
NF `0x03fc`/bw4, slot1 NF `0x0a00`/bw4; `0x71214138` hops `0x03fc <-> 0x0a00`
after restore). The hold branch/clamp words are `0x7303ba04`/`0x7303f466`
(`universal`/`wa030`) and `0x7303b9c8`/`0x7303f3ee` (`wa530`); gain tables are
at `0x7121cb68` stride `0x1b4`, DC records at `0x71226e76` stride `0x1c`.
The older, distinct `wm1695` L1C2 (load base `0x73190000`) has its own search-hold
and gain/DC layout: two 16-bit branches at `0x731a1522` (`0xf1ba -> 0xe068`) and
`0x731a15ba` (`0xe040 -> 0xe01c`) redirect the tbb cases 2/3 to the keep-window
block `0x731a15f6`; the inlined ANT clamp at `0x731a7624` (`0xd10d2805 ->
0xbf00e00e`, branch over both clamps) replaces the `bl`-based clamp of the newer
L1C2 builds. Gain-control records are at `0x71282d18` (stride `0x124`, 5 records,
stock `0x2d2d2d2d` repeated over the 12 max-gain clamp bytes per record); DC records
are at `0x733c3b28` (HARQRAM, 4-byte aligned, 16 x stride `0x1c`, stock
`0x01000100` or live-active `0x01000101`, slow `0x00000100`). These wm1695
addresses/constants were derived from the decrypted plaintext and live-verified
on G3 38460 on 2026-12-23: `hold on` active=1 with `scan 0a3b` RMS2 8.52→1623.04,
`gain 44/20 slowdc` and `gain stock` status 0 restoring all 5×3 gain words and
all 16 DC words byte-for-byte, `hold off`/`restore` status 0 (`scan_bw=0x00040402`).
The live run also fixed a dual-branch bug (case 2 patch `0xe068`, case 3 patch
`0xe01c` must be written separately) and accepts active DC word `0x01000101`.
`ODJI_ERR_UNSUPPORTED_LAYOUT` (`0xe0000005`) still guards mismatched layouts
such as N3 `0900` or any cross-variant stock-word mismatch. `PING`, the dump-engine
capture/stream commands, and the host-installed Band-4 expansion remain available.
Other 1600 vendor variants (`wa020`, `wa140`, `wa233`, `wa520`, `wa521`,
`za530_lite`) have no verified hook profile and are rejected by
`s2_ap_bringup.py` instead of silently falling back to the base G3 hook.

`gain_sweep.sh` still hardcodes the G3 1400/`za530_pro` `g_link_ctx` addresses
(`0x712861a4` base / `0x71286ab0` scan slots / `0x712861b4` sweep word); it
refuses `ODJI_MODEM_VARIANT=wm1695|universal|wa030|wa530` because those layouts
differ. On G3 1600 pass `ODJI_DIR=/data/local/odji` (or `ODJI_USB3_CTL`) for the
staged `s2_usb3_ctl` path.

### Retune fence

A channel change while a frame is retained no longer flashes the
spectrum/meters canvas: the last picture stays on screen with a `RETUNING`
HUD (target frequency + elapsed time, repainted every 250 ms) until the new
channel locks, then video resumes on the first new field.  If the new channel
does not lock within the fence timeout, the fence expires, sticky video drops
and one meters repaint clears the frozen frame.  The fence arms on
`set-mode analog` frequency changes and `center` fine-tunes; search, digital
switch and route/standard/bandwidth changes still reset to the meters canvas.
The timeout is `set-fence <ms>` in `analog.cmd` (default `4000`, clamp
`60000`, `0` disables the fence and restores the flash-to-meters behaviour);
the live state is in `analog.status` as `fence=` / `fence_ms=`.  The decision
helpers (`odji_fence_arm/_step/_hud_due`) live in `video_state.h` and are
covered by `test_video_state.c`.

### Choosing a route

| Situation | Route | Antenna |
|---|---|---|
| Default, best picture quality | `host16` | `auto` |
| Continuous raw I/Q, no DMA freeze | `host16raw` | `auto` |
| Weak/fading VTX, two good chains | `host16` | `div` |
| Two phase-coherent chains, +SNR | `host16`/`host16raw` | `combine` |
| Lowest E3T CPU / lowest USB | `ap8` | `div` |
| Lowest USB with E3T discriminator | `host8` | `div` |
| Record now, decode later | `raw` | fixed or `mimo` |
| 2×2 capture for analysis | `raw` | `mimo` |
| G3 RX0+1 pair for analysis | `raw` | `mimo01` |
| G3 mixed pair (`RX0+ANT2`, etc.) | any | `mimo02`/`mimo12`/`div:0x05` |
| G3 extra chains (`RXDFE0/1`) | any | `rx0`/`rx1` |
| Explore every chain and pair | any | `ant-survey` |
| Cross-polarized VTX | fix the VTX antenna first | — |

### Live verification checklist

1. Bring up the hook: `./sdr/s2_ap_bringup.py` (or the full `./sdr/odji_analog_start.sh`).
2. Probe the chains: `adb shell '/data/local/tmp/s2_usb3_ctl ant 0a3b g3'` → prints per-chain RMS and `BEST mask`.
2b. Survey every chain and pair: `adb shell '/data/local/tmp/s2_usb3_ctl antsurvey 0a3b g3'` (or `./sdr/analog_ctl.sh survey 5` with the daemon running) → per-lane RMS, correlation and sign for all singles + pairs.
3. Capture the on-die route: `adb shell '/data/local/tmp/s2_usb3_ctl demods8 0x1e0000 0x04 0 /data/local/tmp/odji/phase.s8'`.
4. Pull and decode: `adb pull /data/local/tmp/odji/phase.s8` then
   `./sdr/analog_offline ap8 phase.s8 out.ppm`.
5. Toggle the daemon: `ODJI_ROUTE=ap8 ODJI_ANT=div ./sdr/odji_analog_start.sh`
   (or live: `./sdr/analog_ctl.sh route ap8; ./sdr/analog_ctl.sh antenna div`)
   and check `analog.status` for `route=`, `ant_mode=`, `ant_mask=`, `ant_rms=`.
6. Compare routes on the same VTX (`host16`, `host8`, `ap8`) and record
   `hsync`, `vsync` and `cvbs` for each.

### Route × antenna matrix

`analog_matrix.sh` automates the live comparison. It assumes the daemon is
already running and writes one CSV row per route/antenna pair:

```sh
./sdr/analog_matrix.sh                    # N3: 4 routes x 6 real N3 choices
ODJI_TARGET=g3 ./sdr/analog_matrix.sh     # G3: all 23 choices (4 singles + 6 pairs x 3 roles + AUTO)
ODJI_ROUTES="host16 host16raw host8 raw ap8" ./sdr/analog_matrix.sh  # +AP8
ODJI_ANT_FULL=1 ./sdr/analog_matrix.sh    # probe G3-only modes on N3 (fallback check)
ODJI_FREQ=5658 ODJI_SECS=6 ./sdr/analog_matrix.sh
```

Each row records `route`, `antenna`, the daemon-reported `route_status`,
`ant_mode`, `ant_mask`, `ant_word`, `signal_db`, `frames`, `hsync`, `cvbs`,
the per-chain `ant_scan` RMS list (`0x04:123;0x08:98`) and a `match` flag that
confirms the daemon actually applied the requested route/antenna.

Live evidence from 2026-12-08:

- [`findings/sdr/analog-matrix-n3.csv`](../findings/sdr/analog-matrix-n3.csv):
  `24/24` N3 cells `match=yes` (`4` routes × `6` real N3 choices).
- [`findings/sdr/analog-matrix-n3-ap8.csv`](../findings/sdr/analog-matrix-n3-ap8.csv):
  `6/6` N3 AP8 cells `match=yes` (`ap8` × `6` real N3 choices).  Together with
  the 24 above this is `30/30` across all five routes.
- [`findings/sdr/analog-matrix-n3-full.csv`](../findings/sdr/analog-matrix-n3-full.csv):
  `23/23` N3 cells `match=yes` (`host16` × all 23 modes; G3-only modes fall
  back to `ant_mask=0x000c`).
- [`findings/sdr/analog-matrix-g3-full.csv`](../findings/sdr/analog-matrix-g3-full.csv):
  `92/92` G3 cells `match=yes` (`host16`/`host16raw`/`host8`/`raw` × 23 modes).
- [`findings/sdr/analog-matrix-g3-ap8-full.csv`](../findings/sdr/analog-matrix-g3-ap8-full.csv):
  `23/23` G3 AP8 cells `match=yes`; **115/115** across all five G3 routes.
- [`findings/sdr/analog-matrix-g3-b8-full.csv`](../findings/sdr/analog-matrix-g3-b8-full.csv):
  **115/115** with a real VTX on B8 (`5866 MHz`); `host8` decoded 23/23 cells,
  `ap8` 23/17, `host16` 15/6, `host16raw` 6/2 (hsync/cvbs).
- [`findings/sdr/antenna-survey-g3.csv`](../findings/sdr/antenna-survey-g3.csv)
  (+ `run1`/`run2`/`run3`): live 4-chain + 6-pair survey at `5785 MHz`.
- [`findings/sdr/antenna-paths-and-combos.md`](../findings/sdr/antenna-paths-and-combos.md):
  complete chain/pair map, lane-mapping measurements, N3 and G3 results.
- The earlier G3 matrices (`analog-matrix-g3.csv`, `analog-matrix-g3-ap8.csv`)
  cover the pre-expansion 9-mode set and remain valid for those cells.
- AP8 is experimental: repeated AP8 runs or a daemon stop can leave the hook
  endpoint unresponsive. Re-run `s2_ap_bringup.py` to recover. (The CLI
  `CLAIMINTERFACE(10)` while the daemon runs is expected: the daemon owns
  interface 10.) Use `host16`/`host16raw` for stable video.

Quick toggles without opening the menu:

```sh
./sdr/analog_ctl.sh route ap8
./sdr/analog_ctl.sh antenna div
./sdr/analog_ctl.sh antenna combine:0x05
./sdr/analog_ctl.sh scan
./sdr/analog_ctl.sh survey 5
./sdr/analog_ctl.sh hold 1
./sdr/analog_ctl.sh status
```

Antenna modes: `AUTO` probes each single chain and picks the strongest;
`ANT2`/`ANT3` are the N3/G3 2×2 pair; `RX0`/`RX1` are the extra G3 chains.
Every two-chain pair has three roles: `MIMOxx` captures both lanes, `DIVxx`
selects the stronger lane per frame (`odji_div_choose`), and `COMBINExx`
phase-aligns the two lanes by a 0/180° sign and sums them (equal-gain, not full
calibrated MRC). `xx` is `01` (RX0+RX1), `02` (RX0+ANT2), `03` (RX0+ANT3),
`12` (RX1+ANT2), `13` (RX1+ANT3) or the default `23` (ANT2+ANT3, also called
plain `MIMO`/`DIV`/`COMBINE`). Raw masks (`0x05`, `div:0x05`, `combine:0x0a`)
select any pair directly.
The AP8 and HOST8 routes use a short pair probe first so DIV works there too;
their single-lane streams use DIV when COMBINE is requested. `ant-survey`
probes every single chain and every pair and writes `ant-survey.csv`.

The integrated goggle antennas are **linear**. Software diversity cannot
recover a cross-polarized link: use a linear antenna on the analog VTX and
align it for bench work. A circular VTX (RHCP or LHCP) works but gives up about
3 dB, since either sense meets a linear antenna at half power; a linear VTX
turned 90° is a 20–30 dB null. Then let `AUTO`/`DIV` handle multipath and
fading.

Host verification is part of `./build.sh`:

```
analog_routes host test: ALL PASS (23 modes, 6 G3 pairs)
FM-S8 phase LUT: max error 1.070 codes
TEST1 15.36M 25dB ... psnr=25.02dB
TEST4 15.36M AP8 LUT PHASE ... psnr=24.94dB
TEST5  7.68M HOST8 INT8 I/Q ... psnr=23.83dB
TEST6 AP8 SPLIT 4K BLOCKS ... same_fb=1
analog_offline ap8/host16 smoke: OK
m7_cache model test: ALL PASS (model only — not evidence about the real core)
quiet_window_probe selftest: ALL PASS (verdict logic only — no device)
```

Offline decode of any capture:

```sh
./sdr/analog_offline host16 capture_5805MHz.iq out.ppm
./sdr/analog_offline host16 pal_iq16.bin out.ppm 15360000 0   # PAL from ODJI_DUMP_PAL_IQ16
./sdr/analog_offline host8  capture.iq8 out.ppm 7680000
./sdr/analog_offline ap8    capture.s8  out.ppm 15360000
```

---

## Build

Requires `arm-none-eabi-gcc` (for Cortex-M7 hooks), `clang` (with `--target=aarch64-linux-gnu` for static E3T binaries), and optionally `gcc` (to run the offline `fm_cvbs_demod` host test). `./build.sh` builds all hook targets: N3 `s2_ap_hook.bin` (historical default), N3 `s2_ap_hook_n3_0900.bin` (`-DTARGET_N3_0900`, static 0900 layout), N3 `s2_ap_hook_n3_1000.bin` (shared by N3 fw `1000`/`1300`; `ODJI_USB_POOL_WIDEN=1` additionally builds `s2_ap_hook_n3_1000_pool.bin`), G3 `s2_ap_hook_g3.bin` (1400/1600 za530_pro), `s2_ap_hook_g3_wm1695.bin` (7665 B default / 8628 B with `ODJI_M7_DCACHE=1` with the wm1695 hold/gain/DC layout), and the live-validated 1600 variants `s2_ap_hook_g3_{universal,wa030,wa530}.bin` (7141/7137/7141 B default and 8120/8116/8120 B with `ODJI_M7_DCACHE=1`, all `-flto`; the new-variant hooks must stay <=8192 B because `wa030` AP rodata starts at `0x53000`; `build.sh` rejects any new-variant hook above 8192 B in either mode):

```sh
./sdr/build.sh
```

To build `die_probe` standalone:

```sh
./sdr/die-usb/build.sh
```

---

## Run & Restore

```sh
# 1. Full volatile bringup + deploy + 47-ch scan + start s2_sdr_daemon
./sdr/odji_analog_start.sh

# 1b. When both N3 and G3 are connected, select the bringup target explicitly
ODJI_PRODUCT=e3t_zv300 python3 ./sdr/s2_ap_bringup.py
ODJI_PRODUCT=e3t_zv902 python3 ./sdr/s2_ap_bringup.py
ODJI_PRODUCT=e3t_zv902 ODJI_MODEM_VARIANT=wm1695 python3 ./sdr/s2_ap_bringup.py
ODJI_PRODUCT=e3t_zv902 ODJI_MODEM_VARIANT=universal python3 ./sdr/s2_ap_bringup.py --dry-run
# G3 1600 SELinux-enforcing defaults to /data/local/odji; override if needed:
./sdr/odji_analog_start.sh --variant wm1695 --stage-dir /data/local/odji --dir /data/local/odji

# 2. Check live USB 3.0 + daemon + scan telemetry
./sdr/odji_analog_start.sh --status

# 3. Direct s2_usb3_ctl commands over adb
adb shell '/data/local/tmp/s2_usb3_ctl ping'
adb shell '/data/local/tmp/s2_usb3_ctl tune 0a3c'      # 5806.5 MHz (Raceband R5)
adb shell '/data/local/tmp/s2_usb3_ctl bw 4'             # 10 MHz BW (15.36 MSPS)
adb shell '/data/local/tmp/s2_usb3_ctl scan 0a3c'
adb shell '/data/local/tmp/s2_usb3_ctl ant 0a3b g3'      # probe RXDFE0..3, pick strongest
adb shell '/data/local/tmp/s2_usb3_ctl demods8 0x40000 0x04 0 /data/local/tmp/odji/phase.s8'
adb shell '/data/local/tmp/s2_usb3_ctl streamraw 0x800000 0x04 0 1 /data/local/tmp/odji/iq.bin'
# depth-N host bench: stop the daemon first (it owns interface 10)
adb shell '/data/local/tmp/s2_usb3_ctl bench-async 0x731d8000 0x800000 8192 8'

# Route / antenna toggles on the daemon
ODJI_ROUTE=ap8 ODJI_ANT=div ./sdr/odji_analog_start.sh
ODJI_ROUTE=host8 ODJI_ANT=auto ./sdr/odji_analog_start.sh

# Opt-in depth-N usbfs async A/B (only on an approved SD-OS/volatile-hook bench)
ODJI_USB_ASYNC=1 ODJI_USB_ASYNC_CHUNK=8192 ODJI_USB_ASYNC_DEPTH=8 \
  ODJI_ROUTE=host16 ./sdr/odji_analog_start.sh --skip-bringup

# 4. Restore 100% stock Sparrow2 (or simply power-cycle the goggles)
./sdr/odji_analog_start.sh --stop
```

### 1600 variant live-validation status

`universal`/`wa030`/`wa530` are live-validated on G3 build `38460` (volatile RAM
only): bringup pre/post `PING OK` (dump base `0x50020000`), `tune 0a3b` returns
`status=0 cur_nf=0x0a3b`, `bw 4/5` update the packed record, `scan 0a3b` returns
IQ RMS/peak, `hold on/off` toggles the stock/patched branch and clamp words
(`hold on` raised `scan` RMS2 to ~1199–1757 / ~1379 / ~1502 on universal/wa030/wa530),
`gain 44/20 slowdc` and `gain stock` update/restore the gain tables and all 16 DC
records, and `restore` restores the stock record (`scan_bw=0x000403fc`, hopping
`0x03fc <-> 0x0a00`). The live quiet-window probe for `ODJI_M7_DCACHE=1` on all
three new variants returned `CONFIRMED` (quiet window 0 changed bytes while
`HARQRAM0` moved); `ODJI_M7_DCACHE` stays off by default. New-variant hooks use
`-flto` and are `7141/7137/7141` B default (`8120/8116/8120` B with
`ODJI_M7_DCACHE=1`) under the 8192 B limit below `wa030` AP rodata at `0x53000`;
`build.sh` enforces the limit in both modes. These three targets omit the
bench-only `CMD_IQ_CAPTURE_ALIGN` command to make room for packed scan,
hold/gain/DC and the optional D-cache window (all other targets keep it). The
fixed D-cache build was live-validated on all three on 2026-12-23: all
bringup/tune/scan/bw/hold/gain/restore and three paired `demods8 --dcache`
runs completed; cached 4.5–5.0 MB/s vs 3.9–4.3 MB/s uncached, CCR.DC clear and
R13 RASR=0 afterwards, restore `scan_bw=0x000403fc` (see
[`findings/sdr/m7-dcache.md`](../findings/sdr/m7-dcache.md) §2.3.1; N3 `1300`
D-cache live validation is in §2.6).
