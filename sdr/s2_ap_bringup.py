#!/usr/bin/env python3
"""
s2_ap_bringup.py — Volatile Sparrow2 AP SDR Hook Bringup on DJI Goggles N3
(fw 01.00.0900) and Goggles 3 (e3t_zv902, fw 01.00.1400 / 01.00.1600).

Supports G3 variants za530_pro, wm1695, universal, wa030 and wa530.  The three
new 1600 variants have live-verified scan/NF layouts for tune/scan/bw/restore
and live-verified search-hold and gain/DC table layouts (0xe0000005 remains the
unsupported-layout guard for mismatched targets).  On G3 1600/enforcing
builds the default on-device staging dir is /data/local/odji (system_data_file);
N3 keeps /data/local/tmp.

Uses battle-tested sparrow2_lk_dump helpers to:
1. Boot Sparrow2 into LK (2ca3:101e) and sync UART console ']'.
2. Patch volatile LK tbb[ap] byte (0x6110bcc9 = 0x57) so flash:modem-sparrow-ap
   decrypts ap.img to 0x00000400 and returns OKAY without jumping yet.
3. Stage ALL 12 stock Sparrow2 images (pub_key, scp, info, amt, pwr, cpnvram, rfnvram,
   ipc, dsp, l1c, cp, ap), redirecting the 7 modem files to `--variant` when selected.
4. Load the matching hook binary into free AP ITCM 0x00051000 and patch 1 word in
   AP's do_system_init table (profile hook slot -> 0x00051001; see PROFILES
   `slot_symbol`, e.g. bsp_version_init for G3 1400/1600 za530_pro or omc_init
   for wm1695/new 1600 variants).
5. Jump to AP via LK console (`chain 0x400`), re-enable sdrs_agent_service so stock
   USB 3.0 2ca3:1020 + 5.8 GHz RFIC + RXDFE0..3 come online cleanly.
6. Verify USB 3.0 SuperSpeed bulk10 SDR channel via `s2_usb3_ctl ping`!

100% volatile RAM only — power-cycle restores 100% stock firmware.
"""
from __future__ import annotations

import argparse
import base64
import os
import posixpath
import re
import shlex
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))
import sparrow2_lk_dump as s2  # noqa: E402

