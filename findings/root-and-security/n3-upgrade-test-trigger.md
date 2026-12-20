# `upgrade_test` saved-command trigger — N3 perma-root vector, fully mapped

**Status:** chain LIVE-evidenced (kmsg from the running unit) + STATIC decomp verification;
arming not yet executed on device (needs a coordinated bench session with full backup +
gates) — see §5
**Date:** 2026-12-16 · **Firmware:** N3 `zv300` 01.00.0900 (build 29024); same mechanism on
G3 `zv902` fw 1400 (files compared in both rootfs trees) · **Community cross-check:**
[`community-methods-comparison.md`](community-methods-comparison.md) §3.3 (OpenGoggles uses
this as their ENTIRE root layer on G3; GogglesRoot-OpenDJI packages it).

This closes **open question #1** of the perma-root hunt
([`n3-permaroot-hunt.md`](n3-permaroot-hunt.md) §6): *"a file/property that a boot service
reads and that we can write in a writable partition"*. The file is
`/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD`; the boot service is stock.

---

## 1. The complete stock boot chain (all links verified)

```
init (PID 1)
└─ start_dji_system            (init service, root, /system/bin/start_dji_system.sh)
   ├─ source dji_e3t_platform_config.sh
   ├─ source product_config.sh
   └─ boot_config debug → product_debug_config()
      └─ start_upgrade_test.sh -r &          ← product_config.sh:239, backgrounded
         └─ upgrade_test load_cmd            ← /system/bin/upgrade_test, uid 0
            ├─ reads /cache/upgrade_test/upgrade_info      (tag: client_saved_cmd_size)
            ├─ reads /cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD
            ├─ DELETES tag + block            (one-shot, self-rearming is OUR job)
            ├─ guard: strstr(cmd, "upgrade_test") must match
            └─ system("<cmd> &")              ← root shell exec, every boot
```

Live evidence (N3, `/blackbox/system/kmsg.log`, this boot):

- `init: Parsing file /system/etc/init/upgrade_test.rc...` at 0.617 s.
- `start_dji_syste: set prefetch = 0` / `sys_perf cgroup: set limit ...` = start_dji_system.sh
  + product_config.sh running (9.14 s).
- `(start_upgrade_t) try to reload the upgrade test` at 9.163 s — the `-r` branch of
  `start_upgrade_test.sh` (`echo "try to reload the upgrade test" > /dev/kmsg`), i.e.
  `upgrade_test load_cmd &` fired. `Untracked pid 1783 exited with status 0` right after =
  clean no-op with no saved command present.

Source evidence (stock, unmodified, both units):

- `/system/etc/init/upgrade_test.rc` (identical on N3 0900 and G3 1400):
  `service upgrade_test /system/bin/start_upgrade_test.sh -e dji.upgrade_test_param`,
  `disabled`, `oneshot`, `class core`, `user root`, `group root`. No property trigger —
  it is started by `product_debug_config()` (and via `ctl.start` by any caller).
- `/system/bin/start_upgrade_test.sh`:
  - `-e` mode: `TEST_PARAM_FILE="/data/upgrade_test_param"` (env override
    `DJI_UPGRADE_TEST_PARAM_FILE`); if the file exists →
    `upgrade_test $(cat $TEST_PARAM_FILE)` — **arguments from a /data file executed as
    root at boot**. (File lives in system_data root — not writable from su:s0; the
    `/cache` saved-command path below is the practical one.)
  - `-r` mode: `upgrade_test load_cmd &` — the boot-time loader branch.
  - `-s` mode: tee logcat to `/blackbox/system/upgrade_test.log`.
- `/system/bin/product_config.sh:239`: `product_debug_config()` runs
  `start_upgrade_test.sh -r &` — called from `boot_config debug` in
  `/system/bin/start_dji_system.sh` (`source product_config.sh` at the top).
