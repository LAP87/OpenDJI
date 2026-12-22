#!/usr/bin/env python3
"""Build and verify a minimal arm64 GPL v2 kernel module from kheaders.ko.

The script extracts the XZ-compressed tar archive embedded in kheaders.ko,
compiles a small fixture against the extracted real kernel headers with
clang --target=aarch64-linux-gnu, links it with ld.lld using the arm64 module
PLT placeholder sections, and verifies the result with llvm-readelf/readelf.

Dependencies (host-side, offline; no kernel source tree or device needed):
  - Python 3 (stdlib only: lzma, tarfile, struct, subprocess)
  - clang that accepts --target=aarch64-linux-gnu (tested: clang 23.1.7)
  - ld.lld (tested: LLD 23.1.7)
  - llvm-readelf (preferred) or GNU readelf

kheaders.ko provides headers, generated config/release headers and vermagic,
but no Module.symvers or .config. The default fixture calls no kernel symbol,
so a successful build has zero undefined symbols. For a custom --source with
kernel calls, supply --symvers (a Module.symvers-style list) or explicitly
pass --allow-undefined; symbol resolution also depends on the target vmlinux
export table (GPL-only exports need a GPL-compatible license).
"""

from __future__ import annotations

import argparse
import hashlib
import io
import lzma
import os
from pathlib import Path
import posixpath
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile
from typing import Dict, List, Optional, Tuple


ELF_MAGIC = b"\x7fELF"
XZ_MAGIC = b"\xfd7zXZ\x00"
ET_REL = 1
EM_AARCH64 = 183
SHT_PROGBITS = 1
SHT_SYMTAB = 2
SHT_STRTAB = 3
SHT_RELA = 4
SHT_NOBITS = 8
SHF_WRITE = 0x1
SHF_ALLOC = 0x2
SHF_EXECINSTR = 0x4

REQUIRED_SECTIONS = (".plt", ".init.plt", ".text.ftrace_trampoline")
THIS_MODULE_SECTION = ".gnu.linkonce.this_module"
THIS_MODULE_RELA = ".rela.gnu.linkonce.this_module"

DEFAULT_MODULE_NAME = "opendji_probe"
DEFAULT_FIXTURE_NAME = "minimal_module.c"

KEY_HEADERS = (
    "include/linux/module.h",
    "include/linux/init.h",
    "include/linux/vermagic.h",
    "include/linux/compiler.h",
    "include/linux/kconfig.h",
    "include/linux/build-salt.h",
    "include/generated/utsrelease.h",
    "include/generated/autoconf.h",
    "arch/arm64/include/asm/module.h",
)

MOD_INFO_WRAPPER = """\
#include <linux/build-salt.h>
#include <linux/module.h>
#include <linux/vermagic.h>
#include <linux/compiler.h>

BUILD_SALT;

MODULE_INFO(vermagic, VERMAGIC_STRING);
MODULE_INFO(name, KBUILD_MODNAME);

__visible struct module __this_module
__section(.gnu.linkonce.this_module) = {
	.name = KBUILD_MODNAME,
	.init = init_module,
#ifdef CONFIG_MODULE_UNLOAD
	.exit = cleanup_module,
#endif
	.arch = MODULE_ARCH_INIT,
};

MODULE_INFO(depends, "");
"""

LAYOUT_PROBE_SOURCE = """\
#include <linux/module.h>

char opendji_layout_sizeof_module[sizeof(struct module)];
char opendji_layout_alignof_module[__alignof__(struct module)];
char opendji_layout_offset_state[__builtin_offsetof(struct module, state) + 1];
char opendji_layout_offset_list[__builtin_offsetof(struct module, list) + 1];
char opendji_layout_offset_name[__builtin_offsetof(struct module, name) + 1];
char opendji_layout_offset_init[__builtin_offsetof(struct module, init) + 1];
char opendji_layout_offset_core_layout[__builtin_offsetof(struct module, core_layout) + 1];
char opendji_layout_offset_init_layout[__builtin_offsetof(struct module, init_layout) + 1];
char opendji_layout_offset_arch[__builtin_offsetof(struct module, arch) + 1];
char opendji_layout_offset_exit[__builtin_offsetof(struct module, exit) + 1];
"""

MODULE_LDS = """\
SECTIONS {
	.plt (NOLOAD) : { BYTE(0) }
	.init.plt (NOLOAD) : { BYTE(0) }
	.text.ftrace_trampoline (NOLOAD) : { BYTE(0) }
}
"""

GPL_COMPATIBLE_LICENSES = {
    "GPL",
    "GPL v2",
    "GPL and additional rights",
    "Dual BSD/GPL",
    "Dual MIT/GPL",
    "Dual MPL/GPL",
}


class BuildError(RuntimeError):
    """A user-facing build or verification failure."""


class Section:
    def __init__(self, index: int, sh_name: int, sh_type: int, sh_flags: int,
                 sh_addr: int, sh_offset: int, sh_size: int, sh_link: int,
                 sh_info: int, sh_addralign: int, sh_entsize: int,
                 name: str = "") -> None:
        self.index = index
        self.sh_name = sh_name
        self.sh_type = sh_type
        self.sh_flags = sh_flags
        self.sh_addr = sh_addr
        self.sh_offset = sh_offset
        self.sh_size = sh_size
        self.sh_link = sh_link
        self.sh_info = sh_info
        self.sh_addralign = sh_addralign
        self.sh_entsize = sh_entsize
        self.name = name


class Symbol:
    def __init__(self, index: int, name: str, value: int, size: int,
                 info: int, other: int, shndx: int) -> None:
        self.index = index
        self.name = name
        self.value = value
        self.size = size
        self.info = info
        self.other = other
        self.shndx = shndx

    @property
    def bind(self) -> int:
        return self.info >> 4

    @property
    def sym_type(self) -> int:
        return self.info & 0xF


class Relocation:
    def __init__(self, offset: int, r_type: int, symbol_index: int,
                 symbol_name: str, addend: int) -> None:
        self.offset = offset
        self.type = r_type
        self.symbol_index = symbol_index
        self.symbol_name = symbol_name
        self.addend = addend


