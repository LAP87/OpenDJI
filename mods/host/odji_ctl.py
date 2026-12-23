#!/usr/bin/env python3
"""odji_ctl.py — the single control plane for odji-mods (host side).

One CLI for list/status/doctor/enable/disable/install/uninstall/start/stop/
apply/logs/adapters, plus the opt-in device boot hook (install-persist /
uninstall-persist). It wraps the existing implementation layer:

  * mods/host/install_mods.py   push loader + mods, session injection
  * mods/host/mod_toggle.py     enabled/<so> marker semantics
  * mods/host/field_daemon.py   host-side auto-M1 (not driven by this CLI)
  * mods/device/odji_agent.sh   on-device reconcile/start/stop/persist

Design rules (see mods/host/README-manager.md):
  * Python 3 stdlib only (tomllib on >=3.11, tiny fallback parser below).
  * Mutations are DRY-RUN BY DEFAULT; --apply is required to write.
  * adb device selection never guesses: 0 or >1 devices is an error unless
    --serial is given.
  * Serial numbers are masked as SERIAL in every output.
  * Exit codes: 0 ok, 2 usage, 3 no device, 4 unsupported device,
    5 partial failure.

MIT, original code. Own hardware only.
"""
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
from dataclasses import dataclass, field, replace
from pathlib import Path
from typing import Any, Iterable

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools" / "common"))
import adb_select  # noqa: E402

DEFAULT_MANIFEST = REPO / "mods" / "manifest.toml"
AGENT_SRC = REPO / "mods" / "device" / "odji_agent.sh"
ADAPTERS_DIR = Path(__file__).resolve().parent / "adapters"

EXIT_OK = 0
EXIT_USAGE = 2
EXIT_NO_DEVICE = 3
EXIT_UNSUPPORTED = 4
EXIT_PARTIAL = 5

VALID_TYPES = {"preload", "hook", "ui"}
VALID_RISK = {"low", "med", "high"}
MODEL_IDS = {"n3", "g2", "g3"}


# ---------------------------------------------------------------------------
# Errors
# ---------------------------------------------------------------------------
class CtlError(Exception):
    def __init__(self, code: int, message: str, detail: str = ""):
        super().__init__(message)
        self.code = code
        self.message = message
        self.detail = detail


# ---------------------------------------------------------------------------
# Manifest (tomllib + a deliberately small fallback for Python < 3.11)
# ---------------------------------------------------------------------------
def _strip_comment(line: str) -> str:
    out = []
    quote = None
    esc = False
    for ch in line:
        if esc:
            out.append(ch)
            esc = False
            continue
        if quote == '"' and ch == "\\":
            out.append(ch)
            esc = True
            continue
        if ch in ('"', "'"):
            if quote is None:
                quote = ch
            elif quote == ch:
                quote = None
            out.append(ch)
            continue
        if ch == "#" and quote is None:
            break
        out.append(ch)
    return "".join(out).strip()


def _split_top(text: str, sep: str = ",") -> list[str]:
    parts, buf, quote, esc, depth = [], [], None, False, 0
    for ch in text:
        if esc:
            buf.append(ch)
            esc = False
            continue
        if quote == '"' and ch == "\\":
            buf.append(ch)
            esc = True
            continue
        if ch in ('"', "'"):
            if quote is None:
                quote = ch
            elif quote == ch:
                quote = None
            buf.append(ch)
            continue
        if quote is None:
            if ch in "[{(":
                depth += 1
            elif ch in "]})":
                depth -= 1
            elif ch == sep and depth == 0:
                parts.append("".join(buf).strip())
                buf = []
                continue
        buf.append(ch)
    if "".join(buf).strip() or parts:
        parts.append("".join(buf).strip())
    return parts


def _parse_value(raw: str, lineno: int) -> Any:
    s = raw.strip()
    if not s:
        raise ValueError(f"line {lineno}: missing value")
    if s[0] == '"':
        if len(s) < 2 or s[-1] != '"':
            raise ValueError(f"line {lineno}: unterminated string")
        body = s[1:-1]
        return (body.replace("\\n", "\n").replace("\\t", "\t")
                .replace("\\r", "\r").replace('\\"', '"').replace("\\\\", "\\"))
    if s[0] == "'":
        if len(s) < 2 or s[-1] != "'":
            raise ValueError(f"line {lineno}: unterminated literal string")
        return s[1:-1]
    if s in ("true", "false"):
        return s == "true"
    if s.startswith("["):
        if not s.endswith("]"):
            raise ValueError(f"line {lineno}: unterminated array")
        inner = s[1:-1].strip()
        if not inner:
            return []
        return [_parse_value(p, lineno) for p in _split_top(inner) if p]
    try:
        return int(s, 0)
    except ValueError:
        pass
    raise ValueError(f"line {lineno}: unsupported TOML value {s!r}")


def _mini_toml(text: str) -> dict:
    """Parse the TOML subset used by manifest.toml.

    Supports [table] / [table.sub], key = string|bool|int|array. It raises on
    anything else instead of silently producing a wrong manifest.
    """
    root: dict[str, Any] = {}
    cur = root
    for lineno, original in enumerate(text.splitlines(), 1):
        line = _strip_comment(original)
        if not line:
            continue
        if line.startswith("[["):
            raise ValueError(f"line {lineno}: array-of-tables is not supported")
        if line.startswith("["):
            if not line.endswith("]"):
                raise ValueError(f"line {lineno}: malformed table header")
            name = line[1:-1].strip()
            parts = [p.strip().strip('"') for p in name.split(".") if p.strip()]
            cur = root
            for p in parts:
                nxt = cur.setdefault(p, {})
                if not isinstance(nxt, dict):
                    raise ValueError(f"line {lineno}: {p!r} is not a table")
                cur = nxt
            continue
        if "=" not in line:
            raise ValueError(f"line {lineno}: expected key = value")
        key, _, raw = line.partition("=")
        key = key.strip().strip('"')
        if not key:
            raise ValueError(f"line {lineno}: empty key")
        cur[key] = _parse_value(raw.strip(), lineno)
    return root


@dataclass
class Mod:
    id: str
    name: str
    path: str
    so: str
    build: str
    type: str
    devices: list[str]
    deps: list[str]
    risk: str
    default: bool
    needs_ui_restart: bool
    host_helper: str
    log: str
    description: str
    target: str = "ui"
    target_overrides: dict[str, str] = field(default_factory=dict)
    installable: bool = True

    @property
    def preload(self) -> bool:
        return self.type == "preload"

    def supports(self, model: str) -> bool:
        return model in self.devices

    def target_for(self, model: str) -> str:
        return self.target_overrides.get(model, self.target)


@dataclass
class Manifest:
    path: Path
    schema: int
    loader: str
    mods_dir: str
    state_dir: str
    preload_file: str
    intent_file: str
    index_file: str
    capabilities: dict
    devices: dict
    mods: dict[str, Mod]

    def defaults(self, model: str | None = None) -> list[str]:
        return [m.id for m in self.mods.values()
                if m.default and (model is None or m.supports(model))]

    def supported(self, model: str) -> list[Mod]:
        return [m for m in self.mods.values() if m.supports(model)]

    def for_model(self, model: str) -> "Manifest":
        """Apply per-model path overrides from [devices.<model>].

        G3 1400/1600 stages flat loader+mods and state under
        /data/local/odji (system_data_file) instead of /vendor +
        /data/local/tmp/odji.  Values not explicitly overridden are rebased
        from the global state dir when applicable."""
        info = self.devices.get(model, {})
        if not isinstance(info, dict):
            return self
        path_keys = ("loader", "mods_dir", "state_dir", "preload_file",
                     "intent_file", "index_file")
        if not any(k in info for k in path_keys):
            return self
        new_state = str(info.get("state_dir", self.state_dir))
        vals: dict[str, str] = {"state_dir": new_state}
        for key in path_keys:
            if key == "state_dir":
                continue
            if key in info:
                vals[key] = str(info[key])
            else:
                old = str(getattr(self, key))
                if old.startswith(self.state_dir + "/") or old == self.state_dir:
                    vals[key] = new_state + old[len(self.state_dir):]
                else:
                    vals[key] = old
        return replace(self, **vals)


