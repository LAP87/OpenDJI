#!/usr/bin/env python3
"""Host-only POC 2.3 pwr.bin table-0 offline gate (no device access).

Validates an operator attestation JSON for a future POC 2.3 volatile-RAM re-point
of only the active pwr.bin block 0 at 0x73000000..0x73001fff, a safe_restore
backup manifest, the shared write-guard/build sources, and the exact 32-request
CMD_W32_BATCH plan/order.  It never opens a device, never writes memory, and never
emits a TX/trigger command: a pass only means the offline safety preconditions
are satisfied.  It does not authorize radiation or execution.

Exit codes: 0 ready, 1 blocked, 2 usage/template.
"""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import datetime
import hashlib
import json
from pathlib import Path
import struct
import sys

REPO = Path(__file__).resolve().parents[2]

TABLE_INDEX = 0
TABLE_BASE = 0x73000000
TABLE_LENGTH = 8192
TABLE_LIMIT = TABLE_BASE + TABLE_LENGTH          # 0x73002000, block 1 start
TABLE_LAST = TABLE_LIMIT - 1                     # 0x73001fff
SHARERAM_FIRST = 0x73000000
SHARERAM_LIMIT = 0x73400000                      # hook MPU R12 4 MiB window
BLOCK_STRIDE = 0x2000
BLOCK_COUNT = 15
BLOCKS_1_14_LIMIT = TABLE_BASE + BLOCK_COUNT * BLOCK_STRIDE  # 0x7301e000
HOOK_BATCH_PAIRS = 64
WORDS_PER_TABLE = TABLE_LENGTH // 4              # 2048
REQUESTS_PER_TABLE = WORDS_PER_TABLE // HOOK_BATCH_PAIRS  # 32
TXDFE_FIRST = 0x52080000
TXDFE_LIMIT = 0x520A0000
CP_TX_RELEASE_FIRST = 0x50013150
CP_TX_RELEASE_LIMIT = 0x50013160
MAX_BACKUP_AGE_DAYS = 14
MAX_CLOCK_SKEW_MINUTES = 5

# POC 2.3 is restricted to the live-validated N3 1300 profile.  N3 1000/1300
# share the same static plaintext layout, but only N3 1300 has live active
# block-0 write/restore evidence; fail closed for every other target.
TARGETS = {
    "n3-1300": {
        "device": "e3t_zv300",
        "profile": "e3t_zv300_1300",
        "incremental": "38448",
        "hook_bin": "s2_ap_hook_n3_1000.bin",
        "macro": "-DTARGET_N3_1000",
    },
}

REQUIRED_KEYS = {
    "tx_poc", "dry_run", "hardware_access", "radiation", "execute",
    "target", "device", "profile",
    "operator_owns_hardware", "user_approved", "dummy_load",
    "attenuator_db", "reference_receiver", "start_at_lowest_power",
    "cp_tx_release_untouched", "no_flash_writes", "restore_plan",
    "table_index", "table_base", "table_length",
    "baseline_table_md5", "baseline_file_md5", "target_table_md5",
    "readback_address", "readback_length",
    "readback_before_md5", "readback_after_md5",
    "restore_status", "restore_verified",
    "restore_table_md5", "restore_file_md5",
    "requests",
}
ALLOWED_KEYS = REQUIRED_KEYS | {"notes"}
REQUIRED_TRUE = (
    "operator_owns_hardware", "user_approved", "dummy_load",
    "start_at_lowest_power", "cp_tx_release_untouched", "no_flash_writes",
    "restore_verified",
)
REQUIRED_FALSE = ("hardware_access", "radiation", "execute")
BACKUP_PARTS = ("gpt", "boot0", "boot1", "env")
FORBIDDEN_TOKENS = (
    "_tx.bin", "s2_ap_hook_tx", "odji_tx_enable", "tx_enable",
    "cmd_tx", "cmd_bench_tx", "tx_trigger", "trigger_tx",
    "0x52081000", "0x50013000",
)

