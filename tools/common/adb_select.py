"""Deterministic adb / USB device selection and SELinux-safe file push.

Several goggles units (N3 `e3t_zv300`, G2 `e3t_zv900`, G3 `e3t_zv902`) can be
attached at the same time and may even report the same adb serial.  Never
choose the first device implicitly:

* select by adb transport id (`--transport`), USB bus-port (`--usb-port`),
  product/device name (`--product`) or a unique serial (`--serial`);
* only auto-select when exactly one ready device is present;
* when adb push fails on `system_data_file` targets, fall back to streaming
  base64 over `adb shell` (the root su shell can write there; adbd cannot).

Stdlib only.  Imported by the host tools and mod installers.
"""
from __future__ import annotations

import base64
import os
import posixpath
import shlex
import subprocess
from dataclasses import dataclass, field


class SelectionError(RuntimeError):
    """No device, ambiguous selection, or adb failure."""


@dataclass
class AdbDevice:
    serial: str
    state: str
    fields: dict[str, str] = field(default_factory=dict)

    @property
    def product(self) -> str:
        return self.fields.get("product", "")

    @property
    def device(self) -> str:
        return self.fields.get("device", "")

    @property
    def model(self) -> str:
        return self.fields.get("model", "")

    @property
    def transport_id(self) -> str | None:
        return self.fields.get("transport_id") or None

    @property
    def usb(self) -> str:
        v = self.fields.get("usb", "")
        return v[4:] if v.startswith("usb:") else v


@dataclass
class AdbSelection:
    entry: AdbDevice
    prefix: list[str]
    all_entries: list[AdbDevice] = field(default_factory=list)
    masked: bool = True

    @property
    def serial(self) -> str:
        return self.entry.serial

    @property
    def transport_id(self) -> str | None:
        return self.entry.transport_id

    @property
    def product(self) -> str:
        return self.entry.product or self.entry.device or self.entry.model

    def describe(self) -> str:
        parts = []
        if self.entry.transport_id:
            parts.append(f"transport={self.entry.transport_id}")
        if self.product:
            parts.append(f"product={self.product}")
        if self.entry.usb:
            parts.append(f"usb={self.entry.usb}")
        parts.append("serial=SERIAL" if self.masked else f"serial={self.entry.serial}")
        return " ".join(parts)


# ---------------------------------------------------------------------------
# adb devices -l parsing / selection
# ---------------------------------------------------------------------------
def parse_devices_l(output: str) -> list[AdbDevice]:
    """Parse `adb devices -l` output into entries (preserving all states)."""
    devs: list[AdbDevice] = []
    for raw in output.splitlines():
        line = raw.strip()
        if (not line or line.startswith("List of devices")
                or line.startswith("*") or line.startswith("adb:")):
            continue
        parts = line.split()
        if len(parts) < 2:
            continue
        serial, state = parts[0], parts[1]
        fields: dict[str, str] = {}
        for tok in parts[2:]:
            if ":" in tok:
                k, _, v = tok.partition(":")
                fields[k] = v
        devs.append(AdbDevice(serial=serial, state=state, fields=fields))
    return devs


def _masked_entry(d: AdbDevice) -> str:
    parts = [f"state={d.state}"]
    if d.transport_id:
        parts.append(f"transport={d.transport_id}")
    product = d.product or d.device or d.model
    if product:
        parts.append(f"product={product}")
    if d.usb:
        parts.append(f"usb={d.usb}")
    parts.append("serial=SERIAL")
    return " ".join(parts)


def _listing(entries: list[AdbDevice]) -> str:
    return "\n".join("  " + _masked_entry(d) for d in entries) or "  (none)"


def _env(env: dict | None = None) -> dict:
    if env is not None:
        return env
    return {k: v for k, v in os.environ.items()
            if not k.startswith(("LD_LIBRARY_PATH", "LD_PRELOAD"))}


