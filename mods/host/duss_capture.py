#!/usr/bin/env python3
"""duss_capture.py — one-command DUSS-probe capture + parse (N3 / G3).

Stops the target process, starts it with the odji loader + mod_duss_probe.so,
waits for the 0x510003 link-state event, pulls duss-0x510003.bin, parses it
with duss_link_table.py, and restores the stock process in a finally block.

Layouts:
  N3 (fw 0900): loader /vendor/libodji_loader.so, probe /vendor/mod_duss-probe.so,
                state /data/local/tmp/odji, target dji_sys via
                preload.dji_sys.list + enabled marker.
  G3 1400/1600: loader+probe staged flat in /data/local/odji (system_data_file).
                Stock dji_sys/dji_glasses run in dji_services, which cannot
                map-exec system_data_file .so files; the audited injection path
                is the root-su dji_glasses UI session. The capture copies
                loader+probe into an isolated /data/local/odji/duss-probe-run
                tree (own state/mods/enabled marker), launches dji_glasses with
                the loader+probe in LD_PRELOAD, and removes the run tree in
                finally. Stock dji_sys is not touched.

Safety: the default is --plan (print the steps, change nothing). Executing
requires --run --yes. Device selection never guesses: use --serial/--transport/
--usb-port/--product or attach exactly one device. dji_sys is the shutdown
orchestrator; do this with the device running and the owner present.

G2 (e3t_zv900) status: STATICALLY BLOCKED for this launcher. libduml_frwk.so
exports the symbols and the 20-byte header matches, but G2 dji_sys is an init
service (system/etc/init/dji_system.rc, property dji.system_service) and no
in-domain LD_PRELOAD/restart path is verified; root su:s0 also has no access
to shell_data_file (/data/local/tmp). --run refuses when it detects zv900.

Examples:
  python3 mods/host/duss_capture.py --plan
  python3 mods/host/duss_capture.py --plan --model g3
  python3 mods/host/duss_capture.py --run --yes --serial G3SDADB
  python3 mods/host/duss_capture.py --parse-only /tmp/duss-0x510003.bin
  python3 mods/host/duss_capture.py --self-test

MIT, original code.
"""
from __future__ import annotations

import argparse
import base64
import os
import shlex
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tools", "common"))
import adb_select  # noqa: E402

PARSER = os.path.join(HERE, "duss_link_table.py")

LAYOUTS = {
    "n3": {
        "state": "/data/local/tmp/odji",
        "mods_dir": "/vendor",
        "loader": "/vendor/libodji_loader.so",
        "probe": "/vendor/mod_duss-probe.so",
        "default_target": "dji_sys",
    },
    "g3": {
        "state": "/data/local/odji",
        "mods_dir": "/data/local/odji",
        "loader": "/data/local/odji/libodji_loader.so",
        "probe": "/data/local/odji/mod_duss-probe.so",
        "default_target": "dji_glasses",
    },
}

# Per-target init trigger, binary and launch args. dji_sys is the N3 target;
# dji_glasses is the G3 root-su UI target.
TRIGGERS = {
    "dji_sys": {
        "prop": "dji.system_service",
        "bin": "/system/bin/dji_sys",
        "args": "",
    },
    "dji_glasses": {
        "prop": "dji.glasses_service",
        "bin": "/system/bin/dji_glasses",
        "args": "-g -f",
    },
}

G3_RUN_DIR = "/data/local/odji/duss-probe-run"


G2_REFUSAL = (
    "refusing --run on G2 (e3t_zv900): static duss-probe symbols and 20-byte "
    "header match, but dji_sys is init-spawned (system/etc/init/dji_system.rc) "
    "and has no verified in-domain LD_PRELOAD/restart path; root su:s0 also "
    "cannot access shell_data_file (/data/local/tmp). Live validation / a "
    "service-domain launch path is still required."
)


def _adb_base(prefix):
    return list(prefix or [os.environ.get("ODJI_ADB", "adb")])


