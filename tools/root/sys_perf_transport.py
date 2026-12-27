#!/usr/bin/env python3
"""Stock ``sys_perf_monitor`` hook transport for ``dji_services`` shells.

N3 ``0900`` reaches ``dji_services`` through the ``dji_blackbox`` ``19/31`` RCE.
That handler is character-whitelisted from N3 ``1000`` onward, and G3
``1400``/``1600`` ship the same whitelist, so the SELinux module tool needs a
different path on those builds.

``/system/bin/sys_perf_monitor`` runs as ``u:r:dji_services:s0`` on both
families. Its log compressor scans ``/blackbox/system/sys_perf/<0..3>`` for
filenames containing ``ktop.log.`` and builds an unquoted shell command:

    busybox tar -zvcf <dir>/<archive> -C <dir> <filename>

A filename carrying shell metacharacters therefore executes as
``dji_services``. This module encodes a shell command into a filename-safe
payload, arms four hook files in each of the four flight directories through
root ADB (``su`` can write ``/blackbox``), and waits for a TCP listener that is
reached through a host-loopback ``adb forward``. It removes the exact hook
files after arming/waiting so they cannot respawn the listener later.

Scope and safety:

* No ``/system`` access; the only device writes are the hook filenames under
  ``/blackbox/system/sys_perf`` and an adb forward on the host.
* The listener is the same unauthenticated ``busybox nc`` root shell used by
  ``n3_selinux.py`` (stock busybox v1.26.2 has no ``-s`` bind option, so it
  binds all interfaces and cannot be restricted to loopback). Starting it
  requires explicit opt-in: ``start_sys_perf_shell`` refuses by default and
  only arms the hooks with ``allow_lan=True``, printing
  ``LISTENER_EXPOSURE_WARNING``. It stays open until the caller stops it with
  ``pkill`` and closes the adb forward; an interrupted run can leave it until
  reboot.
* This module contains no CLI and never touches a device at import time. Live
  callers must check the target, own the hardware and ask before writing.
"""
from __future__ import annotations

import shlex
import socket
import sys
import time

import vendor_push as vp

HOOK_BASE = "/blackbox/system/sys_perf"
HOOK_DIRS = (0, 1, 2, 3)
HOOK_INDICES = (1, 2, 3, 4)
HOOK_PREFIX = "ktop.log."
# sys_perf_monitor builds its sink command in a 256-byte buffer:
#   "busybox tar -zvcf %s/%s -C %s %s" % (dir, filename + ".tar.gz", dir, filename)
# For /blackbox/system/sys_perf/<0..3> (dir length 27) that is 85 + 2*len(filename),
# so the command fits only while the hook filename is <= 85 bytes.
MONITOR_COMMAND_BYTES = 255
TAR_COMMAND_OVERHEAD = len("busybox tar -zvcf ") + 1 + len(".tar.gz") + len(" -C ") + 1
HOOK_DIR_LEN = max(len(f"{HOOK_BASE}/{d}") for d in HOOK_DIRS)
HOOK_NAME_MAX = (MONITOR_COMMAND_BYTES - TAR_COMMAND_OVERHEAD - 2 * HOOK_DIR_LEN) // 2
SHELL_PORT = 4444
LISTENER_COMMAND = "busybox nc -ll -p 4444 -e /system/bin/sh &"
# Busybox nc closes a persistent connection when the client half-closes its
# write side before the shell writes its reply. Send this marker after each
# command and close the socket only after it arrives (or the shell exits).
SHELL_DONE_MARKER = "__ODJI_DONE__"

# Stock busybox v1.26.2 nc has no -s bind-address option (usage quoted in
# n3_selinux.py), so the listener below binds INADDR_ANY: an unauthenticated
# uid-0 shell on every interface at TCP 4444, reachable from the G3 WLAN when
# Wi-Fi is enabled. It cannot be restricted to loopback or the USB address
# with the on-device tools; a host-side adb forward does not restrict the
# device-side bind either. Starting it therefore requires explicit opt-in.
LISTENER_EXPOSURE_WARNING = (
    "WARNING: starting the dji_services root shell listener: an unauthenticated "
    "uid-0 shell on ALL interfaces at TCP 4444 (stock busybox nc has no "
    "bind-address option, so it cannot be restricted to loopback or the USB "
    "address). Anyone with network reachability to the device - including the "
    "G3 WLAN when Wi-Fi is enabled - gets a root shell while it runs. It is "
    "killed on clean exit; an interrupted run can leave it until reboot. "
    "Owned hardware and trusted networks only."
)


