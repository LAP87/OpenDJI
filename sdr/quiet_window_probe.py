#!/usr/bin/env python3
"""quiet_window_probe.py — is 0x73340000..0x733bffff quiet while stock runs?

The M7 D-cache window and the relocated ring both live in the only 512 KiB of the
4 MiB SHARERAM aperture that no stock image addresses:

    0x73340000 .. 0x733bffff   <- the window we want to cache

That is *evidence of absence*: no loaded constant, partition-table entry or code path
we found touches it.  Before anything is cached (and before the ring move is trusted
on hardware) this probe samples the aperture over time and answers one question: does
anything write it while stock is running?

It reads three windows through the existing `s2_usb3_ctl read` command (CMD_READ_MEM),
so it needs no new firmware and writes nothing to the device:

    quiet     0x73340000 + 0x80000   must never change
    harqram0  0x73200000 + 0x78000   stock's two live I/Q blocks — the positive control
    shareram  0x731d8000 + 0x20000   the old ring bottom — negative control

The positive control is what gives the probe teeth: if HARQRAM0 is not moving either,
stock's I/Q DMA is idle and a quiet window proves nothing (verdict INCONCLUSIVE).

    sdr/quiet_window_probe.py --adb --samples 30 --interval-ms 100
    sdr/quiet_window_probe.py --adb 987654321ABCDEF --json
    sdr/quiet_window_probe.py --tool ./s2_usb3_ctl      # tool already on this host
    sdr/quiet_window_probe.py --selftest

Exit codes: 0 quiet window held while the control moved (assumption confirmed),
2 the quiet window changed (assumption refuted — do not cache it),
3 inconclusive (the control was idle too, so the probe could not distinguish),
1 the probe itself failed (tool missing, read error).

The device must be brought up and the daemon stopped (it owns the USB interface).
That is a device step, not something this script can do.
"""

from __future__ import annotations

import argparse
import json
import os
import shlex
import subprocess
import sys
import tempfile

# (name, base, length, role)
WINDOWS = [
    ("quiet",    0x73340000, 0x00080000, "the ring window we want to cache"),
    ("harqram0", 0x73200000, 0x00078000, "stock's two live I/Q blocks (positive control)"),
    ("shareram", 0x731d8000, 0x00020000, "old ring bottom, no known writer (negative control)"),
]

RC_CONFIRMED = 0
RC_FAILED = 1
RC_REFUTED = 2
RC_INCONCLUSIVE = 3


def diff(a: bytes, b: bytes):
    """(changed bytes, first offset, last offset) between two equal-length blobs."""
    if len(a) != len(b):
        raise ValueError(f"length mismatch {len(a)} != {len(b)}")
    if a == b:
        return 0, 0, 0                       # the common case, at C speed
    changed = first = last = 0
    seen = False
    for i, (x, y) in enumerate(zip(a, b)):
        if x != y:
            changed += 1
            if not seen:
                first = i
                seen = True
            last = i
    return changed, first, last


def classify(samples, control_name="harqram0", quiet_name="quiet"):
    """Turn per-window sample lists into a verdict.

    `samples` maps window name -> list of byte blobs.  Pure function so the selftest
    can exercise it without a device.
    """
    out = {}
    for name, blobs in samples.items():
        pairs = list(zip(blobs, blobs[1:]))
        changed = 0
        first = last = None
        bad_pairs = 0
        for a, b in pairs:
            c, f, l = diff(a, b)
            if c:
                bad_pairs += 1
                changed += c
                if first is None:
                    first = f
                last = l
        out[name] = {
            "samples": len(blobs),
            "bytes": len(blobs[0]) if blobs else 0,
            "changed_bytes": changed,
            "changed_pairs": bad_pairs,
            "first_offset": first,
            "last_offset": last,
            "moving": changed > 0,
        }

    quiet_moving = out.get(quiet_name, {}).get("moving", False)
    control_moving = out.get(control_name, {}).get("moving", False)
    if quiet_moving:
        verdict, rc = "REFUTED", RC_REFUTED
    elif control_moving:
        verdict, rc = "CONFIRMED", RC_CONFIRMED
    else:
        verdict, rc = "INCONCLUSIVE", RC_INCONCLUSIVE
    return {"windows": out, "verdict": verdict, "rc": rc}


