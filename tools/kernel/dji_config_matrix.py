#!/usr/bin/env python3
"""Offline DJI kheaders config matrix and kallsyms/export helper.

The script has two read-only functions used by the N3/G3 kernel-subsystem
research and one small CLI:

* extract ``include/generated/autoconf.h`` from a ``kheaders.ko`` module;
* print a config matrix across labelled builds;
* parse ``kallsyms_from_dump.py`` output (``type 0xaddr 0xphys name``) and
  report an exported symbol's class from its ``__ksymtab``/``__ksymtab_gpl``
  boundary symbols.

No device, network, Ghidra or external package is required.
"""
from __future__ import annotations

import argparse
import io
import lzma
import re
import sys
import tarfile
from pathlib import Path

DEFAULT_CONFIGS = (
    "CONFIG_DEVMEM",
    "CONFIG_ARCH_HAS_DEVMEM_IS_ALLOWED",
    "CONFIG_DEVMEM_ADDR_LIMIT",
    "CONFIG_DJI_STRICT_MEM",
    "CONFIG_STRICT_MEM_DJI_DEFERRED_INITCALL",
    "CONFIG_STRICT_DEVMEM",
    "CONFIG_IO_STRICT_DEVMEM",
    "CONFIG_RT_MON",
    "CONFIG_RT_THROTTLE_MON",
    "CONFIG_OFFCPU_TRACE",
    "CONFIG_LTCMON",
    "CONFIG_DJI_KEE_ISR_MONITOR",
    "CONFIG_DJI_REG_TRACER",
    "CONFIG_DJI_POWER_MONITOR",
    "CONFIG_DDR_TRACE",
    "CONFIG_DDR_TRACE_DEFERRED_INITCALL",
    "CONFIG_DJI_BPF",
    "CONFIG_DRM_DJI",
    "CONFIG_DRM_DJI_VOP_V4",
    "CONFIG_VIDEO_DJI_VTX",
    "CONFIG_SECURITY",
    "CONFIG_SECURITY_SELINUX",
    "CONFIG_SECURITY_SELINUX_DISABLE",
    "CONFIG_SECURITY_WRITABLE_HOOKS",
    "CONFIG_SECURITY_YAMA",
    "CONFIG_RT_GROUP_SCHED",
    "CONFIG_DEBUG_CREDENTIALS",
    "CONFIG_KPROBES",
    "CONFIG_DEBUG_FS",
    "CONFIG_BPF",
    "CONFIG_BPF_SYSCALL",
    "CONFIG_TRACING",
    "CONFIG_FTRACE",
    "CONFIG_KPROBE_EVENTS",
)

_CONFIG_RE = re.compile(r"^\s*#\s*define\s+(CONFIG_[A-Za-z0-9_]+)\s+(.*?)\s*$", re.M)
_SYM_RE = re.compile(r"^(\S)\s+(0x[0-9a-fA-F]+)\s+(0x[0-9a-fA-F]+)\s+(\S.*)$")


class ConfigArchiveError(ValueError):
    """Raised when a kheaders archive or symbol dump cannot be parsed."""


def extract_autoconf(ko_path: str | Path) -> str:
    """Return ``include/generated/autoconf.h`` text from a kheaders.ko file."""
    data = Path(ko_path).read_bytes()
    start = data.find(b"\xfd7zXZ\x00")
    if start < 0:
        raise ConfigArchiveError(f"{ko_path}: no XZ stream")
    try:
        raw = lzma.decompress(data[start:])
    except lzma.LZMAError as exc:
        raise ConfigArchiveError(f"{ko_path}: bad XZ stream: {exc}") from exc
    with tarfile.open(fileobj=io.BytesIO(raw), mode="r:") as tf:
        for member in tf.getmembers():
            name = member.name
            while name.startswith("./"):
                name = name[2:]
            if name != "include/generated/autoconf.h" or not member.isfile():
                continue
            handle = tf.extractfile(member)
            if handle is None:
                break
            return handle.read().decode("utf-8")
    raise ConfigArchiveError(f"{ko_path}: include/generated/autoconf.h not found")


def parse_autoconf(text: str) -> dict[str, str]:
    """Parse ``#define CONFIG_FOO value`` lines (string values keep quotes)."""
    return {m.group(1): m.group(2).strip() for m in _CONFIG_RE.finditer(text)}


def config_value(defines: dict[str, str], key: str) -> str:
    """Return the defined value, or ``absent`` when the key is not defined."""
    return defines.get(key, "absent")


def build_matrix(
    builds: list[tuple[str, str | Path]], configs: tuple[str, ...] = DEFAULT_CONFIGS
) -> dict[str, dict[str, str]]:
    """Return ``{label: {config: value}}`` for the requested builds."""
    matrix: dict[str, dict[str, str]] = {}
    for label, path in builds:
        defines = parse_autoconf(extract_autoconf(path))
        matrix[label] = {key: config_value(defines, key) for key in configs}
    return matrix