# `omc_check_addr` / `omc_slot` / `expected_omc` are historical key names for the
# AP `do_system_init` `{name_ptr, func_ptr}` table row patched to 0x00051001.
# `slot_symbol` records the actual table string for that row:
#   - G3 1400 / 1600 za530_pro (`e3t_zv902`) patches row `bsp_version_init`
#     at check 0x894 / slot 0x898 (stock 0x0000a625).  This is the live-proven
#     slot and is intentionally kept unchanged; the true `omc_init` row is
#     name 0x89c / func slot 0x8a0 = 0x00022d91 and is NOT patched.
#   - wm1695 and the new 1600 variants patch their actual `omc_init` row.
PROFILES = {
    "e3t_zv300": {
        "label": "Goggles N3 (e3t_zv300, fw 01.00.0900)",
        "hook_bin": ROOT / "s2_ap_hook.bin",
        "omc_check_addr": 0x88C,
        "omc_slot": 0x890,
        "expected_omc": "00028781",
        "l1c_band4_check": 0x71047E3C,
        "l1c_band4_patches": [
            (0x71047E30, 0x00000000),  # disable uncal entry[3]
            (0x71047E3C, 0x0ADF08EC),  # entry[4]: nf 2284..2783
            (0x71047E40, 0x00537924),  # base_khz = 5470500 (exact match @2539)
            (0x71047E48, 0x00000000),  # disable uncal entry[5]
            (0x7104B054, 0x00000888),  # band[3].start = 0
            (0x7104B058, 0x000008EC),  # band[4].start = 2284, band[5].start = 0
            (0x7104B064, 0x00000064),  # band[3].count = 0
            (0x7104B068, 0x000001F4),  # band[4].count = 500, band[5].count = 0
        ],
    },
    "e3t_zv902": {
        "label": "Goggles 3 (e3t_zv902, fw 01.00.1400 / 01.00.1600, za530_pro)",
        "hook_bin": ROOT / "s2_ap_hook_g3.bin",
        "slot_symbol": "bsp_version_init",
        "omc_check_addr": 0x894,
        "omc_slot": 0x898,
        "expected_omc": "0000a625",
        "l1c_band4_check": 0x71047084,
        "l1c_band4_patches": [
            (0x71047078, 0x00000000),  # disable uncal entry[3]
            (0x71047084, 0x0ADF08EC),  # entry[4]: nf 2284..2783
            (0x71047088, 0x00537924),  # base_khz = 5470500 (exact match @2539)
            (0x71047090, 0x00000000),  # disable uncal entry[5]
            (0x710493F4, 0x00000888),  # band[2].start=0x888, band[3].start = 0
            (0x710493F8, 0x000008EC),  # band[4].start = 2284, band[5].start = 0
            (0x71049408, 0x01F40000),  # band[3].count = 0, band[4].count = 500
            (0x7104940C, 0x02270000),  # band[5].count = 0, preserve band[6].count = 0x227
        ],
    },
    "e3t_zv902_wm1695": {
        "label": "Goggles 3 (e3t_zv902, fw 01.00.1600, wm1695)",
        "hook_bin": ROOT / "s2_ap_hook_g3_wm1695.bin",
        "slot_symbol": "omc_init",
        "omc_check_addr": 0x88C,
        "omc_slot": 0x890,
        "expected_omc": "00027a21",
        "l1c_band4_check": 0x71047158,
        "l1c_band4_patches": [
            (0x7104714C, 0x00000000),  # disable uncal entry[3]
            (0x71047158, 0x0ADF08EC),  # entry[4]: nf 2284..2783 (5470.5..5969.5 MHz)
            (0x7104715C, 0x00537924),  # base_khz = 5470500 (exact match @2539)
            (0x71047164, 0x00000000),  # disable uncal entry[5]
            (0x7104AA90, 0x00000888),  # band[2].start=0x888, band[3].start = 0
            (0x7104AA94, 0x000008EC),  # band[4].start = 2284, band[5].start = 0
            (0x7104AAA0, 0x00000064),  # band[2].count = 0x64, band[3].count = 0
            (0x7104AAA4, 0x000001F4),  # band[4].count = 500, band[5].count = 0
        ],
    },
    "e3t_zv902_1600_universal": {
        "label": "Goggles 3 (e3t_zv902, fw 01.00.1600, universal)",
        "hook_bin": ROOT / "s2_ap_hook_g3_universal.bin",
        "slot_symbol": "omc_init",
        "omc_check_addr": 0x8AC,
        "omc_slot": 0x8B0,
        "expected_omc": "0002a4d5",
        "scan_layout_supported": True,
        "l1c_band4_check": 0x71041DA0,
        "l1c_band4_patches": [
            (0x71041D94, 0x00000000),  # disable entry[3] range
            (0x71041DA0, 0x0ADF08EC),  # entry[4]: nf 2284..2783 (5470.5..5969.5 MHz)
            (0x71041DA4, 0x00537924),  # base_khz = 5470500 (exact match @2539)
            (0x71041DAC, 0x00000000),  # disable entry[5] range
            (0x7104303C, 0x08EC0000),  # table0 start[3]=0, start[4]=2284
            (0x71043040, 0x001E0000),  # table0 start[5]=0, preserve start[6]
            (0x71043058, 0x00000064),  # table0 count[2]=0x64, count[3]=0
            (0x7104305C, 0x000001F4),  # table0 count[4]=500, count[5]=0
            (0x71043078, 0x08EC0000),  # table1 mirror start[3]=0, start[4]=2284
            (0x7104307C, 0x001E0000),  # table1 mirror start[5]=0, preserve start[6]
            (0x71043094, 0x00000064),  # table1 mirror count[2]=0x64, count[3]=0
            (0x71043098, 0x000001F4),  # table1 mirror count[4]=500, count[5]=0
        ],
    },
    "e3t_zv902_1600_wa030": {
        "label": "Goggles 3 (e3t_zv902, fw 01.00.1600, wa030)",
        "hook_bin": ROOT / "s2_ap_hook_g3_wa030.bin",
        "slot_symbol": "omc_init",
        "omc_check_addr": 0x8A4,
        "omc_slot": 0x8A8,
        "expected_omc": "000260f5",
        "scan_layout_supported": True,
        "l1c_band4_check": 0x71041DD4,
        "l1c_band4_patches": [
            (0x71041DC8, 0x00000000),  # disable entry[3] range
            (0x71041DD4, 0x0ADF08EC),  # entry[4]: nf 2284..2783 (5470.5..5969.5 MHz)
            (0x71041DD8, 0x00537924),  # base_khz = 5470500 (exact match @2539)
            (0x71041DE0, 0x00000000),  # disable entry[5] range
            (0x7104306C, 0x08EC0000),  # table0 start[3]=0, start[4]=2284
            (0x71043070, 0x001E0000),  # table0 start[5]=0, preserve start[6]
            (0x71043088, 0x00000064),  # table0 count[2]=0x64, count[3]=0
            (0x7104308C, 0x000001F4),  # table0 count[4]=500, count[5]=0
            (0x710430A8, 0x08EC0000),  # table1 mirror start[3]=0, start[4]=2284
            (0x710430AC, 0x001E0000),  # table1 mirror start[5]=0, preserve start[6]
            (0x710430C4, 0x00000064),  # table1 mirror count[2]=0x64, count[3]=0
            (0x710430C8, 0x000001F4),  # table1 mirror count[4]=500, count[5]=0
        ],
    },
    "e3t_zv902_1600_wa530": {
        "label": "Goggles 3 (e3t_zv902, fw 01.00.1600, wa530)",
        "hook_bin": ROOT / "s2_ap_hook_g3_wa530.bin",
        "slot_symbol": "omc_init",
        "omc_check_addr": 0x8AC,
        "omc_slot": 0x8B0,
        "expected_omc": "0002a431",
        "scan_layout_supported": True,
        "l1c_band4_check": 0x71041D4C,
        "l1c_band4_patches": [
            (0x71041D40, 0x00000000),  # disable entry[3] range
            (0x71041D4C, 0x0ADF08EC),  # entry[4]: nf 2284..2783 (5470.5..5969.5 MHz)
            (0x71041D50, 0x00537924),  # base_khz = 5470500 (exact match @2539)
            (0x71041D58, 0x00000000),  # disable entry[5] range
            (0x71042FE4, 0x08EC0000),  # table0 start[3]=0, start[4]=2284
            (0x71042FE8, 0x001E0000),  # table0 start[5]=0, preserve start[6]
            (0x71043000, 0x00000064),  # table0 count[2]=0x64, count[3]=0
            (0x71043004, 0x000001F4),  # table0 count[4]=500, count[5]=0
            (0x71043020, 0x08EC0000),  # table1 mirror start[3]=0, start[4]=2284
            (0x71043024, 0x001E0000),  # table1 mirror start[5]=0, preserve start[6]
            (0x7104303C, 0x00000064),  # table1 mirror count[2]=0x64, count[3]=0
            (0x71043040, 0x000001F4),  # table1 mirror count[4]=500, count[5]=0
        ],
    },
}
USB3_CTL = ROOT / "s2_usb3_ctl"
LOCAL_DIE_PROBE = ROOT / "die-usb" / "die_probe"
DEFAULT_STAGE_DIR = "/data/local/tmp"
G3_1600_STAGE_DIR = "/data/local/odji"
STAGE_DIR_RE = re.compile(r"^/[A-Za-z0-9_./-]+$")
VENDOR_MODEM_ROOT = "/vendor/modem_firmware/sparrow2"
DEVICE_FACTS_CMD = (
    "getprop ro.product.device 2>/dev/null; "
    "getprop ro.build.display.id 2>/dev/null; "
    "getprop ro.build.version.incremental 2>/dev/null; "
    "getenforce 2>/dev/null || true"
)
# Exact ap.img sizes of the verified image sets, keyed by product and by
# product:variant when a vendor subdirectory holds a different build.
EXPECTED_AP_SIZES = {
    "e3t_zv300": 298688,
    "e3t_zv902": 317344,
    "e3t_zv902:za530_pro": 317344,
    "e3t_zv902:wm1695": 309600,
    "e3t_zv902:universal": 390336,
    "e3t_zv902:wa030": 345024,
    "e3t_zv902:wa530": 388992,
}
G3_VARIANT_PROFILES = {
    "za530_pro": "e3t_zv902",
    "wm1695": "e3t_zv902_wm1695",
    "universal": "e3t_zv902_1600_universal",
    "wa030": "e3t_zv902_1600_wa030",
    "wa530": "e3t_zv902_1600_wa530",
}
G3_ONLY_VARIANTS = frozenset({"wm1695", "universal", "wa030", "wa530"})
UNSUPPORTED_G3_VARIANTS = frozenset(
    {"wa020", "wa140", "wa233", "wa520", "wa521", "za530_lite"}
)
VARIANT_RE = re.compile(r"^[A-Za-z0-9_]+$")
VARIANT_PARTS = {
    "modem-sparrow-scp": "scp.img",
    "modem-sparrow-pwr": "pwr.bin",
    "modem-sparrow-ipc": "ipc.bin",
    "modem-sparrow-dsp": "dsp.img",
    "modem-sparrow-l1c": "l1c.img",
    "modem-sparrow-cp": "cp.img",
    "modem-sparrow-ap": "ap.img",
}

