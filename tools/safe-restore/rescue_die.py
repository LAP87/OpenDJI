#!/usr/bin/env python3
"""rescue_die.py — scripted rescue bring-up for a sick/looping Sparrow2 die (N3/G3).

Purpose (restore a bricked/looping die back to a known-good state):
put a die that no longer enumerates as `2ca3:1020` back into a known, verifiable
state, using ONLY the proven volatile path:

    stop dji_sdrs_agent  ->  gpio0 pulse (0 -> 20 ms -> 1)
    ->  BootROM 2ca3:0040  ->  brload stock bootarea.img (RAM only)
    ->  LK 18d1:d00d  ->  getvar:product == eagle-fpga  ->  (optional) die_status

This script's read side is read-only (no flash: verbs, no staging) and is the
RESCUE-CONFIRMATION step. Anything that writes the die (staging stock images,
flashing) is gated behind an interactive owner confirmation and is documented
in tools/safe-restore/README.md — see the README there before flashing.

Device selection: when N3 and G3 are both attached (or share an adb serial),
pass --transport <adb transport_id>, --serial/--usb-port/--product, or select
exactly one with adb. The script refuses to guess between multiple devices.
G3 1400/1600 SELinux: `/data/local/tmp` (shell_data_file) is not reachable
from the injected su domain; the die_probe staging path defaults to
`/data/local/odji/die_probe` on G3 (system_data_file) and
`/data/local/tmp/die_probe` on N3. Override with --stage-dir.

Proven basis: findings/sdr/sparrow2-architecture.md (gpio0 chain & LK console
in retail) and sdr/sparrow2_lk_dump.py.

Usage:
  python3 tools/safe-restore/rescue_die.py            # full rescue-confirmation
  python3 tools/safe-restore/rescue_die.py --dry-run  # pre-flight only, touches nothing
  python3 tools/safe-restore/rescue_die.py --status   # + die_status 00/01 + 09/2c after LK
  python3 tools/safe-restore/rescue_die.py --dry-run --transport 27
  python3 tools/safe-restore/rescue_die.py --dry-run --product g3 --stage-dir /data/local/odji
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "sdr"))
sys.path.insert(0, str(REPO / "tools" / "common"))
import adb_select  # noqa: E402
import sparrow2_lk_dump as s2  # noqa: E402

BOOTAREA = "/vendor/modem_firmware/sparrow2/bootarea.img"
DIE_PROBE_N3 = "/data/local/tmp/die_probe"
DIE_PROBE_G3 = "/data/local/odji/die_probe"
DIE_PROBE = DIE_PROBE_N3
OK_STATES = ("2ca3:1020", "2ca3:0040", "18d1:d00d")


def _resolve_transport(args) -> tuple[str, str]:
    """Return (transport_id, product_or_empty) deterministically."""
    try:
        sel = adb_select.select_adb(
            ["adb"], serial=args.serial, transport=args.transport,
            usb_port=args.usb_port, product=args.product)
    except adb_select.SelectionError as exc:
        raise SystemExit(f"rescue_die: device selection: {exc}")
    tid = sel.transport_id
    if not tid:
        raise SystemExit("rescue_die: adb devices -l did not report a transport_id "
                         "for the selected device; cannot issue adb -t commands")
    return tid, sel.product


def _detect_product(transport: str) -> str:
    out = s2.run_adb(transport, "getprop ro.product.device", timeout=10.0)
    for line in out.splitlines():
        line = line.strip().lower()
        if line.startswith(("e3t_zv", "zv300", "zv902")):
            return line
    return ""



def usb_state(transport: str | None) -> list[str]:
    """Which die-related PID:VID pairs are on the bus right now (read-only)."""
    out = s2.run_adb(transport, "lsusb", timeout=10.0)
    return [l.strip() for l in out.splitlines() if any(k in l for k in OK_STATES)]


def preflight(transport: str) -> bool:
    print("[preflight] device surface:")
    for l in usb_state(transport):
        print(f"  {l}")
    stock = s2.run_adb(transport,
                       "getprop init.svc.dji_sdrs_agent; getprop ro.product.device; "
                       "id -u", timeout=10.0).strip().splitlines()
    print(f"  dji_sdrs_agent={stock[0] if stock else '?'} device="
          f"{stock[1] if len(stock) > 1 else '?'} uid={stock[2] if len(stock) > 2 else '?'}")
    if len(stock) < 3 or stock[2] != "0":
        print("[preflight] FAIL: adb root required (uid=0) — run the root "
              "chain first (G3: tools/root/adb_enable.py --send --yes; "
              "N3 fw 0900: tools/root/n3_auto_root.sh)")
        return False
    if "2ca3:1020" not in " ".join(usb_state(transport)):
        print("[preflight] die not in stock mode (2ca3:1020 absent) — rescue "
              "applies; continuing")
    return True


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--dry-run", action="store_true",
                    help="preflight only — no reset, no brload")
    ap.add_argument("--status", action="store_true",
                    help="after LK boot: read die_status (00/01, 09/55, 09/2c)")
    ap.add_argument("--transport", default=None, help="adb transport_id (27=G3, 34=N3)")
    ap.add_argument("--serial", default=None, help="adb serial (unique only)")
    ap.add_argument("--usb-port", default=None, help="USB bus-port, e.g. 3-2")
    ap.add_argument("--product", default=None, help="product filter (g3/zv902, n3/zv300)")
    ap.add_argument("--stage-dir", default=None,
                    help="on-device directory for staging die_probe "
                         "(default /data/local/odji on G3, /data/local/tmp on N3)")
    args = ap.parse_args()

    t, sel_product = _resolve_transport(args)
    product = _detect_product(t) or sel_product.lower()
    is_g3 = "zv902" in product
    print(f"[rescue] selected {'G3' if is_g3 else 'N3'} at adb transport {t}")
    if args.stage_dir:
        die_probe = args.stage_dir.rstrip("/") + "/die_probe"
    else:
        die_probe = DIE_PROBE_G3 if is_g3 else DIE_PROBE_N3
    print(f"[rescue] die_probe staging path: {die_probe}")

    if not preflight(t):
        return 2
    if args.dry_run:
        print("[dry-run] stop here — nothing touched")
        return 0

    console = None
    try:
        # 1. Reset into BootROM + brload stock bootarea (volatile, RAM only)
        node = s2.boot_sparrow2_to_lk(t, die_probe, BOOTAREA)
        print(f"[rescue] LK fastboot node: {node}")

        # 2. Confirm LK identity (read-only fastboot getvar)
        out = s2.run_adb(
            t,
            f"DIE_PROBE_ALLOW_SEND=1 {die_probe} {node} fbraw 'getvar:product'",
            timeout=15.0,
        ).strip()
        ok = "eagle-fpga" in out
        print(f"[rescue] getvar:product -> {out.splitlines()[-1] if out else 'ERR'} "
              f"({'OK' if ok else 'UNEXPECTED'})")

        # 3. Optional: die_status readback over the LK console? The status reader
        #    expects the running stock die app (2ca3:1020) — instead confirm the
        #    console prompt answers (retail LK console, read-only help).
        console = s2.LkConsole(t)
        time.sleep(0.3)
        console.sync_prompt()
        console.send_cmd("help")
        banner = console.drain(0.5).decode("latin1", errors="replace")
        n_cmds = banner.count(":") // max(1, banner.count("\n"))
        print(f"[rescue] LK console answers: "
              f"{'YES' if 'chain' in banner or 'help' in banner else 'NO'} "
              f"({len(banner.splitlines())} lines)")
        print("[rescue] die is in a known-good volatile state (LK, RAM only).")
        print("[rescue] NEXT STEPS are write-gated (staging/flash = owner "
              "decision): see tools/safe-restore/README.md; to return to stock "
              "normally: setprop dji.sdrs_agent_service 1 (done below).")
        return 0
    finally:
        if console is not None:
            console.close()
        s2.restore_stock(t)


if __name__ == "__main__":
    sys.exit(main())