class UsbReader:
    """Reads device memory through the freestanding host tool's CMD_READ_MEM path."""

    def __init__(self, tool: str, tmpdir: str | None = None):
        self.tool = tool
        self.tmpdir = tmpdir or tempfile.mkdtemp(prefix="odji-quiet-")

    def read(self, base: int, length: int) -> bytes:
        path = os.path.join(self.tmpdir, f"{base:08x}.bin")
        cmd = [self.tool, "read", f"0x{base:08x}", f"0x{length:08x}", path]
        proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if proc.returncode != 0:
            raise RuntimeError(f"{' '.join(cmd)} failed: "
                               f"{proc.stderr.decode(errors='replace').strip()}")
        with open(path, "rb") as f:
            data = f.read()
        if len(data) != length:
            raise RuntimeError(f"{self.tool} returned {len(data)} of {length} bytes")
        return data


class AdbReader:
    """Runs s2_usb3_ctl on the device through adb and pulls each readout.

    The tool is a freestanding aarch64 binary that talks to usb0bulk10 on the
    goggles, so the readout file is created on the device and has to be pulled.
    `s2_usb3_ctl` must already be staged (the normal bring-up puts it in
    /data/local/tmp/odji/; set ODJI_STAGE_DIR to use another staging root, e.g.
    /data/local/odji on N3 1300 where /data/local/tmp is denied to su).  Requires
    the daemon to be stopped: it owns the interface.  Nothing here writes to the
    device except the scratch readout.
    """

    DEV_TMP = "/data/local/tmp/odji-quiet-probe.bin"

    def __init__(self, serial: str | None, tool: str, tmpdir: str | None = None):
        self.serial = serial
        self.tool = tool
        self.tmpdir = tmpdir or tempfile.mkdtemp(prefix="odji-quiet-")
        # N3 1300 can keep /data/local/tmp inaccessible to the root su domain;
        # follow the same ODJI_STAGE_DIR the bring-up and tool path use.
        stage = os.environ.get("ODJI_STAGE_DIR")
        if stage:
            allowed = set("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./-")
            if (not stage.startswith("/") or ".." in stage.split("/")
                    or not set(stage) <= allowed):
                raise RuntimeError(
                    f"invalid ODJI_STAGE_DIR {stage!r}: expected a clean absolute "
                    "path containing only [A-Za-z0-9_./-]"
                )
            self.DEV_TMP = f"{stage.rstrip('/')}/odji-quiet-probe.bin"

    def _adb(self, *args):
        cmd = ["adb"] + (["-s", self.serial] if self.serial else []) + list(args)
        return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)

    def read(self, base: int, length: int) -> bytes:
        remote = (f"{shlex.quote(self.tool)} read 0x{base:08x} 0x{length:08x} "
                  f"{shlex.quote(self.DEV_TMP)}")
        proc = self._adb("shell", remote)
        if proc.returncode != 0:
            raise RuntimeError(f"adb shell {remote!r} failed: "
                               f"{proc.stderr.decode(errors='replace').strip()}")
        local = os.path.join(self.tmpdir, f"{base:08x}.bin")
        proc = self._adb("pull", self.DEV_TMP, local)
        if proc.returncode != 0:
            raise RuntimeError(f"adb pull {self.DEV_TMP} failed: "
                               f"{proc.stderr.decode(errors='replace').strip()}")
        with open(local, "rb") as f:
            data = f.read()
        if len(data) != length:
            raise RuntimeError(f"device read returned {len(data)} of {length} bytes")
        return data


