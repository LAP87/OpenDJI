#!/usr/bin/env python3
"""G2 / Pigeon live bench suite for the next charged session.

Runs only against an attached DJI Goggles 2 (`e3t_zv900`) and is strictly
receive-only: it starts/stops Pigeon AP0 sender/daemon processes, reads the
mailbox, captures the canvas shared memory, and optionally loads the prepared
unsigned Pigeon AP0 kernel module for `/dev/analog_iq` read tests.  It never
writes firmware, partitions, `/system`, `/vendor`, or enables RF transmit.

Subcommands:
  status   print G2/Pigeon/daemon/sender state
  gate     run one sender + canvas capture and report anomalies / rates
  matrix   A/B sender configs (chunk 200 baseline, chunk 600/budget 8/wakecont,
           continuous `cont` with the v38 hook image) with canvas + status + sender metrics
  agc      poll the RTA7 mailbox (pigeon_mb_poll) and classify WEAK/MID/SAT duty
  kmod     optional: push/insmod sdr/pigeon_kmod/pigeon_analog_dma.ko and run
           the /dev/analog_iq + /dev/analog_fm probe

Examples:
  sh sdr/build.sh
  python3 sdr/g2_live_suite.py --transport 75 status
  python3 sdr/g2_live_suite.py --transport 75 --sec 15 matrix
  python3 sdr/g2_live_suite.py --transport 75 gate
  python3 sdr/g2_live_suite.py --transport 75 agc
  python3 sdr/g2_live_suite.py --transport 75 kmod --kmod /path/to/pigeon_analog_dma.ko
"""
from __future__ import annotations

import argparse
import base64
import json
import os
import re
import shlex
import statistics
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SDR = ROOT / "sdr"
STAGE = "/data/local/tmp"
ODJI = STAGE + "/odji"
PIGEON_ADB_REMOTE = STAGE + "/pigeon_adb"
PIGEON_ADB_ALT = "/data/local/g2tmp/pigeon_adb"

CONFIGS: dict[str, list[str]] = {
    "baseline200": ["200", "wake"],
    "c600_b8_wc0": ["600", "wake", "budget=8", "wakecont=0"],
    "c600_b8_wc10": ["600", "wake", "budget=8", "wakecont=10"],
    "c600_b8_pace": ["600", "wake", "budget=8", "wakepace"],
    "cont_b8_wc0": ["cont", "wake", "budget=8", "wakecont=0"],
    "cont_b8_wc10": ["cont", "wake", "budget=8", "wakecont=10"],
    "cont_b8_pace": ["cont", "wake", "budget=8", "wakepace"],
    "kmod": ["kmod"],
}
DEFAULT_CONFIGS = ["baseline200", "c600_b8_wc10", "c600_b8_pace", "cont_b8_pace"]


def die(msg: str, rc: int = 2) -> None:
    print(f"ERROR: {msg}", file=sys.stderr)
    raise SystemExit(rc)


def run(cmd: list[str], timeout: float = 30.0) -> subprocess.CompletedProcess[str]:
    return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)


def adb_devices() -> list[tuple[str, str]]:
    r = run(["adb", "devices", "-l"], 8.0)
    out: list[tuple[str, str]] = []
    for line in r.stdout.splitlines():
        m = re.search(r"transport_id:(\d+)", line)
        if m:
            out.append((m.group(1), line))
    return out


def find_g2_transport(explicit: str | None) -> str:
    tids = [t for t, _ in adb_devices()]
    if explicit is not None:
        if explicit not in tids:
            die(f"transport {explicit} not attached (have {tids})")
        dev = run(["adb", "-t", explicit, "shell", "getprop ro.product.device"], 5.0).stdout.strip()
        if dev != "e3t_zv900":
            die(f"transport {explicit} is {dev!r}, expected e3t_zv900")
        return explicit
    g2: list[str] = []
    for tid in tids:
        try:
            r = run(["adb", "-t", tid, "shell", "getprop ro.product.device"], 5.0)
        except Exception:
            continue
        if r.stdout.strip() == "e3t_zv900":
            g2.append(tid)
    if len(g2) != 1:
        die(f"expected exactly one e3t_zv900 transport, found {g2} (all={tids}); pass --transport")
    return g2[0]