def adb(prefix, *args, timeout=60, binary=False):
    cmd = _adb_base(prefix) + list(args)
    r = subprocess.run(cmd, capture_output=True, text=not binary,
                       timeout=timeout)
    return r.returncode, (r.stdout if binary else (r.stdout + r.stderr))


def shell(prefix, cmd, timeout=60):
    rc, out = adb(prefix, "shell", cmd, timeout=timeout)
    return out.strip()


def shell_checked(prefix, cmd, timeout=60):
    rc, out = adb(prefix, "shell", cmd, timeout=timeout)
    if rc != 0:
        raise SystemExit(f"remote command failed: {cmd}\n{out.strip()[:400]}")
    return out.strip()


def pull_file(prefix, remote, local, timeout=60):
    """Pull a device file, falling back to exec-out/base64 on SELinux or
    permissive-SD-OS adb quirks. Returns (ok, detail)."""
    os.makedirs(os.path.dirname(os.path.abspath(local)), exist_ok=True)
    rc, out = adb(prefix, "pull", remote, local, timeout=timeout)
    if rc == 0 and os.path.isfile(local):
        return True, out.strip()
    cmd = _adb_base(prefix) + ["exec-out", "cat", remote]
    r = subprocess.run(cmd, capture_output=True, timeout=timeout)
    if r.returncode == 0 and r.stdout:
        with open(local, "wb") as f:
            f.write(r.stdout)
        return True, "exec-out"
    rc2, b64 = adb(prefix, "shell", f"base64 {shlex.quote(remote)}",
                   timeout=timeout)
    if rc2 == 0 and b64.strip():
        try:
            data = base64.b64decode("".join(b64.split()))
        except Exception:  # noqa: BLE001
            data = b""
        if data:
            with open(local, "wb") as f:
                f.write(data)
            return True, "base64"
    return False, out + b64


def detect_profile(prefix):
    """Read-only model/build detection. Returns (model|None, dict)."""
    def prop(name):
        return shell(prefix, f"getprop {name} 2>/dev/null || true",
                     timeout=15).strip()

    product = prop("ro.product.device").lower()
    fingerprint = prop("ro.build.fingerprint").lower()
    incremental = prop("ro.build.version.incremental")
    model = prop("ro.product.model")
    is_g3 = "zv902" in product or "zv902" in fingerprint
    is_g2 = "zv900" in product or "zv900" in fingerprint
    is_n3 = "zv300" in product or "zv300" in fingerprint
    detected = ("g3" if is_g3 else ("g2" if is_g2 else
                ("n3" if is_n3 else None)))
    return detected, {
        "product": product,
        "fingerprint": fingerprint,
        "incremental": incremental,
        "model": model,
    }


