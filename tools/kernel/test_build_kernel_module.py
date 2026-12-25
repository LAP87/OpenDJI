"""Host tests for build_kernel_module.py.

Synthetic/negative tests run with only Python, clang, ld.lld and
llvm-readelf/readelf. Real extracted-header builds run for every target named
by these environment variables (unset targets are skipped, so CI without
vendor artifacts still passes):
  OPENDJI_KHEADERS_N3_0900, OPENDJI_KHEADERS_N3_1000,
  OPENDJI_KHEADERS_N3_1100, OPENDJI_KHEADERS_N3_1300,
  OPENDJI_KHEADERS_G3_1400, OPENDJI_KHEADERS_G3_1600
A generic OPENDJI_KHEADERS path also runs one real build.
"""

from __future__ import annotations

import io
import lzma
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import build_kernel_module as bkm  # noqa: E402

SCRIPT = HERE / "build_kernel_module.py"
FIXTURE = HERE / "minimal_module.c"

SYNTHETIC_VERMAGIC = "5.4.123-test-synthetic SMP preempt_rt mod_unload aarch64"

REAL_TARGETS = {
    "OPENDJI_KHEADERS_N3_0900":
        "5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64",
    "OPENDJI_KHEADERS_N3_1000":
        "5.4.123-rt59-g9f5c230d0af7-ab32056 SMP preempt_rt mod_unload aarch64",
    "OPENDJI_KHEADERS_N3_1100":
        "5.4.123-rt59-g9f5c230d0af7-ab35808 SMP preempt_rt mod_unload aarch64",
    "OPENDJI_KHEADERS_N3_1300":
        "5.4.123-rt59-g4d0cc6697013-ab38448 SMP preempt_rt mod_unload aarch64",
    "OPENDJI_KHEADERS_G3_1400":
        "5.4.123-rt59-g9f5c230d0af7-ab32055 SMP preempt_rt mod_unload aarch64",
    "OPENDJI_KHEADERS_G3_1600":
        "5.4.123-rt59-g4d0cc6697013-ab38460 SMP preempt_rt mod_unload aarch64",
}

SYNTHETIC_HEADERS = {
    "include/linux/kconfig.h": """\
#ifndef _LINUX_KCONFIG_H
#define _LINUX_KCONFIG_H
#include <generated/autoconf.h>
#endif
""",
    "include/generated/autoconf.h": """\
#define CONFIG_64BIT 1
#define CONFIG_SMP 1
#define CONFIG_PREEMPT_RT 1
#define CONFIG_MODULE_UNLOAD 1
#define CONFIG_MODULES 1
""",
    "include/generated/utsrelease.h": '#define UTS_RELEASE "5.4.123-test-synthetic"\n',
    "arch/arm64/include/asm/module.h": """\
#ifndef __ASM_MODULE_H
#define __ASM_MODULE_H
#define MODULE_ARCH_VERMAGIC "aarch64"
struct mod_arch_specific { char pad[16]; };
#endif
""",
    "include/linux/compiler.h": """\
#ifndef __LINUX_COMPILER_H
#define __LINUX_COMPILER_H
#define __visible
#define __used __attribute__((__used__))
#define __section(s) __attribute__((__section__(#s)))
#define noinline __attribute__((__noinline__))
#define __cold __attribute__((__cold__))
#endif
""",
    "include/linux/build-salt.h": """\
#ifndef __BUILD_SALT_H
#define __BUILD_SALT_H
#define BUILD_SALT
#endif
""",
    "include/linux/vermagic.h": """\
#ifndef _LINUX_VERMAGIC_H
#define _LINUX_VERMAGIC_H
#include <generated/utsrelease.h>
#include <asm/module.h>
#ifdef CONFIG_SMP
#define MODULE_VERMAGIC_SMP "SMP "
#else
#define MODULE_VERMAGIC_SMP ""
#endif
#ifdef CONFIG_PREEMPT_RT
#define MODULE_VERMAGIC_PREEMPT "preempt_rt "
#else
#define MODULE_VERMAGIC_PREEMPT ""
#endif
#ifdef CONFIG_MODULE_UNLOAD
#define MODULE_VERMAGIC_MODULE_UNLOAD "mod_unload "
#else
#define MODULE_VERMAGIC_MODULE_UNLOAD ""
#endif
#define VERMAGIC_STRING UTS_RELEASE " " MODULE_VERMAGIC_SMP \\
	MODULE_VERMAGIC_PREEMPT MODULE_VERMAGIC_MODULE_UNLOAD MODULE_ARCH_VERMAGIC
#endif
""",
    "include/linux/init.h": """\
#ifndef _LINUX_INIT_H
#define _LINUX_INIT_H
#include <linux/compiler.h>
#define __init __section(.init.text) __cold
#define __exit __section(.exit.text) __used __cold
#define module_init(initfn) int init_module(void) __attribute__((alias(#initfn)));
#define module_exit(exitfn) void cleanup_module(void) __attribute__((alias(#exitfn)));
#endif
""",
    "include/linux/module.h": """\
#ifndef _LINUX_MODULE_H
#define _LINUX_MODULE_H
#include <linux/compiler.h>
#include <linux/init.h>
#include <asm/module.h>

extern int init_module(void);
extern void cleanup_module(void);

struct list_head {
	struct list_head *next;
	struct list_head *prev;
};

enum module_state {
	MODULE_STATE_LIVE = 0,
};

struct module_layout {
	char pad[0x50];
};

struct module {
	enum module_state state;
	struct list_head list;
	char name[56];
	char pad_to_init[0x188 - 0x50];
	int (*init)(void);
	char pad_to_core_layout[0x1c0 - 0x190];
	struct module_layout core_layout;
	struct module_layout init_layout;
	struct mod_arch_specific arch;
	char pad_to_exit[0x330 - 0x270];
	void (*exit)(void);
	char pad_to_size[0x380 - 0x338];
} __attribute__((aligned(64)));

#ifndef MODULE_ARCH_INIT
#define MODULE_ARCH_INIT {}
#endif

#define ___PASTE(a, b) a##b
#define __PASTE(a, b) ___PASTE(a, b)
#define __UNIQUE_ID(prefix) __PASTE(__PASTE(__UNIQUE_ID_, prefix), __COUNTER__)
#define __MODULE_INFO(tag, name, info) \\
	static const char __UNIQUE_ID(name)[] __used \\
	__attribute__((section(".modinfo"), unused, aligned(1))) = #tag "=" info
#define MODULE_INFO(tag, info) __MODULE_INFO(tag, tag, info)
#define MODULE_LICENSE(x) MODULE_INFO(license, x)
#define MODULE_AUTHOR(x) MODULE_INFO(author, x)
#define MODULE_DESCRIPTION(x) MODULE_INFO(description, x)
#endif
""",
}


