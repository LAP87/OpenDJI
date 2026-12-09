#!/usr/bin/env python3
"""Shared helpers for ODJI host applications (stdlib only).

The apps read the daemon's files and, where needed, trigger a raw capture.  They
never open USB or touch the Sparrow2 hook themselves; ``adb`` is only a transport
for the documented ``odji-sensor-v1`` files.
"""
from __future__ import annotations

import array
import math
import subprocess
from pathlib import Path

ODJI_DIR = "/data/local/tmp/odji"
STATUS_PATH = f"{ODJI_DIR}/analog.status"
SURVEY_PATH = f"{ODJI_DIR}/ant-survey.csv"
CMD_PATH = f"{ODJI_DIR}/analog.cmd"


class AppError(Exception):
    pass


# ---------------------------------------------------------------------------
# adb transport
# ---------------------------------------------------------------------------
def _adb(args: list[str], adb: str, serial: str | None) -> list[str]:
    cmd = [adb]
    if serial:
        cmd += ["-s", serial]
    return cmd + args


def run_adb(adb: str, serial: str | None, *args: str, timeout: float = 10.0) -> str:
    cmd = _adb(list(args), adb, serial)
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    except FileNotFoundError as exc:
        raise AppError(f"adb not found: {adb}") from exc
    except subprocess.TimeoutExpired as exc:
        raise AppError(f"adb timed out: {' '.join(cmd)}") from exc
    if proc.returncode != 0:
        detail = (proc.stderr or proc.stdout or "").strip()
        raise AppError(f"adb failed ({proc.returncode}): {detail or ' '.join(cmd)}")
    return proc.stdout


def read_text(path: str | None, adb_path: str, adb: str, serial: str | None) -> str:
    if path:
        try:
            return Path(path).read_text(encoding="utf-8", errors="replace")
        except OSError as exc:
            raise AppError(f"cannot read {path}: {exc}") from exc
    return run_adb(adb, serial, "shell", "cat", adb_path)


def send_analog_cmd(adb: str, serial: str | None, lines: list[str]) -> None:
    payload = "\n".join(lines) + "\n"
    # adb shell passes the string to the device shell; keep it single-quoted.
    quoted = payload.replace("'", "'\\''")
    run_adb(adb, serial, "shell", f"printf '%s' '{quoted}' >> {CMD_PATH}")


def newest_capture(adb: str, serial: str | None) -> str:
    out = run_adb(adb, serial, "shell",
                  f"ls -t {ODJI_DIR}/capture_*MHz.iq 2>/dev/null | head -1")
    path = out.strip().splitlines()[0] if out.strip() else ""
    if not path:
        raise AppError("no capture_*MHz.iq on the device; run 'capture' in analog mode")
    return path


def pull(adb: str, serial: str | None, remote: str, local: str | Path) -> Path:
    local = Path(local)
    local.parent.mkdir(parents=True, exist_ok=True)
    run_adb(adb, serial, "pull", remote, str(local), timeout=30.0)
    return local


# ---------------------------------------------------------------------------
# status / survey parsing
# ---------------------------------------------------------------------------
def parse_status(text: str) -> dict[str, str]:
    out: dict[str, str] = {}
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        out[key.strip()] = value.strip()
    return out


def parse_ant_scan(value: str) -> dict[int, int]:
    out: dict[int, int] = {}
    for part in value.split(";"):
        if ":" not in part:
            continue
        mask_s, rms_s = part.split(":", 1)
        try:
            out[int(mask_s, 16)] = int(rms_s)
        except ValueError:
            continue
    return out


