"""Host tests for the codec ABI header, ioctl logger and log decoder."""
from __future__ import annotations

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
FIELD = ROOT / "tools" / "field"
if str(FIELD) not in sys.path:
    sys.path.insert(0, str(FIELD))

import n3_codec_log as c  # noqa: E402


class DecoderTests(unittest.TestCase):
    def test_enc_init_par_offsets(self):
        b = bytearray(36)
        b[0:4] = (640).to_bytes(4, "little")
        b[4:8] = (288).to_bytes(4, "little")
        b[8:12] = (50).to_bytes(4, "little")
        b[12:16] = (1).to_bytes(4, "little")
        b[24:28] = (200).to_bytes(4, "little")
        b[32] = 1
        d = c.decode_enc_init_par(bytes(b))
        self.assertTrue(d["valid"])
        self.assertEqual(d["enc_width"], 640)
        self.assertEqual(d["enc_height"], 288)
        self.assertEqual(d["frame_rate"], 50)
        self.assertEqual(d["slice_cfg_cnt"], 1)
        self.assertEqual(d["drv_work_mode"], 200)
        self.assertTrue(d["slice_rdy_check_enable"])
        self.assertFalse(c.decode_enc_init_par(bytes(b[:12]))["valid"])

    def test_cmd_node_offsets_and_truncation(self):
        b = bytearray(264)
        b[0:4] = (7).to_bytes(4, "little")
        b[8:16] = (0x1122334455667788).to_bytes(8, "little")
        b[16:24] = (100).to_bytes(8, "little")
        b[32:36] = (1).to_bytes(4, "little")
        b[44:48] = (3).to_bytes(4, "little")
        b[60:64] = (10).to_bytes(4, "little")
        b[120:124] = (160).to_bytes(4, "little")
        b[128:136] = (1000).to_bytes(8, "little")
        b[248:256] = (9000).to_bytes(8, "little")
        b[256:260] = (1).to_bytes(4, "little")
        d = c.decode_cmd_node(bytes(b))
        self.assertTrue(d["valid"])
        self.assertEqual(d["inst_id"], 7)
        self.assertEqual(d["enc_num"], 0x1122334455667788)
        self.assertEqual(d["send_otc_us"], 100)
        self.assertEqual(d["hardlink_enable"], 1)
        self.assertEqual(d["ctx_id_mask_h264"], 3)
        self.assertEqual(d["irq_slice_size"][0], 10)
        self.assertEqual(d["irq_slice_size"][15], 160)
        self.assertEqual(d["irq_slice_pts"][0], 1000)
        self.assertEqual(d["irq_slice_pts"][15], 9000)
        self.assertEqual(d["irq_status"], 1)
        self.assertFalse(c.decode_cmd_node(bytes(b[:200]))["valid"])

    def test_ion_alloc_and_custom_get_pa(self):
        a = bytearray(32)
        a[0:8] = (1116000).to_bytes(8, "little")
        a[8:16] = (4096).to_bytes(8, "little")
        a[16:20] = (0xff04).to_bytes(4, "little")
        a[20:24] = (0).to_bytes(4, "little")
        a[24:28] = (5).to_bytes(4, "little", signed=True)
        da = c.decode_ion_alloc(bytes(a))
        self.assertTrue(da["valid"])
        self.assertEqual(da["len"], 1116000)
        self.assertEqual(da["align"], 4096)
        self.assertEqual(da["heap_id_mask"], 0xff04)
        self.assertEqual(da["handle"], 5)

        inner_pre = bytearray(24)
        inner_pre[0:4] = (12).to_bytes(4, "little")
        inner_post = bytearray(inner_pre)
        inner_post[8:16] = (0x12345000).to_bytes(8, "little")
        outer = bytearray(16)
        outer[0:4] = (c.ION_CUSTOM_GET_PA).to_bytes(4, "little")
        outer[8:16] = (0x7000).to_bytes(8, "little")
        rec = c.parse_log_line(
            "odji_ioctl v=1 ts_ns=10 pid=1 tid=2 fd=3 path=/dev/ion "
            "req=0xc0104906 arg=0x1000 ret=0 pre=" + outer.hex() +
            " post=" + outer.hex() + " inner_pre=" + inner_pre.hex() +
            " inner_post=" + inner_post.hex())
        self.assertIsNotNone(rec)
        d = c.decode_record(rec)
        self.assertEqual(d["ioctl_name"], "ION_CUSTOM")
        gc = d["decoded"]["ion_custom"]
        self.assertTrue(gc["valid"])
        self.assertEqual(gc["cmd"], c.ION_CUSTOM_GET_PA)
        self.assertEqual(gc["get_pa_pre"]["share_fd"], 12)
        self.assertEqual(gc["get_pa_post"]["phys_addr"], 0x12345000)
        self.assertEqual(gc["get_pa_post"]["share_fd"], 12)
        json.dumps(d)  # decoded records are JSON-serializable for the CLI
        self.assertNotIn("pre", d)
        self.assertEqual(d["inner_pre_hex"], inner_pre.hex())

    def test_cdma_ioctl_names_and_values(self):
        rec = c.parse_log_line(
            "odji_ioctl v=1 req=0x80086309 arg=0x1000 ret=0 pre=0000000000000000 "
            "post=0080347300000000 inner_pre=- inner_post=-")
        d = c.decode_record(rec)
        self.assertEqual(d["ioctl_name"], "CDMA_GET_AVC_CHAIN_ADDR")
        self.assertEqual(d["decoded"]["avc_chain_bus_addr"], 0x73348000)
        rec = c.parse_log_line(
            "odji_ioctl v=1 req=0x8008630a arg=0x1000 ret=0 pre=00000000 "
            "post=00000100 inner_pre=- inner_post=-")
        d = c.decode_record(rec)
        self.assertEqual(d["ioctl_name"], "CDMA_GET_AVC_CHAIN_SIZE")
        self.assertEqual(d["decoded"]["avc_chain_buf_size"], 0x10000)
        rec = c.parse_log_line(
            "odji_ioctl v=1 req=0x80086311 arg=0x1000 ret=0 pre=00000000 "
            "post=20000000 inner_pre=- inner_post=-")
        d = c.decode_record(rec)
        self.assertEqual(d["ioctl_name"], "CDMA_RESERVE_AVC_CHAIN")
        self.assertEqual(d["decoded"]["u32"], 32)
        for req, name in ((0x80086301, "CDMA_GET_REG_BASE"),
                          (0x80086302, "CDMA_GET_REG_SIZE"),
                          (0x80086312, "CDMA_RELEASE_AVC_CHAIN")):
            self.assertEqual(c.CDMA_IOCTLS[req], name)

    def test_unknown_and_short_records_are_safe(self):
        rec = c.parse_log_line("odji_ioctl v=1 req=0xdeadbeef arg=0x1 ret=-1 pre=- post=- inner_pre=- inner_post=-")
        d = c.decode_record(rec)
        self.assertEqual(d["ioctl_name"], "UNKNOWN")
        self.assertNotIn("decoded", d)
        rec2 = c.parse_log_line("odji_ioctl v=1 req=0x40086104 ret=-1 pre=00 post=00")
        self.assertFalse(c.decode_record(rec2)["decoded"]["enc_init_par"]["valid"])
        self.assertIsNone(c.parse_log_line("# comment"))