STAGES = [
    ("modem-pub_key",         "/vendor/modem_firmware/sparrow2/bootarea.img"),
    ("modem-sparrow-scp",     "/vendor/modem_firmware/sparrow2/scp.img"),
    ("modem-sparrow-info",    "/cali/sdr/nvram/share_info.bin"),
    ("modem-sparrow-amt",     "/cali/sdr/nvram/amt.bin"),
    ("modem-sparrow-pwr",     "/vendor/modem_firmware/sparrow2/pwr.bin"),
    ("modem-sparrow-cpnvram", "/cali/sdr/nvram/cp_nvram.bin"),
    ("modem-sparrow-rfnvram", "/cali/sdr/nvram/rf_nvram.bin"),
    ("modem-sparrow-ipc",     "/vendor/modem_firmware/sparrow2/ipc.bin"),
    ("modem-sparrow-dsp",     "/vendor/modem_firmware/sparrow2/dsp.img"),
    ("modem-sparrow-l1c",     "/vendor/modem_firmware/sparrow2/l1c.img"),
    ("modem-sparrow-cp",      "/vendor/modem_firmware/sparrow2/cp.img"),
    ("modem-sparrow-ap",      "/vendor/modem_firmware/sparrow2/ap.img"),
]


def validate_variant_name(variant: str) -> str:
    """Validate a Sparrow2 vendor subdirectory variant name."""
    if not VARIANT_RE.fullmatch(variant):
        raise ValueError(f"Invalid modem variant name {variant!r}")
    return variant