def load_manifest(path: Path | str = DEFAULT_MANIFEST) -> Manifest:
    p = Path(path)
    if not p.is_file():
        raise CtlError(EXIT_PARTIAL, f"manifest not found: {p}")
    text = p.read_text(encoding="utf-8")
    try:
        try:
            import tomllib  # type: ignore
            data = tomllib.loads(text)
        except ImportError:
            data = _mini_toml(text)
    except Exception as exc:  # noqa: BLE001 - report parse errors uniformly
        raise CtlError(EXIT_PARTIAL, f"manifest parse failed ({p}): {exc}") from exc

    try:
        mods_raw = data["mods"]
        mods: dict[str, Mod] = {}
        for key, raw in mods_raw.items():
            if not isinstance(raw, dict):
                raise ValueError(f"[mods.{key}] is not a table")
            mid = str(raw.get("id", key))
            if mid != key:
                raise ValueError(f"[mods.{key}] id={mid!r} does not match table key")
            target_overrides = {
                str(k)[len("target_"):]: str(v)
                for k, v in raw.items()
                if str(k).startswith("target_")
                and str(k)[len("target_"):] in MODEL_IDS
            }
            m = Mod(
                id=mid,
                name=str(raw.get("name", mid)),
                path=str(raw.get("path", "")),
                so=str(raw.get("so", "")),
                build=str(raw.get("build", "")),
                type=str(raw.get("type", "hook")),
                devices=[str(x) for x in raw.get("devices", [])],
                deps=[str(x) for x in raw.get("deps", [])],
                risk=str(raw.get("risk", "high")),
                default=bool(raw.get("default", False)),
                needs_ui_restart=bool(raw.get("needs_ui_restart", True)),
                host_helper=str(raw.get("host_helper", "")),
                log=str(raw.get("log", "")),
                description=str(raw.get("description", "")),
                target=str(raw.get("target", "ui")),
                target_overrides=target_overrides,
                installable=bool(raw.get("installable", True)),
            )
            if m.type not in VALID_TYPES:
                raise ValueError(f"{mid}: type {m.type!r} not in {sorted(VALID_TYPES)}")
            if m.risk not in VALID_RISK:
                raise ValueError(f"{mid}: risk {m.risk!r} not in {sorted(VALID_RISK)}")
            if not m.devices or any(d not in MODEL_IDS for d in m.devices):
                raise ValueError(f"{mid}: devices must be a subset of {sorted(MODEL_IDS)}")
            if m.target not in ("ui", "dji_sys"):
                raise ValueError(f"{mid}: target must be ui or dji_sys")
            for omodel, otarget in m.target_overrides.items():
                if otarget not in ("ui", "dji_sys"):
                    raise ValueError(
                        f"{mid}: target_{omodel} must be ui or dji_sys")
            if m.installable and (not m.so or not m.build):
                raise ValueError(f"{mid}: installable mods need so + build")
            if m.host_helper and not (REPO / m.host_helper).exists():
                raise ValueError(f"{mid}: host_helper not found: {m.host_helper}")
            if m.path and not (REPO / m.path).is_dir():
                raise ValueError(f"{mid}: path not found: {m.path}")
            mods[mid] = m
        for m in mods.values():
            for dep in m.deps:
                if dep not in mods:
                    raise ValueError(f"{m.id}: unknown dep {dep!r}")
        return Manifest(
            path=p,
            schema=int(data.get("schema", 1)),
            loader=str(data.get("loader", "/vendor/libodji_loader.so")),
            mods_dir=str(data.get("mods_dir", "/vendor")),
            state_dir=str(data.get("state_dir", "/data/local/tmp/odji")),
            preload_file=str(data.get("preload_file",
                                     "/data/local/tmp/odji/preload.list")),
            intent_file=str(data.get("intent_file",
                                    "/data/local/tmp/odji/mods.enabled")),
            index_file=str(data.get("index_file",
                                   "/data/local/tmp/odji/mods.index")),
            capabilities=dict(data.get("capabilities", {})),
            devices=dict(data.get("devices", {})),
            mods=mods,
        )
    except KeyError as exc:
        raise CtlError(EXIT_PARTIAL, f"manifest missing key: {exc}") from exc
    except ValueError as exc:
        raise CtlError(EXIT_PARTIAL, f"manifest invalid: {exc}") from exc


# ---------------------------------------------------------------------------
# adb wrapper
# ---------------------------------------------------------------------------
class Adb:
    def __init__(self, serial: str | None, dry_run: bool,
                 prefix: list[str] | None = None):
        self.serial = serial
        self.dry_run = dry_run
        self.prefix = list(prefix) if prefix else None
        self.binary = os.environ.get("ODJI_ADB", "adb")

    def _base(self) -> list[str]:
        if self.prefix:
            return list(self.prefix)
        cmd = [self.binary]
        if self.serial:
            cmd += ["-s", self.serial]
        return cmd

    def run(self, args: Iterable[str], timeout: int = 30,
            input_text: str | None = None) -> subprocess.CompletedProcess:
        cmd = self._base() + [str(a) for a in args]
        try:
            return subprocess.run(cmd, capture_output=True, text=True,
                                  timeout=timeout, input=input_text)
        except FileNotFoundError as exc:
            raise CtlError(EXIT_NO_DEVICE,
                           f"adb not found ({self.binary}); install android-tools "
                           "or set ODJI_ADB") from exc
        except subprocess.TimeoutExpired as exc:
            raise CtlError(EXIT_PARTIAL, f"adb timed out: {' '.join(cmd)}") from exc

    def shell(self, command: str, timeout: int = 30) -> str:
        r = self.run(["shell", command], timeout=timeout)
        return (r.stdout or "") + (r.stderr or "")

    def shell_rc(self, command: str, timeout: int = 30) -> tuple[int, str]:
        r = self.run(["shell", command], timeout=timeout)
        return r.returncode, ((r.stdout or "") + (r.stderr or ""))

    def push(self, local: Path | str, remote: str) -> subprocess.CompletedProcess:
        return self.run(["push", str(local), remote], timeout=120)

    def write_file(self, local: Path | str, remote: str,
                   mode: str = "0644") -> "adb_select.PushResult":
        return adb_select.adb_push_file(self._base(), str(local), remote,
                                        mode=mode, timeout=180)

    def write_text(self, remote: str, text: str,
                   mode: str = "0644") -> "adb_select.PushResult":
        with tempfile.NamedTemporaryFile("w", delete=False,
                                         encoding="utf-8") as f:
            f.write(text)
            tmp = f.name
        try:
            return self.write_file(tmp, remote, mode=mode)
        finally:
            try:
                os.unlink(tmp)
            except OSError:
                pass


def stable_device_key(serial: str) -> str:
    """A non-reversible key for local intent files (never the serial itself)."""
    return hashlib.sha256(serial.encode()).hexdigest()[:16]


@dataclass
class DeviceInfo:
    serial: str
    product: str
    fingerprint: str
    firmware: str
    model: str          # n3 | g3 | unknown
    name: str
    root: bool
    boot_id: str

    def public(self) -> dict:
        return {
            "present": True,
            "serial": "SERIAL",
            "product": self.product,
            "model": self.model,
            "name": self.name,
            "firmware": self.firmware,
            "fingerprint": self.fingerprint,
            "root": self.root,
        }


def _parse_devices(output: str) -> list[tuple[str, str]]:
    devs = []
    for line in output.splitlines():
        line = line.strip()
        if not line or line.startswith("List of devices") or line.startswith("*"):
            continue
        parts = line.split()
        if len(parts) >= 2:
            devs.append((parts[0], parts[1]))
    return devs


