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
```

This verifies the `.n3-boot/DISABLED` autoboot guard, on-card `payload.sha256`
and `androidboot.init_rc=/sdsvc.x` bootargs. Do not boot stock with the card
mounted; unmount it first.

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

## 4. Controlled `kexec -e` and rollback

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
4. Rollback: stock eMMC was not modified, so a power cycle returns stock with
   the card's `.n3-boot/DISABLED` guard active. If the runtime-permissive carrier
   was used, run `n3_selinux.py disable`/`restore` and verify `/vendor` `ro`
   (14 entries), no dmslice/module and TCP 4444 closed.