def build_stages(variant: str | None = None) -> list[tuple[str, str]]:
    """Build the 12-stage Sparrow2 fastboot list, optionally selecting a vendor variant subdir."""
    if variant is None:
        return list(STAGES)
    clean = validate_variant_name(variant)
    return [
        (
            part,
            f"{VENDOR_MODEM_ROOT}/{clean}/{VARIANT_PARTS[part]}"
            if part in VARIANT_PARTS
            else path,
        )
        for part, path in STAGES
    ]


def stage_path(stages: list[tuple[str, str]], part: str) -> str:
    """Return the device path for a named stage partition."""
    for stage_part, path in stages:
        if stage_part == part:
            return path
    raise KeyError(f"Stage {part!r} not found")


def parse_image_meta(text: str) -> tuple[int | None, str | None]:
    """Parse SIZE=<bytes> and MD5=<hex> lines from device shell output."""
    size: int | None = None
    md5: str | None = None
    for raw_line in text.splitlines():
        line = raw_line.strip()
        m_sz = re.match(r"^SIZE=\s*(\d+)$", line)
        if m_sz:
            size = int(m_sz.group(1))
            continue
        m_md5 = re.match(r"^MD5=\s*([0-9a-fA-F]{32})\b", line)
        if m_md5:
            md5 = m_md5.group(1).lower()
    return size, md5


def evaluate_modem_preflight(
    product: str,
    variant: str | None,
    pigeon_type: str | None,
    ap_size: int | None,
    ap_md5: str | None,
    l1c_size: int | None,
    l1c_md5: str | None,
    za530_pro_ap_size: int | None = None,
    force_mismatch: bool = False,
) -> tuple[bool, str]:
    """Check staged Sparrow2 ap.img size against the verified profile before resetting the die."""
    pigeon_str = pigeon_type or "unknown"
    ap_str = f"{ap_size}B({ap_md5 or '?'})" if ap_size is not None else "missing"
    l1c_str = f"{l1c_size}B({l1c_md5 or '?'})" if l1c_size is not None else "missing"
    summary = f"pigeon_current_type={pigeon_str} ap.img={ap_str} l1c.img={l1c_str}"

    expected_sz = EXPECTED_AP_SIZES.get(f"{product}:{variant}") if variant else EXPECTED_AP_SIZES.get(product)
    if expected_sz is None or ap_size is None or ap_size == expected_sz:
        return True, summary

    msg = (
        f"Modem image size mismatch ({summary}): "
        f"expected ap.img={expected_sz}B for {product}, got {ap_size}B."
    )
    if product == "e3t_zv902" and variant is None and za530_pro_ap_size == expected_sz:
        msg += (
            f" {VENDOR_MODEM_ROOT}/za530_pro/ap.img matches {expected_sz}B; "
            "re-run with --variant za530_pro (or ODJI_MODEM_VARIANT=za530_pro)."
        )
    if force_mismatch:
        return True, f"WARNING (forced): {msg}"
    return False, f"{msg} Pass --allow-size-mismatch to override."