def run_adb_devices(prefix: list[str] | None = None, timeout: int = 15,
                    env: dict | None = None) -> list[AdbDevice]:
    cmd = list(prefix or ["adb"]) + ["devices", "-l"]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True,
                           timeout=timeout, env=_env(env))
    except FileNotFoundError as exc:
        raise SelectionError(f"adb not found ({cmd[0]}); install android-tools "
                             "or set ODJI_ADB") from exc
    except subprocess.TimeoutExpired as exc:
        raise SelectionError(f"adb devices timed out: {' '.join(cmd)}") from exc
    if r.returncode != 0:
        msg = (r.stderr or r.stdout or "").strip()
        raise SelectionError(f"adb devices failed: {msg or 'rc=%d' % r.returncode}")
    return parse_devices_l(r.stdout or "")


def _norm_product(p: str) -> str:
    p = p.strip().lower()
    return {
        "g3": "zv902", "goggles3": "zv902", "goggles 3": "zv902",
        "e3t_zv902": "zv902", "goggles_3": "zv902",
        "g2": "zv900", "goggles2": "zv900", "goggles 2": "zv900",
        "e3t_zv900": "zv900", "goggles_2": "zv900",
        "n3": "zv300", "gogglesn3": "zv300", "goggles n3": "zv300",
        "e3t_zv300": "zv300", "goggles_n3": "zv300",
    }.get(p, p)


def _match_product(d: AdbDevice, product: str) -> bool:
    want = _norm_product(product)
    vals = [d.product, d.device, d.model]
    return any(want in (v or "").lower() for v in vals)


def _match_usb(d: AdbDevice, usb_port: str) -> bool:
    want = usb_port.strip()
    if want.startswith("usb:"):
        want = want[4:]
    have = d.usb.strip()
    if not have:
        return False
    return have == want or have.split("/")[0] == want


def select_adb(prefix: list[str] | None = None, *,
               serial: str | None = None,
               transport: str | int | None = None,
               usb_port: str | None = None,
               product: str | None = None,
               timeout: int = 15,
               env: dict | None = None) -> AdbSelection:
    """Resolve one adb device deterministically and return its command prefix.

    All provided selectors must match the same entry.  Without selectors a
    single ready device is accepted; 0 or >1 is an error.
    """
    base = list(prefix or ["adb"])
    entries = run_adb_devices(base, timeout=timeout, env=env)
    ready = [d for d in entries if d.state == "device"]
    if not entries:
        raise SelectionError(
            "no adb devices attached; enable adb first "
            "(G3: tools/root/adb_enable.py; N3 fw 0900: E420Z chain)")

    explicit = any(x is not None and str(x) != ""
                   for x in (serial, transport, usb_port, product))
    candidates = list(entries)
    if transport is not None and str(transport) != "":
        candidates = [d for d in candidates
                      if (d.transport_id or "") == str(transport)]
        if not candidates:
            raise SelectionError(
                f"no adb device with transport_id={transport}\n"
                f"attached devices:\n{_listing(entries)}")
    if serial:
        candidates = [d for d in candidates if d.serial == serial]
        if not candidates:
            raise SelectionError("--serial does not match an attached adb device")
        same_serial = [d for d in entries if d.serial == serial]
        if len(same_serial) > 1 and transport is None and not usb_port \
                and not product:
            raise SelectionError(
                f"--serial matches {len(same_serial)} adb transports (duplicate "
                "serial); pass --transport, --usb-port or --product\n"
                f"attached devices:\n{_listing(entries)}")
    if usb_port:
        candidates = [d for d in candidates if _match_usb(d, usb_port)]
        if not candidates:
            raise SelectionError(
                f"no adb device at usb port {usb_port}\n"
                f"attached devices:\n{_listing(entries)}")
    if product:
        candidates = [d for d in candidates if _match_product(d, product)]
        if not candidates:
            raise SelectionError(
                f"no adb device matching product {product!r}\n"
                f"attached devices:\n{_listing(entries)}")

    if not explicit:
        candidates = ready
        if not candidates:
            raise SelectionError(
                f"no adb device in 'device' state\n{_listing(entries)}")
        if len(candidates) > 1:
            raise SelectionError(
                f"{len(candidates)} adb devices in 'device' state; pass "
                "--transport, --serial, --usb-port or --product\n"
                f"attached devices:\n{_listing(entries)}")

    if len(candidates) > 1:
        raise SelectionError(
            f"selection matches {len(candidates)} adb devices; add a more "
            "specific selector\n"
            f"matched:\n{_listing(candidates)}")
    entry = candidates[0]
    if entry.state != "device":
        raise SelectionError(
            f"selected adb device is in state {entry.state!r} (not 'device')\n"
            f"{_listing(entries)}")

    # Duplicate-serial devices cannot be addressed with -s; use transport id.
    duplicate_serial = sum(1 for d in ready if d.serial == entry.serial) > 1
    if entry.transport_id and (transport is not None or duplicate_serial
                               or product or usb_port):
        cmd_prefix = base + ["-t", entry.transport_id]
    elif not duplicate_serial:
        cmd_prefix = base + ["-s", entry.serial]
    elif entry.transport_id:
        cmd_prefix = base + ["-t", entry.transport_id]
    else:
        raise SelectionError(
            "duplicate adb serials and no transport_id exposed by adb; "
            "cannot select deterministically")
    return AdbSelection(entry=entry, prefix=cmd_prefix, all_entries=entries)


