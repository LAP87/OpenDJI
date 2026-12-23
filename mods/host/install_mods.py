#!/usr/bin/env python3
"""odji-mods host installer — pushes loader + mods to an ALREADY-ROOTED adb
device (Goggles 3 via toolya/adb_enable; Goggles N3 fw 0900 via E420Z chain,
findings/root-and-security/n3-root-and-persistence.md) and sets LD_PRELOAD for the UI process.

SAFETY:
  - --probe is READ-ONLY (device recon for the injection runbook).
  - DRY-RUN BY DEFAULT: without --yes --i-own-this-device it only prints the
    plan and touches nothing.
  - Refuses to run unless `adb shell id` reports uid 0 (root).
  - Writes only /vendor (flat files via vendor_push on N3), or
    /data/local/odji (system_data_file) on G3 1600/1400 via root shell
    base64 streaming when `adb push` is denied by SELinux; state/logs share
    that directory. Never /system, never partitions/OTP.
  - Own hardware only: --i-own-this-device is required and recorded in the
    on-device marker file.
  - Validates ELF64/AArch64 shared libraries offline before any adb command.
    Rejects executables and malformed files; mods must export odji_mod_entry.
    Build device libraries with `make docker` in mods/.

Device selection:
  N3, G2 and G3 can share the same adb serial. Pass --transport <id> (e.g.
  27 for G3, 34 for N3), --usb-port <bus-port>, --product g3|g2|n3, or a
  unique --serial. Without a selector the installer auto-selects only when
  exactly one ready device is attached; >1 is an error (never guesses).

G2:
  Paths follow the live G2 launcher (sdr/g2_analog_start.sh): loader
  /data/local/tmp/odji/libodji_loader.so, mods /data/local/tmp/odji/mods,
  state /data/local/tmp/odji. Static duss-probe compatibility is recorded in
  the manifest, but there is no verified service-domain launch path for
  dji_sys on G2; live install/launch is refused (fail closed) until verified.

G3 SELinux path:
  adbd cannot write system_data_file (/data/local/odji), while root su can
  write/map/execute there; su/dji_services cannot reach shell_data_file
  (/data/local/tmp). On G3 the installer defaults --dev-root and --dev-state
  to /data/local/odji and falls back to base64-over-`adb shell` for pushes.

Manifest filtering:
  Only mods listed in mods/manifest.toml whose `devices` include the detected
  model are planned/pushed (G3: 16 audited mods including opt-in duss-probe;
  N3: 25; G2 currently only duss-probe is listed statically and live execution
  is refused; directory mods such as g2-video0 and N3-only menu-inject/
  buzzer-mute/pc-display/wms-* are never pushed to G3). --only for an
  unsupported mod fails clearly.

Injection mechanics (see findings/mods-and-ui/mod-framework-and-bionic.md):
  - LD_PRELOAD list = libodji_loader.so + every interposing mod supported by
    the manifest for the detected model (preload type / INTERPOSING_MODS).
  - Preload paths are the SAME flat paths the loader discovers mods at
    (<dev-root>/mod_<name>.so); bionic dedupes dlopen by exact path.
  - Session injection: stop the UI service, relaunch its exact binary from
    the root shell with LD_PRELOAD and ODJI_STATE_DIR/ODJI_MODS_DIR.

Usage:
  python3 mods/host/install_mods.py --probe
  python3 mods/host/install_mods.py --transport 27 --product g3
  python3 mods/host/install_mods.py --yes --i-own-this-device --transport 27
  python3 mods/host/install_mods.py --only analog-menu --transport 27 \
      --yes --i-own-this-device --no-restart
"""
import argparse
import os
import subprocess
import sys
from datetime import datetime, timezone

# Note: adb push is tried first; G3 SELinux pushes fall back to base64 over
# `adb shell` via tools/common/adb_select.py.

from elf_validate import ElfValidationError, validate_library

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(REPO, "tools", "common"))
import adb_select  # noqa: E402

