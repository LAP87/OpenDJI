#!/usr/bin/env python3
"""Host-only POC 2.1 TX offline gate (no device access).

Reads the repository's write-guard source and an operator attestation JSON, and
checks a safe_restore backup manifest.  It never opens a device and never emits
a TX write/command: a pass only means the offline safety preconditions and the
shared TXDFE/CP-TX-release guard checks are satisfied for a future live run.

Exit codes: 0 ready, 1 blocked, 2 usage/template.
"""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import datetime
import hashlib
import json
from pathlib import Path
import sys

REPO = Path(__file__).resolve().parents[2]

TARGETS = {
    "n3-0900": ("e3t_zv300", "s2_ap_hook.bin", ""),
    "n3-1000": ("e3t_zv300", "s2_ap_hook_n3_1000.bin", "-DTARGET_N3_1000"),
    "n3-1300": ("e3t_zv300", "s2_ap_hook_n3_1000.bin", "-DTARGET_N3_1000"),
    "g3-1400": ("e3t_zv902", "s2_ap_hook_g3.bin", "-DTARGET_G3_1400"),
    "g3-1600": ("e3t_zv902", "s2_ap_hook_g3_wm1695.bin", "-DTARGET_G3_WM1695"),
}

REQUIRED_KEYS = {
    "tx_poc", "dry_run", "hardware_access", "radiation", "execute",
    "target", "operator_owns_hardware", "user_approved", "dummy_load",
    "attenuator_db", "reference_receiver", "start_at_lowest_power",
    "cp_tx_release_untouched", "descriptor_dma_validated", "restore_plan",
}
ALLOWED_KEYS = REQUIRED_KEYS | {"notes"}
REQUIRED_TRUE = (
    "operator_owns_hardware", "user_approved", "dummy_load",
    "start_at_lowest_power", "cp_tx_release_untouched",
    "descriptor_dma_validated",
)
REQUIRED_FALSE = ("hardware_access", "radiation", "execute")
BACKUP_PARTS = ("gpt", "boot0", "boot1", "env")
TARGET_BUILDS = {
    "n3-0900": "29024",
    "n3-1000": "32056",
    "n3-1300": "38448",
    "g3-1400": "32055",
    "g3-1600": "38460",
}
MAX_BACKUP_AGE_DAYS = 14
MAX_CLOCK_SKEW_MINUTES = 5

TEMPLATE = {
    "tx_poc": "2.1",
    "dry_run": True,
    "hardware_access": False,
    "radiation": False,
    "execute": False,
    "target": "n3-0900",
    "operator_owns_hardware": False,
    "user_approved": False,
    "dummy_load": False,
    "attenuator_db": 0,
    "reference_receiver": "",
    "start_at_lowest_power": False,
    "cp_tx_release_untouched": False,
    "descriptor_dma_validated": False,
    "restore_plan": "",
    "notes": "",
}


@dataclass(frozen=True)
class GateResult:
    name: str
    ok: bool
    detail: str


def _nonempty_str(value) -> bool:
    return isinstance(value, str) and bool(value.strip())


def _is_plain_int(value) -> bool:
    return isinstance(value, int) and not isinstance(value, bool)


def _is_hex_digest(value, length: int) -> bool:
    return (isinstance(value, str) and len(value) == length
            and all(ch in "0123456789abcdef" for ch in value))


def validate_plan_schema(plan) -> list[str]:
    """Return schema/attestation problems; an empty list means schema OK."""
    issues: list[str] = []
    if not isinstance(plan, dict):
        return ["plan must be a JSON object"]

    unknown = sorted(set(plan) - ALLOWED_KEYS)
    if unknown:
        issues.append(f"unknown plan keys: {', '.join(unknown)}")
    missing = sorted(REQUIRED_KEYS - set(plan))
    if missing:
        issues.append(f"missing plan keys: {', '.join(missing)}")

    if "tx_poc" in plan and plan["tx_poc"] != "2.1":
        issues.append("tx_poc must be '2.1'")
    if "dry_run" in plan and plan["dry_run"] is not True:
        issues.append("dry_run must be true (this gate never authorizes execution)")
    for key in REQUIRED_FALSE:
        if key in plan and plan[key] is not False:
            issues.append(f"{key} must be false")
    for key in REQUIRED_TRUE:
        if key in plan and plan[key] is not True:
            issues.append(f"{key} must be true")
    if "target" in plan and plan["target"] not in TARGETS:
        issues.append(f"target must be one of {', '.join(TARGETS)}")
    if "attenuator_db" in plan:
        value = plan["attenuator_db"]
        if isinstance(value, bool) or not isinstance(value, (int, float)) or value <= 0:
            issues.append("attenuator_db must be a positive number")
    for key in ("reference_receiver", "restore_plan"):
        if key in plan and not _nonempty_str(plan[key]):
            issues.append(f"{key} must be a non-empty string")
    if "notes" in plan and not isinstance(plan["notes"], str):
        issues.append("notes must be a string")
    return issues