TEMPLATE = {
    "tx_poc": "2.3",
    "dry_run": True,
    "hardware_access": False,
    "radiation": False,
    "execute": False,
    "target": "n3-1300",
    "device": "e3t_zv300",
    "profile": "e3t_zv300_1300",
    "operator_owns_hardware": False,
    "user_approved": False,
    "dummy_load": False,
    "attenuator_db": 0,
    "reference_receiver": "",
    "start_at_lowest_power": False,
    "cp_tx_release_untouched": False,
    "no_flash_writes": False,
    "restore_plan": "",
    "table_index": TABLE_INDEX,
    "table_base": TABLE_BASE,
    "table_length": TABLE_LENGTH,
    "baseline_table_md5": "",
    "baseline_file_md5": "",
    "target_table_md5": "",
    "readback_address": TABLE_BASE,
    "readback_length": TABLE_LENGTH,
    "readback_before_md5": "",
    "readback_after_md5": "",
    "restore_status": -1,
    "restore_verified": False,
    "restore_table_md5": "",
    "restore_file_md5": "",
    "requests": [],
    "notes": "",
}


@dataclass(frozen=True)
class GateResult:
    name: str
    ok: bool
    detail: str


def _nonempty_str(value) -> bool:
    return isinstance(value, str) and bool(value.strip())


def _is_hex_digest(value, length: int) -> bool:
    return (isinstance(value, str) and len(value) == length
            and all(ch in "0123456789abcdef" for ch in value))


def _is_plain_int(value) -> bool:
    return isinstance(value, int) and not isinstance(value, bool)


def _scan_forbidden(value, path: str = "plan") -> list[str]:
    issues: list[str] = []
    if isinstance(value, dict):
        for key, item in value.items():
            if isinstance(key, str):
                low = key.lower()
                for token in FORBIDDEN_TOKENS:
                    if token in low:
                        issues.append(
                            f"{path} key {key!r} contains forbidden token {token!r}"
                        )
            issues.extend(_scan_forbidden(item, f"{path}.{key}"))
    elif isinstance(value, (list, tuple)):
        for idx, item in enumerate(value):
            issues.extend(_scan_forbidden(item, f"{path}[{idx}]"))
    elif isinstance(value, str):
        low = value.lower()
        for token in FORBIDDEN_TOKENS:
            if token in low:
                issues.append(f"{path} contains forbidden token {token!r}")
    return issues


def requests_from_payload(payload: bytes) -> list[dict]:
    """Build the canonical exact 32-request CMD_W32_BATCH plan for block 0."""
    if not isinstance(payload, (bytes, bytearray)) or len(payload) != TABLE_LENGTH:
        raise ValueError(f"payload must be exactly {TABLE_LENGTH} bytes")
    requests: list[dict] = []
    for req_idx in range(REQUESTS_PER_TABLE):
        pairs: list[list[int]] = []
        start = req_idx * HOOK_BATCH_PAIRS * 4
        for word_idx in range(HOOK_BATCH_PAIRS):
            off = start + word_idx * 4
            value = struct.unpack_from("<I", payload, off)[0]
            pairs.append([TABLE_BASE + off, value])
        requests.append({"cmd": "w32batch", "pairs": pairs})
    return requests


def _parse_hex_word(text: str):
    if not isinstance(text, str):
        return None
    token = text.strip()
    if token.startswith(("0x", "0X")):
        token = token[2:]
    if not token or any(ch not in "0123456789abcdefABCDEF" for ch in token):
        return None
    value = int(token, 16)
    if value > 0xFFFFFFFF:
        return None
    return value


