# safe-restore — Verified Backup & Recovery for DJI Goggles N3 / G3 (E3T)

The goggles have **no recovery partition**, and the highest-risk brick vectors
are `mmcblk0boot0`/`boot1` (LK+TOS, 4 MiB outside GPT), `env` (A/B slot state,
UNR0-KV 16 MiB), and the `system`/`vendor` A/B slots (see
[bootchain-ab-and-recovery.md](../../findings/root-and-security/lk-boot-and-slot-fallback.md#boot-chain-overview)).
`safe_restore.py` provides (1) read-only, double-verified partition backups and
(2) multi-gated restores designed to prevent accidental bricks.

> **Status (2026-12-12, live N3 `fw 0900`):** full 26-target kit taken and
> verified; the live **write** path is proven end to end (`rehearse` on `panic`,
> plus 144 MiB `vendor` and 624 MiB `system` inactive-slot restores, all
> readback SHA-256 matches). The old `bs=4M`/`conv=fsync` commands never worked
> on this device — toybox `dd` needs a numeric `bs` and has `conv=` disabled.
> v2.0 uses `bs=1048576`, a separate `sync`, and the `dji_services` transport
> below (su cannot open block devices under enforcing).
>
> **G3 1600 (`01.00.16.00` / build `38460`) status:** static policy audit +
> host tests complete; live backup read path is supported by the G3 SELinux
> `su` block_device read rule, but **partition restore writes are refused**
> on G3 under enforcing SELinux (see "G3 1600" below). Live G3 backup/verify
> still needs the serialized bench validation window.

## Usage (host PC, root ADB connected)

When N3 and G3 are both attached (they currently share the same adb serial),
select the target explicitly with `--transport <adb_transport_id>` (or
`--usb-port`/`--product`/unique `--serial`). Without a selector the tool only
auto-selects when exactly one ready adb device exists and never guesses.

```bash
# 1. BACKUP — read-only, always safe to run
#    Full kit: all 24 GPT partitions + boot0/boot1 (≈7.4 GiB).
python3 tools/safe-restore/safe_restore.py backup --all --snapshot-live \
    --transport 34 --out ~/goggles-backup/n3-$(date +%Y%m%d)

#    Boot-critical only (≈1.95 GiB, skips rw-mounted data; fastest safe kit):
python3 tools/safe-restore/safe_restore.py backup --all --skip-mounted \
    --product n3 --out ~/goggles-backup/n3-$(date +%Y%m%d)-boot

#    G3 1600 read-only kit (use --transport 27 or --product g3):
python3 tools/safe-restore/safe_restore.py backup --all --skip-mounted \
    --transport 27 --out ~/goggles-backup/g3-1600-$(date +%Y%m%d)-boot

# 2. VERIFY — image integrity + completeness (add --live to compare device)
python3 tools/safe-restore/safe_restore.py verify ~/goggles-backup/g3-1600-... --complete
python3 tools/safe-restore/safe_restore.py verify ~/goggles-backup/g3-1600-... --live \
    --transport 27

# 3. REHEARSE — prove the write path on a non-critical partition (idempotent)
python3 tools/safe-restore/safe_restore.py rehearse ~/goggles-backup/n3-... \
    --yes --auto --transport 34

# 4. RESTORE — multi-gated partition write (dry-run unless --write is passed)
python3 tools/safe-restore/safe_restore.py restore ~/goggles-backup/n3-... \
    --partitions vendor --write --auto --transport 34

# 5. SELFTEST — fully offline, no device required (exercises every gate)
python3 tools/safe-restore/safe_restore.py selftest

# 6. RESCUE-DIE — scripted BootROM -> LK rescue confirmation for Sparrow2
python3 tools/safe-restore/rescue_die.py --dry-run --transport 27
```

A completed kit contains `<partition>.img`, `manifest.json` (device identity
including `profile` (e.g. `g3-1600`), model, build/display id, incremental,
Android release/SDK, fingerprint, partition table, sizes, SHA-256, stability
flags), `SHA256SUMS`, `RESTORE.md` (exact commands + residual risk), and
`backup.log`.

### `rescue_die.py` on G3 1600

`rescue_die.py` accepts the same selector flags (`--transport`, `--serial`,
`--usb-port`, `--product`) and defaults the on-device `die_probe` staging path
to `/data/local/odji/die_probe` on G3 (`--stage-dir` overrides; N3 keeps
`/data/local/tmp/die_probe`). G3 1400/1600 `su` cannot reach
`/data/local/tmp` (shell_data_file has no su allow rules).

## What `--all` covers

24 GPT partitions (`gpt`, `env`, `panic`, `factory`, `cali`, `meta_raw`,
`scp`/`scp_2`, `tos`/`tos_2`, `normal`/`normal_2`, `system`/`system_2`,
`vendor`/`vendor_2`, `factory_raw`, `cali_raw1`, `cali_raw2`, `cache`,
`blackbox`, `userdata`, `upgrade`, `media`) **plus** `mmcblk0boot0` and
`mmcblk0boot1`. `mmcblk0rpmb` is never read or written (write-once hardware).

`--snapshot-live` makes the four rw-mounted data partitions (`cache`,
`blackbox`, `userdata`, `upgrade`) single-read, best-effort snapshots and marks
them `snapshot: true` in the manifest; `verify --live` skips those (they are not
byte-consistent by nature). Boot-critical partitions are always double-read.

## Known live drift (N3 `fw 0900`)

`dji_sdrs_agent`'s `sa_switch_multi_firmware` remounts `/vendor` **rw** at boot,
re-links the selected Sparrow2 multi-type firmware
(`/vendor/modem_firmware/sparrow2/<variant>/*`), copies NVRAM into
`/cali/sdr/nvram/`, then remounts `ro`. `vendor`, `vendor_2`, `cali` and
`cali_raw1` can therefore change after a backup. `backup` waits for the block
write-sector counters to settle (2 s quiet, 90 s cap) before reading a
boot-critical partition, and `verify --live` is the authoritative drift check.
Restoring the active `vendor_2` remains behind G5.

`cali_raw1`/`cali_raw2` are raw mirrors of `/cali` that the agent rewrites; they
are backed up but treated as volatile in `verify --live` (the authoritative
`/cali` filesystem is `cali`, and it is compared normally).

## Write transport (SELinux: `su` cannot open block devices)

On N3 `fw 0900` with SELinux enforcing, `u:r:su:s0` is **denied**
`block_device:blk_file write` — `dd` returns `Permission denied`, and
`setenforce`/`chmod` on the node are denied too. The one write that worked
earlier happened during the agent's transient permissive window.

The working transport is the proven `dji_blackbox` `19/31` RCE, which executes
`busybox dd` as `u:r:dji_services:s0`. `--auto` probes `su` and falls back to
this transport; `--via-services` forces it. Images are staged in unique
`/data/local/tmp` chunks (≤64 MiB, sized from `/data` free space) and written
with `dd bs=1048576 seek=<offset> conv=fsync`; the RCE handler can reply before
`system()` finishes, so a per-chunk marker file is polled as the completion
signal. Verified live on N3: 144 MiB inactive `vendor` and 624 MiB inactive
`system` both restore and read back to the manifest SHA-256.

`19/31` is **fw-0900-only** (the fw-1000 whitelist closes it). On fw 1000+ the
same `dji_services` exec must come from the `0x54/0x30` md-upgrade sink (or a
permissive window), which is not implemented here yet.

### G3 1600 boundary (static SELinux + host tests)

On G3 1400/1600, `u:r:su:s0` has block_device `dir` read/search/open and
`blk_file` `ioctl read getattr lock map open` — **read-only**. Write is denied
by both the allow rules and `neverallow` (su is listed in
`access_block_device_file_violators` in `plat_pub_versioned.cil`), so root
`su` can read `/dev/block/by-name/*` for backups but cannot open a block device
for write. `su` also has **no** `/proc/mounts` (`proc_mounts`) read allow and
zero rules on `shell_data_file` (`/data/local/tmp`); `mount`/mountinfo
fallback in `mounted_rw()`/`--skip-mounted`/G9 handles the mount table.

The SELinux policy story for `dji_services` is different from the transport
story: generic `allow dji_domain` rules (`plat_pub_versioned.cil:4108/4112-13`)
**do** grant `dji_services` block_device r/w/open and full system/shell
data-file rw/create (no `execute` on data files). The practical G3 blocker is
that the `dji_blackbox` `19/31` handler is closed on G3 1400/1600 by the
whitelist and no other supported `dji_services` command transport exists, so
no process can issue the restore write. Also `adbd` has only dir `search` on
`system_data_file` (`/data/local/odji`), so `adb push` there is denied (use
root `su` base64 stream).

`--auto` still probes `su` write access first (so it would use a direct write
if a future permissive window/allow rule permitted it). If the probe fails on
G3, it prints the exact boundary and refuses with exit code 2 **without**
attempting any write or USB RCE. `--via-services` is likewise refused on G3.
`backup` and `verify --live` remain supported (read-only root path).

`restore`/`rehearse` also run `selftest` write-transport decision checks and
`tools/tests/test_device_tools.py` verifies the G3 refusal path and
`/proc/mounts`-denied fallback with a fake adb.

## Safety Gates (restore refuses unless ALL pass)

| Gate | Rule |
|---|---|
| G1 | `--write` is required (default is dry-run) |
| G2 | Image SHA-256 matches `manifest.json` |
| G3 | Image size equals live partition size |
| G4 | Partition exists on the device with matching size (SKU/model guard) |
| G5 | **Target is NOT the active running slot** (cmdline `slot_suffix`); `--allow-active-slot` overrides (brick risk) |
| G6 | `boot0`/`boot1` (LK+TOS) require `--allow-bootloader` |
| G7 | `env` (A/B slot state) requires `--allow-env` (corrupt `env` causes wrong slot/brick) |
| G8 | `rpmb` is always refused |
| G9 | Target must not be mounted `rw` (mount table read via `/proc/self/mountinfo`, `/proc/mounts`, or `mount`; G3 1600 su lacks `/proc/mounts`) |

After each write, the partition is read back and hashed against `manifest.json`;
on mismatch it retries once, and if verification still fails it prints
**`DO NOT REBOOT`**.

`boot0`/`boot1` writes toggle `/sys/block/mmcblk0boot*/force_ro` to `0` and
always restore it to `1`, even on failure.

On G3 1400/1600 the write transport gates/refuse as described above; do not
work around the SELinux refusal with a permissive boot unless you have a
verified full backup and recovery plan. See
[`g3-1600-mods-audit.md`](../../findings/mods-and-ui/g3-1600-mods-audit.md)
and [`g3-root-and-comparison.md`](../../findings/root-and-security/g3-root-and-comparison.md).

## Recovery Paths from a Brick (scoped)

| Scenario | Recovery path | Status |
|---|---|---|
| **Sparrow2 die in bootloop / empty** | BootROM path is proven: `gpio0` pulse → `2ca3:0040` → `brload bootarea.img` (usbfs-only, `sdr/die-usb/die_probe`) → LK fastboot → stock `flash:modem-sparrow-*` (or `setprop dji.sdrs_agent_service 1`) | ✅ live-verified (`findings/sdr/sparrow2-architecture.md`) |
| **AP in bootloop after `system`/`vendor` write** | Switch to inactive slot: `EXT_CSD[179]` via `MMC_IOC_CMD` on main eMMC node + `env` slots (`env` write is SELinux domain-gated) | ⚠️ mechanism verified statically/live, not exercised as live rescue |
| **`boot0` OR `boot1` corrupt** | Restore from backup requires G6; if **both** `boot0` and `boot1` die, no recovery exists (BootROM rescue applies only to the Sparrow2 die, not the AP) | ⚠️ write path proven on `panic`; boot0/boot1 restore untested by design |
| **`env` corrupt** | UNR0-KV stores dual copies at `@0x0` and `@0x800000` (one copy may survive); otherwise G7 restore | ⚠️ partial |

## What Is NOT Covered

- `mmcblk0rpmb` — write-once hardware, always refused (G8).
- Filesystem-level repair (the kit is raw block images; no `e2fsck` integration).
- A consistent filesystem backup of rw data (`--snapshot-live` is a raw
  point-in-time read, not a journal-aware snapshot).
- Raw serial numbers / OTP are not stored; `manifest.json` keeps only hashes,
  partition names, sizes, and SHA-256 hashes.
