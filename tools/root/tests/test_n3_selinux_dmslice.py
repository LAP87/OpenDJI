"""Host-side tests for n3_selinux_dmslice pure parsing/mountinfo helpers.

Compiles and runs test_n3_selinux_dmslice.c with the available host C compiler
and compiles n3_selinux_dmslice.c host-side to check warnings and alignment
asserts. No device, device-mapper or cross toolchain is needed.
"""
import os
import shutil
import subprocess
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def host_compilers():
    cc = os.environ.get("CC")
    candidates = []
    if cc:
        candidates.append(cc)
    for name in ("gcc", "clang"):
        path = shutil.which(name)
        if path and path not in candidates:
            candidates.append(path)
    return candidates


class DmsliceHostTests(unittest.TestCase):
    def run_cmd(self, cmd):
        proc = subprocess.run(cmd, capture_output=True, text=True)
        if proc.returncode != 0:
            self.fail(f"command failed ({proc.returncode}): {' '.join(cmd)}\n"
                      f"stdout:\n{proc.stdout}\nstderr:\n{proc.stderr}")
        return proc

    def test_pure_helpers(self):
        ccs = host_compilers()
        if not ccs:
            self.skipTest("no host C compiler (gcc/clang) found")
        src = os.path.join(HERE, "test_n3_selinux_dmslice.c")
        with tempfile.TemporaryDirectory() as d:
            for i, cc in enumerate(ccs):
                exe = os.path.join(d, f"test_dmslice_{i}")
                self.run_cmd([cc, "-O2", "-Wall", "-Wextra", "-Werror",
                              "-std=c11", src, "-o", exe])
                proc = self.run_cmd([exe])
                self.assertIn("ok:", proc.stdout)

    def test_dmslice_source_compiles_host(self):
        ccs = host_compilers()
        if not ccs:
            self.skipTest("no host C compiler (gcc/clang) found")
        src = os.path.join(ROOT, "n3_selinux_dmslice.c")
        with tempfile.TemporaryDirectory() as d:
            for i, cc in enumerate(ccs):
                obj = os.path.join(d, f"dmslice_{i}.o")
                self.run_cmd([cc, "-c", "-O2", "-Wall", "-Wextra", "-Werror",
                              "-Wcast-align", "-std=gnu11", src, "-o", obj])


if __name__ == "__main__":
    unittest.main()