def check_hook_sources(target: str, root: Path = REPO) -> list[str]:
    """Verify the shared guard and all default hook builds in the repo text."""
    issues: list[str] = []
    if target not in TARGETS:
        return [f"unknown target {target!r}"]
    try:
        guard = (root / "sdr/s2_write_guard.h").read_text(encoding="utf-8")
        hook = (root / "sdr/s2_ap_hook.c").read_text(encoding="utf-8")
        build = (root / "sdr/build.sh").read_text(encoding="utf-8")
    except OSError as exc:
        return [f"cannot read hook sources: {exc}"]

    guard_norm = " ".join(guard.split())
    for token in (
        "#define ODJI_CP_TX_RELEASE_FIRST 0x50013150u",
        "#define ODJI_CP_TX_RELEASE_END 0x50013160u",
        "static inline int odji_is_write_forbidden(uint32_t addr)",
    ):
        if token not in guard_norm:
            issues.append(f"s2_write_guard.h missing {token!r}")
    for forbidden in ("#if defined", "TARGET_G3", "REG32"):
        if forbidden in guard:
            issues.append(f"s2_write_guard.h contains target/MMIO token {forbidden!r}")
    if "odji_is_write_forbidden(uint32_t addr)" in guard:
        body = guard.split("odji_is_write_forbidden(uint32_t addr)", 1)[1].split("\n}", 1)[0]
        if "0x5208" in body or "0x5209" in body or "ODJI_TXDFE" in body:
            issues.append("s2_write_guard.h blocks TXDFE inside the write guard")
    if '"s2_write_guard.h"' not in hook:
        issues.append("s2_ap_hook.c does not include s2_write_guard.h")
    if hook.count("odji_is_write_forbidden(") != 2:
        issues.append("s2_ap_hook.c must call the guard in CMD_W32 and CMD_W32_BATCH")
    if "static int is_write_forbidden" in hook:
        issues.append("s2_ap_hook.c still has a private copy of the write guard")
    if "CMD_TX" in hook or "0x52081000u" in hook:
        issues.append("s2_ap_hook.c contains an unexpected TX command/DMA trigger")

    for _name, (_device, bin_name, macro) in TARGETS.items():
        if bin_name not in build or "s2_ap_hook.c" not in build:
            issues.append(f"build.sh does not build {bin_name} from s2_ap_hook.c")
        if macro and macro not in build:
            issues.append(f"build.sh does not pass {macro}")
    for text, label in ((hook, "s2_ap_hook.c"), (guard, "s2_write_guard.h"),
                        (build, "build.sh")):
        for token in ("ODJI_TX_ENABLE", "s2_ap_hook_tx", "_tx.bin"):
            if token in text:
                issues.append(f"{label} reintroduced a separate TX-only hook variant {token!r}")
    sdr_dir = root / "sdr"
    if sdr_dir.is_dir():
        for extra in sorted(sdr_dir.glob("*_tx*.bin")):
            issues.append(f"sdr directory contains TX-only hook artifact {extra.name!r}")
    if "test_tx_guard.c" not in build:
        issues.append("build.sh does not run test_tx_guard.c")
    return issues


def _parse_created(value, now, max_age_days: int = MAX_BACKUP_AGE_DAYS) -> list[str]:
    issues: list[str] = []
    if not _nonempty_str(value):
        return ["backup manifest has no created timestamp"]
    text = value.strip()
    if text.endswith(("Z", "z")):
        text = text[:-1] + "+00:00"
    try:
        created = datetime.datetime.fromisoformat(text)
    except ValueError:
        return [f"backup manifest created timestamp is not ISO-8601: {value!r}"]
    if created.tzinfo is None:
        issues.append("backup manifest created timestamp has no timezone offset")
        created = created.replace(tzinfo=datetime.timezone.utc)
    current = now
    if current is None:
        current = datetime.datetime.now(datetime.timezone.utc)
    elif current.tzinfo is None:
        current = current.replace(tzinfo=datetime.timezone.utc)
    age = current - created
    if age < -datetime.timedelta(minutes=MAX_CLOCK_SKEW_MINUTES):
        issues.append("backup manifest created timestamp is in the future")
    elif age > datetime.timedelta(days=max_age_days):
        issues.append(
            f"backup manifest is stale ({age.days} days old; "
            f"limit {max_age_days} days)"
        )
    return issues