def inspect_device_image(transport: str, path: str) -> tuple[int | None, str | None]:
    """Read file byte size and md5sum on the device (read-only)."""
    qpath = shlex.quote(path)
    out = s2.run_adb(
        transport,
        f"if [ -f {qpath} ]; then "
        f"printf 'SIZE=%s\\n' \"$(wc -c < {qpath})\"; "
        f"printf 'MD5=%s\\n' \"$(md5sum {qpath})\"; "
        f"fi",
        timeout=5.0,
    )
    return parse_image_meta(out)


def read_pigeon_type(transport: str) -> str | None:
    """Read /cali/sdr/nvram/pigeon_current_type on the device if present."""
    out = s2.run_adb(
        transport,
        "cat /cali/sdr/nvram/pigeon_current_type 2>/dev/null || true",
        timeout=5.0,
    ).strip()
    return out or None


def validate_stage_dir(path: str) -> str:
    """Validate and normalize an absolute on-device staging directory."""
    if not STAGE_DIR_RE.fullmatch(path) or ".." in path.split("/"):
        raise ValueError(f"Invalid device stage directory {path!r}")
    clean = posixpath.normpath(path)
    if clean.startswith("//"):
        clean = "/" + clean.lstrip("/")
    if clean == "/" or ".." in clean.split("/"):
        raise ValueError(f"Invalid device stage directory {path!r}")
    return clean


def build_stage_paths(stage_dir: str = DEFAULT_STAGE_DIR) -> dict[str, str]:
    """Build remote paths inside a validated on-device staging directory."""
    clean = validate_stage_dir(stage_dir)
    return {
        "dir": clean,
        "die_probe": f"{clean}/die_probe",
        "hook_bin": f"{clean}/s2_ap_hook.bin",
        "usb3_ctl": f"{clean}/s2_usb3_ctl",
    }


def read_device_facts(transport: str) -> str:
    """Read read-only build/SELinux facts used to choose the staging dir."""
    try:
        return s2.run_adb(transport, DEVICE_FACTS_CMD, timeout=5.0)
    except Exception:
        return ""


def choose_stage_dir(
    product: str,
    requested: str | None = None,
    env_value: str | None = None,
    device_facts: str = "",
) -> str:
    """Resolve the staging dir: explicit/env wins, else G3 1600/enforcing -> odji."""
    selected = requested if requested is not None and requested != "" else env_value
    if selected:
        return validate_stage_dir(selected)
    facts = (device_facts or "").lower()
    if product == "e3t_zv902" and any(
        marker in facts for marker in ("38460", "01.00.1600", "enforcing")
    ):
        return G3_1600_STAGE_DIR
    return DEFAULT_STAGE_DIR


def push_via_shell_b64(transport: str, local: Path, remote: str) -> None:
    """Stream a local file over stdin via adb shell (u:r:su:s0) base64 -d."""
    encoded = base64.encodebytes(local.read_bytes())
    remote_dir = shlex.quote(posixpath.dirname(remote))
    remote_q = shlex.quote(remote)
    subprocess.run(
        [
            "adb",
            "-t",
            transport,
            "shell",
            f"mkdir -p {remote_dir} && base64 -d > {remote_q}",
        ],
        input=encoded,
        check=True,
    )


def push_device_file(transport: str, local: Path, remote: str) -> None:
    """Push a local binary/blob to the device, falling back to su-shell base64 -d."""
    if posixpath.dirname(remote) == DEFAULT_STAGE_DIR:
        try:
            subprocess.run(["adb", "-t", transport, "push", str(local), remote], check=True)
            return
        except subprocess.CalledProcessError:
            pass
    push_via_shell_b64(transport, local, remote)


