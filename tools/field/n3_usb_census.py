#!/usr/bin/env python3
"""Read-only USB/OTG census for Goggles N3 (e3t_zv300, fw 0900).

Collects device-side sysfs/proc/DT state over root ADB. Every command is a
read-only query (id/getprop/cat/ls/readlink/unrd -g); the tool never writes a
file, touches sysfs attributes, changes USB composition/role, loads a module
or runs a stock test binary. It deliberately avoids `dmesg`, `/sys/kernel/debug`
and the `vbus_state`/`reset_state`/`cclogic_irq_state` write attributes.

Usage:
    python3 tools/field/n3_usb_census.py --live [--serial SERIAL] [--out FILE] [--pretty]
    python3 tools/field/n3_usb_census.py --selftest

Evidence context: findings/digital-video/n3-usb-host-otg-baseline.md
"""
from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
from typing import Callable, Mapping

SCHEMA = 1

# Each entry is (section name, shell command). Keep all commands read-only.
READ_ONLY_CHECKS: tuple[tuple[str, str], ...] = (
    (
        "identity",
        "printf 'id=%s\\n' \"$(id)\"; "
        "printf 'boot_id=%s\\n' \"$(cat /proc/sys/kernel/random/boot_id)\"; "
        "printf 'kernel=%s\\n' \"$(uname -a)\"; "
        "printf 'crash_counter=%s\\n' \"$(unrd -g crash_counter)\"; "
        "printf 'wipe_counter=%s\\n' \"$(unrd -g wipe_counter)\"; "
        "printf 'slot_switched=%s\\n' \"$(unrd -g slot_switched)\"",
    ),
    (
        "props",
        "for k in ro.product.device ro.build.version.incremental "
        "dji.prop.external_version ro.boot.selinux ro.boot.slot_suffix "
        "ro.boot.init_rc sys.usb.config sys.usb.state sys.usb.controller "
        "persist.sys.usb.config; do "
        "printf '%s=%s\\n' \"$k\" \"$(getprop $k)\"; done",
    ),
    (
        "typec_nodes",
        "for d in /sys/class/typec_usb_*; do "
        "if [ -e \"$d\" ]; then printf '%s\\n' \"${d##*/}\"; fi; done",
    ),
    (
        "typec0",
        "for f in otg_state otg_state_str attach_state vbus_state "
        "cclogic_irq_state reset_state waiting_for_supplier; do "
        "printf '%s=%s\\n' \"$f\" "
        "\"$(cat /sys/class/typec_usb_0/typec_usb/$f)\"; done",
    ),
    (
        "udc",
        "for u in /sys/class/udc/*; do "
        "if [ -e \"$u\" ]; then "
        "printf '%s\\tstate=%s\\tfunction=%s\\tspeed=%s\\tmax=%s\\t"
        "selfpowered=%s\\totg=%s\\tperipheral=%s\\n' "
        "\"${u##*/}\" \"$(cat $u/state)\" \"$(cat $u/function)\" "
        "\"$(cat $u/current_speed)\" \"$(cat $u/maximum_speed)\" "
        "\"$(cat $u/is_selfpowered)\" \"$(cat $u/is_otg)\" "
        "\"$(cat $u/is_a_peripheral)\"; fi; done",
    ),
    (
        "platform_drivers",
        "for d in /sys/bus/platform/devices/*; do "
        "case \"${d##*/}\" in *usb*|*typec*|*xhci*|*dwc3*) "
        "printf '%s=%s\\n' \"${d##*/}\" "
        "\"$(basename \"$(readlink $d/driver)\")\";; esac; done",
    ),
    ("usb_drivers", "ls -1 /sys/bus/usb/drivers"),
    (
        "usb_driver_bindings",
        "for d in cdc_acm cdc_ether rndis_host cdc_eem cdc_ncm cdc_subset "
        "cdc_wdm option qmi_wwan uvcvideo usbhid usb-storage hub usb usbfs; do "
        "printf '%s:' \"$d\"; "
        "for x in /sys/bus/usb/drivers/$d/*; do "
        "if [ -L \"$x\" ]; then printf '%s,' \"${x##*/}\"; fi; done; "
        "printf '\\n'; done",
    ),
    (
        "modules_present",
        "for m in uvcvideo usb_storage snd_usb_audio usbcore configfs xhci_hcd; "
        "do if [ -d /sys/module/$m ]; then printf '%s=present\\n' \"$m\"; "
        "else printf '%s=absent\\n' \"$m\"; fi; done",
    ),
    (
        "usb_devices",
        "for d in /sys/bus/usb/devices/*; do "
        "if [ -f \"$d/idVendor\" ]; then "
        "printf '%s\\tid=%s:%s\\tproduct=%s\\tspeed=%s\\tdriver=%s\\n' "
        "\"${d##*/}\" \"$(cat $d/idVendor)\" \"$(cat $d/idProduct)\" "
        "\"$(cat $d/product)\" \"$(cat $d/speed)\" "
        "\"$(basename \"$(readlink $d/driver)\")\"; fi; done",
    ),
    (
        "video4linux",
        "for v in /sys/class/video4linux/video*; do "
        "if [ -d \"$v\" ]; then "
        "printf '%s\\tname=%s\\tdev=%s\\n' \"${v##*/}\" "
        "\"$(cat $v/name)\" \"$(cat $v/dev)\"; fi; done",
    ),
    (
        "dev_nodes",
        "for f in /dev/video* /dev/ttyACM* /dev/ttyUSB* /dev/uinput; do "
        "if [ -e \"$f\" ]; then ls -ld \"$f\"; fi; done",
    ),
    (
        "net",
        "for n in /sys/class/net/*; do "
        "printf '%s\\tdriver=%s\\n' \"${n##*/}\" "
        "\"$(basename \"$(readlink $n/device/driver)\")\"; done",
    ),
    (
        "regulators",
        "for r in /sys/class/regulator/regulator.*; do "
        "if [ -e \"$r\" ]; then "
        "printf '%s\\tname=%s\\tstate=%s\\tmicrovolts=%s\\n' \"${r##*/}\" "
        "\"$(cat $r/name)\" \"$(cat $r/state)\" \"$(cat $r/microvolts)\"; "
        "fi; done",
    ),
    ("power_supply", "ls -1 /sys/class/power_supply"),
    ("extcon", "ls -1 /sys/class/extcon"),
    (
        "markers",
        "for f in /data/usb_debug /data/sysmode/ac103_disable_shutdown "
        "/data/dji/perma_off; do "
        "if [ -e \"$f\" ]; then printf '%s=present\\n' \"$f\"; "
        "else printf '%s=absent\\n' \"$f\"; fi; done",
    ),
    (
        "dt_usb",
        "for p in usb@f9100000 usb@f9000000 typecotg@f910c000 "
        "typecotg@f900c000; do "
        "n=/proc/device-tree/soc/ahb@f0000000/$p; "
        "if [ -d \"$n\" ]; then "
        "printf '%s\\tstatus=%s\\tdr_mode=%s\\tcompatible=%s\\n' \"$p\" "
        "\"$(cat $n/status)\" \"$(cat $n/dr_mode)\" "
        "\"$(cat $n/compatible | tr '\\0' ' ')\"; "
        "fi; done",
    ),
)


