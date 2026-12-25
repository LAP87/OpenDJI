#!/usr/bin/env python3
"""Read-only preflight gates before a controlled N3 SD-OS kexec boot.

The helper never writes to the device, never mounts SD partitions, never runs
``kexec``, ``reboot``, ``insmod`` or ``setprop``. It has three independent
parts, each selectable without the others:

  --backup DIR    run ``safe_restore.py verify --complete`` and check the
                  recorded slot/crash/wipe/bootrom metadata baseline
  --payload DIR   verify local ``checksums.sha256``/``payload.sha256`` hashes,
                  manifest/build identity, bootargs and the blocker #1
                  tuning-save witness in payload-report.json
  --card-root DIR additionally verify a mounted N3ROOT tree: ``.n3-boot``
                  payload hashes and the autoboot ``DISABLED`` marker
  --live          collect read-only stock N3 state over ADB: build/SELinux/
                  slot/vendor mount/14 vendor entries, kexec slots, boot0/boot1
                  force_ro, ``unrd`` slot/crash counters, SD partition names
                  and no SD mounts. Binary-safe output decoding avoids the
                  non-UTF-8 ``unrd`` absent-key byte.

Exit codes: 0 all selected gates pass (warnings allowed), 1 at least one FAIL,
2 usage/IO error.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
from typing import Dict, Iterable, List, Optional, Tuple

REPO = Path(__file__).resolve().parents[2]
SAFE_RESTORE = REPO / "tools/safe-restore/safe_restore.py"

EXPECTED_DEVICE = "e3t_zv300"
EXPECTED_BUILD = "29024"
EXPECTED_SLOT = "2"
EXPECTED_VENDOR_ENTRIES = 14
EXPECTED_UNRD_KEYS = {
    "boot.mode": "none",
    "boot_partition1.slot": "1",
    "boot_partition2.slot": "2",
    "slot_1.status_active": "0",
    "slot_1.status_bootable": "1",
    "slot_1.status_successful": "1",
    "slot_2.status_active": "1",
    "slot_2.status_bootable": "1",
    "slot_2.status_successful": "1",
    "crash_counter": "0",
    "wipe_counter": "0",
    "bootrom_change_num": "0",
    "lk_log_num": "0",
}
EXPECTED_SD_PARTITIONS = {
    "mmcblk1p1": "N3BOOT",
    "mmcblk1p2": "N3ROOT",
    "mmcblk1p3": "N3VIDEO",
    "mmcblk1p4": "N3VENDOR",
}
EXPECTED_BACKUP_UNRD = {
    "boot.mode": "none",
    "boot_partition1.slot": "1",
    "boot_partition2.slot": "2",
    "slot_1.status_active": "0",
    "slot_1.status_bootable": "1",
    "slot_1.status_successful": "1",
    "slot_2.status_active": "1",
    "slot_2.status_bootable": "1",
    "slot_2.status_successful": "1",
    "crash_counter": "0",
    "wipe_counter": "0",
    "bootrom_change_num": "0",
    "lk_log_num": "0",
}

Result = Tuple[str, str, str]  # ("PASS"|"FAIL"|"WARN", gate, detail)


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def parse_hash_manifest(path: Path) -> Tuple[List[Tuple[str, str]], List[str]]:
    entries: List[Tuple[str, str]] = []
    errors: List[str] = []
    if not path.is_file():
        return entries, [f"missing hash manifest {path.name}"]
    for line_no, raw in enumerate(path.read_text(errors="replace").splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        match = re.match(r"^([0-9a-fA-F]{64})\s+\*?(.+)$", line)
        if not match:
            errors.append(f"{path.name}:{line_no}: malformed line")
            continue
        digest, rel = match.group(1).lower(), match.group(2).strip()
        if rel.startswith("/") or ".." in Path(rel).parts:
            errors.append(f"{path.name}:{line_no}: unsafe path {rel!r}")
            continue
        entries.append((digest, rel))
    if not entries and not errors:
        errors.append(f"{path.name}: no hash entries")
    return entries, errors


def verify_hash_manifest(root: Path, manifest_name: str) -> Tuple[int, List[str]]:
    path = root / manifest_name
    entries, errors = parse_hash_manifest(path)
    verified = 0
    for digest, rel in entries:
        target = root / rel
        if not target.is_file():
            errors.append(f"{rel}: missing file")
            continue
        actual = sha256_file(target)
        if actual != digest:
            errors.append(f"{rel}: sha256 {actual} != {digest}")
            continue
        verified += 1
    return verified, errors


def check_payload(payload_dir: Path) -> List[Result]:
    results: List[Result] = []
    payload_dir = Path(payload_dir)
    if not payload_dir.is_dir():
        return [("FAIL", "payload_dir", f"{payload_dir} is not a directory")]

    for manifest_name in ("payload.sha256", "checksums.sha256"):
        manifest = payload_dir / manifest_name
        if not manifest.is_file():
            if manifest_name == "payload.sha256":
                results.append(("FAIL", "payload_hashes", f"missing {manifest_name}"))
            else:
                results.append(("WARN", "payload_hashes",
                                f"{manifest_name} absent, payload.sha256 verified"))
            continue
        verified, errors = verify_hash_manifest(payload_dir, manifest_name)
        if errors:
            results.append(("FAIL", f"payload_hashes:{manifest_name}",
                            "; ".join(errors[:4])))
        else:
            results.append(("PASS", f"payload_hashes:{manifest_name}",
                            f"{verified} files match"))

    image = payload_dir / "Image"
    if not image.is_file():
        results.append(("FAIL", "payload_image", "Image is missing"))
        image_sha = None
    else:
        image_sha = sha256_file(image)
        results.append(("PASS", "payload_image", f"sha256={image_sha}"))

    bootargs_path = payload_dir / "bootargs"
    if bootargs_path.is_file():
        bootargs = bootargs_path.read_text(errors="replace").strip()
        if "androidboot.init_rc=/sdsvc.x" in bootargs:
            results.append(("PASS", "payload_bootargs_initrc",
                            "androidboot.init_rc=/sdsvc.x present"))
        else:
            results.append(("FAIL", "payload_bootargs_initrc",
                            "androidboot.init_rc=/sdsvc.x missing"))
        if "androidboot.selinux=permissive" in bootargs:
            results.append(("WARN", "payload_selinux",
                            "bootargs request permissive; scoped to this SD-OS boot"))
        elif "androidboot.selinux=enforcing" in bootargs:
            results.append(("PASS", "payload_selinux", "bootargs request enforcing"))
        else:
            results.append(("WARN", "payload_selinux",
                            "bootargs set no explicit androidboot.selinux"))
    else:
        results.append(("FAIL", "payload_bootargs", "bootargs is missing"))

    manifest_path = payload_dir / "manifest.json"
    if manifest_path.is_file():
        try:
            manifest = json.loads(manifest_path.read_text())
        except (OSError, json.JSONDecodeError) as exc:
            results.append(("FAIL", "payload_manifest", f"unreadable: {exc}"))
        else:
            build = None
            if isinstance(manifest, dict):
                profile = manifest.get("profile")
                kernel = manifest.get("kernel")
                build = (
                    manifest.get("build_incremental")
                    or manifest.get("build")
                    or (profile.get("build_incremental") if isinstance(profile, dict) else None)
                )
                if build is None and isinstance(kernel, dict):
                    kbuild = kernel.get("build")
                    if isinstance(kbuild, dict):
                        build = kbuild.get("build")
                    if build is None:
                        build = kernel.get("build_incremental")
            if build is not None and str(build) != EXPECTED_BUILD:
                results.append(("FAIL", "payload_manifest",
                                f"build {build!r} != {EXPECTED_BUILD}"))
            elif build is None:
                results.append(("WARN", "payload_manifest",
                                "manifest parsed but build field not found"))
            else:
                results.append(("PASS", "payload_manifest",
                                f"build {build}"))
            if isinstance(manifest, dict):
                kernel = manifest.get("kernel")
                kernel_sha = kernel.get("image_sha256") if isinstance(kernel, dict) else None
                if image_sha is not None and kernel_sha and kernel_sha != image_sha:
                    results.append(("FAIL", "payload_manifest_image",
                                    f"manifest {kernel_sha} != Image {image_sha}"))
                elif image_sha is not None and kernel_sha:
                    results.append(("PASS", "payload_manifest_image",
                                    kernel_sha[:16] + "..."))
    else:
        results.append(("WARN", "payload_manifest", "manifest.json absent"))

    report_path = payload_dir / "payload-report.json"
    if report_path.is_file():
        try:
            report = json.loads(report_path.read_text())
        except (OSError, json.JSONDecodeError) as exc:
            results.append(("FAIL", "payload_report", f"unreadable: {exc}"))
        else:
            patches = report.get("patches") if isinstance(report, dict) else None
            witness = patches.get("emmc_tuning_save_guard") if isinstance(patches, dict) else None
            if isinstance(witness, dict):
                ok = (
                    witness.get("symbol") == "sdhci_dji_ops"
                    and witness.get("field_offset") == "0xc8"
                    and witness.get("before") == "08bc8210c0ffffff"
                    and witness.get("after") == "0000000000000000"
                    and witness.get("target_symbol") == "dji_save_tuning"
                )
                if ok:
                    results.append(("PASS", "payload_tuning_witness",
                                    "sdhci_dji_ops+0xC8 zeroed (stock dji_save_tuning)"))
                else:
                    results.append(("FAIL", "payload_tuning_witness",
                                    f"unexpected witness {witness}"))
            else:
                results.append(("FAIL", "payload_tuning_witness",
                                "payload-report lacks emmc_tuning_save_guard"))
            report_image = report.get("image_sha256") if isinstance(report, dict) else None
            if image_sha is not None and report_image and report_image != image_sha:
                results.append(("FAIL", "payload_report_image",
                                f"report {report_image} != Image {image_sha}"))
            elif image_sha is not None and report_image:
                results.append(("PASS", "payload_report_image", report_image[:16] + "..."))
    else:
        results.append(("WARN", "payload_report", "payload-report.json absent"))

    return results


def check_card_root(card_root: Path) -> List[Result]:
    results: List[Result] = []
    card_root = Path(card_root)
    if not card_root.is_dir():
        return [("FAIL", "card_root", f"{card_root} is not a directory")]
    n3boot = card_root / ".n3-boot"
    if not n3boot.is_dir():
        n3boot = card_root
    if (n3boot / "DISABLED").is_file():
        results.append(("PASS", "card_autoboot_disabled",
                        f"{n3boot / 'DISABLED'} present"))
    else:
        results.append(("FAIL", "card_autoboot_disabled",
                        f"{n3boot / 'DISABLED'} missing"))
    card_manifest = n3boot / "payload.sha256"
    if card_manifest.is_file():
        verified, errors = verify_hash_manifest(n3boot, "payload.sha256")
        if errors:
            results.append(("FAIL", "card_payload_hashes",
                            "; ".join(errors[:4])))
        else:
            results.append(("PASS", "card_payload_hashes",
                            f"{verified} files match on card"))
    else:
        results.append(("FAIL", "card_payload_hashes",
                        "payload.sha256 missing on card"))
    bootargs_path = n3boot / "bootargs"
    if bootargs_path.is_file():
        bootargs = bootargs_path.read_text(errors="replace").strip()
        if "androidboot.init_rc=/sdsvc.x" in bootargs:
            results.append(("PASS", "card_bootargs_initrc",
                            "androidboot.init_rc=/sdsvc.x present"))
        else:
            results.append(("FAIL", "card_bootargs_initrc",
                            "androidboot.init_rc=/sdsvc.x missing"))
    return results


def check_payload_card_match(payload_dir: Path, card_root: Path) -> List[Result]:
    """Compare a staged host payload with the payload currently on the card.

    Catches deployment drift (the 2026-12-22 observation: card held Image
    499e8c61... while the staged local payload was c84c71cb...) before a
    controlled kexec boot. Read-only host gate: compares Image sha256 and the
    payload.sha256 file map without touching either tree.
    """
    results: List[Result] = []
    payload_dir = Path(payload_dir)
    card_root = Path(card_root)
    n3boot = card_root / ".n3-boot"
    if not n3boot.is_dir():
        n3boot = card_root
    local_image = payload_dir / "Image"
    card_image = n3boot / "Image"
    if local_image.is_file() and card_image.is_file():
        local_sha = sha256_file(local_image)
        card_sha = sha256_file(card_image)
        if local_sha != card_sha:
            results.append(("FAIL", "card_payload_match_image",
                            f"card Image {card_sha[:16]}... != staged "
                            f"{local_sha[:16]}..."))
        else:
            results.append(("PASS", "card_payload_match_image",
                            f"Image {local_sha[:16]}... matches"))
    else:
        missing = [str(p) for p in (local_image, card_image) if not p.is_file()]
        results.append(("FAIL", "card_payload_match_image",
                        "missing Image: " + ", ".join(missing)))

    local_manifest = payload_dir / "payload.sha256"
    card_manifest = n3boot / "payload.sha256"
    if local_manifest.is_file() and card_manifest.is_file():
        local_entries, local_errors = parse_hash_manifest(local_manifest)
        card_entries, card_errors = parse_hash_manifest(card_manifest)
        if local_errors or card_errors:
            results.append(("FAIL", "card_payload_match_manifest",
                            "; ".join((local_errors + card_errors)[:4])))
        else:
            local_map = dict(local_entries)
            card_map = dict(card_entries)
            diffs = []
            for name in sorted(set(local_map) | set(card_map)):
                if local_map.get(name) != card_map.get(name):
                    diffs.append(name)
            if diffs:
                results.append(("FAIL", "card_payload_match_manifest",
                                "differing entries: " + ", ".join(diffs[:6])))
            else:
                results.append(("PASS", "card_payload_match_manifest",
                                f"{len(local_map)} entries match"))
    elif local_manifest.is_file() != card_manifest.is_file():
        results.append(("WARN", "card_payload_match_manifest",
                        "payload.sha256 present on only one side"))
    return results


def parse_unrd_keys(text: str) -> Dict[str, str]:
    keys: Dict[str, str] = {}
    for line in text.splitlines():
        line = line.strip()
        if not line or "=" not in line:
            continue
        key, value = line.split("=", 1)
        key = key.strip()
        value = value.strip()
        if value.startswith("(absent)"):
            value = ""
        keys[key] = value
    return keys


def check_backup_metadata(backup_dir: Path) -> List[Result]:
    results: List[Result] = []
    backup_dir = Path(backup_dir)
    restore_md = backup_dir / "RESTORE.md"
    if restore_md.is_file():
        results.append(("PASS", "backup_restore_doc", "RESTORE.md present"))
    else:
        results.append(("FAIL", "backup_restore_doc", "RESTORE.md missing"))
    meta = backup_dir / "metadata" / "unrd_keys.txt"
    if not meta.is_file():
        results.append(("FAIL", "backup_unrd_keys", "metadata/unrd_keys.txt missing"))
        return results
    values = parse_unrd_keys(meta.read_text(errors="replace"))
    failures = []
    for key, expected in EXPECTED_BACKUP_UNRD.items():
        if values.get(key) != expected:
            failures.append(f"{key}={values.get(key)!r} != {expected!r}")
    if failures:
        results.append(("FAIL", "backup_unrd_keys", "; ".join(failures)))
    else:
        results.append(("PASS", "backup_unrd_keys",
                        f"{len(EXPECTED_BACKUP_UNRD)} baseline keys match"))
    return results


def run_backup_verify(backup_dir: Path) -> List[Result]:
    backup_dir = Path(backup_dir)
    if not backup_dir.is_dir():
        return [("FAIL", "backup_dir", f"{backup_dir} is not a directory")]
    results = check_backup_metadata(backup_dir)
    if not SAFE_RESTORE.is_file():
        results.append(("FAIL", "backup_verify", "safe_restore.py missing"))
        return results
    cmd = [sys.executable, str(SAFE_RESTORE), "verify", "--complete", str(backup_dir)]
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
    except (OSError, subprocess.TimeoutExpired) as exc:
        results.append(("FAIL", "backup_verify", f"{type(exc).__name__}: {exc}"))
        return results
    if proc.returncode != 0:
        detail = (proc.stderr or proc.stdout).strip().splitlines()[-1:] or ["failed"]
        results.append(("FAIL", "backup_verify", detail[0]))
    else:
        results.append(("PASS", "backup_verify", "safe_restore verify --complete"))
    return results


def adb_shell(command: str, timeout: int = 20) -> Tuple[int, str]:
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("LD_LIBRARY_PATH", "LD_PRELOAD"))}
    try:
        proc = subprocess.run(
            ["adb", "shell", command],
            capture_output=True,
            timeout=timeout,
            env=env,
        )
    except (OSError, subprocess.TimeoutExpired) as exc:
        return 124, f"__ADB_ERROR__ {type(exc).__name__}: {exc}"
    text = proc.stdout.decode("utf-8", "replace")
    return proc.returncode, text


def check_live() -> List[Result]:
    results: List[Result] = []
    state_cmd = "; ".join([
        'echo "device=$(getprop ro.product.device)"',
        'echo "build=$(getprop ro.build.version.incremental)"',
        'echo "selinux=$(getprop ro.boot.selinux)"',
        'echo "slot=$(getprop ro.boot.slot_suffix)"',
        'echo "init_rc=$(getprop ro.boot.init_rc)"',
        'echo "kexec_loaded=$(cat /sys/kernel/kexec_loaded)"',
        'echo "kexec_crash_loaded=$(cat /sys/kernel/kexec_crash_loaded)"',
        'echo "kexec_load_disabled=$(cat /proc/sys/kernel/kexec_load_disabled)"',
        'echo "boot0_force_ro=$(cat /sys/class/block/mmcblk0boot0/force_ro)"',
        'echo "boot1_force_ro=$(cat /sys/class/block/mmcblk0boot1/force_ro)"',
        'echo "vendor_mount=$(grep -E \'[[:space:]]/vendor[[:space:]]\' /proc/mounts)"',
        'echo "vendor_entries=$(ls -A /vendor | wc -l)"',
    ])
    rc, out = adb_shell(state_cmd)
    if rc != 0 or "__ADB_ERROR__" in out:
        return [("FAIL", "live_adb", out.strip() or f"adb shell rc={rc}")]
    state: Dict[str, str] = {}
    for line in out.splitlines():
        if "=" in line:
            key, value = line.split("=", 1)
            state[key.strip()] = value.strip()

    expected = {
        "device": EXPECTED_DEVICE,
        "build": EXPECTED_BUILD,
        "selinux": "enforcing",
        "slot": EXPECTED_SLOT,
        "init_rc": "",
        "kexec_loaded": "0",
        "kexec_crash_loaded": "1",
        "kexec_load_disabled": "0",
        "boot0_force_ro": "1",
        "boot1_force_ro": "1",
        "vendor_entries": str(EXPECTED_VENDOR_ENTRIES),
    }
    for key, want in expected.items():
        got = state.get(key)
        if got == want:
            results.append(("PASS", f"live_{key}", got if got else "(empty)"))
        else:
            results.append(("FAIL", f"live_{key}", f"{got!r} != {want!r}"))

    mount = state.get("vendor_mount", "")
    fields = mount.split()
    options = fields[3].split(",") if len(fields) >= 4 else []
    if " /vendor " in f" {mount} " and "ro" in options and "rw" not in options:
        results.append(("PASS", "live_vendor_ro", mount))
    else:
        results.append(("FAIL", "live_vendor_ro", mount or "(missing)"))

    for key, expected_value in EXPECTED_UNRD_KEYS.items():
        rc, out = adb_shell(f"unrd -g {key}")
        value = out.strip()
        if "__ADB_ERROR__" in value:
            results.append(("FAIL", f"live_unrd_{key}", value))
        elif rc != 0 or "get_length failed" in value or "not found" in value:
            results.append(("FAIL", f"live_unrd_{key}",
                            f"unreadable: {value or f'rc={rc}'}"))
        elif value != expected_value:
            results.append(("FAIL", f"live_unrd_{key}",
                            f"{value!r} != {expected_value!r}"))
        else:
            results.append(("PASS", f"live_unrd_{key}", value))

    rc, out = adb_shell("unrd -g slot_switched")
    value = out.strip()
    if "__ADB_ERROR__" in value:
        results.append(("FAIL", "live_unrd_slot_switched", value))
    elif not value or "get_length failed" in value or "not found" in value:
        results.append(("PASS", "live_unrd_slot_switched", "(absent)"))
    else:
        results.append(("WARN", "live_unrd_slot_switched", f"present: {value!r}"))

    rc, out = adb_shell(
        "for p in /sys/class/block/mmcblk1p*; do "
        "[ -d \"$p\" ] || continue; "
        "printf '%s PARTNAME=' \"${p##*/}\"; "
        "grep -h '^PARTNAME=' \"$p/uevent\" 2>/dev/null | cut -d= -f2; "
        "done"
    )
    if "__ADB_ERROR__" in out:
        results.append(("FAIL", "live_sd_partitions", out.strip()))
    else:
        found: Dict[str, str] = {}
        for line in out.splitlines():
            match = re.match(r"^(mmcblk1p\d+)\s+PARTNAME=(.+)$", line.strip())
            if match:
                found[match.group(1)] = match.group(2)
        mismatches = []
        for part, label in EXPECTED_SD_PARTITIONS.items():
            if found.get(part) != label:
                mismatches.append(f"{part}={found.get(part)!r} != {label!r}")
        if mismatches:
            results.append(("FAIL", "live_sd_partitions", "; ".join(mismatches)))
        else:
            results.append(("PASS", "live_sd_partitions",
                            "N3BOOT/N3ROOT/N3VIDEO/N3VENDOR present"))

    rc, out = adb_shell("grep -E 'mmcblk1' /proc/mounts")
    if "__ADB_ERROR__" in out:
        results.append(("FAIL", "live_sd_mounts", out.strip()))
    elif out.strip():
        results.append(("FAIL", "live_sd_mounts", out.strip().splitlines()[0]))
    else:
        results.append(("PASS", "live_sd_mounts", "no mmcblk1 mounts"))

    results.append(("WARN", "live_iomem_pstore",
                    "su Enforcing cannot read /proc/iomem or /sys/fs/pstore; "
                    "re-check as dji_services or in SD OS"))
    return results


def format_results(results: Iterable[Result]) -> str:
    lines = []
    for status, gate, detail in results:
        lines.append(f"{status:4s} {gate}: {detail}")
    counts = {"PASS": 0, "FAIL": 0, "WARN": 0}
    for status, _gate, _detail in results:
        counts[status] = counts.get(status, 0) + 1
    lines.append(
        f"SUMMARY: {counts['PASS']} passed, {counts['FAIL']} failed, "
        f"{counts['WARN']} warnings"
    )
    return "\n".join(lines)


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Read-only N3 SD-OS kexec preflight gates (no device writes)."
    )
    parser.add_argument("--backup", metavar="DIR",
                        help="safe_restore kit directory (verify --complete + metadata)")
    parser.add_argument("--payload", metavar="DIR",
                        help="staged SD-OS payload directory to hash-check")
    parser.add_argument("--card-root", metavar="DIR",
                        help="mounted N3ROOT (or .n3-boot) with DISABLED marker and hashes")
    parser.add_argument("--live", action="store_true",
                        help="read-only ADB state checks on stock N3")
    parser.add_argument("--json-out", metavar="PATH", help="optional JSON result file")
    return parser


def main(argv: Optional[List[str]] = None) -> int:
    args = build_parser().parse_args(argv)
    if not any((args.backup, args.payload, args.card_root, args.live)):
        build_parser().error("select at least one of --backup/--payload/--card-root/--live")
    results: List[Result] = []
    if args.backup:
        results.extend(run_backup_verify(Path(args.backup)))
    if args.payload:
        results.extend(check_payload(Path(args.payload)))
    if args.card_root:
        results.extend(check_card_root(Path(args.card_root)))
    if args.payload and args.card_root:
        results.extend(check_payload_card_match(Path(args.payload),
                                                 Path(args.card_root)))
    if args.live:
        results.extend(check_live())
    print(format_results(results))
    if args.json_out:
        payload = [{"status": s, "gate": g, "detail": d} for s, g, d in results]
        Path(args.json_out).write_text(json.dumps(payload, indent=2) + "\n")
    return 0 if all(status != "FAIL" for status, _g, _d in results) else 1


if __name__ == "__main__":
    sys.exit(main())