def _parse_request(req):
    """Return (pairs, error) for one request object or w32batch line."""
    if isinstance(req, str):
        if not req or "\n" in req or "\r" in req:
            return None, "request string must be a single non-empty line"
        text = req.strip()
        if not text:
            return None, "request string must be a single non-empty line"
        parts = text.split()
        if len(parts) < 2:
            return None, "request string must be 'w32batch 64 <addr>=<value> ...'"
        if parts[0] not in ("w32batch", "CMD_W32_BATCH"):
            return None, f"request command {parts[0]!r} is not w32batch/CMD_W32_BATCH"
        if parts[1] != str(HOOK_BATCH_PAIRS):
            return None, f"request pair count token {parts[1]!r} must be {HOOK_BATCH_PAIRS}"
        tokens = parts[2:]
        if len(tokens) != HOOK_BATCH_PAIRS:
            return None, (
                f"request must contain exactly {HOOK_BATCH_PAIRS} address=value pairs, "
                f"got {len(tokens)}"
            )
        pairs = []
        for tok in tokens:
            if tok.count("=") != 1:
                return None, f"malformed pair {tok!r}"
            a_text, v_text = tok.split("=", 1)
            addr = _parse_hex_word(a_text)
            value = _parse_hex_word(v_text)
            if addr is None or value is None:
                return None, f"malformed pair {tok!r}"
            pairs.append((addr, value))
        return pairs, None

    if not isinstance(req, dict):
        return None, "request must be an object or a w32batch line string"
    unknown = sorted(set(req) - {"cmd", "pairs"})
    if unknown:
        return None, f"unknown request keys: {', '.join(unknown)}"
    if "cmd" not in req or "pairs" not in req:
        return None, "request must contain cmd and pairs"
    cmd = req.get("cmd")
    if cmd not in ("w32batch", "CMD_W32_BATCH"):
        return None, f"request command {cmd!r} is not w32batch/CMD_W32_BATCH"
    raw_pairs = req.get("pairs")
    if not isinstance(raw_pairs, (list, tuple)):
        return None, "request pairs must be a list"
    if len(raw_pairs) != HOOK_BATCH_PAIRS:
        return None, (
            f"request must contain exactly {HOOK_BATCH_PAIRS} address=value pairs, "
            f"got {len(raw_pairs)}"
        )
    pairs = []
    for idx, pair in enumerate(raw_pairs):
        if not isinstance(pair, (list, tuple)) or len(pair) != 2:
            return None, f"pair {idx} must be a 2-item [address, value] list"
        addr, value = pair
        if not _is_plain_int(addr) or not _is_plain_int(value):
            return None, f"pair {idx} address/value must be integers"
        if not (0 <= addr <= 0xFFFFFFFF) or not (0 <= value <= 0xFFFFFFFF):
            return None, f"pair {idx} address/value outside uint32 range"
        pairs.append((addr, value))
    return pairs, None


def validate_write_address(addr) -> str | None:
    """Classify one POC 2.3 write address; None only inside block 0."""
    if not _is_plain_int(addr):
        return "address must be an integer"
    if not (0 <= addr <= 0xFFFFFFFF):
        return f"address {addr} is outside uint32 range"
    if addr & 3:
        return f"address 0x{addr:08x} is not 4-byte word aligned"
    if TABLE_BASE <= addr < TABLE_LIMIT:
        return None
    if TABLE_LIMIT <= addr < BLOCKS_1_14_LIMIT:
        block = (addr - TABLE_BASE) // BLOCK_STRIDE
        return (
            f"address 0x{addr:08x} targets pwr.bin block {block}; blocks 1-14 "
            "are runtime data/L1C2 and only active block 0 is allowed"
        )
    if SHARERAM_FIRST <= addr < SHARERAM_LIMIT:
        return (
            f"address 0x{addr:08x} is mapped SHARERAM but outside active pwr "
            "block 0 (0x73000000..0x73001fff)"
        )
    if TXDFE_FIRST <= addr < TXDFE_LIMIT:
        return (
            f"address 0x{addr:08x} targets TXDFE (TX trigger/write is rejected)"
        )
    if CP_TX_RELEASE_FIRST <= addr < CP_TX_RELEASE_LIMIT:
        return f"address 0x{addr:08x} targets the CP/TX core release window"
    return (
        f"address 0x{addr:08x} is outside mapped SHARERAM/normal RAM for POC 2.3"
    )