- `/system/bin/upgrade_test` (96 KB, decomp:
  `artifacts/zv300-0900/decomp-rest/upgrade_test.c`):
  - `load_saved_cmd()` @ 0x10d1a0: `upgrade_info_get_int_tag("client_saved_cmd_size")` →
    `upgrade_info_read_block("UP_TEST_SAVED_CMD")` → `upgrade_info_del_tag` +
    `upgrade_info_del_block` (consumed) → append `" &"` → `strstr(__s,"upgrade_test")` →
    `system(__s)`. The `strstr` guard is satisfied by the armed command itself ending in
    `# upgrade_test` (a shell comment) — it only vetoes commands that don't mention the
    tool, it does not constrain what the shell line does.
  - `save_cmd_for_reboot()` @ 0x10d0c0: the writer the factory tools use — same tag/block
    format (this is what the arming script replicates by hand).
  - Config defaults (`load_client_local_cfg` @ 0x10c820 + `dji.json` on G3):
    `upgrade_info_path=/cache/upgrade_test/`, result log `/blackbox/system/upgrade_test_result.log`,
    client domain `test`/role `diag`, upcenter `upgrade_service`/`sec_upgrade`.
  - Other subcommands (all root): `uptools setflags -f <flag> -v <value>`,
    `functest external_upgrade -f <package path> -b <base path>` (flashes a package from
    an arbitrary path), `functest compatible_upgrade`, `ab_both_upgrade`,
    `force_up_all_upgrade`, `config <domain> <role> <upcenter id>`.

## 2. The arming format (exactly three files, all in `/cache/upgrade_test/`)

Written by session root (via the `dji_services` escape if needed — see §4), then `sync`:

1. `persist.sh` — the payload script (our content, `chmod 755`).
2. `upgrade_info` — tag file:
   ```
   upgrade_tag:client_saved_cmd_size
   value:0x<len>
   ```
   (`<len>` = byte length of the armed command string.)
3. `UP_INFO_BLK_UP_TEST_SAVED_CMD` — the armed command, e.g.
   ```
   /system/bin/sh /cache/upgrade_test/persist.sh # upgrade_test
   ```

The **sh-prefix is required**: SELinux blocks EXEC of `cache_file`, but `/system/bin/sh`
lives on verity-protected `/system` and is allowed to read + interpret a `cache_file`.
The payload therefore never needs to be executable itself.

**Self-rearm:** the loader deletes both files AFTER `system()` returns. `persist.sh`
must re-write files 2+3 from an orphaned background subshell (`sleep 8; ...; sync`) so
it re-arms for the NEXT boot (pattern proven by OpenGoggles `app/persist.sh:17-27`).
Proof-log lines (`persist_ran_boot_<N>`, `rearmed_boot_<N>`) go to
`/cache/upgrade_test/persist.log` for boot verification.

## 3. What the payload gains on N3

- Runs as **uid 0 at every boot, ~9 s in**, in `upgrade_test`'s init-spawned domain
  (exact context still unmeasured — read it from the first AVC line when arming, or
  `cat /proc/$$/attr/current` from inside persist.sh once).
- Is **one file on `/cache`** (writable, not verity, survives reboot) — no /system or
  /vendor writes, no boot-image patching, no LK/env/OTP touch.
- **Wiped by OTA and factory reset** (like /cache generally) → inherently reversible:
  removing the three files or reflinking stock returns the unit to stock behavior.
  This is the anti-brick property that makes it acceptable per the rescue matrix.
- On N3 it complements (does not replace) the `sys_perf` hooks: sys_perf hooks live on
  `/blackbox/system/sys_perf/{0..4}` (compressor clears the ACTIVE dir per boot —
  rearm handles that), upgrade_test lives on `/cache` (survives the compressor, dies
  on OTA). Two independent re-root paths at boot = belt and braces for rw experiments.

## 4. Write-path to `/cache/upgrade_test/` on N3 (measured walls)

- `u:r:su:s0` (our adb root) got **AVC denied `getattr` on cache_file** for
  `/cache/upgrade_test/upgrade_info` in a previous session (kmsg.log audit lines,
  `permissive=0`) — even `ls` inside the dir is denied, so writing from su:s0 is out.
- Working transport (proven in rescue kit): the `dji_blackbox 19/31` RCE executing
  `busybox ...` as `u:r:dji_services:s0` — the same transport `safe_restore.py` uses
  for partition restores; `dji_services` reads/writes cache_file per the stock
  upgrade flow (the factory `save_cmd_for_reboot` writes exactly these files).
- To verify during the bench session: whether `dji_services` (or the `upgrade_test`
  domain itself) may `append`/`write` cache_file, and which domain
  `upgrade_test load_cmd` ends up in — both from the first arming attempt's audit lines.

## 5. Bench-session plan (when we arm it — after full backup, behind G-gates)

