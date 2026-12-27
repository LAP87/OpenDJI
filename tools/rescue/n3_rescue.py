#!/usr/bin/env python3
"""n3_rescue.py — triage + recovery for DJI Goggles N3 (E3T zv300).

The point of this tool: make rw experiments safe. Every destructive
procedure below assumes you can still get back in; this tool checks that
assumption BEFORE you need it, and re-writes the re-entry hooks after.
Hook-based cold-boot re-entry is UNVERIFIED (the device side cannot be
checked from the host) — never rely on it as the only way back in.

Design follows tools/safe-restore/safe_restore.py:
  - runs on the HOST; talks to the goggles over adb (and pyusb for probing)
  - every state-changing subcommand is dry-run by default, gated behind --yes
  - read-only subcommands never write anything to the device

Subcommands
  detect    classify the unit state from USB enumeration + adb + DUML probes
            (read-only; prints the matched rescue recipe)
  backup    pre-flight partition backup — wraps tools/safe-restore/safe_restore.py
            (read-only; refuses to describe rw work until a fresh critical
            backup exists)
  rearm     from a live ROOT adb session: (re)install /data/dji/boot-adb.sh +
            /data/dji/usb_adb.sh and write the 16 sys_perf hook files
            (writes to /data + /blackbox only; --yes required). Whether the
            device executes these hooks is UNVERIFIED — see verify.
  verify    post-recovery health check: root adb, dji services, hook file
            presence + known-inert name scan (never certifies hook
            execution), optional --against <backup-dir> comparison
  slot show read A/B slot state from the live device via unrd (read-only)
  matrix    print the failure-mode -> recovery matrix (offline)

Exit codes: 0 healthy/ok, 1 degraded (recipe printed), 2 unreachable.

Safety notes carried over from the findings:
  * NEVER write /dev/block/mmcblk0rpmb (write-once hardware).
  * /system is dm-verity (restart_on_corruption) — nothing here writes it.
  * boot0/boot1 + env are the brick vectors; only safe_restore.py touches
    them, behind its gates (G6/G7). This tool never writes them.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import shlex
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
ASSETS = Path(__file__).resolve().parent / "assets"

VID_DJI = 0x2CA3
PIDS = {
    0x0020: "goggles stock composition (DUML + mass storage)",
    0x0021: "goggles rooted/diagnostic (per zv900 recon)",
    0x1020: "Sparrow2 radio die (C5, healthy)",
    0x0040: "Sparrow2 BootROM (die rescue state)",
}
PID_LK = 0xD00D  # vendor 0x18D1 — radio-die LK fastboot

# 2ca3:0020 is shared across models — the model is in the DUML version
# string ("zv300/zv902/zv900 gl Ver.XX", per the 2026-12-10 bench sweeps).
MODELS = {"zv300": "Goggles N3", "zv902": "Goggles 3", "zv900": "Goggles 2"}
MODELS_ADB = {"ZV300": "Goggles N3", "ZV902": "Goggles 3", "ZV900": "Goggles 2"}

USBADB = "rndis,mass_storage,bulk,acm,adb"
HOOK_BASE = "/blackbox/system/sys_perf"
HOOK_COUNT = 4  # per dir
HOOK_DIRS = ("0", "1", "2", "3")

CRITICAL_PARTS = [
    "boot0", "boot1", "env", "factory", "factory_raw", "cali", "cali_raw1",
    "cali_raw2", "meta_raw", "panic", "scp", "scp_2", "tos", "tos_2",
]


# ---------------------------------------------------------------- host utils

ADB_ENV = {k: v for k, v in __import__("os").environ.items()
           if not k.startswith(("LD_LIBRARY_PATH", "LD_PRELOAD"))}


def run(cmd: list[str], timeout: int = 30) -> tuple[int, str, str]:
    """(rc, stdout, stderr) — stderr is NEVER merged into stdout: adb helpers
    parse stdout only, and desktop-app environments pollute stderr."""
    try:
        # adb commands can return binary data (e.g. unrd int/binary items);
        # decode with replacement instead of crashing on invalid UTF-8.
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout,
                           env=ADB_ENV, encoding="utf-8", errors="replace")
        return p.returncode, p.stdout or "", p.stderr or ""
    except (subprocess.TimeoutExpired, FileNotFoundError) as exc:
        return 124, "", f"({type(exc).__name__}: {exc})"


def adb(*args: str, timeout: int = 30) -> tuple[int, str, str]:
    return run(["adb", *args], timeout=timeout)


def adb_shell(cmd: str, timeout: int = 30) -> tuple[int, str]:
    """adb shell — returns (rc, stdout); stderr kept separate."""
    rc, out, _err = adb("shell", cmd, timeout=timeout)
    return rc, out


def sha256_file(p: Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


# ------------------------------------------------------------------- detect

def usb_scan() -> tuple[list[str], dict]:
    """Enumerate DJI-relevant VID/PIDs; also list interface numbers of the
    goggles composition (the G3 'acm,adb' state exposes only 2-3)."""
    found: list[str] = []
    ifaces: dict[str, list[int]] = {}
    try:
        import usb.core  # type: ignore
        import usb.util  # type: ignore
    except ImportError:
        rc, out, _err = run(["lsusb"])
        for line in out.splitlines():
            if "2ca3:" in line or "18d1:d00d" in line:
                found.append(line.strip())
        return found, ifaces
    for vid, pid in [(VID_DJI, p) for p in PIDS] + [(0x18D1, PID_LK)]:
        try:
            devs = list(usb.core.find(find_all=True, idVendor=vid, idProduct=pid) or [])
        except Exception:
            continue
        for dev in devs:
            found.append(f"{vid:04x}:{pid:04x} {PIDS.get(pid, 'LK fastboot')}")
            if pid == 0x0020:
                try:
                    cfg = dev.get_active_configuration()
                    ifaces[f"{vid:04x}:{pid:04x}"] = sorted(
                        i.bInterfaceNumber for i in cfg)
                except Exception:
                    pass
    return found, ifaces


def adb_state() -> dict:
    st: dict = {"adb": False, "root": False, "context": "", "props": {}}
    rc, out, _err = adb("get-state")
    if rc != 0 or "device" not in out:
        return st
    st["adb"] = True
    rc, out = adb_shell("id 2>/dev/null")
    if "uid=0" in out:
        st["root"] = True
        if "u:r:su:s0" in out:
            st["context"] = "u:r:su:s0"
        elif "dji_services" in out:
            st["context"] = "u:r:dji_services:s0"
    for prop in ("ro.build.version.incremental", "sys.usb.state",
                 "service.adb.root", "init.svc.adbd", "init.svc.dji_sys",
                 "ro.product.model"):
        _, out = adb_shell(f"getprop {prop}")
        st["props"][prop] = out.strip()
    return st


def duml_probe() -> dict:
    """Bounded read-only DUML probe: version query to camera (0xBC)."""
    out: dict = {"duml": False, "version": None, "model": None}
    try:
        sys.path.insert(0, str(REPO / "tools" / "duml"))
        from duml.client import DumlClient  # type: ignore
        from duml.transport import UsbTransport  # type: ignore
    except Exception:
        out["error"] = "pyusb/duml import failed (probe skipped)"
        return out
    try:
        t = UsbTransport.find()
        c = DumlClient(t)
        ver, _raw = c.get_version(0xBC, timeout=2.0)
        if ver.ok:
            out["duml"] = True
            out["version"] = ver.name or "(no name)"
            low = (ver.name or "").lower()
            out["model"] = next((MODELS[k] for k in MODELS if low.startswith(k)), None)
        elif ver.status != 0xFF:
            out["duml"] = True  # handler answered even without a name
        t.close()
    except Exception as exc:
        out["error"] = f"{type(exc).__name__}: {exc}"
    return out


def classify(usb: list[str], a: dict, d: dict) -> tuple[str, list[str]]:
    goggle = any("2ca3:0020" in s or "2ca3:0021" in s for s in usb)
    die = any("2ca3:1020" in s for s in usb)
    bootrom = any("2ca3:0040" in s for s in usb)
    lk = any("18d1:d00d" in s for s in usb)

    if not usb:
        return "NO-USB", [
            "Nothing enumerates: check cable/port and PC/OTG mode (Settings > About > OTG).",
            "If the unit has power but no USB: capture the UART console (/dev/ttyS1 stage) "
            "and see findings/root-and-security/rescue-matrix.md mode 10.",
        ]
    if bootrom or lk:
        return "RADIO-BOOTROM/LK", [
            "Radio die is in BootROM/LK recovery — the die is resolvable, the AP state is unknown.",
            "Continue: python3 tools/safe-restore/rescue_die.py  (BootROM -> LK rescue verification).",
            "AP entry probes after the die settles: re-run detect.",
        ]
    if goggle and a["root"]:
        return "HEALTHY-ROOT", [
            "Root adb is up. Optionally (re)write the boot-hook files: "
            "python3 tools/rescue/n3_rescue.py rearm --yes — NOTE: cold-boot re-root "
            "via these hooks is UNVERIFIED, do not rely on it against lockout "
            "(keep a fresh backup).",
            "Then take a fresh critical backup: python3 tools/rescue/n3_rescue.py backup --out <dir>",
        ]
    if goggle and a["adb"] and d["duml"]:
        return "ADB-NO-ROOT + DUML", [
            "adb present but not root; DUML alive.",
            "N3 fw 0900: python3 tools/duml/exp_blackbox_rce.py --cmd 'foo;sh /data/dji/boot-adb.sh' --send --yes",
            "N3 fw 1000+: handler may still reply 0xe8/0x00 (probe with --probe first).",
            "G3 fw 1400: python3 tools/root/adb_enable.py --send --yes",
        ]
    if goggle and d["duml"]:
        return "DUML-ONLY (no adb)", [
            "Stock composition without adb — the documented session-root chain applies.",
            "Host auto-root: sudo tools/root/n3_auto_root.sh  (watches 2ca3:0020, fires the RCE).",
            "Manual: tools/duml/exp_blackbox_rce.py --probe first, then --cmd.",
        ]
    if goggle and a["adb"]:
        return "ADB-ONLY (DUML dead)", [
            "adb up but the DUML interface did not enumerate (composition mismatch).",
            "If root: sh /data/dji/usb_adb.sh force   (re-cycles the gadget, restores MI4).",
            "If not root: power-cycle the unit; if it persists, see rescue-matrix mode 3.",
        ]
    if goggle:
        return "GOGGLE-ENUM, NO-ADB, NO-DUML", [
            "Unit enumerates as 2ca3:0020 but neither adb nor DUML answered.",
            "Interfaces <=3: this looks like the G3 'acm,adb' composition WITHOUT a "
            "working adbd (documented: enabling adb on G3 drops MI04/DUML until the "
            "unit is power-cycled). N3 shows 8 interfaces in stock state.",
            "First: wait ~20 s and re-run detect (boot may not be finished).",
            "G3 fix: power-cycle the unit (the adb composition only persists while "
            "powered; stock composition returns unless /data/wifi_factory exists).",
            "N3 fix: power-cycle; if the composition still lacks MI04, see "
            "rescue-matrix mode 3 (needs root via another way in).",
        ]
    return "UNKNOWN-USB", [
        f"USB showed: {usb}",
        "See rescue-matrix.md for the full mode table.",
    ]


def cmd_detect(_args) -> int:
    usb, ifaces = usb_scan()
    a = adb_state()
    d = duml_probe()
    if a["adb"] and not d["model"]:
        model = a["props"].get("ro.product.model", "").upper()
        d["model"] = MODELS_ADB.get(model)
    state, recipe = classify(usb, a, d)
    model = d.get("model")
    print("== USB ==")
    for s in usb or ["(nothing DJI-relevant)"]:
        print("  ", s)
    for pid, nums in ifaces.items():
        print(f"   {pid} interfaces: {nums}"
              + ("  <- partial composition (adb/serial only, no DUML)"
                 if len(nums) <= 3 else ""))
    print("== ADB ==")
    print(f"   present={a['adb']} root={a['root']} context={a['context'] or '-'}")
    for k, v in a["props"].items():
        print(f"   {k}={v}")
    print("== DUML ==")
    print(f"   alive={d['duml']} version={d['version'] or '-'}"
          + (f"  model={model}" if model else "")
          + (f"  ({d.get('error')})" if d.get("error") else ""))
    if model and model != "Goggles N3":
        recipe.insert(0, f"Connected unit is a {model} — verify recipes against "
                         "findings/root-and-security/g3-root-and-comparison.md "
                         "(G3) before executing them.")
        # the N3 19/31 RCE is closed on G3 fw 1400 (whitelist) — swap in the
        # G3 session-root command, keep the generic lines after it
        if state.startswith("DUML-ONLY") or state.startswith("ADB-NO-ROOT"):
            recipe = [recipe[0],
                      "G3: python3 tools/root/adb_enable.py --send --yes "
                      "(scans 07/60..6f, success = USB disconnect + adb root)"] + recipe[1:]
    print(f"\nSTATE: {state}")
    print("RECIPE:")
    for line in recipe:
        print("  -", line)
    return 0 if state == "HEALTHY-ROOT" else 1


# ------------------------------------------------------------------- backup

def cmd_backup(args) -> int:
    outdir = Path(args.out).expanduser()
    outdir.mkdir(parents=True, exist_ok=True)
    sr = REPO / "tools" / "safe-restore" / "safe_restore.py"
    cmd = ["python3", str(sr), "backup", "--out", str(outdir)]
    if args.all_parts:
        cmd.append("--all")
    if args.full:
        cmd.append("--full")
    if args.with_data:
        cmd.append("--with-data")
    if args.skip_mounted:
        cmd.append("--skip-mounted")
    if args.snapshot_live:
        cmd.append("--snapshot-live")
    if args.resume:
        cmd.append("--resume")
    # A full 7.4 GiB kit is ~15 min at the N3's ~10 MiB/s USB read rate.
    rc, out, _err = run(cmd, timeout=7200)
    print(out)
    if rc == 0:
        man = outdir / "manifest.json"
        if man.exists():
            print(f"backup manifest: {man}")
    return rc


def backup_fresh(bdir: Path, max_age_h: float = 24.0) -> str | None:
    man = bdir / "manifest.json"
    if not man.exists():
        return None
    age_h = (time.time() - man.stat().st_mtime) / 3600.0
    if age_h > max_age_h:
        return f"stale ({age_h:.1f} h old)"
    return "ok"


# -------------------------------------------------------------------- rearm

def hook_filename(index: int) -> str:
    return (f"ktop.log.999990{index:02d};x=${{PATH:0:1}};"
            f"sh ${{x}}data${{x}}dji${{x}}boot-adb.sh")


def hook_paths() -> list[str]:
    return [f"{HOOK_BASE}/{d}/{hook_filename(i)}"
            for d in HOOK_DIRS for i in range(1, HOOK_COUNT + 1)]


def count_hooks() -> int:
    """Count exact perma-root hook paths (not unrelated ktop.log files)."""
    parts = [f"if [ -e {shlex.quote(path)} ]; then n=$((n+1)); fi"
             for path in hook_paths()]
    rc, out = adb_shell("n=0; " + "; ".join(parts) + '; echo "$n"')
    if rc != 0:
        return 0
    value = out.strip()
    return int(value) if value.isdigit() else 0


def classify_hook_name(name: str) -> str:
    """What can be determined OFFLINE about an on-device hook filename.

    "known-inert": the name contains a literal backslash-escaped separator
    (backslash + ';'). In an unquoted command line the backslash escapes the
    ';' so it cannot act as a command separator, and when the name itself is
    executed it stays a single word — inert under both plausible consumer
    call shapes. Anything else is "unverified": whether the on-device
    sys_perf_monitor executes the name depends on the device build/firmware,
    which cannot be checked from the host.

    Deliberately no "functional" verdict: an offline classifier of working
    hooks would be unverifiable and would double as an exploit-success
    oracle, so fail-closed reporting never counts a hook as armed.
    """
    if "\\;" in name:
        return "known-inert"
    return "unverified"


def list_hook_names() -> list[str]:
    """Read-only best-effort enumeration of ktop.log.* basenames in the
    sys_perf hook dirs (one `ls -1` per dir; empty on any failure)."""
    names: list[str] = []
    for d in HOOK_DIRS:
        rc, out = adb_shell(f"ls -1 {HOOK_BASE}/{d}/ktop.log.* 2>/dev/null")
        if rc != 0:
            continue
        for line in out.splitlines():
            line = line.strip()
            if line:
                names.append(line.rsplit("/", 1)[-1])
    return names


def report_hook_status(names: list[str], inert: list[str],
                       always_warn: bool = False) -> None:
    """Print an honest, read-only status of the sys_perf hook files.

    Presence is observable; execution by sys_perf_monitor is NOT verifiable
    from the host, so no file is ever reported as armed/functional.
    """
    print(f"hook files present: {len(names)} under {HOOK_BASE}/0..3 "
          "(presence only — execution UNVERIFIED)")
    if inert:
        print(f"WARNING: {len(inert)} hook file(s) carry a literal backslash-escaped "
              "separator and are known-inert (they can never execute):")
        for name in inert[:8]:
            print("   ", name)
        print("   cold-boot re-root is NOT armed via these files; they should be "
              "removed (they may also displace other entries)")
    if names or always_warn:
        print("WARNING: cold-boot re-root via sys_perf hook filenames is UNVERIFIED — "
              "execution cannot be confirmed from the host and depends on the device "
              "build/firmware; do not rely on it (only a physical power-cycle test "
              "on this unit can confirm it).")


def cmd_rearm(args) -> int:
    rc, out = adb_shell("id")
    if "uid=0" not in out:
        print("refusing: no root adb session (run detect first); rearm writes "
              "/data/dji + /blackbox/system/sys_perf hooks")
        return 2
    if not args.yes:
        print("DRY-RUN — would (add --yes to execute):")
        print("  push assets/boot-adb.sh -> /data/dji/boot-adb.sh (0755)")
        print("  push assets/usb_adb.sh  -> /data/dji/usb_adb.sh  (0755)")
        print(f"  write {len(HOOK_DIRS) * HOOK_COUNT} hook files in {HOOK_BASE}/0..3/ "
              "(names contain shell metacharacters)")
        print("  WARNING: cold-boot re-root via these hooks is UNVERIFIED — whether the")
        print("  device executes them cannot be confirmed from the host; do not rely on it")
        print("  verify: presence + known-inert name scan + /data/dji/perma.log tail")
        return 1

    pushed: list[str] = []
    for name in ("boot-adb.sh", "usb_adb.sh"):
        local = ASSETS / name
        if not local.exists():
            print(f"missing asset: {local}")
            return 2
        want = sha256_file(local)
        rc, out, _err = adb("push", str(local), f"/data/dji/{name}")
        if rc != 0:
            print(f"push failed: {out}")
            return 2
        adb_shell(f"chmod 755 /data/dji/{name}")
        pushed.append(name)
        # readback verify
        _, out = adb_shell(f"sha256sum /data/dji/{name}")
        got = out.split()[0] if out.split() else "?"
        mark = "ok" if got == want else f"MISMATCH got {got}"
        print(f"push {name}: {mark}")

    written = 0
    for path in hook_paths():
        # Quote the whole path: inside single quotes ';' and '$' are literal;
        # escaping ';' with a backslash would arm the wrong filename.
        # Creation logic unchanged — only the reporting around it changed.
        adb_shell(f"touch {shlex.quote(path)} 2>/dev/null")
        written += 1
    visible = count_hooks()
    print(f"hook files written: {written} attempted, {visible}/{len(hook_paths())} present "
          f"at the exact paths in {HOOK_BASE}/0..3")
    if visible < len(hook_paths()):
        print("WARNING: not all exact hook paths are present after touch")
    names = list_hook_names()
    report_hook_status(names, [n for n in names if classify_hook_name(n) == "known-inert"],
                       always_warn=True)

    _, out = adb_shell("tail -5 /data/dji/perma.log 2>/dev/null")
    if out.strip():
        print("perma.log tail:")
        for line in out.strip().splitlines():
            print("   ", line)
    print("rearm done — files written, but cold-boot re-root is NOT confirmed "
          "(kill switch: touch /data/dji/perma_off)")
    return 0


# ------------------------------------------------------------------- verify

def cmd_verify(args) -> int:
    problems: list[str] = []
    a = adb_state()
    if not a["adb"]:
        print("adb: NOT PRESENT")
        return 2
    if not a["root"]:
        problems.append("adb present but not root")
    for svc in ("dji_sys", "dji_glasses", "adbd"):
        _, out = adb_shell(f"getprop init.svc.{svc}")
        if out.strip() != "running":
            problems.append(f"init.svc.{svc}={out.strip() or '?'}")
    n_hooks = count_hooks()
    names = list_hook_names()
    inert = [n for n in names if classify_hook_name(n) == "known-inert"]
    report_hook_status(names, inert, always_warn=bool(names or n_hooks))
    if not names and n_hooks == 0:
        problems.append("no sys_perf hook files present (cold-boot re-root cannot be assumed)")
    else:
        print(f"exact rearm paths present: {n_hooks}/{len(hook_paths())}")
    if inert:
        problems.append(f"{len(inert)} known-inert hook file(s) present (literal "
                        "backslash-escaped separator; they can never execute) — "
                        "cold-boot re-root is NOT armed via them")
    _, out = adb_shell("ls /data/dji/perma_off 2>/dev/null")
    if out.strip():
        problems.append("kill switch present: /data/dji/perma_off")
    if args.against:
        res = backup_fresh(Path(args.against))
        print(f"backup {args.against}: {res or 'MISSING manifest.json'}")
        if res != "ok":
            problems.append(f"backup {args.against}: {res or 'missing'}")
    if problems:
        print("DEGRADED:")
        for p in problems:
            print("  -", p)
        return 1
    print("verify: OK (root adb, services running) — hook persistence UNVERIFIED, "
          "see warning above")
    return 0


# --------------------------------------------------------------------- slot

ENV_KEYS = [
    "boot.mode", "force_ota",
    "boot_partition1.slot", "boot_partition2.slot",
    "slot_1.status_active", "slot_1.status_bootable", "slot_1.status_successful",
    "slot_2.status_active", "slot_2.status_bootable", "slot_2.status_successful",
    "crash_counter", "wipe_counter", "bootrom_change_num", "slot_switched",
    "startup_counter", "lk_log_num",
]


def unrd(op: str, timeout: int = 20) -> tuple[int, str]:
    return adb_shell(f"unrd {op}", timeout=timeout)


# startup_counter is stored as int32; `unrd -g` (string) returns raw bytes.
INT32_ENV_KEYS = {"startup_counter"}


def unrd_get(key: str) -> str:
    op = f"-i {key}" if key in INT32_ENV_KEYS else f"-g {key}"
    _, val = unrd(op)
    return val


def cmd_slot_show(_args) -> int:
    rc, out = adb_shell("which unrd")
    if not out.strip():
        print("unrd not on PATH (expected /system/bin/unrd on fw 0900/1000) — "
              "see findings/root-and-security/lk-boot-and-slot-fallback.md §4.3")
        return 2
    for key in ENV_KEYS:
        val = unrd_get(key)
        v = val.strip()
        if "get_length failed" in val or not v:
            v = "(absent)"
        print(f"{key:26s} = {v}")
    _, out = adb_shell("cat /proc/cmdline | tr ' ' '\\n' | grep -i slot")
    print("cmdline slot:", out.strip() or "(none)")
    rc, out = adb_shell("mmc_utils extcsd read /dev/block/mmcblk0 2>/dev/null "
                        "| grep -i 'part_config\\|boot partition'")
    print("EXT_CSD:", out.strip() or "(mmc_utils unavailable)")
    return 0


# slot -> default hw boot partition (the live bind table is identity;
# lk-boot-and-slot-fallback.md §2.2: boot_partition{1,2}.slot)
SLOT_HW = {"1": 1, "2": 2}
SLOT_RC_MARKER = "/data/dji/.n3_rescue_slot_rc"
SLOT_EXT_CSD = "/data/dji/.n3_rescue_extcsd.txt"


def _root_tool(name: str):
    root = str(REPO / "tools" / "root")
    if root not in sys.path:
        sys.path.insert(0, root)
    return __import__(name)


def _rce_probe(vp) -> bool:
    """True only when the N3 0900 19/31 handler answers a harmless `id`."""
    try:
        rc, out, _err = vp.rce_cmd("id", timeout=3)
    except Exception:
        return False
    return rc == 0 and out == "\x00"


def _rce_run_command(vp, cmd: str, timeout: int = 30) -> tuple[bool, str]:
    """Run cmd as dji_services through the RCE and wait for its exit marker."""
    adb_shell(f"rm -f {SLOT_RC_MARKER}")
    full = f"{cmd}; echo $? > {SLOT_RC_MARKER}"
    try:
        rc, out, err = vp.rce_cmd(full, timeout=timeout)
    except Exception as exc:  # noqa: BLE001
        adb_shell(f"rm -f {SLOT_RC_MARKER}")
        return False, str(exc)
    if rc != 0 or out in ("\xe0", "\xd7"):
        adb_shell(f"rm -f {SLOT_RC_MARKER}")
        return False, err or f"RCE rc={rc} reply={out!r}"
    deadline = time.time() + timeout
    while time.time() < deadline:
        _, val = adb_shell(f"cat {SLOT_RC_MARKER} 2>/dev/null")
        val = val.strip()
        if val:
            adb_shell(f"rm -f {SLOT_RC_MARKER}")
            return val == "0", f"exit={val}"
        time.sleep(0.2)
    adb_shell(f"rm -f {SLOT_RC_MARKER}")
    return False, "completion marker timeout"


def _sys_perf_run_commands(commands, optional=(), allow_lan: bool = False) -> None:
    sel = _root_tool("n3_selinux")
    try:
        sel.services_shell_start(transport="sys_perf", allow_lan=allow_lan)
    except SystemExit as exc:
        raise RuntimeError(f"cannot start dji_services sys_perf shell: {exc}") from exc
    try:
        for cmd in commands:
            rc, out = sel.services_shell_checked(cmd, idle=30)
            if rc != 0 and cmd not in optional:
                detail = out.strip() or f"exit code {rc}"
                raise RuntimeError(f"dji_services command failed: {cmd}: {detail}")
    finally:
        try:
            sel.services_shell_stop(transport="sys_perf")
        except Exception as exc:  # noqa: BLE001
            print(f"WARNING: cannot stop dji_services sys_perf shell: {exc}",
                  file=sys.stderr)


def run_services_commands(commands, optional=(), allow_lan: bool = False) -> str:
    """Run env/mmc_utils commands as dji_services (not su, which cannot write
    /dev/unrd/block devices under Enforcing). Uses RCE when available, else the
    sys_perf hook shell. The sys_perf fallback starts the all-interfaces root
    listener, so it needs allow_lan=True (--allow-lan on the CLI); without it
    the start is refused before anything is sent to the device."""
    vp = None
    try:
        vp = _root_tool("vendor_push")
    except Exception:
        vp = None
    if vp is not None and _rce_probe(vp):
        for cmd in commands:
            ok, detail = _rce_run_command(vp, cmd)
            if not ok and cmd not in optional:
                raise RuntimeError(f"dji_services RCE failed: {cmd}: {detail}")
        return "rce"
    _sys_perf_run_commands(commands, optional=optional, allow_lan=allow_lan)
    return "sys_perf"


def slot_switch_commands(slot: str) -> list[str]:
    commands = [
        "unrd -s boot.mode none",
        "unrd -s crash_counter 0",
        "unrd -s wipe_counter 0",
        "unrd -s bootrom_change_num 0",
        "unrd -d slot_switched",
    ]
    for s in ("1", "2"):
        act = 1 if s == slot else 0
        commands.extend([
            f"unrd -s slot_{s}.status_active {act}",
            f"unrd -s slot_{s}.status_bootable 1",
            f"unrd -s slot_{s}.status_successful 1",
        ])
    commands.append(
        f"mmc_utils bootpart enable {SLOT_HW[slot]} 1 /dev/block/mmcblk0")
    commands.append(
        f"(mmc_utils extcsd read /dev/block/mmcblk0 > {SLOT_EXT_CSD} 2>&1); "
        f"rc=$?; chmod 644 {SLOT_EXT_CSD}; (exit $rc)")
    return commands


def cmd_slot_switch(args) -> int:
    slot = args.slot
    commands = slot_switch_commands(slot)
    optional = ("unrd -d slot_switched",)
    if not args.yes:
        print(f"DRY-RUN — slot switch to {slot} would (add --yes):")
        print("  transport: dji_services (RCE 19/31 when open, else sys_perf shell; "
              "the sys_perf shell binds all interfaces and needs --allow-lan)")
        for cmd in commands:
            print("  " + cmd)
        print("  verify: unrd -g readback + EXT_CSD PARTITION_CONFIG boot-partition bits")
        print("  reboot")
        return 1
    rc, out = adb_shell("id")
    if "uid=0" not in out:
        print("refusing: needs root adb")
        return 2
    try:
        transport = run_services_commands(
            commands, optional=optional, allow_lan=getattr(args, "allow_lan", False))
    except RuntimeError as exc:
        print(f"slot switch failed: {exc}")
        return 2
    print(f"transport: {transport}")

    expected = {
        "boot.mode": "none",
        "crash_counter": "0",
        "wipe_counter": "0",
        "bootrom_change_num": "0",
        "slot_1.status_active": "1" if slot == "1" else "0",
        "slot_2.status_active": "1" if slot == "2" else "0",
        "slot_1.status_bootable": "1",
        "slot_2.status_bootable": "1",
        "slot_1.status_successful": "1",
        "slot_2.status_successful": "1",
    }
    problems = []
    for key, want in expected.items():
        got = unrd_get(key).strip()
        print(f"readback {key} = {got or '(empty)'}")
        if got != want:
            problems.append(f"{key}: expected {want!r}, got {got!r}")
    sw = unrd_get("slot_switched")
    print(f"readback slot_switched = {sw.strip() or '(absent)'}")
    if sw.strip() and "get_length failed" not in sw.lower():
        problems.append(f"slot_switched still present: {sw.strip()!r}")

    rc, extcsd = adb_shell(f"cat {SLOT_EXT_CSD} 2>/dev/null")
    adb_shell(f"rm -f {SLOT_EXT_CSD}")
    m = re.search(r"PARTITION_CONFIG:\s*0x([0-9a-fA-F]+)", extcsd)
    if not m:
        problems.append("cannot parse EXT_CSD PARTITION_CONFIG from readback")
    else:
        part_conf = int(m.group(1), 16)
        boot_bits = (part_conf >> 3) & 0x7
        print(f"readback EXT_CSD PARTITION_CONFIG = 0x{part_conf:02x} "
              f"(boot partition bits={boot_bits})")
        if boot_bits != int(slot):
            problems.append(
                f"EXT_CSD boot partition bits {boot_bits}, expected {int(slot)}")
    if problems:
        print("FAILED readback:")
        for problem in problems:
            print("  -", problem)
        return 2
    print("state written and verified — reboot the unit to boot the selected slot")
    return 0


def cmd_recovery(args) -> int:
    """Arm env boot.mode=recovery + reboot into the embedded AOSP recovery
    (dji_update_engine; entry proven: dji_sys.c:11866-11868). Needs a signed
    package reachable via SD card / adb sideload once inside."""
    if not args.yes:
        print("DRY-RUN — would (add --yes):")
        print("  unrd -s boot.mode recovery")
        print("  reboot recovery")
        print("  then: adb sideload <package> or 'Apply update from SD card'")
        print("  NOTE: recovery reboots out unless boot.mode != none while it runs")
        return 1
    rc, out = adb_shell("id")
    if "uid=0" not in out:
        print("refusing: needs root adb")
        return 2
    unrd("-s boot.mode recovery")
    _, out = unrd("-g boot.mode")
    print(f"boot.mode = {out.strip()}")
    adb_shell("reboot recovery")
    print("rebooting into recovery — reconnect adb and run: adb sideload <pkg>")
    return 0


def cmd_lk_logs(_args) -> int:
    """Recover the LK's last boot logs from env (binary items lk_log_1..5) —
    no UART needed (lk-boot-and-slot-fallback.md §6)."""
    rc, out = unrd("-g lk_log_num")
    print(f"lk_log_num = {out.strip() or '?'}")
    for i in range(1, 6):
        rc, out = unrd(f"-l lk_log_{i}")
        length = out.strip()
        if not length or length == "0":
            continue
        print(f"lk_log_{i}: {length} bytes (binary item; pull with "
              f"'unrd -b lk_log_{i} > file' on-device or via save_lk_log.sh)")
    _, out = adb_shell("ls -l /blackbox/system/lk_log_*.log 2>/dev/null")
    if out.strip():
        print("reaped LK logs in /blackbox:")
        for line in out.strip().splitlines():
            print("   ", line)
    return 0


# ------------------------------------------------------------------- matrix

MATRIX = """\
MODE  SYMPTOM (host view)                       FIRST ACTION                              FALLBACK / NOTES
----  ----------------------------------------  ----------------------------------------  ---------------------------------
 1    Stock, ADB off, DUML alive (2ca3:0020)    exp_blackbox_rce.py (fw 0900) or          documented, proven chain
                                                adb_enable.py (G3 1400); n3_auto_root.sh
 2    Root lost after reboot                    host-assisted re-root needed              rearm --yes writes hook files, but
                                                (hook self-root UNVERIFIED,               self-root at boot is NOT confirmed;
                                                do not rely on it)                        kill switch /data/dji/perma_off
 3    ADB enabled, gadget stuck (no MI4)        sh /data/dji/usb_adb.sh force; replug     adb_enable.py re-scan; power-cycle
 4    UI dead, ADB/DUML alive                   adb: restart dji_glasses (setprop         NEVER stop dji_sys over USB
                                                dji.glasses_service 0/1)                  (documented teardown)
 5    Boot loop, one slot bad                   switch slot (unrd env keys + EXT_CSD)     ⚠️ pending lk-boot-fallback agent
                                                or restore inactive slot from backup      details; safe_restore G5/G6 gates
 6    Both slots bad                            safe_restore.py restore normal --write    requires intact boot0/boot1 + env;
                                                (--allow-active-slot)                     else mode 8
 7    One LK dead (boot0/boot1)                 EXT_CSD[179] boot-partition switch        ⚠️ pending agent; alternate LK
                                                                                          must be intact
 8    env corrupt (UNR0)                        dual-copy self-heal (highest generation   BOTH copies bad = brick vector;
                                                wins); unrd repair from live session      never write env without --allow-env
 9    Radio die dead (no 2ca3:1020)             BootROM brload rescue: rescue_die.py      proven; AP independent of die