class BuildAndLoggerTests(unittest.TestCase):
    def setUp(self):
        self.gcc = shutil.which("gcc")
        self.clang = shutil.which("clang")

    def test_codec_abi_c_test(self):
        if not self.gcc:
            self.skipTest("gcc not available")
        src = ROOT / "sdr" / "test_codec_abi.c"
        with tempfile.TemporaryDirectory() as td:
            exe = Path(td) / "test_codec_abi"
            subprocess.run([self.gcc, "-O2", "-Wall", "-Wextra", "-I", str(ROOT / "sdr"),
                            str(src), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], check=True, capture_output=True, text=True)
            self.assertIn("ALL PASS", out.stdout)

    def test_logger_interposes_host_ioctl_and_decodes(self):
        if not self.gcc:
            self.skipTest("gcc not available")
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            lib = td / "libodji_ioctl_logger.so"
            subprocess.run([self.gcc, "-O2", "-Wall", "-Wextra", "-shared", "-fPIC",
                            "-I", str(ROOT / "sdr"),
                            str(ROOT / "sdr" / "codec_ioctl_logger.c"),
                            "-ldl", "-o", str(lib)], check=True)
            init = bytearray(36)
            init[0:4] = (640).to_bytes(4, "little")
            init[4:8] = (288).to_bytes(4, "little")
            init[8:12] = (50).to_bytes(4, "little")
            init[32] = 1
            inner = bytearray(24)
            inner[0:4] = (12).to_bytes(4, "little")
            outer = bytearray(16)
            outer[0:4] = (c.ION_CUSTOM_GET_PA).to_bytes(4, "little")
            outer[8:16] = (0x7000).to_bytes(8, "little")
            helper = td / "helper.c"
            helper.write_text(
                "#include <fcntl.h>\n"
                "#include <string.h>\n"
                "#include <sys/ioctl.h>\n"
                "#include <unistd.h>\n"
                "int main(void) {\n"
                "  int fd = open(\"/dev/null\", O_RDONLY);\n"
                "  if (fd < 0) return 2;\n"
                "  unsigned char init[36] = {0};\n"
                + "  init[0]=0x80; init[1]=0x02; init[2]=0; init[3]=0;\n"
                + "  init[4]=0x20; init[5]=0x01; init[8]=50; init[32]=1;\n"
                + "  (void)ioctl(fd, 0x40086104u, init);\n"
                + "  unsigned char outer[16] = {0}; unsigned char inner[24] = {0};\n"
                + "  unsigned int pa_cmd = 0xc018490au; memcpy(outer, &pa_cmd, 4);\n"
                + "  memset(inner, 0, sizeof inner); inner[0]=12;\n"
                + "  unsigned long arg = (unsigned long)(void *)inner; memcpy(outer+8, &arg, 8);\n"
                + "  (void)ioctl(fd, 0xc0104906u, outer);\n"
                + "  close(fd); return 0;\n"
                "}\n")
            exe = td / "helper"
            subprocess.run([self.gcc, "-O2", "-Wall", "-Wextra", str(helper), "-o", str(exe)], check=True)
            log = td / "ioctl.log"
            env = dict(os.environ)
            env["LD_PRELOAD"] = str(lib)
            env["ODJI_IOCTL_LOG"] = str(log)
            subprocess.run([str(exe)], env=env, check=True)
            lines = log.read_text().splitlines()
            recs = c.decode_lines(lines)
            self.assertTrue(recs, "logger produced no records")
            init_recs = [r for r in recs if r.get("req") == 0x40086104]
            self.assertEqual(len(init_recs), 1)
            r = init_recs[0]
            self.assertEqual(r["path"], "/dev/null")
            self.assertEqual(r["decoded"]["enc_init_par"]["enc_width"], 640)
            self.assertEqual(r["decoded"]["enc_init_par"]["enc_height"], 288)
            self.assertEqual(r["decoded"]["enc_init_par"]["frame_rate"], 50)
            self.assertTrue(r["decoded"]["enc_init_par"]["slice_rdy_check_enable"])
            self.assertEqual(r["pre_hex"], init.hex())
            self.assertEqual(r["post_hex"], init.hex())
            custom = [r for r in recs if r.get("req") == 0xc0104906]
            self.assertEqual(len(custom), 1)
            gc = custom[0]["decoded"]["ion_custom"]
            self.assertEqual(gc["cmd"], c.ION_CUSTOM_GET_PA)
            self.assertEqual(gc["get_pa_pre"]["share_fd"], 12)
            self.assertEqual(gc["get_pa_post"]["share_fd"], 12)

    def test_logger_aarch64_android_compile_if_ndk(self):
        ndk_env = (os.environ.get("ANDROID_NDK_ROOT") or
                   os.environ.get("ANDROID_NDK_HOME") or
                   os.environ.get("ODJI_ANDROID_NDK"))
        if not ndk_env:
            self.skipTest("set ANDROID_NDK_ROOT/ANDROID_NDK_HOME for the Android compile check")
        ndk = Path(ndk_env) / "toolchains" / "llvm" / "prebuilt" / "linux-x86_64"
        clang = ndk / "bin" / "clang"
        if not clang.exists():
            self.skipTest("NDK clang not available at the configured path")
        with tempfile.TemporaryDirectory() as td:
            out = Path(td) / "libodji_ioctl_logger.so"
            subprocess.run([str(clang), "--target=aarch64-linux-android28",
                            f"--sysroot={ndk / 'sysroot'}", "-O2", "-Wall", "-Wextra",
                            "-shared", "-fPIC", "-I", str(ROOT / "sdr"),
                            str(ROOT / "sdr" / "codec_ioctl_logger.c"),
                            "-ldl", "-o", str(out)], check=True)
            self.assertTrue(out.exists())


if __name__ == "__main__":
    unittest.main()