def _tool(name: str) -> str:
    found = shutil.which(name)
    if not found:
        raise unittest.SkipTest(f"required host tool not found: {name}")
    return found


def _run(cmd, cwd=None, env=None):
    merged = dict(os.environ)
    merged["LC_ALL"] = "C"
    merged["LANG"] = "C"
    if env:
        merged.update(env)
    return subprocess.run(
        [str(part) for part in cmd],
        cwd=str(cwd) if cwd else None,
        env=merged,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        check=False,
    )


def build_synthetic_kheaders(root: Path) -> Path:
    """Create a small self-consistent kheaders.ko in root and return its path."""
    clang = _tool("clang")
    ld = _tool("ld.lld")
    headers_root = root / "headers"
    headers_root.mkdir(parents=True)
    for rel, content in SYNTHETIC_HEADERS.items():
        path = headers_root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content)

    archive_bytes = io.BytesIO()
    with tarfile.open(fileobj=archive_bytes, mode="w") as tf:
        for rel, content in sorted(SYNTHETIC_HEADERS.items()):
            data = content.encode()
            info = tarfile.TarInfo("./" + rel)
            info.size = len(data)
            info.mode = 0o644
            info.mtime = 0
            tf.addfile(info, io.BytesIO(data))
        link = tarfile.TarInfo("./include/perf_trace/perf_trace_kernel.h")
        link.type = tarfile.SYMTYPE
        link.linkname = "../../../../hardware/missing/perf_trace_kernel.h"
        tf.addfile(link)
    xz_path = root / "archive.tar.xz"
    xz_path.write_bytes(lzma.compress(archive_bytes.getvalue(), format=lzma.FORMAT_XZ))

    flags = bkm.compiler_flags(clang, headers_root, "fake_kheaders")
    fixture_obj = root / "fake_fixture.o"
    result = _run([clang, *flags, "-c", FIXTURE, "-o", fixture_obj])
    if result.returncode != 0:
        raise AssertionError(f"synthetic fixture compile failed:\n{result.stderr}")
    wrapper = root / "fake_kheaders.mod.c"
    wrapper.write_text(bkm.MOD_INFO_WRAPPER)
    wrapper_obj = root / "fake_kheaders.mod.o"
    result = _run([clang, *flags, "-c", wrapper, "-o", wrapper_obj])
    if result.returncode != 0:
        raise AssertionError(f"synthetic wrapper compile failed:\n{result.stderr}")

    archive_s = root / "archive.S"
    archive_s.write_text('.section .rodata,"a",@progbits\n.incbin "archive.tar.xz"\n')
    archive_obj = root / "archive.o"
    result = _run([clang, "--target=aarch64-linux-gnu", "-c", archive_s.name,
                   "-o", archive_obj.name], cwd=root)
    if result.returncode != 0:
        raise AssertionError(f"synthetic archive object compile failed:\n{result.stderr}")

    kheaders = root / "synthetic_kheaders.ko"
    result = _run([ld, "-r", "-o", kheaders.name, fixture_obj.name,
                   wrapper_obj.name, archive_obj.name], cwd=root)
    if result.returncode != 0:
        raise AssertionError(f"synthetic kheaders link failed:\n{result.stderr}")

    facts = bkm.target_facts(kheaders)
    if facts["this_module_size"] != 0x380:
        raise AssertionError(f"unexpected synthetic __this_module size {facts['this_module_size']:#x}")
    if facts["init_offset"] != 0x188 or facts["exit_offset"] != 0x330:
        raise AssertionError("unexpected synthetic struct module relocations")
    if facts["modinfo"]["vermagic"] != SYNTHETIC_VERMAGIC:
        raise AssertionError(f"unexpected synthetic vermagic {facts['modinfo']['vermagic']!r}")
    return kheaders


class SyntheticBuildTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="opendji-kmod-test-")
        self.root = Path(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)
        self.kheaders = build_synthetic_kheaders(self.root)

    def _build(self, *extra):
        out = self.root / "out.ko"
        result = _run([sys.executable, SCRIPT, "--kheaders", self.kheaders,
                       "--out", out, *extra])
        return result, out

    def test_synthetic_end_to_end_build(self):
        result, out = self._build()
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertTrue(out.is_file())
        self.assertIn(f"vermagic: MATCH ({SYNTHETIC_VERMAGIC})", result.stdout)
        self.assertIn("struct module (real extracted headers): sizeof=0x380", result.stdout)
        self.assertIn("undefined symbols: none", result.stdout)
        self.assertIn("readelf:", result.stdout)
        elf = bkm.ELFFile(out)
        self.assertEqual(elf.e_type, bkm.ET_REL)
        self.assertEqual(elf.e_machine, bkm.EM_AARCH64)
        this_module = elf.find_section(bkm.THIS_MODULE_SECTION)
        self.assertEqual(this_module.sh_size, 0x380)
        self.assertEqual(this_module.sh_addralign, 64)
        for name in bkm.REQUIRED_SECTIONS:
            section = elf.find_section(name)
            self.assertEqual(section.sh_type, bkm.SHT_NOBITS)
            self.assertEqual(section.sh_size, 1)
            self.assertEqual(section.sh_addralign, 1)
            self.assertEqual(section.sh_flags, bkm.SHF_ALLOC | bkm.SHF_WRITE)
        relocs = {r.offset: r.symbol_name
                  for r in elf.relocations.get(bkm.THIS_MODULE_RELA, [])}
        self.assertEqual(relocs.get(0x188), "init_module")
        self.assertEqual(relocs.get(0x330), "cleanup_module")
        modinfo, _raw = bkm.parse_modinfo(elf.section_data(".modinfo"))
        self.assertEqual(modinfo["vermagic"], SYNTHETIC_VERMAGIC)
        self.assertEqual(modinfo["license"], "GPL v2")
        self.assertEqual(modinfo["name"], bkm.DEFAULT_MODULE_NAME)
        self.assertEqual([s.name for s in elf.symbols if s.shndx == 0 and s.name], [])

    def test_extract_skips_escaping_symlink(self):
        dest = self.root / "extracted"
        info = bkm.extract_kheaders_archive(self.kheaders, dest)
        self.assertTrue((dest / "include/linux/module.h").is_file())
        self.assertFalse((dest / "include/perf_trace/perf_trace_kernel.h").exists())
        skipped = [(name, reason) for name, reason in info["skipped"]]
        self.assertTrue(any("perf_trace_kernel.h" in name and "escaping symlink" in reason
                            for name, reason in skipped), skipped)

    def test_vermagic_override_mismatch_fails(self):
        result, out = self._build("--vermagic", "5.4.0-wrong")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("vermagic mismatch", result.stderr)
        self.assertFalse(out.exists())

    def test_missing_xz_magic_fails(self):
        bad = self.root / "no_xz.ko"
        data = self.kheaders.read_bytes()
        offset = data.find(bkm.XZ_MAGIC)
        self.assertGreaterEqual(offset, 0)
        bad.write_bytes(data[:offset] + b"\x00" * len(bkm.XZ_MAGIC) + data[offset + len(bkm.XZ_MAGIC):])
        result = _run([sys.executable, SCRIPT, "--kheaders", bad,
                       "--out", self.root / "bad.ko"])
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("XZ magic", result.stderr)

    def test_missing_file_fails(self):
        result = _run([sys.executable, SCRIPT, "--kheaders", self.root / "missing.ko",
                       "--out", self.root / "missing.ko.out"])
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("not found", result.stderr)

    def test_undefined_symbol_requires_policy(self):
        source = self.root / "external_ref.c"
        source.write_text("""\
#include <linux/module.h>
#include <linux/init.h>
extern int fake_kernel_export(void);
static int __init external_ref_init(void)
{
	return fake_kernel_export();
}
static void __exit external_ref_exit(void)
{
}
module_init(external_ref_init);
module_exit(external_ref_exit);
MODULE_LICENSE("GPL v2");
""")
        out = self.root / "external_ref.ko"
        base = [sys.executable, SCRIPT, "--kheaders", self.kheaders,
                "--source", source, "--module-name", "external_ref", "--out", out]
        result = _run(base)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("undefined symbols", result.stderr)
        result = _run(base + ["--allow-undefined"])
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertIn("undefined symbols: fake_kernel_export", result.stdout)
        symvers = self.root / "Module.symvers"
        symvers.write_text("0x00000000\tfake_kernel_export\tvmlinux\tEXPORT_SYMBOL_GPL\n")
        result = _run(base + ["--symvers", symvers])
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertIn("fake_kernel_export (EXPORT_SYMBOL_GPL)", result.stdout)


