#!/usr/bin/env python3
"""odji_field.py — standalone field controller for DJI Goggles N3 / G3.

Runs on the host the goggles are plugged into (Orange Pi 5, laptop, phone with
Termux) so the volatile Sparrow2 stack and the UI mods can be started and driven
without a PC.

It is deliberately thin: it detects the goggles, calls the same scripts the
repository already ships (`tools/root/adb_enable.py`, `sdr/odji_analog_start.sh`,
`mods/host/odji_ctl.py`) and speaks the existing `analog.cmd` / `analog.status`
contract.  Nothing here needs a network service on the goggles.

    ./odji_field.py detect
    ./odji_field.py up                 # root if needed, bring up, start daemon
    ./odji_field.py up --skip-bringup  # radio already live
    ./odji_field.py status [--json]
    ./odji_field.py cmd "set-mode analog band A ch 4 freq 5785"
    ./odji_field.py mods list
    ./odji_field.py serve --host 0.0.0.0 --port 8080
    ./odji_field.py install-service

Environment: ADB (default "adb"), ODJI_ROUTE, ODJI_ANT, ODJI_TARGET.
"""

from __future__ import annotations

import argparse
import json
import os
import shlex
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SDR = ROOT / "sdr"
ADB = os.environ.get("ADB", "adb")
STATUS_PATH = "/data/local/tmp/odji/analog.status"
CMD_PATH = "/data/local/tmp/odji/analog.cmd"
ODJI_DIR = "/data/local/tmp/odji"

# 5.8 GHz analog plan.  Band letters match the daemon's BAND_FREQ table.
BANDS = {
    "A": [5865, 5845, 5825, 5805, 5785, 5765, 5745, 5725],
    "B": [5733, 5752, 5771, 5790, 5809, 5828, 5847, 5866],
    "E": [5705, 5685, 5665, 5645, 5885, 5905, 5925, 5945],
    "F": [5740, 5760, 5780, 5800, 5820, 5840, 5860, 5880],
    "R": [5658, 5695, 5732, 5769, 5806, 5843, 5880, 5917],
}
ANTENNAS = ["auto", "ant2", "ant3", "rx0", "rx1", "mimo", "div", "combine"]

_state_lock = threading.Lock()
_state = {"busy": None, "last": ""}


def run(argv, timeout=180, env=None):
    e = dict(os.environ)
    if env:
        e.update(env)
    return subprocess.run(argv, capture_output=True, text=True, timeout=timeout, env=e)


def adb(args, timeout=30, serial=None):
    cmd = [ADB]
    if serial:
        cmd += ["-s", serial]
    cmd += args
    return run(cmd, timeout=timeout)


def adb_serial():
    try:
        out = adb(["devices", "-l"], timeout=10).stdout
    except Exception:
        return None
    for line in out.splitlines()[1:]:
        line = line.strip()
        if not line or line.startswith("*"):
            continue
        parts = line.split()
        if len(parts) >= 2 and parts[1] == "device":
            return parts[0]
    return None


def usb_devices():
    base = Path("/sys/bus/usb/devices")
    found = []
    if not base.is_dir():
        return found
    for d in base.iterdir():
        try:
            vid = (d / "idVendor").read_text().strip()
        except OSError:
            continue
        if vid != "2ca3":
            continue
        def rd(name):
            try:
                return (d / name).read_text().strip()
            except OSError:
                return ""
        found.append({
            "node": d.name,
            "vendor": vid,
            "product": rd("idProduct"),
            "name": rd("product"),
            "serial": rd("serial"),
            "speed": rd("speed"),
        })
    return found


def goggle_target(serial=None):
    r = adb(["shell", "getprop", "ro.product.device"], serial=serial, timeout=10)
    dev = r.stdout.strip()
    return "g3" if "zv902" in dev else "n3"


def ensure_adb(auto_root=True, serial=None):
    s = serial or adb_serial()
    if s:
        return s
    if not auto_root:
        raise SystemExit("no adb device; pass --no-root or enable ADB first")
    script = ROOT / "tools" / "root" / "adb_enable.py"
    if not script.is_file():
        raise SystemExit(f"missing {script}; cannot enable ADB automatically")
    print("[field] enabling ADB (session root) ...")
    r = run([sys.executable, str(script), "--send", "--yes"], timeout=120)
    if r.returncode != 0:
        sys.stderr.write(r.stdout + r.stderr)
    for _ in range(30):
        time.sleep(1)
        s = adb_serial()
        if s:
            return s
    raise SystemExit("goggles did not enumerate as an adb device")