class ELFFile:
    """Minimal little-endian ELF64 reader for relocatable arm64 objects."""

    def __init__(self, path: Path) -> None:
        self.path = Path(path)
        self.data = self.path.read_bytes()
        if len(self.data) < 64:
            raise BuildError(f"{self.path}: file is too small to be an ELF64 object")
        if self.data[:4] != ELF_MAGIC:
            raise BuildError(f"{self.path}: missing ELF magic")
        if self.data[4] != 2:
            raise BuildError(f"{self.path}: expected ELF64 (class 2)")
        if self.data[5] != 1:
            raise BuildError(f"{self.path}: expected little-endian ELF")
        fields = struct.unpack_from("<HHIQQQIHHHHHH", self.data, 16)
        (self.e_type, self.e_machine, self.e_version, self.e_entry,
         self.e_phoff, self.e_shoff, self.e_flags, self.e_ehsize,
         self.e_phentsize, self.e_phnum, self.e_shentsize,
         self.e_shnum, self.e_shstrndx) = fields
        if self.e_shentsize < 64:
            raise BuildError(f"{self.path}: unsupported section header size {self.e_shentsize}")
        self.sections: List[Section] = []
        if self.e_shoff == 0 or self.e_shnum == 0:
            raise BuildError(f"{self.path}: no section headers")
        if self.e_shoff + self.e_shnum * self.e_shentsize > len(self.data):
            raise BuildError(f"{self.path}: section header table extends past end of file")
        raw_headers = []
        for index in range(self.e_shnum):
            off = self.e_shoff + index * self.e_shentsize
            raw_headers.append(struct.unpack_from("<IIQQQQIIQQ", self.data, off))
        if not (0 <= self.e_shstrndx < len(raw_headers)):
            raise BuildError(f"{self.path}: invalid section name string table index")
        shstr = raw_headers[self.e_shstrndx]
        shstr_data = self._raw_section_data(shstr, "shstrtab")
        for index, raw in enumerate(raw_headers):
            (sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size,
             sh_link, sh_info, sh_addralign, sh_entsize) = raw
            name = _cstring(shstr_data, sh_name) if sh_name < len(shstr_data) else ""
            self.sections.append(Section(
                index, sh_name, sh_type, sh_flags, sh_addr, sh_offset,
                sh_size, sh_link, sh_info, sh_addralign, sh_entsize, name))
        self.sections_by_name = {s.name: s for s in self.sections if s.name}
        self.symbols: List[Symbol] = []
        self.symbols_by_name: Dict[str, List[Symbol]] = {}
        self._parse_symbols()
        self.relocations: Dict[str, List[Relocation]] = {}
        self._parse_relocations()

    def _raw_section_data(self, header: Tuple[int, ...], label: str) -> bytes:
        sh_type = header[1]
        sh_offset = header[4]
        sh_size = header[5]
        if sh_type == SHT_NOBITS:
            return b""
        if sh_offset + sh_size > len(self.data):
            raise BuildError(f"{self.path}: section {label} extends past end of file")
        return self.data[sh_offset:sh_offset + sh_size]

    def section_data(self, name: str) -> bytes:
        section = self.find_section(name)
        return self._section_data(section)

    def _section_data(self, section: Section) -> bytes:
        if section.sh_type == SHT_NOBITS:
            return b""
        if section.sh_offset + section.sh_size > len(self.data):
            raise BuildError(
                f"{self.path}: section {section.name or section.index} extends past end of file")
        return self.data[section.sh_offset:section.sh_offset + section.sh_size]

    def find_section(self, name: str) -> Section:
        section = self.sections_by_name.get(name)
        if section is None:
            raise BuildError(f"{self.path}: missing section {name}")
        return section

    def _parse_symbols(self) -> None:
        symtab = next((s for s in self.sections if s.sh_type == SHT_SYMTAB), None)
        if symtab is None:
            return
        if not (0 <= symtab.sh_link < len(self.sections)):
            raise BuildError(f"{self.path}: invalid symbol string table index")
        strtab = self.sections[symtab.sh_link]
        str_data = self._section_data(strtab)
        sym_data = self._section_data(symtab)
        entsize = symtab.sh_entsize or 24
        if entsize < 24:
            raise BuildError(f"{self.path}: invalid symbol entry size {entsize}")
        for index, off in enumerate(range(0, len(sym_data), entsize)):
            if off + 24 > len(sym_data):
                break
            st_name, st_info, st_other, st_shndx, st_value, st_size = \
                struct.unpack_from("<IBBHQQ", sym_data, off)
            name = _cstring(str_data, st_name) if st_name < len(str_data) else ""
            symbol = Symbol(index, name, st_value, st_size, st_info, st_other, st_shndx)
            self.symbols.append(symbol)
            if name:
                self.symbols_by_name.setdefault(name, []).append(symbol)

    def _parse_relocations(self) -> None:
        for section in self.sections:
            if section.sh_type != SHT_RELA:
                continue
            data = self._section_data(section)
            entsize = section.sh_entsize or 24
            if entsize < 24:
                raise BuildError(f"{self.path}: invalid RELA entry size {entsize}")
            entries: List[Relocation] = []
            for off in range(0, len(data), entsize):
                if off + 24 > len(data):
                    break
                r_offset, r_info, r_addend = struct.unpack_from("<QQq", data, off)
                sym_index = r_info >> 32
                r_type = r_info & 0xFFFFFFFF
                name = ""
                if sym_index < len(self.symbols):
                    name = self.symbols[sym_index].name
                entries.append(Relocation(r_offset, r_type, sym_index, name, r_addend))
            self.relocations[section.name] = entries


def _cstring(data: bytes, offset: int) -> str:
    if offset < 0 or offset >= len(data):
        return ""
    end = data.find(b"\0", offset)
    if end < 0:
        end = len(data)
    return data[offset:end].decode("utf-8", "replace")


def _run(cmd: List[str], cwd: Optional[Path] = None) -> subprocess.CompletedProcess:
    env = dict(os.environ)
    env["LC_ALL"] = "C"
    env["LANG"] = "C"
    return subprocess.run(
        cmd,
        cwd=str(cwd) if cwd is not None else None,
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        check=False,
    )


def _run_checked(cmd: List[str], what: str, cwd: Optional[Path] = None) -> str:
    result = _run(cmd, cwd=cwd)
    if result.returncode != 0:
        detail = (result.stderr or result.stdout).strip()
        raise BuildError(f"{what} failed (exit {result.returncode}): {' '.join(cmd)}\n{detail}")
    return result.stdout