class Bench:
    def __init__(self, tid: str, freq: int, std: str, goodhold: str = "on",
                 pq: str = "auto", gaprepair: str = "on") -> None:
        self.tid = tid
        self.freq = freq
        self.std = std
        self.goodhold = goodhold
        self.pq = pq
        self.gaprepair = gaprepair
        self.node: str | None = None
        self.pigeon_adb: str | None = None
        self.sender_pushed = False
        self.probe_pushed = False

    def sh(self, cmd: str, timeout: float = 15.0, check: bool = False) -> str:
        r = run(["adb", "-t", self.tid, "shell", cmd], timeout)
        out = r.stdout + r.stderr
        if check and r.returncode != 0:
            die(f"adb shell failed: {cmd}\n{out}")
        return out

    def push_g2(self, local: Path, remote: str, timeout: float = 120.0) -> None:
        if not local.exists():
            die(f"missing {local}; run sh sdr/build.sh first")
        r = run(["adb", "-t", self.tid, "push", str(local), remote], timeout)
        if r.returncode != 0:
            die(f"adb push {local} failed: {r.stdout}{r.stderr}")

    def find_node(self) -> str:
        script = (
            "for d in /sys/bus/usb/devices/*; do [ -f \"$d/idVendor\" ] || continue; "
            "if [ \"$(cat \"$d/idVendor\" 2>/dev/null)\" = \"2ca3\" ] && "
            "[ \"$(cat \"$d/idProduct\" 2>/dev/null)\" = \"5002\" ]; then "
            "b=$(cat \"$d/busnum\"); n=$(cat \"$d/devnum\"); "
            "printf '/dev/bus/usb/%03d/%03d\\n' \"$b\" \"$n\"; break; fi; done"
        )
        out = self.sh(script, 5.0)
        m = re.search(r"/dev/bus/usb/\d+/\d+", out)
        if not m:
            die("Pigeon USB 2ca3:5002 not found on G2")
        self.node = m.group(0)
        return self.node

    def ensure_pigeon_adb(self) -> str:
        if self.pigeon_adb:
            return self.pigeon_adb
        for p in (PIGEON_ADB_REMOTE, PIGEON_ADB_ALT):
            if "yes" in self.sh(f"test -x {shlex.quote(p)} && echo yes", 4.0):
                self.pigeon_adb = p
                return p
        self.push_g2(SDR / "pigeon_adb", PIGEON_ADB_REMOTE)
        self.sh(f"chmod 755 {shlex.quote(PIGEON_ADB_REMOTE)}", 4.0)
        self.pigeon_adb = PIGEON_ADB_REMOTE
        return self.pigeon_adb

    def psh(self, cmd: str, timeout: float = 20.0) -> str:
        if not self.node:
            self.find_node()
        pa = self.ensure_pigeon_adb()
        full = f"{shlex.quote(pa)} {shlex.quote(self.node or '')} {shlex.quote(cmd)}"
        out = ""
        for attempt in range(5):
            out = self.sh(full, timeout)
            if "claim iface 6 failed" not in out and "open iface" not in out:
                return out
            time.sleep(0.15)
        return out

    def push_pigeon(self, local: Path, remote: str) -> None:
        if not local.exists():
            die(f"missing {local}; run sh sdr/build.sh first")
        data = base64.b64encode(local.read_bytes()).decode()
        tmp = "/tmp/.pigeon_push.b64"
        self.psh(f"rm -f {shlex.quote(tmp)} {shlex.quote(remote)}", 8.0)
        steps = [data[i : i + 1600] for i in range(0, len(data), 1600)]
        for i in range(0, len(steps), 2):
            group = steps[i : i + 2]
            cmd = " ".join(f"printf %s {c} >> {shlex.quote(tmp)};" for c in group)
            self.psh(cmd, 20.0)
        out = self.psh(
            f"busybox base64 -d {shlex.quote(tmp)} > {shlex.quote(remote)} && "
            f"chmod +x {shlex.quote(remote)} && rm -f {shlex.quote(tmp)} && echo PUSHOK",
            20.0,
        )
        if "PUSHOK" not in out:
            die(f"Pigeon push failed for {remote}: {out[-200:]}")

    def pigeon_alive(self) -> bool:
        try:
            o = self.psh("cat /proc/uptime", 5.0)
            return bool(o.strip()) and "error" not in o.lower()
        except Exception:
            return False

    def stop_sender(self) -> None:
        if not self.pigeon_alive():
            return
        try:
            self.psh("touch /tmp/pigeon_stop; sleep 0.2", 6.0)
            for _ in range(30):
                if "pigeon_iq_tx" not in self.psh("ps | grep pigeon_iq_tx", 4.0):
                    break
                time.sleep(0.1)
            self.psh(
                "for p in /proc/[0-9]*; do c=$(cat $p/comm 2>/dev/null); "
                "case \"$c\" in pigeon_iq_tx*) kill -9 ${p#/proc/} 2>/dev/null || true;; esac; done; "
                "rm -f /tmp/pigeon_stop; true",
                6.0,
            )
        except Exception:
            pass

    def start_sender(self, args: list[str], push: bool = True) -> None:
        self.find_node()
        if push and not self.sender_pushed:
            self.push_pigeon(SDR / "pigeon_iq_tx", "/tmp/pigeon_iq_tx")
            self.sender_pushed = True
        self.stop_sender()
        args_s = " ".join(shlex.quote(a) for a in args)
        cmd = (
            "setprop ctl.stop dji_hdvt_gnd; sleep 0.15; "
            "rm -f /tmp/pigeon_stop /tmp/iq_tx.log; "
            f"setsid /tmp/pigeon_iq_tx {args_s} >/tmp/iq_tx.log 2>&1 < /dev/null & "
            "sleep 0.4; ps | grep pigeon_iq_tx"
        )
        out = self.psh(cmd, 10.0)
        if "pigeon_iq_tx" not in out:
            die(f"sender did not start: {out[-300:]}")

    def sender_running(self) -> bool:
        if not self.pigeon_alive():
            return False
        return "pigeon_iq_tx" in self.psh("ps | grep pigeon_iq_tx", 4.0)

    def sender_log(self) -> str:
        return self.psh("cat /tmp/iq_tx.log 2>/dev/null || true", 8.0)

    def restart_daemon(self) -> None:
        self.find_node()
        self.stop_sender()
        self.push_g2(SDR / "pigeon_sdr_daemon", STAGE + "/pigeon_sdr_daemon")
        std_arg = "--ntsc" if self.std == "ntsc" else "--pal"
        self.sh(
            "for c in 1 2 3; do echo 1 > /sys/devices/system/cpu/cpu$c/online 2>/dev/null || true; done; "
            "echo 1200000 > /sys/devices/system/cpu/cpufreq/policy0/scaling_setspeed 2>/dev/null || true; "
            "for p in $(pidof pigeon_sdr_daemon 2>/dev/null); do kill -9 $p; done; "
            "sleep 0.2; rm -f /data/local/tmp/odji/analog.cmd "
            "/data/local/tmp/odji/analog.status; "
            ": > /data/local/tmp/odji/pigeon-daemon.log; "
            f"/data/local/tmp/pigeon_sdr_daemon -d {std_arg} --phase-i8 "
            f"--freq {self.freq} --pq {self.pq} --deemph off --despiker off "
            f"{shlex.quote(self.node or '')}; sleep 0.4; "
            f"printf 'goodhold {self.goodhold}\\ntemporal off\\nhold off\\n"
            f"gaprepair {self.gaprepair}\\n' > "
            "/data/local/tmp/odji/analog.cmd; "
            "sleep 0.3; ps | grep pigeon_sdr_daemon",
            15.0,
            check=True,
        )

    def daemon_running(self) -> bool:
        return bool(self.sh("pidof pigeon_sdr_daemon 2>/dev/null || true", 4.0).strip())

    def status(self) -> dict[str, str]:
        out = self.sh("cat /data/local/tmp/odji/analog.status 2>/dev/null || true", 5.0)
        d: dict[str, str] = {}
        for line in out.splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                d[k.strip()] = v.strip()
        return d

    def canvas_mon(self, dur_ms: int, max_frames: int = 0) -> dict:
        self.push_g2(SDR / "g2_canvas_mon", STAGE + "/g2_canvas_mon")
        out = self.sh(
            f"/data/local/tmp/g2_canvas_mon {int(dur_ms)} {int(max_frames)}",
            timeout=dur_ms / 1000.0 + 15.0,
        )
        return parse_canvas_mon(out)

    def mb_poll(self, dur_ms: int, iv_us: int = 10000) -> list[tuple[int, ...]]:
        self.push_pigeon(SDR / "pigeon_mb_poll", "/tmp/pigeon_mb_poll")
        out = self.psh(f"/tmp/pigeon_mb_poll {int(dur_ms)} {int(iv_us)}", timeout=dur_ms / 1000.0 + 8.0)
        rows: list[tuple[int, ...]] = []
        for line in out.splitlines():
            parts = line.strip().split(",")
            if len(parts) == 7 and all(p.isdigit() for p in parts):
                rows.append(tuple(int(p) for p in parts))
        return rows