def _kv(text: str) -> dict[str, str]:
    out: dict[str, str] = {}
    for line in text.splitlines():
        if "=" not in line:
            continue
        key, value = line.split("=", 1)
        key = key.strip()
        if key:
            out[key] = value.strip()
    return out


def _lines(text: str) -> list[str]:
    return [line.strip() for line in text.splitlines() if line.strip()]


def _maybe_int(value: str) -> int | None:
    value = value.strip()
    if value and (value.isdigit() or (value.startswith("-") and value[1:].isdigit())):
        return int(value)
    return None


def _parse_binding_lines(text: str) -> dict[str, list[str]]:
    out: dict[str, list[str]] = {}
    for line in text.splitlines():
        if ":" not in line:
            continue
        name, rest = line.split(":", 1)
        out[name.strip()] = [
            item for item in rest.split(",") if item and item != "module"
        ]
    return out


def _parse_usb_devices(text: str) -> list[dict[str, str]]:
    out: list[dict[str, str]] = []
    for line in text.splitlines():
        if not line.strip():
            continue
        parts = [part.strip() for part in line.split("\t") if part.strip()]
        if not parts:
            continue
        item = {"name": parts[0]}
        for part in parts[1:]:
            if "=" in part:
                key, value = part.split("=", 1)
                item[key] = value
        out.append(item)
    return out


def _parse_video4linux(text: str) -> dict[str, dict[str, str]]:
    out: dict[str, dict[str, str]] = {}
    for line in text.splitlines():
        if not line.strip():
            continue
        parts = [part.strip() for part in line.split("\t") if part.strip()]
        if not parts:
            continue
        item: dict[str, str] = {}
        for part in parts[1:]:
            if "=" in part:
                key, value = part.split("=", 1)
                item[key] = value
        out[parts[0]] = item
    return out


