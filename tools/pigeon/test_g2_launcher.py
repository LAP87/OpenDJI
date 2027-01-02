#!/usr/bin/env python3
"""Host-only tests for the G2 Pigeon bringup/launcher transport selection.

Uses a mock `adb` executable; no device or hardware is touched.
"""

from __future__ import annotations

import json
import os
import shutil
import stat
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

_REPO_ROOT = Path(__file__).resolve().parents[2]
_SDR_DIR = _REPO_ROOT / "sdr"
_G2_START = _SDR_DIR / "g2_analog_start.sh"
_BRINGUP = _SDR_DIR / "pigeon_bringup.py"
_THIS_DIR = Path(__file__).resolve().parent
if str(_THIS_DIR) not in sys.path:
    sys.path.insert(0, str(_THIS_DIR))
import pigeon_rf_nvram_gain as rng


def _make_synthetic_rf_nvram() -> bytes:
    data = bytearray(rng.RF_NVRAM_SIZE)
    data[:4] = rng.RF_NVRAM_MAGIC
    data[-16:-12] = rng.RF_NVRAM_MAGIC
    for group, off in rng.ladder_offsets():
        base = 0x10 if group == "A" else 0x20
        struct.pack_into(f"<{rng.LADDER_ROWS}I", data, off, *[base + i for i in range(rng.LADDER_ROWS)])
    crc = rng.crc16(data[rng.CRC_START:rng.CRC_OFFSET])
    struct.pack_into("<H", data, rng.CRC_OFFSET, crc)
    return bytes(data)


def _make_mock_adb(tmp_path: Path, log_file: Path) -> Path:
    adb_path = tmp_path / "adb"
    script = f"""#!/usr/bin/env python3
import json
import sys
from pathlib import Path

args = sys.argv[1:]
with Path({str(log_file)!r}).open("a", encoding="utf-8") as fh:
    fh.write(json.dumps({{"args": args}}) + "\\n")

tid = None
i = 0
while i < len(args):
    if args[i] in ("-t", "-s") and i + 1 < len(args):
        if args[i] == "-t":
            tid = args[i + 1]
        i += 2
        continue
    break
rest = args[i:]

if rest and rest[0] == "devices":
    # Same serial on both DJI units: only transport_id identifies the G2.
    print("List of devices attached")
    print("987654321ABCDEF device usb:3-1 product:e3t_zv300 model:Android_NATIVE_on_E3T_zv300 device:e3t_zv300 transport_id:15")
    print("987654321ABCDEF device usb:1-2 product:e3t_zv900 model:Android_NATIVE_on_E3T_zv900 device:e3t_zv900 transport_id:12")
    print("adb-phone device product:lineage_alioth model:M2012K11AG device:alioth transport_id:2")
    sys.exit(0)

if rest and rest[0] == "push":
    sys.exit(0)

if rest and rest[0] == "pull":
    import os
    src = rest[1] if len(rest) > 1 else ""
    dst = rest[2] if len(rest) > 2 else ""
    sample = os.environ.get("MOCK_RF_NVRAM")
    if sample and src == "/cali/sdr/nvram/rf_nvram.bin" and dst:
        Path(dst).write_bytes(Path(sample).read_bytes())
    sys.exit(0)

if rest and rest[0] == "shell":
    cmd = " ".join(rest[1:])
    if "getprop ro.product.device" in cmd:
        print({{"12": "e3t_zv900", "15": "e3t_zv300", "2": "alioth"}}.get(tid or "", ""))
        sys.exit(0)
    if "idProduct" in cmd and "5002" in cmd:
        print("/dev/bus/usb/002/003")
        sys.exit(0)
    if "cat /data/local/tmp/odji/frames" in cmd:
        print("frames=1 health=1")
        sys.exit(0)
    sys.exit(0)

sys.exit(0)
"""
    adb_path.write_text(script, encoding="utf-8")
    adb_path.chmod(adb_path.stat().st_mode | stat.S_IXUSR | stat.S_IRUSR)
    return adb_path


def _read_log(log_file: Path) -> list[list[str]]:
    if not log_file.exists():
        return []
    return [json.loads(line)["args"] for line in log_file.read_text(encoding="utf-8").splitlines() if line]