def resolve_tool(explicit: Optional[str], env_name: Optional[str],
                 candidates: Tuple[str, ...], label: str) -> str:
    if explicit:
        found = shutil.which(explicit)
        if not found and Path(explicit).is_file():
            found = str(Path(explicit).resolve())
        if not found:
            raise BuildError(f"{label} not found: {explicit}")
        return found
    if env_name:
        value = os.environ.get(env_name)
        if value:
            found = shutil.which(value) or value
            if not Path(found).exists():
                raise BuildError(f"{label} from ${env_name} not found: {value}")
            return found
    for candidate in candidates:
        found = shutil.which(candidate)
        if found:
            return found
    raise BuildError(f"required {label} not found (tried: {', '.join(candidates)})")


def clang_resource_include(clang: str) -> Path:
    result = _run([clang, "-print-resource-dir"])
    if result.returncode == 0:
        candidate = Path(result.stdout.strip()) / "include"
        if (candidate / "stdarg.h").is_file():
            return candidate
    result = _run([clang, "-print-file-name=include"])
    if result.returncode == 0:
        candidate = Path(result.stdout.strip())
        if (candidate / "stdarg.h").is_file():
            return candidate
    raise BuildError(f"could not locate clang builtin include directory via {clang}")


def parse_modinfo(data: bytes) -> Tuple[Dict[str, str], List[str]]:
    parsed: Dict[str, str] = {}
    raw: List[str] = []
    for chunk in data.split(b"\0"):
        if not chunk:
            continue
        text = chunk.decode("utf-8", "replace")
        raw.append(text)
        if "=" in text:
            key, value = text.split("=", 1)
            parsed[key] = value
    return parsed, raw


def extract_kheaders_archive(kheaders_path: Path, dest_dir: Path) -> Dict[str, object]:
    """Extract the XZ tar archive embedded in kheaders.ko into dest_dir."""
    kheaders_path = Path(kheaders_path)
    if not kheaders_path.is_file():
        raise BuildError(f"kheaders.ko not found: {kheaders_path}")
    elf = ELFFile(kheaders_path)
    data = elf.data
    xz_offset = data.find(XZ_MAGIC)
    if xz_offset < 0:
        raise BuildError(
            f"{kheaders_path}: XZ magic {XZ_MAGIC!r} not found in kheaders.ko")
    container: Optional[Section] = None
    for section in elf.sections:
        if section.sh_type == SHT_NOBITS or section.sh_size == 0:
            continue
        if section.sh_offset <= xz_offset < section.sh_offset + section.sh_size:
            container = section
            break
    end = container.sh_offset + container.sh_size if container else len(data)
    if end <= xz_offset:
        end = len(data)
    blob = data[xz_offset:end]
    decompressor = lzma.LZMADecompressor(format=lzma.FORMAT_XZ)
    try:
        uncompressed = decompressor.decompress(blob)
    except lzma.LZMAError as exc:
        raise BuildError(
            f"{kheaders_path}: XZ archive at file offset {xz_offset:#x} failed "
            f"to decompress: {exc}") from exc
    if not decompressor.eof:
        raise BuildError(
            f"{kheaders_path}: truncated XZ archive at file offset {xz_offset:#x}")
    consumed = len(blob) - len(decompressor.unused_data)
    trailing = len(blob) - consumed

    dest_dir = Path(dest_dir)
    dest_dir.mkdir(parents=True, exist_ok=True)
    dest_resolved = dest_dir.resolve()
    extracted_files = 0
    directories = 0
    skipped: List[Tuple[str, str]] = []
    entry_count = 0
    with tarfile.open(fileobj=io.BytesIO(uncompressed), mode="r:") as tf:
        members = tf.getmembers()
        entry_count = len(members)
        for member in members:
            rel = posixpath.normpath(member.name)
            if rel in (".", ""):
                continue
            if rel.startswith("/") or rel == ".." or rel.startswith("../"):
                skipped.append((member.name, "path escapes archive root"))
                continue
            target = dest_dir.joinpath(*rel.split("/"))
            if member.isdir():
                target.mkdir(parents=True, exist_ok=True)
                directories += 1
            elif member.isfile():
                try:
                    parent_real = target.parent.resolve()
                    if os.path.commonpath([str(dest_resolved), str(parent_real)]) != str(dest_resolved):
                        skipped.append((member.name, "path escapes archive root"))
                        continue
                    target.parent.mkdir(parents=True, exist_ok=True)
                    src = tf.extractfile(member)
                    if src is None:
                        skipped.append((member.name, "no file data"))
                        continue
                    target.write_bytes(src.read())
                    os.chmod(target, 0o644)
                    extracted_files += 1
                except (OSError, ValueError) as exc:
                    skipped.append((member.name, f"extract error: {exc}"))
            elif member.issym():
                link = member.linkname
                if posixpath.isabs(link):
                    skipped.append((member.name, f"absolute symlink -> {link}"))
                    continue
                resolved = posixpath.normpath(posixpath.join(posixpath.dirname(rel), link))
                if resolved == ".." or resolved.startswith("../") or resolved.startswith("/"):
                    skipped.append((member.name, f"escaping symlink -> {link}"))
                    continue
                try:
                    parent_real = target.parent.resolve()
                    if os.path.commonpath([str(dest_resolved), str(parent_real)]) != str(dest_resolved):
                        skipped.append((member.name, "symlink path escapes archive root"))
                        continue
                    target.parent.mkdir(parents=True, exist_ok=True)
                    if not target.exists() and not target.is_symlink():
                        os.symlink(link, target)
                except (OSError, ValueError) as exc:
                    skipped.append((member.name, f"symlink error: {exc}"))
            else:
                skipped.append((member.name, f"unsupported tar entry type {member.type!r}"))

    for rel in KEY_HEADERS:
        if not (dest_dir / rel).is_file():
            raise BuildError(
                f"{kheaders_path}: extracted archive is missing required header {rel}")
    module_h = (dest_dir / "include/linux/module.h").read_text(errors="replace")
    if "struct module {" not in module_h:
        raise BuildError(
            f"{kheaders_path}: extracted include/linux/module.h does not define struct module")
    return {
        "elf": elf,
        "xz_offset": xz_offset,
        "container_section": container.name if container else "<file>",
        "container_size": end - xz_offset,
        "xz_size": consumed,
        "trailing_bytes": trailing,
        "uncompressed_size": len(uncompressed),
        "entry_count": entry_count,
        "extracted_files": extracted_files,
        "directories": directories,
        "skipped": skipped,
        "dest": dest_dir,
    }