def _g3_allowed(args: argparse.Namespace) -> bool:
    if getattr(args, "allow_g3", False):
        return True
    return os.environ.get("ODJI_ALLOW_G3", "").lower() in ("1", "true", "yes")


def connect(manifest: Manifest, args: argparse.Namespace,
            dry_run: bool) -> tuple[DeviceInfo, Adb]:
    binary = os.environ.get("ODJI_ADB", "adb")
    try:
        sel = adb_select.select_adb(
            [binary],
            serial=getattr(args, "serial", None),
            transport=getattr(args, "transport", None),
            usb_port=getattr(args, "usb_port", None),
            product=getattr(args, "product", None))
    except adb_select.SelectionError as exc:
        raise CtlError(EXIT_NO_DEVICE, str(exc)) from exc
    serial = sel.serial
    adb = Adb(serial, dry_run, prefix=sel.prefix)
    product = adb.shell("getprop ro.product.device").strip().lower()
    fingerprint = adb.shell("getprop ro.build.fingerprint").strip()
    firmware = adb.shell("getprop ro.build.version.incremental").strip()
    idout = adb.shell("id").strip()
    boot_id = adb.shell("cat /proc/sys/kernel/random/boot_id 2>/dev/null").strip()
    root = "uid=0" in idout

    match = None
    for model, info in manifest.devices.items():
        products = [str(x).lower() for x in info.get("product", [])]
        if product in products:
            match = model
            break
    if match is None:
        fp = fingerprint.lower()
        if "e3t_zv300" in fp or "zv300" in fp:
            match = "n3"
        elif "e3t_zv900" in fp or "zv900" in fp:
            match = "g2"
        elif "e3t_zv902" in fp or "zv902" in fp:
            match = "g3"

    if match is None:
        raise CtlError(EXIT_UNSUPPORTED,
                       f"unsupported device (ro.product.device={product or '?'}); "
                       "expected ZV300/N3, ZV900/G2 or ZV902/G3")
    caps = manifest.capabilities
    if match == "g3":
        # G3 1600 host port is ready but kept behind the explicit bench flag
        # until live validation; --allow-g3 / ODJI_ALLOW_G3=1 opens it.
        if not _g3_allowed(args):
            raise CtlError(EXIT_UNSUPPORTED,
                           "Goggles 3 support is behind a capability flag; set "
                           "ODJI_ALLOW_G3=1 or pass --allow-g3 after the G3 bench "
                           "(1600 port path is /data/local/odji)")
    elif match == "g2" and not caps.get("g2", False):
        raise CtlError(EXIT_UNSUPPORTED,
                       "Goggles 2 (g2) capability is disabled in manifest: "
                       "duss-probe is statically symbol/header-compatible and "
                       "the /data/local/tmp/odji staging paths are recorded, "
                       "but no verified service-domain dji_sys launch/preload "
                       "path exists yet (live validation pending)")
    elif not caps.get(match, False):
        raise CtlError(EXIT_UNSUPPORTED, f"{match} capability disabled in manifest")

    args._serial_used = serial  # masked by main(); never printed raw
    args._selection = sel
    adb.model = match  # type: ignore[attr-defined]
    info = manifest.devices.get(match, {})
    return DeviceInfo(
        serial=serial,
        product=product,
        fingerprint=fingerprint,
        firmware=firmware,
        model=match,
        name=str(info.get("name", match)),
        root=root,
        boot_id=boot_id,
    ), adb


# ---------------------------------------------------------------------------
# Device state (read-only)
# ---------------------------------------------------------------------------
@dataclass
class DeviceState:
    kill_switch: bool = False
    intent: list[str] | None = None
    enabled_markers: list[str] = field(default_factory=list)
    enabled_dir: bool = False
    installed: list[str] = field(default_factory=list)
    preload: str = ""
    loader_present: bool = False
    loader_tail: list[str] = field(default_factory=list)
    ui_pid: str = ""
    frames: str = ""

    def public(self) -> dict:
        return {
            "kill_switch": self.kill_switch,
            "intent": self.intent,
            "enabled_markers": sorted(self.enabled_markers),
            "enabled_dir": self.enabled_dir,
            "installed": sorted(self.installed),
            "preload": self.preload,
            "loader_present": self.loader_present,
            "loader_tail": self.loader_tail,
            "ui_pid": self.ui_pid,
            "frames": self.frames,
        }


def read_state(manifest: Manifest, adb: Adb) -> DeviceState:
    mf = manifest.for_model(getattr(adb, "model", None) or "n3")
    s = mf.state_dir
    st = DeviceState()
    st.kill_switch = adb.shell(f"test -f {shlex.quote(s)}/DISABLED && echo yes || echo no").strip() == "yes"
    intent_path = shlex.quote(mf.intent_file)
    intent_exists = adb.shell(f"test -f {intent_path} && echo yes || echo no").strip() == "yes"
    intent = adb.shell(f"cat {intent_path} 2>/dev/null || true")
    if intent_exists:
        # An existing but empty/comment-only file means "no mods" (not defaults).
        st.intent = [x for x in intent.split() if x and not x.startswith("#")]
    st.enabled_dir = adb.shell(f"test -d {shlex.quote(s)}/enabled && echo yes || echo no").strip() == "yes"
    listed = adb.shell(f"ls {shlex.quote(s)}/enabled 2>/dev/null || true")
    st.enabled_markers = [x.strip() for x in listed.splitlines() if x.strip()]
    inst = adb.shell(f"ls {shlex.quote(mf.mods_dir)}/*.so 2>/dev/null || true")
    st.installed = [Path(x.strip()).name for x in inst.splitlines() if x.strip()]
    st.preload = adb.shell(f"cat {shlex.quote(mf.preload_file)} 2>/dev/null || true").strip()
    st.loader_present = adb.shell(
        f"test -f {shlex.quote(mf.loader)} && echo yes || echo no").strip() == "yes"
    tail = adb.shell(f"tail -n 8 {shlex.quote(s)}/loader.log 2>/dev/null || true")
    st.loader_tail = [x for x in tail.splitlines() if x.strip()]
    st.ui_pid = adb.shell("pidof dji_glasses 2>/dev/null || true").strip()
    st.frames = adb.shell(f"cat {shlex.quote(s)}/frames 2>/dev/null || true").strip()
    return st


# ---------------------------------------------------------------------------
# Reconcile
# ---------------------------------------------------------------------------
def _marker(name: str) -> str:
    return name


def _preload_line(manifest: Manifest, ids: Iterable[str],
                  installed: set[str] | None = None,
                  model: str | None = None) -> str:
    """Build LD_PRELOAD.  When install-state is known, only installed .so
    files are listed: desired defaults whose build artifact is missing must
    not become a broken LD_PRELOAD entry (agent preflight would roll back)."""
    parts = [manifest.loader]
    for mid in ids:
        m = manifest.mods.get(mid)
        target = m.target_for(model) if (m and model) else (m.target if m else "")
        if not (m and m.preload and target == "ui"):
            continue
        if installed is not None and m.so not in installed:
            continue
        parts.append(f"{manifest.mods_dir}/{m.so}")
    return ":".join(parts)


def _index_text(manifest: Manifest, model: str) -> str:
    lines = ["# id\tso\tpreload\ttarget\ttype"]
    for m in manifest.supported(model):
        lines.append(f"{m.id}\t{m.so}\t{1 if m.preload else 0}\t"
                     f"{m.target_for(model)}\t{m.type}")
    return "\n".join(lines) + "\n"


def desired_ids(manifest: Manifest, model: str, state: DeviceState | None) -> list[str]:
    if state and state.intent is not None:
        ids = [x for x in state.intent if x in manifest.mods]
    else:
        ids = manifest.defaults(model)
    return [m.id for m in manifest.mods.values()
            if m.id in ids and m.supports(model) and m.installable]