def plan(model="n3", target=None):
    layout = LAYOUTS[model]
    target = target or layout["default_target"]
    if model == "g3" and target == "dji_sys":
        raise SystemExit(
            "refusing dji_sys on G3: stock dji_services cannot map-exec "
            "system_data_file mods, and relaunching the shutdown router in "
            "su:s0 is unsupported; use the root-su dji_glasses UI target")
    if target not in TRIGGERS:
        raise SystemExit(f"unknown target: {target}")
    trg = TRIGGERS[target]
    if model == "g3":
        run_mods = f"{G3_RUN_DIR}/mods"
        run_state = f"{G3_RUN_DIR}/state"
        loader = f"{run_mods}/libodji_loader.so"
        probe = f"{run_mods}/mod_duss-probe.so"
        log = f"{run_state}/duss-probe.log"
        binp = f"{run_state}/duss-0x510003.bin"
        return f"""DUSS capture plan (model={model} target={target})
  0. select device explicitly; detect e3t_zv902; root shell required
  1. verify staged {layout['loader']} + {layout['probe']}
  2. create isolated {G3_RUN_DIR} (copy loader+probe to {run_mods},
     enabled marker in {run_state}/enabled) — removed in finally
  3. setprop {trg['prop']} 0   (stop; stock dji_sys is NOT touched)
  4. killall -9 {target} (strays)
  5. LD_PRELOAD={loader}:{probe} ODJI_STATE_DIR={run_state}
     ODJI_MODS_DIR={run_mods} ODJI_DUSS_AUTOSTART=1
     setsid {trg['bin']} {trg['args']} &
  6. wait for {log} to show 'hooked' + '0x510003' (O4 link must be on for a
     meaningful table; the event itself is periodic; the isolated state also
     holds loader.log/ui.out)
  7. pull {binp} -> local, then duss_link_table.py --raw
  8. restore: killall -9 {target}; setprop {trg['prop']} 1; rm -rf {G3_RUN_DIR}

Stock dji_services cannot map-exec /data/local/odji mods, so G3 uses the
validated root-su dji_glasses session; run with --run --yes when ready."""
    log = f"{layout['state']}/duss-probe.log"
    binp = f"{layout['state']}/duss-0x510003.bin"
    return f"""DUSS capture plan (model={model} target={target})
  1. verify root; staged {layout['loader']} + {layout['probe']}
  2. verify {layout['state']}/preload.{target}.list contains
     mod_duss-probe.so and {layout['state']}/enabled/mod_duss-probe.so exists
  3. setprop {trg['prop']} 0   (stop)
  4. killall -9 {target} (strays)
  5. LD_PRELOAD={layout['loader']}:{layout['probe']} ODJI_STATE_DIR={layout['state']}
     ODJI_MODS_DIR={layout['mods_dir']} ODJI_DUSS_AUTOSTART=1
     setsid {trg['bin']} {trg['args']} &
  6. wait for {log} to show 'hooked' + '0x510003' (O4 link must be on for a
     meaningful table; the event itself is periodic)
  7. pull {binp} -> local, then duss_link_table.py --raw
  8. restore: killall -9 {target}; setprop {trg['prop']} 1

This stops the system service briefly. Run with --run --yes when ready."""


def _verify(prefix, layout, model, target):
    idout = shell(prefix, "id; cat /proc/self/attr/current 2>/dev/null || true")
    if "uid=0" not in idout:
        raise SystemExit(f"root adb shell required: {idout!r}")
    missing = []
    for label, path in (("loader", layout["loader"]),
                        ("probe", layout["probe"])):
        out = shell(prefix,
                    f"test -f {shlex.quote(path)} && echo yes || echo no")
        if "yes" not in out:
            missing.append(f"{label} {path}")
    if missing:
        raise SystemExit(
            "missing on device: " + ", ".join(missing) +
            "\nstage first: install_mods.py --only duss-probe ...")
    if target == "dji_sys":
        listed = shell(
            prefix,
            f"cat {shlex.quote(layout['state'])}/preload.dji_sys.list "
            "2>/dev/null || true")
        if "mod_duss-probe.so" not in listed.split():
            raise SystemExit(
                "probe not in preload.dji_sys.list; enable it first: "
                "odji_ctl.py enable duss-probe --apply ...")
    if model == "n3":
        marker = shell(
            prefix,
            f"test -f {shlex.quote(layout['state'])}/enabled/"
            "mod_duss-probe.so && echo yes || echo no")
        if "yes" not in marker:
            raise SystemExit(
                "enabled marker missing; enable it first: "
                "odji_ctl.py enable duss-probe --apply ...")


def _wait_for_capture(prefix, log, timeout):
    deadline = time.monotonic() + timeout
    last = ""
    while time.monotonic() < deadline:
        last = shell(prefix, f"tail -20 {shlex.quote(log)} 2>/dev/null || true")
        if "hooked" in last and "0x510003" in last:
            return True, last
        time.sleep(1.0)
    return False, last


def _collect(prefix, evidence_dir, files):
    """Pull diagnostics/evidence files before cleanup."""
    if not evidence_dir:
        return
    os.makedirs(evidence_dir, exist_ok=True)
    for remote, name in files.items():
        pull_file(prefix, remote, os.path.join(evidence_dir, name))


