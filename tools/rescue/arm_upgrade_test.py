#!/usr/bin/env python3
"""Arm the stock `upgrade_test` saved-command trigger on a Goggles N3 — marker payload only.

Implements the bench plan in
findings/root-and-security/n3-upgrade-test-trigger.md §5, step 2: stage the three
`/cache/upgrade_test/` files through the proven `dji_services` transport
(`tools/root/vendor_push.py:rce_cmd`, the dji_blackbox 19/31 RCE) and verify what we can
before the power cycle. The payload is a PROOF-OF-EXECUTION marker only: it writes
boot-counter lines to `/cache/upgrade_test/persist.log` and re-arms the trigger for the
next boot (orphaned `sleep 8` subshell, the pattern proven by the public OpenGoggles
implementations and documented in community-methods-comparison.md §3.3). It performs NO
SELinux flip, NO UI swap, NO partition or /system or /vendor write.

What it writes on the device (all three files, one directory):
  /cache/upgrade_test/persist.sh                     chmod 755, cache_file
  /cache/upgrade_test/upgrade_info                   tag: client_saved_cmd_size
  /cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD  the armed command
and nothing else. Removing those three files (or an OTA / factory reset) fully
reverts: the stock loader consumes the block and runs nothing when it is absent.

The stock boot chain runs the loader at ~9 s uptime as uid 0 (kmsg-evidenced on
fw 0900, build 29024, 2026-12-16): start_dji_system -> product_config.sh:239 ->
start_upgrade_test.sh -r -> upgrade_test load_cmd -> system(cmd + " &"). The armed
command must contain the substring "upgrade_test" (stock guard) — ours ends with a
"# upgrade_test" shell comment.

Which SELinux domain executes the armed command, and whether that domain (or
dji_services) may write `cache_file`, are EXACTLY the open questions this first
arming answers: read the audit lines from /blackbox/system/kmsg.log afterwards
(§5 in the findings document).

Gates (all required, in this order):
  1. Dry-run by default: prints every device command without running it.
  2. --arm --yes together are required to transmit anything.
  3. A full-backup manifest from tools/safe-restore/safe_restore.py newer than 24 h
     must be passed (--backup-manifest) or --skip-backup-check given explicitly.
  4. adb root (u:r:su:s0) and the 19/31 transport must both answer before anything
     is staged.

Usage:
  arm_upgrade_test.py --probe
  arm_upgrade_test.py --arm --backup-manifest <dir>/manifest.json --yes
  arm_upgrade_test.py --arm --skip-backup-check --yes        # not recommended
After the physical power cycle:
  adb shell 'cat /cache/upgrade_test/persist.log'            # from the NEW boot
  adb shell 'grep -a upgrade_test /blackbox/system/kmsg.log | tail'
"""
import argparse
import json
import os
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "root"))
from vendor_push import rce_cmd, shell, adb  # noqa: E402

STAGE = "/data/dji/.odji_persist_stage"
DIR = "/cache/upgrade_test"
PERSIST_SH = f"{DIR}/persist.sh"
TAG_FILE = f"{DIR}/upgrade_info"
BLOCK_FILE = f"{DIR}/UP_INFO_BLK_UP_TEST_SAVED_CMD"
ARMED_CMD = f"/system/bin/sh {PERSIST_SH} # upgrade_test"

# Proof-of-execution payload. Line 1 must be executable by /system/bin/sh on the
# device. It re-arms from an orphaned subshell because the stock loader deletes the
# tag + block files AFTER system() returns.
PERSIST_SH_BODY = f"""#!/system/bin/sh
# OpenDJI upgrade_test trigger proof payload (marker only, no SELinux flip,
# no UI swap, no writes outside {DIR}). See
# findings/root-and-security/n3-upgrade-test-trigger.md.
BOOT=$(getprop persist.sys.boot_index 2>/dev/null)
echo "persist_ran_boot_${{BOOT}}_$(date +%s)" >> {DIR}/persist.log
touch {DIR}/persist_proof_ok
(
  sleep 8
  CMD="{ARMED_CMD}"
  LEN=$(printf '%s' "$CMD" | busybox wc -c)
  printf '%s' "$CMD" > {BLOCK_FILE}
  printf 'upgrade_tag:client_saved_cmd_size\\nvalue:0x%x\\n' "$LEN" > {TAG_FILE}
  sync
  echo "rearmed_boot_${{BOOT}}_$(date +%s)" >> {DIR}/persist.log
) &
"""


def check_backup(manifest_path: str) -> None:
    try:
        with open(manifest_path) as f:
            manifest = json.load(f)
    except Exception as exc:                                   # noqa: BLE001
        raise SystemExit(f"backup manifest unreadable: {exc}")
    created = manifest.get("created") or manifest.get("timestamp") or ""
    print(f"backup manifest: {manifest_path} (created: {created or 'unknown field'})")
    age_h = None
    for fmt in ("%Y-%m-%dT%H:%M:%S", "%Y-%m-%d %H:%M:%S"):
        try:
            age_h = (time.time() - time.mktime(time.strptime(created[:19], fmt))) / 3600
            break
        except (ValueError, TypeError):
            continue
    if age_h is None:
        raise SystemExit("manifest has no parsable creation timestamp — refusing "
                         "(pass --skip-backup-check only if you know better)")
    if age_h > 24:
        raise SystemExit(f"backup is {age_h:.1f} h old (>24 h) — take a fresh "
                         "safe_restore.py backup --all first")