def reconcile_plan(manifest: Manifest, model: str, desired: list[str],
                   state: DeviceState | None) -> list[dict]:
    actions = []
    s = manifest.state_dir
    actions.append({"action": "mkdir", "path": f"{s}/enabled",
                    "detail": "materialize the loader's enabled/ filter"})
    for m in manifest.supported(model):
        if not m.installable:
            continue
        p = f"{s}/enabled/{m.so}"
        if m.id in desired:
            actions.append({"action": "touch", "path": p,
                            "detail": f"enable {m.id}"})
        else:
            actions.append({"action": "rm", "path": p,
                            "detail": f"disable {m.id}" if state else "stay disabled"})
    actions.append({"action": "write", "path": manifest.intent_file,
                    "detail": "user intent (one id per line)"})
    actions.append({"action": "write", "path": manifest.index_file,
                    "detail": "id -> device filename mapping for odji_agent.sh"})
    installed = set(state.installed) if state else None
    actions.append({"action": "write", "path": manifest.preload_file,
                    "detail": _preload_line(manifest, desired, installed,
                                            model)})
    dji = [m for m in manifest.supported(model)
           if m.id in desired and m.target_for(model) == "dji_sys"]
    if dji:
        actions.append({"action": "write",
                        "path": f"{s}/preload.dji_sys.list",
                        "detail": "basenames: " + " ".join(m.so for m in dji)})
    return actions


def _write_remote(adb: Adb, remote: str, text: str, dry_run: bool) -> None:
    if dry_run:
        return
    r = adb.write_text(remote, text, mode="0644")
    if not r.ok:
        raise CtlError(EXIT_PARTIAL,
                       f"write failed for {remote}: {r.stderr.strip()[:500]}")


def apply_state(manifest: Manifest, model: str, desired: list[str],
                adb: Adb, state: DeviceState, dry_run: bool) -> list[str]:
    warnings = []
    if state.kill_switch and desired:
        raise CtlError(EXIT_PARTIAL,
                       "DISABLED kill switch is present; refusing to enable mods. "
                       f"Remove it explicitly: adb shell rm -f {manifest.state_dir}/DISABLED")
    if dry_run:
        return warnings
    s = manifest.state_dir
    r = adb.run(["shell", f"mkdir -p {shlex.quote(s)}/enabled"])
    if r.returncode != 0:
        raise CtlError(EXIT_PARTIAL, f"cannot create {s}/enabled: {r.stderr.strip()}")
    installed = set(state.installed)
    for m in manifest.supported(model):
        if not m.installable:
            continue
        marker = f"{s}/enabled/{m.so}"
        want = m.id in desired
        if want and m.so not in installed:
            warnings.append(f"{m.id}: {m.so} is not installed in {manifest.mods_dir}; "
                            f"run `odji_ctl.py install {m.id} --apply`")
        cmd = (f"touch {shlex.quote(marker)}" if want
               else f"rm -f {shlex.quote(marker)}")
        adb.run(["shell", cmd])
    _write_remote(adb, manifest.intent_file,
                  "\n".join(desired) + ("\n" if desired else ""), False)
    _write_remote(adb, manifest.index_file, _index_text(manifest, model), False)
    _write_remote(adb, manifest.preload_file,
                  _preload_line(manifest, desired, installed, model) + "\n",
                  False)
    dji = [m for m in manifest.supported(model)
           if m.id in desired and m.target_for(model) == "dji_sys"]
    if dji:
        _write_remote(adb, f"{s}/preload.dji_sys.list",
                      "\n".join(m.so for m in dji) + "\n", False)
    else:
        adb.run(["shell", f"rm -f {shlex.quote(s)}/preload.dji_sys.list"])
    return warnings


# ---------------------------------------------------------------------------
# Result envelope / masking
# ---------------------------------------------------------------------------
def envelope(command: str) -> dict:
    return {"ok": True, "command": command, "device": None,
            "warnings": [], "data": {}}


def mask_text(text: str, serial: str | None) -> str:
    if serial and text:
        return text.replace(serial, "SERIAL")
    return text


def mask_obj(obj: Any, serial: str | None) -> Any:
    if isinstance(obj, str):
        return mask_text(obj, serial)
    if isinstance(obj, list):
        return [mask_obj(x, serial) for x in obj]
    if isinstance(obj, dict):
        return {k: mask_obj(v, serial) for k, v in obj.items()}
    return obj


def emit(result: dict, as_json: bool) -> None:
    if as_json:
        print(json.dumps(result, indent=2, sort_keys=True))
        return
    if not result.get("ok"):
        err = result.get("error", {})
        print(f"ERROR ({err.get('code', '?')}): {err.get('message', '')}")
        if err.get("detail"):
            print(err["detail"])
        return
    cmd = result["command"]
    dev = result.get("device")
    data = result.get("data", {})
    for w in result.get("warnings", []):
        print(f"warning: {w}")
    if cmd == "list":
        print(f"{'id':28} {'type':8} {'risk':5} {'on':4} {'inst':4} devices")
        for m in data.get("mods", []):
            on = "-" if m.get("enabled") is None else ("yes" if m["enabled"] else "no")
            inst = "-" if m.get("installed") is None else ("yes" if m["installed"] else "no")
            print(f"{m['id']:28} {m['type']:8} {m['risk']:5} {on:4} {inst:4} "
                  f"{','.join(m['devices'])}")
        print(f"\n{len(data.get('mods', []))} mods in {data.get('manifest', {}).get('path')}")
        if dev:
            print(f"device: {dev['name']} ({dev['model']}, fw {dev['firmware'] or '?'})")
        else:
            print("device: not attached (manifest-only view)")
    elif cmd == "status":
        if dev:
            print(f"device:  {dev['name']}  model={dev['model']}  "
                  f"fw={dev['firmware'] or '?'}  root={'yes' if dev['root'] else 'no'}  serial=SERIAL")
        st = data.get("state", {})
        print(f"kill switch: {'SET (DISABLED)' if st.get('kill_switch') else 'clear'}")
        print(f"loader:      {'installed' if st.get('loader_present') else 'missing'} "
              f"({data.get('loader')})")
        print(f"intent:      {', '.join(st.get('intent') or []) or '(manifest defaults)'}")
        print(f"enabled:     {', '.join(st.get('enabled_markers') or []) or '(enabled/ absent -> all)'}")
        print(f"preload:     {st.get('preload') or '(none)'}")
        print(f"ui pid:      {st.get('ui_pid') or '(none visible)'}")
        if st.get("frames"):
            print(f"health:      {st['frames']}")
        if st.get("loader_tail"):
            print("loader.log (tail):")
            for line in st["loader_tail"]:
                print("  " + line)
    elif cmd == "doctor":
        for c in data.get("checks", []):
            print(f"[{'ok' if c['ok'] else '--'}] {c['name']}: {c['detail']}")
            if not c["ok"] and c.get("remedy"):
                print(f"      fix: {c['remedy']}")
        s = data.get("summary", {})
        print(f"\n{s.get('ok', 0)}/{s.get('total', 0)} checks ok")
    elif cmd == "apply":
        print(f"apply plan ({data.get('mode')}, model={data.get('model')}):")
        print("  desired: " + (", ".join(data.get("desired") or []) or "(none)"))
        for a in data.get("actions", []):
            print(f"  {a['action']:6} {a['path']}  # {a['detail']}")
        if data.get("mode") == "dry-run":
            print("\nDRY RUN — nothing written. Re-run with --apply to execute.")
    elif cmd in ("enable", "disable"):
        verb = "enable" if data.get("enabled") else "disable"
        print(f"{verb} {data.get('mod')} [{data.get('mode')}]")
        for a in data.get("actions", []):
            print(f"  {a['action']:6} {a['path']}")
        if data.get("mode") == "dry-run":
            print("DRY RUN — nothing written. Re-run with --apply.")
    elif cmd in ("install", "uninstall"):
        print(f"{cmd} {data.get('mod')} [{data.get('mode')}]")
        for f in data.get("files", []):
            print(f"  {f}")
        if data.get("command"):
            print("  command: " + " ".join(data["command"]))
        if data.get("mode") == "dry-run":
            print("DRY RUN — nothing written. Re-run with --apply.")
    elif cmd in ("start", "stop", "install-persist", "uninstall-persist"):
        print(f"{cmd} [{data.get('mode')}]")
        for a in data.get("actions", []):
            print(f"  {a}")
        if data.get("block"):
            print(data["block"])
        if data.get("mode") == "dry-run":
            print("DRY RUN — nothing written. Re-run with --apply.")
    elif cmd == "logs":
        for log in data.get("logs", []):
            print(f"== {log['path']} ==")
            print(log.get("content", ""))
    elif cmd == "adapters":
        for a in data.get("adapters", []):
            print(f"{a['name']:8} status={a['status']}")
            for p in a.get("paths", []):
                print(f"  path: {p}")
            if a.get("evidence"):
                print(f"  evidence: {a['evidence']}")
            if a.get("start"):
                print(f"  start: {a['start']}")
            if a.get("stop"):
                print(f"  stop: {a['stop']}")
    else:
        print(json.dumps(data, indent=2, sort_keys=True))