def lookup_adb_entry(*, transport: str | int | None = None,
                     serial: str | None = None,
                     usb_port: str | None = None,
                     product: str | None = None,
                     prefix: list[str] | None = None,
                     timeout: int = 10) -> AdbDevice | None:
    """Look up an adb devices -l entry for mapping to a pyusb device.

    Returns None on any adb/selection error (pyusb tools can still use
    explicit USB selectors).  If several entries match, returns None unless
    the criteria identify exactly one entry.
    """
    try:
        entries = run_adb_devices(prefix, timeout=timeout)
    except SelectionError:
        return None
    vals = [d for d in entries if d.state == "device"]
    if transport is not None and str(transport) != "":
        vals = [d for d in vals if (d.transport_id or "") == str(transport)]
    if serial:
        vals = [d for d in vals if d.serial == serial]
    if usb_port:
        vals = [d for d in vals if _match_usb(d, usb_port)]
    if product:
        vals = [d for d in vals if _match_product(d, product)]
    if len(vals) == 1:
        return vals[0]
    return None


# ---------------------------------------------------------------------------
# SELinux-safe push: adb push, then base64 stream over adb shell
# ---------------------------------------------------------------------------
@dataclass
class PushResult:
    ok: bool
    method: str
    stdout: str = ""
    stderr: str = ""


def _shell_write(prefix: list[str], data: bytes, remote_path: str,
                 mode: str | None, timeout: int,
                 env: dict | None) -> PushResult:
    parent = posixpath.dirname(remote_path) or "/"
    tmp = remote_path + ".odji-tmp"
    qtmp = shlex.quote(tmp)
    qdst = shlex.quote(remote_path)
    qparent = shlex.quote(parent)
    chmod = f" && chmod {mode} {qdst}" if mode else ""
    script = (
        f"mkdir -p {qparent} && "
        "if command -v base64 >/dev/null 2>&1; then base64 -d > " + qtmp + "; "
        "else busybox base64 -d > " + qtmp + "; fi && "
        f"mv -f {qtmp} {qdst}{chmod}"
    )
    b64 = base64.b64encode(data).decode("ascii")
    cmd = prefix + ["shell", script]
    try:
        r = subprocess.run(cmd, input=b64, capture_output=True, text=True,
                           timeout=timeout, env=_env(env))
    except (FileNotFoundError, subprocess.TimeoutExpired) as exc:
        return PushResult(False, "shell-base64", "",
                          f"{type(exc).__name__}: {exc}")
    return PushResult(r.returncode == 0, "shell-base64",
                      r.stdout or "", r.stderr or "")


def adb_push_file(prefix: list[str], local_path: str | os.PathLike,
                  remote_path: str, *, mode: str | None = "0755",
                  timeout: int = 120, env: dict | None = None) -> PushResult:
    """Push a host file; fall back to base64 over `adb shell` if denied.

    On G3 1600 `adbd` cannot write `system_data_file` (`/data/local/odji`)
    while the root `su` shell can.  The fallback stages atomically via a
    sibling temp file and preserves the intended mode.
    """
    local_path = os.fspath(local_path)
    cmd = prefix + ["push", local_path, remote_path]
    first_err = ""
    try:
        r = subprocess.run(cmd, capture_output=True, text=True,
                           timeout=timeout, env=_env(env))
        if r.returncode == 0:
            return PushResult(True, "push", r.stdout or "", r.stderr or "")
        first_err = ((r.stdout or "") + (r.stderr or "")).strip()
    except (FileNotFoundError, subprocess.TimeoutExpired) as exc:
        first_err = f"{type(exc).__name__}: {exc}"
    with open(local_path, "rb") as f:
        data = f.read()
    res = _shell_write(prefix, data, remote_path, mode, timeout, env)
    if res.ok:
        return res
    res.stderr = (f"adb push failed: {first_err}; shell-base64 fallback "
                  f"failed: {res.stderr}").strip()
    return res