def target_facts(kheaders_path: Path) -> Dict[str, object]:
    elf = ELFFile(kheaders_path)
    if elf.e_type != ET_REL:
        raise BuildError(f"{kheaders_path}: expected relocatable ELF (ET_REL), got {elf.e_type}")
    if elf.e_machine != EM_AARCH64:
        raise BuildError(
            f"{kheaders_path}: expected EM_AARCH64 ({EM_AARCH64}), got {elf.e_machine}")
    modinfo_section = elf.find_section(".modinfo")
    modinfo, modinfo_raw = parse_modinfo(elf._section_data(modinfo_section))
    if "vermagic" not in modinfo:
        raise BuildError(f"{kheaders_path}: .modinfo has no vermagic entry")
    this_module = elf.find_section(THIS_MODULE_SECTION)
    this_module_data = elf._section_data(this_module)
    name = modinfo.get("name")
    name_offset: Optional[int] = None
    if name:
        needle = name.encode() + b"\0"
        pos = this_module_data.find(needle)
        if pos >= 0:
            name_offset = pos
    if name_offset is None:
        raise BuildError(
            f"{kheaders_path}: cannot locate module name {name!r} in {THIS_MODULE_SECTION}")
    relocs = elf.relocations.get(THIS_MODULE_RELA)
    if relocs is None:
        relocs = []
    init_offsets = [r.offset for r in relocs if r.symbol_name == "init_module"]
    exit_offsets = [r.offset for r in relocs if r.symbol_name == "cleanup_module"]
    if not init_offsets or not exit_offsets:
        raise BuildError(
            f"{kheaders_path}: {THIS_MODULE_RELA} lacks init_module/cleanup_module relocations")
    return {
        "elf": elf,
        "modinfo": modinfo,
        "modinfo_raw": modinfo_raw,
        "this_module_size": this_module.sh_size,
        "this_module_align": this_module.sh_addralign,
        "name_offset": name_offset,
        "init_offset": init_offsets[0],
        "exit_offset": exit_offsets[0],
        "relocations": relocs,
    }


def compiler_flags(clang: str, headers_root: Path, module_name: str) -> List[str]:
    resource_include = clang_resource_include(clang)
    include_dirs = (
        headers_root / "arch/arm64/include",
        headers_root / "arch/arm64/include/generated",
        headers_root / "include",
        headers_root / "arch/arm64/include/uapi",
        headers_root / "arch/arm64/include/generated/uapi",
        headers_root / "include/uapi",
        headers_root / "include/generated/uapi",
    )
    flags = [
        "--target=aarch64-linux-gnu",
        "-nostdinc",
        "-isystem", str(resource_include),
        "-D__KERNEL__",
        "-DMODULE",
        f'-DKBUILD_MODNAME="{module_name}"',
        f'-DKBUILD_BASENAME="{module_name}"',
        "-include", str(headers_root / "include/linux/kconfig.h"),
    ]
    for directory in include_dirs:
        flags.extend(["-I", str(directory)])
    flags.extend([
        "-std=gnu89",
        "-O2",
        "-fno-strict-aliasing",
        "-fno-common",
        "-fno-builtin",
        "-fshort-wchar",
        "-fno-PIE",
        "-fno-pic",
        "-mgeneral-regs-only",
        "-ffixed-x18",
        "-mstrict-align",
        "-mcmodel=small",
        "-mno-outline-atomics",
        "-fstack-protector-strong",
        "-fno-asynchronous-unwind-tables",
        "-fno-unwind-tables",
        "-fno-addrsig",
        "-Wno-pointer-sign",
    ])
    return flags


def compile_object(clang: str, flags: List[str], source: Path, output: Path) -> str:
    result = _run([clang, *flags, "-c", str(source), "-o", str(output)])
    if result.returncode != 0:
        detail = (result.stderr or result.stdout).strip()
        raise BuildError(
            f"clang failed for {source} (exit {result.returncode}):\n"
            f"clang {' '.join(flags + ['-c', str(source), '-o', str(output)])}\n{detail}")
    return result.stderr.strip()


def read_layout(layout_object: Path) -> Dict[str, int]:
    elf = ELFFile(layout_object)
    symbols = {s.name: s for s in elf.symbols if s.name}
    names = {
        "sizeof": "opendji_layout_sizeof_module",
        "alignof": "opendji_layout_alignof_module",
        "state": "opendji_layout_offset_state",
        "list": "opendji_layout_offset_list",
        "name": "opendji_layout_offset_name",
        "init": "opendji_layout_offset_init",
        "core_layout": "opendji_layout_offset_core_layout",
        "init_layout": "opendji_layout_offset_init_layout",
        "arch": "opendji_layout_offset_arch",
        "exit": "opendji_layout_offset_exit",
    }
    layout: Dict[str, int] = {}
    for key, symbol_name in names.items():
        symbol = symbols.get(symbol_name)
        if symbol is None:
            raise BuildError(f"layout probe object lacks symbol {symbol_name}")
        if symbol.size < 1:
            raise BuildError(f"layout probe symbol {symbol_name} has zero size")
        if key in ("sizeof", "alignof"):
            layout[key] = symbol.size
        else:
            layout[key] = symbol.size - 1
    return layout