BUILD = os.path.join(REPO, "mods", "build")
# N3 defaults: flat files in /vendor root (dji_services writes via 19/31 RCE)
# and /data/local/tmp/odji state/logs.
DEV_ROOT = "/vendor"
DEV_STATE = "/data/local/tmp/odji"
# G3 1400/1600 defaults: system_data_file (su can write/map/execute; adbd
# cannot write it, so pushes stream base64 via `adb shell`).
G3_ROOT = "/data/local/odji"
G3_STATE = "/data/local/odji"
# G2 defaults follow sdr/g2_analog_start.sh: loader+state in /data/local/tmp/odji,
# mods in /data/local/tmp/odji/mods (shell_data_file; adbd push works, su:s0
# has no shell_data_file allow). Live execution is blocked below.
G2_STATE = "/data/local/tmp/odji"
G2_MODS = "/data/local/tmp/odji/mods"
G2_LOADER = "/data/local/tmp/odji/libodji_loader.so"
LOADER_DST = "/vendor/libodji_loader.so"
MODS_DIR = "/vendor"          # flat mod directory; ODJI_MODS_DIR points here
# Mods that interpose a host symbol must be in LD_PRELOAD, not merely
# dlopen()ed by the loader.
INTERPOSING_MODS = {"resource-redirect", "display-hook", "sounds",
                    "background", "input-guard", "clip-poll"}
VENDOR_PUSH = os.path.join(REPO, "tools", "root", "vendor_push.py")

WARN_TEMPLATE = """
*** WARNING ***
This installs a loader that runs INSIDE the goggles' main UI process via
LD_PRELOAD and restarts that process. A bug can freeze or crash-loop the UI.
Mitigations present: crash guard (5 unclean boots/120 s -> DISABLED) and a
file kill switch ({state}/DISABLED). Power-cycling the goggles always recovers
if nothing else does. Use only on hardware you own. You accept all risk.
"""


def set_roots(root, state, loader=None):
    global DEV_ROOT, DEV_STATE, LOADER_DST, MODS_DIR
    DEV_ROOT, DEV_STATE = root, state
    LOADER_DST = loader or f"{DEV_ROOT}/libodji_loader.so"
    MODS_DIR = DEV_ROOT


def _base(prefix):
    return list(prefix or ["adb"])


def adb_cmd(serial=None, transport=None, prefix=None):
    if prefix:
        return list(prefix)
    if transport:
        return ["adb", "-t", str(transport)]
    return ["adb"] + (["-s", serial] if serial else [])


def adb(*args, serial=None, transport=None, prefix=None, check=True, timeout=30):
    cmd = adb_cmd(serial, transport, prefix) + list(args)
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    if check and r.returncode != 0:
        raise SystemExit(f"adb failed ({' '.join(cmd)}):\n{r.stdout}{r.stderr}")
    return r


def shell_run(prefix, *args, check=True, timeout=60):
    cmd = _base(prefix) + ["shell", *args]
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    if check and r.returncode != 0:
        raise SystemExit(f"remote command failed: {args}\n{r.stdout}{r.stderr}")
    return r.stdout


def _only_set(only):
    out = set()
    for item in only or []:
        for part in str(item).split(","):
            part = part.strip()
            if part:
                out.add(part)
    return out


_MANIFEST_CACHE = None


def _load_manifest():
    global _MANIFEST_CACHE
    if _MANIFEST_CACHE is not None:
        return _MANIFEST_CACHE
    try:
        if os.path.dirname(os.path.abspath(__file__)) not in sys.path:
            sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        from odji_ctl import load_manifest
        _MANIFEST_CACHE = load_manifest(
            os.path.join(REPO, "mods", "manifest.toml"))
    except SystemExit:
        raise
    except Exception as exc:  # noqa: BLE001
        raise SystemExit(f"cannot load mods/manifest.toml: {exc}") from exc
    return _MANIFEST_CACHE


def _manifest_mods():
    """Map mod directory name -> manifest Mod entry."""
    m = _load_manifest()
    return {os.path.basename(entry.path.rstrip("/")): entry
            for entry in m.mods.values()}