def require_lan_consent(allow_lan: bool, command: str = LISTENER_COMMAND) -> None:
    """Refuse to start the all-interfaces root listener without explicit opt-in.

    The default listener command binds every interface (see
    ``LISTENER_EXPOSURE_WARNING``) and the on-device busybox nc cannot bind
    loopback instead, so the safe default is to refuse. Callers accept the
    exposure explicitly with ``allow_lan=True`` (the CLIs expose this as
    ``--allow-lan``). A custom ``command`` is the caller's own responsibility
    and is not gated here.
    """
    if allow_lan or command != LISTENER_COMMAND:
        return
    raise SystemExit(
        "refusing to start the dji_services root shell listener: stock busybox "
        "nc cannot bind to loopback (no -s option), so the listener would be an "
        "unauthenticated uid-0 shell on ALL interfaces at TCP 4444 - on a G3 "
        "with Wi-Fi enabled that includes the WLAN, and a host-side adb forward "
        "does not restrict the device-side bind. Re-run with the tool's "
        "--allow-lan flag (allow_lan=True for library callers) to accept this "
        "exposure explicitly."
    )


def _shell_output(result):
    """Return (returncode, stdout, stderr) from a vp.shell/adb result."""
    if result is None:
        return 1, "", ""
    rc = getattr(result, "returncode", 0)
    if not isinstance(rc, int):
        rc = 1
    out = getattr(result, "stdout", "")
    err = getattr(result, "stderr", "")
    return rc, out if isinstance(out, str) else "", err if isinstance(err, str) else ""


def encode_command(command: str) -> str:
    """Encode a shell command so it is safe inside a ``ktop.log.*`` filename.

    ``/`` cannot appear in a filename, so it is replaced with ``${x}`` after
    assigning ``x=${PATH:0:1}`` (the same pattern used by the N3 perma-root
    hook). Spaces stay literal: they only separate arguments in the injected
    command after the ``;`` and filenames may contain spaces. The caller
    supplies short, simple commands (such as the listener start); reject
    control bytes and empty input.
    """
    if not command:
        raise ValueError("empty command")
    if any(c in command for c in "\0\n\r\t"):
        raise ValueError("command contains control characters")
    return "x=${PATH:0:1};" + command.replace("/", "${x}")


def hook_name(index: int, command: str) -> str:
    """Return one ``ktop.log.*`` hook filename carrying ``command``.

    The limit is the monitor's 255-byte formatted shell command, not ext4's
    255-byte filename limit: for the four flight dirs the command is
    ``85 + 2*len(filename)`` bytes, so filenames are capped at 85 bytes.

    ``sys_perf_monitor``'s ``extract_index_by_name`` tokenizes names using the
    characters of ``"ktop.log."`` as delimiters and sorts by ``atoi`` of the
    last token. Archive names (``ktop.log.N.tar.gz``) therefore resolve to 0,
    and a hook without a trailing numeric token can also resolve to 0 and be
    removed in the delete band when the active flight directory is full. The
    trailing ``" #.<n>"`` shell comment supplies a high sort index and makes
    the rest of the formatted tar command a comment after the injected
    command; the caller's command must be self-contained (the default
    listener backgrounds itself with ``&``).
    """
    if index not in HOOK_INDICES:
        raise ValueError(f"hook index must be one of {HOOK_INDICES}")
    name = f"{HOOK_PREFIX}{index};{encode_command(command)} #.9999"
    raw = name.encode("utf-8")
    if len(raw) > HOOK_NAME_MAX:
        raise ValueError(
            f"hook filename too long ({len(raw)} > {HOOK_NAME_MAX} monitor limit)"
        )
    if "/" in name or "\0" in name:
        raise ValueError("hook filename contains a path separator or NUL")
    if ".tar.gz" in name:
        # sys_perf_monitor skips names containing its archive suffix.
        raise ValueError("hook filename must not contain .tar.gz")
    return name


def hook_paths(command: str) -> tuple[str, ...]:
    """Return all 16 hook paths (four indices in each of four flight dirs)."""
    paths = []
    for directory in HOOK_DIRS:
        for index in HOOK_INDICES:
            paths.append(f"{HOOK_BASE}/{directory}/{hook_name(index, command)}")
    return tuple(paths)


def arm_command(command: str) -> str:
    """Root-ADB shell script that checks the flight dirs and creates hooks."""
    lines = []
    for directory in HOOK_DIRS:
        path = f"{HOOK_BASE}/{directory}"
        lines.append(
            "test -d "
            + shlex.quote(path)
            + " || { echo "
            + shlex.quote(f"missing {path}")
            + " >&2; exit 9; }"
        )
    for path in hook_paths(command):
        lines.append("touch " + shlex.quote(path) + " || exit 10")
    return "\n".join(lines)