def _validate_request_plan(plan):
    """Return (payload_bytes_or_None, issue_list)."""
    if not isinstance(plan, dict):
        return None, ["plan must be a JSON object"]
    request_list = plan.get("requests")
    if not isinstance(request_list, list):
        return None, ["requests must be a list of 32 CMD_W32_BATCH requests"]
    issues: list[str] = []
    if len(request_list) != REQUESTS_PER_TABLE:
        issues.append(
            f"requests must contain exactly {REQUESTS_PER_TABLE} requests, "
            f"got {len(request_list)}"
        )

    values: list[int] = []
    order_ok = True
    parse_ok = True
    flat_index = 0
    for req_idx, req in enumerate(request_list):
        pairs, err = _parse_request(req)
        if err is not None:
            issues.append(f"request {req_idx}: {err}")
            parse_ok = False
            continue
        for pair_idx, (addr, value) in enumerate(pairs):
            issue = validate_write_address(addr)
            if issue is not None:
                issues.append(f"request {req_idx} pair {pair_idx}: {issue}")
                order_ok = False
            if flat_index < WORDS_PER_TABLE:
                expected = TABLE_BASE + flat_index * 4
                if addr != expected:
                    order_ok = False
                    if issue is None:
                        issues.append(
                            f"request {req_idx} pair {pair_idx}: address "
                            f"0x{addr:08x} != expected 0x{expected:08x} "
                            "(exact 32-request order required)"
                        )
            else:
                order_ok = False
                if issue is None:
                    issues.append(
                        f"request {req_idx} pair {pair_idx}: extra address "
                        f"0x{addr:08x} beyond the 2048-word table 0 plan"
                    )
            values.append(value)
            flat_index += 1

    if len(request_list) != REQUESTS_PER_TABLE or not parse_ok or not order_ok:
        return None, issues
    if len(values) != WORDS_PER_TABLE:
        issues.append(
            f"request plan has {len(values)} words, expected {WORDS_PER_TABLE}"
        )
        return None, issues
    payload = struct.pack("<2048I", *values)
    md5 = hashlib.md5(payload).hexdigest()
    if isinstance(plan.get("target_table_md5"), str) and plan["target_table_md5"] != md5:
        issues.append(
            f"request payload md5 {md5} != target_table_md5 "
            f"{plan['target_table_md5']!r}"
        )
    return payload, issues


def validate_request_plan(plan) -> list[str]:
    """Return request-plan/address/order/md5 problems; empty means valid."""
    return _validate_request_plan(plan)[1]


def _schema_issues(plan) -> list[str]:
    issues: list[str] = []
    if not isinstance(plan, dict):
        return ["plan must be a JSON object"]

    unknown = sorted(set(plan) - ALLOWED_KEYS)
    if unknown:
        issues.append(f"unknown plan keys: {', '.join(unknown)}")
    missing = sorted(REQUIRED_KEYS - set(plan))
    if missing:
        issues.append(f"missing plan keys: {', '.join(missing)}")

    if "tx_poc" in plan and plan["tx_poc"] != "2.3":
        issues.append("tx_poc must be '2.3'")
    if "dry_run" in plan and plan["dry_run"] is not True:
        issues.append("dry_run must be true (this gate never authorizes execution)")
    for key in REQUIRED_FALSE:
        if key in plan and plan[key] is not False:
            issues.append(f"{key} must be false")
    for key in REQUIRED_TRUE:
        if key in plan and plan[key] is not True:
            issues.append(f"{key} must be true")

    if "target" in plan:
        target = plan["target"]
        if target not in TARGETS:
            issues.append(f"target must be one of {', '.join(TARGETS)}")
        else:
            meta = TARGETS[target]
            if plan.get("device") != meta["device"]:
                issues.append(
                    f"device {plan.get('device')!r} does not match target {target} "
                    f"(expected {meta['device']!r})"
                )
            if plan.get("profile") != meta["profile"]:
                issues.append(
                    f"profile {plan.get('profile')!r} does not match target {target} "
                    f"(expected {meta['profile']!r})"
                )
    if "device" in plan and not _nonempty_str(plan["device"]):
        issues.append("device must be a non-empty string")
    if "profile" in plan and not _nonempty_str(plan["profile"]):
        issues.append("profile must be a non-empty string")

    if "attenuator_db" in plan:
        value = plan["attenuator_db"]
        if isinstance(value, bool) or not isinstance(value, (int, float)) or value <= 0:
            issues.append("attenuator_db must be a positive number")
    for key in ("reference_receiver", "restore_plan"):
        if key in plan and not _nonempty_str(plan[key]):
            issues.append(f"{key} must be a non-empty string")
    if "notes" in plan and not isinstance(plan["notes"], str):
        issues.append("notes must be a string")

    if "table_index" in plan:
        if not _is_plain_int(plan["table_index"]) or plan["table_index"] != TABLE_INDEX:
            issues.append("table_index must be integer 0 (active block 0 only)")
    if "table_base" in plan:
        if not _is_plain_int(plan["table_base"]) or plan["table_base"] != TABLE_BASE:
            issues.append(f"table_base must be 0x{TABLE_BASE:08x}")
    if "table_length" in plan:
        if not _is_plain_int(plan["table_length"]) or plan["table_length"] != TABLE_LENGTH:
            issues.append(f"table_length must be {TABLE_LENGTH}")
    for key in ("baseline_table_md5", "baseline_file_md5", "target_table_md5"):
        if key in plan and not _is_hex_digest(plan[key], 32):
            issues.append(f"{key} must be a 32-character lowercase hex md5")
    if "requests" in plan and not isinstance(plan["requests"], list):
        issues.append("requests must be a list")
    issues.extend(_scan_forbidden(plan))
    return issues