def plan(build_dir, only=None, model=None):
    """(local src, device dst, note) items for the push + the LD_PRELOAD list.

    `only` limits mod descriptors/binaries to the named mod ids (the loader
    is still included; odji_ctl install <id> relies on this). `model` filters
    mods by mods/manifest.toml `devices` (None = all manifest-known mods, used
    for pre-device ELF validation). G2-only / unlisted directories such as
    g2-video0 are never planned."""
    only_set = _only_set(only)
    manifest_mods = _manifest_mods()
    items, preloads = [], []
    loader = os.path.join(build_dir, "libodji_loader.so")
    if os.path.exists(loader):
        items.append((loader, LOADER_DST, "loader"))
        preloads.append(LOADER_DST)
    mods_src = os.path.join(REPO, "mods", "mods")
    matched = set()
    for mod in sorted(os.listdir(mods_src)):
        d = os.path.join(mods_src, mod)
        if not os.path.isdir(d):
            continue
        entry = manifest_mods.get(mod)
        if entry is None:
            if only_set and mod in only_set:
                raise SystemExit(
                    f"mod {mod} is not in mods/manifest.toml (not installable "
                    "through odji-mods; e.g. g2-video0 is G2-only)")
            continue
        if only_set and mod not in only_set:
            continue
        if model is not None and model not in entry.devices:
            if only_set:
                raise SystemExit(
                    f"mod {mod} is not supported on {model} "
                    f"(manifest devices={entry.devices})")
            continue
        matched.add(mod)
        desc = os.path.join(d, "mod.json")
        if os.path.exists(desc):
            # mod.json is metadata only; it lives in state, not /vendor.
            items.append((desc, f"{DEV_STATE}/mod_{mod}.json", mod))
        so = os.path.join(build_dir, "mod_%s.so" % mod.replace("-", "_"))
        if os.path.exists(so):
            dst = f"{DEV_ROOT}/mod_{mod}.so"
            items.append((so, dst, mod))
            if entry.preload or mod in INTERPOSING_MODS:
                preloads.append(dst)
    if only_set:
        missing = sorted(only_set - matched)
        if missing:
            raise SystemExit(
                f"unknown --only mod id(s): {', '.join(missing)}")
    return items, preloads


def check_arch(items):
    for src, _, note in items:
        if not src.endswith(".so"):
            continue
        try:
            validate_library(src, require_entry=note != "loader")
        except (OSError, ElfValidationError) as error:
            raise SystemExit(f"refusing: {src}: {error}. "
                             "Build device libraries with `make docker` in mods/.") from error


def detect_profile(prefix):
    """Read-only model/build detection. Returns None if adb cannot answer."""
    try:
        def prop(name):
            r = adb("shell", f"getprop {name}", prefix=prefix, check=False,
                    timeout=10)
            return (r.stdout or "").strip()
        product = prop("ro.product.device").lower()
        fingerprint = prop("ro.build.fingerprint").lower()
        incremental = prop("ro.build.version.incremental")
        model = prop("ro.product.model")
        is_g3 = "zv902" in product or "zv902" in fingerprint
        is_g2 = "zv900" in product or "zv900" in fingerprint
        is_n3 = "zv300" in product or "zv300" in fingerprint
        if not (product or fingerprint or incremental or model):
            return None
        return {
            "product": product,
            "fingerprint": fingerprint,
            "incremental": incremental,
            "model": model,
            "is_g3": is_g3,
            "is_g2": is_g2,
            "is_n3": is_n3,
            "is_g3_1600": is_g3 and incremental == "38460",
        }
    except (SystemExit, OSError, subprocess.TimeoutExpired):
        return None