# ---------------------------------------------------------------------------
# Commands
# ---------------------------------------------------------------------------
def cmd_list(manifest: Manifest, args, apply_mode: bool) -> tuple[int, dict]:
    res = envelope("list")
    dev = adb = state = None
    try:
        dev, adb = connect(manifest, args, dry_run=True)
        if dev:
            manifest = manifest.for_model(dev.model)
        state = read_state(manifest, adb)
        res["device"] = dev.public()
    except CtlError as exc:
        if exc.code not in (EXIT_NO_DEVICE, EXIT_UNSUPPORTED):
            raise
        res["warnings"].append(exc.message)
    model = dev.model if dev else "n3"
    mods = []
    for m in manifest.mods.values():
        installed = None
        enabled = None
        if state is not None:
            installed = m.so in state.installed
            if not state.enabled_dir:
                enabled = installed
            else:
                enabled = m.so in state.enabled_markers
        mods.append({
            "id": m.id, "name": m.name, "type": m.type, "risk": m.risk,
            "devices": m.devices, "default": m.default, "so": m.so,
            "path": m.path, "installable": m.installable,
            "needs_ui_restart": m.needs_ui_restart, "deps": m.deps,
            "host_helper": m.host_helper, "log": m.log,
            "supported": m.supports(model),
            "installed": installed, "enabled": enabled,
        })
    res["data"] = {
        "manifest": {"path": str(manifest.path.relative_to(REPO))
                     if str(manifest.path).startswith(str(REPO)) else str(manifest.path),
                     "schema": manifest.schema, "count": len(manifest.mods),
                     "defaults": manifest.defaults(model)},
        "model": model,
        "mods": mods,
    }
    return EXIT_OK, res


def cmd_status(manifest: Manifest, args, apply_mode: bool) -> tuple[int, dict]:
    res = envelope("status")
    dev, adb = connect(manifest, args, dry_run=True)
    manifest = manifest.for_model(dev.model)
    state = read_state(manifest, adb)
    res["device"] = dev.public()
    res["data"] = {
        "state": state.public(),
        "loader": manifest.loader,
        "mods_dir": manifest.mods_dir,
        "state_dir": manifest.state_dir,
    }
    return EXIT_OK, res


def cmd_doctor(manifest: Manifest, args, apply_mode: bool) -> tuple[int, dict]:
    res = envelope("doctor")
    checks = []

    def check(name, ok, detail, remedy=""):
        checks.append({"name": name, "ok": bool(ok), "detail": detail,
                       "remedy": remedy})

    check("manifest", True, f"{len(manifest.mods)} mods, schema {manifest.schema}")
    adb_path = shutil.which(os.environ.get("ODJI_ADB", "adb"))
    check("adb binary", bool(adb_path), adb_path or "adb not on PATH",
          "install android-tools / `pkg install android-tools` in Termux")
    dev = None
    rc = EXIT_OK
    if adb_path:
        try:
            dev, adb = connect(manifest, args, dry_run=True)
            manifest = manifest.for_model(dev.model)
            check("device", True,
                  f"{dev.name} ({dev.model}), fw {dev.firmware or '?'}")
            check("device root", dev.root, "adb shell id is uid 0" if dev.root
                  else "adb shell is not root",
                  "use the N3 E420Z chain / G3 toolya; mods need root adb")
            st = read_state(manifest, adb)
            check("state dir", True, manifest.state_dir)
            check("loader", st.loader_present, manifest.loader,
                  "run `odji_ctl.py install <id> --apply` with build artifacts")
            check("kill switch", not st.kill_switch,
                  "DISABLED present" if st.kill_switch else "clear",
                  f"adb shell rm -f {manifest.state_dir}/DISABLED")
            res["device"] = dev.public()
            res["data"]["state"] = st.public()
            if not dev.root:
                rc = EXIT_PARTIAL
        except CtlError as exc:
            check("device", False, exc.message,
                  "connect the goggles over USB, authorize adb, then rerun doctor")
            rc = exc.code
    else:
        rc = EXIT_NO_DEVICE

    builds = sorted((REPO / "mods" / "build").glob("*.so")) \
        if (REPO / "mods" / "build").is_dir() else []
    check("build artifacts", bool(builds),
          f"{len(builds)} .so in mods/build" if builds
          else "mods/build is empty",
          "run `make docker` (or `make` with the NDK) in mods/")
    try:
        import curses  # noqa: F401
        check("curses (TUI)", True, "available")
    except Exception:  # noqa: BLE001
        check("curses (TUI)", False, "not available",
              "TUI will fall back to a text menu")
    check("persist hook", True,
          f"{manifest.capabilities.get('persist_status', 'unverified')} — "
          "install-persist is opt-in and removable")

    res["data"]["checks"] = checks
    ok = sum(1 for c in checks if c["ok"])
    res["data"]["summary"] = {"total": len(checks), "ok": ok,
                              "failed": len(checks) - ok}
    if rc != EXIT_OK:
        res["ok"] = False
    return rc, res


def cmd_apply(manifest: Manifest, args, apply_mode: bool) -> tuple[int, dict]:
    res = envelope("apply")
    dev = adb = state = None
    if apply_mode:
        dev, adb = connect(manifest, args, dry_run=False)
        manifest = manifest.for_model(dev.model)
        state = read_state(manifest, adb)
        res["device"] = dev.public()
    else:
        try:
            dev, adb = connect(manifest, args, dry_run=True)
            manifest = manifest.for_model(dev.model)
            state = read_state(manifest, adb)
            res["device"] = dev.public()
        except CtlError as exc:
            if exc.code not in (EXIT_NO_DEVICE, EXIT_UNSUPPORTED):
                raise
            res["warnings"].append(exc.message + " — showing manifest defaults")
    model = dev.model if dev else "n3"
    desired = desired_ids(manifest, model, state)
    actions = reconcile_plan(manifest, model, desired, state)
    warnings = apply_state(manifest, model, desired, adb, state, not apply_mode) \
        if adb and state else []
    res["warnings"].extend(warnings)
    res["data"] = {
        "mode": "apply" if apply_mode else "dry-run",
        "model": model,
        "desired": desired,
        "actions": actions,
    }
    return EXIT_OK, res