def parse_kv_line(prefix: str, line: str) -> dict[str, int]:
    out: dict[str, int] = {}
    for tok in line.split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            if v.lstrip("-").isdigit():
                out[k] = int(v)
    return out


def parse_canvas_mon(text: str) -> dict:
    res: dict = {"summary": {}, "anomalies": [], "placement": []}
    for line in text.splitlines():
        if line.startswith("SUMMARY "):
            res["summary"] = parse_kv_line("SUMMARY", line)
        elif line.startswith("ANOM "):
            res["anomalies"].append(parse_kv_line("ANOM", line))
        elif line.startswith("DISP ") or line.startswith("CORRUPT "):
            d = parse_kv_line("", line)
            d["displaced"] = 1 if line.startswith("DISP ") else 0
            res["placement"].append(d)
    return res


# Fewest picture blocks (of 15) with vertical detail for the static-scene
# placement check of g2_canvas_mon to mean anything.
PLACEMENT_MIN_VALID = 6


def gate_verdict(summary: dict) -> tuple[bool, str]:
    """PASS/FAIL of one canvas capture, and the reason.

    A published frame counts towards the frame rate whether or not its rows
    are in the right place, so the rate and the black-band anomalies alone
    cannot pass a capture: with a static scene every frame must also sit
    where the ones before it did.
    """
    anomalies = int(summary.get("anomalies", -1))
    if anomalies != 0:
        return False, f"anomalies={anomalies}"
    if "disp_frames" not in summary:
        return True, "anomalies=0 (monitor without placement check)"
    disp = int(summary.get("disp_frames", 0))
    valid = int(summary.get("disp_valid_min", 0))
    reprime = int(summary.get("disp_reprime", 0))
    note = (f"anomalies=0 disp_frames={disp} disp_rows_max={summary.get('disp_rows_max', 0)} "
            f"corrupt_frames={summary.get('corrupt_frames', 0)} disp_valid_min={valid} "
            f"disp_reprime={reprime}")
    if disp:
        return False, note
    if valid < PLACEMENT_MIN_VALID or reprime or int(summary.get("disp_judged", 0)) == 0:
        return True, note + " (placement NOT checked: needs a static, detailed scene)"
    return True, note