def probe(prefix, profile=None):
    """Read-only recon: how is the UI process started? Feeds the injection
    notes (findings/mods-and-ui/mod-framework-and-bionic.md)."""
    def sh(*a):
        r = adb("shell", *a, prefix=prefix, check=False)
        return (r.stdout + r.stderr).strip()

    print("== odji-mods probe (read-only) ==")
    print("build:   " + sh("getprop ro.build.fingerprint"))
    print("device:  " + sh("getprop ro.product.device"))
    print("id:      " + sh("id"))
    print("modded:  " + sh("ls -la /vendor /data/local/odji /data/local/tmp/odji 2>/dev/null"))
    pids = sh("pidof dji_glasses || ps -A | grep -iw dji_glasses")
    print("ui pids: " + pids)
    for pid in pids.split():
        if not pid.isdigit():
            continue
        print("-- pid " + pid)
        print("   exe:     " + sh("readlink /proc/%s/exe" % pid))
        status = sh("cat /proc/%s/status" % pid)
        ppid = next((line.split()[1] for line in status.splitlines()
                     if line.startswith("PPid:" )), "")
        print("   ppid:    " + ppid)
        print("   cmdline: " + sh("tr '\\0' ' ' < /proc/%s/cmdline" % pid))
        print("   context: " + sh("cat /proc/%s/attr/current 2>/dev/null" % pid))
        print("   preload: " + sh("tr '\\0' '\\n' < /proc/%s/environ 2>/dev/null"
                                    " | grep -i PRELOAD || true" % pid))

    print("init.svc (UI service name + state):")
    print(sh("getprop | grep -iE 'init\\.svc' | grep -iE 'glass|ui|gls' || true"))
    print("UI service definition in stock init rc (read-only look):")
    print(sh("grep -rn glasses /system/init /system/etc/init/*.rc 2>/dev/null | head -20 || true"))
    if profile:
        print("\nDetected profile: " + (
            "G3 1600 (defaults /data/local/odji, base64 shell push fallback)"
            if profile.get("is_g3_1600") else
            "G3 (defaults /data/local/odji)" if profile.get("is_g3") else
            "G2 (state /data/local/tmp/odji, mods /data/local/tmp/odji/mods; "
            "live dji_sys target launch blocked/unverified)"
            if profile.get("is_g2") else
            "N3 (defaults /vendor + /data/local/tmp/odji)"))
    print("\nInterpretation:")
    print("- exe + ppid 1 + an init.svc.<name> => init-spawned: session injection =")
    print("  stop <name>, then relaunch <exe> from the root shell with LD_PRELOAD")
    print("  (SELinux domain becomes u:r:su:s0 — bench-test; fallback: start <name>).")
    print("- ppid != 1 => a script spawns it; find that script (it may live under")
    print("  /vendor or /data and be writable within our write scope).")


def _resolve_model(profile, selection):
    """Map detected device properties / adb product hint -> n3 | g2 | g3."""
    if profile:
        if profile.get("is_g3"):
            return "g3"
        if profile.get("is_g2"):
            return "g2"
        if profile.get("is_n3"):
            return "n3"
    if selection is not None:
        p = (selection.product or "").lower()
        if "zv902" in p or p == "g3":
            return "g3"
        if "zv900" in p or p == "g2":
            return "g2"
        if "zv300" in p or p == "n3":
            return "n3"
    return None


