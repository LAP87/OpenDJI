#!/usr/bin/env python3
"""Host-side parser/fixture helpers for N3 battery and omc-v1 telemetry.

Read-only and offline: this module only parses sysfs snapshots, DUSS/M7
payloads and captured hex. It never opens device nodes, runs ADB or writes
any device state.

Static contract (N3 ZV300, builds 0900/1100/1300):
- omc-v1 `temp0..temp4` are millidegrees C; `voltage0..voltage11` are mV
  (10-bit ADC scaled by the kernel driver; no per-rail names in DT/driver).
- A stopped monitor (`start == 0`) or a malformed/missing value is unknown,
  never a fabricated 42 C. Preserve per-channel raw values and missing fields.
- `voltage1` is the integrated battery-pack divider node: userspace multiplies
  the raw mV by 21.61 (BatteryManager::readVol) and expects 6000..9400 mV.
- `voltage5` is the analog keypad/hall input, not battery.
- `voltage7`/`voltage8` are the diopter left/right ADC inputs.
- Other rails have no verified userspace consumer; leave them unnamed.

Evidence: findings/sdr/radio-control-and-telemetry.md
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Mapping, Sequence

SCHEMA = 1

OMC_TEMP_COUNT = 5
OMC_VOLTAGE_COUNT = 12
OMC_PATH = "/sys/bus/platform/drivers/omc-v1/f8046000.omc"

BATTERY_DIVIDER_RATIO = 21.61
BATTERY_PACK_MIN_MV = 6000.0
BATTERY_PACK_MAX_MV = 9400.0

# Analog key bands from libewplatform_unity ew_es_omc_key_task (raw mV).
KEY_RELEASE = (1701, 1799)

KNOWN_RAIL_CONSUMERS: dict[str, dict[str, object]] = {
    "voltage1": {
        "consumer": "BatteryManager::readVol (libapp_util)",
        "scale": BATTERY_DIVIDER_RATIO,
        "unit": "mV divider output -> pack mV",
    },
    "voltage5": {
        "consumer": "ew_es_omc_key_task (libewplatform_unity)",
        "unit": "mV analog key input",
        "release_band_mv": list(KEY_RELEASE),
    },
    "voltage7": {
        "consumer": "DiopterManager::readOMCDiopterVol (libapp_util)",
        "unit": "mV diopter ADC (left)",
    },
    "voltage8": {
        "consumer": "DiopterManager::readOMCDiopterVol (libapp_util)",
        "unit": "mV diopter ADC (right)",
    },
}

UNMAPPED_RAILS = tuple(f"voltage{i}" for i in range(OMC_VOLTAGE_COUNT)
                       if f"voltage{i}" not in KNOWN_RAIL_CONSUMERS)


def _parse_int_strict(text: str | None) -> int | None:
    if text is None:
        return None
    s = text.strip()
    if not s:
        return None
    sign = 1
    if s[0] in "+-":
        sign = -1 if s[0] == "-" else 1
        s = s[1:]
    if not s or not s.isdigit():
        return None
    try:
        val = int(s, 10)
    except ValueError:
        return None
    return sign * val


def _band_voltage5(raw_mv: int) -> str:
    """Classify analog key voltage5 using the stock ew_es_omc_key_task bands.

    The stock code uses unsigned comparisons: release 0x6a5..0x707
    (1701..1799), key0 0x15f..0x2cf (351..719), key3 0x2d1..0x3e8 except
    1000 (721..999), key2 0x3e9..0x545 (1001..1349), key1 0x547..0x671
    (1351..1649); other values emit no event.
    """
    if 0x6a5 <= raw_mv <= 0x707:
        return "release"
    if 0x15e < raw_mv < 0x2d0:
        return "key0"
    if 0x2d0 < raw_mv < 0x3e9 and raw_mv != 1000:
        return "key3"
    if 0x3e9 <= raw_mv < 0x546:
        return "key2"
    if 0x547 <= raw_mv <= 0x671:
        return "key1"
    return "none"


def parse_omc_snapshot(
    values: Mapping[str, str],
    *,
    read_mono_ns: int | None = None,
    now_mono_ns: int | None = None,
    max_age_ms: int | None = None,
) -> dict[str, object]:
    """Parse one read-only omc-v1 sysfs snapshot.

    `values` maps attribute names (`start`, `time_interval`, `temp0..4`,
    `voltage0..11`) to their raw text. Missing keys and malformed values are
    reported explicitly as None/False and listed in missing/invalid.
    """
    missing: list[str] = []
    invalid: list[str] = []

    def read(name: str) -> int | None:
        if name not in values:
            missing.append(name)
            return None
        val = _parse_int_strict(values[name])
        if val is None:
            invalid.append(name)
        return val

    start = read("start")
    interval = read("time_interval")
    if start is None:
        running = False
        reason = "start_missing_or_invalid"
    elif start > 0:
        running = True
        reason = None
    else:
        running = False
        reason = "monitor_stopped"

    temps_mc: list[int | None] = []
    temp_valid_flags: list[bool] = []
    for i in range(OMC_TEMP_COUNT):
        val = read(f"temp{i}")
        # A stopped monitor's retained sysfs values are not a fresh sample.
        valid = bool(running and val is not None)
        temps_mc.append(val)
        temp_valid_flags.append(valid)

    volts_mv: list[int | None] = []
    voltage_valid_flags: list[bool] = []
    for i in range(OMC_VOLTAGE_COUNT):
        val = read(f"voltage{i}")
        volts_mv.append(val)
        voltage_valid_flags.append(bool(running and val is not None))

    valid_temps = [t for t, ok in zip(temps_mc, temp_valid_flags) if ok and t is not None]
    if valid_temps:
        s = sorted(valid_temps)
        mid = len(s) // 2
        median_mc = s[mid] if len(s) % 2 else (s[mid - 1] + s[mid]) // 2
        temp_valid = True
    else:
        median_mc = None
        temp_valid = False

    age_ms: float | None = None
    fresh: bool | None = None
    if read_mono_ns is not None and now_mono_ns is not None:
        age_ms = max(0.0, (now_mono_ns - read_mono_ns) / 1_000_000.0)
        if max_age_ms is not None:
            fresh = age_ms <= max_age_ms

    decoded: dict[str, object] = {}
    if voltage_valid_flags[1]:
        pack_mv = round(volts_mv[1] * BATTERY_DIVIDER_RATIO, 2)
        decoded["battery_pack"] = {
            "raw_voltage1_mv": volts_mv[1],
            "multiplier": BATTERY_DIVIDER_RATIO,
            "pack_voltage_mv": pack_mv,
            "in_expected_range": BATTERY_PACK_MIN_MV <= pack_mv <= BATTERY_PACK_MAX_MV,
        }
    if voltage_valid_flags[5]:
        decoded["analog_key_voltage5"] = {
            "raw_voltage5_mv": volts_mv[5],
            "band": _band_voltage5(volts_mv[5]),
        }
    if voltage_valid_flags[7] or voltage_valid_flags[8]:
        decoded["diopter"] = {
            "left_voltage7_mv": volts_mv[7] if voltage_valid_flags[7] else None,
            "right_voltage8_mv": volts_mv[8] if voltage_valid_flags[8] else None,
        }

    return {
        "schema": SCHEMA,
        "source": "omc-v1",
        "monitor_running": running,
        "status_reason": reason,
        "start_raw": start,
        "time_interval_ms": interval,
        "temperatures_mc": temps_mc,
        "temperature_valid_flags": temp_valid_flags,
        "temperature_valid": temp_valid,
        "temperature_median_mc": median_mc,
        "temperature_median_c": None if median_mc is None else median_mc / 1000.0,
        "voltages_mv": volts_mv,
        "voltage_valid_flags": voltage_valid_flags,
        "rail_consumers": KNOWN_RAIL_CONSUMERS,
        "unmapped_rails": list(UNMAPPED_RAILS),
        "decoded": decoded,
        "missing": missing,
        "invalid": invalid,
        "sample_age_ms": age_ms,
        "fresh": fresh,
        "units": {
            "temp": "millidegree_c",
            "voltage": "millivolt_raw_driver",
        },
    }


def _u16(b: bytes, off: int) -> int:
    return int.from_bytes(b[off:off + 2], "little", signed=False)


def _i16(b: bytes, off: int) -> int:
    return int.from_bytes(b[off:off + 2], "little", signed=True)


def _u32(b: bytes, off: int) -> int:
    return int.from_bytes(b[off:off + 4], "little", signed=False)


def _i32(b: bytes, off: int) -> int:
    return int.from_bytes(b[off:off + 4], "little", signed=True)


def _u64(b: bytes, off: int) -> int:
    return int.from_bytes(b[off:off + 8], "little", signed=False)


def parse_raw_battery(payload: bytes) -> dict[str, object]:
    """Parse dji_charger 0x0d/0x1a raw M7 payload (0x2b bytes).

    Offsets are from get_battery_info_from_agent (N3 0900/1300 dji_charger
    are byte-identical). Capacity/cycle fields keep their raw names because
    their units are not established statically.
    """
    raw = bytes(payload)
    out: dict[str, object] = {
        "schema": SCHEMA,
        "source": "m7_raw_0d1a",
        "length": len(raw),
        "valid": False,
        "raw_hex": raw.hex(),
    }
    if len(raw) < 0x2b:
        out["error"] = "short_payload_expected_0x2b"
        return out
    temp_decic = _i16(raw, 0x20)
    flags = raw[0x2a]
    out.update({
        "valid": True,
        "real_soc_pct": raw[0x00],
        "voltage_mv": _u16(raw, 0x01),
        "full_capacity_raw": _u16(raw, 0x05),
        "battery_cycle_time_raw": _u16(raw, 0x08),
        "current_ma": _i16(raw, 0x0e),
        "temperature_decic": temp_decic,
        "temperature_c": round(temp_decic / 10.0, 2),
        "bat_in_pos": bool(raw[0x27]),
        "authen_state": _u16(raw, 0x28),
        "flags_raw": flags,
        "bat_on_charge": flags & 3,
        "protection": (flags >> 5) & 1,
        "pg_state": (flags >> 6) & 1,
        "extra_hex": raw[0x2b:].hex(),
        "units": {
            "real_soc_pct": "percent",
            "voltage_mv": "mV",
            "current_ma": "mA_signed",
            "temperature_decic": "0.1 degC signed",
            "full_capacity_raw": "unverified",
            "battery_cycle_time_raw": "unverified",
        },
    })
    return out


def parse_combined_battery(payload: bytes) -> dict[str, object]:
    """Parse the compact 0x22-byte battery dynamic struct.

    Accepts:
    - 0x22 bytes: raw compact struct from M7 (IntegratedBatteryManager).
    - 0x23 bytes: byte0 status/retcode + compact struct (dji_charger
      dynamic_info_handler 0x0d/0x02 reply / RemoteBatteryManager layout).
    """
    raw = bytes(payload)
    out: dict[str, object] = {
        "schema": SCHEMA,
        "source": "battery_dynamic",
        "length": len(raw),
        "valid": False,
        "raw_hex": raw.hex(),
    }
    if len(raw) < 0x22:
        out["error"] = "short_payload_expected_0x22"
        return out
    if len(raw) == 0x22:
        status = None
        combined = raw
        extra = b""
    else:
        status = raw[0]
        combined = raw[1:1 + 0x22]
        extra = raw[1 + 0x22:]
        if status != 0:
            out.update({"status": status, "extra_hex": extra.hex(),
                        "error": "nonzero_status"})
            return out

    temp_decic = _i16(combined, 0x11)
    flags = _u64(combined, 0x15)
    out.update({
        "valid": True,
        "status": status,
        "voltage_mv": _u32(combined, 0x01),
        "current_ma": _i32(combined, 0x05),
        "temperature_decic": temp_decic,
        "temperature_c": round(temp_decic / 10.0, 2),
        "soc_pct": combined[0x14],
        "flags_raw": flags,
        "soc_warning": (flags >> 48) & 7,
        "tmp_warning_raw": (flags >> 51) & 3,
        "present_state": (flags >> 53) & 1,
        "has_soc_low": (flags >> 56) & 1,
        "closed_reason_bits": flags & 0x1f,
        "charge_state": combined[0x20],
        "auth_type": combined[0x21],
        "byte0": combined[0],
        "extra_hex": extra.hex(),
        "units": {
            "voltage_mv": "mV",
            "current_ma": "mA_signed",
            "temperature_decic": "0.1 degC signed",
            "soc_pct": "percent",
        },
    })
    return out


def load_omc_dir(path: Path) -> dict[str, object]:
    """Read local fixture files from a captured omc-v1 directory (host only)."""
    values: dict[str, str] = {}
    names = ["start", "time_interval"]
    names += [f"temp{i}" for i in range(OMC_TEMP_COUNT)]
    names += [f"voltage{i}" for i in range(OMC_VOLTAGE_COUNT)]
    for name in names:
        p = path / name
        try:
            values[name] = p.read_text(errors="replace")
        except OSError:
            pass
    return parse_omc_snapshot(values)


def _selftest() -> int:
    live = {
        "start": "2\n", "time_interval": "50\n",
        "temp0": "62000\n", "temp1": "60667\n", "temp2": "60667\n",
        "temp3": "60667\n", "temp4": "59666\n",
    }
    for i, v in enumerate([504, 393, 806, 488, 485, 1740, 1297, 1288, 1038, 216, 193, 212]):
        live[f"voltage{i}"] = f"{v}\n"
    parsed = parse_omc_snapshot(live)
    assert parsed["monitor_running"] is True
    assert parsed["temperature_valid"] is True
    assert parsed["temperature_median_mc"] == 60667
    assert parsed["decoded"]["battery_pack"]["pack_voltage_mv"] == 8492.73
    assert parsed["decoded"]["analog_key_voltage5"]["band"] == "release"
    stopped = parse_omc_snapshot({"start": "0", "temp0": "62000"})
    assert stopped["monitor_running"] is False
    assert stopped["temperature_valid"] is False
    assert stopped["voltages_mv"][1] is None

    raw = bytearray(0x2b)
    raw[0] = 73
    raw[1:3] = (8450).to_bytes(2, "little")
    raw[5:7] = (4000).to_bytes(2, "little")
    raw[8:10] = (12).to_bytes(2, "little")
    raw[0x0e:0x10] = (-1234).to_bytes(2, "little", signed=True)
    raw[0x20:0x22] = (285).to_bytes(2, "little", signed=True)
    raw[0x27] = 1
    raw[0x28:0x2a] = (3).to_bytes(2, "little")
    raw[0x2a] = 0x41
    p = parse_raw_battery(raw)
    assert p["valid"] and p["real_soc_pct"] == 73 and p["voltage_mv"] == 8450
    assert p["current_ma"] == -1234 and p["temperature_decic"] == 285
    assert p["bat_in_pos"] and p["pg_state"] == 1 and p["bat_on_charge"] == 1

    combined = bytearray(0x22)
    combined[1:5] = (8450).to_bytes(4, "little")
    combined[5:9] = (-1234).to_bytes(4, "little", signed=True)
    combined[0x11:0x13] = (285).to_bytes(2, "little", signed=True)
    combined[0x14] = 73
    flags = (5 << 48) | (1 << 53) | (1 << 56) | 7
    combined[0x15:0x1d] = flags.to_bytes(8, "little")
    combined[0x20] = 2
    combined[0x21] = 1
    c = parse_combined_battery(combined)
    assert c["valid"] and c["voltage_mv"] == 8450 and c["current_ma"] == -1234
    assert c["temperature_decic"] == 285 and c["soc_pct"] == 73
    assert c["soc_warning"] == 5 and c["present_state"] == 1 and c["has_soc_low"] == 1
    wrapped = parse_combined_battery(b"\x00" + bytes(combined))
    assert wrapped["valid"] and wrapped["voltage_mv"] == 8450
    assert not parse_combined_battery(b"\x00" * 4)["valid"]
    print("n3_telemetry selftest: ALL PASS")
    return 0


def main(argv: Sequence[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("selftest")
    p_omc = sub.add_parser("parse-omc")
    p_omc.add_argument("dir", type=Path)
    p_omc.add_argument("--read-mono-ns", type=int)
    p_omc.add_argument("--now-mono-ns", type=int)
    p_omc.add_argument("--max-age-ms", type=int)
    p_raw = sub.add_parser("parse-raw-hex")
    p_raw.add_argument("hex")
    p_comb = sub.add_parser("parse-combined-hex")
    p_comb.add_argument("hex")
    args = ap.parse_args(argv)

    if args.cmd == "selftest":
        return _selftest()
    if args.cmd == "parse-omc":
        values: dict[str, str] = {}
        names = ["start", "time_interval"]
        names += [f"temp{i}" for i in range(OMC_TEMP_COUNT)]
        names += [f"voltage{i}" for i in range(OMC_VOLTAGE_COUNT)]
        for name in names:
            try:
                values[name] = (args.dir / name).read_text(errors="replace")
            except OSError:
                pass
        result = parse_omc_snapshot(
            values, read_mono_ns=args.read_mono_ns,
            now_mono_ns=args.now_mono_ns, max_age_ms=args.max_age_ms,
        )
    elif args.cmd == "parse-raw-hex":
        result = parse_raw_battery(bytes.fromhex(args.hex))
    else:
        result = parse_combined_battery(bytes.fromhex(args.hex))
    print(json.dumps(result, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
