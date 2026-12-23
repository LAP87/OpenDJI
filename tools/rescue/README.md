# tools/rescue — triage & recovery for bricked goggles

Companion to [`findings/root-and-security/rescue-matrix.md`](../../findings/root-and-security/rescue-matrix.md).
Host-side, stdlib-only (pyusb optional, only `detect` uses it).

```bash
# 0) baseline + pre-flight (before any rw experiment)
python3 tools/rescue/n3_rescue.py detect
python3 tools/rescue/n3_rescue.py backup --all --snapshot-live \
    --out ~/goggles-backup/n3-$(date +%Y%m%d)       # full 26-target kit
python3 tools/rescue/n3_rescue.py rearm --yes      # needs root adb
python3 tools/rescue/n3_rescue.py verify --against ~/goggles-backup/n3-...

# cheat sheet
python3 tools/rescue/n3_rescue.py matrix
```

`backup --all --skip-mounted` takes the faster boot-critical kit (≈1.95 GiB)
without the four rw-mounted data partitions.

| Subcommand | Writes? | What it does |
|---|---|---|
| `detect` | no | USB enumeration + adb + DUML probes → state class + matched recipe |
| `backup` | **no** (read-only streams) | wraps `tools/safe-restore/safe_restore.py backup`; `--all` = every GPT partition + boot0/boot1, `--skip-mounted` = stable boot-critical kit, `--snapshot-live` = best-effort rw data snapshots |
| `rearm` | `/data/dji/*` + `/blackbox/system/sys_perf/*` only | push `assets/boot-adb.sh` + `assets/usb_adb.sh`, arm all 16 exact hook files (`--yes` required; quoted paths, no backslash escapes) and verify exact paths |
| `verify` | no | root adb, services, exact hook count, kill switch, backup freshness |
| `slot show` | no | A/B slot env keys via on-device `unrd` (`-i startup_counter`; binary-safe decode) |
| `slot switch` | env + EXT_CSD via `dji_services` | writes slot/counter keys and `mmc_utils bootpart enable` through the `19/31` RCE when open or the `sys_perf` shell otherwise, then verifies env readback and EXT_CSD `PARTITION_CONFIG` boot bits (`--yes` required; dry-run by default); both slots stay bootable/successful |
| `matrix` | no | the failure-mode table |

`slot switch` requires a root ADB session for the readback/verification and uses
`dji_services` for the writes because `su:s0` cannot flush `/dev/unrd` or open
`/dev/block/mmcblk0` under Enforcing. Host-only regression tests: `python3 -m
unittest discover -s tools/rescue -p 'test_*.py' -v`.

## Assets

- `assets/boot-adb.sh`, `assets/usb_adb.sh` — the v2 persistence scripts
  (archived 2026-11-30, restored from `opendji-archive/artifacts/permaroot/` after the
  repo cleanup; sha256s in the rescue-matrix doc). `boot-adb.sh` re-arms the hooks before
  every guard and is a no-op when `/data/dji/perma_off` exists.

## Relationship to other tools

- `tools/safe-restore/safe_restore.py` — the ONLY tool allowed to write `boot0/boot1/env`
  (9 gates); `n3_rescue.py backup` is a thin wrapper over its backup mode.
- `tools/safe-restore/rescue_die.py` — Sparrow2 die BootROM rescue (mode 9).
- `tools/duml/exp_blackbox_rce.py`, `tools/root/adb_enable.py`, `tools/root/n3_auto_root.sh`
  — the session-root entry chain (modes 1-2).

## Not included / out of scope

- No partition images, no DJI binaries, no keys (repo policy).
- This tool never flashes, never remounts, never writes `/system`, never touches rpmb.