The arming is toolized: `tools/rescue/arm_upgrade_test.py` (dry-run default, marker
payload only, fresh-backup gate, `--arm --yes` to transmit; stages the three files via
the proven `dji_services` transport).

1. Full `safe_restore.py backup --all` kit + `n3_rescue.py detect` baseline (done 2026-12-12,
   re-verify fresh).
2. Stage the three files via the `dji_services` transport into `/cache/upgrade_test/`,
   payload = **harmless marker only** (echo boot counter into persist.log; no SELinux
   flip, no reboot logic) + the sleep-8 self-rearm.
3. `sync`, then physical power-cycle (adb reboot stays denied from adb context).
4. After boot: read `/cache/upgrade_test/persist.log` + first AVC lines for the domain
   + confirm loader ran (`kmsg.log` "try to reload the upgrade test" + pid exit).
5. Record domain + write-path answers here; only then decide whether to promote the
   marker payload to anything with write capability (per rescue-matrix gates).

## 6. Relationship to the rescue matrix

- **As perma-root:** the primary rw-experiment safety net (independent of /blackbox).
- **As rescue:** if services are broken but /cache is intact, the armed command runs at
  boot WITHOUT any host — the same property that makes it a persistence vector makes it
  a recovery vector (e.g. a persist.sh that rebuilds `/data/dji/boot-adb.sh` or resets
  a broken mod before the UI starts).
- **As risk:** any process with cache_file write can plant a boot-time root exec —
  treat unexpected files in `/cache/upgrade_test/` as compromise markers in the
  pre-owned-unit hygiene check (rescue-matrix §0 candidate addition).

## 7. External confirmations (2026-12-18, EXTERNAL — not our measurements)

Three independent projects now use this exact trigger, which confirms the primitive
beyond our own chain evidence. Sources: `raven-analog/raven` PR #86 (merged
2026-12-18) and `docs/N3-PORT.md` "Permanent N3 install"; `TamairNV/analog-n3`
`tools/root/n3_tg_probe.py`. All claims below are those projects' live results on
their own bench units (N3 `01.00.0900` / build `29024`), not ours.

- **Executing domain answered:** the stock loader runs the saved command as
  `u:r:start_dji_system:s0` at ~9 s uptime (matches our kmsg evidence: the loader is
  spawned by `start_dji_system`).
- **New init surface — `ctl.loadrc`:** `setprop ctl.loadrc /vendor/<name>.rc` makes
  init parse a flat `/vendor` rc file synchronously; both Raven (`/vendor/raven_boot.rc`)
  and the N3 Analog mod (`/vendor/tg_boot.rc`) chain their boot services off it. The
  armed command shape they use:
  `/system/bin/setprop ctl.loadrc /vendor/raven_boot.rc; /system/bin/setprop
  dji.raven.boot 1; : upgrade_test` (the trailing `: upgrade_test` satisfies the
  stock `strstr` guard). Their rc defines a oneshot init service that runs
  `/system/bin/dji_glasses` with `LD_PRELOAD=<flat /vendor bootstrap.so>`, which
  `execv`s a boot script in `u:r:dji_services:s0`.
- **Flat `/vendor` payload pattern:** executables/libs copied to
  `/vendor/<prefix>_<path with / -> _>` inherit `vendor_file`; `dji_services` can
  execute them (`execute_no_trans`) while `su:s0` cannot; no `/vendor` directory
  creation is possible under the stock policy, hence the flat prefix. `/vendor` is
  left read-only after install.
- **Interop rule both projects implement:** arm/disarm scripts read the current
  saved command first and REFUSE to overwrite a foreign trigger (Raven's
  `arm_cache.sh` exits 2 on a foreign command; live-tested against the N3 Analog
  mod's trigger). `tools/rescue/arm_upgrade_test.py` now implements the same guard
  (`check_foreign_trigger`).
- **Performance context (Raven, their bench):** four RXDFE chains live on N3 with
  their loader patch (stock clocks two — matches our antenna finding), 60 FPS
  sustained on native `VIDEO0`, and they use our quiet window
  `0x73340000..0x733bffff` (512 KiB).

Consequence for our bench plan: before arming, check whether the unit already
carries a foreign trigger (Raven/N3-Analog persistent installs may be present on
shared bench units) — the tool now refuses automatically. The `ctl.loadrc` surface
deserves its own RE pass (what else can an rc define; is the parse synchronous and
domain-fixed) — candidate follow-up, not yet started.
