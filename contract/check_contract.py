#!/usr/bin/env python3
"""Validate contract/device.json against OpenDJI C, shell, and Python sources."""

from __future__ import annotations

import json
import re
import sys
from pathlib import Path

CONTRACT_REL = Path("contract/device.json")


def _extract_macro(text: str, name: str) -> str | None:
    m = re.search(rf"^\s*#define\s+{re.escape(name)}\s+([^\s/*]+)", text, re.M)
    return m.group(1) if m else None


def _norm_hex(val: str) -> str:
    return val.lower().rstrip("ul")


def _norm_uint(val: str) -> int | None:
    s = val.lower().rstrip("ul")
    try:
        return int(s, 0)
    except ValueError:
        return None


def _read(root: Path, rel: str, errors: list[str]) -> str | None:
    path = root / rel
    if not path.is_file():
        errors.append(f"missing source file: {rel}")
        return None
    return path.read_text(encoding="utf-8", errors="replace")


def _check_macro_uint(
    text: str, rel: str, macro: str, expected: int, errors: list[str]
) -> None:
    raw = _extract_macro(text, macro)
    if raw is None:
        errors.append(f"{rel}: macro {macro} not found")
        return
    got = _norm_uint(raw)
    if got != expected:
        errors.append(f"{rel}: {macro}={raw} does not match contract value {expected}")


def _check_macro_hex(
    text: str, rel: str, macro: str, expected_hex: str, errors: list[str]
) -> None:
    raw = _extract_macro(text, macro)
    if raw is None:
        errors.append(f"{rel}: macro {macro} not found")
        return
    if _norm_hex(raw) != _norm_hex(expected_hex):
        errors.append(
            f"{rel}: {macro}={raw} does not match contract value {expected_hex}"
        )


def _check_substring(
    text: str, rel: str, needle: str, label: str, errors: list[str]
) -> None:
    if needle not in text:
        errors.append(f"{rel}: expected {label} {needle!r} not found")


def validate_contract(
    repo_root: Path, contract_data: dict | None = None
) -> list[str]:
    errors: list[str] = []
    if contract_data is None:
        cpath = repo_root / CONTRACT_REL
        if not cpath.is_file():
            return [f"missing contract file: {CONTRACT_REL}"]
        contract_data = json.loads(cpath.read_text(encoding="utf-8"))

    if contract_data.get("schema_version") != 1:
        errors.append(
            f"contract schema_version must be 1, got {contract_data.get('schema_version')!r}"
        )

    state_dir = contract_data["state_dir"]
    loader_so = contract_data["loader_so"]
    kills = contract_data["kill_switches"]
    ipc = contract_data["ipc_files"]
    shm = contract_data["canvas_shm"]
    proto = contract_data["daemon_protocol"]

    canvas_rel = "sdr/canvas_shm.h"
    canvas = _read(repo_root, canvas_rel, errors)
    if canvas is not None:
        _check_macro_uint(canvas, canvas_rel, "ODJI_CANVAS_W", shm["width"], errors)
        _check_macro_uint(canvas, canvas_rel, "ODJI_CANVAS_H", shm["height"], errors)
        _check_macro_hex(
            canvas, canvas_rel, "ODJI_CANVAS_MAGIC", shm["magic_hex"], errors
        )
        expected_size = f"{shm['header_bytes']}u + ODJI_CANVAS_PIXELS * 4u"
        _check_substring(canvas, canvas_rel, expected_size, "SHM size assert", errors)

    daemon_rel = "sdr/s2_sdr_daemon.c"
    daemon = _read(repo_root, daemon_rel, errors)
    if daemon is not None:
        _check_substring(
            daemon,
            daemon_rel,
            f'#define ODJI_DEFAULT_DIR "{state_dir}"',
            "ODJI_DEFAULT_DIR",
            errors,
        )
        _check_macro_hex(daemon, daemon_rel, "ODJI_MAGIC", proto["magic_hex"], errors)
        _check_macro_hex(
            daemon, daemon_rel, "SDR_CANVAS_MAGIC", shm["magic_hex"], errors
        )
        _check_macro_uint(daemon, daemon_rel, "CANVAS_W", shm["width"], errors)
        _check_macro_uint(daemon, daemon_rel, "CANVAS_H", shm["height"], errors)
        for key in (
            "menu_cmd",
            "analog_cmd",
            "analog_status",
            "scan_results",
            "canvas_bin",
            "canvas_shm",
        ):
            _check_substring(daemon, daemon_rel, ipc[key], f"ipc_files.{key}", errors)

    agent_rel = "mods/device/odji_agent.sh"
    agent = _read(repo_root, agent_rel, errors)
    if agent is not None:
        _check_substring(agent, agent_rel, state_dir, "state_dir", errors)
        _check_substring(
            agent, agent_rel, kills["disable_all"], "kill_switches.disable_all", errors
        )
        _check_substring(
            agent,
            agent_rel,
            kills["disable_persist"],
            "kill_switches.disable_persist",
            errors,
        )
        _check_substring(agent, agent_rel, loader_so, "loader_so", errors)
        _check_substring(
            agent, agent_rel, ipc["agent_log"], "ipc_files.agent_log", errors
        )

    fd_rel = "mods/host/field_daemon.py"
    fd = _read(repo_root, fd_rel, errors)
    if fd is not None:
        _check_substring(
            fd, fd_rel, f'DEV_STATE = "{state_dir}"', "DEV_STATE", errors
        )
        _check_substring(
            fd, fd_rel, kills["disable_all"], "kill_switches.disable_all", errors
        )

    bg_rel = "mods/host/background.py"
    bg = _read(repo_root, bg_rel, errors)
    if bg is not None:
        _check_substring(
            bg,
            bg_rel,
            f'BG_DIR = "{state_dir}/{ipc["background_dir"]}"',
            "BG_DIR",
            errors,
        )
        _check_substring(
            bg,
            bg_rel,
            f'BG_CONF = "{state_dir}/{ipc["background_conf"]}"',
            "BG_CONF",
            errors,
        )

    return errors


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    errors = validate_contract(repo_root)
    if errors:
        for err in errors:
            print(f"ERROR: {err}", file=sys.stderr)
        return 1
    print("contract/device.json OK (5 source files checked)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