def cleanup_command(command: str) -> str:
    """Root-ADB shell script that removes only this command's hook files."""
    lines = ["rc=0"]
    for path in hook_paths(command):
        lines.append("rm -f " + shlex.quote(path) + " || rc=1")
    lines.append("exit $rc")
    return "\n".join(lines)


def check_root(serial=None) -> None:
    """Fail unless the adb shell is uid 0 before arming any hooks."""
    try:
        r = vp.shell("id", serial=serial, check=False)
    except Exception as exc:  # noqa: BLE001
        raise SystemExit(f"cannot check root adb: {exc}") from exc
    rc, out, err = _shell_output(r)
    if rc != 0 or "uid=0" not in out:
        detail = err.strip() or out.strip() or f"exit code {rc}"
        raise SystemExit(f"sys_perf transport needs root adb: {detail}")


def arm_hooks(serial=None, command: str = LISTENER_COMMAND) -> tuple[str, ...]:
    """Create the hook files as root ADB and return their paths."""
    script = arm_command(command)
    try:
        r = vp.shell(script, serial=serial, check=False)
    except Exception as exc:  # noqa: BLE001
        raise SystemExit(f"cannot arm sys_perf hooks: {exc}") from exc
    rc, out, err = _shell_output(r)
    if rc != 0 or err.strip():
        detail = err.strip() or out.strip() or f"exit code {rc}"
        raise SystemExit(f"cannot arm sys_perf hooks: {detail}")
    return hook_paths(command)


def cleanup_hooks(serial=None, command: str = LISTENER_COMMAND) -> None:
    """Remove only the hook files created for ``command``."""
    try:
        r = vp.shell(cleanup_command(command), serial=serial, check=False)
    except Exception as exc:  # noqa: BLE001
        raise SystemExit(f"cannot clean sys_perf hooks: {exc}") from exc
    rc, out, err = _shell_output(r)
    if rc != 0 or err.strip():
        detail = err.strip() or out.strip() or f"exit code {rc}"
        raise SystemExit(f"cannot clean sys_perf hooks: {detail}")


def adb_forward_start(serial=None, device_port: int = SHELL_PORT) -> int:
    """Forward a host loopback port to the device listener; return the port."""
    try:
        r = vp.adb("forward", "tcp:0", f"tcp:{device_port}", serial=serial, check=False)
    except Exception as exc:  # noqa: BLE001
        raise SystemExit(f"cannot create adb forward: {exc}") from exc
    rc, out, err = _shell_output(r)
    lines = [line.strip() for line in out.splitlines() if line.strip()]
    if rc != 0 or len(lines) != 1 or not lines[0].isdigit():
        detail = err.strip() or out.strip() or f"exit code {rc}"
        raise SystemExit(f"cannot create adb forward: {detail}")
    local_port = int(lines[0])
    if not 1 <= local_port <= 65535:
        raise SystemExit(f"invalid adb forward port: {local_port}")
    # A successful adb forward can still emit daemon/startup warnings on stderr;
    # accept the valid port without mistaking that for failure.
    return local_port


def adb_forward_remove(port: int, serial=None) -> bool:
    """Remove one host loopback forward, leaving other forwards untouched."""
    try:
        r = vp.adb("forward", "--remove", f"tcp:{port}", serial=serial, check=False)
    except Exception:  # noqa: BLE001
        return False
    rc, _out, _err = _shell_output(r)
    return rc == 0


def _shell_command(cmd: str) -> bytes:
    """Send one command plus a done marker without half-closing the socket."""
    return f"exec 2>&1\n{cmd}\nprintf '{SHELL_DONE_MARKER}\\n'\n".encode()


def probe_services_shell(host: str, port: int, idle: float = 1.5) -> bool:
    """Return True if the TCP endpoint answers ``id`` with uid=0."""
    try:
        s = socket.create_connection((host, port), timeout=2.0)
    except OSError:
        return False
    try:
        s.sendall(_shell_command("id"))
        s.settimeout(idle)
        out = b""
        marker = SHELL_DONE_MARKER.encode()
        while marker not in out and len(out) < 65536:
            try:
                chunk = s.recv(4096)
            except socket.timeout:
                break
            if not chunk:
                break
            out += chunk
        return "uid=0" in out.decode(errors="replace")
    except OSError:
        return False
    finally:
        s.close()