def _with_device_intent(manifest: Manifest, dev: DeviceInfo, adb: Adb,
                        mid: str, enabled: bool) -> tuple[list[str], DeviceState]:
    state = read_state(manifest, adb)
    current = state.intent if state.intent is not None else manifest.defaults(dev.model)
    ids = [x for x in current if x in manifest.mods]
    if enabled and mid not in ids:
        ids.append(mid)
    if not enabled:
        ids = [x for x in ids if x != mid]
    return ids, state


def _toggle(manifest: Manifest, args, mid: str, enabled: bool,
            apply_mode: bool) -> tuple[int, dict]:
    cmd = "enable" if enabled else "disable"
    res = envelope(cmd)
    if mid not in manifest.mods:
        raise CtlError(EXIT_USAGE, f"unknown mod id: {mid}")
    dev = adb = state = None
    if apply_mode:
        dev, adb = connect(manifest, args, dry_run=False)
        manifest = manifest.for_model(dev.model)
        state = read_state(manifest, adb)
        res["device"] = dev.public()
    else:
        try:
            dev, adb = connect(manifest, args, dry_run=True)
            manifest = manifest.for_model(dev.model)
            state = read_state(manifest, adb)
            res["device"] = dev.public()
        except CtlError as exc:
            if exc.code not in (EXIT_NO_DEVICE, EXIT_UNSUPPORTED):
                raise
            res["warnings"].append(exc.message + " — plan uses manifest defaults")
    model = dev.model if dev else "n3"
    if dev and not manifest.mods[mid].supports(model):
        raise CtlError(EXIT_UNSUPPORTED,
                       f"{mid} is not enabled for {model} in the manifest")
    if state is not None:
        desired, state = _with_device_intent(manifest, dev, adb, mid, enabled)
    else:
        desired = manifest.defaults(model)
        if enabled and mid not in desired:
            desired.append(mid)
        if not enabled:
            desired = [x for x in desired if x != mid]
    actions = reconcile_plan(manifest, model, desired, state)
    if adb and state:
        warnings = apply_state(manifest, model, desired, adb, state, not apply_mode)
        res["warnings"].extend(warnings)
    res["data"] = {
        "mod": mid,
        "enabled": enabled,
        "mode": "apply" if apply_mode else "dry-run",
        "desired": desired,
        "actions": actions,
    }
    return EXIT_OK, res


def cmd_enable(manifest: Manifest, args, apply_mode: bool) -> tuple[int, dict]:
    return _toggle(manifest, args, args.id, True, apply_mode)


def cmd_disable(manifest: Manifest, args, apply_mode: bool) -> tuple[int, dict]:
    return _toggle(manifest, args, args.id, False, apply_mode)


def cmd_install(manifest: Manifest, args, apply_mode: bool) -> tuple[int, dict]:
    res = envelope("install")
    mid = args.id
    if mid not in manifest.mods:
        raise CtlError(EXIT_USAGE, f"unknown mod id: {mid}")
    dev = adb = None
    if apply_mode:
        dev, adb = connect(manifest, args, dry_run=False)
        manifest = manifest.for_model(dev.model)
        res["device"] = dev.public()
    else:
        try:
            dev, adb = connect(manifest, args, dry_run=True)
            manifest = manifest.for_model(dev.model)
            res["device"] = dev.public()
        except CtlError as exc:
            if exc.code not in (EXIT_NO_DEVICE, EXIT_UNSUPPORTED):
                raise
            res["warnings"].append(exc.message + " — plan uses manifest defaults")
    m = manifest.mods[mid]
    if dev is not None and not m.supports(dev.model):
        raise CtlError(EXIT_UNSUPPORTED,
                       f"{mid} is not supported on {dev.model} "
                       f"(manifest devices={m.devices})")
    if not m.installable:
        raise CtlError(EXIT_USAGE, f"{mid} is diagnostic-only (installable=false)")
    build = REPO / "mods" / "build" / m.build
    loader = REPO / "mods" / "build" / "libodji_loader.so"
    files = [str(loader.relative_to(REPO)), str(build.relative_to(REPO))]
    missing = [f for f in (loader, build) if not f.is_file()]
    if missing:
        rel = ", ".join(str(p.relative_to(REPO)) for p in missing)
        msg = (f"build artifact missing: {rel}; run `make docker` (or `make`) "
               "in mods/ first")
        if apply_mode:
            raise CtlError(EXIT_PARTIAL, msg)
        res["warnings"].append(msg + " (dry run only)")
    command = [sys.executable, str(REPO / "mods" / "host" / "install_mods.py"),
               "--only", mid, "--no-restart", "--yes", "--i-own-this-device",
               "--dev-root", manifest.mods_dir, "--dev-state", manifest.state_dir]
    for flag, val in (("--serial", getattr(args, "serial", None)),
                      ("--transport", getattr(args, "transport", None)),
                      ("--usb-port", getattr(args, "usb_port", None)),
                      ("--product", getattr(args, "product", None))):
        if val:
            command += [flag, val]
    res["data"] = {"mod": mid, "mode": "apply" if apply_mode else "dry-run",
                   "files": files, "command": command}
    if not apply_mode:
        res["data"]["remote"] = [f"{manifest.mods_dir}/{m.so}",
                                 f"{manifest.state_dir}/mod_{mid}.json"]
        return EXIT_OK, res
    r = subprocess.run(command, capture_output=True, text=True, timeout=600)
    if r.returncode != 0:
        raise CtlError(EXIT_PARTIAL, f"install_mods.py failed for {mid}",
                       (r.stdout + r.stderr)[-2000:])
    state = read_state(manifest, adb)
    desired = desired_ids(manifest, dev.model, state)
    warnings = apply_state(manifest, dev.model, desired, adb, state, False)
    res["warnings"].extend(warnings)
    res["data"]["remote"] = [f"{manifest.mods_dir}/{m.so}",
                             f"{manifest.state_dir}/mod_{mid}.json"]
    return EXIT_OK, res


def cmd_uninstall(manifest: Manifest, args, apply_mode: bool) -> tuple[int, dict]:
    res = envelope("uninstall")
    mid = args.id
    if mid not in manifest.mods:
        raise CtlError(EXIT_USAGE, f"unknown mod id: {mid}")
    dev = adb = None
    if apply_mode:
        dev, adb = connect(manifest, args, dry_run=False)
        manifest = manifest.for_model(dev.model)
        res["device"] = dev.public()
    else:
        try:
            dev, adb = connect(manifest, args, dry_run=True)
            manifest = manifest.for_model(dev.model)
            res["device"] = dev.public()
        except CtlError as exc:
            if exc.code not in (EXIT_NO_DEVICE, EXIT_UNSUPPORTED):
                raise
            res["warnings"].append(exc.message + " — plan uses manifest defaults")
    m = manifest.mods[mid]
    targets = [f"{manifest.mods_dir}/{m.so}",
               f"{manifest.state_dir}/mod_{mid}.json",
               f"{manifest.state_dir}/enabled/{m.so}"]
    res["data"] = {"mod": mid, "mode": "apply" if apply_mode else "dry-run",
                   "files": [f"rm -f {p}" for p in targets]}
    if apply_mode:
        for p in targets:
            adb.run(["shell", f"rm -f {shlex.quote(p)}"])
        state = read_state(manifest, adb)
        desired = [x for x in desired_ids(manifest, dev.model, state) if x != mid]
        warnings = apply_state(manifest, dev.model, desired, adb, state, False)
        res["warnings"].extend(warnings)
        res["warnings"].append("loader and other mods are left installed; "
                               "remove them individually or power-cycle for stock")
    return EXIT_OK, res