def parse_sender_log(text: str) -> dict:
    lines = [ln for ln in text.splitlines() if ln.startswith("[pigeon_iq_tx]")]
    parsed = []
    for ln in lines:
        d: dict[str, int] = {}
        for m in re.finditer(r"([A-Za-z_]+)=(-?\d+)", ln):
            d[m.group(1)] = int(m.group(2))
        if "kBps" in d:
            parsed.append(d)
    if not parsed:
        return {"windows": 0}
    kbps = [d.get("kBps", 0) for d in parsed]
    dt = [d.get("dt_ms", 0) for d in parsed]
    avg = sum(k * t for k, t in zip(kbps, dt)) / max(1, sum(dt))
    return {
        "windows": len(parsed),
        "kbps_avg": int(avg),
        "ovr_sum": sum(d.get("ovr", 0) for d in parsed),
        "dup_last": parsed[-1].get("dup", 0),
        # most 1.5 ms halves queued in the hook ring: latency carried with ovr=0
        "bk_max": max(d.get("bk", 0) for d in parsed),
        "zw_sum": sum(d.get("zw", 0) for d in parsed),
        "gap_ms_sum": sum(d.get("gap_ms", 0) for d in parsed),
        "wake_err_last": parsed[-1].get("wake_err", 0),
        "last": parsed[-1],
    }


# analog.status keys of the deletion repair, printed with every capture so a
# run records the line length, the window room and the measured deletion
# sizes next to the frame rate (docs/guides/g2-analog.md).
REPAIR_KEYS = (
    "gap_repair", "gap_suspend", "gap_noroom", "line_field", "gap_room_2ms",
    "gap_room_1p5ms", "gap_dev_2ms", "gap_dev_1p5ms", "gap_deficit", "gap_stat",
    "gap_len_held", "lines_hist", "field_lines", "ring_ms_max",
)