def _parse_regulators(text: str) -> dict[str, dict[str, str]]:
    out: dict[str, dict[str, str]] = {}
    for line in text.splitlines():
        if not line.strip():
            continue
        parts = [part.strip() for part in line.split("\t") if part.strip()]
        if not parts:
            continue
        item: dict[str, str] = {}
        for part in parts[1:]:
            if "=" in part:
                key, value = part.split("=", 1)
                item[key] = value
        out[parts[0]] = item
    return out


def _parse_udc(text: str) -> dict[str, dict[str, str]]:
    out: dict[str, dict[str, str]] = {}
    for line in text.splitlines():
        if not line.strip():
            continue
        parts = [part.strip() for part in line.split("\t") if part.strip()]
        if not parts:
            continue
        item: dict[str, str] = {}
        for part in parts[1:]:
            if "=" in part:
                key, value = part.split("=", 1)
                item[key] = value
        out[parts[0]] = item
    return out


def _parse_dt(text: str) -> dict[str, dict[str, str]]:
    out: dict[str, dict[str, str]] = {}
    for line in text.splitlines():
        if not line.strip():
            continue
        parts = [part.strip() for part in line.split("\t") if part.strip()]
        if not parts:
            continue
        item: dict[str, str] = {}
        for part in parts[1:]:
            if "=" in part:
                key, value = part.split("=", 1)
                item[key] = value.replace("\x00", " ").strip()
        out[parts[0]] = item
    return out


def _parse_net(text: str) -> dict[str, str]:
    out: dict[str, str] = {}
    for line in text.splitlines():
        if not line.strip():
            continue
        parts = [part.strip() for part in line.split("\t") if part.strip()]
        if not parts:
            continue
        driver = ""
        for part in parts[1:]:
            if part.startswith("driver="):
                driver = part.split("=", 1)[1]
        out[parts[0]] = "" if driver == "." else driver
    return out


def parse_outputs(raw: Mapping[str, Mapping[str, object]]) -> dict[str, object]:
    """Turn captured stdout strings into the stable census schema."""
    def out(name: str) -> str:
        value = raw.get(name, {}).get("stdout", "")
        return value if isinstance(value, str) else ""

    typec0_values = _kv(out("typec0"))
    typec0: dict[str, object] = dict(typec0_values)
    for key in ("otg_state", "vbus_state", "cclogic_irq_state", "reset_state",
                "waiting_for_supplier"):
        if key in typec0_values:
            typec0[key] = _maybe_int(typec0_values[key])

    modules = {key: value == "present" for key, value in _kv(out("modules_present")).items()}
    markers = {key: value == "present" for key, value in _kv(out("markers")).items()}
    dev_nodes = out("dev_nodes")
    power_supply = _lines(out("power_supply"))
    extcon = _lines(out("extcon"))

    errors: dict[str, dict[str, object]] = {}
    for name, item in raw.items():
        rc = int(item.get("rc", 0))
        if rc != 0:
            stderr = str(item.get("stderr", "")).strip()
            errors[name] = {"rc": rc, "stderr": stderr[:240]}

    return {
        "schema": SCHEMA,
        "read_only": True,
        "identity": _kv(out("identity")),
        "props": _kv(out("props")),
        "typec_nodes": _lines(out("typec_nodes")),
        "typec_usb_0": typec0,
        "udc": _parse_udc(out("udc")),
        "platform_drivers": _kv(out("platform_drivers")),
        "usb_drivers": _lines(out("usb_drivers")),
        "usb_driver_bindings": _parse_binding_lines(out("usb_driver_bindings")),
        "modules_present": modules,
        "usb_devices": _parse_usb_devices(out("usb_devices")),
        "video4linux": _parse_video4linux(out("video4linux")),
        "dev_nodes": _lines(dev_nodes),
        "net": _parse_net(out("net")),
        "regulators": _parse_regulators(out("regulators")),
        "power_supply": power_supply,
        "extcon": extcon,
        "markers": markers,
        "dt_usb": _parse_dt(out("dt_usb")),
        "check_errors": errors,
    }