def run(prefix, model="n3", target=None, timeout=25.0, evidence_dir=None):
    if model == "g2":
        raise SystemExit(G2_REFUSAL)
    layout = LAYOUTS[model]
    target = target or layout["default_target"]
    if model == "g3" and target == "dji_sys":
        raise SystemExit(
            "refusing dji_sys on G3: use dji_glasses (stock dji_services "
            "cannot map-exec /data/local/odji mods)")
    if target not in TRIGGERS:
        raise SystemExit(f"unknown target: {target}")
    trg = TRIGGERS[target]
    _verify(prefix, layout, model, target)

    if model == "g3":
        run_mods = f"{G3_RUN_DIR}/mods"
        run_state = f"{G3_RUN_DIR}/state"
        state_dir = run_state
        mods_dir = run_mods
        loader = f"{run_mods}/libodji_loader.so"
        probe_so = f"{run_mods}/mod_duss-probe.so"
        log = f"{run_state}/duss-probe.log"
        binp = f"{run_state}/duss-0x510003.bin"
        loader_log = f"{run_state}/loader.log"
        ui_out = f"{G3_RUN_DIR}/ui.out"
    else:
        run_mods = run_state = None
        state_dir = layout["state"]
        mods_dir = layout["mods_dir"]
        loader = layout["loader"]
        probe_so = layout["probe"]
        log = f"{state_dir}/duss-probe.log"
        binp = f"{state_dir}/duss-0x510003.bin"
        loader_log = f"{state_dir}/loader.log"
        ui_out = f"{state_dir}/{target}-duss.log"

    local_bin = os.path.join(tempfile.gettempdir(), "duss-0x510003.bin")
    ok = False
    try:
        if model == "g3":
            shell_checked(prefix, f"rm -rf {G3_RUN_DIR}")
            shell_checked(prefix, f"mkdir -p {run_mods} {run_state}/enabled")
            shell_checked(prefix, f"cp {shlex.quote(layout['loader'])} "
                                  f"{shlex.quote(loader)}")
            shell_checked(prefix, f"cp {shlex.quote(layout['probe'])} "
                                  f"{shlex.quote(probe_so)}")
            shell_checked(prefix,
                          f"touch {run_state}/enabled/mod_duss-probe.so")

        print(f"stopping {target} ({model}) ...")
        shell(prefix,
              f"setprop {trg['prop']} 0; sleep 1; killall -9 {target} "
              "2>/dev/null; sleep 1")
        shell(prefix, f"rm -f {shlex.quote(log)} {shlex.quote(binp)} "
                      f"{shlex.quote(ui_out)}")

        print(f"starting {target} with the loader + probe ...")
        env_cmd = (
            f"env ODJI_STATE_DIR={state_dir} ODJI_MODS_DIR={mods_dir} "
            f"LD_PRELOAD={loader}:{probe_so} ODJI_DUSS_AUTOSTART=1 "
            f"{trg['bin']} {trg['args']}".strip())
        start = (f"setsid /system/bin/sh -c 'exec {env_cmd}' "
                 f"> {shlex.quote(ui_out)} 2>&1 </dev/null &")
        shell_checked(prefix, start)

        ok, tail = _wait_for_capture(prefix, log, timeout)
        files = {log: "duss-probe.log", loader_log: "loader.log",
                 ui_out: "ui.out", binp: "duss-0x510003.bin"}
        if evidence_dir:
            _collect(prefix, evidence_dir, files)
        if not ok:
            print(f"no 0x510003 capture within {timeout:.0f}s. log tail:\n{tail}")
            return 1
        ok_pull, detail = pull_file(prefix, binp, local_bin)
        if not ok_pull:
            print(f"pull failed: {detail}")
            return 1
        print(f"pulled {local_bin}")
        subprocess.run([sys.executable, PARSER, "--raw", local_bin])
        return 0
    finally:
        print(f"restoring {target} ...")
        shell(prefix,
              f"killall -9 {target} 2>/dev/null; sleep 1; "
              f"setprop {trg['prop']} 1; sleep 2")
        if run_mods is not None:
            shell(prefix, f"rm -rf {G3_RUN_DIR}")
        else:
            shell(prefix, f"rm -f {shlex.quote(log)} {shlex.quote(binp)} "
                          f"{shlex.quote(ui_out)}")


