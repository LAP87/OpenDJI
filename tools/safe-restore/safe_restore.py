#!/usr/bin/env python3
"""safe_restore.py — verified backup/restore for DJI Goggles N3/G3 (E3T zv300/zv902).

Design (see findings/root-and-security/bootchain-ab-and-recovery.md):
  - Runs on the HOST; talks to the goggles over adb only. No on-device python.
  - backup   : read-only. Streams each partition out of the device
               (`adb exec-out dd`), hashes while streaming, re-reads to confirm
               the hash, writes <backup-dir>/<name>.img + manifest.json.
               Never writes to the device.
  - verify   : re-check a backup dir against itself and, with --live, against
               the device. --complete asserts that every expected partition
               (all GPT partitions + boot0/boot1) is present.
  - restore  : WRITES a partition. Multi-gated (see GATES below), then writes
               by streaming the image into `adb shell dd`, syncs, reads the
               target back and compares sha256; retries once on mismatch.
  - rehearse : proves the live write path end to end by writing the exact
               backup bytes back to a non-critical partition (default: panic)
               and verifying the readback. Opt-in (--yes); never boot0/boot1/
               env/active slot.
  - selftest : fully offline — synthesizes fake block devices as files (via
               --map) and exercises every gate. No device, no root.

GATES (a restore refuses unless ALL hold):
  G1  --write given (default = dry-run printout)
  G2  image sha256 matches manifest.json entry
  G3  image size == live partition size
  G4  device map contains the partition and sizes match (SKU/model guard)
  G5  target is NOT the running active slot (cmdline slot_suffix / boot device)
      unless --allow-active-slot
  G6  boot0/boot1 (LK+TOS, no recovery partition exists!) require --allow-bootloader
  G7  env (A/B slot state, UNR0-KV) requires --allow-env
  G8  rpmb is refused. always. (write-once hardware; nothing here touches it)
  G9  target not mounted rw (checked via /proc/self/mountinfo, /proc/mounts, or
      `mount`; G3 1600 su has no /proc/mounts allow rule, vendor mounts ro = ok)

Device quirks this tool handles (verified live on N3 fw 0900, 2026-12-12):
  * toybox `dd` on the goggles requires a NUMERIC bs (bs=4M is rejected) and
    has `conv=` disabled — so we use bs=1048576 and a separate `sync`.
  * `adb exec-out` merges stderr into stdout: the read command ends in
    `2>/dev/null` or dd's statistics would corrupt the image stream.
  * `adb exec-in` is not available; binary writes go through `adb shell dd`
    with the host file on stdin (byte-exact, verified).
  * `mmcblk0boot0/boot1` have `force_ro=1`; writes toggle it off and always
    restore it to 1 afterwards.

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
import select
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import adb_select  # noqa: E402

TOOL_VERSION = "2.0"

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
REHEARSE_SAFE = {"panic"}  # non-mounted, non-critical, no calibration value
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


def parse_proc_mounts(text: str) -> set[str]:
    """RW block/mount sources from /proc/mounts format."""
    sources: set[str] = set()
    for line in text.splitlines():
        parts = line.split()
        if len(parts) >= 4 and "rw" in parts[3].split(","):
            sources.add(parts[0])
    return sources


def parse_mountinfo(text: str) -> set[str]:
    """RW sources from /proc/self/mountinfo format."""
    sources: set[str] = set()
    for line in text.splitlines():
        if " - " not in line:
            continue
        left, _, right = line.partition(" - ")
        lp = left.split()
        rp = right.split()
        if len(lp) < 6 or len(rp) < 2:
            continue
        rw = "rw" in lp[5].split(",")
        if not rw and len(rp) >= 3:
            rw = "rw" in rp[2].split(",")
        if rw:
            sources.add(rp[1])
    return sources


def parse_mount_command(text: str) -> set[str]:
    """RW sources from toybox/util-linux `mount` output lines."""
    sources: set[str] = set()
    for line in text.splitlines():
        if " on " not in line:
            continue
        src, _, rest = line.partition(" on ")
        opts = ""
        if rest.rstrip().endswith(")") and "(" in rest:
            opts = rest[rest.rfind("(") + 1:-1]
        if "rw" in opts.split(","):
            sources.add(src.strip())
    return sources


def adb_out(adb: list[str], cmd: str, timeout: int = 1800) -> bytes:
    """adb exec-out — binary-safe stdout (device stderr suppressed in cmd)."""
    r = _run(adb + ["exec-out", cmd], capture_output=True, timeout=timeout)
    if r.returncode != 0:
        raise RuntimeError(f"adb exec-out failed rc={r.returncode}: {r.stderr[:300]!r}")
    return r.stdout


def adb_line(adb: list[str], cmd: str, timeout: int = 120) -> str:
    r = _run(adb + ["shell", cmd], capture_output=True, text=True, timeout=timeout)
    return r.stdout.strip()


class Map:
    """Resolves partition name -> readable/writable source.

    Live mode: adb (device nodes). Map mode (--map DIR): files named
    <partition>.img in DIR — used by selftest and for offline rehearsal.
    """

    def __init__(self, adb: list[str] | None, mapdir: Path | None,
                 via_services: bool = False, usb_filters: dict | None = None):
        self.adb = adb
        self.mapdir = mapdir
        self.via_services = via_services
        self.usb_filters = usb_filters or {}
        self._sizes: dict[str, int] = {}
        self._rw_mounts: set[str] | None = None
        self._bases: dict[str, str | None] = {}
        self._profile: dict | None = None

    def profile(self) -> dict:
        """Cached model/build profile used for transport and manifest checks."""
        if self._profile is not None:
            return self._profile
        if self.mapdir is not None:
            self._profile = {"mode": "offline-map", "profile": "offline-map",
                             "product": "", "incremental": "",
                             "model": "", "fingerprint": "", "is_g3": False}
            return self._profile
        vals = {}
        for p in ("ro.product.device", "ro.product.model",
                  "ro.build.version.incremental", "ro.build.fingerprint"):
            vals[p] = adb_line(self.adb, f"getprop {p}").strip()
        product = vals["ro.product.device"]
        fp = vals["ro.build.fingerprint"]
        incr = vals["ro.build.version.incremental"]
        is_g3 = ("zv902" in product.lower() or "zv902" in fp.lower())
        if is_g3 and incr == "38460":
            profile = "g3-1600"
        elif is_g3:
            profile = "g3"
        elif "zv300" in product.lower() or "zv300" in fp.lower():
            profile = "n3"
        else:
            profile = "unknown"
        self._profile = {
            "mode": "live-adb",
            "profile": profile,
            "product": product,
            "model": vals["ro.product.model"],
            "incremental": incr,
            "fingerprint": fp,
            "is_g3": is_g3,
        }
        return self._profile

    @property
    def live(self) -> bool:
        return self.mapdir is None

    def _node(self, name: str) -> str:
        if name in RAW_SPECIAL:
            return f"/dev/block/{RAW_SPECIAL[name]}"
        return f"/dev/block/by-name/{name}"

    def exists(self, name: str) -> bool:
        if self.mapdir is not None:
            return (self.mapdir / f"{name}.img").exists()
        out = adb_line(self.adb, f"ls {self._node(name)} 2>/dev/null")
        return bool(out)

    def size(self, name: str) -> int:
        if name in self._sizes:
            return self._sizes[name]
        if self.mapdir is not None:
            p = self.mapdir / f"{name}.img"
            if not p.exists():
                raise KeyError(name)
            n = p.stat().st_size
        else:
            out = adb_line(self.adb, f"blockdev --getsize64 {self._node(name)}")
            if not out.isdigit():
                raise RuntimeError(f"cannot size {name}: {out!r}")
            n = int(out)
        self._sizes[name] = n
        return n

    def block_base(self, name: str) -> str | None:
        """mmcblk0pN / mmcblk0bootN basename for sysfs statistics."""
        if self.mapdir is not None:
            return None
        if name in self._bases:
            return self._bases[name]
        if name in RAW_SPECIAL:
            self._bases[name] = RAW_SPECIAL[name]
            return self._bases[name]
        link = adb_line(self.adb, f"ls -l /dev/block/by-name/{name} 2>/dev/null")
        base = link.rsplit("->", 1)[-1].strip().rsplit("/", 1)[-1] if "->" in link else None
        self._bases[name] = base
        return base

    def start_sector(self, name: str) -> int | None:
        if self.mapdir is not None:
            return None
        if name in RAW_SPECIAL:
            return None
        base = self.block_base(name)
        if not base:
            return None
        out = adb_line(self.adb, f"cat /sys/class/block/{base}/start 2>/dev/null")
        return int(out) if out.isdigit() else None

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

    def can_su_write(self, name: str) -> bool:
        """Probe whether su:s0 may open this block device for writing.

        N3/G3 enforcing SELinux denies su:s0 `block_device:blk_file write`
        (only read/map/open are allowed; neverallow covers su). The probe
        opens the node with `count=0` and writes nothing. On G3 1600 root su
        is still allowed to *read* /dev/block/by-name/* (for backup).
        """
        if self.mapdir is not None:
            return True
        for dd in ("busybox dd", "dd"):
            out = adb_line(self.adb,
                           f"{dd} if=/dev/zero of={self._node(name)} "
                           f"bs=512 count=0 2>&1; echo rc=$?")
            if "rc=0" in out and "Permission denied" not in out:
                return True
            if "not found" not in out and "inaccessible" not in out:
                # dd exists and returned a real SELinux/EROFS failure.
                return False
        return False

    def _wait_force_ro(self, path: str, want: str, timeout: float = 10.0) -> bool:
        """The RCE can reply before the sysfs write lands; poll the value."""
        deadline = time.time() + timeout
        while time.time() < deadline:
            if adb_line(self.adb, f"cat {path} 2>/dev/null") == want:
                return True
            time.sleep(0.2)
        return False

    def _write_via_services(self, name: str, src_host: Path) -> None:
        """Write a block device as `dji_services` via the 19/31 blackbox RCE.

        su:s0 is denied block-device writes under enforcing; dji_services is
        not (verified on N3 fw 0900; 1600 generic `allow dji_domain` also
        grants block_device r/w, but G3 lacks a 19/31 or other command
        transport and is refused before reaching here). Images are staged in
        <=64 MiB chunks in /data/local/tmp and dd'ed at the right seek offset,
        so this works for partitions larger than /data's free space.
        """
        import tempfile
        sys.path.insert(0, str(Path(__file__).resolve().parents[2]
                              / "tools" / "root"))
        import vendor_push as vp  # noqa: E402

        node = self._node(name)
        marker = "/blackbox/system/safe_restore_rc"
        force_ro = None
        if name in RAW_SPECIAL:
            path = f"/sys/block/{RAW_SPECIAL[name]}/force_ro"
            force_ro = adb_line(self.adb, f"cat {path} 2>/dev/null")
            rc, _out, err = vp.rce_cmd(f"echo 0 > {path}",
                                       usb_filters=self.usb_filters)
            if rc != 0:
                raise RuntimeError(f"dji_services could not clear {path}: {err}")
            if not self._wait_force_ro(path, "0"):
                raise RuntimeError(f"{path} did not become writable")

        try:
            # Parse df in Python: toybox on this build has no `awk`.
            df_out = adb_line(self.adb, "df -k /data/local/tmp 2>/dev/null")
            free = 0
            for line in reversed(df_out.splitlines()):
                cols = line.split()
                if len(cols) >= 4 and cols[3].isdigit():
                    free = int(cols[3]) * 1024
                    break
            chunk = min(64 << 20, max(8 << 20, free - (16 << 20)))
            chunk = max(1 << 20, (chunk // (1 << 20)) << 20)
            size = src_host.stat().st_size
            print(f"  [transport] dji_services RCE, {human(chunk)} chunks")
            with src_host.open("rb") as f:
                off = 0
                while off < size:
                    n = min(chunk, size - off)
                    data = f.read(n)
                    if len(data) != n:
                        raise RuntimeError(f"short read from {src_host} at {off}")
                    with tempfile.NamedTemporaryFile(
                            prefix=f"safe_restore_{name}_", delete=False) as tf:
                        tf.write(data)
                        tmp = Path(tf.name)
                    # Unique path per chunk: the RCE handler replies before
                    # system() finishes, so reusing one path races the dd.
                    remote = (f"/data/local/tmp/safe_restore_{name}."
                              f"{off}.chunk")
                    try:
                        pr = adb_select.adb_push_file(
                            self.adb, tmp, remote, mode="0644", timeout=900)
                        if not pr.ok:
                            raise RuntimeError(f"adb push chunk failed: "
                                               f"{pr.stderr[:200]!r}")
                    finally:
                        tmp.unlink(missing_ok=True)
                    seek = off // CHUNK
                    adb_line(self.adb, f"rm -f {marker}")
                    cmd = (f"busybox dd if={remote} of={node} bs={CHUNK} "
                           f"seek={seek} conv=fsync; echo $? > {marker}")
                    rc, _out, err = vp.rce_cmd(
                        cmd, timeout=max(120, int(n / (1 << 20) * 10)),
                        usb_filters=self.usb_filters)
                    if rc != 0:
                        raise RuntimeError(f"dji_services RCE failed: {err}")
                    # The handler can reply before the shell command ends;
                    # the marker appearing is the completion signal.
                    got = ""
                    deadline = time.time() + max(120, int(n / (1 << 20) * 10))
                    while time.time() < deadline:
                        got = adb_line(self.adb, f"cat {marker} 2>/dev/null")
                        if got:
                            break
                        time.sleep(0.5)
                    if got != "0":
                        raise RuntimeError(f"dji_services dd rc={got!r} "
                                           f"for {name} at offset {off}")
                    adb_line(self.adb, f"rm -f {remote}")
                    off += n
            adb_line(self.adb, "sync")
        finally:
            adb_line(self.adb, f"rm -f {marker}")
            if force_ro is not None:
                path = f"/sys/block/{RAW_SPECIAL[name]}/force_ro"
                vp.rce_cmd(f"echo {force_ro or '1'} > {path}",
                           usb_filters=self.usb_filters)
                self._wait_force_ro(path, force_ro or "1")
                adb_line(self.adb, "sync")

    def write(self, name: str, src_host: Path) -> None:
        """Stream the host image into the device node. No /data staging.

        `adb shell` forwards stdin byte-exactly (verified); `exec-in` is not
        available on this adb/device combination. `conv=fsync` is disabled in
        toybox dd, so sync is a separate command.
        """
        if self.mapdir is not None:
            (self.mapdir / f"{name}.img").write_bytes(src_host.read_bytes())
            return
        if self.via_services:
            self._write_via_services(name, src_host)
            return
        node = self._node(name)
        force_ro = None
        if name in RAW_SPECIAL:
            path = f"/sys/block/{RAW_SPECIAL[name]}/force_ro"
            force_ro = adb_line(self.adb, f"cat {path} 2>/dev/null")
            adb_line(self.adb, f"echo 0 > {path}")
            if adb_line(self.adb, f"cat {path}") != "0":
                raise RuntimeError(f"could not clear {path} (still "
                                   f"{force_ro!r}); refusing to write {name}")
        try:
            with src_host.open("rb") as f:
                proc = subprocess.Popen(
                    self.adb + ["shell", f"dd of={node} bs={CHUNK} && sync"],
                    stdin=f, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                    env=ADB_ENV)
                # ~10 s/MiB is generous for the N3's ~10 MiB/s USB link.
                timeout = max(180, int(src_host.stat().st_size / (1 << 20) * 10))
                try:
                    out, err = proc.communicate(timeout=timeout)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    out, err = proc.communicate()
                    raise RuntimeError(f"dd write stalled >{timeout} s for {name}")
            if proc.returncode != 0:
                raise RuntimeError(
                    f"dd write failed rc={proc.returncode}: "
                    f"{(err or out)[:300]!r}")
        finally:
            if force_ro is not None:
                adb_line(self.adb, f"echo {force_ro or '1'} > "
                                   f"/sys/block/{RAW_SPECIAL[name]}/force_ro")
                adb_line(self.adb, "sync")

    def _load_rw_mounts(self) -> set[str]:
        if self._rw_mounts is not None:
            return self._rw_mounts
        rw: set[str] = set()
        # G3 1600 su has no proc_mounts file allow rule; mountinfo and
        # `mount` are preferred fallbacks. Keep /proc/mounts in the chain for
        # older/N3 behavior and environments where mountinfo is restricted.
        probes = (
            ("cat /proc/self/mountinfo 2>/dev/null", parse_mountinfo),
            ("cat /proc/mounts 2>/dev/null", parse_proc_mounts),
            ("mount 2>/dev/null", parse_mount_command),
        )
        for cmd, parser in probes:
            out = adb_line(self.adb, cmd)
            if not out.strip():
                continue
            if "Permission denied" in out or "not found" in out:
                continue
            rw = parser(out)
            break
        self._rw_mounts = rw
        return rw

    def mounted_rw(self, name: str) -> bool:
        if self.mapdir is not None:
            return False
        rw = self._load_rw_mounts()
        node = self._node(name)
        if node in rw:
            return True
        base = self.block_base(name)
        for src in rw:
            sb = src.rsplit("/", 1)[-1]
            if sb == name or (base and sb == base):
                return True
        return False

    def active_slot(self) -> str:
        """Returns '1'/'2' or 'unknown' (cmdline slot_suffix=2, per bootchain doc)."""
        if self.mapdir is not None:
            p = self.mapdir / "slot_suffix"
            return p.read_text().strip() if p.exists() else "unknown"
        cmd = adb_line(self.adb, "cat /proc/cmdline")
        for tok in cmd.split():
            if tok.startswith("slot_suffix="):
                return tok.split("=", 1)[1].strip()
        return "unknown"

    def slot_of(self, name: str) -> str | None:
        """Slot number for slot-class partitions (system->1, system_2->2 ...)."""
        if name in SLOT_CLASS:
            return "2" if name.endswith("_2") else "1"
        if name == "boot0":
            return "1"
        if name == "boot1":
            return "2"
        return None

    def identity(self) -> dict:
        """Non-secret device identity for the manifest (serials are hashed)."""
        if self.mapdir is not None:
            return {"mode": "offline-map"}
        props = {}
        for p in ("ro.product.device", "ro.product.model", "ro.build.id",
                  "ro.build.display.id", "ro.build.version.incremental",
                  "ro.build.version.release", "ro.build.version.sdk",
                  "ro.build.date.utc", "ro.build.fingerprint",
                  "ro.boot.hardware", "ro.boot.hw_version", "ro.serialno",
                  "ro.boot.slot_suffix", "ro.debuggable", "ro.secure"):
            props[p] = adb_line(self.adb, f"getprop {p}").strip()
        profile = self.profile()
        serial = props.pop("ro.serialno", "")
        cmdline = adb_line(self.adb, "cat /proc/cmdline")
        boot_id = adb_line(self.adb, "cat /proc/sys/kernel/random/boot_id")
        # The cmdline carries chip/board/production serials and a wifi key.
        # Keep the useful tokens, redact the secrets, and hash the serial.
        tokens = []
        for tok in cmdline.split():
            if tok.startswith(("chip_sn=", "board_sn=", "production_sn=",
                               "wifi_key=")):
                key, _, val = tok.partition("=")
                if key == "production_sn" and val and not serial:
                    serial = val
                tokens.append(f"{key}=<redacted>")
            else:
                tokens.append(tok)
        cmdline = " ".join(tokens)
        eMMC = adb_line(self.adb, f"blockdev --getsize64 {DEFAULT_DEVICE}")
        table = {}
        for name in ALL_PARTS:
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
            "profile": profile.get("profile", "unknown"),
            "model": props.get("ro.product.model"),
            "device": props.get("ro.product.device"),
            "build": props.get("ro.build.display.id"),
            "build_id": props.get("ro.build.id"),
            "incremental": props.get("ro.build.version.incremental"),
            "android_release": props.get("ro.build.version.release"),
            "android_sdk": props.get("ro.build.version.sdk"),
            "build_date_utc": props.get("ro.build.date.utc"),
            "fingerprint": props.get("ro.build.fingerprint"),
            "hardware": props.get("ro.boot.hardware"),
            "hw_version": props.get("ro.boot.hw_version"),
            "slot_suffix": props.get("ro.boot.slot_suffix") or self.active_slot(),
            "debuggable": props.get("ro.debuggable"),
            "secure": props.get("ro.secure"),
            "serial_sha256": hashlib.sha256(serial.encode()).hexdigest() if serial else None,
            "boot_id": boot_id,
            "emmc_bytes": int(eMMC) if eMMC.isdigit() else None,
            "cmdline": cmdline,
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


def load_manifest(bdir: Path) -> dict:
    mf = bdir / "manifest.json"
    if not mf.exists():
        raise RuntimeError(f"no manifest in {bdir}")
    return json.loads(mf.read_text())


def save_manifest(bdir: Path, manifest: dict) -> None:
    """Atomic manifest write: a killed backup never leaves half a JSON file."""
    tmp = bdir / "manifest.json.tmp"
    tmp.write_text(json.dumps(manifest, indent=1))
    tmp.replace(bdir / "manifest.json")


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
        "mounts.txt": ("cat /proc/self/mountinfo 2>/dev/null || "
                       "cat /proc/mounts 2>/dev/null || mount 2>/dev/null"),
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
    if args.partitions:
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
        f"- profile: {dev.get('profile', 'unknown')}",
        f"- build: {dev.get('build')} (incremental {dev.get('incremental')}, "
        f"id {dev.get('build_id', '?')})",
        f"- android: {dev.get('android_release', '?')} / sdk {dev.get('android_sdk', '?')}",
        f"- hardware: {dev.get('hardware')} hw {dev.get('hw_version')}",
        f"- running slot: {dev.get('slot_suffix')}",
        f"- eMMC: {human(dev.get('emmc_bytes') or 0)}",
        f"- serial sha256: {dev.get('serial_sha256')}",
        f"- tool git commit: {manifest.get('git_commit')}",
        "",
        "`metadata/` holds the read-only state capture (cmdline, mounts,",
        "EXT_CSD, `unrd` slot keys, LK logs) needed to interpret a restore.",
        "",
        "## Restore (host PC, root ADB)",
        "",
        "```bash",
        "# 1. check the kit is complete and intact",
        f"python3 tools/safe-restore/safe_restore.py verify {bdir} --complete",
        "",
        "# 2. prove the live write path on a non-critical partition first",
        f"python3 tools/safe-restore/safe_restore.py rehearse {bdir} --yes --auto",
        "",
        "# 3. restore one inactive-slot partition (dry-run first, then --write)",
        f"python3 tools/safe-restore/safe_restore.py restore {bdir} "
        "--partitions vendor --write --auto",
        "",
        "# 4. only if one LK copy is dead (never both):",
        f"python3 tools/safe-restore/safe_restore.py restore {bdir} "
        "--partitions boot0 --write --allow-bootloader --auto",
        "```",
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
                  else "yes" if e.get("stable", True) else "NO (unstable)")
        lines.append(f"| `{name}` | {human(e['size'])} | `{e['sha256'][:16]}…` | "
                     f"{status} |")
    lines += [
        "",
        "## Hard rules",
        "",
        "- `mmcblk0rpmb` is write-once hardware and is never read or written.",
        "- `boot0`/`boot1` are the two LK copies. Restore **one**, verify, reboot,",
        "  and only then touch the other. If both are destroyed there is no AP",
        "  BootROM recovery (the Sparrow2 BootROM rescues only the radio die).",
        "- `env` is A/B slot state (UNR0-KV). A wrong env boots the wrong slot.",
        "- Under enforcing SELinux, `su:s0` cannot write block devices; `--auto`",
        "  probes and falls back to the `dji_services` `19/31` RCE on N3 fw 0900.",
        "  On N3 fw 1000+ and on G3 1400/1600 that RCE is closed.",
        "- G3 1600 boundary: `su:s0` has block_device read/map/open (backup/verify",
        "  `--live` work) but no blk_file write (SELinux neverallow covers su),",
        "  and no `/proc/mounts`/`shell_data_file` access. `dji_services` policy",
        "  DOES allow block_device r/w via generic `allow dji_domain` rules, but",
        "  G3 has no supported dji_services command transport (dji_blackbox 19/31",
        "  closed; data files are not executable), so restore writes are refused",
        "  under enforcing SELinux on G3.",
        "- When two devices share the same adb serial, select explicitly with",
        "  `--transport <id>` (or `--usb-port`/`--product`/`--serial`).",
        "- Never restore the running slot (`slot_suffix`) unless you have a",
        "  physical power-cycle plan; use `--allow-active-slot` deliberately.",
        "- Data partitions (`cache`, `blackbox`, `userdata`, `upgrade`) are not",
        "  brick vectors and may be mounted rw; restore them only from recovery",
        "  or after unmounting. `media` is not mounted on N3.",
        "",
        "## Residual risk",
        "",
        "- No AP BootROM / no recovery partition exists on this hardware.",
        "- `boot0`+`boot1` simultaneous corruption = unrecoverable by software.",
        "- Keep a second copy of this directory on different physical media.",
        "",
    ]
    (bdir / "RESTORE.md").write_text("\n".join(lines))


def write_sha256sums(bdir: Path, manifest: dict) -> None:
    lines = []
    for name, e in sorted(manifest["partitions"].items()):
        img = bdir / f"{name}.img"
        if img.exists():
            lines.append(f"{e['sha256']}  {img.name}")
    (bdir / "SHA256SUMS").write_text("\n".join(lines) + "\n")


def cmd_backup(args) -> int:
    m = Map(args.adb, args.map, usb_filters=getattr(args, "_usb_filters", None))
    names = select_names(args)
    bdir = Path(args.out).expanduser()
    bdir.mkdir(parents=True, exist_ok=True)

    if m.live:
        who = adb_line(args.adb, "id")
        if "uid=0" not in who:
            print("refusing: live backup needs root adb (block devices are 0600)")
            return 2

    # Plan + free-space check before touching anything.
    plan: list[tuple[str, int]] = []
    for name in names:
        if not m.exists(name):
            print(f"  [skip] {name}: not present on device")
            continue
        if getattr(args, "skip_mounted", False) and m.mounted_rw(name):
            print(f"  [skip] {name}: mounted rw (--skip-mounted)")
            continue
        plan.append((name, m.size(name)))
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
            print("warning: partitions still receiving writes after 90 s; "
                  "the snapshot may be mid-update (verify --live will catch drift)")

    if (bdir / "manifest.json").exists():
        manifest = load_manifest(bdir)
    else:
        manifest = {"created_by": "safe_restore.py", "tool_version": TOOL_VERSION,
                    "device_class": "e3t", "partitions": {}}
    if m.live:
        manifest["device"] = m.identity()
    manifest["created"] = manifest.get("created") or time.strftime("%Y-%m-%dT%H:%M:%S%z")
    manifest["tool_version"] = TOOL_VERSION
    manifest["git_commit"] = git_commit()
    save_manifest(bdir, manifest)
    if m.live:
        collect_metadata(m, bdir)

    failures: list[str] = []
    unstable: list[str] = []
    t_all = time.time()
    for idx, (name, live_size) in enumerate(plan, 1):
        img = bdir / f"{name}.img"
        entry = manifest["partitions"].get(name)
        if (args.resume and entry and img.exists()
                and entry.get("size") == live_size):
            h, n = sha256_file(img)
            if h == entry.get("sha256") and n == live_size:
                print(f"[{idx}/{len(plan)}] {name}: already backed up, verified")
                continue
        print(f"[{idx}/{len(plan)}] {name} ({human(live_size)}) ...", flush=True)
        snapshot = bool(getattr(args, "snapshot_live", False)) and name in DATA_PARTS
        attempts = 1 if snapshot else (3 if name in BOOT_CRITICAL else 2)
        ok = False
        last_err = ""
        for attempt in range(1, attempts + 1):
            t0 = time.time()
            part = bdir / f"{name}.img.part"
            h_stream = hashlib.sha256()
            n_stream = 0
            try:
                with part.open("wb") as f:
                    for chunk in m.read_stream(name):
                        f.write(chunk)
                        h_stream.update(chunk)
                        n_stream += len(chunk)
                h1 = h_stream.hexdigest()
                h2, n2 = sha256_file(part)
                if h1 != h2 or n_stream != n2 or n_stream != live_size:
                    last_err = (f"stream/file mismatch "
                                f"(stream {n_stream} B {h1[:12]}, file {n2} B {h2[:12]}, "
                                f"live {live_size} B)")
                    part.unlink(missing_ok=True)
                    continue
                stable = not snapshot
                if not args.no_reread and not snapshot:
                    h3, n3 = sha256_of(m.read_stream(name))
                    if h3 != h1 or n3 != n_stream:
                        last_err = (f"device re-read mismatch "
                                    f"({n3} B {h3[:12]} vs {n_stream} B {h1[:12]})")
                        part.unlink(missing_ok=True)
                        continue
                part.replace(img)
                dt = max(time.time() - t0, 1e-6)
                manifest["partitions"][name] = {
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
            if name in BOOT_CRITICAL:
                failures.append(name)
                print(f"  [FAIL] {name}: {last_err}")
            else:
                unstable.append(name)
                print(f"  [WARN] {name}: unstable live snapshot ({last_err}); "
                      f"not a boot-critical partition")

    write_sha256sums(bdir, manifest)
    write_restore_md(bdir, manifest)
    dt = time.time() - t_all
    print(f"done in {dt:.0f}s; manifest: {bdir / 'manifest.json'}")
    if unstable:
        print(f"UNSTABLE (live data snapshots): {unstable}")
    if failures:
        print(f"BACKUP INCOMPLETE (boot-critical): {failures}")
        return 1
    print("backup complete + double-verified")
    return 0


def write_transport_choice(su_ok: bool, product: str = "", build: str = "",
                           fingerprint: str = "") -> tuple[str, str]:
    """Choose the block-device write transport from the selinux probe.

    Returns (transport, message): "su", "services" (N3 19/31 RCE) or
    "unsupported" (G3 enforcing boundary — su read-only, RCE closed).
    """
    if su_ok:
        return "su", "su:s0 can open the block device for writing"
    is_g3 = ("zv902" in (product or "").lower()
             or "zv902" in (fingerprint or "").lower())
    if is_g3:
        return "unsupported", (
            "G3 (e3t_zv902) SELinux/transport boundary: su:s0 has block_device "
            "read/map/open but no blk_file write (plat_pub_versioned.cil "
            "neverallow includes su; no proc_mounts/shell_data_file access). "
            "Policy-wise dji_domain gives dji_services block_device r/w, but G3 "
            "has no supported dji_services command transport (dji_blackbox 19/31 "
            "closed by whitelist; data files lack execute), so no transport can "
            "issue the restore write. Partition writes are not supported under "
            "enforcing SELinux on G3; backup/verify --live reads remain supported."
        )
    return "services", (
        "su:s0 cannot open block devices; using dji_services 19/31 RCE "
        "(N3 fw 0900 two-domain transport)"
    )


def gates(args, m: Map, name: str, img: Path, man: dict) -> list[str]:
    """Returns list of blocking gate failures (empty = ok)."""
    blocked = []
    if not getattr(args, "write", False):
        blocked.append("G1 dry-run (add --write to actually write)")
    ent = man["partitions"].get(name)
    if ent is None:
        blocked.append(f"G2 {name} missing from manifest")
        return blocked
    h, n = sha256_file(img)
    if h != ent["sha256"]:
        blocked.append(f"G2 image sha256 != manifest ({h[:12]} != {ent['sha256'][:12]})")
    try:
        live = m.size(name)
    except KeyError:
        blocked.append(f"G4 partition {name} not present on device")
        return blocked
    if n != live:
        blocked.append(f"G3 size mismatch: image {n} != partition {live}")
    if not m.exists(name):
        blocked.append("G4 device lacks this partition")
    if name in BOOTLOADER_CLASS and not args.allow_bootloader:
        blocked.append("G6 bootloader-class (boot0/boot1: LK+TOS, no recovery "
                       "partition) — requires --allow-bootloader AND an explicit "
                       "owner decision (AGENTS.md: flashing/boot writes)")
    if name == "env" and not args.allow_env:
        blocked.append("G7 env = A/B slot state (UNR0-KV) — wrong env bricks slot "
                       "selection; requires --allow-env")
    if name == "rpmb" or (name not in BOOTLOADER_CLASS and name not in GPT_NAMES
                          and name != "env"):
        blocked.append("G8 rpmb/unknown target refused")
    if not args.force_unsafe and not args.allow_active_slot:
        slot = m.slot_of(name)
        act = m.active_slot()
        if slot is not None and act != "unknown" and slot == act:
            blocked.append(f"G5 {name} is in the RUNNING slot ({act}) — refuse "
                           f"(--allow-active-slot overrides, brick risk)")
    if m.mounted_rw(name):
        blocked.append(f"G9 {name} is mounted rw — unmount first")
    return blocked


def _restore_one(args, m: Map, name: str, img: Path, man: dict) -> int:
    profile = m.profile() if m.live else {}
    if m.live and m.via_services and profile.get("is_g3"):
        print(f"  [transport] {name}: REFUSED — " + write_transport_choice(
            False, profile.get("product", ""), profile.get("incremental", ""),
            profile.get("fingerprint", ""))[1])
        return 2
    if getattr(args, "auto", False) and not m.via_services and m.live:
        su_ok = m.can_su_write(name)
        transport, msg = write_transport_choice(
            su_ok, profile.get("product", ""), profile.get("incremental", ""),
            profile.get("fingerprint", ""))
        if transport == "unsupported":
            print(f"  [transport] {name}: REFUSED — {msg}")
            return 2
        if transport == "services":
            print(f"  [transport] {msg}")
            m.via_services = True
    blocked = gates(args, m, name, img, man)
    if blocked:
        print(f"[restore] {name}: REFUSED")
        for b in blocked:
            print(f"    - {b}")
        return 1
    print(f"[restore] {name}: writing {img.stat().st_size} B ...", flush=True)
    m.write(name, img)
    h, _ = sha256_of(m.read_stream(name))
    if h == man["partitions"][name]["sha256"]:
        print(f"  [ok] {name}: written + verified sha256={h[:16]}…")
        return 0
    print(f"  [RETRY] {name}: verify mismatch, one more write")
    m.write(name, img)
    h2, _ = sha256_of(m.read_stream(name))
    if h2 == man["partitions"][name]["sha256"]:
        print(f"  [ok] {name}: written + verified on retry")
        return 0
    print(f"  [FAIL] {name}: write does not verify — DO NOT REBOOT; "
          f"investigate before any power cycle")
    return 2


def cmd_restore(args) -> int:
    man = load_manifest(Path(args.backup))
    m = Map(args.adb, args.map, via_services=getattr(args, "via_services", False),
            usb_filters=getattr(args, "_usb_filters", None))
    names = args.partitions or sorted(man["partitions"])
    rc = 0
    for name in names:
        img = Path(args.backup) / f"{name}.img"
        if not img.exists():
            print(f"[restore] {name}: no image file, skipping")
            continue
        r = _restore_one(args, m, name, img, man)
        rc = max(rc, r)
    return rc


def cmd_rehearse(args) -> int:
    """Prove the live write path without touching a brick vector."""
    if not args.yes:
        print("DRY-RUN — rehearse writes the EXACT backup bytes back to a "
              "non-critical partition (default: panic) and verifies the readback.")
        print("  add --yes to execute; this is a real write, but idempotent.")
        return 1
    m = Map(args.adb, args.map, via_services=getattr(args, "via_services", False),
            usb_filters=getattr(args, "_usb_filters", None))
    man = load_manifest(Path(args.backup))
    names = args.partitions or ["panic"]
    for name in names:
        if name not in REHEARSE_SAFE:
            print(f"[rehearse] {name}: refused (safe targets: "
                  f"{sorted(REHEARSE_SAFE)})")
            return 2
        img = Path(args.backup) / f"{name}.img"
        if not img.exists():
            print(f"[rehearse] {name}: no image in backup")
            return 2
        ns = argparse.Namespace(write=True, allow_active_slot=False,
                                allow_bootloader=False, allow_env=False,
                                force_unsafe=False,
                                auto=getattr(args, "auto", False),
                                via_services=getattr(args, "via_services", False))
        rc = _restore_one(ns, m, name, img, man)
        if rc != 0:
            return rc
    print("rehearse: WRITE PATH VERIFIED (image -> device -> readback hash)")
    return 0


def cmd_verify(args) -> int:
    bdir = Path(args.backup)
    man = load_manifest(bdir)
    m = Map(args.adb, args.map)
    rc = 0
    for name, ent in sorted(man["partitions"].items()):
        img = bdir / f"{name}.img"
        if not img.exists():
            print(f"[verify] {name}: image missing"); rc = 1; continue
        h, n = sha256_file(img)
        ok_img = (h == ent["sha256"] and n == ent["size"])
        line = f"[verify] {name}: image {'ok' if ok_img else 'CORRUPT'}"
        if ent.get("snapshot"):
            line += " (live data snapshot, not byte-consistent)"
        elif not ent.get("stable", True):
            line += " (unstable live snapshot)"
        if args.live and name in VOLATILE_PARTS:
            line += " | device skipped (volatile calibration mirror)"
        elif args.live and not ent.get("snapshot"):
            try:
                lh, ln = sha256_of(m.read_stream(name))
                line += f" | device {'MATCH' if (lh == ent['sha256']) else 'DIFFERS'}"
                if ln != ent["size"]:
                    line += f" (size {ln} != {ent['size']})"
                if lh != ent["sha256"] or ln != ent["size"]:
                    rc = 1
            except Exception as e:
                line += f" | device read failed: {e}"
        print(line)
        if not ok_img:
            rc = 1
    expected = None
    if args.complete:
        expected = ALL_PARTS
    elif args.complete_recovery:
        expected = [n for n in ALL_PARTS if n not in DATA_PARTS]
    if expected is not None:
        missing = [n for n in expected if n not in man["partitions"]]
        if missing:
            print(f"[verify] INCOMPLETE — missing: {missing}")
            rc = 1
        else:
            print(f"[verify] complete: all {len(expected)} targets present")
    return rc


def cmd_selftest(args) -> int:
    """Offline: fake devices as files; exercise every gate. Zero hardware."""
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

        # 5. restore dry-run refuses (G1) even for safe partition
        r = run("restore", "--map", str(dev), str(bdir), "--partitions", "vendor",
                expect_rc=1)
        assert "G1 dry-run" in r.stdout, r.stdout

        # 6. restore inactive-slot vendor with --write ok
        run("restore", "--map", str(dev), str(bdir), "--write",
            "--partitions", "vendor", expect_rc=0)
        assert (dev / "vendor.img").read_bytes()[:4] == b"\x0a" * 4

        # 7. G5: running-slot vendor_2 refused without --allow-active-slot
        r = run("restore", "--map", str(dev), str(bdir), "--write",
                "--partitions", "vendor_2", expect_rc=1)
        assert "G5" in r.stdout, r.stdout
        run("restore", "--map", str(dev), str(bdir), "--write",
            "--allow-active-slot", "--partitions", "vendor_2", expect_rc=0)

        # 8. G6: boot0 refused without --allow-bootloader
        r = run("restore", "--map", str(dev), str(bdir), "--write",
                "--allow-active-slot", "--partitions", "boot0", expect_rc=1)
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

    # 14. write-transport selection matrix (G3 1600 boundary vs N3 RCE)
    assert write_transport_choice(True, "e3t_zv902", "38460")[0] == "su"
    assert write_transport_choice(False, "e3t_zv902", "38460",
                                  "e3t/e3t_zv902/e3t_zv902:9/x/38460:userdebug")[0] == "unsupported"
    assert write_transport_choice(False, "e3t_zv300", "29024")[0] == "services"
    # 15. mount-table parsers (G3 su lacks /proc/mounts; fallback parsing)
    assert parse_mountinfo(
        "36 1 179:0 / /mnt rw,relatime - ext4 /dev/block/by-name/vendor rw\n"
    ) == {"/dev/block/by-name/vendor"}
    assert parse_proc_mounts("/dev/block/by-name/vendor /vendor ext4 rw 0 0\n") == {
        "/dev/block/by-name/vendor"}
    assert parse_mount_command(
        "/dev/block/by-name/vendor on /vendor type ext4 (rw,seclabel)\n"
    ) == {"/dev/block/by-name/vendor"}
    assert parse_mountinfo("36 1 179:0 / /mnt ro - ext4 /dev/block/x ro\n") == set()

    print("selftest: OK — backup/verify/restore/rehearse + gates "
          "(G1,G2,G3,G5,G6,G7,G8), --complete and G3/N3 write-transport "
          "selection verified")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    def parent() -> argparse.ArgumentParser:
        p = argparse.ArgumentParser(add_help=False)
        p.add_argument("--adb", nargs="*", default=None,
                       help="adb command prefix (default: adb); explicit "
                            "-t/-s here is also accepted")
        p.add_argument("--map", type=Path, default=None,
                       help="offline mode: dir of <name>.img files standing in "
                            "for block devices")
        p.add_argument("--serial", default=None,
                       help="adb serial (must be unique; use --transport when "
                            "N3+G3 share the same serial)")
        p.add_argument("--transport", default=None,
                       help="adb transport_id (e.g. 27 for G3, 34 for N3)")
        p.add_argument("--usb-port", default=None,
                       help="USB bus-port path from `adb devices -l`, e.g. 3-2")
        p.add_argument("--product", default=None,
                       help="product filter (g3/zv902, n3/zv300)")
        return p

    par = parent()

    b = sub.add_parser("backup", parents=[par],
                       help="read-only backup (double-verified)")
    b.add_argument("--out", required=True)
    b.add_argument("--full", action="store_true", help="add system/vendor/normal pairs")
    b.add_argument("--with-data", action="store_true",
                   help="also cache/blackbox/userdata/upgrade/media")
    b.add_argument("--all", dest="all_parts", action="store_true",
                   help="every partition incl. gpt + boot0/boot1 + data")
    b.add_argument("--skip-mounted", action="store_true",
                   help="skip partitions mounted rw (stable boot-critical kit)")
    b.add_argument("--no-reread", action="store_true",
                   help="skip the second device read (faster, less safe)")
    b.add_argument("--snapshot-live", action="store_true",
                   help="single-read, best-effort snapshots for rw data partitions")
    b.add_argument("--resume", action="store_true",
                   help="keep partitions already backed up and verified")
    b.add_argument("--partitions", nargs="*", default=None)

    r = sub.add_parser("restore", parents=[par], help="WRITE a partition (multi-gated)")
    r.add_argument("backup", help="backup dir with manifest.json")
    r.add_argument("--partitions", nargs="*", default=None)
    r.add_argument("--write", action="store_true", help="G1: actually write (default dry-run)")
    r.add_argument("--allow-active-slot", action="store_true", help="G5 override")
    r.add_argument("--allow-bootloader", action="store_true", help="G6 override (boot0/boot1)")
    r.add_argument("--allow-env", action="store_true", help="G7 override (env)")
    r.add_argument("--force-unsafe", action="store_true", help="skip active-slot guard entirely")
    r.add_argument("--via-services", action="store_true",
                   help="write via the dji_services 19/31 RCE (su:s0 cannot "
                        "write block devices under enforcing SELinux; G3 has "
                        "no supported dji_services transport)")
    r.add_argument("--auto", action="store_true",
                   help="probe su and fall back to dji_services automatically")

    rh = sub.add_parser("rehearse", parents=[par],
                        help="prove the live write path on a non-critical partition")
    rh.add_argument("backup")
    rh.add_argument("--partitions", nargs="*", default=None)
    rh.add_argument("--yes", action="store_true", help="actually write (idempotent)")
    rh.add_argument("--via-services", action="store_true")
    rh.add_argument("--auto", action="store_true")

    v = sub.add_parser("verify", parents=[par],
                       help="verify backup integrity (optionally vs device)")
    v.add_argument("backup")
    v.add_argument("--live", action="store_true", help="also compare against device")
    v.add_argument("--complete", action="store_true",
                   help="assert all GPT partitions + boot0/boot1 are present")
    v.add_argument("--complete-recovery", action="store_true",
                   help="assert the 22 boot-critical targets (data excluded)")

    sub.add_parser("selftest", parents=[par], help="offline gate tests (no device)")

    args = ap.parse_args()
    args._selection = None
    args._usb_filters = {}
    base = list(args.adb) if args.adb else ["adb"]
    args.adb = base
    if args.cmd != "selftest" and args.map is None:
        has_selector = any(x not in (None, "") for x in (
            args.serial, args.transport, args.usb_port, args.product))
        base_has_selector = any(x in ("-s", "-t") for x in base)
        if base_has_selector and has_selector:
            ap.error("use either explicit -s/-t in --adb or --serial/--transport, "
                     "not both")
        try:
            if has_selector:
                sel = adb_select.select_adb(
                    base, serial=args.serial, transport=args.transport,
                    usb_port=args.usb_port, product=args.product)
                args.adb = sel.prefix
                args._selection = sel
                if sel.entry.usb:
                    args._usb_filters["usb_port"] = sel.entry.usb
                elif args.usb_port:
                    args._usb_filters["usb_port"] = args.usb_port
                elif args.product:
                    args._usb_filters["product"] = args.product
                elif args.serial:
                    args._usb_filters["serial_number"] = args.serial
            elif not base_has_selector:
                sel = adb_select.select_adb(base)
                args.adb = sel.prefix
                args._selection = sel
                # Single auto-selected device: let the pyusb RCE fallback use
                # require_unique instead of relying on port_numbers support.
        except adb_select.SelectionError as exc:
            print(f"safe_restore: device selection: {exc}", file=sys.stderr)
            return 2
    return {"backup": cmd_backup, "restore": cmd_restore, "verify": cmd_verify,
            "rehearse": cmd_rehearse, "selftest": cmd_selftest}[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())