10    No USB at all, unit powered               UART console (/dev/ttyS1 stage); charger  highest-severity; capture before
                                                state; see matrix doc                     any further action
"""


def cmd_matrix(_args) -> int:
    print(MATRIX)
    return 0


# --------------------------------------------------------------------- main

def main() -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = p.add_subparsers(dest="cmd", required=True)

    sub.add_parser("detect", help="classify unit state (read-only)")
    b = sub.add_parser("backup", help="pre-flight backup via safe_restore.py")
    b.add_argument("--out", required=True)
    b.add_argument("--full", action="store_true")
    b.add_argument("--with-data", action="store_true")
    b.add_argument("--all", dest="all_parts", action="store_true",
                   help="every partition incl. gpt + boot0/boot1 + data")
    b.add_argument("--skip-mounted", action="store_true",
                   help="stable boot-critical kit (skips rw-mounted data)")
    b.add_argument("--snapshot-live", action="store_true",
                   help="best-effort single-read snapshots for rw data")
    b.add_argument("--resume", action="store_true")
    r = sub.add_parser("rearm", help="re-arm boot hooks from root adb (--yes)")
    r.add_argument("--yes", action="store_true")
    v = sub.add_parser("verify", help="post-recovery health check")
    v.add_argument("--against", help="backup dir to freshness-check")
    s = sub.add_parser("slot", help="A/B slot state / switch")
    ssub = s.add_subparsers(dest="what", required=True)
    ssub.add_parser("show", help="read slot state (read-only)")
    sw = ssub.add_parser("switch", help="WRITE slot state (env keys + EXT_CSD)")
    sw.add_argument("--slot", required=True, choices=["1", "2"])
    sw.add_argument("--yes", action="store_true")
    sw.add_argument("--allow-lan", action="store_true",
                    help="accept the sys_perf fallback root shell listener binding "
                         "ALL interfaces at TCP 4444 (default: refuse — stock busybox "
                         "nc cannot bind loopback; unauthenticated uid-0 shell, on a "
                         "G3 with Wi-Fi enabled reachable from the WLAN)")
    rec = sub.add_parser("recovery", help="arm boot.mode=recovery + reboot into it")
    rec.add_argument("--yes", action="store_true")
    sub.add_parser("lk-logs", help="recover LK boot logs from env (read-only)")
    sub.add_parser("matrix", help="print the failure-mode matrix")

    args = p.parse_args()
    if args.cmd == "slot":
        return cmd_slot_switch(args) if args.what == "switch" else cmd_slot_show(args)
    return {"detect": cmd_detect, "backup": cmd_backup, "rearm": cmd_rearm,
            "verify": cmd_verify, "recovery": cmd_recovery, "lk-logs": cmd_lk_logs,
            "matrix": cmd_matrix}[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())