def normalize_required_sections(ko_path: Path) -> None:
    """Match arm64 stock .ko metadata for linker-script PLT placeholder sections.

    ld.lld emits the NOLOAD placeholders as NOBITS/alloc with alignment 16 for
    .plt; stock target modules use NOBITS, SHF_ALLOC|SHF_WRITE, size 1,
    alignment 1 for all three sections. Section headers are rewritten in place.
    """
    data = bytearray(Path(ko_path).read_bytes())
    if len(data) < 64 or data[:4] != ELF_MAGIC:
        raise BuildError(f"{ko_path}: not an ELF file")
    e_shoff = struct.unpack_from("<Q", data, 40)[0]
    e_shentsize = struct.unpack_from("<H", data, 58)[0]
    e_shnum = struct.unpack_from("<H", data, 60)[0]
    e_shstrndx = struct.unpack_from("<H", data, 62)[0]
    if e_shentsize < 64 or e_shoff + e_shnum * e_shentsize > len(data):
        raise BuildError(f"{ko_path}: invalid ELF section table")
    headers = []
    for index in range(e_shnum):
        off = e_shoff + index * e_shentsize
        headers.append(struct.unpack_from("<IIQQQQIIQQ", data, off))
    shstr = headers[e_shstrndx]
    shstr_data = data[shstr[4]:shstr[4] + shstr[5]]
    found = set()
    for index, raw in enumerate(headers):
        name = _cstring(bytes(shstr_data), raw[0])
        if name in REQUIRED_SECTIONS:
            found.add(name)
            off = e_shoff + index * e_shentsize
            struct.pack_into(
                "<IIQQQQIIQQ", data, off,
                raw[0], SHT_NOBITS, SHF_ALLOC | SHF_WRITE, raw[3],
                raw[4], 1, raw[6], raw[7], 1, raw[9])
    missing = set(REQUIRED_SECTIONS) - found
    if missing:
        raise BuildError(f"{ko_path}: linked module lacks sections {sorted(missing)}")
    Path(ko_path).write_bytes(bytes(data))


def parse_symvers(path: Path) -> Dict[str, str]:
    exports: Dict[str, str] = {}
    if not path.is_file():
        raise BuildError(f"symvers file not found: {path}")
    for line in path.read_text(errors="replace").splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        fields = line.split()
        if len(fields) < 4:
            continue
        symbol = fields[1]
        export_type = fields[-1] if fields[-1].startswith("EXPORT_SYMBOL") else fields[3]
        exports[symbol] = export_type
    return exports


def verify_with_readelf(readelf: str, ko_path: Path, module_layout: Dict[str, int],
                        module_name: str, expected_vermagic: str,
                        init_offset: int, exit_offset: int,
                        expected_undefined: List[str]) -> Dict[str, object]:
    version_lines = [
        line.strip() for line in
        _run_checked([readelf, "--version"], "readelf --version").splitlines()
        if line.strip()
    ]
    version = " ".join(version_lines[:2]) if version_lines else "unknown"

    header = _run_checked([readelf, "-h", str(ko_path)], "readelf -h")
    if not re.search(r"^\s*Type:\s+REL\b", header, re.M):
        raise BuildError(f"readelf header does not report Type: REL:\n{header}")
    if not re.search(r"^\s*Machine:\s+AArch64\b", header, re.M):
        raise BuildError(f"readelf header does not report Machine: AArch64:\n{header}")

    section_text = _run_checked([readelf, "-S", "-W", str(ko_path)], "readelf -S")
    sections = parse_readelf_sections(section_text)
    for name in (*REQUIRED_SECTIONS, THIS_MODULE_SECTION, ".modinfo"):
        if name not in sections:
            raise BuildError(f"readelf -S: missing section {name}")
    this_module = sections[THIS_MODULE_SECTION]
    if this_module["size"] != module_layout["sizeof"]:
        raise BuildError(
            f"readelf -S: {THIS_MODULE_SECTION} size {this_module['size']:#x} "
            f"!= struct module size {module_layout['sizeof']:#x}")
    if this_module["align"] != module_layout["alignof"]:
        raise BuildError(
            f"readelf -S: {THIS_MODULE_SECTION} align {this_module['align']} "
            f"!= struct module align {module_layout['alignof']}")
    if this_module["flags"] != "WA":
        raise BuildError(f"readelf -S: {THIS_MODULE_SECTION} flags {this_module['flags']!r} != 'WA'")
    for name in REQUIRED_SECTIONS:
        section = sections[name]
        if section["type"] != "NOBITS" or section["size"] != 1 or section["align"] != 1 \
                or section["flags"] != "WA":
            raise BuildError(
                f"readelf -S: {name} has type={section['type']} size={section['size']} "
                f"align={section['align']} flags={section['flags']!r}; expected "
                "NOBITS size=1 align=1 flags='WA'")

    relocation_text = _run_checked([readelf, "-r", str(ko_path)], "readelf -r")
    relocations = parse_readelf_relocations(relocation_text)
    found_init = any(off == init_offset and sym == "init_module"
                     for off, _typ, sym in relocations)
    found_exit = any(off == exit_offset and sym == "cleanup_module"
                     for off, _typ, sym in relocations)
    if not found_init or not found_exit:
        raise BuildError(
            f"readelf -r: missing expected {THIS_MODULE_SECTION} relocations "
            f"init@{init_offset:#x}->init_module / exit@{exit_offset:#x}->cleanup_module:\n"
            f"{relocation_text}")

    modinfo_text = _run_checked([readelf, "-p", ".modinfo", str(ko_path)], "readelf -p .modinfo")
    for needle in (f"vermagic={expected_vermagic}", f"name={module_name}", "license="):
        if needle not in modinfo_text:
            raise BuildError(
                f"readelf -p .modinfo: missing {needle!r}:\n{modinfo_text}")

    symbols_text = _run_checked([readelf, "-s", "-W", str(ko_path)], "readelf -s")
    symbols = parse_readelf_symbols(symbols_text)
    this_module_symbols = [
        s for s in symbols if s["name"] == "__this_module"
        and s["type"] == "OBJECT" and s["size"] == module_layout["sizeof"]
    ]
    if not this_module_symbols:
        raise BuildError(
            f"readelf -s: missing defined __this_module OBJECT of size "
            f"{module_layout['sizeof']}:\n{symbols_text}")
    undefined = sorted({s["name"] for s in symbols if s["ndx"] == "UND" and s["name"]})
    expected = sorted(set(expected_undefined))
    if undefined != expected:
        raise BuildError(
            f"readelf -s: undefined symbols {undefined} do not match internal "
            f"symbol table view {expected}")

    return {
        "tool": readelf,
        "version": version,
        "sections": sections,
        "relocations": relocations,
        "symbols": symbols,
    }