def launcher(*args, env=None, timeout=300):
    script = SDR / "odji_analog_start.sh"
    r = run(["bash", str(script), *args], timeout=timeout, env=env)
    sys.stdout.write(r.stdout)
    if r.returncode != 0:
        sys.stderr.write(r.stderr)
    return r.returncode


def parse_status(text):
    out = {}
    for line in text.splitlines():
        if "=" in line:
            k, v = line.split("=", 1)
            out[k.strip()] = v.strip()
    return out


def status(serial=None):
    s = serial or adb_serial()
    if not s:
        return {"error": "no adb device"}
    r = adb(["shell", "cat", STATUS_PATH], serial=s, timeout=15)
    if r.returncode != 0:
        return {"error": (r.stderr or r.stdout).strip() or "status unreadable"}
    return parse_status(r.stdout)


def send_cmd(line, serial=None):
    s = serial or adb_serial()
    if not s:
        raise SystemExit("no adb device")
    line = line.strip()
    if not line or "\n" in line:
        raise SystemExit("one command per call")
    sh = f"printf '%s\\n' {shlex.quote(line)} >> {CMD_PATH}"
    r = adb(["shell", sh], serial=s, timeout=15)
    if r.returncode != 0:
        raise SystemExit((r.stderr or r.stdout).strip() or "command failed")
    return line


def set_mode(band, ch, freq=None, serial=None):
    f = freq or BANDS[band][ch - 1]
    return send_cmd(f"set-mode analog band {band} ch {ch} freq {f}", serial=serial)


def mods(args, serial=None):
    script = ROOT / "mods" / "host" / "odji_ctl.py"
    cmd = [sys.executable, str(script), *args]
    if serial:
        cmd += ["--serial", serial]
    return run(cmd, timeout=180)


def cmd_up(args):
    serial = ensure_adb(auto_root=not args.no_root, serial=args.serial)
    target = os.environ.get("ODJI_TARGET") or goggle_target(serial)
    env = {
        "ODJI_ROUTE": args.route,
        "ODJI_ANT": args.ant,
        "ODJI_TARGET": target,
    }
    if args.no_scan:
        env["SKIP_SCAN"] = "1"
    largs = ["--skip-bringup"] if args.skip_bringup else []
    print(f"[field] target={target} route={args.route} ant={args.ant}")
    return launcher(*largs, env=env)


def cmd_down(args):
    return launcher("--stop")


def cmd_serve(args):
    handler = _make_handler(args)
    httpd = ThreadingHTTPServer((args.host, args.port), handler)
    print(f"[field] serving on http://{args.host}:{args.port}/")
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        pass
    return 0


def _make_handler(args):
    class H(BaseHTTPRequestHandler):
        server_version = "odji-field/1.0"

        def log_message(self, fmt, *a):
            sys.stderr.write("[http] " + (fmt % a) + "\n")

        def _json(self, obj, code=200):
            body = json.dumps(obj, indent=2).encode()
            self.send_response(code)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def _html(self, text, code=200):
            body = text.encode()
            self.send_response(code)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path.startswith("/api/status"):
                self._json(status(args.serial))
            elif self.path.startswith("/api/detect"):
                self._json({"usb": usb_devices(), "adb": adb_serial()})
            elif self.path.startswith("/api/state"):
                self._json(_state)
            else:
                self._html(PAGE.replace('%BANDS%', json.dumps(BANDS)).replace('%ANT%', json.dumps(ANTENNAS)))

        def do_POST(self):
            try:
                n = int(self.headers.get("Content-Length") or 0)
                body = json.loads(self.rfile.read(n) or b"{}")
            except Exception:
                self._json({"error": "bad json"}, 400)
                return
            if self.path.startswith("/api/cmd"):
                try:
                    line = send_cmd(body.get("line", ""), serial=args.serial)
                    self._json({"ok": True, "sent": line})
                except SystemExit as e:
                    self._json({"ok": False, "error": str(e)}, 400)
            elif self.path.startswith("/api/mode"):
                try:
                    line = set_mode(body["band"], int(body["ch"]), serial=args.serial)
                    self._json({"ok": True, "sent": line})
                except SystemExit as e:
                    self._json({"ok": False, "error": str(e)}, 400)
                except Exception as e:
                    self._json({"ok": False, "error": str(e)}, 400)
            elif self.path.startswith("/api/up"):
                _spawn("up", lambda: cmd_up(argparse.Namespace(
                    serial=args.serial, no_root=True, route=args.route,
                    ant=args.ant, no_scan=True, skip_bringup=True)))
                self._json({"started": "up"})
            elif self.path.startswith("/api/down"):
                _spawn("down", lambda: cmd_down(None))
                self._json({"started": "down"})
            else:
                self._json({"error": "not found"}, 404)

    return H