def _prepare_g2_sandbox(tmp_path: Path) -> Path:
    repo = tmp_path / "repo"
    sdr = repo / "sdr"
    mods = repo / "mods" / "build"
    sdr.mkdir(parents=True)
    mods.mkdir(parents=True)
    for src, dst in (
        (_G2_START, sdr / "g2_analog_start.sh"),
        (_BRINGUP, sdr / "pigeon_bringup.py"),
        (_THIS_DIR / "pigeon_rf_nvram_gain.py", repo / "tools" / "pigeon" / "pigeon_rf_nvram_gain.py"),
    ):
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
        dst.chmod(dst.stat().st_mode | stat.S_IXUSR)
    for name in ("pigeon_adb", "pigeon_sdr_daemon", "pigeon_iq_tx", "pigeon_rta7_hook.bin"):
        (sdr / name).write_bytes(b"STUB_" + name.encode())
        (sdr / name).chmod(0o755)
    for name in ("libodji_loader.so", "mod_display_hook.so", "mod_sdr_view.so", "mod_g2_video0.so"):
        (mods / name).write_bytes(b"STUB_" + name.encode())
    return repo


class TestG2Launcher(unittest.TestCase):
    def test_status_transport_flag_uses_adb_t(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = _make_mock_adb(tmp, log_file)
            repo = _prepare_g2_sandbox(tmp)
            env = {**os.environ, "ADB": str(mock_adb)}
            res = subprocess.run(
                [str(repo / "sdr" / "g2_analog_start.sh"), "--status", "--transport", "12"],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            entries = _read_log(log_file)
            self.assertTrue(entries)
            for args in entries:
                self.assertEqual(args[:3], ["-t", "12", "shell"], args)

    def test_auto_discovery_skips_e3t_zv300_on_shared_serial(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = _make_mock_adb(tmp, log_file)
            repo = _prepare_g2_sandbox(tmp)
            env = {**os.environ, "ADB": str(mock_adb)}
            # ADB_CUSTOM is keyed off the ADB variable being set.  Unset it so
            # the script performs its own e3t_zv900 discovery.
            env.pop("ADB")
            env["PATH"] = str(tmp) + os.pathsep + env.get("PATH", "")
            res = subprocess.run(
                [str(repo / "sdr" / "g2_analog_start.sh"), "--status"],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            entries = _read_log(log_file)
            probing = [a for a in entries if a[:1] == ["-t"] and "getprop ro.product.device" in " ".join(a)]
            self.assertEqual({a[1] for a in probing}, {"15", "12", "2"})
            status_calls = [a for a in entries if "analog.status" in a[-1]]
            self.assertTrue(status_calls)
            for args in status_calls:
                self.assertEqual(args[:2], ["-t", "12"], args)

    def test_custom_adb_preserved_with_serial(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = _make_mock_adb(tmp, log_file)
            repo = _prepare_g2_sandbox(tmp)
            env = {**os.environ, "ADB": str(mock_adb)}
            res = subprocess.run(
                [str(repo / "sdr" / "g2_analog_start.sh"), "--status", "--serial", "SHARED123"],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            entries = _read_log(log_file)
            self.assertTrue(entries)
            for args in entries:
                self.assertEqual(args[:3], ["-s", "SHARED123", "shell"], args)

    def test_pigeon_bringup_transport_dry_run(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = _make_mock_adb(tmp, log_file)
            normal = tmp / "normal.img"
            normal.write_bytes(b"NORMAL")
            env = {**os.environ, "PATH": str(tmp) + os.pathsep + os.environ.get("PATH", "")}
            res = subprocess.run(
                ["python3", str(_BRINGUP), "-t", "12", "--normal", str(normal), "--dry-run"],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            entries = _read_log(log_file)
            self.assertTrue(entries)
            for args in entries:
                self.assertEqual(args[:2], ["-t", "12"], args)
            self.assertTrue(any("getprop ro.product.device" in a[-1] for a in entries))

    def test_pigeon_bringup_rf_nvram_dry_run_uses_volatile_copy(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = _make_mock_adb(tmp, log_file)
            normal = tmp / "normal.img"
            normal.write_bytes(b"NORMAL")
            rf = tmp / "rf_nvram_fixed.bin"
            rf.write_bytes(_make_synthetic_rf_nvram())
            env = {**os.environ, "PATH": str(tmp) + os.pathsep + os.environ.get("PATH", "")}
            res = subprocess.run(
                ["python3", str(_BRINGUP), "-t", "12", "--normal", str(normal),
                 "--rf-nvram", str(rf), "--dry-run"],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            self.assertIn("CRC ok", res.stdout)
            self.assertIn("fastboot flash modem-rf_nvram /data/local/tmp/rf_nvram_volatile.bin", res.stdout)
            self.assertNotIn("/cali/sdr/nvram/rf_nvram.bin", res.stdout)

    def test_pigeon_bringup_rejects_bad_rf_nvram(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            _make_mock_adb(tmp, log_file)
            normal = tmp / "normal.img"
            normal.write_bytes(b"NORMAL")
            bad = bytearray(_make_synthetic_rf_nvram())
            bad[rng.CRC_OFFSET] ^= 0xFF
            rf = tmp / "bad_rf_nvram.bin"
            rf.write_bytes(bytes(bad))
            env = {**os.environ, "PATH": str(tmp) + os.pathsep + os.environ.get("PATH", "")}
            res = subprocess.run(
                ["python3", str(_BRINGUP), "-t", "12", "--normal", str(normal),
                 "--rf-nvram", str(rf), "--dry-run"],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertNotEqual(res.returncode, 0, res.stdout)
            self.assertIn("checksum mismatch", res.stderr + res.stdout)

    def test_launcher_rf_gain_pulls_patches_and_passes_rf_nvram(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            _make_mock_adb(tmp, log_file)
            repo = _prepare_g2_sandbox(tmp)
            patch_tool = repo / "tools" / "pigeon" / "pigeon_patch_analog.py"
            patch_tool.write_text("import sys\nsys.exit(0)\n", encoding="utf-8")
            argv_file = tmp / "bringup_argv.json"
            bringup_stub = repo / "sdr" / "pigeon_bringup.py"
            bringup_stub.write_text(
                "import json, sys\n"
                f"with open({str(argv_file)!r}, 'w') as fh:\n"
                "    json.dump(sys.argv[1:], fh)\n",
                encoding="utf-8",
            )
            vendor = tmp / "vendor"
            vendor.mkdir()
            out_imgs = tmp / "imgs"
            stock_rf = tmp / "rf_nvram_stock_mock.bin"
            stock_rf.write_bytes(_make_synthetic_rf_nvram())
            env = {**os.environ, "ADB": str(tmp / "adb"), "MOCK_RF_NVRAM": str(stock_rf)}
            res = subprocess.run(
                [
                    str(repo / "sdr" / "g2_analog_start.sh"),
                    "--transport", "12",
                    "--vendor-dir", str(vendor),
                    "--out-imgs", str(out_imgs),
                    "--rf-gain", "-50",
                    "--rf-edge", "-40",
                    "--rf-edge-level", "-70",
                ],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            entries = _read_log(log_file)
            pulls = [a for a in entries if "-t" in a and "pull" in a]
            self.assertTrue(any("rf_nvram.bin" in " ".join(a) for a in pulls), entries)
            fixed_path = out_imgs / "rf_nvram_-50_-40_-70.bin"
            self.assertTrue(fixed_path.exists(), res.stdout)
            rng.validate(fixed_path.read_bytes())
            argv = json.loads(argv_file.read_text(encoding="utf-8"))
            idx = argv.index("--rf-nvram")
            self.assertEqual(Path(argv[idx + 1]), fixed_path)

    def test_launcher_tuning_flags_reach_daemon_and_sender(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = _make_mock_adb(tmp, log_file)
            repo = _prepare_g2_sandbox(tmp)
            env = {**os.environ, "ADB": str(mock_adb)}
            res = subprocess.run(
                [
                    str(repo / "sdr" / "g2_analog_start.sh"),
                    "--skip-bringup",
                    "--transport", "12",
                    "--freq", "5804",
                    "--std", "ntsc",
                    "--halves", "90",
                    "--tx-budget", "6",
                    "--pq", "sharp",
                    "--chroma", "75",
                    "--deemph", "auto",
                    "--despiker", "neighbor",
                    "--rows", "150",
                ],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            shell_cmds = [a[-1] for a in _read_log(log_file) if len(a) >= 3 and a[2] == "shell"]
            daemon_cmds = [c for c in shell_cmds if "pigeon_sdr_daemon -d" in c]
            self.assertEqual(len(daemon_cmds), 1, shell_cmds)
            daemon = daemon_cmds[0]
            for needle in ("--ntsc", "--freq 5804", "--pq sharp", "--chroma 75",
                           "--deemph auto", "--despiker neighbor", "/dev/bus/usb/002/003"):
                self.assertIn(needle, daemon)
            self.assertTrue(any("rows %s\\n' '150'" in c and "analog.cmd" in c for c in shell_cmds))
            self.assertTrue(any("pigeon_iq_tx*)" in c and "kill -9" in c for c in shell_cmds))
            senders = [
                c for c in shell_cmds
                if "/tmp/pigeon_iq_tx 90" in c and "budget=6" in c and "base64 -d" in c
            ]
            self.assertEqual(len(senders), 1, shell_cmds)
            self.assertIn("console_hb", senders[0])
            self.assertIn("setprop ctl.stop $s", senders[0])
            self.assertIn("pkill -f '[c]onsole_hb.sh'", senders[0])

    def test_launcher_pigeon_only_skips_display_runtime(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = _make_mock_adb(tmp, log_file)
            repo = _prepare_g2_sandbox(tmp)
            env = {**os.environ, "ADB": str(mock_adb)}
            res = subprocess.run(
                [
                    str(repo / "sdr" / "g2_analog_start.sh"),
                    "--pigeon-only",
                    "--skip-bringup",
                    "--transport", "12",
                    "--freq", "5658",
                ],
                env=env, text=True, capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            shell_cmds = [a[-1] for a in _read_log(log_file) if len(a) >= 3 and a[2] == "shell"]
            self.assertFalse(any("pigeon_sdr_daemon -d" in c for c in shell_cmds), shell_cmds)
            self.assertFalse(any("mod_g2_video0.so" in c for c in shell_cmds), shell_cmds)
            self.assertFalse(any("dji_glasses" in c for c in shell_cmds), shell_cmds)
            senders = [
                c for c in shell_cmds
                if "/tmp/pigeon_iq_tx cont" in c and "wakecredit" in c
                and "credits=8" in c and "nice=-10" in c and "wnice=-15" in c
                and "budget=8" in c and "base64 -d" in c
            ]
            self.assertFalse(any("dji_audio" in c or "tinymix" in c or
                                 "/cache/mute_sound" in c for c in shell_cmds))
            self.assertEqual(len(senders), 1, shell_cmds)
            self.assertIn("dji_sys", senders[0])
            self.assertIn("Pigeon phase-I8 stream ready", res.stdout)
            self.assertNotIn("Stock restore complete", res.stdout)

    def test_launcher_impulse_despiker_flag_reaches_daemon(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = _make_mock_adb(tmp, log_file)
            repo = _prepare_g2_sandbox(tmp)
            env = {**os.environ, "ADB": str(mock_adb)}
            res = subprocess.run(
                [
                    str(repo / "sdr" / "g2_analog_start.sh"),
                    "--skip-bringup",
                    "--transport", "12",
                    "--phase-i8",
                    "--despiker", "impulse",
                ],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            shell_cmds = [a[-1] for a in _read_log(log_file) if len(a) >= 3 and a[2] == "shell"]
            daemon_cmds = [c for c in shell_cmds if "pigeon_sdr_daemon -d" in c]
            self.assertEqual(len(daemon_cmds), 1, shell_cmds)
            self.assertIn("--despiker impulse", daemon_cmds[0])

    def test_launcher_raw_strips_flag_reaches_daemon(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = _make_mock_adb(tmp, log_file)
            repo = _prepare_g2_sandbox(tmp)
            env = {**os.environ, "ADB": str(mock_adb)}
            res = subprocess.run(
                [
                    str(repo / "sdr" / "g2_analog_start.sh"),
                    "--skip-bringup",
                    "--transport", "12",
                    "--raw-iq8",
                    "--strips", "4",
                ],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            shell_cmds = [a[-1] for a in _read_log(log_file) if len(a) >= 3 and a[2] == "shell"]
            daemon_cmds = [c for c in shell_cmds if "pigeon_sdr_daemon -d" in c]
            self.assertEqual(len(daemon_cmds), 1, shell_cmds)
            self.assertIn("--raw-iq8 --strips 4", daemon_cmds[0])

    def test_launcher_phase_i8_wake_and_strips(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = _make_mock_adb(tmp, log_file)
            repo = _prepare_g2_sandbox(tmp)
            env = {**os.environ, "ADB": str(mock_adb)}
            res = subprocess.run(
                [
                    str(repo / "sdr" / "g2_analog_start.sh"),
                    "--skip-bringup",
                    "--transport", "12",
                    "--phase-i8",
                    "--strips", "8",
                    "--route", "video0",
                    "--freq", "5809",
                ],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            shell_cmds = [a[-1] for a in _read_log(log_file) if len(a) >= 3 and a[2] == "shell"]
            daemon_cmds = [c for c in shell_cmds if "pigeon_sdr_daemon -d" in c]
            self.assertEqual(len(daemon_cmds), 1, shell_cmds)
            self.assertIn("--phase-i8 --strips 8", daemon_cmds[0])
            self.assertNotIn("--raw-iq8", daemon_cmds[0])
            senders = [
                c for c in shell_cmds
                if "/tmp/pigeon_iq_tx cont" in c and "wake" in c
                and "wakecredit" in c and "credits=8" in c and "idlenap" not in c
                and "nice=-10" in c and "wnice=-15" in c
                and "budget=8" in c and "base64 -d" in c
            ]
            self.assertEqual(len(senders), 1, shell_cmds)
            self.assertIn("setprop ctl.stop dji_hdvt_gnd", senders[0])
            self.assertIn("pkill -f '[c]onsole_hb.sh'", senders[0])
            for svc in ("console_hb", "dji_sys", "dji_wlm_slave", "dji_monitor", "dji_sec", "dji_amt", "sdrs_log"):
                self.assertIn(svc, senders[0])
            self.assertIn("setprop ctl.stop", senders[0])
            self.assertTrue(any("mod_g2_video0.so" in c for c in shell_cmds))
            self.assertTrue(any("g2-grap0-transparent" in c for c in shell_cmds))

    def test_launcher_phase_i8_passes_freeze_agc_and_chunk_override(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = _make_mock_adb(tmp, log_file)
            repo = _prepare_g2_sandbox(tmp)
            patch_tool = repo / "tools" / "pigeon" / "pigeon_patch_analog.py"
            patch_tool.parent.mkdir(parents=True, exist_ok=True)
            argv_file = tmp / "patch_argv.json"
            patch_tool.write_text(
                "import json, sys\n"
                f"with open({str(argv_file)!r}, 'w') as fh:\n"
                "    json.dump(sys.argv[1:], fh)\n",
                encoding="utf-8",
            )
            bringup_stub = repo / "sdr" / "pigeon_bringup.py"
            bringup_stub.write_text("import sys\nsys.exit(0)\n", encoding="utf-8")
            vendor = tmp / "vendor"
            vendor.mkdir()
            env = {**os.environ, "ADB": str(mock_adb), "ODJI_STAGE_DIR": str(tmp / "stage")}
            res = subprocess.run(
                [
                    str(repo / "sdr" / "g2_analog_start.sh"),
                    "--transport", "12", "--phase-i8",
                    "--vendor-dir", str(vendor), "--out-imgs", str(tmp / "imgs"),
                    "--key-hex", "00" * 16,
                ],
                env=env, text=True, capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            argv = json.loads(argv_file.read_text(encoding="utf-8"))
            self.assertIn("--freeze-agc", argv)
            # Explicit numeric chunks keep the legacy wake mode (without credit pacing).
            argv_file.unlink()
            res = subprocess.run(
                [
                    str(repo / "sdr" / "g2_analog_start.sh"),
                    "--transport", "12", "--phase-i8", "--halves", "600",
                    "--vendor-dir", str(vendor), "--out-imgs", str(tmp / "imgs2"),
                    "--key-hex", "00" * 16,
                ],
                env=env, text=True, capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            shell_cmds = [a[-1] for a in _read_log(log_file) if len(a) >= 3 and a[2] == "shell"]
            senders = [c for c in shell_cmds if "/tmp/pigeon_iq_tx 600" in c and "wake" in c and "budget=8" in c]
            self.assertEqual(len(senders), 1, shell_cmds)
            self.assertNotIn("wakecredit", senders[0])

    def test_bringup_keepalive_sets_startup_without_stock_reflash(self) -> None:
        import importlib.util

        spec = importlib.util.spec_from_file_location("pigeon_bringup_under_test", _BRINGUP)
        self.assertIsNotNone(spec)
        self.assertIsNotNone(spec.loader)
        bringup = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(bringup)
        calls: list[str] = []
        nodes = iter([
            "/dev/bus/usb/002/003",  # BootROM
            "/dev/bus/usb/001/003",  # LK
            "/dev/bus/usb/002/004",  # Pigeon Linux
        ])

        def fake_adb_shell(cmd: str, serial: str | None = None,
                           check: bool = True, timeout: float = 30.0) -> str:
            calls.append(cmd)
            if cmd.strip() == "getprop ro.product.device":
                return "e3t_zv900"
            return ""

        with tempfile.TemporaryDirectory() as td:
            normal = Path(td) / "normal.img"
            normal.write_bytes(b"x")
            orig_shell, orig_push = bringup.adb_shell, bringup.adb_push
            orig_pulse, orig_wait, orig_sleep = (
                bringup.pulse_gpio0, bringup.wait_for_usb, bringup.time.sleep
            )
            try:
                bringup.adb_shell = fake_adb_shell
                bringup.adb_push = lambda *a, **k: None
                bringup.pulse_gpio0 = lambda serial=None: calls.append("pulse_gpio0")
                bringup.wait_for_usb = lambda vid, pid, timeout_s=15.0, serial=None: next(nodes)
                bringup.time.sleep = lambda s: None
                bringup.cmd_bringup(normal, serial=None, keepalive=True)
            finally:
                bringup.adb_shell = orig_shell
                bringup.adb_push = orig_push
                bringup.pulse_gpio0 = orig_pulse
                bringup.wait_for_usb = orig_wait
                bringup.time.sleep = orig_sleep
        keepalive = [c for c in calls if "dji.sdrs_agent_service 1" in c]
        self.assertEqual(len(keepalive), 1, calls)
        self.assertIn("dji.sdrs_agent_service_startup 1", keepalive[0])
        self.assertIn("dji.sdrs_agent_service 1", keepalive[0])

    def test_bringup_receives_transport_flag(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            argv_file = tmp / "bringup_argv.json"
            mock_adb = _make_mock_adb(tmp, log_file)
            repo = _prepare_g2_sandbox(tmp)
            patch_tool = repo / "tools" / "pigeon" / "pigeon_patch_analog.py"
            patch_tool.parent.mkdir(parents=True, exist_ok=True)
            patch_tool.write_text("import sys\nsys.exit(0)\n", encoding="utf-8")
            bringup_stub = repo / "sdr" / "pigeon_bringup.py"
            bringup_stub.write_text(
                "import json, sys\n"
                f"with open({str(argv_file)!r}, 'w') as fh:\n"
                "    json.dump(sys.argv[1:], fh)\n",
                encoding="utf-8",
            )
            vendor = tmp / "vendor"
            vendor.mkdir()
            env = {**os.environ, "ADB": str(mock_adb)}
            res = subprocess.run(
                [
                    str(repo / "sdr" / "g2_analog_start.sh"),
                    "--transport", "12",
                    "--vendor-dir", str(vendor),
                    "--out-imgs", str(tmp / "imgs"),
                ],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            argv = json.loads(argv_file.read_text(encoding="utf-8"))
            self.assertEqual(argv[:2], ["-t", "12"], argv)
            self.assertIn("--keepalive", argv)


if __name__ == "__main__":
    unittest.main()