def parse_readelf_sections(text: str) -> Dict[str, Dict[str, object]]:
    sections: Dict[str, Dict[str, object]] = {}
    for line in text.splitlines():
        match = re.match(r"^\s*\[\s*(\d+)\]\s+(.*)$", line)
        if not match:
            continue
        tokens = match.group(2).split()
        if len(tokens) >= 10:
            name, typ, addr, off, size, es, flags, lk, inf, align = tokens[:10]
        elif len(tokens) == 9:
            name, typ, addr, off, size, es, lk, inf, align = tokens
            flags = ""
        else:
            continue
        try:
            sections[name] = {
                "type": typ,
                "address": int(addr, 16),
                "offset": int(off, 16),
                "size": int(size, 16),
                "flags": flags,
                "align": int(align, 10),
            }
        except ValueError:
            continue
    return sections


def parse_readelf_relocations(text: str) -> List[Tuple[int, str, str]]:
    result: List[Tuple[int, str, str]] = []
    for line in text.splitlines():
        tokens = line.split()
        if len(tokens) < 5:
            continue
        if not re.fullmatch(r"[0-9a-fA-F]+", tokens[0]):
            continue
        if not tokens[2].startswith("R_AARCH64"):
            continue
        try:
            offset = int(tokens[0], 16)
        except ValueError:
            continue
        result.append((offset, tokens[2], tokens[4]))
    return result


def parse_readelf_symbols(text: str) -> List[Dict[str, object]]:
    symbols: List[Dict[str, object]] = []
    pattern = re.compile(
        r"^\s*(\d+):\s+([0-9a-fA-F]+)\s+(\d+)\s+(\S+)\s+(\S+)\s+(\S+)\s+(\S+)\s*(.*?)\s*$")
    for line in text.splitlines():
        match = pattern.match(line)
        if not match:
            continue
        symbols.append({
            "index": int(match.group(1)),
            "value": int(match.group(2), 16),
            "size": int(match.group(3)),
            "type": match.group(4),
            "bind": match.group(5),
            "vis": match.group(6),
            "ndx": match.group(7),
            "name": match.group(8).strip(),
        })
    return symbols