def _agent_path(manifest: Manifest, adb: Adb, apply_mode: bool,
                persistent: bool) -> str:
    candidates = ["/data/dji/odji_agent.sh", f"{manifest.state_dir}/odji_agent.sh"]
    if not persistent:
        candidates = [f"{manifest.state_dir}/odji_agent.sh", "/data/dji/odji_agent.sh"]
    if not apply_mode:
        return candidates[0]
    if not AGENT_SRC.is_file():
        raise CtlError(EXIT_PARTIAL, f"agent source missing: {AGENT_SRC}")
    last = ""
    for remote in candidates:
        r = adb.write_file(AGENT_SRC, remote, mode="0755")
        if r.ok:
            return remote
        last = (r.stdout + r.stderr).strip()
    raise CtlError(EXIT_PARTIAL, "could not push odji_agent.sh to the device", last)


def cmd_start(manifest: Manifest, args, apply_mode: bool) -> tuple[int, dict]:
    res = envelope("start")
    dev = adb = state = None
    if apply_mode:
        dev, adb = connect(manifest, args, dry_run=False)
        manifest = manifest.for_model(dev.model)
        state = read_state(manifest, adb)
        res["device"] = dev.public()
        if state.kill_switch and not getattr(args, "clear_kill_switch", False):
            raise CtlError(EXIT_PARTIAL,
                           "DISABLED kill switch is present; pass "
                           "--clear-kill-switch to remove it and start")
        if getattr(args, "clear_kill_switch", False):
            adb.run(["shell", f"rm -f {shlex.quote(manifest.state_dir)}/DISABLED"])
    else:
        try:
            dev, adb = connect(manifest, args, dry_run=True)
            manifest = manifest.for_model(dev.model)
            state = read_state(manifest, adb)
            res["device"] = dev.public()
        except CtlError as exc:
            if exc.code not in (EXIT_NO_DEVICE, EXIT_UNSUPPORTED):
                raise
            res["warnings"].append(exc.message)
    actions = []
    if state and state.kill_switch and not getattr(args, "clear_kill_switch", False):
        actions.append("REFUSE: kill switch DISABLED is present")
    else:
        remote = _agent_path(manifest, adb, apply_mode, persistent=False) if adb else "/data/dji/odji_agent.sh"
        env = (f"ODJI_STATE_DIR={shlex.quote(manifest.state_dir)} "
               f"ODJI_MODS_DIR={shlex.quote(manifest.mods_dir)} "
               f"ODJI_LOADER={shlex.quote(manifest.loader)}")
        actions.append(f"push {AGENT_SRC.relative_to(REPO)} -> {remote}")
        actions.append(f"sh {remote} start   # {env}")
        actions.append("agent verifies loader.log + pid; on failure it restores stock")
        if apply_mode:
            r = adb.run(["shell", f"{env} sh {shlex.quote(remote)} start"],
                        timeout=90)
            out = (r.stdout + r.stderr).strip()
            if r.returncode != 0:
                raise CtlError(EXIT_PARTIAL, "odji_agent.sh start failed", out[-2000:])
            actions.append(out)
        res["warnings"].append(
            "plain adb runs as su:s0; the UI may lose DCS/network. Domain-preserving "
            "start needs odji-ui.sh from dji_services (blackbox RCE) — see "
            "analysis/n3-domain-preserving-injection-2026-12-03.md")
    res["data"] = {"mode": "apply" if apply_mode else "dry-run",
                   "actions": actions}
    return EXIT_OK, res


def cmd_stop(manifest: Manifest, args, apply_mode: bool) -> tuple[int, dict]:
    res = envelope("stop")
    adb = None
    dev = None
    if apply_mode:
        dev, adb = connect(manifest, args, dry_run=False)
        manifest = manifest.for_model(dev.model)
        res["device"] = dev.public()
    else:
        try:
            dev, adb = connect(manifest, args, dry_run=True)
            manifest = manifest.for_model(dev.model)
            res["device"] = dev.public()
        except CtlError as exc:
            if exc.code not in (EXIT_NO_DEVICE, EXIT_UNSUPPORTED):
                raise
            res["warnings"].append(exc.message)
    s = manifest.state_dir
    actions = [
        f"mkdir -p {s}",
        f"touch {s}/DISABLED   # loader kill switch",
        "pid=$(pidof dji_glasses); [ -n \"$pid\" ] && kill $pid",
        "setprop dji.glasses_service 1   # restart the stock UI",
    ]
    if apply_mode:
        adb.run(["shell", f"mkdir -p {shlex.quote(s)}"])
        adb.run(["shell", f"touch {shlex.quote(s)}/DISABLED"])
        adb.run(["shell", "pid=$(pidof dji_glasses); [ -n \"$pid\" ] && kill $pid || true"])
        adb.run(["shell", "setprop dji.glasses_service 1"])
    res["data"] = {"mode": "apply" if apply_mode else "dry-run",
                   "actions": actions,
                   "inverse": f"odji_ctl.py start --apply --clear-kill-switch"}
    return EXIT_OK, res


def cmd_logs(manifest: Manifest, args, apply_mode: bool) -> tuple[int, dict]:
    res = envelope("logs")
    dev, adb = connect(manifest, args, dry_run=True)
    manifest = manifest.for_model(dev.model)
    res["device"] = dev.public()
    if args.mod:
        if args.mod not in manifest.mods:
            raise CtlError(EXIT_USAGE, f"unknown mod id: {args.mod}")
        m = manifest.mods[args.mod]
        paths = [f"{manifest.state_dir}/{m.log}"] if m.log else []
    else:
        paths = [f"{manifest.state_dir}/loader.log"]
        for mid in desired_ids(manifest, dev.model, read_state(manifest, adb)):
            m = manifest.mods[mid]
            if m.log and m.log != "loader.log":
                paths.append(f"{manifest.state_dir}/{m.log}")
        paths = paths[:6]
    if args.follow:
        if args.json:
            raise CtlError(EXIT_USAGE, "--follow cannot be combined with --json")
        try:
            subprocess.run(adb._base() + ["shell",
                                          f"tail -n {args.lines} -f {shlex.quote(paths[0])}"])
        except KeyboardInterrupt:
            pass
        res["data"] = {"logs": [{"path": paths[0], "content": "(followed)"}]}
        return EXIT_OK, res
    logs = []
    for p in paths:
        content = adb.shell(f"tail -n {args.lines} {shlex.quote(p)} 2>/dev/null || true")
        logs.append({"path": p, "content": content.rstrip()})
    res["data"] = {"logs": logs}
    return EXIT_OK, res


# ---------------------------------------------------------------------------
# Adapters
# ---------------------------------------------------------------------------
class Probe:
    """Read-only interface handed to adapters (no vendor binaries)."""

    def __init__(self, manifest: Manifest, device: DeviceInfo, adb: Adb,
                 apply_mode: bool):
        self.manifest = manifest
        self.device = device
        self.adb = adb
        self.apply = apply_mode

    def shell(self, command: str) -> str:
        return self.adb.shell(command).strip()

    def exists(self, path: str) -> bool:
        return self.shell(f"test -e {shlex.quote(path)} && echo yes || echo no") == "yes"

    def run(self, command: str, timeout: int = 60) -> tuple[int, str]:
        r = self.adb.run(["shell", command], timeout=timeout)
        return r.returncode, (r.stdout + r.stderr).strip()


def _load_adapter(name: str):
    path = ADAPTERS_DIR / f"{name}.py"
    if not path.is_file():
        raise CtlError(EXIT_USAGE, f"unknown adapter: {name}")
    spec = importlib.util.spec_from_file_location(f"odji_adapter_{name}", path)
    mod = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    spec.loader.exec_module(mod)
    return mod


