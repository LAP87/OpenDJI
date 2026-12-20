#!/usr/bin/env python3
"""safe_restore.py — verified backup/restore for DJI Goggles N3/G3 (E3T zv300/zv902).

Host-side backup and recovery checks. Use verify without --live for stored
kits, selftest for disposable fixtures, or recovery_simulator.py for faults.
Even a successful preflight cannot establish that an image will boot.

G1 explicit write and target list. G2 stable, intact source. G3 exact size.
G4 device identity and layout. G5 known inactive A/B slot. G6 no boot areas.
G7 explicit env decision. G8 known targets only. G9 no mounts or holders.
The complete request is checked before any write. Stop on first error.

Device quirks this tool handles (verified live on N3 fw 0900, 2026-12-12):
  * toybox `dd` on the goggles requires a NUMERIC bs (bs=4M is rejected) and
    has `conv=` disabled — so we use bs=1048576 and a separate `sync`.
  * `adb exec-out` merges stderr into stdout: the read command ends in
    `2>/dev/null` or dd's statistics would corrupt the image stream.
  * `adb exec-in` is not available; binary writes go through `adb shell dd`
    with the host file on stdin. The current policy has only offline tests.

Partition facts (committed): by-name = gpt, env, panic, factory, cali, meta_raw,
scp, scp_2, tos, tos_2, normal, normal_2, system, system_2, vendor, vendor_2,
factory_raw, cali_raw1, cali_raw2, cache, blackbox, userdata, upgrade, media
(mmcblk0p1..p24); OUTSIDE GPT: mmcblk0boot0/boot1 (4 MiB each, LK+TOS) and
mmcblk0rpmb. There is NO recovery partition — boot0/boot1 + env are the brick
vectors, hence their dedicated gates.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import select
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import BinaryIO

TOOL_VERSION = "2.1"
OBSERVATION_ERRORS = (OSError, RuntimeError, ValueError, subprocess.SubprocessError)

# by-name partition -> raw device node. boot0/boot1/rpmb are outside GPT.
DEFAULT_DEVICE = "/dev/block/mmcblk0"
CHUNK = 1 << 20  # toybox dd wants a number, not 1M/4M

# Everything that can brick the unit or is needed to rebuild it.
CRITICAL_SMALL = [
    "gpt", "boot0", "boot1", "env",
    "factory", "factory_raw", "cali", "cali_raw1", "cali_raw2",
    "meta_raw", "panic", "scp", "scp_2", "tos", "tos_2",
]
PAIRS = ["normal", "normal_2", "vendor", "vendor_2", "system", "system_2"]
DATA_PARTS = ["cache", "blackbox", "userdata", "upgrade", "media"]

GPT_NAMES = ["gpt", "env", "panic", "factory", "cali", "meta_raw", "scp", "scp_2",
             "tos", "tos_2", "normal", "normal_2", "system", "system_2",
             "vendor", "vendor_2", "factory_raw", "cali_raw1", "cali_raw2",
             "cache", "blackbox", "userdata", "upgrade", "media"]
RAW_SPECIAL = {"boot0": "mmcblk0boot0", "boot1": "mmcblk0boot1"}
# Bootloader first: if a long backup is interrupted, the LK copies are already safe.
ALL_PARTS = ["boot0", "boot1"] + GPT_NAMES
BOOT_CRITICAL = set(ALL_PARTS) - set(DATA_PARTS)

BOOTLOADER_CLASS = {"boot0", "boot1"}
SLOT_CLASS = {"system", "system_2", "vendor", "vendor_2", "normal", "normal_2",
              "scp", "scp_2", "tos", "tos_2"}
# Raw calibration mirrors that dji_sdrs_agent rewrites from /cali at boot.
# They are still backed up, but a live byte-identity assertion is meaningless.
VOLATILE_PARTS = {"cali_raw1", "cali_raw2"}

# The desktop AppImage environment can pollute LD_* and break adb's bundled
# libstdc++; strip those for every adb call (same fix as tools/rescue).
ADB_ENV = {k: v for k, v in os.environ.items()
           if not k.startswith(("LD_LIBRARY_PATH", "LD_PRELOAD"))}


def _run(cmd: list[str], **kw) -> subprocess.CompletedProcess:
    kw.setdefault("env", ADB_ENV)
    return subprocess.run(cmd, **kw)


def adb_out(adb: list[str], cmd: str, timeout: int = 1800) -> bytes:
    """adb exec-out — binary-safe stdout (device stderr suppressed in cmd)."""
    r = _run(adb + ["exec-out", cmd], capture_output=True, timeout=timeout)
    if r.returncode != 0:
        raise RuntimeError(f"adb exec-out failed rc={r.returncode}: {r.stderr[:300]!r}")
    return r.stdout


def adb_line(adb: list[str], cmd: str, timeout: int = 120) -> str:
    r = _run(adb + ["shell", cmd], capture_output=True, text=True, timeout=timeout)
    return r.stdout.strip()


def checked_line(adb: list[str], cmd: str) -> str:
    """Never interpret a failed observation as an empty list of hazards."""
    result = _run(adb + ["shell", cmd], capture_output=True, text=True, timeout=120)
    if result.returncode or result.stderr.strip():
        raise RuntimeError("could not read device state")
    return result.stdout.strip()


def parse_slot(cmdline: str, prop: str = "") -> str:
    """The E3T kernel reports numeric slots. Do not guess other conventions."""
    values = []
    for token in cmdline.split():
        key, _, value = token.partition("=")
        if key in {"androidboot.slot_suffix", "slot_suffix"}:
            values.append(value)
    if not values:
        return "unknown"
    if prop:
        values.append(prop)
    if len(set(values)) != 1 or values[0] not in {"1", "2"}:
        return "unknown"
    return values[0]


def mount_devices(text: str) -> dict[str, set[str]]:
    """Index mountinfo by kernel major:minor, including bind mounts."""
    devices = {}
    root = False
    for line in text.splitlines():
        left, _, right = line.partition(" - ")
        fields = left.split()
        if (len(fields) < 6 or len(right.split()) < 3
                or not re.fullmatch(r"[0-9]+:[0-9]+", fields[2])):
            raise ValueError("invalid mountinfo")
        flags = {"ro", "rw"}.intersection(fields[5].split(","))
        if len(flags) != 1:
            raise ValueError("ambiguous mount flags")
        devices.setdefault(fields[2], set()).update(flags)
        root |= fields[4] == "/"
    if not root:
        raise ValueError("missing root mount")
    return devices


class Map:
    """ADB block devices or a directory of regular offline fixture files."""

    def __init__(self, adb: list[str] | None, mapdir: Path | None):
        self.adb = adb
        self.mapdir = mapdir

    @property
    def live(self) -> bool:
        return self.mapdir is None

    def _node(self, name: str) -> str:
        if name in RAW_SPECIAL:
            return f"/dev/block/{RAW_SPECIAL[name]}"
        if self.live and name not in GPT_NAMES:
            raise ValueError("G8 unsupported device target")
        return f"/dev/block/by-name/{name}"

    def exists(self, name: str) -> bool:
        if self.mapdir is not None:
            path = self.mapdir / f"{name}.img"
            return path.is_file() and not path.is_symlink()
        node = self._node(name)
        return checked_line(self.adb, f"ls {node}") == node

    def size(self, name: str) -> int:
        if self.mapdir is not None:
            p = self.mapdir / f"{name}.img"
            if not p.exists():
                raise FileNotFoundError(name)
            n = p.stat().st_size
        else:
            out = checked_line(self.adb, f"blockdev --getsize64 {self._node(name)}")
            if not out.isdigit():
                raise RuntimeError(f"cannot size {name}: {out!r}")
            n = int(out)
        return n

    def block_base(self, name: str) -> str | None:
        """mmcblk0pN / mmcblk0bootN basename for sysfs statistics."""
        if self.mapdir is not None:
            return None
        if name in RAW_SPECIAL:
            return RAW_SPECIAL[name]
        link = checked_line(self.adb, f"readlink -f {self._node(name)}")
        expected = f"mmcblk0p{GPT_NAMES.index(name) + 1}"
        if link != f"/dev/block/{expected}":
            raise ValueError(f"{name} has unexpected block mapping")
        return expected

    def start_sector(self, name: str) -> int | None:
        if self.mapdir is not None:
            return None
        if name in RAW_SPECIAL:
            return None
        base = self.block_base(name)
        if not base:
            return None
        out = checked_line(self.adb, f"cat /sys/class/block/{base}/start")
        if not out.isdigit():
            raise ValueError(f"missing start sector for {name}")
        return int(out)

    def write_sectors(self, name: str) -> int | None:
        """Cumulative write-sector count from /sys/class/block/<base>/stat."""
        base = self.block_base(name)
        if not base:
            return None
        out = adb_line(self.adb, f"cat /sys/class/block/{base}/stat 2>/dev/null")
        parts = out.split()
        return int(parts[6]) if len(parts) > 6 and parts[6].isdigit() else None

    def read(self, name: str) -> bytes:
        """Full read into memory (selftest/offline only)."""
        if self.mapdir is not None:
            return (self.mapdir / f"{name}.img").read_bytes()
        return adb_out(self.adb, f"dd if={self._node(name)} bs={CHUNK} 2>/dev/null")

    def read_stream(self, name: str):
        """Streaming read generator (host-side hashing, live mode)."""
        if self.mapdir is not None:
            p = self.mapdir / f"{name}.img"
            require_file(p)
            with p.open("rb") as f:
                while True:
                    chunk = f.read(CHUNK)
                    if not chunk:
                        break
                    yield chunk
            return
        node = self._node(name)
        # 2>/dev/null is mandatory: exec-out merges stderr into stdout.
        proc = subprocess.Popen(
            self.adb + ["exec-out", f"dd if={node} bs={CHUNK} 2>/dev/null"],
            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, env=ADB_ENV)
        assert proc.stdout is not None
        try:
            while True:
                # A dead/suspended USB transport used to block here forever.
                if sys.platform == "win32":
                    chunk = proc.stdout.read(CHUNK)
                else:
                    ready, _, _ = select.select([proc.stdout], [], [], 180)
                    if not ready:
                        proc.kill()
                        raise RuntimeError(f"dd read stalled >180 s for {name} "
                                           f"(USB suspend or transport hang)")
                    chunk = proc.stdout.read(CHUNK)
                if not chunk:
                    break
                yield chunk
        finally:
            proc.stdout.close()
            try:
                rc = proc.wait(timeout=60)
            except subprocess.TimeoutExpired:
                proc.kill()
                rc = proc.wait()
            if rc != 0:
                raise RuntimeError(f"dd read failed rc={rc} for {name}")

    def write(self, name: str, src: BinaryIO) -> None:
        """One gated attempt. No boot-area toggles or fallback transport."""
        if name not in GPT_NAMES:
            raise ValueError("unsupported write target")
        if self.mapdir is not None:
            dest = self.mapdir / f"{name}.img"
            require_file(dest)
            with dest.open("r+b") as dst:
                shutil.copyfileobj(src, dst, CHUNK)
            return
        timeout = max(180, int(os.fstat(src.fileno()).st_size / CHUNK * 10))
        result = _run(self.adb + ["shell", f"dd of={self._node(name)} bs={CHUNK} && sync"],
                      stdin=src, capture_output=True, timeout=timeout)
        if result.returncode:
            raise RuntimeError(f"dd write failed rc={result.returncode}")

    def mount_state(self, name: str) -> set[str]:
        """Resolve the target and its holders, including dm stacks, afresh."""
        if self.mapdir is not None:
            return set()
        base = self.block_base(name)
        mounts = mount_devices(checked_line(self.adb, "cat /proc/self/mountinfo"))
        # A mount or mapping of the whole disk also covers this partition.
        todo = [base] if name in RAW_SPECIAL else [base, "mmcblk0"]
        seen = set()
        flags = set()
        while todo:
            block = todo.pop()
            if block in seen or not re.fullmatch(r"[A-Za-z0-9_-]+", block):
                raise ValueError("ambiguous block holder graph")
            seen.add(block)
            path = f"/sys/class/block/{block}"
            dev = checked_line(self.adb, f"cat {path}/dev")
            if not re.fullmatch(r"[0-9]+:[0-9]+", dev):
                raise ValueError("missing kernel device number")
            flags.update(mounts.get(dev, ()))
            holders = checked_line(self.adb, f"ls -1 {path}/holders").split()
            if holders:
                flags.add("held")
                todo.extend(holders)
        return flags

    def mounted_rw(self, name: str) -> bool:
        return "rw" in self.mount_state(name)

    def active_slot(self) -> str:
        if self.mapdir is not None:
            p = self.mapdir / "slot_suffix"
            if not p.is_file() or p.is_symlink():
                return "unknown"
            value = p.read_text().strip()
            return value if value in ("1", "2") else "unknown"
        return parse_slot(checked_line(self.adb, "cat /proc/cmdline"),
                          checked_line(self.adb, "getprop ro.boot.slot_suffix"))

    def slot_of(self, name: str) -> str | None:
        if name in SLOT_CLASS:
            return "2" if name.endswith("_2") else "1"
        return None  # The hardware boot selector is independent of Android.

    def identity(self, *, layout: bool = True) -> dict:
        """Non-secret device identity for the manifest (serials are hashed)."""
        if self.mapdir is not None:
            return {"mode": "offline-map"}
        props = {}
        for p in ("ro.product.device", "ro.product.model", "ro.build.display.id",
                  "ro.build.version.incremental", "ro.build.fingerprint",
                  "ro.boot.hardware", "ro.boot.hw_version", "ro.serialno",
                  "ro.boot.slot_suffix", "ro.debuggable", "ro.secure"):
            props[p] = checked_line(self.adb, f"getprop {p}")
        serial = props.pop("ro.serialno", "")
        cmdline = checked_line(self.adb, "cat /proc/cmdline")
        boot_id = adb_line(self.adb, "cat /proc/sys/kernel/random/boot_id")
        # The cmdline carries chip/board/production serials and a wifi key.
        # Keep only the fallback serial hash and parsed slot in the manifest.
        for tok in cmdline.split():
            if tok.startswith("production_sn=") and not serial:
                serial = tok.partition("=")[2]
        if serial.lower() in ("unknown", "none", "null") or not serial.strip("0"):
            serial = ""
        eMMC = checked_line(self.adb, f"blockdev --getsize64 {DEFAULT_DEVICE}")
        table = {}
        for name in (ALL_PARTS if layout else ()):
            try:
                table[name] = {
                    "node": self._node(name),
                    "size": self.size(name),
                    "start_sector": self.start_sector(name),
                    "mounted_rw": self.mounted_rw(name),
                }
            except Exception as exc:  # partition absent on this build
                table[name] = {"error": str(exc)}
        return {
            "mode": "live-adb",
            "model": props.get("ro.product.model"),
            "device": props.get("ro.product.device"),
            "build": props.get("ro.build.display.id"),
            "incremental": props.get("ro.build.version.incremental"),
            "fingerprint": props.get("ro.build.fingerprint"),
            "hardware": props.get("ro.boot.hardware"),
            "hw_version": props.get("ro.boot.hw_version"),
            "slot_suffix": parse_slot(cmdline, props["ro.boot.slot_suffix"]),
            "debuggable": props.get("ro.debuggable"),
            "secure": props.get("ro.secure"),
            "serial_sha256": hashlib.sha256(serial.encode()).hexdigest() if serial else None,
            "boot_id": boot_id,
            "emmc_bytes": int(eMMC) if eMMC.isdigit() else None,
            "partitions": table,
        }


def sha256_of(data_iter) -> tuple[str, int]:
    h = hashlib.sha256()
    n = 0
    for chunk in data_iter:
        h.update(chunk)
        n += len(chunk)
    return h.hexdigest(), n


def sha256_file(path: Path) -> tuple[str, int]:
    """Streaming file hash — never loads a partition-sized file into RAM."""
    h = hashlib.sha256()
    n = 0
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(CHUNK), b""):
            h.update(chunk)
            n += len(chunk)
    return h.hexdigest(), n


def require_file(path: Path) -> None:
    if path.is_symlink() or not path.is_file() or path.stat().st_nlink != 1:
        raise ValueError(f"expected a private regular file: {path.name}")


def check_names(names: list[str], *, fixtures: bool = False) -> None:
    if not isinstance(names, list) or not names:
        raise ValueError("empty target selection")
    for name in names:
        if not isinstance(name, str) or not re.fullmatch(r"[a-z0-9_]+", name):
            raise ValueError("G8 invalid partition name")
        if name not in ALL_PARTS and (not fixtures or "rpmb" in name):
            raise ValueError(f"G8 unsupported partition: {name}")
    if len(set(names)) != len(names):
        raise ValueError("duplicate partitions")


def unique_keys(items: list) -> dict:
    data = dict(items)
    if len(data) != len(items):
        raise ValueError("duplicate key in manifest")
    return data


def load_manifest(bdir: Path) -> dict:
    mf = bdir / "manifest.json"
    require_file(mf)
    man = json.loads(mf.read_text(), object_pairs_hook=unique_keys)
    if not isinstance(man, dict) or not isinstance(man.get("partitions"), dict):
        raise ValueError("invalid manifest")
    if not isinstance(man.get("device", {}), dict):
        raise ValueError("invalid device record")
    parts = man["partitions"]
    if parts:
        check_names(list(parts), fixtures=True)
    for name, entry in parts.items():
        if (not isinstance(entry, dict) or type(entry.get("size")) is not int
                or entry["size"] <= 0 or not isinstance(entry.get("sha256"), str)
                or not re.fullmatch(r"[0-9a-f]{64}", entry["sha256"])
                or type(entry.get("snapshot", False)) is not bool
                or (entry.get("stable") is not None and type(entry["stable"]) is not bool)):
            raise ValueError(f"invalid manifest entry for {name}")
    return man


def save_manifest(bdir: Path, manifest: dict) -> None:
    """Replace the manifest only after flushing a separate, complete file."""
    with tempfile.NamedTemporaryFile("w", dir=bdir, delete=False) as tmp:
        json.dump(manifest, tmp, indent=1)
        tmp.flush()
        os.fsync(tmp.fileno())
    Path(tmp.name).replace(bdir / "manifest.json")


def run_complete(man: dict, bdir: Path) -> bool:
    run = man.get("last_backup")
    if not isinstance(run, dict) or run.get("status") != "complete" or run.get("failed") != []:
        return False
    selected = run.get("requested")
    check_names(selected, fixtures=True)
    for key in ("reused", "skipped_mounted"):
        names = run.get(key)
        if not isinstance(names, list):
            return False
        if names:
            check_names(names, fixtures=True)
    return (set(run["reused"]).issubset(selected)
            and not set(run["skipped_mounted"]).intersection(selected)
            and set(selected) == set(man["partitions"])
            and not any(bdir.glob("*.img.part")))


def same_device(saved: dict, current: dict) -> bool:
    """Reject missing identifiers, different units, firmware or storage."""
    keys = ("model", "device", "hardware", "hw_version", "fingerprint", "incremental")
    return (saved.get("mode") == current.get("mode") == "live-adb"
            and all(isinstance(saved.get(k), str) and saved[k].strip()
                    and saved[k].lower() != "unknown" and saved[k] == current.get(k)
                    for k in keys)
            and isinstance(saved.get("serial_sha256"), str)
            and bool(re.fullmatch(r"[0-9a-f]{64}", saved["serial_sha256"]))
            and saved["serial_sha256"] == current.get("serial_sha256")
            and type(saved.get("emmc_bytes")) is int and saved["emmc_bytes"] > 0
            and saved["emmc_bytes"] == current.get("emmc_bytes"))


def wait_writes_quiet(m: Map, names: list[str], quiet: float = 2.0,
                      timeout: float = 90.0) -> bool:
    """Wait until the block devices stop receiving writes.

    N3's dji_sdrs_agent remounts /vendor rw at boot, re-links the selected
    Sparrow2 multi-type firmware and copies NVRAM into /cali, then remounts
    ro. A backup started during that window captures a consistent but
    pre-switch image; waiting for the write counters to settle avoids it.
    """
    if not m.live or not names:
        return True
    last = {n: m.write_sectors(n) for n in names}
    t0 = time.time()
    while time.time() - t0 < timeout:
        time.sleep(quiet)
        cur = {n: m.write_sectors(n) for n in names}
        if None in cur.values():
            return False
        if cur == last:
            return True
        last = cur
    return False


def git_commit() -> str | None:
    try:
        r = _run(["git", "-C", str(Path(__file__).resolve().parents[2]),
                  "rev-parse", "HEAD"], capture_output=True, text=True, timeout=5)
        return r.stdout.strip() or None
    except Exception:
        return None


def collect_metadata(m: Map, bdir: Path) -> None:
    """Read-only state capture that is not a partition image.

    Slot state, EXT_CSD, mounts and LK logs are what you need to interpret a
    restored partition set; they are cheap and never written to the device.
    """
    md = bdir / "metadata"
    md.mkdir(exist_ok=True)
    text = {
        "cmdline.txt": "cat /proc/cmdline",
        "partitions.txt": "cat /proc/partitions",
        "mounts.txt": "cat /proc/mounts",
        "getprop.txt": "getprop",
        "block_by_name.txt": "ls -l /dev/block/by-name/ 2>&1",
        "boot_force_ro.txt": ("for d in mmcblk0boot0 mmcblk0boot1; do "
                              "echo -n \"$d=\"; cat /sys/block/$d/force_ro; done"),
        "extcsd.txt": "mmc_utils extcsd read /dev/block/mmcblk0 2>&1",
        "unrd_slot.txt": "unrd -S 2>&1",
        "die_bootarea.txt": ("ls -l /vendor/modem_firmware/sparrow2/ 2>&1; "
                             "sha256sum /vendor/modem_firmware/sparrow2/bootarea.img "
                             "2>&1"),
    }
    for fn, cmd in text.items():
        try:
            (md / fn).write_text(adb_line(m.adb, cmd, timeout=120) + "\n")
        except Exception as exc:
            (md / fn).write_text(f"ERROR: {exc}\n")
    # UNR0 slot keys, one per line (the unrd CLI is live-verified).
    keys = ["boot.mode", "boot_partition1.slot", "boot_partition2.slot",
            "slot_1.status_active", "slot_1.status_bootable",
            "slot_1.status_successful", "slot_2.status_active",
            "slot_2.status_bootable", "slot_2.status_successful",
            "crash_counter", "wipe_counter", "bootrom_change_num",
            "slot_switched", "lk_log_num"]
    lines = []
    for k in keys:
        try:
            lines.append(f"{k} = {adb_line(m.adb, f'unrd -g {k}')}")
        except Exception as exc:
            lines.append(f"{k} = ERROR {exc}")
    (md / "unrd_keys.txt").write_text("\n".join(lines) + "\n")
    # Binary LK logs, if the CLI supports -b on this build.
    for i in range(1, 6):
        try:
            data = adb_out(m.adb, f"unrd -b lk_log_{i} 2>/dev/null")
            if data:
                (md / f"lk_log_{i}.bin").write_bytes(data)
        except Exception:
            pass


def human(n: int) -> str:
    for unit in ("B", "KiB", "MiB", "GiB"):
        if n < 1024 or unit == "GiB":
            return f"{n:.1f} {unit}" if unit != "B" else f"{n} B"
        n /= 1024.0
    return f"{n} B"


def select_names(args) -> list[str]:
    if args.partitions is not None:
        if args.all_parts or args.full or args.with_data:
            raise ValueError("use a single partition selection")
        return list(args.partitions)
    if getattr(args, "all_parts", False):
        names = list(ALL_PARTS)
    else:
        names = list(CRITICAL_SMALL)
        if args.full:
            names += PAIRS
        if args.with_data:
            names += DATA_PARTS
    # de-dupe, keep order
    seen = set()
    out = []
    for n in names:
        if n not in seen:
            seen.add(n)
            out.append(n)
    return out


def write_restore_md(bdir: Path, manifest: dict) -> None:
    dev = manifest.get("device", {})
    parts = manifest["partitions"]
    lines = [
        "# Recovery kit — DJI Goggles N3 / G3 (E3T)",
        "",
        f"- tool: safe_restore.py v{TOOL_VERSION}",
        f"- created: {manifest.get('created')}",
        f"- device: {dev.get('model')} / {dev.get('device')}",
        f"- build: {dev.get('build')} (incremental {dev.get('incremental')})",
        f"- hardware: {dev.get('hardware')} hw {dev.get('hw_version')}",
        f"- running slot: {dev.get('slot_suffix')}",
        f"- eMMC: {human(dev.get('emmc_bytes') or 0)}",
        f"- serial sha256: {dev.get('serial_sha256')}",
        f"- tool git commit: {manifest.get('git_commit')}",
        "",
        "`metadata/` holds the read-only state capture (cmdline, mounts,",
        "EXT_CSD, `unrd` slot keys, LK logs) needed to interpret a restore.",
        "",
        "## Verify offline",
        "",
        f"Run safe_restore.py verify on this directory with --complete for all {len(ALL_PARTS)} targets.",
        "Check the last backup status and keep a second copy on separate media.",
        "A matching digest alone cannot establish consistency, origin or bootability.",
        "Treat raw images and metadata as private.",
        "",
        "## Contents",
        "",
        "| partition | size | sha256 | stable |",
        "|---|---:|---|---|",
    ]
    for name in sorted(parts):
        e = parts[name]
        status = ("snapshot (rw)" if e.get("snapshot")
                  else "volatile mirror" if name in VOLATILE_PARTS
                  else "yes" if e.get("stable") else "unverified")
        lines.append(f"| `{name}` | {human(e['size'])} | `{e['sha256'][:16]}…` | "
                     f"{status} |")
    (bdir / "RESTORE.md").write_text("\n".join(lines))


def write_sha256sums(bdir: Path, manifest: dict) -> None:
    lines = []
    for name, e in sorted(manifest["partitions"].items()):
        img = bdir / f"{name}.img"
        if img.exists():
            lines.append(f"{e['sha256']}  {img.name}")
    (bdir / "SHA256SUMS").write_text("\n".join(lines) + "\n")


def cmd_backup(args) -> int:
    m = Map(args.adb, args.map)
    names = select_names(args)
    check_names(names, fixtures=not m.live)
    bdir = Path(args.out).expanduser()
    bdir.mkdir(parents=True, exist_ok=True)
    if not m.live and bdir.samefile(args.map):
        raise ValueError("the backup and fixture directories must be separate")
    # Do not let an existing link redirect generated files outside the kit.
    for path in [bdir / "metadata", bdir / "RESTORE.md", bdir / "SHA256SUMS"]:
        if path.is_symlink():
            raise ValueError(f"linked output: {path.name}")
        if path.is_file():
            require_file(path)
    if (bdir / "metadata").is_dir():
        for path in (bdir / "metadata").iterdir():
            require_file(path)

    if m.live:
        who = adb_line(args.adb, "id")
        if "uid=0" not in who:
            print("refusing: live backup needs root adb (block devices are 0600)")
            return 2

    # Plan + free-space check before touching anything.
    plan: list[tuple[str, int]] = []
    missing = []
    skipped = []
    for name in names:
        if not m.exists(name):
            missing.append(name)
            print(f"  [missing] {name}: not present on device")
            continue
        if getattr(args, "skip_mounted", False) and m.mounted_rw(name):
            skipped.append(name)
            print(f"  [skip] {name}: mounted rw (--skip-mounted)")
            continue
        size = m.size(name)
        if size <= 0:
            missing.append(name)
            print(f"  [missing] {name}: zero length")
            continue
        plan.append((name, size))
    if not plan:
        print("INCOMPLETE: no readable targets, existing kit unchanged")
        return 1
    total = sum(n for _, n in plan)
    if m.live:
        free = shutil.disk_usage(bdir).free
        need = int(total * 1.02) + (8 << 20)
        print(f"plan: {len(plan)} partitions, {human(total)}; "
              f"host free {human(free)}")
        if free < need:
            print(f"refusing: need {human(need)} free in {bdir}")
            return 2

    if m.live:
        watch = [n for n, _ in plan if n in BOOT_CRITICAL]
        if not wait_writes_quiet(m, watch):
            print("INCOMPLETE: cannot confirm quiet write counters, kit unchanged")
            return 1

    device = m.identity()
    if m.live and not same_device(device, device):
        raise ValueError("G4 incomplete source identity")
    requested = [n for n in names if n not in skipped]
    old = {}
    if (bdir / "manifest.json").exists() or (bdir / "manifest.json").is_symlink():
        old = load_manifest(bdir)
        previous = old.get("device", {})
        if (old.get("tool_version") != TOOL_VERSION
                or (m.live and not same_device(previous, device))
                or (not m.live and previous != device)):
            raise ValueError("cannot refresh an incompatible kit, use a fresh directory")
        if not set(old["partitions"]).issubset(requested):
            raise ValueError("partial refresh would mix scopes, use a fresh directory")

    run = {"status": "in_progress", "requested": requested, "skipped_mounted": skipped,
           "failed": missing, "reused": []}
    manifest = {"created_by": "safe_restore.py", "tool_version": TOOL_VERSION,
                "device_class": "e3t", "partitions": {}, "device": device,
                "created": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
                "git_commit": git_commit(), "last_backup": run}
    save_manifest(bdir, manifest)
    if m.live:
        collect_metadata(m, bdir)

    t_all = time.time()
    for idx, (name, live_size) in enumerate(plan, 1):
        img = bdir / f"{name}.img"
        entry = old.get("partitions", {}).get(name)
        part = bdir / f"{name}.img.part"
        snapshot = args.snapshot_live and name in DATA_PARTS
        stable = False if snapshot else None if args.no_reread else True
        if part.exists() or part.is_symlink():
            require_file(part)
            part.unlink()
            entry = None  # interrupted staging, read the source again
        if (args.resume and entry and img.exists() and entry["size"] == live_size
                and entry.get("stable") is stable and entry.get("snapshot") is snapshot
                and entry.get("start_sector") == m.start_sector(name)):
            require_file(img)
            h, n = sha256_file(img)
            if h == entry["sha256"] and n == live_size:
                print(f"[{idx}/{len(plan)}] {name}: reused local image, source not compared")
                run["reused"].append(name)
                manifest["partitions"][name] = entry
                save_manifest(bdir, manifest)
                continue
        print(f"[{idx}/{len(plan)}] {name} ({human(live_size)}) ...", flush=True)
        attempts = 1 if snapshot else (3 if name in BOOT_CRITICAL else 2)
        ok = False
        last_err = ""
        for attempt in range(1, attempts + 1):
            t0 = time.time()
            h_stream = hashlib.sha256()
            n_stream = 0
            try:
                with part.open("xb") as f:
                    for chunk in m.read_stream(name):
                        f.write(chunk)
                        h_stream.update(chunk)
                        n_stream += len(chunk)
                    f.flush()
                    os.fsync(f.fileno())
                h1 = h_stream.hexdigest()
                h2, n2 = sha256_file(part)
                if h1 != h2 or n_stream != n2 or n_stream != live_size:
                    last_err = (f"stream/file mismatch "
                                f"(stream {n_stream} B {h1[:12]}, file {n2} B {h2[:12]}, "
                                f"live {live_size} B)")
                    part.unlink(missing_ok=True)
                    continue
                if stable:
                    h3, n3 = sha256_of(m.read_stream(name))
                    if h3 != h1 or n3 != n_stream:
                        last_err = (f"device re-read mismatch "
                                    f"({n3} B {h3[:12]} vs {n_stream} B {h1[:12]})")
                        part.unlink(missing_ok=True)
                        continue
                dt = max(time.time() - t0, 1e-6)
                entry = {
                    "size": n_stream,
                    "sha256": h1,
                    "stable": stable,
                    "snapshot": snapshot,
                    "node": m._node(name),
                    "start_sector": m.start_sector(name),
                    "mounted_rw": m.mounted_rw(name),
                    "seconds": round(dt, 2),
                    "mb_per_s": round(n_stream / dt / (1 << 20), 2),
                }
                part.replace(img)
                manifest["partitions"][name] = entry
                save_manifest(bdir, manifest)
                print(f"  [ok] {h1[:16]}… {dt:.1f}s "
                      f"{n_stream / dt / (1 << 20):.1f} MiB/s")
                ok = True
                break
            except Exception as exc:
                last_err = f"{type(exc).__name__}: {exc}"
                part.unlink(missing_ok=True)
            if attempt < attempts:
                print(f"  [retry {attempt}/{attempts - 1}] {last_err}")
                time.sleep(1)
        if not ok:
            run["failed"].append(name)
            print(f"  [FAIL] {name}: {last_err}")

    if m.live:
        current = m.identity(layout=False)
        if (not same_device(device, current) or not device.get("boot_id")
                or device["boot_id"] != current.get("boot_id")):
            print("INCOMPLETE: device identity or boot changed during backup")
            return 1
    write_sha256sums(bdir, manifest)
    write_restore_md(bdir, manifest)
    success = (not run["failed"] and set(manifest["partitions"]) == set(requested)
               and not any(bdir.glob("*.img.part")))
    run["status"] = "complete" if success else "incomplete"
    save_manifest(bdir, manifest)
    print(f"done in {time.time() - t_all:.0f}s, manifest: {bdir / 'manifest.json'}")
    if not success:
        print(f"BACKUP INCOMPLETE: {run['failed']} or unfinished staging")
        return 1
    unverified = sum(entry["stable"] is not True for entry in manifest["partitions"].values())
    print(f"backup complete for {len(requested)} selected targets, "
          f"{len(run['reused'])} reused locally, {unverified} without confirmed second read")
    return 0


def gates(args, m: Map, name: str, img: Path, man: dict,
          source: BinaryIO | None = None) -> list[str]:
    """Collect all rejection reasons without opening a device for writing."""
    blocked = []
    if not args.write:
        blocked.append("G1 dry-run")
    if name not in ALL_PARTS:
        return blocked + ["G8 unsupported target"]
    if name in BOOTLOADER_CLASS:
        return blocked + ["G6 boot area refused, independent boot path unverified"]
    if name == "env" and not args.allow_env:
        blocked.append("G7 env contains slot state, requires --allow-env")
    ent = man["partitions"].get(name)
    if ent is None:
        return blocked + [f"G2 {name} missing from manifest"]
    if (ent.get("snapshot") is not False or ent.get("stable") is not True
            or ent.get("mounted_rw") is not False):
        blocked.append("G2 snapshot, mounted or unverified source")
    try:
        require_file(img)
        if source is None:
            h, n = sha256_file(img)
        else:
            h, n = sha256_of(iter(lambda: source.read(CHUNK), b""))
            source.seek(0)
    except (OSError, ValueError) as exc:
        return blocked + [f"G2 unavailable image: {exc}"]
    if h != ent["sha256"]:
        blocked.append("G2 image sha256 mismatch")
    if n != ent["size"]:
        blocked.append("G3 image size differs from manifest")

    try:
        if not m.exists(name):
            return blocked + ["G4 partition not found"]
        if n != m.size(name):
            blocked.append("G3 partition size mismatch")
        saved = man.get("device", {})
        if m.live:
            if not same_device(saved, m.identity(layout=False)):
                blocked.append("G4 missing or mismatched device identity")
            table = saved.get("partitions")
            layout = table.get(name) if isinstance(table, dict) else None
            start = m.start_sector(name)
            if (not isinstance(layout, dict) or type(start) is not int
                    or type(ent.get("start_sector")) is not int
                    or type(layout.get("start_sector")) is not int
                    or not (ent["start_sector"] == layout["start_sector"] == start)
                    or not (ent.get("node") == layout.get("node") == m._node(name))
                    or layout.get("size") != n or layout.get("mounted_rw") is not False):
                blocked.append("G4 missing or mismatched partition layout")
        else:
            require_file(m.mapdir / f"{name}.img")
            if saved.get("mode") != "offline-map" or img.parent.samefile(m.mapdir):
                blocked.append("G4 expected separate offline fixtures")
    except OBSERVATION_ERRORS as exc:
        blocked.append(f"G4 device check failed: {exc}")

    slot = m.slot_of(name)
    if slot is not None:
        try:
            active = m.active_slot()
            if active not in ("1", "2"):
                blocked.append("G5 unknown or conflicting running slot")
            elif slot == active:
                blocked.append(f"G5 {name} belongs to running slot {active}")
        except OBSERVATION_ERRORS as exc:
            blocked.append(f"G5 slot check failed: {exc}")
    try:
        if m.mount_state(name):
            blocked.append(f"G9 {name} mounted or held")
    except OBSERVATION_ERRORS as exc:
        blocked.append(f"G9 cannot rule out mounts or holders: {exc}")
    return blocked


def _restore_one(args, m: Map, name: str, img: Path, man: dict) -> int:
    # Hold the same descriptor through the final integrity check and copy.
    require_file(img)
    with img.open("rb") as source:
        return _write_checked(args, m, name, img, man, source)


def _write_checked(args, m: Map, name: str, img: Path, man: dict, source: BinaryIO) -> int:
    before = os.fstat(source.fileno())
    errors = gates(args, m, name, img, man, source)
    if errors:
        print(f"[restore] {name}: REFUSED {errors}")
        return 1
    entry = man["partitions"][name]
    expected = (entry["sha256"], entry["size"])
    if args.cmd == "rehearse" and sha256_of(m.read_stream(name)) != expected:
        print("[rehearse] target has changed, refusing to overwrite it")
        return 1
    after = img.stat()
    if (not os.path.samestat(before, after) or before.st_size != after.st_size
            or before.st_mtime_ns != after.st_mtime_ns or before.st_ctime_ns != after.st_ctime_ns):
        print("[restore] G2 source changed during preflight")
        return 1
    try:
        m.write(name, source)
        if sha256_of(m.read_stream(name)) != expected:
            raise RuntimeError("size or SHA-256 readback mismatch")
    except (Exception, KeyboardInterrupt) as exc:
        print(f"[restore] STOP {name}: {exc}. DO NOT REBOOT. No automatic retry.")
        return 2
    print(f"[restore] {name}: written and read back successfully")
    return 0


def cmd_restore(args) -> int:
    names = args.partitions
    check_names(names)
    if BOOTLOADER_CLASS.issubset(names):
        print("[restore] G6 both boot regions refused")
        return 1
    if args.auto or args.via_services:
        print("[restore] REFUSED: legacy transport selection is disabled")
        return 1
    bdir = Path(args.backup)
    man = load_manifest(bdir)
    if (man.get("tool_version") != TOOL_VERSION or man.get("created_by") != "safe_restore.py"
            or man.get("device_class") != "e3t" or not run_complete(man, bdir)):
        print("[restore] G2 incomplete or legacy kit, verification only")
        return 1
    m = Map(args.adb, args.map)
    if m.mapdir is not None and (m.mapdir / "manifest.json").exists():
        print("[restore] G4 refusing to overwrite a backup kit as a map")
        return 1
    if m.live:
        # Every command must use the same explicitly selected ADB transport.
        if not args.transport_id or args.transport_id < 1 or len(args.adb) != 1:
            print("[restore] G4 explicit ADB transport ID required")
            return 1
        m.adb = [*args.adb, "-t", str(args.transport_id)]
        if (man.get("device", {}).get("mode") != "live-adb" or man["last_backup"].get("reused") != []
                or any(name not in ALL_PARTS for name in man["partitions"])):
            print("[restore] G4 requires a single fresh device capture")
            return 1
        if (not verify_kit(bdir, man, m, compare=False, expected=BOOT_CRITICAL)
                or any(man["partitions"][n].get("stable") is not True
                       or man["partitions"][n].get("snapshot") is not False
                       for n in BOOT_CRITICAL)):
            print("[restore] G2 recovery kit failed verification")
            return 1
    blocked = False
    for name in names:
        errors = gates(args, m, name, bdir / f"{name}.img", man)
        if errors:
            blocked = True
            print(f"[restore] {name}: REFUSED {errors}")
    if blocked:
        return 1
    for name in names:
        rc = _restore_one(args, m, name, bdir / f"{name}.img", man)
        if rc:
            return rc
    return 0


def cmd_rehearse(args) -> int:
    if not args.yes:
        print("DRY-RUN: rehearsal requires explicit confirmation of a real write")
        return 1
    if args.partitions is None:
        args.partitions = ["panic"]
    if args.partitions != ["panic"]:
        print("[rehearse] refused: only panic is eligible")
        return 2
    args.write = True
    args.allow_env = False
    return cmd_restore(args)


def verify_kit(bdir: Path, man: dict, m: Map, *, compare: bool, expected=None) -> bool:
    parts = man["partitions"]
    if not parts:
        print("[verify] INCOMPLETE: empty manifest")
        return False
    offline = man.get("device", {}).get("mode") == "offline-map"
    check_names(list(parts), fixtures=not m.live or (offline and not compare))
    ok = True
    if "last_backup" in man or man.get("tool_version") == TOOL_VERSION:
        if not run_complete(man, bdir):
            print("[verify] INCOMPLETE: unfinished or inconsistent backup record")
            ok = False
    elif any(bdir.glob("*.img.part")):
        print("[verify] INCOMPLETE: staged image found")
        ok = False
    else:
        print("[verify] legacy kit, last run and stability unverified")
    for name, ent in sorted(parts.items()):
        img = bdir / f"{name}.img"
        expected_image = (ent["sha256"], ent["size"])
        try:
            require_file(img)
            valid = sha256_file(img) == expected_image
        except (OSError, ValueError):
            print(f"[verify] {name}: image missing or unreadable")
            ok = False
            continue
        ok &= valid
        line = f"[verify] {name}: image {'ok' if valid else 'CORRUPT'}"
        if ent.get("snapshot"):
            line += " (snapshot, consistency unknown)"
            if ent.get("stable") is True or name not in DATA_PARTS:
                line += " (contradictory metadata)"
                ok = False
        elif ent.get("stable") is None:
            line += " (not re-read or legacy)"
        elif not ent["stable"]:
            line += " (unstable)"
            ok = False
        if compare and (name in VOLATILE_PARTS or ent.get("snapshot")):
            line += " | device comparison skipped"
        elif compare:
            try:
                match = sha256_of(m.read_stream(name)) == expected_image
                line += f" | device {'MATCH' if match else 'DIFFERS'}"
                ok &= match
            except OBSERVATION_ERRORS as exc:
                line += f" | device read failed: {exc}"
                ok = False
        print(line)
    if expected is not None:
        missing = sorted(set(expected) - set(parts))
        if missing:
            print(f"[verify] INCOMPLETE: missing {missing}")
            ok = False
        if ok:
            print(f"[verify] complete: {len(expected)} required images match sizes and hashes")
    return ok


def cmd_verify(args) -> int:
    bdir = Path(args.backup)
    expected = ALL_PARTS if args.complete else BOOT_CRITICAL if args.complete_recovery else None
    return int(not verify_kit(bdir, load_manifest(bdir), Map(args.adb, args.map),
                              compare=args.live, expected=expected))


def cmd_selftest(args) -> int:
    """Offline smoke tests using disposable files."""
    with tempfile.TemporaryDirectory() as td:
        td = Path(td)
        dev = td / "dev"
        dev.mkdir()
        (dev / "slot_suffix").write_text("2")          # running slot 2
        parts = {
            "gpt": b"\x67" * (1 << 20),
            "boot0": b"\xa9" * (4 << 20), "boot1": b"\xb1" * (4 << 20),
            "env":   b"\xe0" * (16 << 20),
            "vendor_2": bytes(range(256)) * (32 << 10),   # 8 MiB, running slot
            "vendor":  b"\x0a" * (8 << 20),               # slot 1 = inactive
            "system_2": b"\x2f" * (2 << 20), "system": b"\x1f" * (2 << 20),
            "cali_raw1": b"\xc1" * (1 << 20),
            "panic": b"\x9a" * (1 << 20),
        }
        for name, data in parts.items():
            (dev / f"{name}.img").write_bytes(data)
        bdir = td / "backup"

        def run(*extra, expect_rc=None):
            cmd = [sys.executable, str(Path(__file__).resolve()), *extra]
            r = subprocess.run(cmd, capture_output=True, text=True,
                               encoding="utf-8", errors="replace", cwd=str(td),
                               env=ADB_ENV)
            if expect_rc is not None and r.returncode != expect_rc:
                print((r.stdout or "")[-2000:], (r.stderr or "")[-1000:])
                raise AssertionError(f"rc={r.returncode} expected {expect_rc}: {extra}")
            return r

        # 1. backup (map mode) — double-verified
        run("backup", "--map", str(dev), "--out", str(bdir),
            "--partitions", "gpt", "boot0", "env", "vendor", "vendor_2",
            "system_2", "cali_raw1", "panic", expect_rc=0)
        man = load_manifest(bdir)
        assert man["partitions"]["boot0"]["sha256"] == \
            hashlib.sha256(parts["boot0"]).hexdigest()
        assert (bdir / "RESTORE.md").exists() and (bdir / "SHA256SUMS").exists()

        # 2. verify clean
        run("verify", "--map", str(dev), str(bdir), expect_rc=0)

        # 3. --complete fails when targets are missing
        r = run("verify", "--map", str(dev), str(bdir), "--complete", expect_rc=1)
        assert "INCOMPLETE" in r.stdout, r.stdout

        # 4. tamper -> verify fails
        (bdir / "cali_raw1.img").write_bytes(b"\xc2" * (1 << 20))
        run("verify", "--map", str(dev), str(bdir), expect_rc=1)

        # 5. A dry run always refuses the write (G1)
        r = run("restore", "--map", str(dev), str(bdir), "--partitions", "vendor",
                expect_rc=1)
        assert "G1 dry-run" in r.stdout, r.stdout

        # 6. restore inactive-slot vendor with --write ok
        run("restore", "--map", str(dev), str(bdir), "--write",
            "--partitions", "vendor", expect_rc=0)
        assert (dev / "vendor.img").read_bytes()[:4] == b"\x0a" * 4

        # 7. G5: running-slot vendor_2 always refused
        r = run("restore", "--map", str(dev), str(bdir), "--write",
                "--partitions", "vendor_2", expect_rc=1)
        assert "G5" in r.stdout, r.stdout
        run("restore", "--map", str(dev), str(bdir), "--write",
            "--allow-active-slot", "--partitions", "vendor_2", expect_rc=1)

        # 8. G6: boot0 refused even with legacy flags
        r = run("restore", "--map", str(dev), str(bdir), "--write",
                "--allow-bootloader", "--partitions", "boot0", expect_rc=1)
        assert "G6" in r.stdout, r.stdout

        # 9. G7: env refused without --allow-env
        r = run("restore", "--map", str(dev), str(bdir), "--write",
                "--partitions", "env", expect_rc=1)
        assert "G7" in r.stdout, r.stdout

        # 10. G2: manifest mismatch refused (corrupt image, intact manifest)
        (bdir / "system_2.img").write_bytes(b"\x00" * (2 << 20))
        r = run("restore", "--map", str(dev), str(bdir), "--write",
                "--allow-active-slot", "--partitions", "system_2", expect_rc=1)
        assert "G2" in r.stdout, r.stdout

        # 11. G3: size mismatch refused
        (bdir / "vendor.img").write_bytes(b"\x0a" * (4 << 20))
        r = run("restore", "--map", str(dev), str(bdir), "--write",
                "--partitions", "vendor", expect_rc=1)
        assert "G3" in r.stdout, r.stdout

        # 12. restore puts tampered image back correctly (write+verify round trip)
        (bdir / "cali_raw1.img").write_bytes(parts["cali_raw1"])
        (dev / "cali_raw1.img").write_bytes(bytes(len(parts["cali_raw1"])))
        run("restore", "--map", str(dev), str(bdir), "--write",
            "--partitions", "cali_raw1", expect_rc=0)
        assert (dev / "cali_raw1.img").read_bytes() == parts["cali_raw1"]

        # 13. rehearse: only panic is allowed; dry-run refuses without --yes
        r = run("rehearse", "--map", str(dev), str(bdir), expect_rc=1)
        assert "DRY-RUN" in r.stdout, r.stdout
        run("rehearse", "--map", str(dev), str(bdir), "--yes", expect_rc=0)
        assert (dev / "panic.img").read_bytes() == parts["panic"]
        r = run("rehearse", "--map", str(dev), str(bdir), "--yes",
                "--partitions", "boot0", expect_rc=2)
        assert "refused" in r.stdout, r.stdout

    print("selftest: OK — backup/verify/restore/rehearse + gates "
          "(G1,G2,G3,G5,G6,G7) and --complete verified")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, allow_abbrev=False,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    def parent() -> argparse.ArgumentParser:
        p = argparse.ArgumentParser(add_help=False)
        p.add_argument("--adb", nargs="*", default=["adb"])
        p.add_argument("--map", type=Path, default=None,
                       help="offline mode: dir of <name>.img files standing in "
                            "for block devices")
        return p

    par = parent()

    b = sub.add_parser("backup", parents=[par], allow_abbrev=False,
                       help="read-only backup (double read by default)")
    b.add_argument("--out", required=True)
    b.add_argument("--full", action="store_true", help="add system/vendor/normal pairs")
    b.add_argument("--with-data", action="store_true",
                   help="also cache/blackbox/userdata/upgrade/media")
    b.add_argument("--all", dest="all_parts", action="store_true",
                   help="every partition incl. gpt + boot0/boot1 + data")
    b.add_argument("--skip-mounted", action="store_true",
                   help="exclude rw mounts from selected scope")
    b.add_argument("--no-reread", action="store_true",
                   help="skip the second device read (faster, less safe)")
    b.add_argument("--snapshot-live", action="store_true",
                   help="single-read snapshots for the five data partitions")
    b.add_argument("--resume", action="store_true",
                   help="reuse locally verified images without source comparison")
    b.add_argument("--partitions", action="extend", nargs="+", default=None)

    r = sub.add_parser("restore", parents=[par], allow_abbrev=False, help="WRITE a partition (multi-gated)")
    r.add_argument("backup", help="backup dir with manifest.json")
    r.add_argument("--partitions", action="extend", nargs="+", required=True)
    r.add_argument("--write", action="store_true", help="G1: actually write (default dry-run)")
    r.add_argument("--allow-env", action="store_true", help="G7: acknowledge slot state risk")
    for flag in ("--allow-active-slot", "--allow-bootloader", "--force-unsafe"):
        r.add_argument(flag, action="store_true", help="retired, cannot override safety gates")

    rh = sub.add_parser("rehearse", parents=[par], allow_abbrev=False, help="rewrite unchanged panic only")
    rh.add_argument("backup")
    rh.add_argument("--partitions", action="extend", nargs="+", default=None)
    rh.add_argument("--yes", action="store_true", help="confirm a real write")
    for parser in (r, rh):
        parser.add_argument("--transport-id", type=int, help="required for live preflight")
        for flag in ("--auto", "--via-services"):
            parser.add_argument(flag, action="store_true", help="retired, request will be refused")

    v = sub.add_parser("verify", parents=[par], allow_abbrev=False,
                       help="verify backup integrity (optionally vs device)")
    v.add_argument("backup")
    v.add_argument("--live", action="store_true", help="also compare against device")
    v.add_argument("--complete", action="store_true",
                   help="assert all GPT partitions + boot0/boot1 are present")
    v.add_argument("--complete-recovery", action="store_true",
                   help="assert the 21 boot-critical targets (data excluded)")

    sub.add_parser("selftest", parents=[par], allow_abbrev=False, help="offline gate tests (no device)")

    args = ap.parse_args()
    try:
        return {"backup": cmd_backup, "restore": cmd_restore, "verify": cmd_verify,
                "rehearse": cmd_rehearse, "selftest": cmd_selftest}[args.cmd](args)
    except OBSERVATION_ERRORS as exc:
        print(f"[{args.cmd}] REFUSED: {exc}")
        return 1


if __name__ == "__main__":
    sys.exit(main())