def _spawn(name, fn):
    if _state["busy"]:
        return
    def work():
        with _state_lock:
            _state["busy"] = name
        try:
            fn()
            _state["last"] = f"{name} ok {time.strftime('%H:%M:%S')}"
        except Exception as e:  # noqa: BLE001
            _state["last"] = f"{name} failed: {e}"
        finally:
            _state["busy"] = None
    threading.Thread(target=work, daemon=True).start()


PAGE = """<!doctype html>
<html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ODJI field</title>
<style>
:root{color-scheme:dark}
body{margin:0;background:#0d1117;color:#e6edf3;font:16px/1.4 system-ui,sans-serif}
header{padding:14px 18px;background:#161b22;border-bottom:1px solid #30363d;font-weight:600}
main{padding:16px;max-width:720px;margin:auto}
.grid{display:grid;grid-template-columns:repeat(3,1fr);gap:10px;margin-bottom:16px}
.cell{background:#161b22;border:1px solid #30363d;border-radius:10px;padding:10px}
.k{font-size:12px;color:#8b949e}.v{font-size:20px;font-weight:600}
button{font-size:16px;padding:14px;border-radius:10px;border:1px solid #30363d;background:#21262d;color:#e6edf3;width:100%}
button:active{background:#30363d}
.row{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-bottom:10px}
.bands{display:grid;grid-template-columns:repeat(5,1fr);gap:6px;margin-bottom:10px}
select{font-size:16px;padding:12px;border-radius:10px;background:#21262d;color:#e6edf3;border:1px solid #30363d;width:100%}
#log{font-size:13px;color:#8b949e;min-height:20px}
</style></head><body>
<header>ODJI field controller</header>
<main>
<div class="grid">
<div class="cell"><div class="k">link</div><div class="v" id="link">-</div></div>
<div class="cell"><div class="k">signal</div><div class="v" id="sig">-</div></div>
<div class="cell"><div class="k">video</div><div class="v" id="cvbs">-</div></div>
<div class="cell"><div class="k">route</div><div class="v" id="route">-</div></div>
<div class="cell"><div class="k">antenna</div><div class="v" id="ant">-</div></div>
<div class="cell"><div class="k">stall</div><div class="v" id="stall">-</div></div>
</div>
<div class="bands">
<select id="band"></select><select id="ch"></select>
</div>
<div class="row">
<button onclick="mode('analog')">ANALOG</button>
<button onclick="mode('digital')">DIGITAL</button>
</div>
<div class="row">
<button onclick="cmd('search common')">SCAN</button>
<button onclick="cmd('capture')">CAPTURE</button>
</div>
<div class="row">
<button onclick="cmd('gate-scan 4 50 10')">GATE-SCAN</button>
<button onclick="cycleAnt()">ANTENNA</button>
</div>
<div id="log"></div>
</main>
<script>
const BANDS=%BANDS%, ANT=%ANT%;
let antIdx=0;
const bs=document.getElementById('band'), cs=document.getElementById('ch');
for(const b of Object.keys(BANDS)){const o=document.createElement('option');o.value=b;o.textContent='Band '+b;bs.appendChild(o);}
function fillCh(){cs.innerHTML='';BANDS[bs.value].forEach((f,i)=>{const o=document.createElement('option');o.value=i+1;o.textContent=(i+1)+' — '+f+' MHz';cs.appendChild(o);});}
bs.onchange=fillCh;fillCh();
async function post(p,body){const r=await fetch(p,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body||{})});const j=await r.json();document.getElementById('log').textContent=JSON.stringify(j);}
function cmd(line){post('/api/cmd',{line});}
function mode(kind){if(kind==='analog'){post('/api/mode',{band:bs.value,ch:cs.value});}else{cmd('set-mode digital');}}
function cycleAnt(){antIdx=(antIdx+1)%ANT.length;cmd('set-antenna '+ANT[antIdx]);}
async function poll(){try{const r=await fetch('/api/status');const s=await r.json();
document.getElementById('link').textContent=s.link??'-';
document.getElementById('sig').textContent=(s.signal_db??'-')+' dBm';
document.getElementById('cvbs').textContent=s.cvbs==='1'?'yes':'no';
document.getElementById('route').textContent=s.route??'-';
document.getElementById('ant').textContent=s.ant_mode??'-';
document.getElementById('stall').textContent=s.stall??'-';}catch(e){}}
setInterval(poll,2000);poll();
</script></body></html>
"""