def status_rates(before: dict[str, str], after: dict[str, str], elapsed_s: float) -> dict:
    keys = ["fields", "published", "good_dropped", "vsync", "free_wraps", "rejected_vsync"]
    out: dict[str, float | int | str | None] = {}
    for k in keys:
        try:
            b = int(before.get(k, "0"))
            a = int(after.get(k, "0"))
            out[k + "_per_s"] = round((a - b) / elapsed_s, 2) if elapsed_s > 0 else 0
        except ValueError:
            out[k + "_per_s"] = None
    for k in ("fps", "mbps", "rows", "lines_last", "vsync_gap", "lock_duty_pct", "pq_snr_db"):
        out[k] = after.get(k)
    return out


def print_status(b: Bench) -> None:
    print(f"G2 transport: {b.tid}")
    print("cpu_setspeed:", b.sh("cat /sys/devices/system/cpu/cpufreq/policy0/scaling_setspeed 2>/dev/null || true", 4.0).strip())
    try:
        node = b.find_node()
        print("pigeon_node:", node)
        print("pigeon_uptime:", b.psh("cat /proc/uptime", 5.0).strip())
        print("sender_ps:", b.psh("ps | grep pigeon_iq_tx", 5.0).strip() or "(none)")
        print("sender_log_tail:")
        for ln in b.sender_log().splitlines()[-4:]:
            print(" ", ln)
    except Exception as e:
        print("pigeon:", e)
    print("daemon_ps:", b.sh("ps | grep pigeon_sdr_daemon", 4.0).strip() or "(none)")
    st = b.status()
    if st:
        for k in (
            "fps", "mbps", "fields", "published", "good_dropped", "vsync",
            "free_wraps", "rejected_vsync", "lines_last", "vsync_gap", "rows",
            "lock_duty_pct", "pq", "pq_snr_db",
        ):
            if k in st:
                print(f"status.{k}={st[k]}")
    else:
        print("status: (missing)")
    health = b.sh("cat /data/local/tmp/odji/display-hook.state 2>/dev/null || true", 4.0).strip()
    frames = b.sh("cat /data/local/tmp/odji/frames 2>/dev/null || true", 4.0).strip()
    print("display_state:", health, "frames:", frames)


def run_one_config(b: Bench, name: str, args: list[str], sec: float, warmup: float = 2.0) -> dict:
    print(f"\n=== config {name}: {' '.join(args)} ===")
    b.start_sender(args)
    time.sleep(warmup)
    before = b.status()
    t0 = time.monotonic()
    canvas = b.canvas_mon(int(sec * 1000))
    elapsed = max(0.001, time.monotonic() - t0)
    after = b.status()
    slog = parse_sender_log(b.sender_log())
    rates = status_rates(before, after, elapsed)
    summary = canvas.get("summary", {})
    print("canvas:", {k: summary.get(k) for k in (
        "frames", "fps_x100", "dt_med_us", "dt_p95_us", "dt_max_us",
        "gaps100", "anomalies", "mean_min", "dark_max_pct",
        "top_black_max", "bottom_black_max",
        "disp_judged", "disp_frames", "disp_rows_max", "corrupt_frames",
        "disp_valid_min", "disp_reprime",
    ) if k in summary})
    for a in canvas.get("anomalies", [])[:5]:
        print("  anom:", a)
    for a in canvas.get("placement", [])[:5]:
        print("  placement:", a)
    print("status_rates:", {k: rates[k] for k in rates if k.endswith("_per_s")})
    print("status_now:", {k: rates.get(k) for k in ("fps", "mbps", "rows", "lines_last", "vsync_gap")})
    repair = {k: after[k] for k in REPAIR_KEYS if k in after}
    if repair:
        print("repair:", repair)
    print("sender:", slog)
    return {
        "config": name,
        "args": args,
        "elapsed_s": round(elapsed, 2),
        "canvas": canvas,
        "status_rates": rates,
        "status_after": after,
        "sender": slog,
    }


def cmd_status(b: Bench, args: argparse.Namespace) -> int:
    print_status(b)
    return 0


def cmd_gate(b: Bench, args: argparse.Namespace) -> int:
    if args.restart_daemon:
        b.restart_daemon()
    elif not b.daemon_running():
        die("daemon not running; pass --restart-daemon or start the session first")
    cfg = args.config
    res = run_one_config(b, cfg, CONFIGS[cfg], args.sec)
    if args.json:
        Path(args.json).write_text(json.dumps(res, indent=2))
    ok, why = gate_verdict(res["canvas"].get("summary", {}))
    print("\nGATE:", "PASS" if ok else "FAIL", f"({why})")
    if not args.leave:
        b.stop_sender()
    return 0 if ok else 1