def _validate_backup_images(data, backup_dir) -> list[str]:
    issues: list[str] = []
    if backup_dir is None or not isinstance(data, dict):
        return issues
    parts = data.get("partitions")
    if not isinstance(parts, dict):
        return issues
    bdir = Path(backup_dir)
    for name in BACKUP_PARTS:
        entry = parts.get(name)
        if not isinstance(entry, dict):
            continue
        img = bdir / f"{name}.img"
        sha = entry.get("sha256")
        if img.is_file():
            digest = hashlib.sha256(img.read_bytes()).hexdigest()
            if isinstance(sha, str) and digest != sha:
                issues.append(
                    f"backup image {name}.img sha256 {digest} != manifest {sha}"
                )
            if "size" in entry and _is_plain_int(entry["size"]):
                if img.stat().st_size != entry["size"]:
                    issues.append(
                        f"backup image {name}.img size {img.stat().st_size} != "
                        f"manifest {entry['size']}"
                    )
        elif "size" in entry:
            issues.append(
                f"backup image {name}.img missing for manifest size entry"
            )
    return issues


def validate_backup_manifest_data(data, target: str, now=None,
                                  backup_dir=None) -> list[str]:
    """Check manifest shape, SHA-256 syntax, freshness, target and image files."""
    issues: list[str] = []
    if target not in TARGETS:
        return [f"unknown target {target!r}"]
    if not isinstance(data, dict):
        return ["backup manifest must be a JSON object"]
    if data.get("created_by") != "safe_restore.py":
        issues.append("backup manifest created_by is not safe_restore.py")
    if data.get("device_class") != "e3t":
        issues.append("backup manifest device_class is not e3t")
    dev = data.get("device")
    if not isinstance(dev, dict):
        issues.append("backup manifest has no device object")
    else:
        want_dev = TARGETS[target][0]
        if dev.get("device") != want_dev:
            issues.append(
                f"backup device {dev.get('device')!r} does not match target {want_dev!r}"
            )
        incremental = dev.get("incremental")
        if incremental not in (None, "") and incremental != TARGET_BUILDS.get(target):
            issues.append(
                f"backup device incremental {incremental!r} does not match target "
                f"build {TARGET_BUILDS.get(target)!r}"
            )
    issues.extend(_parse_created(data.get("created"), now))
    parts = data.get("partitions")
    if not isinstance(parts, dict):
        issues.append("backup manifest has no partitions object")
    else:
        for name in BACKUP_PARTS:
            entry = parts.get(name)
            if not isinstance(entry, dict):
                issues.append(f"backup manifest missing partition {name}")
                continue
            if not _is_hex_digest(entry.get("sha256"), 64):
                issues.append(
                    f"backup partition {name} sha256 must be 64 lowercase hex chars"
                )
            if "size" in entry:
                size = entry["size"]
                if not _is_plain_int(size) or size <= 0:
                    issues.append(f"backup partition {name} size must be a positive integer")
    issues.extend(_validate_backup_images(data, backup_dir))
    return issues


def evaluate(plan, backup_data=None, root: Path = REPO, now=None,
             backup_dir=None) -> list[GateResult]:
    """Run all offline gate groups and return named results."""
    schema_issues = validate_plan_schema(plan)
    target = plan.get("target") if isinstance(plan, dict) else None
    if isinstance(target, str) and target in TARGETS:
        hook_issues = check_hook_sources(target, root=root)
    else:
        hook_issues = ["target is invalid or missing; hook sources not checked"]
    if backup_data is None:
        backup_issues = ["backup manifest not provided (use --backup)"]
    elif isinstance(target, str) and target in TARGETS:
        backup_issues = validate_backup_manifest_data(
            backup_data, target, now=now, backup_dir=backup_dir)
    else:
        backup_issues = ["target is invalid or missing; backup not checked"]

    def detail(issues: list[str]) -> str:
        return "ok" if not issues else "; ".join(issues)

    return [
        GateResult("plan schema/attestations", not schema_issues, detail(schema_issues)),
        GateResult("hook write guard", not hook_issues, detail(hook_issues)),
        GateResult("backup manifest", not backup_issues, detail(backup_issues)),
    ]