def run(reader, samples: int, interval_ms: int, windows=WINDOWS, progress=True):
    got = {name: [] for name, _, _, _ in windows}
    for n in range(samples):
        for name, base, length, _ in windows:
            got[name].append(reader.read(base, length))
        if progress:
            print(f"  sample {n + 1}/{samples}", file=sys.stderr)
        if interval_ms and n + 1 < samples:
            import time
            time.sleep(interval_ms / 1000.0)
    return classify(got)


def report(res, windows=WINDOWS):
    roles = {name: role for name, _, _, role in windows}
    print(f"{'window':10s} {'base':>10s} {'bytes':>8s} {'samples':>7s} "
          f"{'changed':>9s} {'pairs':>6s}  role")
    for name, base, length, role in windows:
        w = res["windows"][name]
        print(f"{name:10s} 0x{base:08x} {w['bytes']:>8d} {w['samples']:>7d} "
              f"{w['changed_bytes']:>9d} {w['changed_pairs']:>6d}  {roles[name]}")
        if w["moving"]:
            print(f"{'':10s} first change at +0x{w['first_offset']:x}, "
                  f"last at +0x{w['last_offset']:x}")
    print()
    if res["verdict"] == "CONFIRMED":
        print("CONFIRMED: the quiet window held while stock's HARQRAM0 kept moving.")
        print("  -> the 512 KiB at 0x73340000 is safe to use as the ring / cache window.")
    elif res["verdict"] == "REFUTED":
        print("REFUTED: something wrote 0x73340000..0x733bffff while stock ran.")
        print("  -> do not cache it and do not put the ring there until the writer is known.")
    else:
        print("INCONCLUSIVE: neither window moved, so the probe had no teeth.")
        print("  -> stock's I/Q DMA was idle.  Re-run in a mode that drives HARQRAM0")
        print("     (digital O4 search / a live capture) before trusting a quiet result.")
    return res["rc"]


# --------------------------------------------------------------------------- selftest

def _blob(seed: int, length: int) -> bytes:
    return bytes(((seed * 31 + i * 7) & 0xFF) for i in range(length))