def cmd_matrix(b: Bench, args: argparse.Namespace) -> int:
    if args.restart_daemon or not b.daemon_running():
        b.restart_daemon()
    names = [n.strip() for n in args.configs.split(",") if n.strip()]
    for n in names:
        if n not in CONFIGS:
            die(f"unknown config {n!r}; choose from {sorted(CONFIGS)}")
    results = []
    last = None
    try:
        for n in names:
            res = run_one_config(b, n, CONFIGS[n], args.sec)
            results.append(res)
            last = n
    finally:
        if not args.leave:
            b.stop_sender()
    print("\n=== matrix summary ===")
    print(f"{'config':16} {'fps':>7} {'fields/s':>8} {'pub/s':>7} {'fw/s':>6} {'anom':>5} {'kbps':>6} {'ovr':>5} {'zw':>4}")
    for r in results:
        sm = r["canvas"].get("summary", {})
        sr = r["status_rates"]
        fps = sm.get("fps_x100", 0) / 100.0 if sm else 0.0
        print(
            f"{r['config']:16} {fps:7.2f} "
            f"{sr.get('fields_per_s', 0):8.2f} {sr.get('published_per_s', 0):7.2f} "
            f"{sr.get('free_wraps_per_s', 0):6.2f} {sm.get('anomalies', 0):5d} "
            f"{r['sender'].get('kbps_avg', 0):6d} {r['sender'].get('ovr_sum', 0):5d} "
            f"{r['sender'].get('zw_sum', 0):4d}"
        )
    if args.json:
        Path(args.json).write_text(json.dumps(results, indent=2))
        print("wrote", args.json)
    return 0


def summarize_agc(rows: list[tuple[int, ...]]) -> dict:
    if len(rows) < 2:
        return {"samples": len(rows)}
    # rows: t_us, mb0, seq, sh, pk, timeouts, zero_wait
    def cls(pk: int) -> str:
        if pk < 16:
            return "WEAK"
        if pk >= 3500:
            return "SAT"
        return "MID"

    classes = [cls(r[4]) for r in rows]
    time_by = {"WEAK": 0, "MID": 0, "SAT": 0}
    segs: dict[str, list[int]] = {"WEAK": [], "MID": [], "SAT": []}
    cur = classes[0]
    cur_start = rows[0][0]
    total = rows[-1][0] - rows[0][0]
    for i in range(1, len(rows)):
        dt = rows[i][0] - rows[i - 1][0]
        if dt < 0:
            dt = 0
        time_by[classes[i - 1]] += dt
        if classes[i] != cur:
            segs[cur].append(rows[i][0] - cur_start)
            cur = classes[i]
            cur_start = rows[i][0]
    segs[cur].append(rows[-1][0] - cur_start)
    out: dict[str, object] = {
        "samples": len(rows),
        "span_ms": round(total / 1000.0, 1),
        "pct": {k: round(100.0 * v / total, 1) if total else 0.0 for k, v in time_by.items()},
        "segments": {k: len(v) for k, v in segs.items()},
        "median_ms": {k: (round(statistics.median(v) / 1000.0, 1) if v else 0.0) for k, v in segs.items()},
    }
    # period between WEAK starts
    weak_starts = []
    prev = None
    for i, c in enumerate(classes):
        if c == "WEAK" and prev != "WEAK":
            weak_starts.append(rows[i][0])
        prev = c
    if len(weak_starts) >= 2:
        out["weak_period_ms"] = round((weak_starts[-1] - weak_starts[0]) / (len(weak_starts) - 1) / 1000.0, 1)
    return out


def cmd_agc(b: Bench, args: argparse.Namespace) -> int:
    if not b.sender_running():
        if not b.daemon_running():
            b.restart_daemon()
        b.start_sender(CONFIGS[args.config])
        time.sleep(1.5)
    rows = b.mb_poll(int(args.sec * 1000), args.interval_us)
    res = summarize_agc(rows)
    print("AGC:", json.dumps(res, sort_keys=True))
    if args.csv:
        Path(args.csv).write_text("\n".join(",".join(str(x) for x in r) for r in rows) + "\n")
        print("wrote", args.csv)
    if args.json:
        Path(args.json).write_text(json.dumps(res, indent=2))
    return 0