def _valid_plan() -> dict:
    plan = dict(TEMPLATE)
    plan.update({
        "operator_owns_hardware": True,
        "user_approved": True,
        "dummy_load": True,
        "attenuator_db": 30,
        "reference_receiver": "bench receiver on dummy load",
        "start_at_lowest_power": True,
        "cp_tx_release_untouched": True,
        "descriptor_dma_validated": True,
        "restore_plan": "stop hook and power-cycle; restore digital",
    })
    return plan


def _valid_backup(target: str = "n3-0900") -> dict:
    dev = TARGETS[target][0]
    parts = {name: {"sha256": "0" * 64} for name in BACKUP_PARTS}
    now = datetime.datetime.now(datetime.timezone.utc)
    return {
        "created_by": "safe_restore.py",
        "device_class": "e3t",
        "created": now.strftime("%Y-%m-%dT%H:%M:%S%z"),
        "device": {"device": dev},
        "partitions": parts,
    }


def selftest(root: Path = REPO) -> int:
    failures: list[str] = []
    results = evaluate(_valid_plan(), _valid_backup(), root=root)
    if not all(r.ok for r in results):
        failures.append("valid synthetic plan did not pass: " +
                        "; ".join(f"{r.name}={r.detail}" for r in results if not r.ok))
    bad_plan = _valid_plan()
    bad_plan["radiation"] = True
    if all(r.ok for r in evaluate(bad_plan, _valid_backup(), root=root)):
        failures.append("radiation=true was not rejected")
    bad_plan = _valid_plan()
    bad_plan["execute"] = True
    if all(r.ok for r in evaluate(bad_plan, _valid_backup(), root=root)):
        failures.append("execute=true was not rejected")
    bad_plan = _valid_plan()
    bad_plan["descriptor_dma_validated"] = False
    if all(r.ok for r in evaluate(bad_plan, _valid_backup(), root=root)):
        failures.append("descriptor_dma_validated=false was not rejected")
    bad_backup = _valid_backup()
    del bad_backup["partitions"]["boot0"]
    if all(r.ok for r in evaluate(_valid_plan(), bad_backup, root=root)):
        failures.append("missing boot0 backup partition was not rejected")
    stale = _valid_backup()
    stale["created"] = "2020-01-01T00:00:00+0000"
    if all(r.ok for r in evaluate(_valid_plan(), stale, root=root)):
        failures.append("stale backup manifest was not rejected")
    bad_sha = _valid_backup()
    bad_sha["partitions"]["env"]["sha256"] = "not-a-sha256"
    if all(r.ok for r in evaluate(_valid_plan(), bad_sha, root=root)):
        failures.append("malformed backup sha256 was not rejected")
    if failures:
        for item in failures:
            print(f"SELFTEST FAIL: {item}")
        return 1
    print("n3_tx_poc21_gate selftest: OK")
    return 0


def _load_json(path: str):
    try:
        with open(path, "r", encoding="utf-8") as fh:
            return json.load(fh), None
    except (OSError, json.JSONDecodeError) as exc:
        return None, f"{path}: {exc}"


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--plan", help="operator attestation JSON")
    parser.add_argument("--backup", help="safe_restore backup directory or manifest.json")
    parser.add_argument("--template", action="store_true", help="print plan template")
    parser.add_argument("--selftest", action="store_true", help="run offline self-test")
    args = parser.parse_args(argv)

    if args.selftest:
        return selftest()
    if args.template or not args.plan:
        print(json.dumps(TEMPLATE, indent=2))
        if args.template:
            return 0
        print("OFFLINE GATE BLOCKED: pass --plan and --backup", file=sys.stderr)
        return 2

    plan, plan_err = _load_json(args.plan)
    if plan_err:
        print(f"OFFLINE GATE BLOCKED: invalid plan: {plan_err}")
        return 1
    backup_data = None
    backup_err = None
    backup_dir = None
    if args.backup:
        manifest = Path(args.backup)
        if manifest.is_dir():
            backup_dir = manifest
            manifest = manifest / "manifest.json"
        else:
            backup_dir = manifest.parent
        backup_data, backup_err = _load_json(str(manifest))
    results = evaluate(plan, backup_data, backup_dir=backup_dir)
    ready = True
    for result in results:
        print(f"{'PASS' if result.ok else 'FAIL'} {result.name}: {result.detail}")
        ready = ready and result.ok
    if backup_err:
        print(f"FAIL backup manifest load: {backup_err}")
        ready = False
    if ready:
        print("OFFLINE GATE PASS — no hardware access; no TX trigger exists in this tool")
        return 0
    print("OFFLINE GATE BLOCKED — do not radiate")
    return 1


if __name__ == "__main__":
    sys.exit(main())
