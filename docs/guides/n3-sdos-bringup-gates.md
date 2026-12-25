# N3 SD-OS bring-up gates

Use these read-only gates before a controlled `kexec -e` from stock N3
(`e3t_zv300`, fw `01.00.0900`, build `29024`) into the SD-card OS. Background and
host-side probe design are in the [N3 SD-OS probe finding](../../findings/firmware/n3-sdos-probe.md)
and the [N3 SD-card OS assessment](../../findings/firmware/n3-sd-card-os.md).

## 1. Host-side gate

The preflight tool never writes the device, never runs `kexec`/`reboot`/`insmod`,
and never mounts a card partition.

```sh
python3 tools/kernel/n3_sdos_preflight.py \
  --backup <safe-restore-kit> \
  --payload <staged-sd-os-payload> \
  --live
```

Expected on the tested stock unit (2026-12-22): 39 passed, 0 failed, and only the
scoped SD-OS permissive bootargs and `su`-restricted `/proc/iomem`/pstore warnings.
The local payload hashes, manifest build/image hash and `sdhci_dji_ops+0xC8`
tuning-save witness are checked; the kit is verified with
`tools/safe-restore/safe_restore.py verify --complete` and its `unrd` metadata.

When N3ROOT is mounted read-only on the host or booted as SD OS, add:

```sh
python3 tools/kernel/n3_sdos_preflight.py --card-root <mounted-N3ROOT-or-.n3-boot>
# cross-check the staged host payload against the card before any kexec:
python3 tools/kernel/n3_sdos_preflight.py --payload <staged-payload> \
  --card-root <mounted-N3ROOT-or-.n3-boot>
```

This verifies the `.n3-boot/DISABLED` autoboot guard, on-card `payload.sha256`
and `androidboot.init_rc=/sdsvc.x` bootargs. With both `--payload` and
`--card-root`, the new host-only cross-check compares `Image` SHA-256 and the
`payload.sha256` entry map and fails on drift (`card_payload_match_image` /
`card_payload_match_manifest`). Do not boot stock with the card mounted;
unmount it first. On the bench card (2026-12-22) `.n3-boot` held the working
`499e8c61…` Image with matching core `payload.sha256`; its
`checksums.sha256` lists extra files that live in the N3ROOT data tree, so do
not use that file as a `.n3-boot`-only manifest. The newer local
`n3-card-update2` payload (`c84c71cb…`) was not yet deployed to the card; do
not deploy it without a card backup and the drift gate passing. On stock N3
`1300`/38448 (2026-12-25) read-only ext4 mount was denied for both
`dji_services` and `su`; root-ADB raw block reads of `/dev/block/mmcblk1p2`
plus an offline ext4 parser materialized `.n3-boot` for `--card-root`, which
passed 3/0/0 and verified payload 5/5 before and after the one-shot boot. Host
test: `python3 -m unittest discover -s tools/kernel -p 'test_n3_sdos_preflight.py'`.
Cold-boot/kill/cancel/card-absent/restore stress and residual eMMC write-delta
measurement remain live gates.

## 2. What the live gate checks

- Stock identity: `e3t_zv300`, build `29024`, `ro.boot.selinux=enforcing`,
  `ro.boot.slot_suffix=2`, empty `ro.boot.init_rc`.
- `kexec`: `kexec_loaded=0`, `kexec_crash_loaded=1`, `kexec_load_disabled=0`.
  The stock 12 MiB crash kernel stays loaded and untouched; do not pass `-p`.
- Stock storage: `/vendor` mounted `ro` from `mmcblk0p16` with 14 entries;
  `mmcblk0boot0`/`boot1` `force_ro=1`.
- `unrd -g` read-only keys: `boot.mode=none`, slot 1/2 baseline with slot 2
  active/bootable/successful, `crash_counter=0`, `wipe_counter=0`,
  `bootrom_change_num=0`, `lk_log_num=0`, and absent `slot_switched`.
- SD card: `mmcblk1p1..p4` named `N3BOOT`/`N3ROOT`/`N3VIDEO`/`N3VENDOR` and no
  `mmcblk1` mounts.

`/proc/iomem` and `/sys/fs/pstore` are not readable from `su` under stock
Enforcing; check the crash region and pstore from `dji_services` or the SD OS.
The stock backup kit's `panic.img` may predate the latest live `panic` snapshot;
run `safe_restore.py verify --live` before any restore.

## 3. Probe module gate (live, one-shot)

Build the read-only diagnostic module on the host only from the stock image and
`kheaders.ko`:

```sh
python3 tools/kernel/n3_probe_baseline.py --image <Image> --kheaders <kheaders.ko> --fdt <stock-fdt>
python3 tools/kernel/build_kernel_module.py --kheaders <kheaders.ko> \
  --source tools/kernel/n3_ro_probe.c --module-name n3_ro_probe \
  --symvers tools/kernel/n3_probe_symvers.txt --out <local>/n3_ro_probe.ko
```

Load it once as a short-lived `dji_services` module from a
`u:object_r:system_file:s0` ext4 carrier (the labelled-image route in
[`n3_selinux.py`](../../tools/root/n3_selinux.py); no `/vendor` writes), read
`dmesg`, and confirm it is not listed in `/proc/modules` afterward (`init`
returns `-ECANCELED`). It resolves `dji_save_tuning` with a transient kprobe and
reads `sdhci_dji_ops+0xC8` with `probe_kernel_read`; DMA registers are read only
when runtime-PM active (`SKIPPED_GATED` otherwise), and `ddr_trace` only when
bound. It writes no MMIO, clock/power-domain or block state. Clean up the
carrier and verify stock Enforcing/vendor state afterwards.

## 4. Passive block kprobe and pstore

`tools/kernel/n3_blk_trace.c` (built with its `n3_blk_trace_symvers.txt` policy)
hooks the exported `blk_mq_start_request`, filters `mmcblk0` writes, and
exposes PID/comm/op/partition/sector/bytes events at `/proc/n3_blk_trace`. Load
it as a short-lived labelled `dji_services` module, perform a known eMMC write
with `sync`, read the proc ring, then `rmmod` it. It uses a raw spinlock so it
is safe in the PREEMPT_RT kprobe context. Do not leave it resident.

For pstore, read `dmesg | grep -iE 'ramoops|pstore'` and `/proc/iomem` (crash
kernel `01e00000-029fffff`) as `dji_services`. Stock `dji_crashdump.sh` moves
`/sys/fs/pstore/console-ramoops-0` to `/blackbox/system/pstore/` at boot; do
not force a panic just to create a fresh record (it can increment
`crash_counter` and risk LK slot fallback).

## 5. Controlled `kexec -e` and rollback