def select_profile(product: str, variant: str | None = None) -> dict:
    """Select the Sparrow2 hook/Band-4 profile for a product and optional modem variant."""
    if variant is not None:
        variant = validate_variant_name(variant)
    if product == "e3t_zv300":
        if variant in G3_ONLY_VARIANTS:
            raise ValueError(
                f"Variant {variant!r} is only supported on e3t_zv902, not {product!r}"
            )
        return PROFILES[product]
    if product == "e3t_zv902":
        if variant is None or variant == "za530_pro":
            return PROFILES["e3t_zv902"]
        key = G3_VARIANT_PROFILES.get(variant)
        if key is not None:
            return PROFILES[key]
        if variant in UNSUPPORTED_G3_VARIANTS:
            raise ValueError(
                f"Modem variant {variant!r} has no verified SDR hook profile on e3t_zv902 "
                f"(supported: {', '.join(sorted(G3_VARIANT_PROFILES))})"
            )
        raise ValueError(
            f"Unsupported modem variant {variant!r} for e3t_zv902; "
            f"supported: {', '.join(sorted(G3_VARIANT_PROFILES))}"
        )
    raise ValueError(f"Unsupported goggles product {product!r}")


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    """Parse CLI options for s2_ap_bringup.py."""
    ap = argparse.ArgumentParser(
        description="Volatile Sparrow2 AP SDR hook bringup on DJI Goggles N3 / G3."
    )
    ap.add_argument(
        "--variant",
        default=os.environ.get("ODJI_MODEM_VARIANT") or None,
        help=(
            "Sparrow2 subdir under /vendor/modem_firmware/sparrow2 "
            "(za530_pro, wm1695, universal, wa030, wa530)"
        ),
    )
    ap.add_argument(
        "--product",
        default=os.environ.get("ODJI_PRODUCT") or None,
        choices=("e3t_zv300", "e3t_zv902"),
        help="Target goggles product override (default: auto-detect via adb)",
    )
    ap.add_argument(
        "--allow-size-mismatch",
        action="store_true",
        default=os.environ.get("ODJI_ALLOW_SIZE_MISMATCH") == "1",
        help="Continue even if ap.img byte size differs from the verified profile",
    )
    ap.add_argument(
        "--stage-dir",
        default=os.environ.get("ODJI_STAGE_DIR") or None,
        help=(
            "On-device staging dir for helper binaries (default: /data/local/odji on "
            "G3 1600/enforcing, /data/local/tmp otherwise)"
        ),
    )
    ap.add_argument(
        "--dry-run",
        action="store_true",
        help="Run device preflight checks and print stage paths without touching gpio0/BootROM",
    )
    return ap.parse_args(argv)