def cmd_install_service(args):
    unit = f"""[Unit]
Description=ODJI field controller
After=network-online.target
Wants=network-online.target

[Service]
Type=simple
ExecStart={sys.executable} {Path(__file__).resolve()} serve --host 0.0.0.0 --port {args.port}
Restart=always
RestartSec=3
WorkingDirectory={ROOT}

[Install]
WantedBy=multi-user.target
"""
    path = Path("/etc/systemd/system/odji-field.service")
    try:
        path.write_text(unit)
    except PermissionError:
        print(unit)
        print(f"# write this to {path} as root, then: systemctl enable --now odji-field")
        return 1
    run(["systemctl", "daemon-reload"])
    run(["systemctl", "enable", "--now", "odji-field.service"])
    print(f"installed {path}")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description="ODJI field controller")
    ap.add_argument("--serial", default=None)
    sub = ap.add_subparsers(dest="cmd", required=True)

    sub.add_parser("detect", help="show USB/adb state")
    p = sub.add_parser("up", help="root if needed, bring up, start the daemon")
    p.add_argument("--skip-bringup", action="store_true")
    p.add_argument("--no-root", action="store_true")
    p.add_argument("--route", default=os.environ.get("ODJI_ROUTE", "host16"))
    p.add_argument("--ant", default=os.environ.get("ODJI_ANT", "ant3"))
    p.add_argument("--no-scan", action="store_true")
    sub.add_parser("down", help="stop the daemon and restore stock")
    p = sub.add_parser("status", help="print analog.status")
    p.add_argument("--json", action="store_true")
    p = sub.add_parser("cmd", help="append one line to analog.cmd")
    p.add_argument("line", nargs="+")
    p = sub.add_parser("mode", help="tune an analog channel")
    p.add_argument("band", choices=sorted(BANDS))
    p.add_argument("ch", type=int, choices=range(1, 9))
    p = sub.add_parser("mods", help="forward to mods/host/odji_ctl.py")
    p.add_argument("args", nargs=argparse.REMAINDER)
    p = sub.add_parser("serve", help="HTTP control page")
    p.add_argument("--host", default="0.0.0.0")
    p.add_argument("--port", type=int, default=8080)
    p.add_argument("--route", default=os.environ.get("ODJI_ROUTE", "host16"))
    p.add_argument("--ant", default=os.environ.get("ODJI_ANT", "ant3"))
    p = sub.add_parser("install-service", help="systemd unit for serve")
    p.add_argument("--port", type=int, default=8080)

    args = ap.parse_args(argv)

    if args.cmd == "detect":
        print(json.dumps({"usb": usb_devices(), "adb": adb_serial()}, indent=2))
        return 0
    if args.cmd == "up":
        return cmd_up(args)
    if args.cmd == "down":
        return cmd_down(args)
    if args.cmd == "status":
        s = status(args.serial)
        if args.json:
            print(json.dumps(s, indent=2))
        else:
            for k, v in s.items():
                print(f"{k}={v}")
        return 0 if "error" not in s else 1
    if args.cmd == "cmd":
        print(send_cmd(" ".join(args.line), serial=args.serial))
        return 0
    if args.cmd == "mode":
        print(set_mode(args.band, args.ch, serial=args.serial))
        return 0
    if args.cmd == "mods":
        r = mods(args.args, serial=args.serial)
        sys.stdout.write(r.stdout)
        sys.stderr.write(r.stderr)
        return r.returncode
    if args.cmd == "serve":
        return cmd_serve(args)
    if args.cmd == "install-service":
        return cmd_install_service(args)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
