"""Host-side checks for tools/root/n3_selinux_mod.c.

Offline only: compiles the freestanding module for aarch64-linux-gnu when clang
is available, inspects the ELF, and compiles/runs a host harness that mocks the
kernel APIs to exercise the init error/cleanup paths and refcount semantics.
Real kheaders.ko cred-layout checks run only when the optional environment
variables below are set; otherwise they are skipped.
"""
from __future__ import annotations

import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

TESTS_DIR = Path(__file__).resolve().parent
ROOT_DIR = TESTS_DIR.parent
REPO_ROOT = TESTS_DIR.parents[2]
SOURCE = ROOT_DIR / "n3_selinux_mod.c"
BUILD_SCRIPT = ROOT_DIR / "n3_selinux_build.sh"

sys.path.insert(0, str(REPO_ROOT / "tools" / "kernel"))
sys.path.insert(0, str(ROOT_DIR))
import build_kernel_module as bkm  # noqa: E402
import target_profiles as tp  # noqa: E402

VERMAGIC_N3_0900 = (
    "5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64"
)

# Keep this list aligned with n3_selinux_build.sh modflags.
MODFLAGS = [
    "-c",
    "-O2",
    "-ffreestanding",
    "-fno-builtin",
    "-fno-pic",
    "-mno-outline-atomics",
    "-mgeneral-regs-only",
    "-ffixed-x18",
    "-fno-stack-protector",
    "-fno-common",
    "-fno-asynchronous-unwind-tables",
    "-fno-unwind-tables",
    "-fno-addrsig",
]

INTENDED_UNDEFINED = {
    "__put_cred",
    "prepare_kernel_cred",
    "override_creds",
    "revert_creds",
    "filp_open",
    "filp_close",
    "kernel_write",
}

# clang emits .text.ftrace_trampoline as NOBITS/WA|X/align 4 while stock
# modules use WA/align 1; assert the loader-facing properties common to both.
PLACEHOLDER_SECTIONS = (".plt", ".init.plt", ".text.ftrace_trampoline")