class RealKheadersBuildTests(unittest.TestCase):
    def _configured_targets(self):
        targets = []
        for env_name, expected in REAL_TARGETS.items():
            value = os.environ.get(env_name)
            if value:
                targets.append((env_name, Path(value), expected))
        generic = os.environ.get("OPENDJI_KHEADERS")
        if generic:
            targets.append(("OPENDJI_KHEADERS", Path(generic), None))
        return targets

    def test_real_kheaders_builds(self):
        targets = self._configured_targets()
        if not targets:
            self.skipTest("set OPENDJI_KHEADERS_N3_0900/N3_1000/N3_1100/N3_1300/"
                          "G3_1400/G3_1600 or OPENDJI_KHEADERS to run real "
                          "extracted-header builds")
        if not shutil.which("clang") or not shutil.which("ld.lld"):
            self.skipTest("clang and ld.lld are required for real kheaders builds")
        with tempfile.TemporaryDirectory(prefix="opendji-kmod-real-") as tmp:
            root = Path(tmp)
            for name, path, expected in targets:
                with self.subTest(target=name):
                    self.assertTrue(path.is_file(), f"{name} does not exist: {path}")
                    out = root / f"{name}.ko"
                    result = _run([sys.executable, SCRIPT, "--kheaders", path, "--out", out])
                    self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
                    self.assertIn("struct module (real extracted headers): sizeof=0x380", result.stdout)
                    self.assertIn("undefined symbols: none", result.stdout)
                    elf = bkm.ELFFile(out)
                    this_module = elf.find_section(bkm.THIS_MODULE_SECTION)
                    self.assertEqual(this_module.sh_size, 0x380)
                    self.assertEqual(this_module.sh_addralign, 64)
                    modinfo, _raw = bkm.parse_modinfo(elf.section_data(".modinfo"))
                    if expected is not None:
                        self.assertEqual(modinfo["vermagic"], expected)
                    target_modinfo = bkm.target_facts(path)["modinfo"]
                    self.assertEqual(modinfo["vermagic"], target_modinfo["vermagic"])
                    for section_name in bkm.REQUIRED_SECTIONS:
                        section = elf.find_section(section_name)
                        self.assertEqual(section.sh_type, bkm.SHT_NOBITS)
                        self.assertEqual(section.sh_size, 1)
                        self.assertEqual(section.sh_addralign, 1)
                        self.assertEqual(section.sh_flags, bkm.SHF_ALLOC | bkm.SHF_WRITE)
                    relocs = {r.offset: r.symbol_name
                              for r in elf.relocations.get(bkm.THIS_MODULE_RELA, [])}
                    self.assertEqual(relocs.get(0x188), "init_module")
                    self.assertEqual(relocs.get(0x330), "cleanup_module")
                    self.assertFalse([s.name for s in elf.symbols if s.shndx == 0 and s.name])
                    if expected is not None:
                        wrong = _run([sys.executable, SCRIPT, "--kheaders", path,
                                      "--vermagic", "5.4.0-wrong",
                                      "--out", root / f"{name}.wrong.ko"])
                        self.assertNotEqual(wrong.returncode, 0)
                        self.assertIn("vermagic mismatch", wrong.stderr)


if __name__ == "__main__":
    unittest.main()