def _make_prefix(args, allow_fallback=False):
    selectors = dict(serial=args.serial, transport=args.transport,
                     usb_port=args.usb_port, product=args.product)
    try:
        sel = adb_select.select_adb(["adb"], **selectors)
        return sel.prefix, sel
    except adb_select.SelectionError as exc:
        if allow_fallback and ("no adb device" in str(exc)
                               or "no adb devices" in str(exc)
                               or "adb not found" in str(exc)):
            print(f"warning: {exc}; using N3 defaults for dry-run",
                  file=sys.stderr)
            return ["adb"], None
        raise SystemExit(f"device selection: {exc}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build-dir", default=BUILD)
    ap.add_argument("--probe", action="store_true",
                    help="read-only device recon (implies dry run)")
    ap.add_argument("--yes", action="store_true",
                    help="actually push (still needs --i-own-this-device)")
    ap.add_argument("--i-own-this-device", action="store_true",
                    help="I own this device and accept all risk of modifying it")
    ap.add_argument("--no-restart", action="store_true",
                    help="push files but do not restart the UI process")
    ap.add_argument("--dev-root", default=None,
                    help="device dir for loader + mods (flat files); default: "
                         "/vendor on N3, /data/local/odji on G3")
    ap.add_argument("--dev-state", default=None,
                    help="device state dir (loader.log, kill switch); default: "
                         "/data/local/tmp/odji on N3, /data/local/odji on G3")
    ap.add_argument("--serial", default=None, help="adb -s SERIAL (unique only)")
    ap.add_argument("--transport", default=None,
                    help="adb -t TRANSPORT_ID (needed when several goggles "
                         "share the same adb serial, e.g. 27=G3, 34=N3)")
    ap.add_argument("--usb-port", default=None,
                    help="USB bus-port from `adb devices -l`, e.g. 3-2")
    ap.add_argument("--product", default=None,
                    help="product filter (g3/zv902, g2/zv900, n3/zv300)")
    ap.add_argument("--only", action="append", default=None, metavar="ID",
                    help="install only this mod id (repeatable/comma-separated); "
                         "the loader is still included")
    args = ap.parse_args()

    only = _only_set(args.only)
    if only:
        known = {d for d in os.listdir(os.path.join(REPO, "mods", "mods"))
                 if os.path.isdir(os.path.join(REPO, "mods", "mods", d))}
        unknown = sorted(only - known)
        if unknown:
            raise SystemExit(f"unknown --only mod id(s): {', '.join(unknown)}")

    # Validate host ELF artifacts BEFORE any adb/USB command (offline safety).
    probe_items, _ = plan(args.build_dir, only=only, model=None)
    if not probe_items:
        raise SystemExit(f"no build artifacts in {args.build_dir} — "
                         "run `make` (or `make docker`) in mods/ first")
    check_arch(probe_items)

    executing = bool(args.yes and args.i_own_this_device)
    prefix, selection = _make_prefix(
        args, allow_fallback=not (args.probe or executing))

    if args.probe:
        profile = detect_profile(prefix)
        print(f"selected: {selection.describe() if selection else 'adb'}")
        probe(prefix, profile)
        return 0

    profile = detect_profile(prefix)
    model = _resolve_model(profile, selection)
    if profile and model is None:
        raise SystemExit(
            "unsupported device: expected e3t_zv300 (N3), e3t_zv900 (G2) or "
            f"e3t_zv902 (G3); ro.product.device={profile.get('product') or '?'}")
    if model is None:
        if executing:
            raise SystemExit("could not detect a supported model "
                             "(N3/G2/G3) with root adb; refusing to push")
        model = "n3"  # offline dry-run with no device: legacy N3 defaults
    if model == "g3":
        default_root, default_state, default_loader = G3_ROOT, G3_STATE, None
    elif model == "g2":
        default_root, default_state, default_loader = G2_MODS, G2_STATE, G2_LOADER
    else:
        default_root, default_state, default_loader = DEV_ROOT, DEV_STATE, None
    dev_root = args.dev_root if args.dev_root is not None else default_root
    dev_state = args.dev_state if args.dev_state is not None else default_state
    dev_loader = default_loader
    if model == "g2" and args.dev_root is not None \
            and os.path.normpath(args.dev_root) != G2_MODS:
        dev_loader = None  # explicit custom root gets its own loader sibling
    set_roots(dev_root, dev_state, loader=dev_loader)
    print(WARN_TEMPLATE.format(state=DEV_STATE))
    if selection is not None:
        print(f"selected: {selection.describe()}")
    if profile:
        kind = ("G3 1600" if profile.get("is_g3_1600")
                else "G3" if profile.get("is_g3")
                else "G2" if profile.get("is_g2")
                else "N3" if profile.get("is_n3") else "unknown")
        print(f"profile:  {kind} build={profile.get('incremental') or '?'} "
              f"model={model} root={DEV_ROOT} state={DEV_STATE} "
              f"loader={LOADER_DST}")
    else:
        print(f"profile:  (no device detected in dry-run) model={model} "
              f"root={DEV_ROOT} state={DEV_STATE} loader={LOADER_DST}")

    try:
        items, preloads = plan(args.build_dir, only=only, model=model)
    except SystemExit as exc:
        raise SystemExit(str(exc))
    print("Plan:")
    for src, dst, note in items:
        print(f"  {src}  ->  {dst}   [{note}]")
    print("  LD_PRELOAD=" + " ".join(preloads))
    print("  then: mkdir -p %s; write marker; " % DEV_STATE
          + ("skip UI restart (--no-restart)" if args.no_restart else
             "stop UI service, relaunch binary with the LD_PRELOAD list"))

    if not executing:
        print("\nDRY RUN ONLY. Re-run with --yes --i-own-this-device to execute.")
        return 0

    if model == "g2":
        raise SystemExit(
            "refusing G2 live install/launch (fail closed): G2 staging paths "
            "are recorded (/data/local/tmp/odji, /data/local/tmp/odji/mods) "
            "and root ADB is verified, but there is no verified service-domain "
            "launch/preload path for dji_sys (duss-probe target); root su:s0 "
            "has no shell_data_file access. Manifest capability g2 remains "
            "false until a live G2 bench validates the target launch.")

    sel = adb_select.select_adb(["adb"], serial=args.serial,
                                transport=args.transport,
                                usb_port=args.usb_port, product=args.product)
    prefix = sel.prefix
    print(f"selected: {sel.describe()}")
    idout = adb("shell", "id", prefix=prefix).stdout
    if "uid=0" not in idout:
        raise SystemExit(f"refusing: adb shell is not root ({idout.strip()!r})")

    shell_run(prefix, "mkdir -p", DEV_STATE)
    for src, dst, note in items:
        print(f"pushing {note}: {src} -> {dst}")
        if dst.startswith("/vendor/"):
            if model == "g3":
                raise SystemExit(
                    "refusing /vendor write on G3: vendor_push 19/31 RCE is "
                    "closed and su cannot write vendor_file. Use "
                    "--dev-root /data/local/odji --dev-state /data/local/odji."
                )
            vp_args = [sys.executable, VENDOR_PUSH, "--push", src, dst,
                       "--yes", "--i-own-this-device"]
            for flag, val in (("--serial", args.serial),
                              ("--transport", args.transport),
                              ("--usb-port", args.usb_port),
                              ("--product", args.product)):
                if val:
                    vp_args += [flag, val]
            r = subprocess.run(vp_args, capture_output=True, text=True,
                               timeout=180)
            if r.returncode != 0:
                raise SystemExit(f"vendor_push failed for {src} -> {dst}:\n"
                                 f"{r.stdout}{r.stderr}")
            for line in r.stdout.strip().splitlines()[-3:]:
                if line.strip():
                    print(f"   {line}")
        else:
            mode = "0755" if dst.endswith(".so") else "0644"
            pr = adb_select.adb_push_file(prefix, src, dst, mode=mode,
                                          timeout=180)
            if not pr.ok:
                raise SystemExit(f"push failed for {src} -> {dst} "
                                 f"({pr.method}): {pr.stderr[:500]}")
            if pr.method != "push":
                print(f"   pushed via {pr.method} (SELinux-safe root shell)")
    # preload.list = the exact LD_PRELOAD list (flat paths), so
    # field_daemon.py / agent re-inject with the same list this run verified.
    wr = adb_select.adb_write_text(
        prefix, ":".join(preloads) + "\n", f"{DEV_STATE}/preload.list",
        mode="0644")
    if not wr.ok:
        raise SystemExit(f"cannot write {DEV_STATE}/preload.list: {wr.stderr}")
    stamp = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    wr = adb_select.adb_write_text(
        prefix,
        f"installed by odji-mods install_mods.py --i-own-this-device on {stamp}\n",
        f"{DEV_STATE}/INSTALLED.txt", mode="0644")
    if not wr.ok:
        raise SystemExit(f"cannot write {DEV_STATE}/INSTALLED.txt: {wr.stderr}")

    if not args.no_restart:
        svc = ""
        for line in shell_run(prefix, "getprop").splitlines():
            if "init.svc." in line and "glass" in line.lower() and "[running]" in line:
                svc = line.split("init.svc.")[1].split(":")[0].strip()
                break
        pid = shell_run(prefix, "pidof dji_glasses || true").strip()
        exe = ""
        if pid:
            exe = shell_run(prefix, f"readlink /proc/{pid}/exe || true").strip()
            shell_run(prefix, f"kill {pid} || true")
        if not exe:
            exe = "/system/bin/dji_glasses"
        print(f"relaunching {exe} with LD_PRELOAD={' '.join(preloads)} (session injection) ...")
        shell_run(
            prefix,
            "ODJI_STATE_DIR=" + DEV_STATE,
            "ODJI_MODS_DIR=" + MODS_DIR,
            "LD_PRELOAD=" + " ".join(preloads),
            f"nohup {exe} -g -f >/dev/null 2>&1 & sleep 1")
        print(shell_run(prefix, "sleep 2; ps -A 2>/dev/null | grep -i glasses || ps | grep -i glasses || true"))
        print("verify on-device: adb shell 'tail -20 %s/loader.log'" % DEV_STATE)
        print("if the UI did not come back: adb shell 'setprop ctl.start %s' "
              "(stock, no mods) or power-cycle" % (svc or "<service>"))
    print("done. kill switch: adb shell 'touch %s/DISABLED' + UI restart" % DEV_STATE)
    return 0


if __name__ == "__main__":
    sys.exit(main())