def cmd_kmod(b: Bench, args: argparse.Namespace) -> int:
    kmod = Path(args.kmod) if args.kmod else SDR / "pigeon_kmod" / "pigeon_analog_dma.ko"
    if not kmod.exists():
        die(f"kernel module not found: {kmod} (use --kmod PATH; built untracked in main repo by the kmod thread)")
    if not b.pigeon_alive():
        die("Pigeon not reachable")
    print(f"pushing {kmod} ...")
    b.push_pigeon(kmod, "/tmp/pigeon_analog_dma.ko")
    b.push_pigeon(SDR / "pigeon_kmod_probe", "/tmp/pigeon_kmod_probe")
    params = args.kmod_params.strip()
    ins_cmd = f"insmod /tmp/pigeon_analog_dma.ko {params} 2>&1 || busybox insmod /tmp/pigeon_analog_dma.ko {params} 2>&1"
    out = b.psh(ins_cmd, 15.0)
    print("insmod:", out.strip() or "(no output)")
    # Ensure misc device nodes exist even if devtmpfs did not auto-create them.
    self_check = b.psh(
        "if [ ! -c /dev/analog_iq ]; then "
        "mi=$(awk '$2==\"analog_iq\"{print $1}' /proc/misc); "
        "[ -n \"$mi\" ] && mknod /dev/analog_iq c 10 $mi && chmod 666 /dev/analog_iq; fi; "
        "if [ ! -c /dev/analog_fm ]; then "
        "mf=$(awk '$2==\"analog_fm\"{print $1}' /proc/misc); "
        "[ -n \"$mf\" ] && mknod /dev/analog_fm c 10 $mf && chmod 666 /dev/analog_fm; fi; "
        "ls -l /dev/analog_iq /dev/analog_fm 2>&1; cat /proc/uptime",
        10.0,
    )
    print("devices:\n" + self_check.strip())
    probe_args = args.kmod_probe_args.strip() or "32"
    pout = b.psh(f"/tmp/pigeon_kmod_probe {probe_args}", timeout=30.0)
    print("probe:\n" + pout.strip())
    dm = b.psh("dmesg | tail -n 20", 8.0)
    print("dmesg:\n" + dm.strip())
    if not args.keep_kmod:
        rm = b.psh("rmmod pigeon_analog_dma 2>&1 || busybox rmmod pigeon_analog_dma 2>&1", 10.0)
        print("rmmod:", rm.strip() or "(no output)")
    return 0 if "IQ_READ" in pout else 1