def wait_usb_pid(transport: str, pid: str, timeout: float = 12.0) -> str | None:
    t0 = time.monotonic()
    while time.monotonic() - t0 < timeout:
        out = s2.run_adb(
            transport,
            f"grep -l {pid} /sys/bus/usb/devices/*/idProduct 2>/dev/null || true",
            timeout=5.0,
        )
        if out.strip():
            return out.strip().splitlines()[0]
        time.sleep(0.25)
    return None


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    try:
        stages = build_stages(args.variant)
    except ValueError as e:
        print(f"ERROR: {e}", file=sys.stderr)
        return 1

    transport, product = s2.detect_goggles_transport(args.product)
    try:
        prof = select_profile(product, args.variant)
        facts = read_device_facts(transport) if (
            product == "e3t_zv902" and not args.stage_dir and not os.environ.get("ODJI_STAGE_DIR")
        ) else ""
        stage_dir = choose_stage_dir(
            product,
            requested=args.stage_dir,
            env_value=os.environ.get("ODJI_STAGE_DIR") or None,
            device_facts=facts,
        )
        stage_paths = build_stage_paths(stage_dir)
    except ValueError as e:
        print(f"ERROR: {e}", file=sys.stderr)
        return 1
    hook_bin: Path = prof["hook_bin"]

    print(f"[*] Target {prof['label']} detected at adb transport {transport}", flush=True)

    ap_img_path = stage_path(stages, "modem-sparrow-ap")
    l1c_img_path = stage_path(stages, "modem-sparrow-l1c")
    pigeon_type = read_pigeon_type(transport)
    ap_size, ap_md5 = inspect_device_image(transport, ap_img_path)
    l1c_size, l1c_md5 = inspect_device_image(transport, l1c_img_path)
    za530_pro_ap_size: int | None = None
    if (
        product == "e3t_zv902"
        and args.variant is None
        and ap_size != EXPECTED_AP_SIZES.get(product)
    ):
        za530_pro_ap_size, _ = inspect_device_image(
            transport, f"{VENDOR_MODEM_ROOT}/za530_pro/ap.img"
        )

    ok, preflight_msg = evaluate_modem_preflight(
        product=product,
        variant=args.variant,
        pigeon_type=pigeon_type,
        ap_size=ap_size,
        ap_md5=ap_md5,
        l1c_size=l1c_size,
        l1c_md5=l1c_md5,
        za530_pro_ap_size=za530_pro_ap_size,
        force_mismatch=args.allow_size_mismatch,
    )
    print(f"[*] Modem preflight: {preflight_msg}", flush=True)
    if not ok:
        return 1

    if args.dry_run:
        print(f"[*] Dry-run device stage dir: {stage_paths['dir']}")
        print("[*] Dry-run stage paths:")
        for part, path in stages:
            print(f"    {part:22s} <- {path}")
        return 0

    if not hook_bin.exists() or not USB3_CTL.exists():
        print("ERROR: Run sdr/build.sh first!", file=sys.stderr)
        return 1

    die_probe = stage_paths["die_probe"]
    hook_remote = stage_paths["hook_bin"]
    usb3_ctl_remote = stage_paths["usb3_ctl"]

    push_device_file(transport, hook_bin, hook_remote)
    push_device_file(transport, USB3_CTL, usb3_ctl_remote)
    chmod_targets = [shlex.quote(usb3_ctl_remote)]
    if LOCAL_DIE_PROBE.exists():
        push_device_file(transport, LOCAL_DIE_PROBE, die_probe)
        chmod_targets.append(shlex.quote(die_probe))
    s2.run_adb(transport, "chmod 755 " + " ".join(chmod_targets), timeout=5.0)

    hook_sz = hook_bin.stat().st_size
    copy_sz = (hook_sz + 0xfff) & ~0xfff
    print(f"[*] {hook_bin.name}: {hook_sz} B -> 0x00051000 (copy 0x{copy_sz:x} B)", flush=True)

    console: s2.LkConsole | None = None
    try:
        lk_node = s2.boot_sparrow2_to_lk(
            transport, die_probe, stage_path(stages, "modem-pub_key")
        )
        console = s2.LkConsole(transport)
        time.sleep(0.3)
        console.drain(0.3)
        console.sync_prompt()
        print("[+] LK console ']' synced", flush=True)

        def lk_cmd(cmd: str, wait: float = 0.2) -> str:
            console.send_cmd(cmd)
            time.sleep(wait)
            return console.drain(0.2).decode("latin1", errors="replace").strip()

        # Prevent flash:modem-sparrow-ap from auto-jumping before we install the hook
        lk_cmd("mb 0x6110bcc9 0x57")

        for part, path in stages:
            out = s2.run_adb(
                transport,
                f"DIE_PROBE_ALLOW_SEND=1 {die_probe} {lk_node} fbflash {part} {shlex.quote(path)}",
                timeout=30.0,
            )
            if "OKAY" not in out:
                raise RuntimeError(f"fbflash {part} failed: {out}")
            console.drain(0.15)
        print("[+] All 12 stock Sparrow2 images staged (ap.img decrypted @ 0x400)", flush=True)
        console.sync_prompt()

        # Verify the AP do_system_init table row matches the stock profile expectation.
        # Note: the historical keys are still named omc_*; for e3t_zv902 this row is
        # actually bsp_version_init (0x894/0x898, live-proven), not true omc_init.
        omc_check_addr = prof["omc_check_addr"]
        omc_slot = prof["omc_slot"]
        expected_omc = prof["expected_omc"]
        slot_symbol = prof.get("slot_symbol", "?")
        pre = lk_cmd(f"dw 0x{omc_check_addr:x} 8")
        print(
            f"[*] Pre-patch 0x{omc_check_addr:x} ({slot_symbol} slot): {pre}",
            flush=True,
        )
        if expected_omc not in pre.lower():
            raise RuntimeError(
                f"Unexpected word at 0x{omc_slot:x} ({slot_symbol}, expected {expected_omc}): {pre}"
            )

        # Download s2_ap_hook.bin into LK fastboot buffer (0x61128000) -> AP ITCM 0x51000
        out = s2.run_adb(
            transport,
            f"DIE_PROBE_ALLOW_SEND=1 {shlex.quote(die_probe)} {shlex.quote(lk_node)} fbdownload {shlex.quote(hook_remote)}",
            timeout=15.0,
        )
        if "OKAY" not in out:
            raise RuntimeError(f"fbdownload s2_ap_hook.bin failed: {out}")
        console.drain(0.15)
        console.sync_prompt()

        lk_cmd(f"mc 0x61128000 0x51000 0x{copy_sz:x}")
        post_hook = lk_cmd("dw 0x51000 16")
        print(f"[*] Hook @ 0x51000: {post_hook}", flush=True)

        # Patch 1 word in AP do_system_init: hook slot -> odji_omc_hook (0x00051001)
        lk_cmd(f"mw 0x{omc_slot:x} 0x00051001")

        # Expand L1C calibrated Band 4 (5.8 GHz) in volatile L1C ITCM from 5725.5..5874.5 MHz
        # to full continuous 5470.5..5969.5 MHz (NF 0x08ec..0x0adf, 500 MHz -> all 48 analog
        # FPV channels incl. Raceband R1-R8 5658..5917 MHz & Boscam E4-E8 5645..5945 MHz).
        l1c_check = prof["l1c_band4_check"]
        pre_l1c = lk_cmd(f"dw 0x{l1c_check:x} 4")
        if "0a8009eb" in pre_l1c.lower():
            for paddr, pval in prof["l1c_band4_patches"]:
                lk_cmd(f"mw 0x{paddr:x} 0x{pval:08x}", wait=0.05)
            print("[+] L1C Band 4 expanded to full 5470.5..5969.5 MHz (NF 0x08ec..0x0adf)", flush=True)
        else:
            print(f"[!] L1C 0x{l1c_check:x} mismatch (skipping band expansion): {pre_l1c}", flush=True)

        # Redirect data-partition tbb entries (r5 in {2,3,4,5,6,8,9}) to 0x06 (stock AP boot path
        # at 0x6110bcd4: fastboot_okay + "ghs" + lk_init_level USB teardown + arch_chain_load(0x400))!
        for addr in (0x6110bcca, 0x6110bccb, 0x6110bccc, 0x6110bccd, 0x6110bcce, 0x6110bcd0, 0x6110bcd1):
            lk_cmd(f"mb 0x{addr:08x} 0x06", wait=0.05)

        print("[*] Triggering LK stock AP boot (0x6110bcd4) via fbflash modem-sparrow-dsp...", flush=True)
        dsp_img_path = stage_path(stages, "modem-sparrow-dsp")
        out = s2.run_adb(
            transport,
            f"DIE_PROBE_ALLOW_SEND=1 {shlex.quote(die_probe)} {shlex.quote(lk_node)} "
            f"fbflash modem-sparrow-dsp {shlex.quote(dsp_img_path)}",
            timeout=15.0,
        )
        print(f"[*] Trigger fbflash result: {out.strip()}", flush=True)

        # Drain AP boot banner for ~2.5s while USB 3.0 enumerates
        boot_lines = console.drain(2.5).decode("latin1", errors="replace")
        console.close()
        console = None

        print("[*] AP UART boot excerpt:")
        for ln in boot_lines.splitlines():
            if any(k in ln for k in ("ODJI", "usb", "bulk", "omc", "cp", "l1c", "ERR", "FAIL", "init", "boot")):
                print("   ", ln)

        # Check USB 3.0 2ca3:1020 enumeration BEFORE starting sdrs_agent_service
        dev_hit = wait_usb_pid(transport, "1020", 8.0)
        if not dev_hit:
            print("[!] Full AP UART log:\n" + boot_lines)
            raise RuntimeError("Sparrow2 hooked AP did not enumerate 2ca3:1020!")

        dev_dir = posixpath.dirname(dev_hit)
        spd = s2.run_adb(transport, f"cat {dev_dir}/speed 2>/dev/null || true", timeout=5.0).strip()
        print(f"[+] Hooked AP enumerated 2ca3:1020 at {dev_dir} (speed={spd} Mbps)!", flush=True)

        # First ping BEFORE sdrs_agent_service (to prove hook works standalone too!)
        time.sleep(0.5)
        p0 = subprocess.run(["adb", "-t", transport, "shell", f"{shlex.quote(usb3_ctl_remote)} ping"],
                            text=True, capture_output=True)
        print(f"[*] Pre-sdrs_agent ping (rc={p0.returncode}): {(p0.stdout + p0.stderr).strip()}", flush=True)

        # Now start sdrs_agent_service so stock CP/L1C/RFIC/RXDFE handshake runs!
        print("[*] Starting dji.sdrs_agent_service=1 (stock 5.8 GHz RFIC/RXDFE bringup)...", flush=True)
        s2.run_adb(transport, "setprop dji.sdrs_agent_service 1", timeout=5.0)
        time.sleep(3.5)

        # Verify 2ca3:1020 is STILL our hooked AP (if sdrs_agent didn't reset Sparrow2)
        for attempt in range(5):
            p = subprocess.run(["adb", "-t", transport, "shell", f"{shlex.quote(usb3_ctl_remote)} ping"],
                               text=True, capture_output=True)
            if p.returncode == 0:
                print(f"[+++] POST-SDRS_AGENT USB 3.0 PING OK: {p.stdout.strip()}", flush=True)
                return 0
            print(f"    retry {attempt+1}: {(p.stdout + p.stderr).strip()}", flush=True)
            time.sleep(0.6)
        return 1
    except Exception as e:
        print(f"[!] ERROR: {e}", file=sys.stderr)
        if console is not None:
            console.close()
        s2.run_adb(transport, "setprop dji.sdrs_agent_service 1", timeout=5.0)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