def validate_baseline_restore_proof(plan, payload: bytes | None = None,
                                   pwr_file=None) -> list[str]:
    """Validate baseline md5s, scoped readback proof and byte-exact restore proof."""
    issues: list[str] = []
    if not isinstance(plan, dict):
        return ["plan must be a JSON object"]
    for key in ("baseline_table_md5", "baseline_file_md5", "target_table_md5"):
        if not _is_hex_digest(plan.get(key), 32):
            issues.append(f"{key} must be a 32-character lowercase hex md5")

    if plan.get("readback_address") != TABLE_BASE or not _is_plain_int(
            plan.get("readback_address")):
        issues.append(f"readback_address must be 0x{TABLE_BASE:08x}")
    if plan.get("readback_length") != TABLE_LENGTH or not _is_plain_int(
            plan.get("readback_length")):
        issues.append(f"readback_length must be {TABLE_LENGTH}")
    if plan.get("readback_before_md5") != plan.get("baseline_table_md5"):
        issues.append("readback_before_md5 must equal baseline_table_md5")
    if plan.get("readback_after_md5") != plan.get("target_table_md5"):
        issues.append("readback_after_md5 must equal target_table_md5")
    if payload is not None:
        payload_md5 = hashlib.md5(payload).hexdigest()
        if plan.get("target_table_md5") != payload_md5:
            issues.append(
                f"target_table_md5 {plan.get('target_table_md5')!r} does not match "
                f"the 32-request payload md5 {payload_md5}"
            )
        if plan.get("readback_after_md5") != payload_md5:
            issues.append("readback_after_md5 does not match the request payload md5")

    status = plan.get("restore_status")
    if not _is_plain_int(status) or status != 0:
        issues.append("restore_status must be integer 0")
    if plan.get("restore_verified") is not True:
        issues.append("restore_verified must be true")
    if plan.get("restore_table_md5") != plan.get("baseline_table_md5"):
        issues.append("restore_table_md5 must equal baseline_table_md5 (byte-exact restore)")
    if plan.get("restore_file_md5") != plan.get("baseline_file_md5"):
        issues.append("restore_file_md5 must equal baseline_file_md5")
    if not _nonempty_str(plan.get("restore_plan")):
        issues.append("restore_plan must be a non-empty string")

    if pwr_file is not None:
        path = Path(pwr_file)
        try:
            raw = path.read_bytes()
        except OSError as exc:
            issues.append(f"cannot read pwr file {path}: {exc}")
        else:
            file_md5 = hashlib.md5(raw).hexdigest()
            if file_md5 != plan.get("baseline_file_md5"):
                issues.append(
                    f"pwr file md5 {file_md5} != baseline_file_md5 "
                    f"{plan.get('baseline_file_md5')!r}"
                )
            if len(raw) < 0x160 + TABLE_LENGTH or raw[0:4] != b"SDRH":
                issues.append("pwr file is not an SDRH container with a table-0 area")
            else:
                load_base, area_len = struct.unpack_from("<2I", raw, 0x18)
                if load_base != TABLE_BASE:
                    issues.append(
                        f"pwr file load base 0x{load_base:08x} != 0x{TABLE_BASE:08x}"
                    )
                if area_len < TABLE_LENGTH:
                    issues.append(
                        f"pwr file area length 0x{area_len:x} < 0x{TABLE_LENGTH:x}"
                    )
                table0 = raw[0x160:0x160 + TABLE_LENGTH]
                table0_md5 = hashlib.md5(table0).hexdigest()
                if table0_md5 != plan.get("baseline_table_md5"):
                    issues.append(
                        f"pwr file table-0 md5 {table0_md5} != baseline_table_md5 "
                        f"{plan.get('baseline_table_md5')!r}"
                    )
    return issues


