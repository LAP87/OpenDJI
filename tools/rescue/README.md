# tools/rescue — triage & recovery for bricked goggles

Companion to [`findings/root-and-security/rescue-matrix.md`](../../findings/root-and-security/rescue-matrix.md).
Host-side, stdlib-only (pyusb optional, only `detect` uses it).

```bash
# 0) baseline + pre-flight (before any rw experiment)
python3 tools/rescue/n3_rescue.py detect --transport 34   # N3; G3 use 27/g3
python3 tools/rescue/n3_rescue.py backup --all --snapshot-live \
    --transport 34 --out ~/goggles-backup/n3-$(date +%Y%m%d) # full 26-target kit
python3 tools/rescue/n3_rescue.py rearm --yes            # N3 boot hook only
python3 tools/rescue/n3_rescue.py verify --against ~/goggles-backup/n3-...

# cheat sheet
python3 tools/rescue/n3_rescue.py matrix
```

When N3 and G3 are both attached (shared adb serial), pass
`--transport <id>`, `--usb-port`, `--product`, or a unique `--serial`; the
tool refuses to guess. G3 1400/1600 notes: session root via
`tools/root/adb_enable.py`; `backup` (read-only) is supported, while
`safe_restore` restore writes are refused under enforcing SELinux on G3
(block_device su read-only, `dji_services` no block_device rules, `19/31`
closed); `rearm` is N3 fw 0900 only. `rescue_die.py` defaults its G3
`die_probe` staging to `/data/local/odji/die_probe`.

`backup --all --skip-mounted` takes the faster boot-critical kit (≈1.95 GiB)
without the four rw-mounted data partitions.

| Subcommand | Writes? | What it does |
|---|---|---|
| `detect` | no | USB enumeration + adb + DUML probes → state class + matched recipe |
| `backup` | **no** (read-only streams) | wraps `tools/safe-restore/safe_restore.py backup`; `--all` = every GPT partition + boot0/boot1, `--skip-mounted` = stable boot-critical kit, `--snapshot-live` = best-effort rw data snapshots |
| `rearm` | `/data/dji/*` + `/blackbox/system/sys_perf/*` only | push `assets/boot-adb.sh` + `assets/usb_adb.sh`, arm all 16 hook files (`--yes` required) |
| `verify` | no | root adb, services, hook count, kill switch, backup freshness |
| `slot show` | no | A/B slot env keys via on-device `unrd` (⚠️ CLI surface pending live confirmation) |
| `matrix` | no | the failure-mode table |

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