def build_and_verify(args: argparse.Namespace) -> Dict[str, object]:
    kheaders_path = Path(args.kheaders).expanduser().resolve()
    if not kheaders_path.is_file():
        raise BuildError(f"kheaders.ko not found: {kheaders_path}")
    module_name = args.module_name
    if not re.fullmatch(r"[A-Za-z0-9_]+", module_name):
        raise BuildError(f"invalid module name {module_name!r}; use letters, digits, underscores")

    clang = resolve_tool(args.clang, "CC", ("clang",), "clang")
    ld = resolve_tool(args.ld, "LD", ("ld.lld",), "ld.lld")
    readelf = resolve_tool(args.readelf, "READELF", ("llvm-readelf", "readelf"), "readelf")
    clang_version = _run_checked([clang, "--version"], "clang --version").splitlines()[0]
    ld_version = _run_checked([ld, "--version"], "ld.lld --version").splitlines()[0]

    target = target_facts(kheaders_path)
    target_modinfo = target["modinfo"]
    target_vermagic = target_modinfo["vermagic"]
    if args.vermagic is not None and args.vermagic != target_vermagic:
        raise BuildError(
            f"vermagic mismatch: --vermagic {args.vermagic!r} does not match "
            f"{kheaders_path} .modinfo vermagic {target_vermagic!r}")
    expected_vermagic = args.vermagic if args.vermagic is not None else target_vermagic

    source = Path(args.source).expanduser().resolve() if args.source else \
        Path(__file__).resolve().with_name(DEFAULT_FIXTURE_NAME)
    if not source.is_file():
        raise BuildError(f"module source not found: {source}")
    is_default_fixture = args.source is None

    if args.out:
        out_path = Path(args.out).expanduser()
        if not out_path.is_absolute():
            out_path = Path.cwd() / out_path
        out_path = out_path.resolve()
    else:
        out_path = (Path.cwd() / "build" / f"{module_name}.ko").resolve()
    out_path.parent.mkdir(parents=True, exist_ok=True)

    temp_context = None
    if args.work_dir:
        work_dir = Path(args.work_dir).expanduser().resolve()
        work_dir.mkdir(parents=True, exist_ok=True)
        cleanup = None
    else:
        temp_context = tempfile.TemporaryDirectory(prefix="opendji-kheaders-")
        work_dir = Path(temp_context.name)
        cleanup = temp_context

    try:
        headers_root = work_dir / "headers"
        extraction = extract_kheaders_archive(kheaders_path, headers_root)
        header_hashes = {}
        for rel in KEY_HEADERS:
            header_hashes[rel] = hashlib.sha256((headers_root / rel).read_bytes()).hexdigest()

        flags = compiler_flags(clang, headers_root, module_name)

        layout_source = work_dir / "layout_probe.c"
        layout_object = work_dir / "layout_probe.o"
        layout_source.write_text(LAYOUT_PROBE_SOURCE)
        layout_stderr = compile_object(clang, flags, layout_source, layout_object)
        layout = read_layout(layout_object)

        expected_size = int(target["this_module_size"])
        expected_name_offset = int(target["name_offset"])
        expected_init_offset = int(target["init_offset"])
        expected_exit_offset = int(target["exit_offset"])
        if layout["sizeof"] != expected_size:
            raise BuildError(
                f"struct module sizeof mismatch: headers/compiler={layout['sizeof']:#x}, "
                f"target kheaders {THIS_MODULE_SECTION} size={expected_size:#x}")
        if layout["name"] != expected_name_offset:
            raise BuildError(
                f"struct module name offset mismatch: headers/compiler={layout['name']:#x}, "
                f"target kheaders name offset={expected_name_offset:#x}")
        if layout["init"] != expected_init_offset:
            raise BuildError(
                f"struct module init offset mismatch: headers/compiler={layout['init']:#x}, "
                f"target kheaders init reloc offset={expected_init_offset:#x}")
        if layout["exit"] != expected_exit_offset:
            raise BuildError(
                f"struct module exit offset mismatch: headers/compiler={layout['exit']:#x}, "
                f"target kheaders exit reloc offset={expected_exit_offset:#x}")

        wrapper_source = work_dir / f"{module_name}.mod.c"
        wrapper_source.write_text(MOD_INFO_WRAPPER)
        lds_path = work_dir / "arm64_module.lds"
        lds_path.write_text(MODULE_LDS)

        source_object = work_dir / f"{module_name}.o"
        wrapper_object = work_dir / f"{module_name}.mod.o"
        compile_stderr = []
        err = compile_object(clang, flags, source, source_object)
        if err:
            compile_stderr.append(err)
        err = compile_object(clang, flags, wrapper_source, wrapper_object)
        if err:
            compile_stderr.append(err)

        raw_ko = work_dir / f"{module_name}.raw.ko"
        _run_checked(
            [ld, "-r", "-T", str(lds_path), "-o", str(raw_ko),
             str(source_object), str(wrapper_object)],
            "ld.lld -r", cwd=work_dir)
        normalize_required_sections(raw_ko)
        out_path.write_bytes(raw_ko.read_bytes())

        built_elf = ELFFile(out_path)
        if built_elf.e_type != ET_REL or built_elf.e_machine != EM_AARCH64:
            raise BuildError(
                f"{out_path}: expected ET_REL EM_AARCH64, got type={built_elf.e_type} "
                f"machine={built_elf.e_machine}")
        if built_elf.e_flags != 0:
            raise BuildError(f"{out_path}: expected e_flags=0, got {built_elf.e_flags:#x}")

        for name in REQUIRED_SECTIONS:
            section = built_elf.find_section(name)
            if section.sh_type != SHT_NOBITS or section.sh_size != 1 \
                    or section.sh_addralign != 1 \
                    or section.sh_flags != (SHF_ALLOC | SHF_WRITE):
                raise BuildError(
                    f"{out_path}: section {name} has type={section.sh_type} "
                    f"size={section.sh_size} align={section.sh_addralign} "
                    f"flags={section.sh_flags:#x}; expected NOBITS size=1 align=1 flags=0x3")

        this_module = built_elf.find_section(THIS_MODULE_SECTION)
        if this_module.sh_size != expected_size:
            raise BuildError(
                f"{out_path}: {THIS_MODULE_SECTION} size {this_module.sh_size:#x} "
                f"!= target {expected_size:#x}")
        if this_module.sh_addralign != layout["alignof"]:
            raise BuildError(
                f"{out_path}: {THIS_MODULE_SECTION} align {this_module.sh_addralign} "
                f"!= struct module align {layout['alignof']}")
        if not (this_module.sh_flags & (SHF_ALLOC | SHF_WRITE) ==
                (SHF_ALLOC | SHF_WRITE)):
            raise BuildError(
                f"{out_path}: {THIS_MODULE_SECTION} flags {this_module.sh_flags:#x} lack WA")
        this_module_data = built_elf._section_data(this_module)
        if this_module_data[expected_name_offset:expected_name_offset + len(module_name)] != \
                module_name.encode():
            raise BuildError(
                f"{out_path}: {THIS_MODULE_SECTION} does not contain module name "
                f"{module_name!r} at offset {expected_name_offset:#x}")

        relocs = built_elf.relocations.get(THIS_MODULE_RELA, [])
        reloc_map = {r.offset: r for r in relocs}
        init_reloc = reloc_map.get(expected_init_offset)
        exit_reloc = reloc_map.get(expected_exit_offset)
        if init_reloc is None or init_reloc.symbol_name != "init_module":
            raise BuildError(
                f"{out_path}: missing init relocation at {expected_init_offset:#x} -> init_module")
        if exit_reloc is None or exit_reloc.symbol_name != "cleanup_module":
            raise BuildError(
                f"{out_path}: missing exit relocation at {expected_exit_offset:#x} -> cleanup_module")

        this_module_symbols = [
            s for s in built_elf.symbols_by_name.get("__this_module", [])
            if s.shndx != 0 and s.size == expected_size
        ]
        if not this_module_symbols:
            raise BuildError(
                f"{out_path}: no defined __this_module symbol of size {expected_size}")

        built_modinfo = parse_modinfo(built_elf.section_data(".modinfo"))[0]
        if built_modinfo.get("vermagic") != expected_vermagic:
            raise BuildError(
                f"{out_path}: .modinfo vermagic {built_modinfo.get('vermagic')!r} "
                f"!= expected {expected_vermagic!r}")
        if built_modinfo.get("name") != module_name:
            raise BuildError(
                f"{out_path}: .modinfo name {built_modinfo.get('name')!r} "
                f"!= {module_name!r}")
        if "depends" not in built_modinfo:
            raise BuildError(f"{out_path}: .modinfo lacks depends entry")
        license_value = built_modinfo.get("license", "")
        if not license_value:
            raise BuildError(f"{out_path}: .modinfo lacks license entry")
        if is_default_fixture and license_value != "GPL v2":
            raise BuildError(
                f"{out_path}: default fixture license {license_value!r} != 'GPL v2'")

        undefined_symbols = [
            s.name for s in built_elf.symbols if s.shndx == 0 and s.name
        ]
        symbol_resolution = "none needed (no undefined symbols)"
        if undefined_symbols:
            if args.symvers:
                symvers = parse_symvers(Path(args.symvers).expanduser().resolve())
                resolved = []
                for symbol_name in undefined_symbols:
                    if symbol_name not in symvers:
                        raise BuildError(
                            f"{out_path}: undefined symbol {symbol_name!r} is not in "
                            f"symvers {args.symvers}")
                    export_type = symvers[symbol_name]
                    if "GPL" in export_type and license_value not in GPL_COMPATIBLE_LICENSES:
                        raise BuildError(
                            f"{out_path}: GPL-only symbol {symbol_name!r} used with "
                            f"non-GPL-compatible license {license_value!r}")
                    resolved.append(f"{symbol_name} ({export_type})")
                symbol_resolution = "resolved against symvers: " + ", ".join(resolved)
            elif args.allow_undefined:
                symbol_resolution = (
                    "unresolved offline (--allow-undefined): "
                    + ", ".join(undefined_symbols)
                    + "; kernel loader/GPL/namespace checks still apply on target")
            else:
                raise BuildError(
                    f"{out_path}: undefined symbols {undefined_symbols}; kheaders.ko has no "
                    "Module.symvers, so pass --symvers or --allow-undefined")

        readelf_info = verify_with_readelf(
            readelf, out_path, layout, module_name, expected_vermagic,
            expected_init_offset, expected_exit_offset, undefined_symbols)

        return {
            "kheaders": str(kheaders_path),
            "output": str(out_path),
            "clang": clang,
            "clang_version": clang_version,
            "ld": ld,
            "ld_version": ld_version,
            "readelf": readelf_info["tool"],
            "readelf_version": readelf_info["version"],
            "module_name": module_name,
            "source": str(source),
            "expected_vermagic": expected_vermagic,
            "target_vermagic": target_vermagic,
            "target_modinfo": target_modinfo,
            "target_this_module_size": expected_size,
            "target_name_offset": expected_name_offset,
            "target_init_offset": expected_init_offset,
            "target_exit_offset": expected_exit_offset,
            "extraction": extraction,
            "header_hashes": header_hashes,
            "layout": layout,
            "built_modinfo": built_modinfo,
            "undefined_symbols": undefined_symbols,
            "symbol_resolution": symbol_resolution,
            "compile_warnings": compile_stderr,
            "readelf_sections": readelf_info["sections"],
        }
    finally:
        if cleanup is not None:
            cleanup.cleanup()