def validate_plan_schema(plan) -> list[str]:
    """Public aggregate: schema/attestation, request plan and proof issues."""
    payload, request_issues = _validate_request_plan(plan)
    return (_schema_issues(plan) + request_issues
            + validate_baseline_restore_proof(plan, payload=payload))


def check_hook_sources(target: str = "n3-1300", root: Path = REPO) -> list[str]:
    """Verify shared guard/build text and reject TX-only variants/triggers."""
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
    for token, label in (
        ("CMD_TX", "TX trigger command"),
        ("0x52081000", "TX DMA trigger"),
        ("0x50013000", "unapproved L1C2 TX-core write reference"),
        ("ODJI_TX_ENABLE", "TX-only build flag"),
        ("_tx.bin", "TX-only hook binary"),
        ("tx_trigger", "TX trigger token"),
    ):
        if token.lower() in hook.lower():
            issues.append(f"s2_ap_hook.c contains {label} {token!r}")

    meta = TARGETS[target]
    if meta["hook_bin"] not in build or "s2_ap_hook.c" not in build:
        issues.append(f"build.sh does not build {meta['hook_bin']} from s2_ap_hook.c")
    if meta["macro"] and meta["macro"] not in build:
        issues.append(f"build.sh does not pass {meta['macro']}")
    for token, label in (
        ("_tx.bin", "separate TX-only hook binary"),
        ("ODJI_TX_ENABLE", "separate TX-only build flag"),
        ("s2_ap_hook_tx", "separate TX-only hook build"),
        ("tx_trigger", "TX trigger token"),
    ):
        if token.lower() in build.lower():
            issues.append(f"build.sh reintroduced a {label}")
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
    """Check manifest shape, SHA-256 syntax, freshness, target and files."""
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
        meta = TARGETS[target]
        if dev.get("device") != meta["device"]:
            issues.append(
                f"backup device {dev.get('device')!r} does not match target "
                f"{meta['device']!r}"
            )
        incremental = dev.get("incremental")
        if incremental not in (None, "") and incremental != meta["incremental"]:
            issues.append(
                f"backup device incremental {incremental!r} does not match target "
                f"build {meta['incremental']!r}"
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


def _valid_payloads() -> tuple[bytes, bytes]:
    values = [-100] * TABLE_LENGTH
    for idx in range(64):
        values[idx] = 16 + (idx % 47)
    baseline = struct.pack(f"<{TABLE_LENGTH}b", *values)
    changed = list(values)
    changed[0] = 17
    changed[31] = 32
    target = struct.pack(f"<{TABLE_LENGTH}b", *changed)
    return baseline, target


def _valid_plan() -> dict:
    baseline, target = _valid_payloads()
    baseline_table_md5 = hashlib.md5(baseline).hexdigest()
    target_table_md5 = hashlib.md5(target).hexdigest()
    baseline_file_md5 = hashlib.md5(b"synthetic-poc23-pwr-file").hexdigest()
    plan = dict(TEMPLATE)
    plan.update({
        "operator_owns_hardware": True,
        "user_approved": True,
        "dummy_load": True,
        "attenuator_db": 30,
        "reference_receiver": "bench receiver on dummy load",
        "start_at_lowest_power": True,
        "cp_tx_release_untouched": True,
        "no_flash_writes": True,
        "restore_plan": "restore the baseline 32-request table-0 plan and verify md5",
        "baseline_table_md5": baseline_table_md5,
        "baseline_file_md5": baseline_file_md5,
        "target_table_md5": target_table_md5,
        "readback_before_md5": baseline_table_md5,
        "readback_after_md5": target_table_md5,
        "restore_status": 0,
        "restore_verified": True,
        "restore_table_md5": baseline_table_md5,
        "restore_file_md5": baseline_file_md5,
        "requests": requests_from_payload(target),
    })
    return plan


def _valid_backup(target: str = "n3-1300") -> dict:
    dev = TARGETS[target]["device"]
    now = datetime.datetime.now(datetime.timezone.utc)
    parts = {
        name: {"sha256": hashlib.sha256(f"{target}:{name}".encode()).hexdigest()}
        for name in BACKUP_PARTS
    }
    return {
        "created_by": "safe_restore.py",
        "device_class": "e3t",
        "created": now.strftime("%Y-%m-%dT%H:%M:%S%z"),
        "device": {"device": dev, "incremental": TARGETS[target]["incremental"]},
        "partitions": parts,
    }


def evaluate(plan, backup_data=None, root: Path = REPO, now=None,
             backup_dir=None, pwr_file=None) -> list[GateResult]:
    """Run all offline gate groups and return named results."""
    schema_issues = _schema_issues(plan)
    payload, request_issues = _validate_request_plan(plan)
    proof_issues = validate_baseline_restore_proof(
        plan, payload=payload, pwr_file=pwr_file)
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
        GateResult("table 0 request plan", not request_issues, detail(request_issues)),
        GateResult("baseline/readback/restore proof", not proof_issues, detail(proof_issues)),
        GateResult("hook write guard and build", not hook_issues, detail(hook_issues)),
        GateResult("backup manifest", not backup_issues, detail(backup_issues)),
    ]