def _self_test():
    global shell, adb, pull_file
    calls = []
    tmp = tempfile.mkdtemp(prefix="duss-capture-test-")
    evid = os.path.join(tmp, "evidence")

    def fake_shell(prefix, cmd, timeout=60):
        calls.append(("shell", cmd))
        if cmd.startswith("id"):
            return "uid=0(root) gid=0(root) context=u:r:su:s0"
        if cmd.startswith("test -f "):
            return "yes"
        if cmd.startswith("cat ") and "preload" in cmd:
            return "mod_duss-probe.so"
        if "tail " in cmd:
            return ("hooked duss_event_handle_one @ 1 tramp=2\n"
                    "recv 0x510003 from=0907/0000 len=8 payload[8]=aa ")
        return ""

    def fake_adb(prefix, *args, timeout=60, binary=False):
        calls.append(("adb", args))
        return 0, ""

    def fake_pull(prefix, remote, local, timeout=60):
        calls.append(("pull", remote))
        os.makedirs(os.path.dirname(local), exist_ok=True)
        with open(local, "wb") as f:
            f.write(b"\x00" * 20)
        return True, ""

    real_shell, real_adb, real_pull = shell, adb, pull_file
    real_run = subprocess.run
    shell, adb, pull_file = fake_shell, fake_adb, fake_pull
    subprocess.run = lambda *a, **k: type("R", (), {"returncode": 0})()
    try:
        p = plan()
        for want in ("setprop dji.system_service 0",
                     "setprop dji.system_service 1",
                     "preload.dji_sys.list", "duss_link_table.py",
                     "/vendor/mod_duss-probe.so"):
            assert want in p, (want, p)
        pg = plan("g3")
        for want in ("/data/local/odji/duss-probe-run",
                     "setprop dji.glasses_service 0",
                     "setprop dji.glasses_service 1",
                     "mod_duss-probe.so", "ODJI_DUSS_AUTOSTART=1",
                     "duss_link_table.py", "dji_glasses -g -f"):
            assert want in pg, (want, pg)
        assert "dji.system_service" not in pg, pg
        try:
            plan("g3", "dji_sys")
        except SystemExit as exc:
            assert "dji_glasses" in str(exc)
        else:
            raise AssertionError("G3 dji_sys plan must be refused")

        calls.clear()
        assert run(["adb"], model="n3", timeout=0.2, evidence_dir=evid) == 0
        joined = "\n".join(str(c) for c in calls)
        for want in ("setprop dji.system_service 0",
                     "setprop dji.system_service 1",
                     "LD_PRELOAD=/vendor/libodji_loader.so:"
                     "/vendor/mod_duss-probe.so",
                     "ODJI_STATE_DIR=/data/local/tmp/odji",
                     "ODJI_MODS_DIR=/vendor"):
            assert want in joined, (want, joined)

        calls.clear()
        assert run(["adb"], model="g3", timeout=0.2,
                   evidence_dir=evid) == 0
        joined = "\n".join(str(c) for c in calls)
        for want in ("setprop dji.glasses_service 0",
                     "setprop dji.glasses_service 1",
                     "cp /data/local/odji/libodji_loader.so",
                     "LD_PRELOAD=/data/local/odji/duss-probe-run/mods/"
                     "libodji_loader.so:/data/local/odji/duss-probe-run/mods/"
                     "mod_duss-probe.so",
                     "ODJI_STATE_DIR=/data/local/odji/duss-probe-run/state",
                     "ODJI_MODS_DIR=/data/local/odji/duss-probe-run/mods",
                     "dji_glasses -g -f",
                     "rm -rf /data/local/odji/duss-probe-run"):
            assert want in joined, (want, joined)
        assert "dji.system_service" not in joined, joined
        for name in ("duss-probe.log", "loader.log", "ui.out",
                     "duss-0x510003.bin"):
            assert os.path.isfile(os.path.join(evid, name)), name

        # G2 fail-closed: detection reports g2 and run refuses before any
        # service action; --run in main() returns 4 on the same refusal.
        def fake_g2_shell(prefix, cmd, timeout=60):
            calls.append(("shell", cmd))
            if "ro.product.device" in cmd:
                return "e3t_zv900"
            if "ro.build.fingerprint" in cmd:
                return "e3t/e3t_zv900/e3t_zv900:9/PD1A.180720.031/19109:userdebug/test-keys"
            if "ro.build.version.incremental" in cmd:
                return "19109"
            if "ro.product.model" in cmd:
                return "Goggles 2"
            return ""
        shell = fake_g2_shell
        det, prof = detect_profile(["adb"])
        assert det == "g2", (det, prof)
        calls.clear()
        try:
            run(["adb"], model="g2", timeout=0.2)
        except SystemExit as exc:
            assert "refusing --run on G2" in str(exc), str(exc)
        else:
            raise AssertionError("G2 run must be refused")
        joined = "\n".join(str(c) for c in calls)
        assert "setprop dji.system_service" not in joined, joined
        assert "killall" not in joined, joined
    finally:
        shell, adb, pull_file = real_shell, real_adb, real_pull
        subprocess.run = real_run
        import shutil
        shutil.rmtree(tmp, ignore_errors=True)
    print("duss_capture self-test: OK (N3 dji_sys + G3 dji_glasses plan/"
          "run/restore/cleanup + G2 fail-closed)")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--serial", default=None)
    ap.add_argument("--transport", default=None)
    ap.add_argument("--usb-port", default=None)
    ap.add_argument("--product", default=None,
                    help="product filter (g3/zv902, g2/zv900, n3/zv300)")
    ap.add_argument("--model", choices=("n3", "g3"), default=None,
                    help="device layout for --plan (auto-detected for --run)")
    ap.add_argument("--target", default=None,
                    help="dji_sys (N3) or dji_glasses (G3 root-su UI)")
    ap.add_argument("--timeout", type=float, default=25.0)
    ap.add_argument("--evidence-dir", default=None,
                    help="save device log/bin/ui.out evidence here before cleanup")
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--run", action="store_true")
    ap.add_argument("--yes", action="store_true")
    ap.add_argument("--parse-only", metavar="BIN")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()

    if a.self_test:
        return _self_test()
    if a.parse_only:
        return subprocess.call([sys.executable, PARSER, "--raw", a.parse_only])
    if a.run:
        if not a.yes:
            print("refusing: --run needs --yes (dji_sys is the shutdown "
                  "orchestrator). Use --plan to review.")
            return 2
        selectors = dict(serial=a.serial, transport=a.transport,
                         usb_port=a.usb_port, product=a.product)
        try:
            sel = adb_select.select_adb(
                [os.environ.get("ODJI_ADB", "adb")], **selectors)
        except adb_select.SelectionError as exc:
            print(f"device selection: {exc}", file=sys.stderr)
            return 3
        prefix = sel.prefix
        detected, profile = detect_profile(prefix)
        if detected == "g2":
            print(G2_REFUSAL, file=sys.stderr)
            return 4
        if detected is None:
            print("unsupported device: expected e3t_zv300 (N3), "
                  "e3t_zv900 (G2) or e3t_zv902 (G3); product="
                  f"{profile.get('product') or '?'}", file=sys.stderr)
            return 4
        if a.model and a.model != detected:
            print(f"refusing: --model {a.model} but device is {detected}",
                  file=sys.stderr)
            return 4
        hint = (sel.product or "").lower()
        if detected == "g3" and "zv300" in hint:
            print("refusing: product hint is N3 (zv300)", file=sys.stderr)
            return 4
        if detected == "n3" and "zv902" in hint:
            print("refusing: product hint is G3 (zv902)", file=sys.stderr)
            return 4
        model = detected
        target = a.target or LAYOUTS[model]["default_target"]
        print(f"selected: {sel.describe()} model={model} "
              f"build={profile.get('incremental') or '?'} target={target}")
        try:
            return run(prefix, model=model, target=target, timeout=a.timeout,
                       evidence_dir=a.evidence_dir)
        except SystemExit as exc:
            print(str(exc), file=sys.stderr)
            return 4
    model = a.model or "n3"
    print(plan(model, a.target))
    return 0


if __name__ == "__main__":
    sys.exit(main())