def parse_survey_csv(text: str) -> tuple[str | None, list[dict]]:
    target = None
    rows = []
    for line in text.splitlines():
        line = line.strip()
        if not line:
            continue
        if line.startswith("#"):
            for token in line.split():
                if token.startswith("target="):
                    target = token.split("=", 1)[1].lower()
            continue
        if line.lower().startswith("mask,"):
            continue
        parts = [p.strip() for p in line.split(",")]
        if len(parts) < 6:
            continue
        try:
            rows.append({
                "mask": int(parts[0], 16),
                "kind": parts[1].lower(),
                "rms0": int(parts[2]),
                "rms1": int(parts[3]),
                "corr": int(parts[4]),
                "sign": int(parts[5]),
            })
        except ValueError:
            continue
    return target, rows


# ---------------------------------------------------------------------------
# raw I/Q
# ---------------------------------------------------------------------------
def load_iq(path: str | Path) -> array.array:
    data = Path(path).read_bytes()
    iq = array.array("h")
    iq.frombytes(data)
    return iq


def _window(npairs: int, start_frac: float, max_samples: int) -> tuple[int, int]:
    n = npairs - int(npairs * start_frac)
    start = npairs - n
    if n > max_samples:
        n = max_samples
    return start, n


def lane_stats(iq: array.array, word: int,
               start_frac: float = 0.75, max_samples: int = 65536) -> dict:
    npairs = len(iq) // 4
    start, n = _window(npairs, start_frac, max_samples)
    if n <= 0:
        raise AppError("capture is too short")
    si = sq = 0
    for k in range(start, start + n):
        si += iq[4 * k + 2 * word]
        sq += iq[4 * k + 2 * word + 1]
    mi = si / n
    mq = sq / n
    e = 0.0
    for k in range(start, start + n):
        di = iq[4 * k + 2 * word] - mi
        dq = iq[4 * k + 2 * word + 1] - mq
        e += di * di + dq * dq
    return {"rms": math.sqrt(e / n), "mean_i": mi, "mean_q": mq, "n": n}


def pair_stats(iq: array.array,
               start_frac: float = 0.75, max_samples: int = 65536) -> dict:
    """DC-removed per-lane powers, cross-correlation and phase."""
    npairs = len(iq) // 4
    start, n = _window(npairs, start_frac, max_samples)
    if n <= 0:
        raise AppError("capture is too short")
    s0i = s0q = s1i = s1q = 0
    for k in range(start, start + n):
        s0i += iq[4 * k + 0]
        s0q += iq[4 * k + 1]
        s1i += iq[4 * k + 2]
        s1q += iq[4 * k + 3]
    m0i, m0q = s0i / n, s0q / n
    m1i, m1q = s1i / n, s1q / n

    p0 = p1 = 0.0
    re = im = 0.0
    for k in range(start, start + n):
        d0i = iq[4 * k + 0] - m0i
        d0q = iq[4 * k + 1] - m0q
        d1i = iq[4 * k + 2] - m1i
        d1q = iq[4 * k + 3] - m1q
        p0 += d0i * d0i + d0q * d0q
        p1 += d1i * d1i + d1q * d1q
        re += d0i * d1i + d0q * d1q
        im += d0i * d1q - d0q * d1i

    phase = math.atan2(im, re)
    den = math.sqrt(p0 * p1)
    coherence = (math.sqrt(re * re + im * im) / den) if den else 0.0
    return {
        "rms0": math.sqrt(p0 / n),
        "rms1": math.sqrt(p1 / n),
        "phase_deg": math.degrees(phase),
        "phase_rad": phase,
        "coherence": max(0.0, min(1.0, coherence)),
        "dot": re,
        "cross": im,
        "n": n,
    }


def bearing_deg(phase_rad: float, freq_mhz: float, baseline_mm: float) -> float:
    """Coarse AoA for a two-element baseline, in degrees (-90..90)."""
    lam_mm = 299792.458 / freq_mhz
    if baseline_mm <= 0:
        return 0.0
    arg = phase_rad * lam_mm / (2.0 * math.pi * baseline_mm)
    arg = max(-1.0, min(1.0, arg))
    return math.degrees(math.asin(arg))