KHEADERS_ENV = {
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


def _tool(name: str) -> str | None:
    return shutil.which(name)


def _compile_module(clang: str, out: Path, enforce_val: str,
                    vermagic: str = VERMAGIC_N3_0900) -> None:
    cmd = [
        clang,
        "--target=aarch64-linux-gnu",
        *MODFLAGS,
        f'-DENFORCE_VAL="{enforce_val}"',
        f'-DVERMAGIC="{vermagic}"',
        "-o",
        str(out),
        str(SOURCE),
    ]
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        raise AssertionError(
            "module compile failed: "
            + " ".join(cmd)
            + "\n"
            + (result.stderr or result.stdout)
        )


def _reloc_target_value(elf: bkm.ELFFile, rel) -> int:
    sym = elf.symbols[rel.symbol_index]
    if sym.sym_type == 3:  # STT_SECTION
        return rel.addend
    return sym.value + rel.addend


@unittest.skipUnless(_tool("clang"), "clang not available")
class ModuleObjectTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.clang = _tool("clang")
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.elf = {}
        cls.paths = {}
        for val in ("0", "1"):
            path = Path(cls.tmp.name) / f"n3_selinux_{val}.ko"
            _compile_module(cls.clang, path, val)
            cls.paths[val] = path
            cls.elf[val] = bkm.ELFFile(path)

    def test_elf_header(self):
        for val, elf in self.elf.items():
            with self.subTest(val=val):
                self.assertEqual(elf.data[:4], b"\x7fELF")
                self.assertEqual(elf.data[4], 2)  # ELFCLASS64
                self.assertEqual(elf.data[5], 1)  # ELFDATA2LSB
                self.assertEqual(elf.e_type, 1)   # ET_REL
                self.assertEqual(elf.e_machine, 183)  # EM_AARCH64
                self.assertEqual(elf.e_flags, 0)

    def test_this_module_layout_and_relocations(self):
        for val, elf in self.elf.items():
            with self.subTest(val=val):
                sec = elf.find_section(".gnu.linkonce.this_module")
                self.assertEqual(sec.sh_type, bkm.SHT_PROGBITS)
                self.assertEqual(
                    sec.sh_flags & (bkm.SHF_WRITE | bkm.SHF_ALLOC),
                    bkm.SHF_WRITE | bkm.SHF_ALLOC,
                )
                self.assertEqual(sec.sh_size, 0x380)
                self.assertEqual(sec.sh_addralign, 64)

                data = elf.section_data(".gnu.linkonce.this_module")
                self.assertEqual(len(data), 0x380)
                name_field = data[0x18:0x188]
                self.assertEqual(
                    name_field,
                    b"n3_selinux_mod".ljust(0x188 - 0x18, b"\0"),
                    "module name must start at 0x18",
                )

                sym = elf.symbols_by_name["__this_module"][0]
                self.assertEqual(sym.sym_type, 1)  # STT_OBJECT
                self.assertEqual(sym.bind, 1)      # STB_GLOBAL
                self.assertEqual(sym.size, 0x380)
                self.assertEqual(sym.value, 0)
                self.assertEqual(sym.shndx, sec.index)

                init = elf.symbols_by_name["n3_init"][0]
                exit_ = elf.symbols_by_name["n3_exit"][0]
                rela = elf.relocations[".rela.gnu.linkonce.this_module"]
                by_offset = {rel.offset: rel for rel in rela}
                self.assertEqual(set(by_offset), {0x188, 0x330})
                self.assertEqual(_reloc_target_value(elf, by_offset[0x188]), init.value)
                self.assertEqual(_reloc_target_value(elf, by_offset[0x330]), exit_.value)
                self.assertNotEqual(init.value, exit_.value)

    def test_required_placeholder_sections(self):
        for val, elf in self.elf.items():
            for name in PLACEHOLDER_SECTIONS:
                with self.subTest(val=val, section=name):
                    sec = elf.find_section(name)
                    self.assertEqual(sec.sh_type, bkm.SHT_NOBITS)
                    self.assertEqual(
                        sec.sh_flags & (bkm.SHF_WRITE | bkm.SHF_ALLOC),
                        bkm.SHF_WRITE | bkm.SHF_ALLOC,
                    )
                    self.assertEqual(sec.sh_size, 1)
                    self.assertGreaterEqual(sec.sh_addralign, 1)

    def test_modinfo(self):
        for val, elf in self.elf.items():
            with self.subTest(val=val):
                raw = elf.section_data(".modinfo")
                fields = {}
                for item in raw.split(b"\0"):
                    if not item:
                        continue
                    key, sep, value = item.decode().partition("=")
                    self.assertEqual(sep, "=")
                    fields[key] = value
                self.assertEqual(fields.get("license"), "MIT")
                self.assertEqual(fields.get("name"), "n3_selinux_mod")
                self.assertEqual(fields.get("depends"), "")
                self.assertEqual(
                    fields.get("import_ns"),
                    "VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver",
                )
                self.assertEqual(fields.get("vermagic"), VERMAGIC_N3_0900)

    def test_undefined_symbols_are_only_intended_exports(self):
        for val, elf in self.elf.items():
            with self.subTest(val=val):
                undefined = {
                    sym.name
                    for sym in elf.symbols
                    if sym.shndx == 0 and sym.name
                }
                self.assertEqual(undefined, INTENDED_UNDEFINED)
                self.assertNotIn("put_cred", undefined)
                used = {rel.symbol_name for rel in elf.relocations.get(".rela.text", [])}
                self.assertTrue(INTENDED_UNDEFINED <= used, f"missing calls: {INTENDED_UNDEFINED - used}")
                self.assertFalse(
                    any(name.startswith("__aarch64_") for name in undefined),
                    "unexpected outline-atomic/libgcc helper",
                )

    def test_target_profiles_compile_with_matching_modinfo_and_layout(self):
        for name, profile in tp.PROFILES.items():
            for val in ("0", "1"):
                with self.subTest(target=name, val=val), tempfile.TemporaryDirectory() as d:
                    path = Path(d) / f"{name}-{val}.ko"
                    _compile_module(self.clang, path, val, profile.vermagic)
                    elf = bkm.ELFFile(path)
                    raw = elf.section_data(".modinfo")
                    fields = {}
                    for item in raw.split(b"\0"):
                        if item:
                            key, sep, value = item.decode().partition("=")
                            self.assertEqual(sep, "=")
                            fields[key] = value
                    self.assertEqual(fields.get("vermagic"), profile.vermagic)
                    sec = elf.find_section(".gnu.linkonce.this_module")
                    self.assertEqual(sec.sh_size, 0x380)
                    self.assertEqual(sec.sh_addralign, 64)
                    module_data = elf.section_data(".gnu.linkonce.this_module")
                    self.assertEqual(module_data[0x18:0x18 + len(b"n3_selinux_mod")],
                                     b"n3_selinux_mod")
                    relocs = {
                        rel.offset: rel
                        for rel in elf.relocations.get(
                            ".rela.gnu.linkonce.this_module", [])
                    }
                    init = elf.symbols_by_name["n3_init"][0]
                    exit_ = elf.symbols_by_name["n3_exit"][0]
                    self.assertEqual(_reloc_target_value(elf, relocs[0x188]), init.value)
                    self.assertEqual(_reloc_target_value(elf, relocs[0x330]), exit_.value)
                    self.assertNotEqual(init.value, exit_.value)

    def test_cred_cleanup_uses_inline_atomics(self):
        # AArch64-capable disassemblers vary across hosts; generic binutils
        # objdump on x86 cannot decode AArch64 and must not fail the suite.
        # The undefined-symbol test above already guarantees no outline-atomic
        # helpers (__aarch64_*), so only assert mnemonics when decoding works.
        candidates = [
            name for name in
            ("llvm-objdump", "aarch64-linux-gnu-objdump", "objdump")
            if _tool(name)
        ]
        disasm = None
        last_err = ""
        for objdump in candidates:
            cmd = [objdump, "-d"]
            if Path(objdump).name.startswith("llvm-objdump"):
                cmd.append("--no-show-raw-insn")
            result = subprocess.run(
                cmd + [str(self.paths["0"])], capture_output=True, text=True
            )
            if result.returncode == 0:
                disasm = result.stdout
                break
            last_err = (result.stderr or result.stdout).strip()
        if disasm is None:
            self.skipTest(
                "no AArch64-capable disassembler available "
                f"(last: {last_err or 'none'}); undefined-symbol check covers "
                "the inline atomic path"
            )
        self.assertRegex(disasm, r"\b(?:ldaxr|ldxr)\b")
        self.assertRegex(disasm, r"\b(?:stlxr|stxr)\b")
        self.assertRegex(disasm, r"\bdmb\b")


class SourceInvariantTest(unittest.TestCase):
    def test_no_extern_put_cred_and_inline_cleanup(self):
        raw = SOURCE.read_text()
        code = re.sub(r"/\*.*?\*/", "", raw, flags=re.S)
        code = re.sub(r"//.*", "", code)
        self.assertIsNone(re.search(r"(?<![A-Za-z0-9_])put_cred\b", code))
        self.assertIn("extern void __put_cred(struct cred *", code)
        self.assertIn("__atomic_fetch_sub", code)
        self.assertIn("__atomic_thread_fence", code)
        self.assertIn("__put_cred(cred)", code)

    def test_build_script_has_freestanding_flags(self):
        script = BUILD_SCRIPT.read_text()
        for flag in MODFLAGS:
            with self.subTest(flag=flag):
                self.assertIn(flag, script)
        self.assertNotIn("extern void put_cred", SOURCE.read_text())

    def test_build_script_target_table_matches_profiles(self):
        script = BUILD_SCRIPT.read_text()
        for name, profile in tp.PROFILES.items():
            with self.subTest(target=name):
                match = re.search(
                    rf"^\t{re.escape(name)}\) TARGET_VERMAGIC=\"([^\"]+)\";;$",
                    script,
                    re.M,
                )
                self.assertIsNotNone(match, f"missing target row for {name}")
                self.assertEqual(match.group(1), profile.vermagic)
        self.assertIn("--modules-only", script)

    def test_build_script_modules_only_and_target_validation(self):
        if not _tool("bash"):
            self.skipTest("bash not available")
        # Invalid/mismatched target options fail before invoking any compiler.
        env = dict(os.environ, CC="/nonexistent/cc", CC_DEVICE="/nonexistent/ndk",
                   MKE2FS="/nonexistent/mke2fs", DEBUGFS="/nonexistent/debugfs")
        bad = (
            (["--target", "bogus"], "unknown target"),
            (["--target", "n3-1000", "--vermagic", VERMAGIC_N3_0900],
             "does not match"),
            (["--target", "n3-1000", "--modules-only"],
             "READELF tool not found"),
        )
        for args, expected in bad:
            with self.subTest(args=args):
                bad_env = dict(env)
                if expected == "READELF tool not found":
                    bad_env["READELF"] = "/nonexistent/readelf"
                r = subprocess.run([str(BUILD_SCRIPT), *args], env=bad_env,
                                   capture_output=True, text=True)
                self.assertEqual(r.returncode, 2)
                self.assertIn(expected, r.stderr)
        # modules-only with a fake CC verifies vermagic but does not need dmslice/mke2fs.
        if not _tool("clang"):
            self.skipTest("clang not available")
        readelf = shutil.which("llvm-readelf") or shutil.which("readelf")
        if readelf is None:
            self.skipTest("readelf not available")
        with tempfile.TemporaryDirectory() as d:
            fake = Path(d) / "cc"
            fake.write_text(
                "#!/bin/sh\n"
                "exec clang \"$@\" 2>/dev/null || exec gcc \"$@\"\n"
            )
            fake.chmod(0o755)
            out = Path(d) / "out"
            r = subprocess.run(
                [str(BUILD_SCRIPT), "--target", "n3-1000",
                 "--modules-only", "--out", str(out)],
                env=dict(os.environ, CC=str(fake), CC_DEVICE="/nonexistent/ndk",
                         MKE2FS="/nonexistent/mke2fs", DEBUGFS="/nonexistent/debugfs",
                         READELF=readelf),
                capture_output=True, text=True,
            )
            self.assertEqual(r.returncode, 0, r.stderr + r.stdout)
            self.assertTrue((out / "n3_selinux_permissive.ko").is_file())
            self.assertTrue((out / "n3_selinux_enforcing.ko").is_file())
            self.assertFalse((out / "n3_selinux_dmslice").exists())
            self.assertFalse((out / "n3_selinux.img").exists())
            modinfo = subprocess.run(
                [readelf, "-p", ".modinfo", str(out / "n3_selinux_permissive.ko")],
                capture_output=True, text=True,
            )
            self.assertIn("vermagic=" + tp.PROFILES["n3-1000"].vermagic,
                          modinfo.stdout)
            # --stock-ko with another profile's module must fail before building.
            mismatch_out = Path(d) / "mismatch"
            r = subprocess.run(
                [str(BUILD_SCRIPT), "--target", "n3-0900", "--stock-ko",
                 str(out / "n3_selinux_permissive.ko"), "--modules-only",
                 "--out", str(mismatch_out)],
                env=dict(os.environ, READELF=readelf),
                capture_output=True, text=True,
            )
            self.assertEqual(r.returncode, 2)
            self.assertIn("--stock-ko vermagic does not match", r.stderr)
            self.assertFalse(mismatch_out.exists())
            # A readelf that reports the wrong vermagic fails the post-build check.
            fake_readelf = Path(d) / "fake-readelf"
            fake_readelf.write_text("#!/bin/sh\necho 'vermagic=wrong'\n")
            fake_readelf.chmod(0o755)
            bad_out = Path(d) / "bad-vermagic"
            r = subprocess.run(
                [str(BUILD_SCRIPT), "--target", "n3-1000", "--modules-only",
                 "--out", str(bad_out)],
                env=dict(env, CC=str(fake), READELF=str(fake_readelf)),
                capture_output=True, text=True,
            )
            self.assertEqual(r.returncode, 1)
            self.assertIn("vermagic mismatch", r.stderr)


HARNESS_TEMPLATE = r"""
#define ENFORCE_VAL "0"
#define VERMAGIC "test-vermagic"
#include "@SOURCE@"

extern int printf(const char *, ...);

struct cred { int usage; int pad; };
struct file { int dummy; };

static struct cred fake_cred;
static struct cred old_cred;
static struct file fake_file;

static int prep_null;
static ssize_t write_ret;
static int close_ret;
static int open_err;

static int prep_calls, override_calls, revert_calls, open_calls, write_calls, close_calls, put_calls;
static int bad_write_args;
static int bad_override;
static int bad_revert;
static int bad_put;
static int events[16], event_count;

static void event(int n) { if (event_count < 16) events[event_count++] = n; }

static int path_ok(const char *s)
{
	const char *want = "/sys/fs/selinux/enforce";
	while (*want)
		if (*s++ != *want++)
			return 0;
	return *s == 0;
}

struct cred *prepare_kernel_cred(void *daemon)
{
	prep_calls++;
	if (daemon != 0) bad_write_args++;
	if (prep_null) return 0;
	fake_cred.usage = 1;
	return &fake_cred;
}

const struct cred *override_creds(const struct cred *new)
{
	struct cred *cred = (struct cred *)new;
	override_calls++;
	if (new != &fake_cred) bad_override++;
	cred->usage++;
	event(1);
	return &old_cred;
}

void revert_creds(const struct cred *old)
{
	revert_calls++;
	if (old != &old_cred) bad_revert++;
	fake_cred.usage--;
	event(2);
}

void __put_cred(struct cred *cred)
{
	put_calls++;
	if (cred != &fake_cred) bad_put++;
	if (cred->usage != 0) bad_put++;
	event(3);
}

struct file *filp_open(const char *filename, int flags, unsigned short mode)
{
	open_calls++;
	if (flags != O_WRONLY || mode != 0) bad_write_args++;
	if (!path_ok(filename)) bad_write_args++;
	event(4);
	if (open_err) return (struct file *)(long)open_err;
	return &fake_file;
}

int filp_close(struct file *filp, void *id)
{
	close_calls++;
	if (filp != &fake_file || id != 0) bad_write_args++;
	event(5);
	return close_ret;
}

ssize_t kernel_write(struct file *file, const void *buf, size_t count, loff_t *pos)
{
	const char *p = (const char *)buf;
	write_calls++;
	if (file != &fake_file || count != 1 || *pos != 0 || p[0] != '0' || p[1] != 0)
		bad_write_args++;
	event(6);
	return write_ret;
}

static int streq(const char *a, const char *b)
{
	while (*a && *a == *b) { a++; b++; }
	return *a == *b;
}

static void reset(void)
{
	prep_null = 0;
	write_ret = 1;
	close_ret = 0;
	open_err = 0;
	prep_calls = override_calls = revert_calls = open_calls = write_calls = close_calls = put_calls = 0;
	bad_write_args = bad_override = bad_revert = bad_put = 0;
	event_count = 0;
	fake_cred.usage = 0;
	old_cred.usage = 123;
}

static int fail(const char *msg)
{
	printf("FAIL: %s\n", msg);
	return 1;
}

int main(int argc, char **argv)
{
	if (argc != 2) return fail("bad args");
	const char *mode = argv[1];

	if (streq(mode, "success")) {
		int ret;
		reset();
		ret = n3_init();
		if (ret != -125) return fail("return not -ECANCELED");
		if (prep_calls != 1 || override_calls != 1 || revert_calls != 1 ||
		    open_calls != 1 || write_calls != 1 || close_calls != 1 || put_calls != 1)
			return fail("call counts");
		if (fake_cred.usage != 0) return fail("cred usage");
		if (bad_write_args || bad_override || bad_revert || bad_put) return fail("bad args");
		if (event_count != 6 || events[0] != 1 || events[1] != 4 || events[2] != 6 ||
		    events[3] != 5 || events[4] != 2 || events[5] != 3)
			return fail("event order");
		return 0;
	}
	if (streq(mode, "open_error")) {
		int ret;
		reset();
		open_err = -13;
		ret = n3_init();
		if (ret != -13) return fail("return not open errno");
		if (write_calls != 0 || close_calls != 0) return fail("unexpected write/close");
		if (override_calls != 1 || revert_calls != 1 || put_calls != 1) return fail("cleanup");
		if (fake_cred.usage != 0 || bad_override || bad_revert || bad_put) return fail("cred cleanup");
		return 0;
	}
	if (streq(mode, "write_error")) {
		int ret;
		reset();
		write_ret = -13;
		ret = n3_init();
		if (ret != -13) return fail("return not write errno");
		if (close_calls != 1 || revert_calls != 1 || put_calls != 1) return fail("cleanup");
		if (fake_cred.usage != 0 || bad_write_args) return fail("bad cleanup");
		if (event_count != 6 || events[2] != 6 || events[3] != 5 ||
		    events[4] != 2 || events[5] != 3)
			return fail("close before revert/put");
		return 0;
	}
	if (streq(mode, "short_write")) {
		int ret;
		reset();
		write_ret = 0;
		ret = n3_init();
		if (ret != -5) return fail("return not -EIO");
		if (close_calls != 1 || revert_calls != 1 || put_calls != 1) return fail("cleanup");
		if (fake_cred.usage != 0) return fail("cred cleanup");
		return 0;
	}
	if (streq(mode, "close_error")) {
		int ret;
		reset();
		write_ret = 1;
		close_ret = -5;
		ret = n3_init();
		if (ret != -5) return fail("return not close errno");
		if (revert_calls != 1 || put_calls != 1) return fail("cleanup");
		if (fake_cred.usage != 0) return fail("cred cleanup");
		return 0;
	}
	if (streq(mode, "close_positive")) {
		int ret;
		reset();
		write_ret = 1;
		close_ret = 1;
		ret = n3_init();
		if (ret != -5) return fail("positive close not mapped to -EIO");
		if (revert_calls != 1 || put_calls != 1) return fail("cleanup");
		if (fake_cred.usage != 0) return fail("cred cleanup");
		return 0;
	}
	if (streq(mode, "prep_null")) {
		int ret;
		reset();
		prep_null = 1;
		ret = n3_init();
		if (ret != -12) return fail("return not -ENOMEM");
		if (override_calls != 0 || revert_calls != 0 || open_calls != 0 ||
		    write_calls != 0 || close_calls != 0 || put_calls != 0)
			return fail("unexpected calls");
		return 0;
	}
	if (streq(mode, "put_ref")) {
		reset();
		fake_cred.usage = 2;
		n3_put_cred(&fake_cred);
		if (fake_cred.usage != 1 || put_calls != 0)
			return fail("decrement to 1 called __put_cred");
		n3_put_cred(&fake_cred);
		if (fake_cred.usage != 0 || put_calls != 1)
			return fail("decrement to 0 did not call __put_cred");
		n3_put_cred(0);
		if (put_calls != 1) return fail("NULL called __put_cred");
		return 0;
	}
	return fail("unknown mode");
}
"""


@unittest.skipUnless(_tool("clang"), "clang not available")
class ModuleBehaviorTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.clang = _tool("clang")
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        source = Path(cls.tmp.name) / "harness.c"
        source.write_text(HARNESS_TEMPLATE.replace("@SOURCE@", SOURCE.as_posix()))
        cls.binary = Path(cls.tmp.name) / "harness"
        result = subprocess.run(
            [
                cls.clang,
                "-O2",
                "-ffreestanding",
                "-fno-builtin",
                "-o",
                str(cls.binary),
                str(source),
            ],
            capture_output=True,
            text=True,
        )
        if result.returncode != 0:
            raise AssertionError("host harness compile failed:\n" + result.stderr)

    def run_mode(self, mode: str) -> None:
        result = subprocess.run(
            [str(self.binary), mode], capture_output=True, text=True
        )
        self.assertEqual(
            result.returncode,
            0,
            f"{mode}: {result.stdout.strip()} {result.stderr.strip()}",
        )

    def test_success_returns_ecanceled_and_releases_cred(self):
        self.run_mode("success")

    def test_open_error_still_cleans_up(self):
        self.run_mode("open_error")

    def test_write_error_still_closes_and_cleans_up(self):
        self.run_mode("write_error")

    def test_short_write_maps_to_eio(self):
        self.run_mode("short_write")

    def test_close_error_is_reported(self):
        self.run_mode("close_error")

    def test_positive_close_error_maps_to_eio(self):
        self.run_mode("close_positive")

    def test_prepare_kernel_cred_failure_returns_enomem(self):
        self.run_mode("prep_null")

    def test_put_cred_only_decrements_and_calls_on_zero(self):
        self.run_mode("put_ref")


CRED_PROBE_SOURCE = r"""
#include <linux/cred.h>
#include <linux/atomic.h>

char probe_sizeof_cred[sizeof(struct cred)];
char probe_alignof_cred[__alignof__(struct cred)];
char probe_offset_usage[__builtin_offsetof(struct cred, usage) + 1];
char probe_sizeof_usage[sizeof(((struct cred *)0)->usage)];
char probe_sizeof_atomic_t[sizeof(atomic_t)];
char probe_offset_counter[__builtin_offsetof(atomic_t, counter) + 1];

#ifdef CONFIG_DEBUG_CREDENTIALS
#error CONFIG_DEBUG_CREDENTIALS must be absent for the inline cleanup assumption
#endif
#ifdef RANDSTRUCT_PLUGIN
#error RANDSTRUCT_PLUGIN must be absent for the inline cleanup assumption
#endif
#ifdef CONFIG_GCC_PLUGIN_RANDSTRUCT
#error CONFIG_GCC_PLUGIN_RANDSTRUCT must be absent for the inline cleanup assumption
#endif

static inline void probe_put_cred(const struct cred *_cred)
{
	struct cred *cred = (struct cred *)_cred;
	if (cred) {
		validate_creds(cred);
		if (atomic_dec_and_test(&(cred)->usage))
			__put_cred(cred);
	}
}

void probe_use(const struct cred *c) { probe_put_cred(c); }
"""


@unittest.skipUnless(_tool("clang"), "clang not available")
class TargetCredHeaderTest(unittest.TestCase):
    """Optional real-kheaders cred layout checks; skipped without artifacts."""

    def test_cred_layout_and_put_cred_header(self):
        targets = [
            (name, os.environ[name], vermagic)
            for name, vermagic in KHEADERS_ENV.items()
            if os.environ.get(name)
        ]
        generic = os.environ.get("OPENDJI_KHEADERS")
        if generic:
            targets.append(("OPENDJI_KHEADERS", generic, None))
        if not targets:
            self.skipTest(
                "set OPENDJI_KHEADERS_N3_0900/N3_1000/N3_1100/N3_1300/G3_1400/G3_1600 "
                "(or OPENDJI_KHEADERS) to run real kheaders cred layout checks"
            )

        clang = _tool("clang")
        for name, path, expected_vermagic in targets:
            with self.subTest(target=name), tempfile.TemporaryDirectory() as d:
                tmp = Path(d)
                headers = tmp / "headers"
                bkm.extract_kheaders_archive(Path(path), headers)
                if expected_vermagic is not None:
                    info = bkm.target_facts(Path(path))
                    self.assertEqual(
                        info["modinfo"]["vermagic"], expected_vermagic
                    )

                cred_h = (headers / "include/linux/cred.h").read_text(
                    errors="replace"
                )
                self.assertIn("static inline void put_cred", cred_h)
                self.assertIn("atomic_dec_and_test(&(cred)->usage)", cred_h)
                self.assertIn("__put_cred(cred)", cred_h)
                autoconf = (headers / "include/generated/autoconf.h").read_text(
                    errors="replace"
                )
                self.assertNotIn("#define CONFIG_DEBUG_CREDENTIALS", autoconf)
                self.assertNotIn("#define CONFIG_GCC_PLUGIN_RANDSTRUCT", autoconf)

                probe = tmp / "probe.c"
                probe.write_text(CRED_PROBE_SOURCE)
                obj = tmp / "probe.o"
                cmd = [
                    clang,
                    *bkm.compiler_flags(clang, headers, "cred_probe"),
                    "-c",
                    str(probe),
                    "-o",
                    str(obj),
                ]
                result = subprocess.run(cmd, capture_output=True, text=True)
                if result.returncode != 0:
                    raise AssertionError(
                        f"{name}: cred probe compile failed:\n"
                        + (result.stderr or result.stdout)
                    )
                probe_elf = bkm.ELFFile(obj)
                sizes = {
                    symbol.name: symbol.size
                    for symbol in probe_elf.symbols
                    if symbol.name.startswith("probe_")
                }
                self.assertEqual(sizes.get("probe_sizeof_cred"), 168)
                self.assertEqual(sizes.get("probe_alignof_cred"), 8)
                self.assertEqual(sizes.get("probe_offset_usage"), 1)
                self.assertEqual(sizes.get("probe_sizeof_usage"), 4)
                self.assertEqual(sizes.get("probe_sizeof_atomic_t"), 4)
                self.assertEqual(sizes.get("probe_offset_counter"), 1)
                undef = {
                    symbol.name
                    for symbol in probe_elf.symbols
                    if symbol.shndx == 0 and symbol.name
                }
                self.assertEqual(undef, {"__put_cred"})


if __name__ == "__main__":
    unittest.main()