def print_report(report: Dict[str, object]) -> None:
    extraction = report["extraction"]
    layout = report["layout"]
    built_modinfo = report["built_modinfo"]
    skipped = extraction["skipped"]
    lines = [
        f"kheaders: {report['kheaders']}",
        "extraction: "
        f"xz@{extraction['xz_offset']:#x} in {extraction['container_section']} "
        f"(xz={extraction['xz_size']} bytes, trailing={extraction['trailing_bytes']}, "
        f"uncompressed={extraction['uncompressed_size']} bytes, "
        f"entries={extraction['entry_count']}, files={extraction['extracted_files']}, "
        f"dirs={extraction['directories']}, skipped={len(skipped)})",
    ]
    for name, reason in skipped:
        lines.append(f"  skipped {name}: {reason}")
    lines.append("headers:")
    for rel, digest in report["header_hashes"].items():
        lines.append(f"  {rel}: sha256={digest}")
    lines.append(
        "struct module (real extracted headers): "
        f"sizeof={layout['sizeof']:#x} ({layout['sizeof']}) align={layout['alignof']} "
        f"state={layout['state']:#x} list={layout['list']:#x} "
        f"name={layout['name']:#x} init={layout['init']:#x} "
        f"core_layout={layout['core_layout']:#x} "
        f"init_layout={layout['init_layout']:#x} arch={layout['arch']:#x} "
        f"exit={layout['exit']:#x}")
    lines.append(
        "target kheaders __this_module: "
        f"size={report['target_this_module_size']:#x} "
        f"name_offset={report['target_name_offset']:#x} "
        f"init_reloc={report['target_init_offset']:#x} "
        f"exit_reloc={report['target_exit_offset']:#x} "
        f"target_vermagic={report['target_vermagic']!r}")
    lines.append(
        "sections: "
        ".gnu.linkonce.this_module=PROGBITS WA size=0x"
        f"{layout['sizeof']:x} align={layout['alignof']}; "
        ".modinfo present; "
        ".plt/.init.plt/.text.ftrace_trampoline=NOBITS WA size=1 align=1")
    lines.append(
        "relocations: "
        f".rela.gnu.linkonce.this_module init@{layout['init']:#x}->init_module, "
        f"exit@{layout['exit']:#x}->cleanup_module")
    lines.append(
        "modinfo: "
        f"license={built_modinfo.get('license')!r} name={built_modinfo.get('name')!r} "
        f"depends={built_modinfo.get('depends')!r} "
        f"vermagic={built_modinfo.get('vermagic')!r}")
    if report["expected_vermagic"] != report["built_modinfo"].get("vermagic"):
        lines.append("vermagic: MISMATCH")
    else:
        lines.append(f"vermagic: MATCH ({report['expected_vermagic']})")
    lines.append(
        "undefined symbols: "
        + (", ".join(report["undefined_symbols"]) if report["undefined_symbols"] else "none"))
    lines.append(f"symbol resolution: {report['symbol_resolution']}")
    lines.append(f"compiler: {report['clang']} ({report['clang_version']})")
    lines.append(f"linker: {report['ld']} ({report['ld_version']})")
    lines.append(
        f"readelf: {report['readelf']} ({report['readelf_version']}): verified "
        "ELF REL AArch64, required sections, __this_module/relocations, .modinfo, symbols")
    lines.append(f"output: {report['output']}")
    print("\n".join(lines))


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description=(
            "Extract kernel headers from kheaders.ko and build/verify a minimal "
            "arm64 GPL v2 module offline with clang --target=aarch64-linux-gnu."
        ))
    parser.add_argument("--kheaders", required=True, metavar="PATH",
                        help="path to target kheaders.ko (embedded XZ tar archive)")
    parser.add_argument("--vermagic", metavar="STRING",
                        help="expected vermagic to assert; default reads .modinfo from kheaders.ko")
    parser.add_argument("--out", metavar="PATH",
                        help="output .ko path (default: ./build/<module-name>.ko)")
    parser.add_argument("--module-name", default=DEFAULT_MODULE_NAME, metavar="NAME",
                        help=f"KBUILD_MODNAME value (default: {DEFAULT_MODULE_NAME})")
    parser.add_argument("--source", metavar="PATH",
                        help="custom module C source; must define init_module/cleanup_module "
                             f"via module_init/module_exit (default fixture: {DEFAULT_FIXTURE_NAME})")
    parser.add_argument("--work-dir", metavar="DIR",
                        help="keep extracted headers and intermediate files in DIR")
    parser.add_argument("--clang", metavar="PATH", help="clang binary (default: clang)")
    parser.add_argument("--ld", metavar="PATH", help="ld.lld binary (default: ld.lld)")
    parser.add_argument("--readelf", metavar="PATH",
                        help="llvm-readelf or readelf binary (default: llvm-readelf then readelf)")
    parser.add_argument("--symvers", metavar="PATH",
                        help="Module.symvers-style file used to check undefined symbols")
    parser.add_argument("--allow-undefined", action="store_true",
                        help="allow unresolved undefined symbols when no --symvers is supplied")
    return parser


def main(argv: Optional[List[str]] = None) -> int:
    parser = build_arg_parser()
    args = parser.parse_args(argv)
    try:
        report = build_and_verify(args)
    except BuildError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    print_report(report)
    return 0


if __name__ == "__main__":
    sys.exit(main())