def collect(
    adb: str,
    serial: str | None,
    runner: Callable[[str], tuple[int, str, str]] | None = None,
    timeout: float = 12.0,
) -> dict[str, object]:
    """Run every read-only check through `runner` (default: adb shell)."""
    if runner is None:
        def runner(command: str) -> tuple[int, str, str]:
            argv = [adb]
            if serial:
                argv += ["-s", serial]
            argv += ["shell", command]
            proc = subprocess.run(
                argv,
                capture_output=True,
                text=True,
                timeout=timeout,
                check=False,
            )
            return proc.returncode, proc.stdout, proc.stderr

    raw: dict[str, dict[str, object]] = {}
    for name, command in READ_ONLY_CHECKS:
        try:
            rc, stdout, stderr = runner(command)
        except (OSError, subprocess.TimeoutExpired) as exc:
            rc, stdout, stderr = 255, "", str(exc)
        raw[name] = {"rc": rc, "stdout": stdout, "stderr": stderr}

    identity = raw.get("identity", {})
    if int(identity.get("rc", 1)) != 0 or not str(identity.get("stdout", "")).strip():
        detail = str(identity.get("stderr", "")).strip() or str(identity.get("stdout", "")).strip()
        raise RuntimeError(f"ADB read-only identity check failed: {detail or 'no output'}")

    result = parse_outputs(raw)
    result["adb"] = adb
    result["serial"] = serial
    return result


def selftest() -> int:
    fixture = {
        "identity": {"rc": 0, "stdout": "id=uid=0(root)\nboot_id=test-boot\n", "stderr": ""},
        "props": {"rc": 0, "stdout": "ro.product.device=e3t_zv300\n", "stderr": ""},
        "typec_nodes": {"rc": 0, "stdout": "typec_usb_0\n", "stderr": ""},
        "typec0": {"rc": 0, "stdout": "otg_state=3\notg_state_str=peripheral\nattach_state=as_ufp\n", "stderr": ""},
        "udc": {"rc": 0, "stdout": "f9100000.usb\tstate=configured\tfunction=g1\n", "stderr": ""},
        "usb_devices": {"rc": 0, "stdout": "2-1\tid=2ca3:1020\tproduct=C5\tspeed=5000\tdriver=usb\n", "stderr": ""},
        "video4linux": {"rc": 0, "stdout": "video1\tname=vdev<rin>\tdev=81:1\n", "stderr": ""},
        "markers": {"rc": 0, "stdout": "/data/usb_debug=present\n", "stderr": ""},
        "usb_driver_bindings": {"rc": 0, "stdout": "uvcvideo:\ncdc_acm:\nusbfs:2-1:1.4,2-1:1.7,\n", "stderr": ""},
        "net": {"rc": 0, "stdout": "lo\tdriver=.\nrndis0\tdriver=\n", "stderr": ""},
        "dt_usb": {"rc": 0, "stdout": "usb@f9100000\tstatus=okay\tdr_mode=otg\tcompatible=synopsys,dwc3 \n", "stderr": ""},
    }
    raw = {name: fixture.get(name, {"rc": 0, "stdout": "", "stderr": ""})
           for name, _ in READ_ONLY_CHECKS}
    parsed = parse_outputs(raw)
    assert parsed["typec_usb_0"]["otg_state"] == 3
    assert parsed["typec_usb_0"]["otg_state_str"] == "peripheral"
    assert parsed["udc"]["f9100000.usb"]["state"] == "configured"
    assert parsed["usb_driver_bindings"]["usbfs"] == ["2-1:1.4", "2-1:1.7"]
    assert parsed["markers"]["/data/usb_debug"] is True
    assert parsed["usb_devices"][0]["id"] == "2ca3:1020"
    assert parsed["net"] == {"lo": "", "rndis0": ""}
    assert parsed["dt_usb"]["usb@f9100000"]["dr_mode"] == "otg"
    print("n3_usb_census selftest: OK")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--live", action="store_true", help="run read-only checks over ADB")
    parser.add_argument("--selftest", action="store_true", help="run offline parser selftest")
    parser.add_argument("--serial", help="ADB serial (default: adb's only device)")
    parser.add_argument("--out", help="write JSON result to this host file")
    parser.add_argument("--pretty", action="store_true", help="pretty-print JSON")
    args = parser.parse_args(argv)

    if args.live == args.selftest:
        parser.error("choose exactly one of --live or --selftest")
    if args.selftest:
        return selftest()

    adb = os.environ.get("ADB", "adb")
    try:
        result = collect(adb, args.serial)
    except RuntimeError as exc:
        print(f"n3_usb_census: {exc}", file=sys.stderr)
        return 2
    result["captured_at"] = __import__("datetime").datetime.now(
        __import__("datetime").timezone.utc
    ).isoformat(timespec="seconds")
    text = json.dumps(result, indent=2 if args.pretty else None, sort_keys=True)
    if args.out:
        with open(args.out, "w", encoding="utf-8") as handle:
            handle.write(text + "\n")
    print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