The controlled run described here was completed on the stock N3 `0900`/29024
unit on 2026-12-22: SD OS booted with eMMC absent, and rollback returned stock
with `crash_counter=0`, slots baseline, `/vendor` `ro` (14 entries), and TCP
4444 refused. It was repeated on stock N3 `1300`/38448 slot 2 on 2026-12-25:
the raw-card-verified `499e8c61…` payload booted SD OS (`N3SDADB`, eMMC absent,
pstore preserved, `pwm1` absent) and `busybox reboot -f` plus DCS recovery
returned stock slot 2 Enforcing with `/vendor` `ro` 29 entries and
`crash_counter=0` (see
[N3 SD-OS probe](../../findings/firmware/n3-sdos-probe.md#n3-1300-raw-card-verification-and-one-shot-sd-os-kexecrollback-2026-12-25)).

Only after the gates above pass and the on-card payload hashes/marker are
confirmed:

1. Keep the verified 26-target backup kit and stock `panic`/`vendor` state
   untouched; do not restore active slots, `boot0`/`boot1`, `env` or RPMB.
2. Use the existing one-shot manual `kexec -c -l` load-only check first
   (`kexec_loaded` 0→1→0, crash slot stays 1), then the controlled `-e` with
   `--mem-min=0x5000000 --mem-max=0x1dffffff`, no `-p`.
3. After a failure or reboot, read `unrd -g crash_counter`, `slot_switched`,
   active slot and `lk_log_num`/LK logs read-only. Repeated abnormal boots can
   increment `crash_counter` and trigger LK slot fallback; stop rather than
   looping `kexec`.
4. Rollback from SD OS: `/system/bin/reboot -f` is not supported by stock
   toybox (`usage`); `/system/xbin/busybox reboot -f` rebooted to stock. Stock
   came up with ADB off; use the DUML blackbox `19/31` RCE (`--probe`, then
   `foo;sh /data/dji/boot-adb.sh`) to bring root ADB back, and re-add the host
   RNDIS route `192.168.60.2/32` if needed.
5. Rollback cleanup: stock eMMC is unmodified and the `.n3-boot/DISABLED` /
   `/data/dji/n3sd_autoboot.off` guards keep the card from autobooting. If the
   runtime-permissive carrier was used, run `n3_selinux.py disable`/`restore`
   and verify `/vendor` `ro` (14 entries), no dmslice/module and TCP 4444 closed.

## 6. Passive Phase 4.2 display/input probes

Read `/proc/display/{status,feature,irq,plane,regcfg,timing}` and
`/sys/class/pwm/pwmchip0/*` first; never write `/proc/display/testcmd`, never
write `pwm2/4/7`, and avoid `test_disp` (it is non-passive, enables the DSI
port and writes `/data/lastframe*.bin`). Build the passive modules with their
symvers policies:

```sh
python3 tools/kernel/build_kernel_module.py --kheaders <N3-0900-kheaders.ko> \
  --source tools/kernel/n3_vsync_probe.c --module-name n3_vsync_probe \
  --symvers tools/kernel/n3_vsync_probe_symvers.txt --out <local>/n3_vsync_probe.ko
python3 tools/kernel/build_kernel_module.py --kheaders <N3-0900-kheaders.ko> \
  --source tools/kernel/n3_input_probe.c --module-name n3_input_probe \
  --symvers tools/kernel/n3_input_probe_symvers.txt --out <local>/n3_input_probe.ko
```

Load them only as short-lived `dji_services` modules from a `system_file`-labelled
ext4 carrier (or an approved SD-OS test), read `/proc/n3_vsync_probe` /
`/proc/n3_input_probe`, and `rmmod` immediately. The input observer must keep its
`input_device_id` table (a NULL `id_table` crashes `input_attach_handler`), must
leave `.filter` NULL and must never call grab/inject/uinput. See
[N3 display/VSync/input/PWM/codec ABI](../../findings/mods-and-ui/n3-display-vsync-input-dvr.md).

## 7. Phase 4.3 USB-C OTG host bench

Run `python3 tools/field/n3_usb_census.py --live` on stock N3 first and follow the
[USB-C OTG host bench](n3-usb-host-bench.md) for the self-powered OP5 gadget setup,
cable-swap window, built-in `cdc_acm`/`cdc_ether`/`rndis_host` verification and cleanup.
Host role is verified live on N3 `0900`; exact VBUS voltage/current and active UVC
capture remain pending. Never write `vbus_state`/`reset_state`/`cclogic_irq_state`;
the auto host transition does not require sysfs writes, and manual restore is write
`1` (not readback `3`). See
[N3 USB host/OTG baseline](../../findings/digital-video/n3-usb-host-otg-baseline.md).

## 8. Passive Phase 5 USB/SPI/GPIO/VSync trace

Build the GPL v2 passive observer with its own export policy:

```sh
python3 tools/kernel/build_kernel_module.py --kheaders <N3-0900-kheaders.ko> \
  --source tools/kernel/n3_usb_spi_trace.c --module-name n3_usb_spi_trace \
  --symvers tools/kernel/n3_usb_spi_trace_symvers.txt --out <local>/n3_usb_spi_trace.ko
python3 -m unittest tools/kernel/test_n3_usb_spi_trace.py -v
```

Load it briefly as `dji_services` from a `system_file`-labelled ext4 carrier (same
carrier/restore path as Phase 4.2, or an approved SD-OS test), read
`/proc/n3_usb_spi_trace` (read-only; `0444`) twice for deltas, cross-check
`/sys/bus/usb/devices/2-1/urbnum`, then `rmmod` immediately. The module only
timestamps and reads scalar fields; it never calls USB/SPI/GPIO/display target
functions, never writes GPIO 0/96/99 and never stops `dji_sdrs_agent`. The
default hook exposes both TXDFE and RX paths (CP/TX core release registers stay
guarded); do not run pool-widen unless an explicit volatile-hook bench is
approved. See
[N3 SDR baseline](../../findings/sdr/n3-sdr-baseline.md).

### Phase 5 POC 2.1 TX offline gate (host-only, no radiation)

Run the shared write-guard test and the fail-closed TX preflight before any future
volatile TX POC session:

```sh
gcc -O2 -Wall -Wextra sdr/test_tx_guard.c -o /tmp/t_txguard && /tmp/t_txguard
python3 tools/field/n3_tx_poc21_gate.py --selftest
python3 tools/field/n3_tx_poc21_gate.py --template > /tmp/tx-poc21-plan.json
# Fill the attestations and pass a fresh safe_restore backup directory:
python3 tools/field/n3_tx_poc21_gate.py --plan /tmp/tx-poc21-plan.json --backup <backup-dir>
```

The gate never opens a device or writes a register; there is no live TX command yet.
A pass requires a fresh backup with `gpt`/`boot0`/`boot1`/`env` (valid lowercase SHA-256
digests, created within 14 days, matching target device/build; on-disk images are checked
when present), dummy load + positive attenuator and reference receiver ready,
lowest-power start, untouched CP/TX-release registers, validated descriptor/DMA, explicit
user approval and a restore plan. It includes `n3-1300` under the shared N3 `1000` hook
and rejects any `_tx.bin`/`ODJI_TX_ENABLE` variant. Still-missing live facts (TXDFE
register/descriptor/DMA/power/FEM/restore semantics) are listed in
[TX path](../../findings/sdr/tx-path.md); do not radiate from this gate.

### POC 2.3 `pwr.bin` table-0 offline gate (host-only, no radiation)

```sh
python3 tools/field/n3_tx_poc23_gate.py --selftest
python3 tools/field/n3_tx_poc23_gate.py --template > /tmp/tx-poc23-plan.json
# Fill the attestations and pass a fresh safe_restore backup directory:
python3 tools/field/n3_tx_poc23_gate.py --plan /tmp/tx-poc23-plan.json \
  --backup <backup-dir> [--pwr-file <stock pwr.bin>]
```

This fail-closed gate accepts only `tx_poc="2.3"` on the live-validated `n3-1300` /
`e3t_zv300` / `e3t_zv300_1300` profile, with `dry_run=true`,
`hardware_access`/`radiation`/`execute=false`, explicit approval/bench attestations,
exact 32-request `CMD_W32_BATCH` table-0 plan/order (`0x73000000..0x73001fff`),
baseline file/table and target payload md5s, scoped readback and byte-exact restore
proof, and the shared guard/build checks. Blocks 1–14, other addresses, CP/TX release,
TXDFE, unaligned/reordered requests and any TX-trigger/`_tx.bin`/`ODJI_TX_ENABLE` variant
are rejected. `CMD_BENCH_TX` source/length bounds remain a documented hardware-gated
item in [TX path](../../findings/sdr/tx-path.md); no live TX or radiation is authorized.

### Phase 5.1 daemon depth-N async host gate

Build and host-test the opt-in daemon async adapter before any active bench:

```sh
gcc -O2 -Wall -Wextra sdr/usb_bulk.c sdr/test_usb_bulk.c -o /tmp/t_ub && /tmp/t_ub
gcc -O2 -Wall -Wextra sdr/usb_bulk.c sdr/usb_async.c sdr/test_usb_async.c -o /tmp/t_ua && /tmp/t_ua
gcc -O2 -Wall -Wextra sdr/test_capture_diag.c -o /tmp/t_capdiag && /tmp/t_capdiag
( cd sdr && python3 -m unittest test_sdr_stage_dir -v )
bash sdr/test_n3_ap8.sh   # includes QEMU --usb-async CLI smoke
```

`analog.status` always includes cumulative `captures_ok`/`captures_short`/`captures_empty`
counters for successful `CMD_IQ_CAPTURE` replies (zero-length dead-window replies count as
`captures_empty`; transport errors count none). Compare those alongside `usb_*` and
`frames` during the controlled A/B.

The launcher validates `ODJI_USB_ASYNC*` before local builds, bring-up or adb
deployment. Only on an approved SD-OS or volatile-hook bench with IPC/output under `/tmp`
(or SD-OS rootfs), build the daemon with `ODJI_PROFILE=1 ./sdr/build.sh` and run
the same route/window with `ODJI_USB_ASYNC=0` and `ODJI_USB_ASYNC=1` (e.g.
`ODJI_ROUTE=host16 ODJI_USB_ASYNC_CHUNK=8192 ODJI_USB_ASYNC_DEPTH=8 ./sdr/odji_analog_start.sh --skip-bringup`)
and compare `analog.status` `cpu_usb`, `loop_ms`, `in_mbps`, frames, `usb_*`
stats and canvas/state equality. Default daemon mode remains synchronous;
progressive AP8 stays synchronous. Do not use stock eMMC for staging.

Approved volatile-hook live results (2026-12-23, N3 `0900`/29024 stock Enforcing,
`--stage-dir /data/local/tmp/odji`, removed afterwards): host16 async snapshot
`loop_ms=118`, `in_mbps=16.5`, `cpu_usb=72%`, 56 calls/110,100,480 B,
`usb_high_water=8`, 0 fallbacks/errors vs sync `loop_ms=122–127`,
`in_mbps=15.3–16.0`, `cpu_usb=83–86%`; one separate async session stalled after
one stream at the next synchronous command (open reliability issue). Pool widen
16384 reached 96.13–97.79 MB/s `bench-async` and was reverted; N3 `demods8` ap8
was 4.08–4.32 MB/s; coarse `gate-scan` estimated ~530 ms cycle; privileged
`sched_rt_runtime_us`/`/proc/interrupts`/debugfs `rtmon` remained permission
denied under Enforcing. See
[N3 SDR baseline §8](../../findings/sdr/n3-sdr-baseline.md#8-live-n3-volatile-hook-bench-2026-12-23-approved).