def cmd_adapters(manifest: Manifest, args, apply_mode: bool) -> tuple[int, dict]:
    res = envelope("adapters")
    names = [args.name] if getattr(args, "name", None) else ["e420z", "companion", "fpvos"]
    dev, adb = connect(manifest, args, dry_run=not apply_mode)
    manifest = manifest.for_model(dev.model)
    res["device"] = dev.public()
    probe = Probe(manifest, dev, adb, apply_mode)
    out = []
    for name in names:
        mod = _load_adapter(name)
        entry = mod.detect(probe)
        entry.setdefault("name", name)
        action = getattr(args, "start", False), getattr(args, "stop", False)
        if any(action):
            if action[0] and action[1]:
                raise CtlError(EXIT_USAGE, "pass only one of --start/--stop")
            fn = getattr(mod, "start" if action[0] else "stop")
            entry["invoke"] = fn(probe)
        out.append(entry)
    res["data"] = {"adapters": out, "mode": "apply" if apply_mode else "dry-run"}
    return EXIT_OK, res


# ---------------------------------------------------------------------------
# Persistence (opt-in, removable)
# ---------------------------------------------------------------------------
def _persist_command(manifest: Manifest, args, apply_mode: bool,
                     install: bool) -> tuple[int, dict]:
    cmd = "install-persist" if install else "uninstall-persist"
    res = envelope(cmd)
    dev = adb = None
    if apply_mode:
        dev, adb = connect(manifest, args, dry_run=False)
        manifest = manifest.for_model(dev.model)
        res["device"] = dev.public()
    else:
        try:
            dev, adb = connect(manifest, args, dry_run=True)
            manifest = manifest.for_model(dev.model)
            res["device"] = dev.public()
        except CtlError as exc:
            if exc.code not in (EXIT_NO_DEVICE, EXIT_UNSUPPORTED):
                raise
            res["warnings"].append(exc.message)
    if dev is not None and dev.model == "g3":
        raise CtlError(EXIT_UNSUPPORTED,
                       "install-persist/uninstall-persist is N3-only "
                       "(boot-adb.sh hook); G3 1600 uses the toolya session "
                       "root and /data/local/odji staging")
    if dev is not None and dev.model == "g2":
        raise CtlError(EXIT_UNSUPPORTED,
                       "install-persist/uninstall-persist is N3-only "
                       "(boot-adb.sh hook); G2 has no verified service-domain "
                       "launch hook (dji_sys is init-spawned)")
    remote = "/data/dji/odji_agent.sh"
    actions = [
        f"push {AGENT_SRC.relative_to(REPO)} -> {remote} (mode 0755)",
        f"sh {remote} {cmd}" + ("" if apply_mode else " --dry-run"),
        "boot hook writes a delimited block into /data/dji/boot-adb.sh; "
        "uninstall-persist removes exactly that block",
    ]
    block = ""
    if apply_mode:
        remote = _agent_path(manifest, adb, True, persistent=True)
        env = (f"ODJI_STATE_DIR={shlex.quote(manifest.state_dir)} "
               f"ODJI_MODS_DIR={shlex.quote(manifest.mods_dir)} "
               f"ODJI_LOADER={shlex.quote(manifest.loader)}")
        r = adb.run(["shell", f"{env} sh {shlex.quote(remote)} {cmd}"], timeout=90)
        out = (r.stdout + r.stderr).strip()
        if r.returncode != 0:
            raise CtlError(EXIT_PARTIAL, f"{cmd} failed", out[-2000:])
        actions.append(out)
    else:
        try:
            script = AGENT_SRC.read_text(encoding="utf-8")
            # Anchor at line start: the script also has BLOCK_BEGIN='...'
            # assignments near the top, which must not match.
            m = re.search(
                r"(?m)^# >>> odji-mods persist BEGIN.*?^# <<< odji-mods persist END\s*$",
                script, re.S)
            block = m.group(0).rstrip() if m else ""
        except OSError:
            block = ""
    res["data"] = {"mode": "apply" if apply_mode else "dry-run",
                   "actions": actions, "block": block}
    return EXIT_OK, res


def cmd_install_persist(manifest, args, apply_mode):
    return _persist_command(manifest, args, apply_mode, True)


def cmd_uninstall_persist(manifest, args, apply_mode):
    return _persist_command(manifest, args, apply_mode, False)


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------
def build_parser() -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(
        description="odji-mods control plane (dry-run by default; --apply writes)")
    ap.add_argument("--manifest", default=os.environ.get("ODJI_MANIFEST",
                                                         str(DEFAULT_MANIFEST)))
    sub = ap.add_subparsers(dest="command", required=True)

    common = argparse.ArgumentParser(add_help=False)
    common.add_argument("--serial", default=None,
                        help="adb -s SERIAL (must be unique; use --transport when "
                             "N3+G3 share the same serial)")
    common.add_argument("--transport", default=None,
                        help="adb -t TRANSPORT_ID (e.g. 27=G3, 34=N3)")
    common.add_argument("--usb-port", default=None,
                        help="USB bus-port from `adb devices -l`, e.g. 3-2")
    common.add_argument("--product", default=None,
                        help="product filter (g3/zv902, g2/zv900, n3/zv300)")
    common.add_argument("--json", action="store_true", help="stable JSON output")
    common.add_argument("--apply", action="store_true",
                        help="actually write to the device (default: dry-run)")
    common.add_argument("--dry-run", action="store_true",
                        help="explicit dry-run (the default)")
    common.add_argument("--allow-g3", action="store_true",
                        help="allow Goggles 3 (capability flag; bench first)")

    def add(name, func, **kwargs):
        p = sub.add_parser(name, parents=[common], **kwargs)
        p.set_defaults(func=func)
        return p

    add("list", cmd_list, help="list manifest mods + device state")
    add("status", cmd_status, help="device + odji state (needs a device)")
    add("doctor", cmd_doctor, help="explain what is missing")
    p = add("enable", cmd_enable, help="enable a mod (dry-run by default)")
    p.add_argument("id")
    p = add("disable", cmd_disable, help="disable a mod (dry-run by default)")
    p.add_argument("id")
    p = add("install", cmd_install, help="push loader + one mod")
    p.add_argument("id")
    p = add("uninstall", cmd_uninstall, help="remove one mod's files")
    p.add_argument("id")
    p = add("start", cmd_start, help="start the UI with the loader (session injection)")
    p.add_argument("--clear-kill-switch", action="store_true",
                   help="remove DISABLED before starting (inverse of stop)")
    add("stop", cmd_stop, help="kill switch + restore the stock UI")
    add("apply", cmd_apply, help="reconcile device state to manifest intent")
    p = add("logs", cmd_logs, help="tail loader/mod logs")
    p.add_argument("--mod", default=None)
    p.add_argument("--lines", type=int, default=40)
    p.add_argument("--follow", action="store_true")
    p = add("adapters", cmd_adapters, help="detect/invoke e420z, companion, fpvos")
    p.add_argument("name", nargs="?", default=None)
    p.add_argument("--start", action="store_true")
    p.add_argument("--stop", action="store_true")
    add("install-persist", cmd_install_persist,
        help="opt-in boot hook (writes /data/dji/boot-adb.sh block)")
    add("uninstall-persist", cmd_uninstall_persist,
        help="remove exactly the installed boot hook block")
    return ap


def main(argv: list[str] | None = None) -> int:
    ap = build_parser()
    args = ap.parse_args(argv)
    if args.apply and args.dry_run:
        ap.error("--apply and --dry-run are mutually exclusive")
    apply_mode = bool(args.apply) and not bool(args.dry_run)
    serial = None
    try:
        manifest = load_manifest(args.manifest)
        rc, result = args.func(manifest, args, apply_mode)
    except CtlError as exc:
        result = envelope(getattr(args, "command", "?"))
        result.update({"ok": False,
                       "error": {"code": exc.code, "message": exc.message,
                                 "detail": exc.detail}})
        rc = exc.code
    # Mask the real adb serial everywhere (result never contains it, but this
    # also covers nested adapter output and adb error text).
    real_serial = getattr(args, "_serial_used", None) or getattr(args, "serial", None)
    if real_serial:
        result = mask_obj(result, real_serial)
    emit(result, bool(getattr(args, "json", False)))
    return rc


if __name__ == "__main__":
    sys.exit(main())