def adb_write_text(prefix: list[str], text: str, remote_path: str, *,
                   mode: str | None = "0644", timeout: int = 120,
                   env: dict | None = None) -> PushResult:
    """Write UTF-8 text remotely (adb push temp file, base64 shell fallback)."""
    import tempfile
    with tempfile.NamedTemporaryFile("w", encoding="utf-8",
                                     delete=False) as f:
        f.write(text)
        tmp = f.name
    try:
        return adb_push_file(prefix, tmp, remote_path, mode=mode,
                             timeout=timeout, env=env)
    finally:
        try:
            os.unlink(tmp)
        except OSError:
            pass


# ---------------------------------------------------------------------------
# pyusb selection helpers (no pyusb import at module load)
# ---------------------------------------------------------------------------
def usb_port_path(dev) -> str | None:
    ports = getattr(dev, "port_numbers", None)
    bus = getattr(dev, "bus", None)
    if ports is None:
        ports = getattr(dev, "port_number", None)
    if bus is None or ports is None:
        return None
    if isinstance(ports, int):
        ports = (ports,)
    try:
        return f"{int(bus)}-{'.'.join(str(int(p)) for p in ports)}"
    except Exception:
        return None


def describe_usb(dev) -> str:
    vid = getattr(dev, "idVendor", 0)
    pid = getattr(dev, "idProduct", 0)
    bus = getattr(dev, "bus", "?")
    addr = getattr(dev, "address", "?")
    port = usb_port_path(dev)
    try:
        product = getattr(dev, "product", None)
    except Exception:
        product = None
    extra = f" port={port}" if port else ""
    if product:
        extra += f" product={product}"
    return f"{vid:04x}:{pid:04x} bus={bus} addr={addr}{extra}"


def _bus_addr(dev) -> tuple[int | None, int | None]:
    try:
        bus = int(getattr(dev, "bus"))
    except Exception:
        bus = None
    try:
        addr = int(getattr(dev, "address"))
    except Exception:
        addr = None
    return bus, addr


def parse_bus_device(text: str) -> tuple[int, int]:
    """Parse BUS:ADDR (decimal or 0x-hex)."""
    for sep in (":", ","):
        if sep in text:
            a, _, b = text.partition(sep)
            return int(a, 0), int(b, 0)
    raise ValueError(f"expected BUS:ADDR, got {text!r}")


def select_usb_devices(candidates: list, *, usb_port: str | None = None,
                       bus: int | None = None, address: int | None = None,
                       product: str | None = None,
                       serial_number: str | None = None) -> list:
    """Filter pyusb devices by all provided criteria (AND)."""
    out = list(candidates)
    if usb_port:
        want = usb_port.strip()
        out = [d for d in out if (usb_port_path(d) or "") == want]
    if bus is not None:
        out = [d for d in out if _bus_addr(d)[0] == int(bus)]
    if address is not None:
        out = [d for d in out if _bus_addr(d)[1] == int(address)]
    if product:
        want = _norm_product(product)
        def _pmatch(d):
            try:
                p = (getattr(d, "product", "") or "").lower()
            except Exception:
                p = ""
            # Common product strings: "DJI Goggles 3"/"e3t_zv902"/"Goggles N3"
            aliases = {
                "zv902": ("zv902", "goggles 3", "goggles3", "g3"),
                "zv900": ("zv900", "goggles 2", "goggles2", "g2"),
                "zv300": ("zv300", "n3", "goggles n3", "gogglesn3"),
            }.get(want, (want,))
            return any(a in p for a in aliases)
        out = [d for d in out if _pmatch(d)]
    if serial_number:
        def _smatch(d):
            try:
                return (getattr(d, "serial_number", None) or "") == serial_number
            except Exception:
                return False
        out = [d for d in out if _smatch(d)]
    return out