def stop_remote_listener(host: str, port: int, idle: float = 3.0) -> bool:
    """Best-effort stop of a verified TCP listener; return True if kill ran."""
    try:
        s = socket.create_connection((host, port), timeout=2.0)
    except OSError:
        return False
    try:
        # No half-close: busybox nc treats a client FIN as connection close and
        # can drop the reply before pkill runs. The shell exits itself here.
        s.sendall(b"exec 2>&1\npkill -9 -f 'nc -ll -p 4444'; exit\n")
        s.settimeout(idle)
        out = b""
        while len(out) < 65536:
            try:
                chunk = s.recv(4096)
            except OSError:
                break
            if not chunk:
                break
            out += chunk
        low = out.decode(errors="replace").lower()
        return "not found" not in low and "denied" not in low
    except OSError:
        return False
    finally:
        s.close()


def start_sys_perf_shell(
    serial=None,
    timeout: float = 90.0,
    poll_interval: float = 1.0,
    command: str = LISTENER_COMMAND,
    use_forward: bool = True,
    host: str = "192.168.60.2",
    port: int = SHELL_PORT,
    allow_lan: bool = False,
):
    """Arm the sys_perf hooks and wait for a uid-0 shell endpoint.

    Returns ``(host, port, forward_port)`` where ``forward_port`` is None when
    ``use_forward=False``. The caller owns the listener and the adb forward;
    call ``cleanup_sys_perf_shell()`` after its TCP stop command.

    The default ``command`` is the all-interfaces root listener, so it
    requires explicit opt-in: without ``allow_lan=True`` this raises
    SystemExit before any hook is armed or forward created (see
    ``require_lan_consent``). With ``allow_lan=True`` the exposure warning is
    printed and the listener starts as before; the host still reaches it
    through the loopback adb forward when ``use_forward`` is set.
    """
    if timeout <= 0:
        raise ValueError("timeout must be positive")
    if poll_interval <= 0:
        raise ValueError("poll_interval must be positive")
    if not 1 <= port <= 65535:
        raise ValueError("port must be in 1..65535")
    if command == LISTENER_COMMAND and port != SHELL_PORT:
        raise ValueError(
            f"default listener command uses port {SHELL_PORT}; pass a matching "
            "command for a custom port"
        )
    require_lan_consent(allow_lan, command)
    if allow_lan and command == LISTENER_COMMAND:
        print(LISTENER_EXPOSURE_WARNING, file=sys.stderr)
    check_root(serial)
    forward_port = None
    if use_forward:
        forward_port = adb_forward_start(serial, device_port=port)
        target_host, target_port = "127.0.0.1", forward_port
    else:
        target_host, target_port = host, port

    try:
        arm_hooks(serial, command=command)
    except BaseException:
        try:
            cleanup_hooks(serial, command=command)
        except SystemExit as exc:
            print(f"WARNING: {exc}", file=sys.stderr)
        if forward_port is not None:
            adb_forward_remove(forward_port, serial=serial)
        raise

    deadline = time.monotonic() + timeout
    ready = False
    try:
        while True:
            if probe_services_shell(target_host, target_port):
                ready = True
                break
            now = time.monotonic()
            if now >= deadline:
                break
            time.sleep(min(poll_interval, deadline - now))
        if ready:
            try:
                cleanup_hooks(serial, command=command)
            except SystemExit as exc:
                stopped = stop_remote_listener(target_host, target_port)
                detail = (
                    f"{exc}; cleanup_hooks failed after the listener was ready; "
                    "hooks may remain and respawn the listener until removed or "
                    "rebooted"
                )
                if stopped:
                    detail += "; attempted to stop the verified TCP listener"
                else:
                    detail += (
                        "; the verified uid-0 listener may still be running until "
                        "reboot"
                    )
                raise SystemExit(detail) from exc
            return target_host, target_port, forward_port
        stopped = stop_remote_listener(target_host, target_port)
        detail = (
            "the hook listener did not answer the uid-0 probe; "
            + (f"attempted to stop the TCP {SHELL_PORT} listener" if stopped else
               f"a listener may still be running on TCP {SHELL_PORT} until "
               "removed or rebooted")
        )
        msg = (
            f"timed out after {timeout:g}s waiting for dji_services shell "
            f"on {target_host}:{target_port}; {detail}"
        )
        print(f"WARNING: {msg}", file=sys.stderr)
        raise SystemExit(msg)
    except BaseException:
        try:
            cleanup_hooks(serial, command=command)
        except SystemExit as exc:
            print(f"WARNING: {exc}", file=sys.stderr)
        if forward_port is not None:
            adb_forward_remove(forward_port, serial=serial)
        raise


def cleanup_sys_perf_shell(forward_port=None, serial=None) -> None:
    """Remove the host-side adb forward after the listener has been stopped."""
    if forward_port is not None and not adb_forward_remove(forward_port, serial=serial):
        print(
            f"WARNING: could not remove adb forward tcp:{forward_port}; "
            "remove it manually",
            file=sys.stderr,
        )
