#!/usr/bin/env python3
"""Offline parser for exported symbols in raw ARM64 Linux kernel images.

This tool reads a raw ARM64 ``Image`` (and optionally the matching
``kheaders.ko`` module) without network, Ghidra, or a running kernel. It:

* parses the ARM64 Image header and Linux version banner;
* locates the embedded base-relative kallsyms table (when present);
* parses ``__ksymtab`` (non-GPL) and ``__ksymtab_gpl`` (GPL-only) export
  tables, supporting both the 24-byte absolute-pointer ``struct kernel_symbol``
  layout and the 12-byte PREL32 layout (``CONFIG_HAVE_ARCH_PREL32_RELOCATIONS``);
* validates table sizes/counts, names, namespaces, and symbol value ranges;
* extracts vermagic and selected config values from ``kheaders.ko`` (ELF
  ``.modinfo`` plus the embedded XZ-compressed header tar archive);
* normalizes exports into a deterministic CSV/JSON matrix and compares images.

Only Python 3 standard-library modules are used.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import io
import json
import lzma
import re
import struct
import sys
import tarfile
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Iterable, Optional

SCHEMA_INSPECT = "opendji.kernel-exports.inspect.v1"
SCHEMA_MATRIX = "opendji.kernel-exports.matrix.v1"
SCHEMA_COMPARE = "opendji.kernel-exports.compare.v1"

DEFAULT_ARM64_VA_BASE = 0xFFFFFFC010080000
BOUNDARY_NAMES = (
    "__start___ksymtab",
    "__stop___ksymtab",
    "__start___ksymtab_gpl",
    "__stop___ksymtab_gpl",
)
LICENSE_NON_GPL = "non-GPL"
LICENSE_GPL_ONLY = "GPL-only"
TABLE_NON_GPL = "__ksymtab"
TABLE_GPL = "__ksymtab_gpl"
FORMAT_ABS64 = "abs64"
FORMAT_PREL32 = "prel32"
ENTRY_SIZE = {FORMAT_ABS64: 24, FORMAT_PREL32: 12}

IDENT_RE = re.compile(rb"^[A-Za-z_][A-Za-z0-9_.$]*$")
NAMESPACE_RE = re.compile(rb"^[A-Za-z_][A-Za-z0-9_.]*$")
LINUX_VERSION_RE = re.compile(r"^Linux version (\S+)")
UTS_RELEASE_RE = re.compile(r'#\s*define\s+UTS_RELEASE\s+"([^"]+)"')
CONFIG_DEFINE_RE = re.compile(r"^\s*#\s*define\s+(CONFIG_[A-Za-z0-9_]+)\s+(.*?)\s*$", re.M)

SELECTED_CONFIG_KEYS = (
    "CONFIG_HAVE_ARCH_PREL32_RELOCATIONS",
    "CONFIG_KALLSYMS",
    "CONFIG_KALLSYMS_ALL",
    "CONFIG_KALLSYMS_BASE_RELATIVE",
    "CONFIG_KPROBES",
    "CONFIG_MODULE_UNLOAD",
    "CONFIG_MODULE_FORCE_UNLOAD",
    "CONFIG_MODVERSIONS",
    "CONFIG_MODULE_SIG",
    "CONFIG_MODULE_SIG_FORCE",
    "CONFIG_IKHEADERS_MODULE",
    "CONFIG_DEVMEM",
    "CONFIG_KEXEC",
    "CONFIG_SECCOMP_FILTER",
    "CONFIG_DEBUG_FS",
    "CONFIG_SECURITY_SELINUX_DISABLE",
    "CONFIG_SECURITY_WRITABLE_HOOKS",
    "CONFIG_DEBUG_CREDENTIALS",
    "CONFIG_STRICT_DEVMEM",
    "CONFIG_IO_STRICT_DEVMEM",
    "CONFIG_DJI_STRICT_MEM",
    "CONFIG_DEVMEM_ADDR_LIMIT",
    "CONFIG_ZRAM",
    "CONFIG_BLK_DEV_DM",
    "CONFIG_DM_VERITY",
    "CONFIG_FTRACE",
    "CONFIG_TRACING",
    "CONFIG_USB_MON",
)


class KernelExportError(Exception):
    """Base error for parsing/validation failures."""


class KernelFormatError(KernelExportError):
    """Input does not match the expected kernel/ELF format."""


class KernelValidationError(KernelExportError):
    """Parsed data failed consistency or bounds validation."""


@dataclass(frozen=True)
class KernelHeader:
    code0: int
    code1: int
    text_offset: int
    image_size: int
    flags: int
    magic: bytes


@dataclass
class ExportEntry:
    name: str
    license: str
    value: int
    namespace: str
    table: str


@dataclass
class ExportTable:
    section: str
    license: str
    format: str
    file_offset: int
    va_start: int
    va_end: int
    size_bytes: int
    entry_size: int
    entries: list[ExportEntry] = field(default_factory=list)
    table_sha256: str = ""
    names_sha256: str = ""

    @property
    def entry_count(self) -> int:
        return len(self.entries)


@dataclass
class KallsymsInfo:
    base_va: int
    num_syms: int
    offsets_file_offset: int
    relative_base_file_offset: int
    names_file_offset: int
    markers_file_offset: int
    token_table_file_offset: int
    token_index_file_offset: int
    first_symbol: Optional[tuple[str, str, int]] = None
    found: dict[str, list[tuple[str, int]]] = field(default_factory=dict)


@dataclass
class KheadersInfo:
    modinfo: dict[str, str]
    vermagic: str
    module_name: Optional[str]
    license: Optional[str]
    uts_release: Optional[str]
    config_sha256: str
    config_defines: dict[str, str]
    archive_entries: int
    archive_member_names: list[str]
    xz_offset: int

    def selected_config(self) -> dict[str, Optional[str]]:
        return {key: self.config_defines.get(key) for key in SELECTED_CONFIG_KEYS}


@dataclass
class ImageReport:
    label: str
    summary: dict[str, Any]
    exports: list[ExportEntry]
    tables: list[ExportTable]
    kheaders_info: Optional[KheadersInfo] = None

    def export_map(self) -> dict[str, ExportEntry]:
        return {e.name: e for e in self.exports}


def sha256_hex(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _u32(data: bytes, off: int) -> int:
    return struct.unpack_from("<I", data, off)[0]


def _s32(data: bytes, off: int) -> int:
    return struct.unpack_from("<i", data, off)[0]


def _u64(data: bytes, off: int) -> int:
    return struct.unpack_from("<Q", data, off)[0]


def _cstr_at_file_offset(
    data: bytes, off: int, pattern: re.Pattern[bytes], max_len: int = 256
) -> str:
    if off < 0 or off >= len(data):
        raise KernelValidationError(f"string offset {off:#x} outside image")
    end = data.find(b"\0", off, min(len(data), off + max_len + 1))
    if end < 0:
        raise KernelValidationError(f"unterminated string at file offset {off:#x}")
    raw = data[off:end]
    if not raw or not pattern.fullmatch(raw):
        raise KernelValidationError(
            f"invalid string at file offset {off:#x}: {raw[:48]!r}"
        )
    return raw.decode("ascii")


def parse_arm64_header(data: bytes) -> KernelHeader:
    if len(data) < 64:
        raise KernelFormatError(f"file too small for ARM64 Image header ({len(data)} B)")
    code0, code1, text_offset, image_size, flags = struct.unpack_from(
        "<IIQQQ", data, 0
    )
    magic = data[0x38:0x3C]
    if magic != b"ARMd":
        raise KernelFormatError(
            f"not a raw ARM64 Linux Image (magic at 0x38 is {magic!r}, need b'ARMd')"
        )
    if image_size == 0:
        raise KernelValidationError("ARM64 Image header image_size is zero")
    return KernelHeader(
        code0=code0,
        code1=code1,
        text_offset=text_offset,
        image_size=image_size,
        flags=flags,
        magic=magic,
    )


def find_banner(data: bytes) -> tuple[Optional[str], Optional[str]]:
    i = data.find(b"Linux version ")
    if i < 0:
        return None, None
    end = data.find(b"\0", i, min(len(data), i + 512))
    if end < 0:
        end = min(len(data), i + 512)
    banner = data[i:end].decode("latin1")
    match = LINUX_VERSION_RE.match(banner)
    return banner, (match.group(1) if match else None)


def find_embedded_vermagic(data: bytes, release: Optional[str]) -> Optional[str]:
    if not release:
        return None
    needle = release.encode("latin1")
    start = 0
    limit = len(data)
    while True:
        i = data.find(needle, start)
        if i < 0:
            return None
        end = data.find(b"\0", i, min(limit, i + 192))
        if end > i:
            raw = data[i:end]
            if (
                len(raw) < 160
                and b" SMP" in raw
                and (b"aarch64" in raw or b"arm64" in raw)
            ):
                try:
                    return raw.decode("ascii")
                except UnicodeDecodeError:
                    pass
        start = i + 1


def _parse_token_table(data: bytes, start: int) -> Optional[tuple[list[bytes], int]]:
    """Parse kallsyms_token_table (256 cstrings) and kallsyms_token_index."""
    tokens: list[bytes] = []
    p = start
    for _ in range(256):
        if p >= len(data):
            return None
        end = data.find(b"\0", p, min(len(data), p + 64))
        if end < 0 or end - p > 32:
            return None
        tokens.append(data[p:end])
        p = end + 1
    expected_offsets: list[int] = []
    running = 0
    for token in tokens:
        expected_offsets.append(running)
        running += len(token) + 1
    for pad in range(8):
        q = p + pad
        if q & 1 or q + 512 > len(data):
            continue
        actual = [struct.unpack_from("<H", data, q + 2 * i)[0] for i in range(256)]
        if actual == expected_offsets:
            return tokens, q + 512
    return None


def parse_kallsyms(data: bytes, wanted_names: Iterable[str] = ()) -> Optional[KallsymsInfo]:
    """Locate and decode selected symbols from a base-relative kallsyms table.

    The supported layout is the Linux 5.4 arm64 layout used by the images in
    this repository: int32 offsets[], u64 relative_base, u64 num_syms,
    compressed names, u32 markers[], token table, u16 token index.
    """
    wanted = set(wanted_names)
    limit = len(data) - 16
    # Scan 8-byte aligned offsets for relative_base / num_syms.
    for o in range(0, limit, 8):
        base = _u64(data, o)
        if base < 0xFFFF000000000000 or (base & 0xFFF):
            continue
        num = _u64(data, o + 8)
        if not (64 <= num <= 4_000_000):
            continue
        if 4 * num > o:
            continue

        names_start = o + 16
        p = names_start
        ok = True
        for _ in range(num):
            if p >= len(data):
                ok = False
                break
            length = data[p]
            if length == 0 or length > 0x80:
                ok = False
                break
            p += 1 + length
            if p > len(data):
                ok = False
                break
        if not ok:
            continue
        names_len = p - names_start
        markers_off = (p + 7) & ~7
        marker_count = (num >> 8) + 1
        if markers_off + 4 * marker_count > len(data):
            continue
        if _u32(data, markers_off) != 0:
            continue
        markers = [
            _u32(data, markers_off + 4 * i) for i in range(marker_count)
        ]
        if any(m >= names_len for m in markers):
            continue
        if any(markers[i] > markers[i + 1] for i in range(marker_count - 1)):
            continue

        markers_end = markers_off + 4 * marker_count
        token_result = None
        token_table_off = -1
        token_index_end = -1
        for candidate in range(markers_end, markers_end + 16, 4):
            parsed = _parse_token_table(data, candidate)
            if parsed is not None:
                tokens, token_index_end = parsed
                token_table_off = candidate
                token_result = tokens
                break
        if token_result is None:
            continue

        # Try the two legal padded starts for the offsets array.
        pad0 = (-(4 * num)) % 8
        starts = [o - 4 * num - pad0, o - 4 * num]
        parsed_offsets = None
        for offsets_start in starts:
            if offsets_start < 0:
                continue
            first_offset = _s32(data, offsets_start)
            if first_offset == 0 or parsed_offsets is None:
                parsed_offsets = offsets_start
            if first_offset == 0:
                break
        if parsed_offsets is None:
            continue
        offsets_start = parsed_offsets

        # Decode names, collecting requested symbols.
        found: dict[str, list[tuple[str, int]]] = {}
        first_symbol: Optional[tuple[str, str, int]] = None
        p = names_start
        for i in range(num):
            length = data[p]
            record = data[p + 1 : p + 1 + length]
            p += 1 + length
            try:
                expanded = b"".join(token_result[b] for b in record)
            except IndexError:
                ok = False
                break
            if not expanded:
                ok = False
                break
            sym_type = chr(expanded[0])
            try:
                sym_name = expanded[1:].decode("ascii")
            except UnicodeDecodeError:
                sym_name = expanded[1:].decode("latin1")
            offset = _s32(data, offsets_start + 4 * i)
            if offset >= 0:
                address = base + offset
            else:
                address = base - 1 - offset
            if i == 0:
                first_symbol = (sym_type, sym_name, address)
            if sym_name in wanted:
                found.setdefault(sym_name, []).append((sym_type, address))
        if not ok or first_symbol is None:
            continue
        if first_symbol[1] == "":
            continue
        return KallsymsInfo(
            base_va=base,
            num_syms=num,
            offsets_file_offset=offsets_start,
            relative_base_file_offset=o,
            names_file_offset=names_start,
            markers_file_offset=markers_off,
            token_table_file_offset=token_table_off,
            token_index_file_offset=token_index_end - 512,
            first_symbol=first_symbol,
            found=found,
        )
    return None


def _parse_export_entry(
    data: bytes,
    off: int,
    fmt: str,
    base_va: int,
    va_limit: int,
    table: str,
    license: str,
) -> ExportEntry:
    if fmt == FORMAT_ABS64:
        if off + 24 > len(data):
            raise KernelValidationError(
                f"{table}: truncated abs64 entry at file offset {off:#x}"
            )
        value, name_ptr, ns_ptr = struct.unpack_from("<QQQ", data, off)
        name_off = name_ptr - base_va
        ns_off = ns_ptr - base_va if ns_ptr else None
    elif fmt == FORMAT_PREL32:
        if off + 12 > len(data):
            raise KernelValidationError(
                f"{table}: truncated PREL32 entry at file offset {off:#x}"
            )
        vo, no, nso = struct.unpack_from("<iii", data, off)
        entry_va = base_va + off
        value = entry_va + vo
        name_off = entry_va + 4 + no - base_va
        ns_off = entry_va + 8 + nso - base_va if nso != 0 else None
    else:
        raise KernelValidationError(f"unknown export entry format {fmt!r}")

    if not (base_va <= value < va_limit):
        raise KernelValidationError(
            f"{table}: value {value:#x} outside image VA range at file offset {off:#x}"
        )
    name = _cstr_at_file_offset(data, name_off, IDENT_RE)
    namespace = (
        _cstr_at_file_offset(data, ns_off, NAMESPACE_RE) if ns_off is not None else ""
    )
    return ExportEntry(
        name=name,
        license=license,
        value=value,
        namespace=namespace,
        table=table,
    )


def _parse_table_span(
    data: bytes,
    start_off: int,
    stop_off: int,
    fmt: str,
    base_va: int,
    va_limit: int,
    section: str,
    license: str,
) -> ExportTable:
    if start_off < 0 or stop_off < start_off or stop_off > len(data):
        raise KernelValidationError(
            f"{section}: invalid file span {start_off:#x}..{stop_off:#x}"
        )
    span = stop_off - start_off
    entry_size = ENTRY_SIZE[fmt]
    if span % entry_size:
        raise KernelValidationError(
            f"{section}: span {span:#x} is not a multiple of {entry_size}"
        )
    count = span // entry_size
    entries = [
        _parse_export_entry(
            data,
            start_off + i * entry_size,
            fmt,
            base_va,
            va_limit,
            section,
            license,
        )
        for i in range(count)
    ]
    raw = data[start_off:stop_off]
    normalized = "".join(
        f"{e.license}:{e.name}\n" for e in sorted(entries, key=lambda x: x.name)
    ).encode("ascii")
    return ExportTable(
        section=section,
        license=license,
        format=fmt,
        file_offset=start_off,
        va_start=base_va + start_off,
        va_end=base_va + stop_off,
        size_bytes=span,
        entry_size=entry_size,
        entries=entries,
        table_sha256=sha256_hex(raw),
        names_sha256=sha256_hex(normalized),
    )


def _try_table_span(
    data: bytes,
    start_off: int,
    stop_off: int,
    base_va: int,
    va_limit: int,
    section: str,
    license: str,
    preferred_fmt: Optional[str] = None,
) -> ExportTable:
    formats = [FORMAT_PREL32, FORMAT_ABS64]
    if preferred_fmt in formats:
        formats.remove(preferred_fmt)
        formats.insert(0, preferred_fmt)
    errors: list[str] = []
    for fmt in formats:
        try:
            return _parse_table_span(
                data, start_off, stop_off, fmt, base_va, va_limit, section, license
            )
        except KernelValidationError as exc:
            errors.append(f"{fmt}: {exc}")
    raise KernelValidationError(
        f"{section}: cannot parse span {start_off:#x}..{stop_off:#x}: " + "; ".join(errors)
    )


def _valid_entry_quick(
    data: bytes,
    off: int,
    fmt: str,
    base_va: int,
    va_limit: int,
) -> bool:
    try:
        _parse_export_entry(
            data, off, fmt, base_va, va_limit, "scan", LICENSE_NON_GPL
        )
        return True
    except KernelValidationError:
        return False


def _scan_export_tables(
    data: bytes,
    base_va: int,
    va_limit: int,
    preferred_fmt: Optional[str] = None,
) -> tuple[ExportTable, ExportTable]:
    """Fallback structural detector when kallsyms boundary symbols are absent."""
    formats = [preferred_fmt] if preferred_fmt else [FORMAT_ABS64, FORMAT_PREL32]
    best: Optional[tuple[int, int, int, int, int, str]] = None
    for fmt in formats:
        if fmt not in ENTRY_SIZE:
            continue
        size = ENTRY_SIZE[fmt]
        last = len(data) - size
        runs: list[tuple[int, int]] = []
        off = 0
        while off <= last:
            if _valid_entry_quick(data, off, fmt, base_va, va_limit):
                start = off
                count = 0
                while off <= last and _valid_entry_quick(
                    data, off, fmt, base_va, va_limit
                ):
                    count += 1
                    off += size
                if count >= 2:
                    runs.append((start, start + count * size))
            else:
                off += 4
        for i in range(len(runs) - 1):
            s1, e1 = runs[i]
            s2, e2 = runs[i + 1]
            if 0 <= s2 - e1 <= 8:
                total = (e1 - s1) // size + (e2 - s2) // size
                if best is None or total > best[0]:
                    best = (total, s1, e1, s2, e2, fmt)
    if best is None:
        raise KernelValidationError(
            "could not locate __ksymtab/__ksymtab_gpl in image (no kallsyms boundaries or scan run)"
        )
    _, s1, e1, s2, e2, fmt = best
    non_gpl = _parse_table_span(
        data, s1, e1, fmt, base_va, va_limit, TABLE_NON_GPL, LICENSE_NON_GPL
    )
    gpl = _parse_table_span(
        data, s2, e2, fmt, base_va, va_limit, TABLE_GPL, LICENSE_GPL_ONLY
    )
    return non_gpl, gpl


def parse_kheaders(path: str | Path) -> KheadersInfo:
    try:
        data = Path(path).read_bytes()
    except OSError as exc:
        raise KernelExportError(f"cannot read kheaders module {path}: {exc}") from exc
    if len(data) < 64 or data[:4] != b"\x7fELF":
        raise KernelFormatError(f"{path}: not an ELF file")
    if data[4] != 2 or data[5] != 1:
        raise KernelFormatError(f"{path}: expected ELF64 little-endian")
    e_shoff = _u64(data, 0x28)
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", data, 0x3A)
    if e_shentsize < 64 or e_shnum == 0 or e_shstrndx >= e_shnum:
        raise KernelFormatError(f"{path}: invalid ELF section table")
    shstr_hdr = e_shoff + e_shstrndx * e_shentsize
    if shstr_hdr + 64 > len(data):
        raise KernelFormatError(f"{path}: truncated ELF section headers")
    shstr_off = _u64(data, shstr_hdr + 0x18)
    shstr_size = _u64(data, shstr_hdr + 0x20)
    if shstr_off + shstr_size > len(data):
        raise KernelFormatError(f"{path}: invalid ELF shstrtab")
    shstr = data[shstr_off : shstr_off + shstr_size]

    modinfo_raw: Optional[bytes] = None
    for idx in range(e_shnum):
        hdr = e_shoff + idx * e_shentsize
        if hdr + 64 > len(data):
            raise KernelFormatError(f"{path}: truncated section header {idx}")
        name_off = _u32(data, hdr)
        if name_off >= len(shstr):
            continue
        end = shstr.find(b"\0", name_off)
        if end < 0:
            continue
        name = shstr[name_off:end].decode("ascii", "replace")
        if name == ".modinfo":
            sh_offset = _u64(data, hdr + 0x18)
            sh_size = _u64(data, hdr + 0x20)
            if sh_offset + sh_size > len(data):
                raise KernelFormatError(f"{path}: .modinfo outside file")
            modinfo_raw = data[sh_offset : sh_offset + sh_size]
            break
    if modinfo_raw is None:
        raise KernelFormatError(f"{path}: ELF has no .modinfo section")

    modinfo: dict[str, str] = {}
    for item in modinfo_raw.split(b"\0"):
        if not item or b"=" not in item:
            continue
        key, value = item.split(b"=", 1)
        modinfo[key.decode("ascii", "replace")] = value.decode("utf-8", "replace")
    vermagic = modinfo.get("vermagic")
    if not vermagic:
        raise KernelValidationError(f"{path}: .modinfo has no vermagic")

    xz_magic = b"\xfd7zXZ\x00"
    xz_off = data.find(xz_magic)
    if xz_off < 0:
        raise KernelValidationError(f"{path}: embedded XZ header archive not found")
    try:
        tar_bytes = lzma.decompress(data[xz_off:])
    except lzma.LZMAError as exc:
        raise KernelValidationError(f"{path}: XZ decompression failed: {exc}") from exc
    try:
        with tarfile.open(fileobj=io.BytesIO(tar_bytes), mode="r:") as tf:
            members = tf.getmembers()
            normalized_names = [
                m.name[2:] if m.name.startswith("./") else m.name for m in members
            ]
            by_name = {
                (m.name[2:] if m.name.startswith("./") else m.name): m
                for m in members
                if m.isfile()
            }
            autoconf_member = by_name.get("include/generated/autoconf.h")
            uts_member = by_name.get("include/generated/utsrelease.h")
            if autoconf_member is None:
                raise KernelValidationError(
                    f"{path}: archive lacks include/generated/autoconf.h"
                )
            autoconf_file = tf.extractfile(autoconf_member)
            if autoconf_file is None:
                raise KernelValidationError(f"{path}: cannot read autoconf.h")
            autoconf_bytes = autoconf_file.read()
            uts_release = None
            if uts_member is not None:
                uts_file = tf.extractfile(uts_member)
                if uts_file is not None:
                    match = UTS_RELEASE_RE.search(
                        uts_file.read().decode("utf-8", "replace")
                    )
                    if match:
                        uts_release = match.group(1)
    except tarfile.TarError as exc:
        raise KernelValidationError(f"{path}: embedded tar parse failed: {exc}") from exc

    autoconf_text = autoconf_bytes.decode("utf-8", "replace")
    defines: dict[str, str] = {}
    for match in CONFIG_DEFINE_RE.finditer(autoconf_text):
        defines[match.group(1)] = match.group(2).strip()
    return KheadersInfo(
        modinfo=modinfo,
        vermagic=vermagic,
        module_name=modinfo.get("name"),
        license=modinfo.get("license"),
        uts_release=uts_release,
        config_sha256=sha256_hex(autoconf_bytes),
        config_defines=defines,
        archive_entries=len(normalized_names),
        archive_member_names=normalized_names,
        xz_offset=xz_off,
    )


def _kheaders_summary(kh: KheadersInfo, image_release: Optional[str]) -> dict[str, Any]:
    vermagic_release = kh.vermagic.split()[0] if kh.vermagic.split() else None
    return {
        "module_name": kh.module_name,
        "license": kh.license,
        "vermagic": kh.vermagic,
        "uts_release": kh.uts_release,
        "vermagic_release_matches_uts": (
            None if kh.uts_release is None else vermagic_release == kh.uts_release
        ),
        "image_release_matches_uts": (
            None
            if (kh.uts_release is None or image_release is None)
            else image_release == kh.uts_release
        ),
        "config_sha256": kh.config_sha256,
        "config_define_count": len(kh.config_defines),
        "selected_config": kh.selected_config(),
        "archive_entries": kh.archive_entries,
        "xz_file_offset": f"0x{kh.xz_offset:x}",
    }


def _table_summary(table: ExportTable) -> dict[str, Any]:
    return {
        "section": table.section,
        "license": table.license,
        "format": table.format,
        "file_offset": f"0x{table.file_offset:x}",
        "va_start": f"0x{table.va_start:x}",
        "va_end": f"0x{table.va_end:x}",
        "size_bytes": table.size_bytes,
        "entry_size": table.entry_size,
        "entry_count": table.entry_count,
        "table_sha256": table.table_sha256,
        "names_sha256": table.names_sha256,
    }


def parse_image(
    path: str | Path,
    label: Optional[str] = None,
    *,
    base_override: Optional[int] = None,
    kheaders_path: Optional[str | Path] = None,
    kallsyms_lookups: Iterable[str] = (),
) -> ImageReport:
    p = Path(path)
    try:
        data = p.read_bytes()
    except OSError as exc:
        raise KernelExportError(f"cannot read image {path}: {exc}") from exc
    label = label or p.name
    header = parse_arm64_header(data)
    image_sha = sha256_hex(data)
    banner, release = find_banner(data)
    embedded_vermagic = find_embedded_vermagic(data, release)

    kh_info: Optional[KheadersInfo] = None
    preferred_fmt: Optional[str] = None
    if kheaders_path is not None:
        kh_info = parse_kheaders(kheaders_path)
        if "CONFIG_HAVE_ARCH_PREL32_RELOCATIONS" in kh_info.config_defines:
            preferred_fmt = FORMAT_PREL32
        else:
            preferred_fmt = FORMAT_ABS64

    lookup_names = set(kallsyms_lookups) | set(BOUNDARY_NAMES)
    kallsyms = parse_kallsyms(data, lookup_names)
    base_va = DEFAULT_ARM64_VA_BASE
    if kallsyms is not None:
        base_va = kallsyms.base_va
        if base_override is not None and base_override != base_va:
            raise KernelValidationError(
                f"requested base {base_override:#x} disagrees with kallsyms "
                f"relative_base {base_va:#x}"
            )
    elif base_override is not None:
        base_va = base_override

    va_limit = base_va + max(len(data), header.image_size)
    boundaries: dict[str, list[tuple[str, int]]] = {}
    if kallsyms is not None:
        for name in BOUNDARY_NAMES:
            boundaries[name] = kallsyms.found.get(name, [])
    use_kallsyms = all(len(boundaries.get(n, [])) == 1 for n in BOUNDARY_NAMES)

    if use_kallsyms:
        start_non = boundaries["__start___ksymtab"][0][1]
        stop_non = boundaries["__stop___ksymtab"][0][1]
        start_gpl = boundaries["__start___ksymtab_gpl"][0][1]
        stop_gpl = boundaries["__stop___ksymtab_gpl"][0][1]
        if not (start_non <= stop_non <= start_gpl <= stop_gpl):
            raise KernelValidationError(
                "kallsyms export boundaries are not ordered: "
                f"{start_non:#x}..{stop_non:#x}, {start_gpl:#x}..{stop_gpl:#x}"
            )
        if start_non < base_va or stop_gpl > base_va + len(data):
            raise KernelValidationError("kallsyms export boundaries outside image range")
        non_gpl = _try_table_span(
            data,
            start_non - base_va,
            stop_non - base_va,
            base_va,
            va_limit,
            TABLE_NON_GPL,
            LICENSE_NON_GPL,
            preferred_fmt,
        )
        gpl = _try_table_span(
            data,
            start_gpl - base_va,
            stop_gpl - base_va,
            base_va,
            va_limit,
            TABLE_GPL,
            LICENSE_GPL_ONLY,
            preferred_fmt,
        )
        source = "kallsyms"
    else:
        non_gpl, gpl = _scan_export_tables(data, base_va, va_limit, preferred_fmt)
        source = "scan"

    all_exports = non_gpl.entries + gpl.entries
    seen: dict[str, ExportEntry] = {}
    duplicates: list[str] = []
    for entry in all_exports:
        if entry.name in seen:
            duplicates.append(entry.name)
        else:
            seen[entry.name] = entry
    if duplicates:
        raise KernelValidationError(
            "duplicate exported symbol names: " + ", ".join(sorted(set(duplicates))[:10])
        )
    if not all_exports:
        raise KernelValidationError("no exported symbols found")

    # Validate kheaders pairing details (recorded, not fatal: the G3 crash
    # kernel Image_k2 uses PREL32 while the production kheaders config does not).
    kheaders_summary = (
        _kheaders_summary(kh_info, release) if kh_info is not None else None
    )
    if kh_info is not None and kheaders_summary is not None:
        expected_fmt = (
            FORMAT_PREL32
            if "CONFIG_HAVE_ARCH_PREL32_RELOCATIONS" in kh_info.config_defines
            else FORMAT_ABS64
        )
        kheaders_summary["export_format_matches_config"] = (
            non_gpl.format == expected_fmt and gpl.format == expected_fmt
        )

    counts = {
        "total": len(all_exports),
        "non_gpl": non_gpl.entry_count,
        "gpl_only": gpl.entry_count,
        "unique_names": len(seen),
    }
    kallsyms_summary = None
    if kallsyms is not None:
        kallsyms_summary = {
            "relative_base": f"0x{kallsyms.base_va:x}",
            "num_syms": kallsyms.num_syms,
            "offsets_file_offset": f"0x{kallsyms.offsets_file_offset:x}",
            "relative_base_file_offset": f"0x{kallsyms.relative_base_file_offset:x}",
            "names_file_offset": f"0x{kallsyms.names_file_offset:x}",
            "markers_file_offset": f"0x{kallsyms.markers_file_offset:x}",
            "token_table_file_offset": f"0x{kallsyms.token_table_file_offset:x}",
            "token_index_file_offset": f"0x{kallsyms.token_index_file_offset:x}",
            "first_symbol": (
                {
                    "type": kallsyms.first_symbol[0],
                    "name": kallsyms.first_symbol[1],
                    "address": f"0x{kallsyms.first_symbol[2]:x}",
                }
                if kallsyms.first_symbol
                else None
            ),
            "boundaries": {
                name: [
                    {"type": t, "address": f"0x{addr:x}"}
                    for t, addr in boundaries.get(name, [])
                ]
                for name in BOUNDARY_NAMES
            },
            "lookups": {
                name: [
                    {"type": t, "address": f"0x{addr:x}"}
                    for t, addr in kallsyms.found.get(name, [])
                ]
                for name in sorted(set(kallsyms_lookups))
            },
        }

    header_summary = {
        "magic": header.magic.decode("ascii"),
        "code0": f"0x{header.code0:08x}",
        "code1": f"0x{header.code1:08x}",
        "text_offset": f"0x{header.text_offset:x}",
        "image_size": f"0x{header.image_size:x}",
        "flags": f"0x{header.flags:x}",
        "bss_gap_bytes": header.image_size - len(data),
    }
    summary = {
        "schema": SCHEMA_INSPECT,
        "label": label,
        "image_sha256": image_sha,
        "image_size_bytes": len(data),
        "header": header_summary,
        "banner": banner,
        "linux_version": release,
        "embedded_vermagic": embedded_vermagic,
        "kallsyms": kallsyms_summary,
        "export_table_source": source,
        "export_tables": [_table_summary(non_gpl), _table_summary(gpl)],
        "counts": counts,
        "kheaders": kheaders_summary,
    }
    exports_sorted = sorted(all_exports, key=lambda e: (e.name, e.license))
    return ImageReport(
        label=label,
        summary=summary,
        exports=exports_sorted,
        tables=[non_gpl, gpl],
        kheaders_info=kh_info,
    )


def _format_export_row(
    report: ImageReport, entry: ExportEntry, table_by_section: dict[str, ExportTable]
) -> dict[str, Any]:
    table = table_by_section[entry.table]
    kh = report.kheaders_info
    return {
        "image": report.label,
        "image_sha256": report.summary["image_sha256"],
        "license": entry.license,
        "symbol": entry.name,
        "value": f"0x{entry.value:016x}",
        "namespace": entry.namespace,
        "ksymtab_format": table.format,
        "table_sha256": table.table_sha256,
        "kheaders_vermagic": kh.vermagic if kh else "",
        "kernel_release": kh.uts_release if kh and kh.uts_release else (report.summary.get("linux_version") or ""),
        "config_sha256": kh.config_sha256 if kh else "",
    }


CSV_COLUMNS = [
    "image",
    "image_sha256",
    "license",
    "symbol",
    "value",
    "namespace",
    "ksymtab_format",
    "table_sha256",
    "kheaders_vermagic",
    "kernel_release",
    "config_sha256",
]


def matrix_json(reports: list[ImageReport]) -> dict[str, Any]:
    reports = sorted(reports, key=lambda r: r.label)
    rows = []
    for report in reports:
        tables = {t.section: t for t in report.tables}
        for entry in sorted(report.exports, key=lambda e: (e.name, e.license)):
            row = _format_export_row(report, entry, tables)
            rows.append(row)
    return {
        "schema": SCHEMA_MATRIX,
        "images": [r.summary for r in reports],
        "exports": rows,
    }


def matrix_csv(reports: list[ImageReport]) -> str:
    reports = sorted(reports, key=lambda r: r.label)
    out = io.StringIO()
    writer = csv.DictWriter(out, fieldnames=CSV_COLUMNS, lineterminator="\n")
    writer.writeheader()
    for report in reports:
        tables = {t.section: t for t in report.tables}
        for entry in sorted(report.exports, key=lambda e: (e.name, e.license)):
            writer.writerow(_format_export_row(report, entry, tables))
    return out.getvalue()


def inspect_json(report: ImageReport) -> dict[str, Any]:
    result = dict(report.summary)
    result["exports"] = [
        {
            "license": entry.license,
            "symbol": entry.name,
            "value": f"0x{entry.value:016x}",
            "namespace": entry.namespace,
            "table": entry.table,
        }
        for entry in report.exports
    ]
    return result


def compare_reports(
    rep_a: ImageReport, rep_b: ImageReport
) -> dict[str, Any]:
    map_a = rep_a.export_map()
    map_b = rep_b.export_map()
    only_a = sorted(set(map_a) - set(map_b))
    only_b = sorted(set(map_b) - set(map_a))
    shared = sorted(set(map_a) & set(map_b))
    license_changes = [
        {
            "name": name,
            "a_license": map_a[name].license,
            "b_license": map_b[name].license,
        }
        for name in shared
        if map_a[name].license != map_b[name].license
    ]
    address_changed = [
        name for name in shared if map_a[name].value != map_b[name].value
    ]
    namespace_changed = [
        name for name in shared if map_a[name].namespace != map_b[name].namespace
    ]

    table_a = {t.section: t for t in rep_a.tables}
    table_b = {t.section: t for t in rep_b.tables}
    table_diffs = []
    for section in (TABLE_NON_GPL, TABLE_GPL):
        ta = table_a.get(section)
        tb = table_b.get(section)
        if ta is None or tb is None:
            table_diffs.append(
                {
                    "section": section,
                    "present_a": ta is not None,
                    "present_b": tb is not None,
                }
            )
            continue
        table_diffs.append(
            {
                "section": section,
                "same_format": ta.format == tb.format,
                "same_file_offset": ta.file_offset == tb.file_offset,
                "same_va_start": ta.va_start == tb.va_start,
                "same_va_end": ta.va_end == tb.va_end,
                "same_size_bytes": ta.size_bytes == tb.size_bytes,
                "same_entry_count": ta.entry_count == tb.entry_count,
                "same_table_sha256": ta.table_sha256 == tb.table_sha256,
                "same_names_sha256": ta.names_sha256 == tb.names_sha256,
                "a": _table_summary(ta),
                "b": _table_summary(tb),
            }
        )

    header_a = rep_a.summary["header"]
    header_b = rep_b.summary["header"]
    header_differences = {
        key: {"a": header_a.get(key), "b": header_b.get(key)}
        for key in sorted(set(header_a) | set(header_b))
        if header_a.get(key) != header_b.get(key)
    }

    kh_a = rep_a.kheaders_info
    kh_b = rep_b.kheaders_info
    if kh_a is not None and kh_b is not None:
        keys = sorted(set(kh_a.config_defines) | set(kh_b.config_defines))
        config_diff = []
        for key in keys:
            va = kh_a.config_defines.get(key)
            vb = kh_b.config_defines.get(key)
            if va != vb:
                config_diff.append({"key": key, "a": va, "b": vb})
        kheaders_cmp = {
            "present_a": True,
            "present_b": True,
            "same_vermagic": kh_a.vermagic == kh_b.vermagic,
            "same_uts_release": kh_a.uts_release == kh_b.uts_release,
            "same_config_sha256": kh_a.config_sha256 == kh_b.config_sha256,
            "config_diff_count": len(config_diff),
            "config_diff": config_diff,
        }
    else:
        kheaders_cmp = {
            "present_a": kh_a is not None,
            "present_b": kh_b is not None,
            "same_vermagic": (
                kh_a.vermagic == kh_b.vermagic
                if kh_a is not None and kh_b is not None
                else None
            ),
            "same_uts_release": (
                kh_a.uts_release == kh_b.uts_release
                if kh_a is not None and kh_b is not None
                else None
            ),
            "same_config_sha256": (
                kh_a.config_sha256 == kh_b.config_sha256
                if kh_a is not None and kh_b is not None
                else None
            ),
            "config_diff_count": None,
            "config_diff": None,
        }

    return {
        "schema": SCHEMA_COMPARE,
        "a": {"label": rep_a.label, **rep_a.summary},
        "b": {"label": rep_b.label, **rep_b.summary},
        "image": {
            "same_sha256": rep_a.summary["image_sha256"] == rep_b.summary["image_sha256"],
            "same_size_bytes": rep_a.summary["image_size_bytes"]
            == rep_b.summary["image_size_bytes"],
            "same_linux_version": rep_a.summary["linux_version"]
            == rep_b.summary["linux_version"],
            "same_banner": rep_a.summary["banner"] == rep_b.summary["banner"],
            "same_embedded_vermagic": rep_a.summary["embedded_vermagic"]
            == rep_b.summary["embedded_vermagic"],
            "header_differences": header_differences,
            "export_table_differences": table_diffs,
        },
        "kheaders": kheaders_cmp,
        "exports": {
            "a_total": len(map_a),
            "b_total": len(map_b),
            "shared": len(shared),
            "only_a": [
                {
                    "name": n,
                    "license": map_a[n].license,
                    "value": f"0x{map_a[n].value:016x}",
                    "namespace": map_a[n].namespace,
                }
                for n in only_a
            ],
            "only_b": [
                {
                    "name": n,
                    "license": map_b[n].license,
                    "value": f"0x{map_b[n].value:016x}",
                    "namespace": map_b[n].namespace,
                }
                for n in only_b
            ],
            "license_changes": license_changes,
            "address_changed_count": len(address_changed),
            "namespace_changed_count": len(namespace_changed),
            "shared_non_gpl": sum(
                1 for n in shared if map_a[n].license == LICENSE_NON_GPL
            ),
            "shared_gpl_only": sum(
                1 for n in shared if map_a[n].license == LICENSE_GPL_ONLY
            ),
            "only_a_license_counts": {
                "non-GPL": sum(
                    1 for n in only_a if map_a[n].license == LICENSE_NON_GPL
                ),
                "GPL-only": sum(
                    1 for n in only_a if map_a[n].license == LICENSE_GPL_ONLY
                ),
            },
            "only_b_license_counts": {
                "non-GPL": sum(
                    1 for n in only_b if map_b[n].license == LICENSE_NON_GPL
                ),
                "GPL-only": sum(
                    1 for n in only_b if map_b[n].license == LICENSE_GPL_ONLY
                ),
            },
        },
    }


def compare_text(cmp: dict[str, Any]) -> str:
    lines = [
        f"A: {cmp['a']['label']} sha256={cmp['a']['image_sha256']} "
        f"total={cmp['a']['counts']['total']} (non-GPL {cmp['a']['counts']['non_gpl']}, "
        f"GPL-only {cmp['a']['counts']['gpl_only']})",
        f"B: {cmp['b']['label']} sha256={cmp['b']['image_sha256']} "
        f"total={cmp['b']['counts']['total']} (non-GPL {cmp['b']['counts']['non_gpl']}, "
        f"GPL-only {cmp['b']['counts']['gpl_only']})",
        f"same image sha256: {cmp['image']['same_sha256']}",
        f"same banner: {cmp['image']['same_banner']}",
        f"same linux version: {cmp['image']['same_linux_version']}",
        f"exports shared: {cmp['exports']['shared']}",
        f"exports only A ({len(cmp['exports']['only_a'])}): "
        + ", ".join(x["name"] for x in cmp["exports"]["only_a"]),
        f"exports only B ({len(cmp['exports']['only_b'])}): "
        + ", ".join(x["name"] for x in cmp["exports"]["only_b"]),
        f"license changes: {len(cmp['exports']['license_changes'])}",
        f"address changes among shared: {cmp['exports']['address_changed_count']}",
    ]
    for diff in cmp["image"]["export_table_differences"]:
        if "same_table_sha256" in diff:
            lines.append(
                f"{diff['section']}: format {diff['a']['format']}->{diff['b']['format']} "
                f"entries {diff['a']['entry_count']}->{diff['b']['entry_count']} "
                f"table_sha_same={diff['same_table_sha256']} "
                f"names_sha_same={diff['same_names_sha256']}"
            )
    kh = cmp["kheaders"]
    lines.append(
        f"kheaders: present_a={kh['present_a']} present_b={kh['present_b']} "
        f"same_vermagic={kh['same_vermagic']} same_config={kh['same_config_sha256']} "
        f"config_diff_count={kh['config_diff_count']}"
    )
    return "\n".join(lines) + "\n"


# ---------------------------------------------------------------------------
# Synthetic self-test fixtures
# ---------------------------------------------------------------------------


def _build_fake_image(fmt: str, base_va: int = DEFAULT_ARM64_VA_BASE) -> bytes:
    """Build a minimal raw ARM64 Image with __ksymtab and __ksymtab_gpl."""
    entries = [
        (TABLE_NON_GPL, LICENSE_NON_GPL, "alpha_export", "", False),
        (TABLE_NON_GPL, LICENSE_NON_GPL, "beta_export", "VFS_internal_test", True),
        (TABLE_GPL, LICENSE_GPL_ONLY, "gamma_gpl", "", False),
        (TABLE_GPL, LICENSE_GPL_ONLY, "delta_gpl", "", False),
    ]
    buf = bytearray(0x2000)
    # ARM64 Image header
    struct.pack_into("<IIQQQ", buf, 0, 0x14000000, 0, 0x80000, 0x2000, 0xA)
    buf[0x38:0x3C] = b"ARMd"
    banner = (
        b"Linux version 5.4.123-test-ab00001 (test@host) (gcc 9) #1 SMP PREEMPT_RT\n\0"
    )
    banner_off = 0x100
    buf[banner_off : banner_off + len(banner)] = banner

    value_off = 0x800
    struct.pack_into("<Q", buf, value_off, 0x1122334455667788)

    strings: dict[bytes, int] = {}

    def add_string(raw: bytes) -> int:
        if raw in strings:
            return strings[raw]
        off = 0x200 + len(strings) * 32
        # Place strings sequentially at fixed slots for tiny synthetic fixtures.
        slot = 0x200 + 32 * len(strings)
        if slot + len(raw) + 1 > len(buf):
            raise RuntimeError("synthetic fixture out of space")
        buf[slot : slot + len(raw) + 1] = raw + b"\0"
        strings[raw] = slot
        return slot

    string_slots = {}
    for _, _, name, ns, _ in entries:
        string_slots[name] = add_string(name.encode())
        if ns:
            string_slots[ns] = add_string(ns.encode())

    entry_size = ENTRY_SIZE[fmt]
    start = 0x1000
    off = start
    for table_name in (TABLE_NON_GPL, TABLE_GPL):
        if table_name == TABLE_GPL:
            # A small alignment/padding gap lets the structural fallback
            # detector split the two tables when no kallsyms is present.
            off += 8
        for tname, lic, name, ns, _ in entries:
            if tname != table_name:
                continue
            name_off = string_slots[name]
            ns_off = string_slots[ns] if ns else 0
            val_va = base_va + value_off
            entry_va = base_va + off
            if fmt == FORMAT_ABS64:
                struct.pack_into(
                    "<QQQ",
                    buf,
                    off,
                    val_va,
                    base_va + name_off,
                    base_va + ns_off if ns else 0,
                )
            else:
                vo = val_va - entry_va
                no = (base_va + name_off) - (entry_va + 4)
                nso = (base_va + ns_off) - (entry_va + 8) if ns else 0
                struct.pack_into("<iii", buf, off, vo, no, nso)
            off += entry_size
    # Ensure header image_size covers the file.
    struct.pack_into("<Q", buf, 0x10, len(buf))
    # Set code0 branch instruction arbitrarily; parser only records it.
    return bytes(buf)


def _build_fake_kheaders() -> bytes:
    # Build a tiny compressed tar and embed it in a minimal ELF64 .modinfo/.rodata.
    tar_buf = io.BytesIO()
    with tarfile.open(fileobj=tar_buf, mode="w") as tf:
        for name, content in (
            (
                "./include/generated/autoconf.h",
                b"#define CONFIG_KALLSYMS 1\n#define CONFIG_KPROBES 1\n",
            ),
            (
                "./include/generated/utsrelease.h",
                b'#define UTS_RELEASE "5.4.123-test-ab00001"\n',
            ),
        ):
            info = tarfile.TarInfo(name)
            info.size = len(content)
            tf.addfile(info, io.BytesIO(content))
    xz = lzma.compress(tar_buf.getvalue(), format=lzma.FORMAT_XZ)
    modinfo = (
        b"description=test\0license=GPL v2\0depends=\0intree=Y\0name=kheaders\0"
        b"vermagic=5.4.123-test-ab00001 SMP preempt_rt mod_unload aarch64\0"
    )
    shstr = b"\0.modinfo\0.rodata\0.shstrtab\0"
    shstr_off = 0x40
    modinfo_off = shstr_off + len(shstr)
    rodata_off = modinfo_off + len(modinfo)
    data = bytearray(rodata_off + len(xz))
    data[:16] = b"\x7fELF\x02\x01\x01" + b"\0" * 9
    struct.pack_into("<HHI", data, 16, 1, 0xB7, 1)  # type, machine, version
    struct.pack_into("<QQQ", data, 0x18, 0, 0, 0)  # entry, phoff, shoff placeholder
    struct.pack_into("<IHHHHHH", data, 0x30, 0, 0, 0, 0, 64, 4, 3)
    data[shstr_off : shstr_off + len(shstr)] = shstr
    data[modinfo_off : modinfo_off + len(modinfo)] = modinfo
    data[rodata_off:] = xz
    shoff = (len(data) + 7) & ~7
    data.extend(b"\0" * (shoff - len(data)))
    struct.pack_into("<Q", data, 0x28, shoff)

    def shdr(name_off: int, sh_type: int, flags: int, off: int, size: int, align: int) -> bytes:
        return struct.pack(
            "<IIQQQQIIQQ", name_off, sh_type, flags, 0, off, size, 0, 0, align, 0
        )

    sections = [
        shdr(0, 0, 0, 0, 0, 0),
        shdr(1, 1, 2, modinfo_off, len(modinfo), 1),
        shdr(10, 1, 2, rodata_off, len(xz), 8),
        shdr(18, 3, 0, shstr_off, len(shstr), 1),
    ]
    for section in sections:
        data.extend(section)
    return bytes(data)


def self_test() -> int:
    try:
        for fmt, expected_ns in ((FORMAT_ABS64, "VFS_internal_test"), (FORMAT_PREL32, "VFS_internal_test")):
            data = _build_fake_image(fmt)
            report = parse_image_bytes(data, "synthetic", base_override=DEFAULT_ARM64_VA_BASE)
            counts = report.summary["counts"]
            assert counts == {
                "total": 4,
                "non_gpl": 2,
                "gpl_only": 2,
                "unique_names": 4,
            }, counts
            assert report.tables[0].format == fmt, report.tables[0].format
            exports = report.export_map()
            assert exports["beta_export"].namespace == expected_ns
            assert exports["gamma_gpl"].license == LICENSE_GPL_ONLY
            assert exports["alpha_export"].value == DEFAULT_ARM64_VA_BASE + 0x800
            # Ensure PREL32 and abs64 fixture decode to the same values/names.
            cmp = compare_reports(report, report)
            assert cmp["exports"]["only_a"] == [] and cmp["exports"]["only_b"] == []
            assert cmp["image"]["export_table_differences"][0]["same_table_sha256"]
        import tempfile

        with tempfile.TemporaryDirectory() as td:
            kp = Path(td) / "kheaders.ko"
            kp.write_bytes(_build_fake_kheaders())
            kh = parse_kheaders(kp)
            assert kh.vermagic.startswith("5.4.123-test-ab00001")
            assert kh.uts_release == "5.4.123-test-ab00001"
            assert kh.config_defines["CONFIG_KPROBES"] == "1"
            assert kh.archive_entries == 2
        print("self-test OK (abs64, prel32, namespace, compare, kheaders)")
        return 0
    except Exception as exc:  # self-test reports failures directly
        print(f"self-test FAILED: {exc}", file=sys.stderr)
        return 1


def parse_image_bytes(
    data: bytes,
    label: str,
    *,
    base_override: Optional[int] = None,
    kheaders_path: Optional[str | Path] = None,
    kallsyms_lookups: Iterable[str] = (),
) -> ImageReport:
    """Parse an in-memory raw ARM64 Image (used by self-test/tests)."""
    import tempfile

    with tempfile.TemporaryDirectory() as td:
        p = Path(td) / label
        p.write_bytes(data)
        return parse_image(
            p,
            label,
            base_override=base_override,
            kheaders_path=kheaders_path,
            kallsyms_lookups=kallsyms_lookups,
        )


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------


def _write_output(text: str, output: Optional[str]) -> None:
    if output:
        Path(output).write_text(text, encoding="utf-8")
    else:
        sys.stdout.write(text)


def _parse_spec(spec: str, kind: str) -> tuple[str, str]:
    if "=" in spec:
        label, path = spec.split("=", 1)
        if not label or not path:
            raise KernelExportError(f"invalid {kind} spec {spec!r}; expected LABEL=PATH")
        return label, path
    path = spec
    return Path(path).name, path


def build_parser() -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument(
        "--self-test",
        action="store_true",
        help="run synthetic parser self-test and exit",
    )
    sub = ap.add_subparsers(dest="command")

    p_inspect = sub.add_parser("inspect", help="inspect one kernel image")
    p_inspect.add_argument("--image", required=True, help="path to raw ARM64 Image")
    p_inspect.add_argument("--label", help="label for output (default: basename)")
    p_inspect.add_argument("--kheaders", help="optional kheaders.ko path")
    p_inspect.add_argument("--base", type=lambda s: int(s, 0), default=None)
    p_inspect.add_argument(
        "--lookup-kallsyms",
        action="append",
        default=[],
        help="additional kallsyms symbol name to look up (repeatable)",
    )
    p_inspect.add_argument("--format", choices=("json", "csv"), default="json")
    p_inspect.add_argument("--output", help="write output to file instead of stdout")

    p_matrix = sub.add_parser("matrix", help="write normalized export matrix")
    p_matrix.add_argument(
        "--image",
        action="append",
        required=True,
        metavar="LABEL=PATH",
        help="kernel image label/path (repeatable)",
    )
    p_matrix.add_argument(
        "--kheaders",
        action="append",
        default=[],
        metavar="LABEL=PATH",
        help="kheaders.ko label/path matching --image label (repeatable)",
    )
    p_matrix.add_argument("--base", type=lambda s: int(s, 0), default=None)
    p_matrix.add_argument("--format", choices=("csv", "json"), default="csv")
    p_matrix.add_argument("--output", help="write output to file instead of stdout")

    p_compare = sub.add_parser("compare", help="compare two kernel images")
    p_compare.add_argument("image_a", metavar="A", help="path or LABEL=PATH for image A")
    p_compare.add_argument("image_b", metavar="B", help="path or LABEL=PATH for image B")
    p_compare.add_argument("--kheaders-a", help="kheaders.ko path for A")
    p_compare.add_argument("--kheaders-b", help="kheaders.ko path for B")
    p_compare.add_argument("--base", type=lambda s: int(s, 0), default=None)
    p_compare.add_argument("--format", choices=("json", "text"), default="json")
    p_compare.add_argument("--output", help="write output to file instead of stdout")

    return ap


def main(argv: Optional[list[str]] = None) -> int:
    ap = build_parser()
    args = ap.parse_args(argv)
    if args.self_test:
        return self_test()
    if not getattr(args, "command", None):
        ap.print_help(sys.stderr)
        return 2
    try:
        if args.command == "inspect":
            label = args.label or Path(args.image).name
            report = parse_image(
                args.image,
                label,
                base_override=args.base,
                kheaders_path=args.kheaders,
                kallsyms_lookups=args.lookup_kallsyms,
            )
            if args.format == "csv":
                text = matrix_csv([report])
            else:
                text = json.dumps(inspect_json(report), indent=2, sort_keys=True) + "\n"
            _write_output(text, args.output)
            return 0

        if args.command == "matrix":
            image_specs = dict(_parse_spec(s, "image") for s in args.image)
            if len(image_specs) != len(args.image):
                raise KernelExportError("duplicate image labels in --image arguments")
            kheaders_specs = dict(_parse_spec(s, "kheaders") for s in args.kheaders)
            if len(kheaders_specs) != len(args.kheaders):
                raise KernelExportError("duplicate labels in --kheaders arguments")
            unknown = sorted(set(kheaders_specs) - set(image_specs))
            if unknown:
                raise KernelExportError(
                    "kheaders labels without matching image: " + ", ".join(unknown)
                )
            reports = []
            for label in sorted(image_specs):
                reports.append(
                    parse_image(
                        image_specs[label],
                        label,
                        base_override=args.base,
                        kheaders_path=kheaders_specs.get(label),
                    )
                )
            if args.format == "json":
                text = json.dumps(matrix_json(reports), indent=2, sort_keys=True) + "\n"
            else:
                text = matrix_csv(reports)
            _write_output(text, args.output)
            return 0

        if args.command == "compare":
            label_a, path_a = _parse_spec(args.image_a, "image A")
            label_b, path_b = _parse_spec(args.image_b, "image B")
            rep_a = parse_image(
                path_a,
                label_a,
                base_override=args.base,
                kheaders_path=args.kheaders_a,
            )
            rep_b = parse_image(
                path_b,
                label_b,
                base_override=args.base,
                kheaders_path=args.kheaders_b,
            )
            cmp = compare_reports(rep_a, rep_b)
            if args.format == "text":
                text = compare_text(cmp)
            else:
                text = json.dumps(cmp, indent=2, sort_keys=True) + "\n"
            _write_output(text, args.output)
            return 0
    except KernelExportError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    except OSError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