def selftest():
    """Exercise the verdict logic without a device.  Returns 0 on success."""
    length = 64
    failures = 0

    def check(cond, msg):
        nonlocal failures
        if not cond:
            print(f"  FAIL: {msg}")
            failures += 1

    # 1. quiet stable, control moving -> CONFIRMED
    quiet = [_blob(1, length) for _ in range(4)]
    control = [_blob(2 + n, length) for n in range(4)]
    r = classify({"quiet": quiet, "harqram0": control})
    check(r["verdict"] == "CONFIRMED", f"stable quiet + moving control: {r['verdict']}")
    check(r["windows"]["quiet"]["changed_bytes"] == 0, "quiet reported changes")
    check(r["windows"]["harqram0"]["moving"], "control not reported as moving")
    check(r["windows"]["harqram0"]["first_offset"] == 0, "control first offset")

    # 2. quiet changed -> REFUTED even though the control moved
    quiet2 = list(quiet)
    b = bytearray(quiet2[2])
    b[17] ^= 0xFF
    b[41] ^= 0xFF
    quiet2[2] = bytes(b)
    r = classify({"quiet": quiet2, "harqram0": control})
    check(r["verdict"] == "REFUTED", f"changed quiet: {r['verdict']}")
    # sample 2 differs from both neighbours, so each of the two pairs counts 2 bytes
    check(r["windows"]["quiet"]["changed_bytes"] == 4, "quiet changed bytes")
    check(r["windows"]["quiet"]["first_offset"] == 17, "quiet first offset")
    check(r["windows"]["quiet"]["last_offset"] == 41, "quiet last offset")

    # 3. both stable -> INCONCLUSIVE (no teeth)
    r = classify({"quiet": quiet, "harqram0": [_blob(9, length) for _ in range(4)]})
    check(r["verdict"] == "INCONCLUSIVE", f"idle control: {r['verdict']}")
    check(r["rc"] == RC_INCONCLUSIVE, "inconclusive rc")

    # 4. a single sample cannot show a change -> INCONCLUSIVE
    r = classify({"quiet": [_blob(1, length)], "harqram0": [_blob(2, length)]})
    check(r["verdict"] == "INCONCLUSIVE", "single sample must be inconclusive")

    # 5. diff() is symmetric and counts exactly
    a, bb = _blob(1, length), _blob(1, length)
    check(diff(a, bb) == (0, 0, 0), "identical blobs")
    m = bytearray(a)
    m[5] ^= 1
    check(diff(a, bytes(m)) == (1, 5, 5), "one byte at 5")
    check(diff(bytes(m), a) == (1, 5, 5), "diff is symmetric")

    # 6. length mismatch is an error, not a silent pass
    try:
        diff(b"ab", b"abc")
        check(False, "length mismatch was accepted")
    except ValueError:
        pass

    # 7. ODJI_STAGE_DIR overrides the remote scratch path and is validated
    old_stage = os.environ.get("ODJI_STAGE_DIR")
    try:
        os.environ["ODJI_STAGE_DIR"] = "/data/local/odji"
        r = AdbReader(None, "s2_usb3_ctl", tmpdir="/tmp")
        check(r.DEV_TMP == "/data/local/odji/odji-quiet-probe.bin",
              f"stage override DEV_TMP={r.DEV_TMP!r}")
        os.environ["ODJI_STAGE_DIR"] = "/tmp/../bad"
        try:
            AdbReader(None, "s2_usb3_ctl", tmpdir="/tmp")
            check(False, "invalid ODJI_STAGE_DIR was accepted")
        except RuntimeError:
            pass
    finally:
        if old_stage is None:
            os.environ.pop("ODJI_STAGE_DIR", None)
        else:
            os.environ["ODJI_STAGE_DIR"] = old_stage

    if failures:
        print(f"quiet_window_probe selftest: {failures} FAILURE(S)")
        return 1
    print("quiet_window_probe selftest: ALL PASS (verdict logic and staging override only — no device)")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description="probe the 0x73340000 quiet window on the device")
    ap.add_argument("--tool", default=os.environ.get("ODJI_USB3_CTL", "s2_usb3_ctl"),
                    help="path to s2_usb3_ctl (default: $ODJI_USB3_CTL or PATH)")
    ap.add_argument("--adb", nargs="?", const="", default=None, metavar="SERIAL",
                    help="run the tool on the device through adb (optional serial) and pull "
                         "the readout; the normal bring-up stages /data/local/tmp/odji/s2_usb3_ctl")
    ap.add_argument("--samples", type=int, default=20)
    ap.add_argument("--interval-ms", type=int, default=100)
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args(argv)

    if a.selftest:
        return selftest()
    if a.samples < 2:
        ap.error("--samples must be at least 2 (a single sample cannot show a change)")

    try:
        if a.adb is not None:
            tool = a.tool
            if tool == "s2_usb3_ctl":
                # Same layout as the bring-up: $ODJI_STAGE_DIR/s2_usb3_ctl on the device.
                stage = os.environ.get("ODJI_STAGE_DIR", "/data/local/tmp/odji")
                tool = f"{stage.rstrip('/')}/s2_usb3_ctl"
            reader = AdbReader(a.adb or None, tool)
        else:
            reader = UsbReader(a.tool)
        res = run(reader, a.samples, a.interval_ms)
    except (RuntimeError, OSError) as e:
        print(f"quiet_window_probe: {e}", file=sys.stderr)
        return RC_FAILED

    if a.json:
        print(json.dumps(res, indent=2))
        return res["rc"]
    return report(res)


if __name__ == "__main__":
    raise SystemExit(main())