def format_matrix(
    matrix: dict[str, dict[str, str]], configs: tuple[str, ...], fmt: str = "tsv"
) -> str:
    labels = list(matrix)
    if fmt == "md":
        lines = [
            "| Config | " + " | ".join(labels) + " |",
            "|---|" + "|".join("---" for _ in labels) + "|",
        ]
        for key in configs:
            lines.append(
                "| `" + key + "` | " + " | ".join(matrix[label][key] for label in labels) + " |"
            )
        return "\n".join(lines)
    if fmt == "tsv":
        lines = ["config\t" + "\t".join(labels)]
        for key in configs:
            lines.append(key + "\t" + "\t".join(matrix[label][key] for label in labels))
        return "\n".join(lines)
    raise ValueError(f"unsupported format: {fmt}")


def parse_kallsyms(path: str | Path) -> list[tuple[str, int, str]]:
    """Parse ``type 0xaddr 0xphys name`` lines from kallsyms_from_dump.py."""
    symbols: list[tuple[str, int, str]] = []
    for line in Path(path).read_text(encoding="latin1").splitlines():
        match = _SYM_RE.match(line)
        if match:
            symbols.append((match.group(1), int(match.group(2), 16), match.group(4)))
    if not symbols:
        raise ConfigArchiveError(f"{path}: no kallsyms rows")
    return symbols


def export_bounds(symbols: list[tuple[str, int, str]]) -> dict[str, int]:
    """Return kallsyms addresses of the four export-table boundary symbols."""
    wanted = (
        "__start___ksymtab",
        "__stop___ksymtab",
        "__start___ksymtab_gpl",
        "__stop___ksymtab_gpl",
    )
    by_name = {name: addr for _typ, addr, name in symbols}
    missing = [name for name in wanted if name not in by_name]
    if missing:
        raise ConfigArchiveError("missing export boundaries: " + ", ".join(missing))
    return {name: by_name[name] for name in wanted}


def export_status(symbols: list[tuple[str, int, str]], name: str) -> dict[str, object]:
    """Return address/class for an exported symbol name (no ``__ksymtab_`` prefix)."""
    bounds = export_bounds(symbols)
    by_name = {sym: (typ, addr) for typ, addr, sym in symbols}
    entry_name = "__ksymtab_" + name
    if entry_name not in by_name:
        return {"name": name, "exported": False}
    entry_addr = by_name[entry_name][1]
    if bounds["__start___ksymtab"] <= entry_addr < bounds["__stop___ksymtab"]:
        klass = "non-GPL"
    elif bounds["__start___ksymtab_gpl"] <= entry_addr < bounds["__stop___ksymtab_gpl"]:
        klass = "GPL-only"
    else:
        klass = "outside-tables"
    result: dict[str, object] = {
        "name": name,
        "exported": True,
        "entry": entry_addr,
        "class": klass,
    }
    if name in by_name:
        result["address"] = by_name[name][1]
    return result


def _parse_build_arg(value: str) -> tuple[str, Path]:
    if "=" not in value:
        raise argparse.ArgumentTypeError("expected LABEL=PATH")
    label, path = value.split("=", 1)
    if not label or not path:
        raise argparse.ArgumentTypeError("expected LABEL=PATH")
    return label, Path(path)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)

    matrix_p = sub.add_parser("matrix", help="extract autoconf configs across kheaders")
    matrix_p.add_argument(
        "--build", action="append", type=_parse_build_arg, required=True,
        metavar="LABEL=PATH", help="label and kheaders.ko path (repeatable)",
    )
    matrix_p.add_argument(
        "--config", action="append", default=None,
        help="CONFIG_ key to include (repeatable; default: DJI/security list)",
    )
    matrix_p.add_argument("--format", choices=("tsv", "md"), default="tsv")

    symbols_p = sub.add_parser("symbols", help="query a decoded kallsyms text file")
    symbols_p.add_argument("path", help="output of kallsyms_from_dump.py --write")
    symbols_p.add_argument("--grep", help="regex filter on symbol names")
    symbols_p.add_argument("--export", action="append", default=[],
                           help="check export class for this symbol name (repeatable)")

    args = parser.parse_args(argv)
    try:
        if args.command == "matrix":
            configs = tuple(args.config) if args.config else DEFAULT_CONFIGS
            matrix = build_matrix(args.build, configs)
            print(format_matrix(matrix, configs, args.format))
            return 0
        symbols = parse_kallsyms(args.path)
        if args.export:
            for name in args.export:
                status = export_status(symbols, name)
                if status["exported"]:
                    addr = f" address=0x{status['address']:x}" if "address" in status else ""
                    print(f"{name}: {status['class']} entry=0x{status['entry']:x}{addr}")
                else:
                    print(f"{name}: not exported")
        if args.grep:
            rx = re.compile(args.grep)
            for typ, addr, name in symbols:
                if rx.search(name):
                    print(f"{typ} 0x{addr:016x} {name}")
        if not args.grep and not args.export:
            print(f"{len(symbols)} symbols", file=sys.stderr)
        return 0
    except (OSError, ConfigArchiveError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