def self_test() -> int:
    s = parse_sender_log(
        "[pigeon_iq_tx] halves=1600 dt_ms=2500 kBps=14745 ovr=0 sh=4 pk=1200 zw=1 "
        "dup=0 gap_ms=14 wake_err=0 copy_ms=400 lut_ms=430 usb_wait_ms=100 usb_wr_ms=900\n"
    )
    assert s["windows"] == 1 and s["kbps_avg"] == 14745 and s["zw_sum"] == 1, s
    assert s["bk_max"] == 0, s
    s = parse_sender_log(
        "[pigeon_iq_tx] halves=1600 dt_ms=2500 kBps=14745 ovr=0 sh=4 pk=1200 zw=1 "
        "dup=0 bk=37 gap_ms=14 copy_ms=400 lut_ms=430 usb_wait_ms=100 usb_wr_ms=900\n"
    )
    assert s["bk_max"] == 37, s
    c = parse_canvas_mon(
        "ANOM fid=971 t_ms=141 mean=107 dark_pct=8 top_black=0 bottom_black=12 black_rows=12\n"
        "SUMMARY frames=10 span_ms=400 fps_x100=2500 dt_med_us=20000 dt_p95_us=30000 "
        "dt_max_us=141000 gaps100=1 anomalies=1 mean_min=107 dark_max_pct=8 "
        "top_black_max=0 bottom_black_max=12\n"
    )
    assert c["summary"]["frames"] == 10 and c["summary"]["anomalies"] == 1
    assert c["anomalies"][0]["bottom_black"] == 12
    assert gate_verdict(c["summary"])[0] is False
    c = parse_canvas_mon(
        "DISP fid=412 t_ms=3050 disp_blocks=8 corrupt_blocks=0 first_row=120 "
        "shift_canvas_rows=46 valid_blocks=14\n"
        "CORRUPT fid=500 t_ms=4500 disp_blocks=0 corrupt_blocks=2 first_row=0 "
        "shift_canvas_rows=0 valid_blocks=14\n"
        "SUMMARY frames=600 span_ms=9990 fps_x100=5996 dt_med_us=17000 dt_p95_us=18000 "
        "dt_max_us=34000 gaps100=0 anomalies=0 mean_min=130 dark_max_pct=2 "
        "top_black_max=0 bottom_black_max=0 noise_x10_max=40 disp_judged=568 "
        "disp_frames=1 disp_rows_max=31 corrupt_frames=1 disp_valid_min=14 disp_reprime=0\n"
    )
    assert len(c["placement"]) == 2 and c["placement"][0]["shift_canvas_rows"] == 46
    assert c["placement"][0]["displaced"] == 1 and c["placement"][1]["displaced"] == 0
    ok, why = gate_verdict(c["summary"])
    assert ok is False and "disp_frames=1" in why, why
    clean = dict(c["summary"], disp_frames=0, corrupt_frames=0)
    assert gate_verdict(clean) == (True, gate_verdict(clean)[1]) and "NOT checked" not in gate_verdict(clean)[1]
    flat = dict(clean, disp_valid_min=2)
    assert gate_verdict(flat)[0] is True and "NOT checked" in gate_verdict(flat)[1]
    assert gate_verdict({"anomalies": 0})[0] is True
    rows = [(i * 10000, 1, i * 640, 4 if i % 45 < 15 else 6, 6 if i % 45 < 15 else (1000 if i % 45 < 30 else 4095), 0, 0)
            for i in range(90)]
    a = summarize_agc(rows)
    assert a["samples"] == 90 and abs(a["pct"]["WEAK"] - 33.3) < 2.0, a
    print("self-test: OK", a)
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--transport")
    ap.add_argument("--freq", type=int, default=5658)
    ap.add_argument("--std", choices=("ntsc", "pal"), default="ntsc")
    ap.add_argument("--goodhold", choices=("on", "off"), default="on")
    ap.add_argument("--pq", choices=("auto", "sharp", "rescue"), default="auto",
                    help="picture mode for --restart-daemon; the 60 fields/s "
                         "runs of 2026-12-29 used sharp with --goodhold off")
    ap.add_argument("--gaprepair", choices=("on", "off"), default="on",
                    help="short-deletion repair for --restart-daemon; off is "
                         "the pre-repair sync path (one field lost per deletion)")
    ap.add_argument("--self-test", action="store_true")
    sub = ap.add_subparsers(dest="cmd")
    sp = sub.add_parser("status")
    sp = sub.add_parser("gate")
    sp.add_argument("--config", default="c600_b8_wc10", choices=sorted(CONFIGS))
    sp.add_argument("--sec", type=float, default=15.0)
    sp.add_argument("--restart-daemon", action="store_true")
    sp.add_argument("--leave", action="store_true")
    sp.add_argument("--json")
    sp = sub.add_parser("matrix")
    sp.add_argument("--configs", default=",".join(DEFAULT_CONFIGS))
    sp.add_argument("--sec", type=float, default=12.0)
    sp.add_argument("--restart-daemon", action="store_true")
    sp.add_argument("--leave", action="store_true")
    sp.add_argument("--json")
    sp = sub.add_parser("agc")
    sp.add_argument("--config", default="c600_b8_wc10", choices=sorted(CONFIGS))
    sp.add_argument("--sec", type=float, default=10.0)
    sp.add_argument("--interval-us", type=int, default=10000)
    sp.add_argument("--csv")
    sp.add_argument("--json")
    sp = sub.add_parser("kmod")
    sp.add_argument("--kmod")
    sp.add_argument("--kmod-params", default="")
    sp.add_argument("--kmod-probe-args", default="32")
    sp.add_argument("--keep-kmod", action="store_true")
    args = ap.parse_args(argv)
    if args.self_test:
        return self_test()
    if not args.cmd:
        ap.print_help()
        return 0
    tid = find_g2_transport(args.transport)
    b = Bench(tid, args.freq, args.std, args.goodhold, args.pq, args.gaprepair)
    return {
        "status": cmd_status,
        "gate": cmd_gate,
        "matrix": cmd_matrix,
        "agc": cmd_agc,
        "kmod": cmd_kmod,
    }[args.cmd](b, args)


if __name__ == "__main__":
    raise SystemExit(main())