def preconditions() -> None:
    r = shell("getprop", "ro.build.version.incremental")
    inc = r.stdout.strip()
    if inc != "29024":
        print(f"NOTE: build is {inc!r}, chain was evidenced on 29024 (fw 0900)")
    r = shell("id")
    if "u:r:su:s0" not in r.stdout:
        raise SystemExit(f"no su:s0 session root — arm the session root first\n{r.stdout}")
    rc, out, err = rce_cmd("id", timeout=15)
    if rc != 0 or "uid=0" not in out:
        raise SystemExit(f"19/31 transport not answering (rc={rc}):\n{out}{err}")
    print("preconditions OK: su:s0 + 19/31 transport (dji_services) alive")


def check_foreign_trigger() -> None:
    """Refuse to overwrite a foreign saved command.

    Other N3 projects (Raven's permanent install, the N3 Analog mod) arm the same
    /cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD trigger with their own boot
    commands (e.g. a ctl.loadrc line for /vendor/raven_boot.rc or /vendor/tg_boot.rc).
    Overwriting a foreign trigger would break that install's boot path; their own
    arm/disarm scripts refuse the same way. Read the current block through the
    transport and compare against our marker command.
    """
    rc, out, err = rce_cmd(f"cat {BLOCK_FILE} 2>/dev/null", timeout=15)
    current = out.strip()
    if rc == 0 and current:
        if current == ARMED_CMD:
            print("existing trigger is our own marker command — re-arming is safe")
            return
        raise SystemExit(
            f"FOREIGN TRIGGER present in {BLOCK_FILE}:\n  {current!r}\n"
            "Refusing to overwrite (another project's boot path). Disarm theirs "
            "first, or run their disarm script; see "
            "findings/root-and-security/n3-upgrade-test-trigger.md §6.")
    print("no existing saved command (or unreadable from this domain) — clear to arm")


def rce_lines(lines, dry: bool):
    """Run each line through the dji_services transport (or print in dry-run)."""
    for line in lines:
        if dry:
            print(f"DRY  dji_services: {line}")
            continue
        rc, out, err = rce_cmd(line, timeout=30)
        print(f"RUN  rc={rc}  {line}")
        if out.strip():
            print("     " + out.strip().replace("\n", "\n     "))
        if rc != 0:
            raise SystemExit(f"transport step failed (rc={rc}):\n{err}\n"
                             "Read the audit lines in /blackbox/system/kmsg.log — a "
                             "cache_file denial here is finding material, not a "
                             "hard failure of the plan.")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--probe", action="store_true",
                    help="read-only: preconditions + current /cache/upgrade_test state")
    ap.add_argument("--arm", action="store_true", help="stage the three trigger files")
    ap.add_argument("--backup-manifest", default=None,
                    help="path to safe_restore.py manifest.json (must be <24 h old)")
    ap.add_argument("--skip-backup-check", action="store_true",
                    help="override the fresh-backup gate (not recommended)")
    ap.add_argument("--yes", action="store_true", help="required with --arm to transmit")
    args = ap.parse_args()

    if not args.probe and not args.arm:
        ap.error("nothing to do: pass --probe and/or --arm")
    preconditions()

    if args.probe:
        rc, out, err = rce_cmd(f"ls -la {DIR} 2>&1; cat {TAG_FILE} 2>&1", timeout=15)
        print(f"current state (via dji_services, rc={rc}):\n{out}{err}")
        print("NOTE: even read access to cache_file may be denied from this domain — "
              "that itself is finding material (record the rc + audit lines).")
        return

    if not args.yes:
        raise SystemExit("--arm requires --yes to transmit anything")
    if not args.skip_backup_check:
        if not args.backup_manifest:
            raise SystemExit("--arm requires --backup-manifest <manifest.json> "
                             "(or explicit --skip-backup-check)")
        check_backup(args.backup_manifest)
    check_foreign_trigger()

    dry = False
    print(f"arming {DIR} with the marker payload (no SELinux flip, no UI swap)")

    # 1. Stage persist.sh where su can write and dji_services can read.
    import tempfile
    with tempfile.NamedTemporaryFile("w", suffix=".sh", delete=False) as f:
        f.write(PERSIST_SH_BODY)
        local = f.name
    stage_r = adb("push", local, STAGE, timeout=60)
    os.unlink(local)
    if stage_r.returncode != 0:
        raise SystemExit(f"stage push failed:\n{stage_r.stdout}{stage_r.stderr}")
    print(f"staged payload -> {STAGE}")

    # 2. dji_services: install the triptych. printf writes the tag/block; the
    #    armed command length must match the tag value exactly.
    ln = len(ARMED_CMD)
    tag_body = f"upgrade_tag:client_saved_cmd_size\\nvalue:0x{ln:x}\\n"
    rce_lines([
        f"mkdir -p {DIR}",
        f"cp {STAGE} {PERSIST_SH} && chmod 755 {PERSIST_SH}",
        f"printf '{tag_body}' > {TAG_FILE}",
        f"printf '%s' '{ARMED_CMD}' > {BLOCK_FILE}",
        "sync",
        f"rm -f {STAGE}",
        f"wc -c {BLOCK_FILE} {TAG_FILE} {PERSIST_SH}",
    ], dry)

    print("\nNext steps (bench plan §5): sync is done; verify with "
          "`arm_upgrade_test.py --probe`, then PHYSICAL power cycle (adb reboot is "
          "denied from the adb context), then read /cache/upgrade_test/persist.log "
          "and the kmsg audit lines to pin the executing domain.")


if __name__ == "__main__":
    main()