def selftest(root: Path = REPO) -> int:
    failures: list[str] = []
    results = evaluate(_valid_plan(), _valid_backup(), root=root)
    if not all(r.ok for r in results):
        failures.append("valid synthetic plan did not pass: " +
                        "; ".join(f"{r.name}={r.detail}" for r in results if not r.ok))

    def rejected(name: str, plan: dict | None = None, backup: dict | None = None) -> None:
        p = _valid_plan() if plan is None else plan
        b = _valid_backup() if backup is None else backup
        if all(r.ok for r in evaluate(p, b, root=root)):
            failures.append(f"{name} was not rejected")

    bad = _valid_plan()
    bad["table_index"] = 1
    rejected("table_index=1", bad)
    bad = _valid_plan()
    bad["table_base"] = 0x73002000
    rejected("table_base block 1", bad)
    bad = _valid_plan()
    bad["requests"][1]["pairs"][0][0] = 0x73002000
    rejected("block 1 request address", bad)
    bad = _valid_plan()
    bad["requests"][0]["pairs"][0][0] = 0x52081000
    rejected("TXDFE request address", bad)
    bad = _valid_plan()
    bad["requests"].pop()
    rejected("31-request plan", bad)
    bad = _valid_plan()
    bad["tx_poc"] = "2.1"
    rejected("non-2.3 claim", bad)
    bad = _valid_plan()
    bad["execute"] = True
    rejected("execute=true", bad)
    bad = _valid_plan()
    bad["radiation"] = True
    rejected("radiation=true", bad)
    bad = _valid_plan()
    bad["notes"] = "ODJI_TX_ENABLE=1"
    rejected("ODJI_TX_ENABLE token", bad)
    bad = _valid_plan()
    bad["restore_table_md5"] = "0" * 32
    rejected("restore md5 mismatch", bad)
    bad = _valid_plan()
    bad["profile"] = "e3t_zv300_1000"
    rejected("wrong profile", bad)
    bad_backup = _valid_backup()
    del bad_backup["partitions"]["boot0"]
    rejected("missing boot0 backup", backup=bad_backup)
    stale = _valid_backup()
    stale["created"] = "2020-01-01T00:00:00+0000"
    rejected("stale backup", backup=stale)
    if failures:
        for item in failures:
            print(f"SELFTEST FAIL: {item}")
        return 1
    print("n3_tx_poc23_gate selftest: OK")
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
    parser.add_argument("--pwr-file", help="optional local pwr.bin to verify baseline md5s")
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
    results = evaluate(plan, backup_data, backup_dir=backup_dir,
                       pwr_file=args.pwr_file)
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
    print("OFFLINE GATE BLOCKED — do not radiate or execute")
    return 1


if __name__ == "__main__":
    sys.exit(main())
